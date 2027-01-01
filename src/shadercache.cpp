// shadercache.cpp: the shaders' cache and the worker that fills it (2026-10-06).
//
// Measured at sign-in (the owner asked whether the effects could come in one by one): 44 compiles, 11.1 s, all on
// the game's thread, in two frames that froze for 5.2 and 7.0 s: the sun shadows' pixel shader alone 3.5 s, the
// water's 4.1 s, the lamp glow's ten variants 2.3 s. The targets, masks and map files made no slow frame of their
// own. So:
//   - Every compile goes through ShaderCacheCompile, keyed by a 64-bit FNV-1a hash of the source, the name, the
//     entry, the profile, the flags and the defines. A result is kept for the session, and on disk as
//     comfyatmos-cache\<key>-1.cso, so a later start reads it in a millisecond. A changed source is a new key.
//   - A worker started with the DLL compiles (or reads) every shader the passes list, below normal priority, while
//     the client is still at its login screen. A key the game's thread asks for while the worker has it waits for
//     the worker instead of compiling it twice.
//   - A failed compile is kept for the session too (not on disk), with its message: the cover pass tries ps_2_0
//     first and expects it to fail for one shader.
// The terrain's copies are built from the game's own shaders and are not listed; they take a few milliseconds.

#include "shadercache.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
    struct Entry
    {
        enum State { kPending, kReady, kFailed } state = kPending;
        std::vector<unsigned char> code;
        std::string                errors;
        HRESULT                    hr = S_OK;
    };

    struct Job
    {
        std::string name, src, profile;
        std::vector<std::string> defines;   // name, value, name, value ...
    };

    std::mutex                              g_m;
    std::condition_variable                 g_cv;
    std::unordered_map<uint64_t, Entry>     g_entries;
    std::vector<Job>                        g_jobs;
    std::wstring                            g_dir;
    // Hooks may compile before the attach thread publishes this write-once path.
    std::atomic<bool> g_dirReady{false};
    bool g_detached = false;   // protected by g_m, one cache per DLL image
    HANDLE g_worker = nullptr; // joined in ShaderCacheDetach()

    using PFN_D3DCreateBlob = HRESULT(WINAPI*)(SIZE_T, OgBlob**);

    void Mix(uint64_t& h, const void* p, size_t n)
    {
        const unsigned char* b = static_cast<const unsigned char*>(p);
        for (size_t i = 0; i < n; ++i)
        {
            h ^= b[i];
            h *= 1099511628211ull;
        }
        const unsigned char sep = 0xFF;   // so "ab"+"c" and "a"+"bc" differ
        h ^= sep;
        h *= 1099511628211ull;
    }

    uint64_t Key(LPCVOID src, SIZE_T size, LPCSTR name, const void* defines, LPCSTR entry, LPCSTR target, UINT f1, UINT f2)
    {
        uint64_t h = 14695981039346656037ull;
        Mix(h, src, size);
        Mix(h, name ? name : "", name ? strlen(name) : 0);
        Mix(h, entry ? entry : "", entry ? strlen(entry) : 0);
        Mix(h, target ? target : "", target ? strlen(target) : 0);
        Mix(h, &f1, sizeof(f1));
        Mix(h, &f2, sizeof(f2));
        // D3D_SHADER_MACRO pairs, ended by a null name.
        if (const char* const* d = static_cast<const char* const*>(defines))
            for (; d[0]; d += 2)
            {
                Mix(h, d[0], strlen(d[0]));
                Mix(h, d[1] ? d[1] : "", d[1] ? strlen(d[1]) : 0);
            }
        return h;
    }

    struct DiskHeader
    {
        char     magic[4];       // "CMFS"
        uint32_t version;        // kDiskVersion
        uint32_t size;           // payload byte length
        uint32_t fnv32;          // FNV-1a 32-bit checksum of payload
        uint64_t key;            // cache key stored in filename
        uint64_t compilerStamp;  // d3dcompiler_47.dll PE/version/file + Wine stamp
    };
    static_assert(sizeof(DiskHeader) == 32, "unexpected DiskHeader padding");
    constexpr uint32_t kDiskVersion = 1;
    constexpr size_t   kMaxDiskPayload = (1u << 24);

    uint32_t Fnv32(const void* data, size_t n)
    {
        uint32_t h = 2166136261u;
        const unsigned char* b = static_cast<const unsigned char*>(data);
        for (size_t i = 0; i < n; ++i)
        {
            h ^= b[i];
            h *= 16777619u;
        }
        return h;
    }

    uint64_t CompilerStamp()
    {
        HMODULE m = GetModuleHandleA("d3dcompiler_47.dll");
        if (!m)
            return 0;
        const auto* base = reinterpret_cast<const unsigned char*>(m);
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE ||
            dos->e_lfanew < static_cast<LONG>(sizeof(IMAGE_DOS_HEADER)) ||
            dos->e_lfanew > 0x10000)
            return 0;
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE)
            return 0;
        uint64_t h = 14695981039346656037ull;
        Mix(h, &nt->FileHeader.TimeDateStamp, sizeof(nt->FileHeader.TimeDateStamp));
        Mix(h, &nt->OptionalHeader.SizeOfImage, sizeof(nt->OptionalHeader.SizeOfImage));
        // Wine ships reproducible PE headers on builtin DLLs; mix wine_get_version() and
        // file/version metadata so Wine or compiler updates never collide.
        if (HMODULE ntdll = GetModuleHandleA("ntdll.dll"))
        {
            using PFN_WineGetVersion = const char*(__cdecl*)();
            if (auto wineVer = reinterpret_cast<PFN_WineGetVersion>(GetProcAddress(ntdll, "wine_get_version")))
            {
                if (const char* v = wineVer())
                    Mix(h, v, strlen(v));
            }
        }
        wchar_t modPath[MAX_PATH] = {};
        const DWORD pathLen = GetModuleFileNameW(m, modPath, MAX_PATH);
        if (pathLen > 0 && pathLen < MAX_PATH)
        {
            Mix(h, modPath, pathLen * sizeof(wchar_t));
            WIN32_FILE_ATTRIBUTE_DATA fad = {};
            if (GetFileAttributesExW(modPath, GetFileExInfoStandard, &fad))
            {
                Mix(h, &fad.nFileSizeHigh, sizeof(fad.nFileSizeHigh));
                Mix(h, &fad.nFileSizeLow, sizeof(fad.nFileSizeLow));
                Mix(h, &fad.ftLastWriteTime, sizeof(fad.ftLastWriteTime));
            }
        }
        if (HRSRC res = FindResourceW(m, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(16))) // RT_VERSION
        {
            const DWORD resSize = SizeofResource(m, res);
            if (HGLOBAL hres = LoadResource(m, res))
            {
                if (const unsigned char* raw = static_cast<const unsigned char*>(LockResource(hres)))
                {
                    // VS_VERSIONINFO header: WORD wLength, WORD wValueLength, WORD wType,
                    // WCHAR szKey[16] ("VS_VERSION_INFO\0"), 2-byte pad -> 40 bytes to VS_FIXEDFILEINFO (52 bytes).
                    if (resSize >= 92)
                    {
                        uint16_t valLen = 0;
                        uint32_t sig = 0;
                        memcpy(&valLen, raw + 2, sizeof(valLen));
                        memcpy(&sig, raw + 40, sizeof(sig));
                        if (valLen >= 52 && sig == 0xFEEF04BDU)
                            Mix(h, raw + 40, 52);
                    }
                }
            }
        }
        return h;
    }

    bool ReadAll(HANDLE h, void* buf, size_t n)
    {
        unsigned char* p = static_cast<unsigned char*>(buf);
        size_t done = 0;
        while (done < n)
        {
            const DWORD chunk = static_cast<DWORD>((n - done) > 0x40000000u ? 0x40000000u : (n - done));
            DWORD got = 0;
            if (!ReadFile(h, p + done, chunk, &got, nullptr) || got == 0)
                return false;
            done += got;
        }
        return true;
    }

    bool WriteAll(HANDLE h, const void* buf, size_t n)
    {
        const unsigned char* p = static_cast<const unsigned char*>(buf);
        size_t done = 0;
        while (done < n)
        {
            const DWORD chunk = static_cast<DWORD>((n - done) > 0x40000000u ? 0x40000000u : (n - done));
            DWORD put = 0;
            if (!WriteFile(h, p + done, chunk, &put, nullptr) || put == 0)
                return false;
            done += put;
        }
        return true;
    }

    std::wstring PathFor(uint64_t key)
    {
        wchar_t file[40];
        swprintf_s(file, L"%016llx-1.cso", static_cast<unsigned long long>(key));
        return g_dir + L"\\" + file;
    }

    bool ReadDisk(uint64_t key, std::vector<unsigned char>& out)
    {
        if (!g_dirReady.load())
            return false;
        const std::wstring path = PathFor(key);
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            return false;
        LARGE_INTEGER fsz = {};
        const uint64_t stamp = CompilerStamp();
        DiskHeader hdr = {};
        const char* bad = nullptr;
        if (!GetFileSizeEx(h, &fsz) || fsz.QuadPart < static_cast<LONGLONG>(sizeof(DiskHeader)) ||
            static_cast<uint64_t>(fsz.QuadPart) >= sizeof(DiskHeader) + kMaxDiskPayload)
        {
            bad = "bad file size";
        }
        else if (!ReadAll(h, &hdr, sizeof(hdr)))
        {
            bad = "short header";
        }
        else if (memcmp(hdr.magic, "CMFS", 4) != 0)
        {
            bad = "bad magic";
        }
        else if (hdr.version != kDiskVersion)
        {
            bad = "version mismatch";
        }
        else if (hdr.size == 0 || hdr.size >= kMaxDiskPayload ||
                 static_cast<uint64_t>(fsz.QuadPart) != sizeof(DiskHeader) + static_cast<uint64_t>(hdr.size))
        {
            bad = "payload size mismatch";
        }
        else if (hdr.key != key)
        {
            bad = "key mismatch";
        }
        else if (hdr.compilerStamp != stamp)
        {
            bad = "compiler stamp mismatch";
        }
        else
        {
            out.resize(hdr.size);
            if (!ReadAll(h, out.data(), out.size()))
                bad = "short payload";
            else if (Fnv32(out.data(), out.size()) != hdr.fnv32)
                bad = "checksum mismatch";
        }
        CloseHandle(h);
        if (bad)
        {
            out.clear();
            DeleteFileW(path.c_str());
            Log("shaders: dropped corrupt/stale cache entry %016llx-1.cso (%s)",
                static_cast<unsigned long long>(key), bad);
            return false;
        }
        return true;
    }

    void WriteDisk(uint64_t key, const std::vector<unsigned char>& code)
    {
        if (!g_dirReady.load() || code.empty() || code.size() >= kMaxDiskPayload)
            return;
        CreateDirectoryW(g_dir.c_str(), nullptr);
        static std::atomic<uint32_t> g_tmpSeq{0};
        const uint32_t seq = g_tmpSeq.fetch_add(1, std::memory_order_relaxed);
        wchar_t suffix[64];
        swprintf_s(suffix, L".%lu.%lu.%u.tmp", GetCurrentProcessId(), GetCurrentThreadId(), seq);
        const std::wstring path = PathFor(key), tmp = path + suffix;
        HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            return;
        DiskHeader hdr = {};
        memcpy(hdr.magic, "CMFS", 4);
        hdr.version = kDiskVersion;
        hdr.size = static_cast<uint32_t>(code.size());
        hdr.fnv32 = Fnv32(code.data(), code.size());
        hdr.key = key;
        hdr.compilerStamp = CompilerStamp();
        const bool ok = WriteAll(h, &hdr, sizeof(hdr)) && WriteAll(h, code.data(), code.size());
        CloseHandle(h);
        if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
            DeleteFileW(tmp.c_str());
    }

    OgBlob* MakeBlob(const void* data, size_t n)
    {
        static std::atomic<PFN_D3DCreateBlob> g_createBlob{nullptr};
        PFN_D3DCreateBlob create = g_createBlob.load(std::memory_order_acquire);
        if (!create)
        {
            if (HMODULE mod = GetModuleHandleA("d3dcompiler_47.dll"))
            {
                if (auto fn = reinterpret_cast<PFN_D3DCreateBlob>(GetProcAddress(mod, "D3DCreateBlob")))
                {
                    g_createBlob.store(fn, std::memory_order_release);
                    create = fn;
                }
            }
        }
        OgBlob* b = nullptr;
        if (!create || FAILED(create(n, &b)) || !b)
            return nullptr;
        memcpy(b->lpVtbl->GetBufferPointer(b), data, n);
        return b;
    }

    // Fills the entry for key: from the disk, else compiled. Called with the lock not held; the entry is pending
    // and belongs to this thread until it is marked ready or failed.
    void Produce(uint64_t key, PFN_D3DCompile real, LPCVOID src, SIZE_T size, LPCSTR name, const void* defines,
                 void* include, LPCSTR entry, LPCSTR target, UINT f1, UINT f2, const char* who)
    {
        const double t0 = Now();
        std::vector<unsigned char> code;
        std::string errors;
        HRESULT hr = S_OK;
        const char* from = "the disk";
        if (!ReadDisk(key, code))
        {
            from = "compiled";
            OgBlob* c = nullptr;
            OgBlob* e = nullptr;
            hr = real(src, size, name, defines, include, entry, target, f1, f2, &c, &e);
            if (SUCCEEDED(hr) && c)
            {
                const unsigned char* p = static_cast<const unsigned char*>(c->lpVtbl->GetBufferPointer(c));
                code.assign(p, p + c->lpVtbl->GetBufferSize(c));
                WriteDisk(key, code);
            }
            else if (SUCCEEDED(hr))
                hr = E_FAIL;
            if (e)
            {
                errors.assign(static_cast<const char*>(e->lpVtbl->GetBufferPointer(e)), e->lpVtbl->GetBufferSize(e));
                e->lpVtbl->Release(e);
            }
            if (c)
                c->lpVtbl->Release(c);
        }
        if (FAILED(hr) && !errors.empty())
        {
            std::string msg = errors.substr(0, 320);
            for (char& ch : msg)
                if (ch == '\r' || ch == '\n') ch = ' ';
            Log("shaders: %s (%s) FAILED in %.1f ms, by %s (hr=0x%08X, kept for the session): %s",
                name ? name : "(unnamed)", target ? target : "?", (Now() - t0) * 1000.0, who, hr, msg.c_str());
        }
        else
            Log("shaders: %s (%s) %s in %.1f ms, by %s%s", name ? name : "(unnamed)", target ? target : "?",
                FAILED(hr) ? "FAILED" : from, (Now() - t0) * 1000.0, who, FAILED(hr) ? " (kept for the session)" : "");
        {
            std::lock_guard<std::mutex> lock(g_m);
            if (g_detached)
                return;
            Entry& en = g_entries[key];
            en.state = FAILED(hr) ? Entry::kFailed : Entry::kReady;
            en.code = std::move(code);
            en.errors = std::move(errors);
            en.hr = hr;
        }
        g_cv.notify_all();
    }

    DWORD WINAPI Worker(LPVOID)
    {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        auto real = reinterpret_cast<PFN_D3DCompile>(
            GetProcAddress(GetModuleHandleA("d3dcompiler_47.dll"), "D3DCompile"));
        if (!real)
            return 0;
        const double t0 = Now();
        std::vector<Job> jobs;
        {
            std::lock_guard<std::mutex> lock(g_m);
            jobs.swap(g_jobs);
        }
        unsigned done = 0;
        for (const Job& j : jobs)
        {
            std::vector<const char*> defs;
            for (const std::string& d : j.defines)
                defs.push_back(d.c_str());
            defs.push_back(nullptr);
            defs.push_back(nullptr);
            const void* defines = j.defines.empty() ? nullptr : defs.data();
            const uint64_t key = Key(j.src.data(), j.src.size(), j.name.c_str(), defines, "main", j.profile.c_str(), 0, 0);
            {
                std::lock_guard<std::mutex> lock(g_m);
                if (g_detached)
                    return 0;
                if (g_entries.count(key))
                    continue;   // the game's thread has it already, or had it
                g_entries[key].state = Entry::kPending;
            }
            Produce(key, real, j.src.data(), j.src.size(), j.name.c_str(), defines, nullptr, "main", j.profile.c_str(),
                    0, 0, "the worker");
            ++done;
        }
        Log("shaders: the worker is done: %u of %u listed shaders in %.0f ms", done, static_cast<unsigned>(jobs.size()),
            (Now() - t0) * 1000.0);
        return 0;
    }
}

