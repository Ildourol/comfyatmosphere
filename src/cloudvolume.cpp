// cloudvolume (2026-12-27): clouds with a body, lit by the sun through it.
//
// A map of the whole sky above the horizon (a paraboloid: the zenith in the middle, the horizon the unit circle, where it
// is finest) holds what a march through the cloud layer found: how much of the sun reaches what is seen, how high in the
// cloud that is, how far away, and how solid. The colours are given when it is drawn, so a sunset does not wait for it.
// A sixty-fourth of the next map is marched each frame, from one moment's wind; the sky shows the two maps before it,
// one fading into the other, each moved along the wind to where it would be now. Looking round costs nothing more, and
// the march's cost does not depend on the screen.
//
// The shape: the cover is the noise the cumulus style reads, at the same sizes and wind, so the shade on the land
// (land.cpp) is these clouds'. Where the noise stands over the threshold a column rises from a flat base, higher the more
// it stands over it, and puffs of three sizes from a small 3D noise carve it: round and firm at its top, torn to wisps at
// its foot. The light: what the sun's way through the cloud leaves, with the light that was scattered on the way (three
// sums of Beer's law), a dark foot under a thick cloud, and more of it when looking toward the sun. The erosion of the
// edges about the detail's mean when drawn follows WarcraftXL's clouds by iThorgrim, by way of the Benilla forks.
#define CINTERFACE
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d9.h>

