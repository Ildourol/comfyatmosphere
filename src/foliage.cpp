// foliage (2026-12-26): the game's trees and bushes move with the wind, and their leaves are painted finer.
//
// Which draws: a model draw whose first bone stands where the map files place a doodad named as a tree or a bush
// (MapFoliageAt). The answer is kept by the draw's vertex buffer and indices, so a tree costs one lookup in a while.
//
// The sway: every one of the client's model shaders ends its skinning with the position in r0 and then writes
// "dp4 oPos.x, c2, r0". Our instructions go in front of that one, in the shader's own code, so all it does besides, its
// lights, fog and texture coordinates, stays as it was to the bit. They use r8 to r11 (the client's go to r7) and nine
// of the constants c0 to c30 that this one shader does not read, set before the draw and put back after it. (Until
// 2026-12-27 they were c228 to c235. The client's bones go up to c255: a character of many bones, or a full batch of
// trees, overwrote them in the middle of a frame, and trees and characters flew apart into long black triangles.)
// A point moves by its height over the model's foot: two slow waves that roll over the land, along the wind and across
// it, a steady lean, on leaves a quick small flutter, and leaves give way to the player (Leaves Give Way).
//
// The leaves: a leaf texture seen the first time is copied (one a frame), painted by leafart.cpp on a thread of its own
// and used from then on in place of the client's.
#define CINTERFACE
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d9.h>

#include "foliage.h"
#include "client.h"
#include "common.h"
#include "config.h"
#include "leafart.h"
#include "mapterrain.h"
#include "shadow.h"
#include "zones.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

namespace
{
    constexpr int kRegs = 9, kLow = 31;   // our constants, and the client's below its bones

    template <typename T> void SafeRelease(T*& p)
    {
        if (p) { p->lpVtbl->Release(p); p = nullptr; }
    }