void ShaderCacheDetach()
{
    HANDLE worker = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_m);
        g_detached = true;
        worker = g_worker;
        g_worker = nullptr;
        g_cv.notify_all();
    }
    if (worker)
    {
        WaitForSingleObject(worker, 5000);
        CloseHandle(worker);
    }
    std::lock_guard<std::mutex> lock(g_m);
    std::unordered_map<uint64_t, Entry>().swap(g_entries);
    std::vector<Job>().swap(g_jobs);
}

void ShaderPrecompile(const char* name, const char* src, const char* profile, const char* const* defines)
{
    Job j;
    j.name = name;
    j.src = src;
    j.profile = profile;
    if (defines)
        for (; defines[0]; defines += 2)
        {
            j.defines.push_back(defines[0]);
            j.defines.push_back(defines[1] ? defines[1] : "");
        }
    std::lock_guard<std::mutex> lock(g_m);
    if (!g_detached)
        g_jobs.push_back(std::move(j));
}

void ShaderCacheStart(const wchar_t* dir)
{
    {
        std::lock_guard<std::mutex> lock(g_m);
        if (g_detached || g_dirReady.load())
            return;
        g_dir = dir;
        g_dirReady.store(!g_dir.empty());
    }
    // Load the compiler here, off the loader lock: the worker and the passes both find it loaded.
    if (!GetModuleHandleA("d3dcompiler_47.dll") && !LoadLibraryA("d3dcompiler_47.dll"))
    {
        Log("shaders: no d3dcompiler_47.dll: no cache, no worker");
        return;
    }
    // In the order the passes first need them: the rays, the sun shadows, the light, the cover, the water, the
    // lamps, the beacon; the small ones last.
    RaysShaderList();
    SunShadowsShaderList();
    VolumeShaderList();
    CoverShaderList();
    WaterShaderList();
    LampGlowShaderList();
    BeaconShaderList();
    GradeShaderList();
    AaShaderList();
    GrassShaderList();
    CloudsShaderList();
    BodyMaskShaderList();
    ShadowShaderList();
    LandShaderList();
    DaylightShaderList();
    UnderwaterShaderList();
    AirFogShaderList();
    HANDLE t = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
    if (t)
    {
        std::lock_guard<std::mutex> lock(g_m);
        g_worker = t;
    }
    else
        Log("shaders: could not start the worker");
}