#include "cloudvolume.h"
#include "cloudnoise.h"
#include "clouds.h"
#include "common.h"
#include "config.h"
#include "shadercache.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace
{
    // The map's side (4096, or 2048 with Cloud Resolution under 75%), made a part of 256 x 256 a frame.
    constexpr int kPart = 256, kFillParts = 12;   // ...and this many a frame while there is none yet
    int g_size = 4096, g_side = 16, g_parts = 256;
    bool g_cappedAt2048 = false;   // set if 4096x4096x3 (192 MB) failed allocation on 32-bit x86 VA pressure

    const char* kMarchHlsl = R"HLSL(
// The field and its light follow friends-graphics' VolumetricClouds.cpp (kasperfriend, with permission).
sampler2D sNoise  : register(s0);
sampler3D sShape  : register(s1);
sampler3D sDetail : register(s2);
float4 gL0  : register(c0);    // the billows' and the cover's layers: xy offset, z 1 / size
float4 gL1  : register(c1);
float4 gL3  : register(c2);
float4 gC   : register(c3);    // the base's height, the layer's thickness, the cover, the silver edge toward the sun
float4 gSun : register(c4);    // to the sun, w the powder
float4 gS   : register(c5);    // the shape: xy offset, z 1 / its size, w the height's
float4 gD   : register(c6);    // the detail: xy offset, z 1 / its size, w how deep it carves
float4 gK   : register(c8);    // x the map's side, y the cover's start
float4 gX   : register(c7);    // x the extinction a yard, y the light's share of it, z how round they are, w the light's step
float Cover(float2 p, out float big)
{
    float a = tex2Dlod(sNoise, float4(p * gL0.z + gL0.xy, 0, 4.2)).r;
    float b = tex2Dlod(sNoise, float4(p * gL1.z + gL1.xy, 0, 4.2)).g;
    big = tex2Dlod(sNoise, float4(p * gL3.z + gL3.xy, 0, 1.0)).a;
    float over = a * 0.62 + b * 0.38 - (1.0 - max(0.0, gC.z + (big - 0.5) * 0.6));
    // gK.y is set so that as much of the sky is covered as Cloud Cover gave before these shapes (build-testing, cov.sh).
    return saturate(gK.y + over * 2.4);
}
// A flat sheet, a cumulus with a flat foot and a round top, a tower.
float Gradient(float h, float type)
{
    float stratus = saturate(h * 14.2857) * saturate((0.32 - h) * 8.3333);
    float cumulus = saturate((h - 0.03) * 7.0) * saturate((0.96 - h) * 2.6316);
    float tower   = saturate((h - 0.03) * 7.1429) * saturate((1.0 - h) * 5.5556);
    return stratus * saturate(1.0 - type * 2.0) + cumulus * saturate(1.0 - abs(type - 0.5) * 2.0) + tower * saturate(type * 2.0 - 1.0);
}
float Density(float2 p, float h, float erosion)
{
    float big;
    float cov = Cover(p, big);
    float top = lerp(0.45, 1.0, sqrt(saturate((cov - gK.y) / 0.55)));   // high in its middle, low at its rim: a dome, not a pillar
    float g = h < top ? Gradient(h / top, saturate(0.22 + 0.55 * big * cov + gX.z * 0.25)) : 0.0;
    [branch] if (cov * g <= 0.0)
        return 0.0;
    float4 s = tex3Dlod(sShape, float4(p * gS.z + gS.xy, h * gS.w, 0));
    float  fbm = s.g * 0.625 + s.b * 0.25 + s.a * 0.125;
    float  d = saturate((s.r - fbm + 1.0) / max(2.0 - fbm, 1e-4)) * g;
    d = saturate((d - 1.0 + cov) / max(cov, 1e-4)) * (0.45 + 0.55 * cov);
    [branch] if (d <= 0.0)
        return 0.0;
    [branch] if (erosion > 0.0)
    {
        // Shreds at the foot, billows at the top; the inside stays whole.
        float3 n = tex3Dlod(sDetail, float4(p * gD.z + gD.xy, h * gC.y * gD.z, 0)).rgb;
        float3 m = tex3Dlod(sDetail, float4(p * gD.z * 3.1 + gD.xy * 3.0, h * gC.y * gD.z * 3.1, 0)).rgb;   // and finer
        float  f = n.r * 0.46 + n.g * 0.20 + m.r * 0.22 + m.g * 0.12;
        float  eroded = saturate((d - lerp(1.0 - f, f, saturate(h * 4.0)) * erosion * (1.0 - d * 0.7)) / max(1.0 - erosion, 0.08));
        d = lerp(d, eroded, saturate(h * 10.0));
    }
    return d * lerp(0.45, 1.25, saturate(h * 1.4)) * gX.x;
}
float HG(float c, float g) { return (1.0 - g * g) * pow(max(1.0 + g * g - 2.0 * g * c, 1e-4), -1.5); }
float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float2 q = uv * 2.0 - 1.0;
    float  r2 = dot(q, q);
    [branch] if (r2 > 1.03)
        return 0.0;
    float3 dir = float3(2.0 * q, 1.0 - r2) / (1.0 + r2);
    float  dz  = max(dir.z + 0.045, 0.045);   // the layer bends down to the horizon
    float  t = gC.x / dz, end = min((gC.x + gC.y) / dz, t + gC.y * 7.0);
    const float start = t;
    float  c = dot(dir, gSun.xyz);
    float  one = min(lerp(HG(c, 0.78), HG(c, -0.32), 0.35) + gC.w * pow(max(saturate(c), 1e-6), 24.0), 6.0);
    float3 phase = float3(one, lerp(1.0, one, 0.55), lerp(1.0, one, 0.3025));
    const float N = 96.0;
    float  least = max(gC.y / 60.0, (end - t) / (N * 0.8));
    t += (0.5 + (frac(52.9829189 * frac(dot(uv * gK.x, float2(0.06711056, 0.00583715)))) - 0.5) * 0.25) * least;
    float  trans = 1.0, light = 0.0, high = 0.0, dist = 0.0, mode = -1.0;   // mode < 0: long steps, looking for a cloud
    [loop] for (int i = 0; i < 96; ++i)
    {
        [branch] if (t >= end || trans < 0.01)
            break;
        float  stp = min(least, end - t);
        float2 p = dir.xy * t;
        float  h = saturate((t * dz - gC.x) / gC.y);
        float  den = Density(p, h, mode < 0.0 ? 0.0 : gD.w);
        [branch] if (mode < 0.0)
        {
            [flatten] if (den > 0.0) { mode = 0.0; t = max(start, t - stp * 2.0); }
            else t += stp * 2.0;
        }
        else
        {
            [branch] if (den <= 0.0)
            {
                mode += 1.0;
                [flatten] if (mode > 5.0) mode = -1.0;
            }
            else
            {
                mode = 0.0;
                float tau = 0.0;
                [loop] for (int j = 0; j < 6; ++j)
                {
                    float last = j > 4 ? 1.0 : 0.0;   // the last far off: a tower there shades too
                    float3 o = gSun.xyz * (gX.w * (last > 0.5 ? 11.0 : j + 0.5));
                    float  hh = h + o.z / gC.y;
                    [branch] if (hh < 1.0)
                        tau += Density(p + o.xy, hh, 0.0) * (1.0 + 2.0 * last);
                }
                tau *= gX.w * gX.y;
                float energy = phase.x * exp(-tau) + 0.92 * phase.y * exp(-tau * 0.6) + 0.8464 * phase.z * exp(-tau * 0.36);
                energy *= lerp(1.0, 1.0 - exp(-den * 18.0 / gX.x * 0.022), gSun.w * saturate(c * 0.5 + 0.5));
                float a = trans * (1.0 - exp(-den * stp));
                light += a * energy;
                high  += a * pow(max(h, 1e-6), 0.7);
                dist  += a * t;
                trans -= a;
            }
            t += stp;
        }
    }
    float seen = 1.0 - trans, k = 1.0 / max(seen, 1e-4);
    return float4(sqrt(saturate(light * k * 0.25)), high * k, saturate(dist * k / 60000.0), saturate(seen * 1.01));
}
)HLSL";

    const char* kDrawHlsl = R"HLSL(