    // ------------------------------------------------------------------ the sway's code
    using PFN_D3DAssemble = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const void*, void*, UINT, OgBlob**, OgBlob**);

    // One register of constants an instruction: that is all vs_2_0 reads.
    const char* kSway =
        "vs_2_0\n"
        "mov r8.x, c31[a0.@].w\n"      // the model's foot
        "mov r8.y, c32[a0.@].w\n"
        "mov r8.z, c33[a0.@].w\n"
        "sub r9.xyz, r0, r8\n"
        "dp3 r9.x, r9, C0\n"          // the height over it, in the model's measure, 0 to its cap
        "mul r9.x, r9.x, C0.w\n"
        "max r9.x, r9.x, C4.w\n"
        "min r9.x, r9.x, C3.x\n"
        "mad r9.y, r9.x, C3.y, C3.y\n"
        "mul r9.y, r9.y, r9.x\n"        // the weight: slow at the foot, more with height
        "dp3 r10.x, r8, C5\n"         // where the two waves stand at this model, and the flutter at this point
        "add r10.x, r10.x, C5.w\n"
        "dp3 r10.y, r8, C6\n"
        "add r10.y, r10.y, C6.w\n"
        "dp3 r10.z, r0, C7\n"
        "add r10.z, r10.z, C7.w\n"
        "mov r10.w, C4.w\n"
        "frc r10, r10\n"                // a round a wave: a triangle, then its corners eased
        "mad r10, r10, C4.x, C4.y\n"
        "abs r10, r10\n"
        "mad r11, r10, -C4.x, C4.z\n"
        "mul r10, r10, r10\n"
        "mul r10, r10, r11\n"
        "mad r10, r10, C4.x, C4.y\n"
        "add r11.x, r10.x, C1.w\n"    // the lean
        "mul r11.x, r11.x, r9.y\n"
        "mad r0.xyz, r11.x, C1, r0\n"
        "mul r11.y, r10.y, r9.y\n"
        "mad r0.xyz, r11.y, C2, r0\n"
        "mul r11.z, r10.z, r9.x\n"
        "mul r11.z, r11.z, C3.w\n"
        "mad r0.xyz, r11.z, C0, r0\n"
        // How far out from the stem, squared, 0 at it to 1: what is near the trunk or the root stays put, and only the
        // leaves further out give way (2026-12-28, the owner: the whole bush moved, its root too).
        "sub r9.yzw, r0.xxyz, r8.xxyz\n"
        "dp3 r11.x, r9.yzww, C0\n"
        "mad r11.yzw, -r11.x, C0.xxyz, r9\n"
        "dp3 r11.w, r11.yzww, r11.yzww\n"
        "mul r11.w, r11.w, C2.w\n"
        "min r11.w, r11.w, -C4.y\n"
        "sub r8.xyz, r0, C8\n"          // the leaves near the player, out of the way: from the player to the point
        "dp3 r8.w, r8, r8\n"
        "mul r8.w, r8.w, C8.w\n"        // over the reach, squared
        "add r8.w, -r8.w, -C4.y\n"
        "max r8.w, r8.w, C4.w\n"
        "mul r8.w, r8.w, C3.z\n"
        "mul r8.w, r8.w, r9.x\n"
        "mul r8.w, r8.w, r11.w\n"
        "mad r0.xyz, r8.w, r8, r0\n";

    size_t InstrWords(DWORD t)
    {
        const DWORD op = t & 0xFFFF;
        if (op == 0xFFFE)
            return 1 + ((t >> 16) & 0x7FFF);   // a comment
        return op == 0xFFFF ? 1 : 1 + ((t >> 24) & 15);
    }
    unsigned RegType(DWORD p) { return ((p >> 28) & 7) | ((p >> 8) & 0x18); }

    std::vector<DWORD> SwayCode(int component, const uint8_t regs[kRegs])
    {
        std::vector<DWORD> c;
        std::string src;
        for (const char* p = kSway; *p; ++p)
            if (*p == '@')
                src += "xyzw"[component & 3];
            else if (*p == 'C')
                src += "c" + std::to_string(regs[*++p - '0']);
            else
                src += *p;
        const char* text = src.c_str();
        const auto as = reinterpret_cast<PFN_D3DAssemble>(CompilerProc("D3DAssemble"));
        OgBlob* blob = nullptr;
        OgBlob* errs = nullptr;
        if (as && SUCCEEDED(as(text, strlen(text), "sway", nullptr, nullptr, 0, &blob, &errs)) && blob)
        {
            const DWORD* w = static_cast<const DWORD*>(blob->lpVtbl->GetBufferPointer(blob));
            const size_t n = blob->lpVtbl->GetBufferSize(blob) / 4;
            for (size_t i = 1; i < n && w[i] != 0xFFFF; i += InstrWords(w[i]))
                if ((w[i] & 0xFFFF) != 0xFFFE)
                    c.insert(c.end(), w + i, w + i + InstrWords(w[i]));
        }
        else
            Log("foliage: the sway did not assemble: %s",
                errs ? static_cast<const char*>(errs->lpVtbl->GetBufferPointer(errs)) : "(no assembler)");
        if (blob) blob->lpVtbl->Release(blob);
        if (errs) errs->lpVtbl->Release(errs);
        return c;
    }

    // ------------------------------------------------------------------ the draws
    struct Shader
    {
        IDirect3DVertexShader9* ours = nullptr;   // null: it has no place for the sway
        uint8_t regs[kRegs] = {}, lo = 0, hi = 0;
    };
    std::unordered_map<IDirect3DVertexShader9*, Shader> g_shaders;

    struct Key
    {
        const void* vb; const void* tex; INT base; UINT start, prims;
        bool operator==(const Key& o) const { return vb == o.vb && tex == o.tex && base == o.base && start == o.start && prims == o.prims; }
    };
    struct KeyHash
    {
        size_t operator()(const Key& k) const
        {
            size_t h = reinterpret_cast<size_t>(k.vb) >> 4;
            h = h * 31 + (reinterpret_cast<size_t>(k.tex) >> 4);
            h = h * 31 + static_cast<size_t>(k.base);
            h = h * 31 + k.start;
            return h * 31 + k.prims;
        }
    };
    struct Kind { int kind; double until; };   // 0 not foliage, else as MapFoliageAt
    std::unordered_map<Key, Kind, KeyHash> g_kinds;
    std::unordered_map<IDirect3DBaseTexture9*, int> g_texKinds;   // what a texture was last drawn on, for a draw not placed

    float    g_low[kLow * 4] = {};   // the client's c0 to c30, put back after each of our draws
    bool     g_lowKnown = false;
    bool     g_projOnly = false, g_c2New = true;
    int      g_set = -1;          // which constants g_vals holds: the kind, leaves or not, which space; -1 none this frame
    float    g_vals[kRegs * 4] = {};
    const Shader* g_in = nullptr; // whose constants are in now
    double   g_phase[3] = {}, g_last = 0.0;
    float    g_dir[2] = { 1.0f, 0.0f }, g_force = 1.0f;
    unsigned g_drawn = 0, g_drawnLast = 0, g_painted = 0;
    bool     g_logged = false;
    IDirect3DBaseTexture9* g_oldTex = nullptr;
    bool     g_vsIn = false;

    // The four rows hold a projection alone: the model is in the camera's space then (as shadow.cpp's IsProjection).
    bool ProjectionAlone(const float* c)
    {
        const float e = 1e-3f;
        const auto zero = [e](float v) { return fabsf(v) < e; };
        return zero(c[1]) && zero(c[3]) && zero(c[4]) && zero(c[7]) && zero(c[8]) && zero(c[9]) && zero(c[12]) &&
               zero(c[13]) && zero(c[15]) && fabsf(c[14] - 1.0f) < e;
    }

    // The shader's block of registers, with ours in it or, to put back, without.
    void Upload(IDirect3DDevice9* dev, const Shader& s, bool ours, FoliageSetConst set)
    {
        float v[kLow * 4];
        memcpy(v, g_low + s.lo * 4, (s.hi - s.lo + 1) * 16);
        if (ours)
            for (int i = 0; i < kRegs; ++i)
                memcpy(v + (s.regs[i] - s.lo) * 4, g_vals + i * 4, 16);
        set(dev, s.lo, v, s.hi - s.lo + 1u);
    }

    void WorkOut(int kind, bool leaves)
    {
        const int want = kind | (leaves ? 16 : 0) | (g_projOnly ? 32 : 0);
        if (want == g_set)
            return;
        g_set = want;
        D3DMATRIX view = {}, proj;
        float cam[3] = {};
        ClientCamera(cam);
        const bool turn = g_projOnly && ShadowWorldCamera(view, proj);
        const auto way = [&](float x, float y, float z, float* o) {
            if (!turn) { o[0] = x; o[1] = y; o[2] = z; return; }
            for (int i = 0; i < 3; ++i)
                o[i] = x * view.m[0][i] + y * view.m[1][i] + z * view.m[2][i];
        };
        // A bush is a low tree: its own measure of height, and it gives more for it.
        const bool  bush = kind == 2 || kind == 4;
        const FoliageSettings& f = g_cfg.foliage;
        const float wind = (std::min)(g_force, 3.0f);
        const float amp = (bush ? 0.11f * f.bushSway : 0.17f * f.sway) * wind;
        float* c = g_vals;
        memset(c, 0, sizeof(g_vals));
        way(0.0f, 0.0f, 1.0f, c);
        c[3] = bush ? 1.0f / 2.0f : 1.0f / 8.0f;
        way(g_dir[0] * amp, g_dir[1] * amp, 0.0f, c + 4);
        c[7] = 0.7f;
        way(-g_dir[1] * amp * 0.45f, g_dir[0] * amp * 0.45f, 0.0f, c + 8);
        c[11] = bush ? 1.0f / (0.8f * 0.8f) : 1.0f / (1.8f * 1.8f);   // 1 / how far out the leaves give way in full, squared
        c[12] = bush ? 1.5f : 2.0f; c[13] = 0.5f;
        c[14] = 0.0f;
        c[15] = leaves ? (bush ? 0.018f : 0.035f) * (std::min)(wind * f.flutter, 2.5f) : 0.0f;
        // The player: a ball a yard over the feet. Bark stays where it is.
        float pl[3];
        bool onShip = false;
        if (leaves && f.contact > 0.0f && ClientCamera(cam) && ClientPlayer(pl, &onShip) && !onShip)
        {
            constexpr float kReach = 1.9f;
            way(pl[0] - cam[0], pl[1] - cam[1], pl[2] + 1.0f - cam[2], c + 32);
            c[35] = 1.0f / (kReach * kReach);
            c[14] = (bush ? 0.75f : 1.6f) * f.contact;   // a tree's own measure of height is small this low
        }
        c[16] = 2.0f; c[17] = -1.0f; c[18] = 3.0f; c[19] = 0.0f;
        // The waves lie fixed on the land. The wind turns, and with it only the way things bend: waves that turned too
        // would race past, this far from the map's middle.
        const float waves[3][3] = { { 0.027f, 0.019f, 0.0f }, { -0.031f, 0.043f, 0.0f }, { 0.61f, 0.47f, 0.73f } };
        for (int i = 0; i < 3; ++i)
        {
            const float* w = waves[i];
            way(w[0], w[1], w[2], c + 20 + i * 4);
            const double at = static_cast<double>(w[0]) * cam[0] + static_cast<double>(w[1]) * cam[1] +
                              static_cast<double>(w[2]) * cam[2] - g_phase[i];
            c[23 + i * 4] = static_cast<float>(at - floor(at));
        }
    }

    const Shader& Swaying(IDirect3DDevice9* dev, IDirect3DVertexShader9* vs)
    {
        const auto it = g_shaders.find(vs);
        if (it != g_shaders.end())
            return it->second;
        Shader s;
        UINT size = 0;
        std::vector<DWORD> code, ours;
        if (SUCCEEDED(vs->lpVtbl->GetFunction(vs, nullptr, &size)) && size >= 8)
        {
            code.resize(size / 4);
            if (SUCCEEDED(vs->lpVtbl->GetFunction(vs, code.data(), &size)) && FoliageSplice(code.data(), code.size(), ours, s.regs) &&
                FAILED(dev->lpVtbl->CreateVertexShader(dev, ours.data(), &s.ours)))
                s.ours = nullptr;
        }
        s.lo = *std::min_element(s.regs, s.regs + kRegs);
        s.hi = *std::max_element(s.regs, s.regs + kRegs);
        Log("foliage: model shader %p, %u bytes: %s (c%u to c%u)", vs, size, s.ours ? "sways" : "left as it is", s.lo, s.hi);
        return g_shaders[vs] = s;
    }

    // ------------------------------------------------------------------ the leaves
    constexpr size_t kMaxLeaves = 64;    // capped conservatively for 32-bit x86 VA pressure (0.35 MB each at 512 x 512)
    struct Leaf
    {
        enum State { kAsked, kPainting, kReady, kRefused } state = kAsked;
        IDirect3DTexture9* src = nullptr;    // held, so that its address stays its own
        IDirect3DTexture9* ours = nullptr;
        uint32_t hash = 0;
        double   checkAt = 0.0, lastUsed = 0.0;
        int      checks = 0;
        unsigned job = 0;
    };
    std::unordered_map<IDirect3DBaseTexture9*, Leaf> g_leaves;
    float g_fillUsed = -1.0f;
    unsigned g_jobs = 0;

    struct Job
    {
        IDirect3DBaseTexture9* key = nullptr;
        unsigned id = 0;
        int format = 0, w = 0, h = 0, pitch = 0, ref = 224;
        float fill = 0.5f;
        std::vector<uint8_t> bits;
        bool ok = false;
        std::vector<std::vector<uint8_t>> levels;   // DXT5
        double ms = 0.0;
    };
    // Joined cleanly by FoliageDetach() on HotDetach()/unload; never freed so static teardown cannot race.
    struct Shop
    {
        std::mutex m;
        std::condition_variable cv;
        std::deque<Job> in, out;
        std::thread worker;
        std::atomic<bool> stop{ false };
        bool running = false;
    };
    Shop& TheShop() { static Shop* s = new Shop; return *s; }

    void Paint(Job& j)
    {
        const double t = Now();
        LeafImage raw, img, next;
        if (LeafDecode(j.format, j.bits.data(), j.pitch, j.w, j.h, raw) && LeafPaint(raw, j.fill, j.ref, false, img))
        {
            const float cover = LeafCoverage(img, j.ref);
            for (;;)
            {
                const int pitch = (std::max)((img.w + 3) / 4, 1) * 16;
                j.levels.emplace_back(static_cast<size_t>(pitch) * (std::max)((img.h + 3) / 4, 1));
                LeafEncodeDxt5(img, j.levels.back().data(), pitch);
                if (img.w == 1 && img.h == 1)
                    break;
                LeafMip(img, j.ref, cover, next);
                std::swap(img, next);
            }
            j.w = raw.w * 2;
            j.h = raw.h * 2;
            j.ok = true;
        }
        std::vector<uint8_t>().swap(j.bits);
        j.ms = (Now() - t) * 1000.0;
    }

    void Worker()
    {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        Shop& s = TheShop();
        for (;;)
        {
            Job j;
            {
                std::unique_lock<std::mutex> l(s.m);
                if (!s.cv.wait_for(l, std::chrono::seconds(20),
                                   [&] { return s.stop.load(std::memory_order_acquire) || !s.in.empty(); }) ||
                    s.stop.load(std::memory_order_acquire))
                {
                    s.running = false;   // nothing to do or stopping: gone until it is asked again
                    return;
                }
                j = std::move(s.in.front());
                s.in.pop_front();
            }
            Paint(j);
            std::lock_guard<std::mutex> l(s.m);
            if (!s.stop.load(std::memory_order_acquire))
                s.out.push_back(std::move(j));
        }
    }

    uint32_t Hash(const std::vector<uint8_t>& v)
    {
        uint32_t h = 2166136261u;
        for (size_t i = 0; i + 4 <= v.size(); i += 4)
        {
            uint32_t w;
            memcpy(&w, &v[i], 4);
            h = (h ^ w) * 16777619u;
        }
        return h;
    }

    int Format(D3DFORMAT f)
    {
        return f == D3DFMT_DXT1 ? 0 : f == D3DFMT_DXT3 ? 1 : f == D3DFMT_DXT5 ? 2 : f == D3DFMT_A8R8G8B8 ? 3 : -1;
    }

    // The first level's bytes.
    bool Copy(IDirect3DTexture9* t, Job& j)
    {
        D3DSURFACE_DESC d = {};
        if (FAILED(t->lpVtbl->GetLevelDesc(t, 0, &d)) || d.Pool != D3DPOOL_MANAGED || Format(d.Format) < 0 || d.Width < 32 ||
            d.Height < 32 || d.Width > 512 || d.Height > 512)
            return false;
        D3DLOCKED_RECT r;
        if (FAILED(t->lpVtbl->LockRect(t, 0, &r, nullptr, D3DLOCK_READONLY)))
            return false;
        j.format = Format(d.Format);
        j.w = static_cast<int>(d.Width);
        j.h = static_cast<int>(d.Height);
        const int rows = j.format == 3 ? j.h : (j.h + 3) / 4;
        j.pitch = j.format == 3 ? j.w * 4 : (j.w + 3) / 4 * (j.format == 0 ? 8 : 16);
        j.bits.resize(static_cast<size_t>(rows) * j.pitch);
        for (int y = 0; y < rows; ++y)
            memcpy(&j.bits[static_cast<size_t>(y) * j.pitch], static_cast<const uint8_t*>(r.pBits) + y * r.Pitch, j.pitch);
        t->lpVtbl->UnlockRect(t, 0);
        return true;
    }

    void Send(IDirect3DBaseTexture9* key, Leaf& l, Job&& j)
    {
        Shop& s = TheShop();
        std::thread prev;
        {
            std::lock_guard<std::mutex> g(s.m);
            if (s.stop.load(std::memory_order_acquire))
                return;
            j.key = key;
            j.id = l.job = ++g_jobs;
            j.fill = g_cfg.foliage.fill;
            l.state = Leaf::kPainting;
            s.in.push_back(std::move(j));
            if (!s.running)
            {
                if (s.worker.joinable())
                    prev = std::move(s.worker);
                s.running = true;
                s.worker = std::thread(Worker);
            }
        }
        if (prev.joinable())
            prev.join();
        s.cv.notify_one();
    }

    void DropLeaf(Leaf& l)
    {
        SafeRelease(l.ours);
        SafeRelease(l.src);
    }

    bool Make(IDirect3DDevice9* dev, const Job& j, IDirect3DTexture9*& out)
    {
        if (FAILED(dev->lpVtbl->CreateTexture(dev, j.w, j.h, static_cast<UINT>(j.levels.size()), 0, D3DFMT_DXT5,
                                              D3DPOOL_MANAGED, &out, nullptr)) || !out)
            return false;
        for (UINT i = 0; i < j.levels.size(); ++i)
        {
            const int w = (std::max)(j.w >> i, 1), h = (std::max)(j.h >> i, 1);
            const int pitch = (w + 3) / 4 * 16, rows = (h + 3) / 4;
            D3DLOCKED_RECT r;
            if (FAILED(out->lpVtbl->LockRect(out, i, &r, nullptr, 0)))
            {
                SafeRelease(out);
                return false;
            }
            for (int y = 0; y < rows; ++y)
                memcpy(static_cast<uint8_t*>(r.pBits) + y * r.Pitch, &j.levels[i][static_cast<size_t>(y) * pitch], pitch);
            out->lpVtbl->UnlockRect(out, i);
        }
        return true;
    }

    // Our painting of the texture bound now, or null. The first sight of one only notes it.
    IDirect3DTexture9* Painted(IDirect3DBaseTexture9* t)
    {
        const auto it = g_leaves.find(t);
        if (it != g_leaves.end())
        {
            it->second.lastUsed = g_last;
            return it->second.ours;
        }
        if (g_leaves.size() < kMaxLeaves && t->lpVtbl->GetType(t) == D3DRTYPE_TEXTURE)
        {
            Leaf l;
            l.src = reinterpret_cast<IDirect3DTexture9*>(t);
            l.src->lpVtbl->AddRef(l.src);
            l.lastUsed = g_last;
            g_leaves[t] = l;
        }
        return nullptr;
    }
}