bool ShaderCacheReady(const char* name, const char* src, const char* profile, const char* const* defines)
{
    const uint64_t key = Key(src, strlen(src), name, defines && defines[0] ? defines : nullptr, "main", profile, 0, 0);
    std::lock_guard<std::mutex> lock(g_m);
    const auto it = g_entries.find(key);
    if (it == g_entries.end())
        return g_detached;
    return it->second.state != Entry::kPending;
}

HRESULT ShaderCacheCompile(PFN_D3DCompile real, LPCVOID src, SIZE_T size, LPCSTR name, const void* defines,
                           void* include, LPCSTR entry, LPCSTR target, UINT f1, UINT f2, OgBlob** code, OgBlob** errs)
{
    if (code)
        *code = nullptr;
    if (errs)
        *errs = nullptr;
    const uint64_t key = Key(src, size, name, defines, entry, target, f1, f2);
    bool mine = false;
    {
        std::unique_lock<std::mutex> lock(g_m);
        if (g_detached)
            return E_ABORT;
        auto it = g_entries.find(key);
        if (it == g_entries.end())
        {
            g_entries[key].state = Entry::kPending;
            mine = true;
        }
        else if (it->second.state == Entry::kPending)
        {
            const double t0 = Now();
            const bool finished = g_cv.wait_for(
                lock, std::chrono::seconds(5),
                [&] { return g_detached || g_entries.at(key).state != Entry::kPending; });
            if (g_detached)
                return E_ABORT;
            if (!finished)
            {
                Log("shaders: %s (%s) timed out waiting for the worker after %.0f ms; compiling directly",
                    name ? name : "(unnamed)", target ? target : "?", (Now() - t0) * 1000.0);
                lock.unlock();
                OgBlob* c = nullptr;
                OgBlob* e = nullptr;
                const HRESULT hr = real(src, size, name, defines, include, entry, target, f1, f2, &c, &e);
                if (code) *code = c;
                else if (c) c->lpVtbl->Release(c);
                if (errs) *errs = e;
                else if (e) e->lpVtbl->Release(e);
                return hr;
            }
            Log("shaders: %s (%s) waited %.0f ms for the worker", name ? name : "(unnamed)", target ? target : "?",
                (Now() - t0) * 1000.0);
        }
    }
    if (mine)
        Produce(key, real, src, size, name, defines, include, entry, target, f1, f2, "the game's thread");
    std::lock_guard<std::mutex> lock(g_m);
    if (g_detached)
        return E_ABORT;
    const Entry& en = g_entries.at(key);
    if (en.state == Entry::kReady)
    {
        if (code)
            *code = MakeBlob(en.code.data(), en.code.size());
        return code && !*code ? E_OUTOFMEMORY : S_OK;
    }
    if (errs && !en.errors.empty())
        *errs = MakeBlob(en.errors.c_str(), en.errors.size());
    return FAILED(en.hr) ? en.hr : E_FAIL;
}
