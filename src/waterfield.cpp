// waterfield (2026-12-27): two textures the water's shader reads its surface from.
//
// The waves. A real sea is thousands of trains at once; the usual way to have them is a Fourier transform on the graphics
// card, some dozens of small passes a frame. Here it is made once, on a thread, for a square of sea over a stretch of time
// that loops, and kept as a volume texture: across, along and time. In deep water a wave four times as long is twice as
// slow and otherwise the same, so the one square serves at four sizes, each at its own speed and turned its own way: the
// sizes do not repeat together, and the frame pays four texture reads. It holds the slope, the slope's square (so that a
// smaller level still knows how rough the waves it has lost were: the glint widens far out instead of flickering) and how
// sharp a crest is.
//
// The ripples. The height of the water round the camera on a grid, each step from the two before it: the wave equation.
// A body holds the water where it stands; moving, it leaves a wake, and the rings of two bodies cross as they do in a pond.
// The step, the footprints and the slope's reading follow Luxvelum by Stormhand-dev (GPL-3.0-only); the churned water in
// the third channel is ours.
#define CINTERFACE
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d9.h>

#include "common.h"
#include "shadercache.h"
#include "waterfield.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace
{
    template <typename T> void SafeRelease(T*& p)
    {
        if (p) p->lpVtbl->Release(p);
        p = nullptr;
    }

    bool SupportsFormat(IDirect3DDevice9* dev, DWORD usage, D3DRESOURCETYPE rtype, D3DFORMAT fmt)
    {
        if (!dev)
            return false;
        auto* d = dev->lpVtbl;
        IDirect3D9* d3d = nullptr;
        if (FAILED(d->GetDirect3D(dev, &d3d)) || !d3d)
            return false;
        D3DDEVICE_CREATION_PARAMETERS cp = {};
        D3DDISPLAYMODE mode = {};
        const bool ok = SUCCEEDED(d->GetCreationParameters(dev, &cp)) &&
                        SUCCEEDED(d->GetDisplayMode(dev, 0, &mode)) &&
                        SUCCEEDED(d3d->lpVtbl->CheckDeviceFormat(d3d, cp.AdapterOrdinal, cp.DeviceType,
                                                                 mode.Format, usage, rtype, fmt));
        d3d->lpVtbl->Release(d3d);
        return ok;
    }

    // --- the waves ------------------------------------------------------------------------------------
    constexpr int    kN = 128, kFrames = 64, kLevels = 7;
    constexpr float  kTile = 48.0f;    // yards the square stands for at its first size, and the seconds of its loop there
    constexpr float  kLoop = 10.0f;
    constexpr float  kPi = 3.14159265f;
    std::atomic<int>  g_state{ 0 };    // 0 nothing, 1 being made, 2 ready to go up, 3 up, 4 failed
    std::atomic<bool> g_stop{ false };
    HANDLE            g_thread = nullptr;
    std::vector<uint16_t> g_bits;      // every level, one after the other: slope x, slope y, their square, crest
    IDirect3DVolumeTexture9* g_waves = nullptr;

    uint16_t Half(float f)
    {
        uint32_t x;
        memcpy(&x, &f, 4);
        const uint32_t s = (x >> 16) & 0x8000u;
        const int32_t  e = static_cast<int32_t>((x >> 23) & 0xFF) - 112;
        if (e <= 0)
            return static_cast<uint16_t>(s);
        if (e >= 31)
            return static_cast<uint16_t>(s | 0x7BFF);
        const uint32_t h = s | (static_cast<uint32_t>(e) << 10) | ((x >> 13) & 0x3FF);
        return static_cast<uint16_t>(h + ((x >> 12) & 1));
    }

    struct Cx { float r, i; };

    void Transform(Cx* a, int stride, const Cx* tw)
    {
        for (int i = 1, j = 0; i < kN; ++i)
        {
            int bit = kN >> 1;
            for (; j & bit; bit >>= 1)
                j ^= bit;
            j ^= bit;
            if (i < j)
                std::swap(a[i * stride], a[j * stride]);
        }
        for (int len = 2; len <= kN; len <<= 1)
            for (int i = 0; i < kN; i += len)
                for (int k = 0; k < len / 2; ++k)
                {
                    const Cx w = tw[k * (kN / len)];
                    Cx& u = a[(i + k) * stride];
                    Cx& v = a[(i + k + len / 2) * stride];
                    const Cx t = { v.r * w.r - v.i * w.i, v.r * w.i + v.i * w.r };
                    v = { u.r - t.r, u.i - t.i };
                    u = { u.r + t.r, u.i + t.i };
                }
    }

    float Smooth(float a, float b, float x)
    {
        const float t = (std::min)((std::max)((x - a) / (b - a), 0.0f), 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    DWORD WINAPI BuildWaves(void*)
    {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        const double t0 = Now();
        constexpr int kSq = kN * kN;
        Cx tw[kN / 2];
        for (int k = 0; k < kN / 2; ++k)
            tw[k] = { cosf(2.0f * kPi * k / kN), sinf(2.0f * kPi * k / kN) };
        // The spectrum: the slopes fall as one over the wave number, along the wind most, a little against it. Waves of 2 to
        // 20 to the square: the longer and the shorter belong to the square's other sizes.
        struct Wave { float amp, phase, turns; };
        std::vector<Wave> wave(kSq, Wave{ 0.0f, 0.0f, 0.0f });
        uint32_t seed = 20261227u;
        const auto random = [&seed]() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed >> 8) / 16777216.0f; };
        for (int y = 0; y < kN; ++y)
            for (int x = 0; x < kN; ++x)
            {
                const float nx = static_cast<float>(x < kN / 2 ? x : x - kN), ny = static_cast<float>(y < kN / 2 ? y : y - kN);
                const float n = sqrtf(nx * nx + ny * ny);
                const float u = (std::max)(random(), 1e-6f), v = random();
                if (n < 1.0f || n > 21.0f)
                    continue;
                const float band = Smooth(1.2f, 3.2f, n) * (1.0f - Smooth(13.0f, 21.0f, n));
                const float c = nx / n;
                const float way = c > 0.0f ? 0.08f + 0.92f * c * c : 0.08f * (1.0f - c * c) + 0.02f;
                const float g = 9.81f / 0.9144f;
                const float w = sqrtf(g * 2.0f * kPi * n / kTile);
                // The height's amplitude: the slope's over n. The turns in one loop, whole, so that it closes.
                wave[y * kN + x] = { sqrtf(-2.0f * logf(u)) * band * way / (n * n), 2.0f * kPi * v,
                                     (std::max)(floorf(w * kLoop / (2.0f * kPi) + 0.5f), 1.0f) };
            }
        std::vector<float> v(static_cast<size_t>(kSq) * kFrames * 4);
        std::vector<Cx> h(kSq), a(kSq), b(kSq);
        double sumS = 0.0, sumC = 0.0;
        for (int f = 0; f < kFrames; ++f)
        {
            if (g_stop.load(std::memory_order_relaxed))
                return 0;
            for (int i = 0; i < kSq; ++i)
            {
                const Wave& q = wave[i];
                const float ph = q.phase - 2.0f * kPi * q.turns * (f + 0.5f) / kFrames;
                h[i] = q.amp > 0.0f ? Cx{ q.amp * cosf(ph), q.amp * sinf(ph) } : Cx{ 0.0f, 0.0f };
            }
            for (int y = 0; y < kN; ++y)
                for (int x = 0; x < kN; ++x)
                {
                    const int i = y * kN + x, m = ((kN - y) % kN) * kN + (kN - x) % kN;
                    // The real part of the sum, as a spectrum: its slopes across and along go through one transform.
                    const Cx s = { 0.5f * (h[i].r + h[m].r), 0.5f * (h[i].i - h[m].i) };
                    const float nx = static_cast<float>(x < kN / 2 ? x : x - kN), ny = static_cast<float>(y < kN / 2 ? y : y - kN);
                    const Cx sx = { -nx * s.i, nx * s.r }, sy = { -ny * s.i, ny * s.r };
                    a[i] = { sx.r - sy.i, sx.i + sy.r };
                    const float n = sqrtf(nx * nx + ny * ny);
                    b[i] = { n * s.r, n * s.i };   // where the water crowds together: the crests
                }
            for (std::vector<Cx>* t : { &a, &b })
            {
                for (int y = 0; y < kN; ++y)
                    Transform(t->data() + y * kN, 1, tw);
                for (int x = 0; x < kN; ++x)
                    Transform(t->data() + x, kN, tw);
            }
            float* o = v.data() + static_cast<size_t>(f) * kSq * 4;
            for (int i = 0; i < kSq; ++i, o += 4)
            {
                o[0] = a[i].r; o[1] = a[i].i; o[2] = 0.0f; o[3] = b[i].r;
                sumS += static_cast<double>(a[i].r) * a[i].r + static_cast<double>(a[i].i) * a[i].i;
                sumC += static_cast<double>(b[i].r) * b[i].r;
            }
        }
        if (g_stop.load(std::memory_order_relaxed))
            return 0;
        const float ks = static_cast<float>(1.0 / sqrt((std::max)(sumS / (static_cast<double>(kSq) * kFrames), 1e-20)));
        const float kc = static_cast<float>(1.0 / sqrt((std::max)(sumC / (static_cast<double>(kSq) * kFrames), 1e-20)));
        for (size_t i = 0; i < v.size(); i += 4)
        {
            v[i] *= ks; v[i + 1] *= ks; v[i + 3] *= kc;
            v[i + 2] = v[i] * v[i] + v[i + 1] * v[i + 1];
        }
        // The levels: across and along the mean of four, and in time every second moment, not a mean: the waves that are left
        // at a level are long and slow, and a mean over time would still the ones that move.
        std::vector<uint16_t> bits;
        bits.reserve(v.size() * 8 / 7 + 64);
        int n = kN, d = kFrames;
        for (int l = 0; l < kLevels; ++l)
        {
            if (g_stop.load(std::memory_order_relaxed))
                return 0;
            for (const float q : v)
                bits.push_back(Half(q));
            if (l + 1 == kLevels)
                break;
            const int n2 = n / 2, d2 = (std::max)(d / 2, 1);
            std::vector<float> w(static_cast<size_t>(n2) * n2 * d2 * 4);
            float* o = w.data();
            for (int f = 0; f < d2; ++f)
                for (int y = 0; y < n2; ++y)
                    for (int x = 0; x < n2; ++x)
                        for (int c = 0; c < 4; ++c)
                        {
                            float s = 0.0f;
                            for (int e = 0; e < 8; ++e)
                            {
                                const int fe = d2 * 2 <= d ? f * 2 + (e >> 2) : 0;
                                s += v[((static_cast<size_t>(fe) * n + y * 2 + ((e >> 1) & 1)) * n + x * 2 + (e & 1)) * 4 + c];
                            }
                            *o++ = s * 0.125f;
                        }
            v.swap(w);
            n = n2;
            d = d2;
        }
        if (g_stop.load(std::memory_order_relaxed))
            return 0;
        g_bits.swap(bits);
        Log("water: the waves' texture worked out in %.0f ms, %.1f MB", (Now() - t0) * 1000.0, g_bits.size() * 2.0 / 1048576.0);
        g_state.store(2, std::memory_order_release);
        return 0;
    }

    bool UploadWaves(IDirect3DDevice9* dev)
    {
        if (!SupportsFormat(dev, D3DUSAGE_QUERY_FILTER, D3DRTYPE_VOLUMETEXTURE, D3DFMT_A16B16G16R16F))
        {
            Log("water: D3DFMT_A16B16G16R16F volume textures unsupported; plain waves stay");
            std::vector<uint16_t>().swap(g_bits);
            return false;
        }
        IDirect3DVolumeTexture9* sys = nullptr;
        auto* d = dev->lpVtbl;
        bool ok = SUCCEEDED(d->CreateVolumeTexture(dev, kN, kN, kFrames, kLevels, 0, D3DFMT_A16B16G16R16F, D3DPOOL_SYSTEMMEM, &sys, nullptr)) &&
                  SUCCEEDED(d->CreateVolumeTexture(dev, kN, kN, kFrames, kLevels, 0, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &g_waves, nullptr));
        const uint16_t* s = g_bits.data();
        for (int l = 0, n = kN, f = kFrames; ok && l < kLevels; ++l, n /= 2, f = (std::max)(f / 2, 1))
        {
            D3DLOCKED_BOX b;
            ok = SUCCEEDED(sys->lpVtbl->LockBox(sys, l, &b, nullptr, 0));
            if (!ok)
                break;
            for (int z = 0; z < f; ++z)
                for (int y = 0; y < n; ++y, s += n * 4)
                    memcpy(static_cast<uint8_t*>(b.pBits) + z * b.SlicePitch + y * b.RowPitch, s, static_cast<size_t>(n) * 8);
            sys->lpVtbl->UnlockBox(sys, l);
        }
        ok = ok && SUCCEEDED(d->UpdateTexture(dev, reinterpret_cast<IDirect3DBaseTexture9*>(sys), reinterpret_cast<IDirect3DBaseTexture9*>(g_waves)));
        SafeRelease(sys);
        if (!ok)
            SafeRelease(g_waves);
        std::vector<uint16_t>().swap(g_bits);
        return ok;
    }

    // --- the ripples ----------------------------------------------------------------------------------
    constexpr int    kMap = 512;            // points a side
    constexpr float  kCellYd = 0.125f;      // yards apart: 64 yards across
    constexpr double kRate = 30.0;          // steps a second: the waves run 2.65 yards a second
    constexpr int    kStamps = 24;
    constexpr int    kQuiet = 300;          // steps after the last body: the water is at rest
    IDirect3DTexture9*           g_map[2] = {};
    IDirect3DPixelShader9*       g_stepPs = nullptr;
    IDirect3DVertexShader9*      g_stepVs = nullptr;
    IDirect3DStateBlock9*        g_stepState = nullptr;
    bool     g_stepTried = false;
    bool     g_running = false, g_cleared = false;
    int      g_cur = 0, g_quiet = 0;
    int      g_origin[2] = {};
    double   g_epoch = 0.0;
    long long g_done = 0;

    const char* kStepVsHlsl = R"HLSL(
float4 gHalf : register(c0);
void main(float4 p : POSITION, out float4 o : POSITION) { o = float4(p.xy + gHalf.xy, 0.5, 1.0); }
)HLSL";
    const char* kStepPsHlsl = R"HLSL(