bool FoliageSplice(const DWORD* code, size_t words, std::vector<DWORD>& out, uint8_t regs[9])
{
    out.clear();
    if (words < 4 || code[0] != 0xFFFE0200)
        return false;
    // The constants below the bones it reads or defines. One read through the address register from there: no place.
    bool used[kLow] = {};
    for (size_t i = 1; i < words && code[i] != 0xFFFF; i += InstrWords(code[i]))
    {
        const DWORD  op = code[i] & 0xFFFF;
        const size_t n = InstrWords(code[i]);
        if (i + n > words)
            return false;
        if (op == 0xFFFE || op == 31)
            continue;
        const size_t end = op == 81 ? 2 : n;   // def: its register, then plain numbers
        for (size_t k = i + 1; k < i + end; ++k)
            if ((code[k] & 0x80000000) && RegType(code[k]) == 2)
            {
                if ((code[k] & 0x7FF) < kLow)
                {
                    if (op != 81 && (code[k] & 0x2000))
                        return false;
                    used[code[k] & 0x7FF] = true;
                }
                k += op != 81 && (code[k] & 0x2000) ? 1 : 0;   // its address register's token
            }
    }
    // Nine free ones in as short a stretch as there is.
    int best = kLow + 1;
    for (int from = 0; from < kLow; ++from)
    {
        uint8_t r[kRegs];
        int have = 0;
        for (int c = from; c < kLow && have < kRegs; ++c)
            if (!used[c])
                r[have++] = static_cast<uint8_t>(c);
        if (have == kRegs && r[kRegs - 1] - r[0] < best)
        {
            best = r[kRegs - 1] - r[0];
            memcpy(regs, r, kRegs);
        }
    }
    if (best > kLow)
        return false;
    int component = -1;
    for (size_t i = 1; i < words && code[i] != 0xFFFF; i += InstrWords(code[i]))
    {
        const DWORD  op = code[i] & 0xFFFF;
        const size_t n = InstrWords(code[i]);
        if (i + n > words)
            return false;
        if (op == 0xFFFE || op == 31 || op == 81)   // comments, dcl and def: no registers to look at
            continue;
        // The first bone's row: c31 with an address register, whose component is in the token after it.
        for (size_t k = i + 2; k + 1 < i + n && component < 0; ++k)
            if ((code[k] & 0x80000000) && RegType(code[k]) == 2 && (code[k] & 0x7FF) == 31 && (code[k] & 0x2000))
                component = (code[k + 1] >> 16) & 3;
        const DWORD dst = n > 1 ? code[i + 1] : 0;
        if (op == 9 && RegType(dst) == 4 && (dst & 0x7FF) == 0 && ((dst >> 16) & 15) == 1)
        {
            const bool r0 = RegType(code[i + 3]) == 0 && (code[i + 3] & 0x7FF) == 0;
            const bool c2 = RegType(code[i + 2]) == 2 && (code[i + 2] & 0x7FF) == 2;
            if (component < 0 || !r0 || !c2)
                return false;
            const std::vector<DWORD> sway = SwayCode(component, regs);
            if (sway.empty())
                return false;
            out.assign(code, code + i);
            out.insert(out.end(), sway.begin(), sway.end());
            out.insert(out.end(), code + i, code + words);
            return true;
        }
    }
    return false;
}