sampler2D sA : register(s0);
sampler2D sB : register(s1);
sampler2D sNoise : register(s2);
float4 gInv0 : register(c0);
float4 gInv1 : register(c1);
float4 gInv2 : register(c2);
float4 gInv3 : register(c3);
float4 gSun   : register(c4);   // to the sun; w the opacity
float4 gLit   : register(c5);   // w how far B has faded in
float4 gShade : register(c6);   // w the rain
float4 gHaze  : register(c7);   // the horizon's colour, w 1 / the yards
float4 gMove  : register(c8);   // what the wind has moved each map since, yards over the base's height
float4 gM     : register(c9);   // x the horizon's sine, y 1 / the detail's size (over the height), zw its offset
float4 gStyle : register(c10);  // x the glow toward the sun, y the shading's strength, z cel shading, w its bands' softness
float4 gSoft  : register(c11);  // x how soft the edges are, y the storm's darkness, z 1 / the map's side
// The map is larger on the screen than its texels, each marched from its own place: four taps smooth both.
float4 Soft(sampler2D s, float2 u)
{
    const float o = 0.6 * gSoft.z;
    return (tex2Dlod(s, float4(u + float2(-o, -o * 0.4), 0, 0)) + tex2Dlod(s, float4(u + float2(o * 0.4, -o), 0, 0))
          + tex2Dlod(s, float4(u + float2(o, o * 0.4), 0, 0)) + tex2Dlod(s, float4(u + float2(-o * 0.4, o), 0, 0))) * 0.25;
}
float4 Map(sampler2D s, float2 p)
{
    // p: the point on the layer's base over its height; back to the direction it is seen in, and to the map.
    float r = length(p);
    float z = 1.0 / sqrt(1.0 + r * r);
    float up = max(z - 0.045 * (1.0 - z), 0.0);
    float3 d = normalize(float3(p * z, up));
    return tex2Dlod(s, float4(d.xy / (1.0 + d.z) * 0.5 + 0.5, 0, 0));
}
float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float4 h = (uv.x * 2.0 - 1.0) * gInv0 + (1.0 - uv.y * 2.0) * gInv1 + 0.5 * gInv2 + gInv3;
    float3 d = normalize(h.xyz / h.w);
    float  fade = smoothstep(0.0, gM.x, d.z);
    [branch] if (fade <= 0.0)
        return 0.0;
    // Where this line meets the layer; near the horizon the wind's move there would be less than a texel: left out.
    float2 q = d.xy / (1.0 + d.z);
    float  near = smoothstep(0.06, 0.16, d.z);
    float  dz = max(d.z, 0.05);
    float2 mv = near / (1.0 + d.z) * dz;
    float2 ua = (q + (gMove.xy - d.xy * dot(gMove.xy, d.xy) * 0.5) * mv) * 0.5 + 0.5;
    float2 ub = (q + (gMove.zw - d.xy * dot(gMove.zw, d.xy) * 0.5) * mv) * 0.5 + 0.5;
    float4 m = lerp(Soft(sA, ua), Soft(sB, ub), gLit.w);
    [branch] if (m.a < 0.004)
        return 0.0;
    // The edges eaten finer than the map holds, about the detail's mean: the cover stays what it was.
    float2 p = d.xy / dz * gM.y + gM.zw;
    float  n = tex2D(sNoise, p).g * 0.6 + tex2D(sNoise, p * 2.7).b * 0.4;
    float  a = saturate(m.a + (n - 0.5) * 1.1 * m.a * (1.0 - m.a) * 2.0 * near);
    a = smoothstep(0.0, lerp(0.55, 1.20, gSoft.x), a);
    float  sun = pow(max(m.r * m.r * 4.0 * (0.94 + 0.12 * n), 1e-4), gStyle.y);
    [flatten] if (gStyle.z > 0.5)
        sun = (smoothstep(0.45 - gStyle.w, 0.45 + gStyle.w, sun) + smoothstep(1.0 - gStyle.w, 1.0 + gStyle.w, sun)) * 0.55;
    // The sun's light, and the sky's: most of it from above, a darker foot.
    // White where the sun falls: the sky's colour is the shaded side's, not laid over the light.
    // Rolled off, so the clouds round the sun keep their billows instead of burning out to one white.
    float  lit = (1.0 - exp(-2.1 * pow(max(sun, 1e-6), 1.7))) * lerp(0.74, 1.0, m.g);
    float3 col = gLit.rgb * lit * 0.98 + gShade.rgb * lerp(0.56, 1.04, m.g) * (1.0 - 0.60 * lit);
    float  hz = saturate(m.b * 60000.0 * gHaze.w);
    hz *= hz;
    col = lerp(col, gHaze.rgb, hz * 0.8);
    col *= 1.0 - gShade.w * gSoft.y * (0.42 + 0.50 * saturate(1.0 - sun));
    col = col / max(1.0, max(col.r, max(col.g, col.b)));
    a *= gSun.w * fade * (1.0 - hz * 0.5);
    return float4(col * a, a);
}
)HLSL";

    template <typename T> void SafeRelease(T*& p)
    {
        if (p) { p->lpVtbl->Release(p); p = nullptr; }
    }

    struct Map
    {
        IDirect3DTexture9* tex = nullptr;
        double at[2] = {};    // the camera less the wind when it was begun
        float  layer[3][4] = {};
    };
    Map    g_maps[3];         // shown first, shown next, being made
    int    g_tile = -1;       // the next part; -1: nothing made yet
    bool   g_tried = false, g_failed = false, g_filling = false;
    double g_lastAt[2] = {};
    IDirect3DPixelShader9* g_march = nullptr;
    IDirect3DVolumeTexture9 *g_shape = nullptr, *g_detail = nullptr;
    constexpr double kShapeSpan = 1500.0, kDetailSpan = 260.0;   // yards they repeat over
    cloudnoise::Volume3D g_bits[2];
    std::atomic<int>  g_noiseState{ 0 };    // 0 not asked, 1 being made, 2 made
    std::atomic<bool> g_noiseStop{ false };
    HANDLE            g_noiseThread = nullptr;

    DWORD WINAPI BuildNoise(void*)
    {
        const double t = Now();
        cloudnoise::Volume3D shape = cloudnoise::GenerateShape(64, &g_noiseStop);
        if (g_noiseStop.load(std::memory_order_acquire) || !shape.size)
        {
            g_noiseState.store(0, std::memory_order_release);
            return 0;
        }
        cloudnoise::Volume3D detail = cloudnoise::GenerateDetail(32, &g_noiseStop);
        if (g_noiseStop.load(std::memory_order_acquire) || !detail.size)
        {
            g_noiseState.store(0, std::memory_order_release);
            return 0;
        }
        g_bits[0] = std::move(shape);
        g_bits[1] = std::move(detail);
        Log("clouds: the volumetric clouds' noise made in %.0f ms", (Now() - t) * 1000.0);
        g_noiseState.store(2, std::memory_order_release);
        return 0;
    }

    bool MakeVolume(IDirect3DDevice9* dev, const cloudnoise::Volume3D& v, IDirect3DVolumeTexture9** out)
    {
        const UINT n = static_cast<UINT>(v.size);
        if (!n || FAILED(dev->lpVtbl->CreateVolumeTexture(dev, n, n, n, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, out, nullptr)))
            return false;
        D3DLOCKED_BOX b;
        if (FAILED((*out)->lpVtbl->LockBox(*out, 0, &b, nullptr, 0)))
        {
            SafeRelease(*out);
            return false;
        }
        const uint8_t* s = v.rgba.data();
        for (UINT z = 0; z < n; ++z)
            for (UINT y = 0; y < n; ++y)
            {
                uint8_t* d = static_cast<uint8_t*>(b.pBits) + z * b.SlicePitch + y * b.RowPitch;
                for (UINT x = 0; x < n; ++x, s += 4, d += 4)
                {
                    d[0] = s[2]; d[1] = s[1]; d[2] = s[0]; d[3] = s[3];
                }
            }
        (*out)->lpVtbl->UnlockBox(*out, 0);
        return true;
    }

    bool MakeNoise3D(IDirect3DDevice9* dev)
    {
        if (g_noiseStop.load(std::memory_order_acquire))
            return false;
        int none = 0;
        if (g_noiseState.compare_exchange_strong(none, 1))
        {
            if (HANDLE t = CreateThread(nullptr, 0, BuildNoise, nullptr, 0, nullptr))
            {
                SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL);
                g_noiseThread = t;
            }
            else
                BuildNoise(nullptr);
        }
        if (g_noiseState.load(std::memory_order_acquire) != 2)
            return false;
        if (g_noiseThread && WaitForSingleObject(g_noiseThread, 0) == WAIT_OBJECT_0)
        {
            CloseHandle(g_noiseThread);
            g_noiseThread = nullptr;
        }
        return (g_shape || MakeVolume(dev, g_bits[0], &g_shape)) && (g_detail || MakeVolume(dev, g_bits[1], &g_detail));
    }
    IDirect3DPixelShader9* g_draw = nullptr;
    unsigned g_full = 0;

    IDirect3DPixelShader9* Make(IDirect3DDevice9* dev, const char* src, const char* name)
    {
        auto compile = reinterpret_cast<PFN_D3DCompile>(CompilerProc("D3DCompile"));
        OgBlob* code = nullptr;
        OgBlob* errs = nullptr;
        IDirect3DPixelShader9* out = nullptr;
        if (compile && SUCCEEDED(compile(src, strlen(src), name, nullptr, nullptr, "main", "ps_3_0", 0, 0, &code, &errs)) && code)
            dev->lpVtbl->CreatePixelShader(dev, static_cast<const DWORD*>(code->lpVtbl->GetBufferPointer(code)), &out);
        else
            Log("clouds: %s failed to compile: %s", name,
                errs ? static_cast<const char*>(errs->lpVtbl->GetBufferPointer(errs)) : "(no message)");
        if (code) code->lpVtbl->Release(code);
        if (errs) errs->lpVtbl->Release(errs);
        return out;
    }

    bool TryCreateMaps(IDirect3DDevice9* dev, int size)
    {
        bool ok = true;
        for (Map& m : g_maps)
            ok = ok && SUCCEEDED(dev->lpVtbl->CreateTexture(dev, size, size, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                                                            D3DPOOL_DEFAULT, &m.tex, nullptr));
        if (!ok)
        {
            for (Map& m : g_maps)
                SafeRelease(m.tex);
        }
        return ok;
    }

    bool Ensure(IDirect3DDevice9* dev)
    {
        if (g_tried)
            return !g_failed;
        g_tried = true;
        g_march = Make(dev, kMarchHlsl, "cloudvolume_march_ps");
        g_draw  = Make(dev, kDrawHlsl, "cloudvolume_ps");
        bool ok = g_march && g_draw;
        if (ok && !TryCreateMaps(dev, g_size))
        {
            // Three 4096x4096 A8R8G8B8 render targets cost 192 MB VRAM and can exhaust 32-bit x86 VA space;
            // fall back cleanly to 2048x2048 (48 MB total) and stay capped for this session.
            if (g_size > 2048)
            {
                Log("clouds: volumetric maps %dx%dx3 (192 MB) failed, falling back to 2048x2048", g_size, g_size);
                g_size = 2048;
                g_side = g_size / kPart;
                g_parts = g_side * g_side;
                g_cappedAt2048 = true;
                ok = TryCreateMaps(dev, g_size);
            }
            else
                ok = false;
        }
        g_failed = !ok;
        Log("clouds: the volumetric clouds' maps %s (%dx%d)", ok ? "made" : "could not be made", g_size, g_size);
        return ok;
    }

    struct Vertex { float x, y, z, u, v; };

    // Parts from..to of the map being made.
    void March(IDirect3DDevice9* dev, IDirect3DVertexShader9* vs, const CloudCoverNow& cover, const CloudVolumeLook& look,
               int from, int to)
    {
        auto* d = dev->lpVtbl;
        Map& m = g_maps[2];
        IDirect3DSurface9 *rt = nullptr, *ds = nullptr, *mine = nullptr;
        d->GetRenderTarget(dev, 0, &rt);
        d->GetDepthStencilSurface(dev, &ds);
        D3DVIEWPORT9 vp;
        d->GetViewport(dev, &vp);
        DWORD mask = 0, blend = 0;
        d->GetRenderState(dev, D3DRS_COLORWRITEENABLE, &mask);
        d->GetRenderState(dev, D3DRS_ALPHABLENDENABLE, &blend);
        if (SUCCEEDED(m.tex->lpVtbl->GetSurfaceLevel(m.tex, 0, &mine)))
        {
            for (DWORD s = 1; s < 3; ++s)
            {
                d->SetTexture(dev, s, reinterpret_cast<IDirect3DBaseTexture9*>(s == 1 ? g_shape : g_detail));
                for (D3DSAMPLERSTATETYPE a : { D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV, D3DSAMP_ADDRESSW })
                    d->SetSamplerState(dev, s, a, D3DTADDRESS_WRAP);
                d->SetSamplerState(dev, s, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
                d->SetSamplerState(dev, s, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
                d->SetSamplerState(dev, s, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
                d->SetSamplerState(dev, s, D3DSAMP_SRGBTEXTURE, 0);
            }
            d->SetDepthStencilSurface(dev, nullptr);
            d->SetRenderTarget(dev, 0, mine);
            d->SetRenderState(dev, D3DRS_COLORWRITEENABLE, 0xF);
            d->SetRenderState(dev, D3DRS_ALPHABLENDENABLE, FALSE);
            d->SetTexture(dev, 0, reinterpret_cast<IDirect3DBaseTexture9*>(cover.noise));
            d->SetSamplerState(dev, 0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
            d->SetSamplerState(dev, 0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
            d->SetVertexShader(dev, vs);
            d->SetPixelShader(dev, g_march);
            float pc[9 * 4] = {};
            memcpy(pc, m.layer, 48);
            pc[12] = cover.height; pc[13] = look.thickness; pc[14] = cover.cover; pc[15] = 0.55f * look.glow;
            memcpy(pc + 16, look.sun, 12);
            const float up = (std::max)(pc[18], 0.08f), len = sqrtf(pc[16] * pc[16] + pc[17] * pc[17] + up * up);
            pc[16] /= len; pc[17] /= len; pc[18] = up / len;
            pc[19] = 0.70f;
            for (int i = 0; i < 2; ++i)
            {
                pc[20 + i] = static_cast<float>(m.at[i] / kShapeSpan - floor(m.at[i] / kShapeSpan));
                pc[24 + i] = static_cast<float>(m.at[i] / kDetailSpan - floor(m.at[i] / kDetailSpan));
            }
            pc[22] = static_cast<float>(1.0 / kShapeSpan);
            pc[23] = static_cast<float>(look.thickness * 1.3 / kShapeSpan);
            pc[26] = static_cast<float>(1.0 / kDetailSpan);
            pc[27] = std::clamp(0.80f * look.detail, 0.0f, 0.95f);
            pc[28] = 0.022f * look.density; pc[29] = 0.55f; pc[30] = look.puffiness; pc[31] = look.thickness * 0.07f;
            pc[32] = static_cast<float>(g_size); pc[33] = 0.17f;
            d->SetPixelShaderConstantF(dev, 0, pc, 9);
            const float half[4] = { -1.0f / g_size, 1.0f / g_size, 0.0f, 0.0f };
            d->SetVertexShaderConstantF(dev, 0, half, 1);
            d->SetFVF(dev, D3DFVF_XYZ | D3DFVF_TEX1);
            for (int t = from; t < to; ++t)
            {
                const float s = 1.0f / g_side, u0 = (t % g_side) * s, v0 = (t / g_side) * s, u1 = u0 + s, v1 = v0 + s;
                const Vertex q[4] = { { u0 * 2 - 1, 1 - v0 * 2, 0, u0, v0 }, { u1 * 2 - 1, 1 - v0 * 2, 0, u1, v0 },
                                      { u0 * 2 - 1, 1 - v1 * 2, 0, u0, v1 }, { u1 * 2 - 1, 1 - v1 * 2, 0, u1, v1 } };
                d->DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof(Vertex));
            }
            mine->lpVtbl->Release(mine);
        }
        d->SetRenderTarget(dev, 0, rt);
        d->SetDepthStencilSurface(dev, ds);
        d->SetViewport(dev, &vp);
        d->SetRenderState(dev, D3DRS_COLORWRITEENABLE, mask);
        d->SetRenderState(dev, D3DRS_ALPHABLENDENABLE, blend);
        SafeRelease(rt);
        SafeRelease(ds);
    }

    void Begin(const CloudCoverNow& cover, const double at[2])
    {
        g_maps[2].at[0] = at[0];
        g_maps[2].at[1] = at[1];
        memcpy(g_maps[2].layer, cover.layer, sizeof(g_maps[2].layer));
        g_tile = 0;
    }

    void Turn()
    {
        const Map old = g_maps[0];
        g_maps[0] = g_maps[1];
        g_maps[1] = g_maps[2];
        g_maps[2] = old;
    }
}

bool CloudVolumeDraw(IDirect3DDevice9* dev, IDirect3DVertexShader9* vs, const D3DMATRIX& inv, const CloudCoverNow& cover,
                     const CloudVolumeLook& look, UINT w, UINT h, float quadZ)
{
    const int size = (look.fine && !g_cappedAt2048) ? 4096 : 2048;
    if (size != g_size)
    {
        CloudVolumeReset();
        g_size = size;
        g_side = size / kPart;
        g_parts = g_side * g_side;
    }
    if (!cover.noise || !Ensure(dev) || ((!g_shape || !g_detail) && !MakeNoise3D(dev)))
        return false;
    const double at[2] = { cover.at[0], cover.at[1] };
    const double jump = fabs(at[0] - g_lastAt[0]) + fabs(at[1] - g_lastAt[1]);
    g_lastAt[0] = at[0];
    g_lastAt[1] = at[1];
    if (g_tile < 0 || jump > 400.0)   // the first, or another place: all of it, over a few frames, and no clouds until then
    {
        Begin(cover, at);
        g_filling = true;
    }
    const int to = (std::min)(g_tile + (g_filling ? kFillParts : 1), g_parts);
    March(dev, vs, cover, look, g_tile, to);
    g_tile = to;
    if (g_tile >= g_parts)
    {
        Turn();
        if (g_filling)   // both maps shown are this one
        {
            IDirect3DSurface9 *a = nullptr, *b = nullptr;
            if (SUCCEEDED(g_maps[1].tex->lpVtbl->GetSurfaceLevel(g_maps[1].tex, 0, &a)) &&
                SUCCEEDED(g_maps[0].tex->lpVtbl->GetSurfaceLevel(g_maps[0].tex, 0, &b)))
                dev->lpVtbl->StretchRect(dev, a, nullptr, b, nullptr, D3DTEXF_NONE);
            SafeRelease(a);
            SafeRelease(b);
            memcpy(g_maps[0].at, g_maps[1].at, sizeof(g_maps[0].at));
            memcpy(g_maps[0].layer, g_maps[1].layer, sizeof(g_maps[0].layer));
            g_filling = false;
            ++g_full;
        }
        Begin(cover, at);
    }
    if (g_filling)
        return false;
    auto* d = dev->lpVtbl;
    IDirect3DTexture9* tex[3] = { g_maps[0].tex, g_maps[1].tex, cover.noise };
    for (DWORD s = 0; s < 3; ++s)
    {
        d->SetTexture(dev, s, reinterpret_cast<IDirect3DBaseTexture9*>(tex[s]));
        d->SetSamplerState(dev, s, D3DSAMP_ADDRESSU, s == 2 ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
        d->SetSamplerState(dev, s, D3DSAMP_ADDRESSV, s == 2 ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
        d->SetSamplerState(dev, s, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        d->SetSamplerState(dev, s, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        d->SetSamplerState(dev, s, D3DSAMP_MIPFILTER, s == 2 ? D3DTEXF_LINEAR : D3DTEXF_NONE);
        d->SetSamplerState(dev, s, D3DSAMP_SRGBTEXTURE, 0);
    }
    float pc[12 * 4] = {};
    pc[46] = 1.0f / g_size;
    memcpy(pc, &inv, 64);
    memcpy(pc + 16, look.sun, 12);
    pc[19] = look.opacity;
    memcpy(pc + 20, look.lit, 12);
    pc[23] = static_cast<float>(g_tile) / g_parts;
    memcpy(pc + 24, look.shade, 12);
    pc[27] = look.rain;
    memcpy(pc + 28, look.fog, 12);
    pc[31] = 1.0f / look.haze;
    for (int m = 0; m < 2; ++m)
        for (int i = 0; i < 2; ++i)
            pc[32 + m * 2 + i] = static_cast<float>((at[i] - g_maps[m].at[i]) / cover.height);
    pc[36] = look.horizon;
    pc[37] = cover.height * cover.layer[1][2] * 6.0f;
    pc[38] = static_cast<float>(cover.layer[1][0] * 6.0 - floor(cover.layer[1][0] * 6.0));
    pc[39] = static_cast<float>(cover.layer[1][1] * 6.0 - floor(cover.layer[1][1] * 6.0));
    d->SetRenderState(dev, D3DRS_SRCBLEND, D3DBLEND_ONE);
    d->SetRenderState(dev, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    d->SetVertexShader(dev, vs);
    d->SetPixelShader(dev, g_draw);
    pc[40] = look.glow; pc[41] = look.shading; pc[42] = look.cel ? 1.0f : 0.0f; pc[43] = look.bands;
    pc[44] = look.soft; pc[45] = look.storm;
    d->SetPixelShaderConstantF(dev, 0, pc, 12);
    const float half[4] = { -1.0f / w, 1.0f / h, quadZ, 0.0f };
    d->SetVertexShaderConstantF(dev, 0, half, 1);
    d->SetFVF(dev, D3DFVF_XYZ | D3DFVF_TEX1);
    const Vertex q[4] = { { -1, 1, 0, 0, 0 }, { 1, 1, 0, 1, 0 }, { -1, -1, 0, 0, 1 }, { 1, -1, 0, 1, 1 } };
    d->DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof(Vertex));
    d->SetTexture(dev, 1, nullptr);
    d->SetTexture(dev, 2, nullptr);
    return true;
}

void CloudVolumeForget() { g_tile = -1; }

void CloudVolumeReset()
{
    for (Map& m : g_maps)
        SafeRelease(m.tex);
    SafeRelease(g_march);
    SafeRelease(g_draw);
    SafeRelease(g_shape);
    SafeRelease(g_detail);
    g_tried = g_failed = false;
    g_tile = -1;
}

void CloudVolumeDetach()
{
    g_noiseStop.store(true, std::memory_order_release);
    if (g_noiseThread)
    {
        WaitForSingleObject(g_noiseThread, INFINITE);
        CloseHandle(g_noiseThread);
        g_noiseThread = nullptr;
    }
    g_noiseState.store(0, std::memory_order_release);
    g_bits[0].size = 0; g_bits[0].rgba.clear();
    g_bits[1].size = 0; g_bits[1].rgba.clear();
    g_cappedAt2048 = false;
    CloudVolumeReset();
}

void CloudVolumeStatus(char* out, int size)
{
    snprintf(out, size, "volumetric: part %d of %d, %u whole maps made", g_tile, g_parts, g_full);
}

void CloudVolumeShaderList()
{
    ShaderPrecompile("cloudvolume_march_ps", kMarchHlsl, "ps_3_0");
    ShaderPrecompile("cloudvolume_ps", kDrawHlsl, "ps_3_0");
}