sampler2D sState : register(s0);   // the height, the height a step before, the churned water
float4 gStep : register(c0);       // how far the window moved, in points; 1 / its points; the stamps in use
float4 gSeg[24]   : register(c1);  // each stamp's way since the last step, in points
float4 gShape[24] : register(c25); // 1 / its radius, its level, 1 held or 0 added, its foam
float4 main(float2 vpos : VPOS) : COLOR0
{
    const float2 at = floor(vpos) + 0.5;
    const float2 uv = (at + gStep.xy) * gStep.z;
    const float  e  = gStep.z;
    const float4 c = tex2Dlod(sState, float4(uv, 0, 0));
    const float4 l = tex2Dlod(sState, float4(uv - float2(e, 0), 0, 0)), r = tex2Dlod(sState, float4(uv + float2(e, 0), 0, 0));
    const float4 u = tex2Dlod(sState, float4(uv - float2(0, e), 0, 0)), d = tex2Dlod(sState, float4(uv + float2(0, e), 0, 0));
    const float2 inw = min(uv, 1.0 - uv) * 16.0;
    const float  edge = saturate(min(inw.x, inw.y));
    float  h = 0.97 * edge * (0.5 * (l.x + r.x + u.x + d.x) - c.y);
    float  was = c.x;
    // The churned water spreads a little and goes in some two seconds.
    float  foam = edge * 0.972 * lerp(c.z, 0.25 * (l.z + r.z + u.z + d.z), 0.12);
    [unroll] for (int i = 0; i < 24; ++i)
    {
        [branch] if (i < gStep.w)
        {
            const float2 ab = gSeg[i].zw - gSeg[i].xy, ap = at - gSeg[i].xy;
            const float  q = dot(ab, ab);
            const float  s = length(ap - ab * (q > 0.0 ? saturate(dot(ap, ab) / q) : 0.0)) * gShape[i].x;
            const float  w = 1.0 - smoothstep(0.20, 0.79, s);
            const float  held = w * gShape[i].z;
            h = lerp(h, gShape[i].y, held) + gShape[i].y * (w - held);
            was = lerp(was, h, held);
            foam = max(foam, gShape[i].w * (1.0 - smoothstep(0.3, 1.1, s)));
        }
    }
    return float4(h, was, foam, 0.0);
}
)HLSL";

    OgBlob* Compile(const char* src, const char* name, const char* profile)
    {
        auto compile = reinterpret_cast<PFN_D3DCompile>(CompilerProc("D3DCompile"));
        OgBlob *code = nullptr, *errs = nullptr;
        if (compile && FAILED(compile(src, strlen(src), name, nullptr, nullptr, "main", profile, 0, 0, &code, &errs)))
        {
            Log("water: %s failed to compile: %s", name, errs ? static_cast<const char*>(errs->lpVtbl->GetBufferPointer(errs)) : "(no message)");
            SafeRelease(code);
        }
        SafeRelease(errs);
        return code;
    }

    bool EnsureStep(IDirect3DDevice9* dev)
    {
        auto* d = dev->lpVtbl;
        if (!g_stepTried)
        {
            g_stepTried = true;
            if (!SupportsFormat(dev, D3DUSAGE_RENDERTARGET, D3DRTYPE_TEXTURE, D3DFMT_A16B16G16R16F))
            {
                Log("water: D3DFMT_A16B16G16R16F render targets unsupported; ripples disabled");
                return false;
            }
            if (OgBlob* c = Compile(kStepVsHlsl, "ripple_vs", "vs_3_0"))
            {
                d->CreateVertexShader(dev, static_cast<const DWORD*>(c->lpVtbl->GetBufferPointer(c)), &g_stepVs);
                SafeRelease(c);
            }
            if (OgBlob* c = Compile(kStepPsHlsl, "ripple_ps", "ps_3_0"))
            {
                d->CreatePixelShader(dev, static_cast<const DWORD*>(c->lpVtbl->GetBufferPointer(c)), &g_stepPs);
                SafeRelease(c);
            }
            for (auto*& m : g_map)
                if (FAILED(d->CreateTexture(dev, kMap, kMap, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &m, nullptr)))
                    m = nullptr;
            if (FAILED(d->CreateStateBlock(dev, D3DSBT_ALL, &g_stepState)))
                g_stepState = nullptr;
            g_cleared = false;
            if (!g_stepVs || !g_stepPs || !g_map[0] || !g_map[1] || !g_stepState)
                Log("water: the ripples' waves could not be made: none");
        }
        return g_stepVs && g_stepPs && g_map[0] && g_map[1] && g_stepState;
    }

    bool Target(IDirect3DDevice9* dev, IDirect3DTexture9* t)
    {
        IDirect3DSurface9* s = nullptr;
        if (FAILED(t->lpVtbl->GetSurfaceLevel(t, 0, &s)))
            return false;
        const bool ok = SUCCEEDED(dev->lpVtbl->SetRenderTarget(dev, 0, s));
        SafeRelease(s);
        return ok;
    }

    // The four sizes: their share of the first, which way each runs (the swell's way, 45 degrees, and off it to either side)
    // as the shader has it too.
    constexpr float kShare[4] = { 1.0f, 0.36f, 0.13f, 0.048f };
    constexpr float kWay[4] = { 0.7854f, 0.2354f, 1.2854f, 0.6354f };
}