void FoliageConstants(UINT reg, const float* data, UINT count)
{
    if (reg >= kLow || !data)
        return;
    memcpy(g_low + reg * 4, data, (std::min)(count, kLow - reg) * 16);
    g_c2New = g_c2New || (reg <= 5 && reg + count > 2);
}

bool FoliageBegin(IDirect3DDevice9* dev, IDirect3DVertexShader9* vs, INT base, UINT start, UINT prims, FoliageSetVS setVS,
                  FoliageSetConst setConst)
{
    const FoliageSettings& s = g_cfg.foliage;
    if (!g_cfg.master || !vs || (!s.enabled && !s.leaves))
        return false;
    IDirect3DVertexBuffer9* vb = nullptr;
    UINT off = 0, stride = 0;
    if (FAILED(dev->lpVtbl->GetStreamSource(dev, 0, &vb, &off, &stride)) || !vb)
        return false;
    vb->lpVtbl->Release(vb);
    // Its texture too: a buffer the client fills anew holds another model a moment later.
    IDirect3DBaseTexture9* tex = nullptr;
    if (SUCCEEDED(dev->lpVtbl->GetTexture(dev, 0, &tex)) && tex)
        tex->lpVtbl->Release(tex);   // the device holds it
    const Key key = { vb, tex, base, start, prims };
    auto it = g_kinds.find(key);
    if (it == g_kinds.end() || g_last > it->second.until)
    {
        float pos[3];
        // Never a player or a creature (2026-12-28, the owner: a character beside a bush had a swollen head): their hair and
        // cloaks are cut out like leaves, stood within 1.5 yards of the bush, and were bent and painted as its leaves.
        const bool unit = ShadowIsUnitModel(vb, vs, stride);
        const bool found = !unit && ShadowDrawPosition(dev, pos);
        float tol = 1.5f;
        float me[3];
        // What a character holds is not always known as theirs: this near you a new thing has to stand on the plant's own spot.
        if (found && ClientPlayer(me) && std::hypot(me[0] - pos[0], me[1] - pos[1]) < 3.0f && !(tex && g_texKinds.count(tex)))
            tol = 0.5f;
        int k = unit ? 0 : found ? MapFoliageAt(pos, tol) : -1;
        const bool placed = k >= 0;
        // Nothing is known there: its tile may still be loading, or the camera turned. The place is worked out by the camera of
        // a frame or two ago, and far off that is yards beside the tree: all the trees lost their leaves for a moment as the
        // camera turned (2026-12-27, the owner). What it was before stays then, or what its texture was last drawn on.
        if (placed && k > 0 && tex)
        {
            if (g_texKinds.size() > 1024)
                g_texKinds.clear();
            g_texKinds[tex] = k;
        }
        else if (!placed)
        {
            const auto t = tex ? g_texKinds.find(tex) : g_texKinds.end();
            k = it != g_kinds.end() && it->second.kind ? it->second.kind : t != g_texKinds.end() ? t->second : 0;
        }
        if (!placed && g_cfg.trace)
        {
            static unsigned kept = 0, none = 0;
            static double next = 0.0;
            ++(k ? kept : none);
            if (g_last >= next)
            {
                next = g_last + 2.0;
                Log("foliage: draws not found on the map: %u kept what they were, %u without", kept, none);
            }
        }
        // Known ones are looked at again too, as a buffer can be another's.
        const Kind v = { k, g_last + (placed ? 4.0 : k ? 0.25 : 0.7) };
        if (it == g_kinds.end())
            it = g_kinds.emplace(key, v).first;
        else
            it->second = v;
    }
    const int kind = it->second.kind;
    if (!kind || kind == 5)
        return false;
    DWORD test = 0;
    dev->lpVtbl->GetRenderState(dev, D3DRS_ALPHATESTENABLE, &test);
    g_oldTex = nullptr;
    if (test && s.leaves && tex && kind < 3)   // a palm's and a fern's fronds are long: they stay as they are
        if (IDirect3DTexture9* ours = Painted(tex))
        {
            tex->lpVtbl->AddRef(tex);   // until End
            g_oldTex = tex;
            dev->lpVtbl->SetTexture(dev, 0, reinterpret_cast<IDirect3DBaseTexture9*>(ours));
        }
    g_vsIn = false;
    const bool bush = kind == 2 || kind == 4;
    if (s.enabled && ((bush ? s.bushSway : s.sway) > 0.0f || (test && (s.flutter > 0.0f || s.contact > 0.0f))))
    {
        const Shader& mine = Swaying(dev, vs);
        if (mine.ours)
        {
            if (!g_lowKnown)
            {
                dev->lpVtbl->GetVertexShaderConstantF(dev, 0, g_low, kLow);
                g_lowKnown = g_c2New = true;
            }
            if (g_c2New)
            {
                g_projOnly = ProjectionAlone(g_low + 8);
                g_c2New = false;
            }
            WorkOut(kind, test != 0);
            Upload(dev, mine, true, setConst);
            g_in = &mine;
            setVS(dev, mine.ours);
            g_vsIn = true;
            ++g_drawn;
        }
    }
    return g_vsIn || g_oldTex;
}

void FoliageEnd(IDirect3DDevice9* dev, IDirect3DVertexShader9* vs, FoliageSetVS setVS, FoliageSetConst setConst)
{
    if (g_vsIn)
    {
        setVS(dev, vs);
        Upload(dev, *g_in, false, setConst);
    }
    if (g_oldTex)
    {
        dev->lpVtbl->SetTexture(dev, 0, g_oldTex);
        g_oldTex->lpVtbl->Release(g_oldTex);
        g_oldTex = nullptr;
    }
    g_vsIn = false;
}

void FoliageFrameEnd(IDirect3DDevice9* dev)
{
    const FoliageSettings& s = g_cfg.foliage;
    const double now = Now();
    const double dt = g_last > 0.0 ? (std::min)((std::max)(now - g_last, 0.0), 0.1) : 0.0;
    g_last = now;
    g_set = -1;   // worked out anew each frame
    g_drawnLast = g_drawn;
    g_drawn = 0;
    if (!s.enabled && !s.leaves && g_leaves.empty())
        return;
    if (!WindLive(g_dir, g_force))   // Shared Wind off: a light breeze the clouds' way
    {
        g_dir[0] = cosf(g_cfg.clouds.windDeg * 0.0174532925f);
        g_dir[1] = sinf(g_cfg.clouds.windDeg * 0.0174532925f);
        g_force = 0.8f;
    }
    const double pace = 0.45 + 0.55 * (std::min)(g_force, 3.0f);   // a stronger wind is a quicker one
    g_phase[0] += dt * pace / 4.6;
    g_phase[1] += dt * pace / 6.1;
    g_phase[2] += dt * pace / 1.1;
    for (double& p : g_phase)
        p -= floor(p);
    if (g_kinds.size() > 8192)
        g_kinds.clear();

    if (!s.leaves || s.fill != g_fillUsed)   // switched off, or another fill: all are painted again
    {
        for (auto& kv : g_leaves)
            DropLeaf(kv.second);
        g_leaves.clear();
        g_fillUsed = s.fill;
        if (!s.leaves)
            return;
    }
    // One finished texture made a frame.
    Job done;
    bool have = false;
    {
        Shop& shop = TheShop();
        std::lock_guard<std::mutex> l(shop.m);
        if (!shop.out.empty())
        {
            done = std::move(shop.out.front());
            shop.out.pop_front();
            have = true;
        }
    }
    if (have)
    {
        const auto it = g_leaves.find(done.key);
        if (it != g_leaves.end() && it->second.job == done.id)
        {
            Leaf& l = it->second;
            SafeRelease(l.ours);
            l.state = done.ok && Make(dev, done, l.ours) ? Leaf::kReady : Leaf::kRefused;
            if (l.state == Leaf::kReady)
                ++g_painted;
        }
        return;
    }
    // Else one new one copied, or one looked at again: a texture may have been bound before the client filled it.
    for (auto it = g_leaves.begin(); it != g_leaves.end(); ++it)
    {
        Leaf& l = it->second;
        const bool again = l.state >= Leaf::kReady && l.checks < 3 && now > l.checkAt;
        if (l.state != Leaf::kAsked && !again)
            continue;
        Job j;
        if (!Copy(l.src, j))
        {
            l.state = Leaf::kRefused;
            l.checks = 3;
            return;
        }
        const uint32_t h = Hash(j.bits);
        ++l.checks;
        l.checkAt = now + 2.0 * l.checks;
        if (!again || h != l.hash)
        {
            l.hash = h;
            Send(it->first, l, std::move(j));
        }
        return;
    }
    // The client let go of one, or it was not seen for ten minutes: gone. One looked at a second.
    static double next = 0.0;
    if (now < next)
        return;
    next = now + 1.0;
    for (auto it = g_leaves.begin(); it != g_leaves.end();)
    {
        IDirect3DTexture9* t = it->second.src;
        t->lpVtbl->AddRef(t);
        const bool alone = t->lpVtbl->Release(t) == 1;
        if (alone || now - it->second.lastUsed > 600.0)
        {
            DropLeaf(it->second);
            it = g_leaves.erase(it);
        }
        else
            ++it;
    }
}