IDirect3DVolumeTexture9* WaterWaveTexture(IDirect3DDevice9* dev)
{
    int none = 0;
    if (g_state.compare_exchange_strong(none, 1))
    {
        g_stop.store(false, std::memory_order_relaxed);
        g_thread = CreateThread(nullptr, 0, BuildWaves, nullptr, 0, nullptr);
        if (!g_thread)
            BuildWaves(nullptr);
    }
    if (g_state.load(std::memory_order_acquire) == 2)
    {
        if (g_thread)
        {
            WaitForSingleObject(g_thread, INFINITE);
            CloseHandle(g_thread);
            g_thread = nullptr;
        }
        g_state.store(UploadWaves(dev) ? 3 : 4, std::memory_order_release);
        if (g_state.load(std::memory_order_relaxed) == 4)
            Log("water: the waves' texture could not be made: the plain waves stay");
    }
    return g_state.load(std::memory_order_acquire) == 3 ? g_waves : nullptr;
}

int WaterRipplesDue(double now)
{
    if (!g_running || now < g_epoch)
    {
        g_running = true;
        g_epoch = now;
        g_done = 0;
        return 0;
    }
    const long long due = static_cast<long long>(floor((now - g_epoch) * kRate)) - g_done;
    if (due <= 0)
        return 0;
    g_done += due;
    return static_cast<int>((std::min)(due, 3LL));   // after a hitch the rest is let go
}