void FoliageForgetShader(IDirect3DVertexShader9* vs)
{
    const auto it = g_shaders.find(vs);
    if (it == g_shaders.end())
        return;
    SafeRelease(it->second.ours);
    g_shaders.erase(it);
}

void FoliageReset()
{
    for (auto& kv : g_shaders)
        SafeRelease(kv.second.ours);
    g_shaders.clear();
    for (auto& kv : g_leaves)
        DropLeaf(kv.second);
    g_leaves.clear();
    g_kinds.clear();
    g_texKinds.clear();
    g_lowKnown = false;
    g_set = -1;
    g_c2New = true;
}

void FoliageDetach()
{
    Shop& s = TheShop();
    std::thread t;
    {
        std::lock_guard<std::mutex> g(s.m);
        s.stop.store(true, std::memory_order_release);
        s.in.clear();
        if (s.worker.joinable())
            t = std::move(s.worker);
        s.running = false;
    }
    s.cv.notify_all();
    if (t.joinable())
        t.join();
    {
        std::lock_guard<std::mutex> g(s.m);
        s.out.clear();
    }
}

void FoliageProbe()
{
    unsigned n[4] = {};
    for (const auto& kv : g_leaves)
        ++n[kv.second.state];
    Log("foliage: %u draws swayed last frame, %u model shaders known; leaf textures: %u asked, %u being painted, %u ours, "
        "%u left as they are; wind to north %.2f west %.2f, force %.2f", g_drawnLast,
        static_cast<unsigned>(g_shaders.size()), n[0], n[1], n[2], n[3], g_dir[0], g_dir[1], g_force);
}