void WaterRippleStep(IDirect3DDevice9* dev, const float cam[3], const RippleStamp* stamps, int count)
{
    if (count == 0 && (g_quiet >= kQuiet || !g_cleared))
    {
        g_quiet = kQuiet;
        return;
    }
    if (!EnsureStep(dev))
        return;
    auto* d = dev->lpVtbl;
    const int want[2] = { static_cast<int>(floorf(cam[0] / kCellYd)) - kMap / 2, static_cast<int>(floorf(cam[1] / kCellYd)) - kMap / 2 };
    int shift[2] = { want[0] - g_origin[0], want[1] - g_origin[1] };
    const bool fresh = !g_cleared || g_quiet >= kQuiet || abs(shift[0]) >= kMap || abs(shift[1]) >= kMap;
    if (fresh)
        shift[0] = shift[1] = 0;
    g_origin[0] = want[0];
    g_origin[1] = want[1];
    float k[49 * 4] = {};
    int used = 0;
    for (int i = 0; i < count && used < kStamps; ++i)
    {
        const RippleStamp& s = stamps[i];
        const float r = s.radius / kCellYd;
        float p[4];
        for (int a = 0; a < 2; ++a)
        {
            p[a]     = static_cast<float>(s.from[a] / static_cast<double>(kCellYd) - g_origin[a]);
            p[a + 2] = static_cast<float>(s.to[a] / static_cast<double>(kCellYd) - g_origin[a]);
        }
        if (r <= 0.0f || p[2] < -r || p[3] < -r || p[2] > kMap + r || p[3] > kMap + r)
            continue;
        memcpy(k + 4 + used * 4, p, sizeof(p));
        const float shape[4] = { 1.0f / r, s.level, s.held ? 1.0f : 0.0f, s.foam };
        memcpy(k + 100 + used * 4, shape, sizeof(shape));
        ++used;
    }
    k[0] = static_cast<float>(shift[0]);
    k[1] = static_cast<float>(shift[1]);
    k[2] = 1.0f / kMap;
    k[3] = static_cast<float>(used);

    IDirect3DSurface9 *rt = nullptr, *ds = nullptr;
    if (FAILED(d->GetRenderTarget(dev, 0, &rt)) || !rt)
        return;
    d->GetDepthStencilSurface(dev, &ds);
    D3DVIEWPORT9 vp = {};
    d->GetViewport(dev, &vp);
    g_stepState->lpVtbl->Capture(g_stepState);
    d->SetDepthStencilSurface(dev, nullptr);
    if (fresh)
    {
        for (auto* m : g_map)
            if (Target(dev, m))
                d->Clear(dev, 0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0);
        g_cleared = true;
    }
    if (Target(dev, g_map[1 - g_cur]))
    {
        const DWORD st[][2] = { { D3DRS_ZENABLE, 0 }, { D3DRS_ZWRITEENABLE, 0 }, { D3DRS_ALPHATESTENABLE, 0 }, { D3DRS_ALPHABLENDENABLE, 0 },
            { D3DRS_SEPARATEALPHABLENDENABLE, 0 }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_STENCILENABLE, 0 }, { D3DRS_SCISSORTESTENABLE, 0 },
            { D3DRS_COLORWRITEENABLE, 15 }, { D3DRS_SRGBWRITEENABLE, 0 }, { D3DRS_FOGENABLE, 0 }, { D3DRS_CLIPPLANEENABLE, 0 },
            { D3DRS_FILLMODE, D3DFILL_SOLID } };
        for (const auto& s : st)
            d->SetRenderState(dev, static_cast<D3DRENDERSTATETYPE>(s[0]), s[1]);
        const DWORD ss[][2] = { { D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP }, { D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP }, { D3DSAMP_MAGFILTER, D3DTEXF_POINT },
            { D3DSAMP_MINFILTER, D3DTEXF_POINT }, { D3DSAMP_MIPFILTER, D3DTEXF_NONE }, { D3DSAMP_SRGBTEXTURE, 0 } };
        for (const auto& s : ss)
            d->SetSamplerState(dev, 0, static_cast<D3DSAMPLERSTATETYPE>(s[0]), s[1]);
        d->SetTexture(dev, 0, reinterpret_cast<IDirect3DBaseTexture9*>(g_map[g_cur]));
        d->SetVertexShader(dev, g_stepVs);
        d->SetPixelShader(dev, g_stepPs);
        d->SetPixelShaderConstantF(dev, 0, k, 49);
        const float half[4] = { -1.0f / kMap, 1.0f / kMap, 0.0f, 0.0f };
        d->SetVertexShaderConstantF(dev, 0, half, 1);
        d->SetFVF(dev, D3DFVF_XYZ);
        const float q[4][3] = { { -1, 1, 0 }, { 1, 1, 0 }, { -1, -1, 0 }, { 1, -1, 0 } };
        d->DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof(q[0]));
        g_cur = 1 - g_cur;
    }
    d->SetTexture(dev, 0, nullptr);
    d->SetRenderTarget(dev, 0, rt);
    d->SetDepthStencilSurface(dev, ds);
    g_stepState->lpVtbl->Apply(g_stepState);
    d->SetViewport(dev, &vp);
    SafeRelease(rt);
    SafeRelease(ds);
    g_quiet = used ? 0 : g_quiet + 1;
}

IDirect3DTexture9* WaterRippleTexture()
{
    return g_running && g_cleared && g_quiet < kQuiet ? g_map[g_cur] : nullptr;
}

void WaterFieldConstants(const float cam[3], double now, float scale, float out[7 * 4])
{
    for (int i = 0; i < 4; ++i)
    {
        // In doubles, and only the part of a tile left over: far from the map's middle a float loses the small waves.
        const double size = kTile * 0.5 * scale * kShare[i], loop = kLoop * sqrt(0.5 * scale * kShare[i]);
        const double c = cos(kWay[i]), s = sin(kWay[i]);
        const double u = (cam[0] * c + cam[1] * s) / size, v = (cam[1] * c - cam[0] * s) / size, t = now / loop + i * 0.37;
        out[i] = static_cast<float>(t - floor(t));
        out[4 + i] = static_cast<float>(1.0 / size);
        out[8 + i * 2] = static_cast<float>(u - floor(u));
        out[9 + i * 2] = static_cast<float>(v - floor(v));
    }
    const double ext = kMap * static_cast<double>(kCellYd);
    out[16] = static_cast<float>((cam[0] - g_origin[0] * static_cast<double>(kCellYd)) / ext);
    out[17] = static_cast<float>((cam[1] - g_origin[1] * static_cast<double>(kCellYd)) / ext);
    out[18] = static_cast<float>(1.0 / ext);
    out[19] = 1.0f / kMap;
    // Between two steps the shader goes from the height before to the height now.
    const double at = (now - g_epoch) * kRate - static_cast<double>(g_done);
    out[20] = static_cast<float>((std::min)((std::max)(at, 0.0), 1.0));
    out[21] = WaterRippleTexture() ? 1.0f : 0.0f;
    out[22] = out[23] = 0.0f;
    out[24] = out[25] = out[26] = out[27] = 0.0f;
}

void WaterFieldReset()
{
    SafeRelease(g_waves);
    const int st = g_state.load(std::memory_order_acquire);
    if (st == 3 || st == 4)
        g_state.store(0, std::memory_order_release);   // made again: 10 MB is not kept for a reset that seldom comes
    SafeRelease(g_map[0]);
    SafeRelease(g_map[1]);
    SafeRelease(g_stepPs);
    SafeRelease(g_stepVs);
    SafeRelease(g_stepState);
    g_stepTried = g_running = g_cleared = false;
    g_quiet = 0;
}

void WaterFieldDetach()
{
    g_stop.store(true, std::memory_order_relaxed);
    if (g_thread)
    {
        WaitForSingleObject(g_thread, INFINITE);
        CloseHandle(g_thread);
        g_thread = nullptr;
    }
    WaterFieldReset();
    std::vector<uint16_t>().swap(g_bits);
    g_state.store(0, std::memory_order_release);
    g_stop.store(false, std::memory_order_relaxed);
}

void WaterFieldShaderList()
{
    ShaderPrecompile("ripple_vs", kStepVsHlsl, "vs_3_0");
    ShaderPrecompile("ripple_ps", kStepPsHlsl, "ps_3_0");
}
