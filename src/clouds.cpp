// clouds: our clouds, and now and then one with a shape (2026-10-08), plus the ported WoW-Clouds
// Breath-of-the-Wild 3-tone procedural multi-layer renderer, dome curvature, sky-gradient tinting,
// daytime transparency, RenderScale downsampling, and AreaId zone presets.
//
// The game's clouds are one textured strip that scrolls across the sky dome: one picture that tiles and moves as a
// sheet, so it cannot hold a shape. This pass is drawn in its place (comfyatmos.cpp, at the game's cloud draw, which
// it then skips). The sun sprite, the sky dome, the stars and the moons are drawn before it, and the world after it,
// so the world, the grass and the far mountains stay in front, and a cloud before the sun cuts the sun rays (the rays
// take the darker of the sky before the clouds and the finished frame). Where a frame draws no cloud layer, the pass
// is drawn at the end of the sky instead.
//
// Style 0 (ComfyAtmosphere): One tiling noise texture read four ways via tex2Dgrad for cumulus billows + up to 8
// camera-facing shaped cloud silhouettes (cloudshapes.cpp) integrated into the layer, with optional dome curvature
// and 3-tone cel shading.
//
// Style 1 (WoW-Clouds BotW): Procedural 5-octave rotating FBM (fbm5) + 3-octave sun-offset shading (fbm3) with
// 3-tone cel-shaded bands, dome curvature, non-linear overcast threshold (thrFloor), daytime clear-weather
// transparency, optional shaped clouds on Layer 1, and up to 3 independent parallax depth layers.
//
// The draw is ps_3_0 with a vs_3_0. Style 0 blends premultiplied (ONE, INVSRCALPHA); Style 1 / extra layers blend
// standard alpha (SRCALPHA, INVSRCALPHA). [clouds] debug 1 (Debug View 31) shows the shapes red and the layer blue.

#define CINTERFACE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <d3d9.h>

#include "client.h"
#include "cloudshapes.h"
#include "clouds.h"
#include "cloudvolume.h"
#include "weather.h"
#include "common.h"
#include "config.h"
#include "shadercache.h"
#include "sun.h"
#include "sunshadows.h"
#include "water.h"
#include "zones.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace
{
    const char* kVsHlsl = R"HLSL(
float4 gHalf : register(c0);   // xy = D3D9 half-pixel offset in clip units, z = quad depth (0 atSky, quadDepth fallback)
struct O { float4 pos : POSITION; float2 uv : TEXCOORD0; };
O main(float3 pos : POSITION, float2 uv : TEXCOORD0)
{
    O o;
    o.pos = float4(pos.xy + gHalf.xy, gHalf.z, 1.0);
    o.uv  = uv;
    return o;
}
)HLSL";

    // Style 0: ComfyAtmosphere cumulus + shaped-clouds pixel shader (with optional dome curvature & 3-tone cel shading).
    // Compiled both without WITH_SHAPES ("clouds_ps") and with WITH_SHAPES=1 ("clouds_shaped_ps").
    const char* kPsHlsl = R"HLSL(
sampler2D sNoise  : register(s0);   // tiling noise: r, g billows at two sizes, b round puffs, a the cover
float4 gInv0  : register(c0);       // rows of inverse(view-projection): clip -> camera-relative world
float4 gInv1  : register(c1);
float4 gInv2  : register(c2);
float4 gInv3  : register(c3);
float4 gSun   : register(c4);       // xyz the world direction to the sun, w the cover
float4 gLit   : register(c5);       // rgb the lit side, w the opacity
float4 gShade : register(c6);       // rgb the shaded side, w the share of sky seen through the shade
float4 gP     : register(c7);       // x the base's height over the camera, y the edge's width, z the reads'
                                    // footprint (1..16, softer), w debug
float4 gL0    : register(c8);       // per layer: xy its offset, z 1 / its size in yards
float4 gL1    : register(c9);
float4 gL2    : register(c10);
float4 gL3    : register(c11);      // the cover's layer
float4 gHaze  : register(c12);      // rgb the horizon's colour, w 1 / the yards at which clouds fade into it
float4 gMisc  : register(c13);      // x the horizon's sine, y layerSoftness, z Cloud Puffiness, w dome curvature
#ifdef WITH_SHAPES
float4 gS[32] : register(c14);      // up to 8 shapes, 4 rows each
#endif
float4 gQ     : register(c46);      // x a shape's edge, y Cloud Clearing, z a shape's opacity, w overcast (rain)
float4 gCel   : register(c47);      // x > 0.5: 3-tone BotW cel shading, y: bandSoftness

struct I { float2 uv : TEXCOORD0; };
#ifdef WITH_SHAPES
sampler2D sShapes : register(s1);
#endif

float4 Read(float2 p, float2 gx, float2 gy, float4 l)
{
    return tex2Dgrad(sNoise, p * l.z + l.xy, gx * l.z, gy * l.z);
}

float4 main(I i) : COLOR
{
    if (gP.w > 1.5)
        return float4(1.0, 1.0, 1.0, 1.0);
    float4 h = (i.uv.x * 2.0 - 1.0) * gInv0 + (1.0 - i.uv.y * 2.0) * gInv1 + 0.5 * gInv2 + gInv3;
    float3 hp = h.xyz / (abs(h.w) > 1e-6 ? h.w : 1e-6);
    float  hlen = length(hp);
    float3 d = hlen > 1e-6 ? hp / hlen : float3(0.0, 0.0, 1.0);
    float  denom = gMisc.w > 0.0001 ? max(d.z + gMisc.w, 0.05) : max(d.z, 0.01);
    float  t = gP.x / denom;
    float2 p = d.xy * t;
    float2 gx = ddx(p) * gP.z, gy = ddy(p) * gP.z;

    float fade = smoothstep(0.0, gMisc.x, d.z);

    float soft = gMisc.y;
    float4 t0 = Read(p, gx, gy, gL0);
    float a = t0.r;
    float b = Read(p, gx, gy, gL1).g;
    float c = Read(p, gx, gy, gL2).b;
    float big = Read(p, gx, gy, gL3).a;
    float cover = max(0.0, gSun.w + (big - 0.5) * 0.6);
    float k = 1.0 + soft * 0.6;
    float fOld = lerp(a * 0.55 + b * 0.30 + c * 0.15, a * 0.65 + b * 0.35, soft);
    float f = 0.5 + (lerp(fOld, a * 0.45 + t0.b * 0.55, gMisc.z) - 0.5) * k;
    float edge = gP.y * (1.0 + soft * 3.0);
    float dens = saturate((f - (1.0 - cover)) / edge) * step(0.0001, gSun.w);

    float shapeA = 0.0, near = 0.0, shapeThick = 0.0;
#ifdef WITH_SHAPES
    float lump = smoothstep(0.2, 0.8, f);
    [unroll] for (int n = 0; n < 8; ++n)
    {
        float4 s0 = gS[n * 4], s1 = gS[n * 4 + 1], s2 = gS[n * 4 + 2], s3 = gS[n * 4 + 3];
        float  dn = dot(d, s0.xyz);
        float2 s  = float2(dot(d, s1.xyz), dot(d, s2.xyz)) * (s0.w / max(dn, 0.05));
        float2 cuv = clamp(s3.xy + (float2(s.x, -s.y) * 0.5 + 0.5) * 0.25, s3.xy + 0.002, s3.xy + 0.248);
        float  sd = tex2Dlod(sShapes, float4(cuv, 0.0, 0.5)).r;
        float  e0 = (sd - 0.5) * 0.75;
        float  e  = e0 + (f - 0.5) * s3.z;
        float  w  = s1.w * step(0.05, dn);
        shapeA = 1.0 - (1.0 - shapeA) * (1.0 - saturate(e / gQ.x) * w * lerp(0.55, 1.0, lump));
        shapeThick = max(shapeThick, saturate(e / (gQ.x * 3.0)) * w * lump);
        float  cut = tex2Dlod(sShapes, float4(cuv, 0.0, 0.0)).a - 0.5;
        near = max(near, w * smoothstep(-0.05, 0.35, cut + s3.w + (f - 0.5) * 0.12));
    }
    dens *= 1.0 - gQ.y * near;
#endif

    float2 toSun = gSun.xy * 350.0;
    float4 t2 = Read(p + toSun, gx, gy, gL0);
    float a2 = t2.r, b2 = Read(p + toSun, gx, gy, gL1).g;
    float f2 = 0.5 + (lerp(lerp(a2 * 0.55 + b2 * 0.30 + 0.075, a2 * 0.65 + b2 * 0.35, soft), a2 * 0.45 + t2.b * 0.55,
                            gMisc.z) - 0.5) * k;
    float o = saturate((f2 - (1.0 - cover)) / edge);
    float thick = max(saturate((f - (1.0 - cover)) / (edge * 3.0)) * step(0.0001, gSun.w), shapeThick);
    float L = (1.0 - lerp(0.35, 0.5, soft) * thick) * (1.0 - 0.40 * o);

    float bw = max(gCel.y, fwidth(L) * 1.25);
    [branch] if (fade <= 0.0)
        return float4(0.0, 0.0, 0.0, 0.0);
    float3 col;
    if (gCel.x > 0.5)
    {
        float3 mid = lerp(gShade.rgb, gLit.rgb, 0.55);
        col = lerp(gShade.rgb, mid, smoothstep(0.42 - bw, 0.42 + bw, L));
        col = lerp(col, gLit.rgb, smoothstep(0.65 - bw, 0.65 + bw, L));
    }
    else
    {
        col = lerp(gShade.rgb, gLit.rgb, L);
    }

    float fwdS = saturate(dot(d, gSun.xyz));
    fwdS *= fwdS; fwdS *= fwdS; fwdS *= fwdS;
    float fwd = fwdS;
    col += gLit.rgb * fwd * (1.0 - max(dens, shapeA)) * 0.8;
    float hz = saturate(t * gHaze.w);
    hz *= hz;
    col = lerp(col, gHaze.rgb, hz * 0.8);
    col *= 1.0 - gQ.w * (0.3 + 0.3 * thick);
    float alpha = (1.0 - (1.0 - dens * gLit.w) * (1.0 - shapeA * gQ.z)) * fade * (1.0 - hz * 0.5);

    if (gP.w > 0.0)
        return float4(shapeA * fade, 0.0, dens * fade, 1.0);
    return float4(col * alpha, alpha * (1.0 - gShade.w * (1.0 - gQ.w * 0.8) * (1.0 - L)));
}
)HLSL";

    // Style 1 / Extra Layers: Ported WoW-Clouds procedural BotW 3-tone pixel shader.
    // Compiled both without WITH_SHAPES ("clouds_wow_ps") and with WITH_SHAPES=1 ("clouds_wow_shaped_ps").
    const char* kWowPsHlsl = R"HLSL(
float4 gInv0 : register(c0);   // rows of inverse(view-projection): clip -> camera-relative world
float4 gInv1 : register(c1);
float4 gInv2 : register(c2);
float4 gInv3 : register(c3);
float4 P0    : register(c4);   // x=time, y=scale, z=threshold, w=edge softness
float4 P1    : register(c5);   // x=windX, y=windY, z=opacity, w=horizon fade
float4 P2    : register(c6);   // xy=sun offset (noise space), z=testMode, w=dome
float4 P3    : register(c7);   // world "up" vector
float4 P4    : register(c8);   // axis 1 of cloud plane
float4 P5    : register(c9);   // axis 2 of cloud plane
float4 P6    : register(c10);  // rgb=illuminated color, w=debug mode (1=shapes/layer, 2=flat white)
float4 P7    : register(c11);  // rgb=shadow color
float4 P8    : register(c12);  // x=evolve, y=detail, z=band softness
float4 P9    : register(c13);  // xy=per-layer noise offset (NoiseSeed)

#ifdef WITH_SHAPES
float4 gS[32] : register(c14);
float4 gQ     : register(c46); // x=shape edge, y=clearing, z=shape opacity, w=rain
sampler2D sShapes : register(s1);
#endif

struct I { float2 uv : TEXCOORD0; };

float hash12(float2 p)
{
    float3 p3 = frac(float3(p.x, p.y, p.x) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.x + p3.y) * p3.z);
}

float vnoise(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    float2 u = f * f * (3.0 - 2.0 * f);
    float a = hash12(i);
    float b = hash12(i + float2(1.0, 0.0));
    float c = hash12(i + float2(0.0, 1.0));
    float d = hash12(i + float2(1.0, 1.0));
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

float2 rot(float2 p)
{
    return float2(0.8 * p.x - 0.6 * p.y, 0.6 * p.x + 0.8 * p.y) * 2.03 + 17.1;
}

float fbm5(float2 p, float t, float ev, float dt)
{
    float k = t * ev;
    float s = 0.5 * vnoise(p);
    float2 q = rot(p) + float2(0.7, -0.4) * k;
    s += 0.25 * vnoise(q);
    q = rot(q) + float2(-1.1, 0.9) * k;
    s += 0.125 * vnoise(q);
    q = rot(q) + float2(1.6, 1.3) * k;
    s += 0.0625 * dt * vnoise(q);
    q = rot(q) + float2(-2.1, 1.7) * k;
    s += 0.03125 * dt * vnoise(q);
    return s / (0.875 + 0.09375 * dt);
}

float fbm3(float2 p, float t, float ev)
{
    float k = t * ev;
    float s = 0.5 * vnoise(p);
    float2 q = rot(p) + float2(0.7, -0.4) * k;
    s += 0.25 * vnoise(q);
    q = rot(q) + float2(-1.1, 0.9) * k;
    s += 0.125 * vnoise(q);
    return s / 0.875;
}

float4 main(I i) : COLOR
{
    if (P2.z > 0.5) return float4(1.0, 0.0, 1.0, 0.7);
    if (P6.w > 1.5) return float4(1.0, 1.0, 1.0, 1.0);

    float4 hv = (i.uv.x * 2.0 - 1.0) * gInv0 + (1.0 - i.uv.y * 2.0) * gInv1 + 0.5 * gInv2 + gInv3;
    float3 hvp = hv.xyz / (abs(hv.w) > 1e-6 ? hv.w : 1e-6);
    float  hvlen = length(hvp);
    float3 d = hvlen > 1e-6 ? hvp / hvlen : float3(0.0, 0.0, 1.0);
    float  h = dot(d, P3.xyz);
    float  horizon = smoothstep(0.02, 0.02 + max(P1.w, 0.01), h);

    float2 uv = float2(dot(d, P4.xyz), dot(d, P5.xyz)) / max(h + P2.w, 0.05);
    float2 p  = uv * P0.y + float2(P1.x, P1.y) * P0.x + P9.xy;

    float n   = fbm5(p, P0.x, P8.x, P8.y);
    float thr = P0.z;
    float w   = max(P0.w, fwidth(n) * 1.25);
    float cov = smoothstep(thr, thr + w, n);
    float thick = saturate((n - thr) / 0.22);

#ifdef WITH_SHAPES
    float shapeA = 0.0, near = 0.0, shapeThick = 0.0;
    float lump = smoothstep(0.2, 0.8, n);
    [unroll] for (int k = 0; k < 8; ++k)
    {
        float4 s0 = gS[k * 4], s1 = gS[k * 4 + 1], s2 = gS[k * 4 + 2], s3 = gS[k * 4 + 3];
        float  dn = dot(d, s0.xyz);
        float2 s  = float2(dot(d, s1.xyz), dot(d, s2.xyz)) * (s0.w / max(dn, 0.05));
        float2 cuv = clamp(s3.xy + (float2(s.x, -s.y) * 0.5 + 0.5) * 0.25, s3.xy + 0.002, s3.xy + 0.248);
        float  sd = tex2Dlod(sShapes, float4(cuv, 0.0, 0.5)).r;
        float  e0 = (sd - 0.5) * 0.75;
        float  e  = e0 + (n - 0.5) * s3.z;
        float  sw = s1.w * step(0.05, dn);
        shapeA = 1.0 - (1.0 - shapeA) * (1.0 - saturate(e / gQ.x) * sw * lerp(0.55, 1.0, lump));
        shapeThick = max(shapeThick, saturate(e / (gQ.x * 3.0)) * sw * lump);
        float  cut = tex2Dlod(sShapes, float4(cuv, 0.0, 0.0)).a - 0.5;
        near = max(near, sw * smoothstep(-0.05, 0.35, cut + s3.w + (n - 0.5) * 0.12));
    }
    cov *= 1.0 - gQ.y * near;
    thick = max(thick, shapeThick);
#endif

    float n3 = fbm3(p, P0.x, P8.x);
    float n2 = fbm3(p + P2.xy, P0.x, P8.x);
    float shade = saturate(0.5 + (n3 - n2) * 4.5);
    float light = saturate(shade * 0.7 + (1.0 - thick) * 0.45);

    float bw  = max(P8.z, fwidth(light) * 1.25);
    float3 mid = lerp(P7.rgb, P6.rgb, 0.55);
    float3 col = lerp(P7.rgb, mid, smoothstep(0.42 - bw, 0.42 + bw, light));
    col = lerp(col, P6.rgb, smoothstep(0.65 - bw, 0.65 + bw, light));

#ifdef WITH_SHAPES
    if (P6.w > 0.5)
        return float4(shapeA * horizon, 0.0, cov * horizon, 1.0);
    float a = (1.0 - (1.0 - cov * P1.z) * (1.0 - shapeA * gQ.z)) * horizon;
#else
    if (P6.w > 0.5)
        return float4(0.0, 0.0, cov * horizon, 1.0);
    float a = cov * P1.z * horizon;
#endif
    return float4(col, a);
}
)HLSL";

    // Premultiplied alpha composite shader for renderScale < 1 offscreen cloud target.
    const char* kCompPsHlsl = R"HLSL(
sampler2D sClouds : register(s0);
float4 main(float2 uv : TEXCOORD0) : COLOR
{
    return tex2D(sClouds, uv);
}
)HLSL";

    constexpr int   kNoise         = 256;
    constexpr float kShapeRange    = 15000.0f;
    constexpr int   kShapesInLayer = 8;

    IDirect3DVertexShader9* g_vs          = nullptr;
    IDirect3DPixelShader9*  g_ps          = nullptr;
    IDirect3DPixelShader9*  g_psShaped    = nullptr;
    IDirect3DPixelShader9*  g_psWow       = nullptr;
    IDirect3DPixelShader9*  g_psWowShaped = nullptr;
    IDirect3DPixelShader9*  g_psComp      = nullptr;
    bool                    g_psShapedTried    = false;
    bool                    g_psWowShapedTried = false;
    bool                    g_psCompTried      = false;
    IDirect3DTexture9*      g_noise       = nullptr;
    IDirect3DTexture9*      g_atlas       = nullptr;
    IDirect3DStateBlock9*   g_sb          = nullptr;
    bool                    g_failed      = false;
    bool                    g_probe       = false;

    // RenderScale offscreen alpha-composited buffer (A8R8G8B8, premultiplied RGBA)
    IDirect3DTexture9*      g_cloudTex    = nullptr;
    IDirect3DSurface9*      g_cloudRT     = nullptr;
    UINT                    g_cloudRTW    = 0, g_cloudRTH = 0;
    D3DFORMAT               g_cloudRTFmt  = D3DFMT_UNKNOWN;

    // Screen sky sampling fallback buffers (ColorSource 1 or fallback)
    IDirect3DSurface9*      g_smallRT     = nullptr;
    IDirect3DSurface9*      g_sysSurf     = nullptr;
    D3DFORMAT               g_smallFmt    = D3DFMT_UNKNOWN;
    bool                    g_skyValid    = false;
    bool                    g_sampleFailed = false;
    float                   g_skyColor[3] = {};
    DWORD                   g_lastSampleFrame = 0;

    // Sky-phase vertex/cloud color sampling
    bool                    g_skyVValid      = false;
    float                   g_skyVColor[3]   = {};
    DWORD                   g_lastSkyVFrame  = ~0u;
    bool                    g_cloudColorValid = false;
    float                   g_cloudColor[3]   = {};
    DWORD                   g_lastCloudCFrame = ~0u;

    // Frame & animation state
    DWORD                   g_frame        = 0;
    double                  g_lastFrameAt  = -1.0;
    double                  g_animTime[3] = {};
    double                  g_sky2ShapeClock = 0.0;
    double                  g_style0Offset = 0.0;   // extra wind offset when zoneSpeedMult != 1 in style 0
    float                   g_overcast     = 0.0f;  // style 0 exponential weather blend
    double                  g_overcastLast = 0.0;
    float                   g_rainBlend    = 0.0f;  // style 1 linear weather blend
    float                   g_dayness      = 0.0f;

    // Smoothed zone preset state
    float                   g_zoneDarken              = 1.0f;
    float                   g_zoneSpeedMult           = 1.0f;
    float                   g_zoneCoverageAdd         = 0.0f;
    float                   g_zoneTintMix             = 0.40f;
    float                   g_zoneWeatherBlendSpeedMult = 1.0f;
    bool                    g_zoneTintInit            = false;
    int                     g_lastAreaId              = -1;
    int                     g_lastPresetIdx           = -1;

    template <typename T> void SafeRelease(T*& p)
    {
        if (p) { p->lpVtbl->Release(p); p = nullptr; }
    }

    void ReleaseSampleBuffers()
    {
        SafeRelease(g_smallRT);
        SafeRelease(g_sysSurf);
        g_smallFmt = D3DFMT_UNKNOWN;
    }

    void ReleaseCloudRT()
    {
        SafeRelease(g_cloudRT);
        SafeRelease(g_cloudTex);
        g_cloudRTW = g_cloudRTH = 0;
        g_cloudRTFmt = D3DFMT_UNKNOWN;
    }

    bool EnsureCloudRT(IDirect3DDevice9* dev, UINT w, UINT h)
    {
        if (g_cloudTex && g_cloudRT && g_cloudRTW == w && g_cloudRTH == h && g_cloudRTFmt == D3DFMT_A8R8G8B8)
            return true;
        ReleaseCloudRT();
        HRESULT hr = dev->lpVtbl->CreateTexture(dev, w, h, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                                                D3DPOOL_DEFAULT, &g_cloudTex, nullptr);
        if (SUCCEEDED(hr) && g_cloudTex)
            hr = g_cloudTex->lpVtbl->GetSurfaceLevel(g_cloudTex, 0, &g_cloudRT);
        if (FAILED(hr) || !g_cloudRT)
        {
            ReleaseCloudRT();
            return false;
        }
        g_cloudRTW = w; g_cloudRTH = h; g_cloudRTFmt = D3DFMT_A8R8G8B8;
        return true;
    }

    uint32_t Mix(uint32_t a)
    {
        a ^= a >> 16; a *= 0x7FEB352Du;
        a ^= a >> 15; a *= 0x846CA68Bu;
        a ^= a >> 16;
        return a;
    }
    uint32_t Hash(int x, int y, uint32_t k, uint32_t salt)
    {
        return Mix(static_cast<uint32_t>(x) * 0x8DA6B343u ^ Mix(static_cast<uint32_t>(y) * 0xD8163841u ^ Mix(k ^ salt)));
    }
    float U(uint32_t h) { return (h >> 8) * (1.0f / 16777216.0f); }

    float Smooth(float e0, float e1, float x)
    {
        float t = (x - e0) / (e1 - e0);
        t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
        return t * t * (3.0f - 2.0f * t);
    }

    double UtcSeconds()
    {
        FILETIME ft;
        GetSystemTimeAsFileTime(&ft);
        ULARGE_INTEGER u;
        u.LowPart  = ft.dwLowDateTime;
        u.HighPart = ft.dwHighDateTime;
        return static_cast<double>(u.QuadPart - 116444736000000000ULL) * 1e-7;
    }

    double Frac(double v) { return v - floor(v); }

    void Mul(const D3DMATRIX& a, const D3DMATRIX& b, D3DMATRIX& out)
    {
        D3DMATRIX r;
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] + a.m[i][3] * b.m[3][j];
        out = r;
    }

    bool Invert(const D3DMATRIX& src, D3DMATRIX& out)
    {
        double a[4][8];
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 8; ++j)
                a[i][j] = j < 4 ? src.m[i][j] : (j - 4 == i ? 1.0 : 0.0);
        for (int c = 0; c < 4; ++c)
        {
            int p = c;
            for (int r = c + 1; r < 4; ++r)
                if (fabs(a[r][c]) > fabs(a[p][c])) p = r;
            if (fabs(a[p][c]) < 1e-12)
                return false;
            if (p != c)
                for (int j = 0; j < 8; ++j) { const double t = a[c][j]; a[c][j] = a[p][j]; a[p][j] = t; }
            const double inv = 1.0 / a[c][c];
            for (int j = 0; j < 8; ++j) a[c][j] *= inv;
            for (int r = 0; r < 4; ++r)
                if (r != c && a[r][c] != 0.0)
                {
                    const double f = a[r][c];
                    for (int j = 0; j < 8; ++j) a[r][j] -= f * a[c][j];
                }
        }
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                out.m[i][j] = static_cast<float>(a[i][j + 4]);
        return true;
    }

    // --- the noise texture (for style 0) ---------------------------------------------------------

    float Perlin(float x, float y, int period, uint32_t seed)
    {
        const int x0 = static_cast<int>(floorf(x)), y0 = static_cast<int>(floorf(y));
        const float fx = x - x0, fy = y - y0;
        auto grad = [&](int ix, int iy, float dx, float dy) {
            ix = ((ix % period) + period) % period;
            iy = ((iy % period) + period) % period;
            const float a = U(Hash(ix, iy, seed, 0x51ED270Bu)) * 6.2831853f;
            return cosf(a) * dx + sinf(a) * dy;
        };
        const float u = fx * fx * fx * (fx * (fx * 6.0f - 15.0f) + 10.0f);
        const float v = fy * fy * fy * (fy * (fy * 6.0f - 15.0f) + 10.0f);
        const float n00 = grad(x0, y0, fx, fy), n10 = grad(x0 + 1, y0, fx - 1.0f, fy);
        const float n01 = grad(x0, y0 + 1, fx, fy - 1.0f), n11 = grad(x0 + 1, y0 + 1, fx - 1.0f, fy - 1.0f);
        const float nx0 = n00 + (n10 - n00) * u, nx1 = n01 + (n11 - n01) * u;
        return nx0 + (nx1 - nx0) * v;
    }

    float Fbm(float x, float y, int freq, int octaves, uint32_t seed, bool billow)
    {
        float sum = 0.0f, amp = 1.0f;
        for (int o = 0; o < octaves; ++o)
        {
            const int f = freq << o;
            float n = Perlin(x * f, y * f, f, seed + o * 101u);
            if (billow)
                n = 0.7f - fabsf(n) * 2.0f;
            sum += n * amp;
            amp *= 0.5f;
        }
        return sum;
    }

    float Puffs(float x, float y, int period, uint32_t seed)
    {
        const float px = x * period, py = y * period;
        const int cx = static_cast<int>(floorf(px)), cy = static_cast<int>(floorf(py));
        float best = 4.0f;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
            {
                const int ix = cx + dx, iy = cy + dy;
                const int wx = ((ix % period) + period) % period, wy = ((iy % period) + period) % period;
                const float fx = ix + 0.15f + 0.7f * U(Hash(wx, wy, seed, 0x9E37u));
                const float fy = iy + 0.15f + 0.7f * U(Hash(wx, wy, seed, 0x79B9u));
                best = std::min(best, (px - fx) * (px - fx) + (py - fy) * (py - fy));
            }
        return sqrtf(std::max(0.0f, 1.0f - best));
    }

    void Equalise(std::vector<float>& v)
    {
        std::vector<int> idx(v.size());
        for (size_t i = 0; i < idx.size(); ++i) idx[i] = static_cast<int>(i);
        std::sort(idx.begin(), idx.end(), [&](int a, int b) { return v[a] < v[b]; });
        std::vector<float> out(v.size());
        for (size_t r = 0; r < idx.size(); ++r)
            out[idx[r]] = (r + 0.5f) / idx.size();
        v.swap(out);
    }

    std::vector<std::vector<unsigned char>> g_noiseLevels;
    std::atomic<int>  g_noiseState{ 0 };
    std::atomic<bool> g_noiseCancel{ false };
    HANDLE            g_noiseThread = nullptr;

    DWORD WINAPI BuildNoise(void*)
    {
        const double t0 = Now();
        const int n = kNoise;
        std::vector<float> cur[4];
        struct Spec { int freq, octaves; uint32_t seed; bool billow; };
        const Spec spec[4] = { { 4, 5, 11, false }, { 4, 5, 23, true }, { 8, 4, 37, true }, { 2, 4, 53, false } };
        for (int c = 0; c < 4; ++c)
        {
            if (g_noiseCancel.load(std::memory_order_relaxed))
            {
                g_noiseState.store(0, std::memory_order_release);
                return 0;
            }
            cur[c].resize(static_cast<size_t>(n) * n);
            for (int y = 0; y < n; ++y)
            {
                if (g_noiseCancel.load(std::memory_order_relaxed))
                {
                    g_noiseState.store(0, std::memory_order_release);
                    return 0;
                }
                for (int x = 0; x < n; ++x)
                {
                    const float u = (x + 0.5f) / n, v = (y + 0.5f) / n;
                    cur[c][y * n + x] = c == 2 ? Puffs(u, v, 8, 37u) * 0.65f + Puffs(u, v, 16, 41u) * 0.35f
                                               : Fbm(u, v, spec[c].freq, spec[c].octaves, spec[c].seed, spec[c].billow);
                }
            }
            if (g_noiseCancel.load(std::memory_order_relaxed))
            {
                g_noiseState.store(0, std::memory_order_release);
                return 0;
            }
            Equalise(cur[c]);
        }
        std::vector<std::vector<unsigned char>> levels;
        for (int size = n; size >= 1; size /= 2)
        {
            if (g_noiseCancel.load(std::memory_order_relaxed))
            {
                g_noiseState.store(0, std::memory_order_release);
                return 0;
            }
            std::vector<unsigned char> level(static_cast<size_t>(size) * size * 4);
            for (int i = 0; i < size * size; ++i)
            {
                level[i * 4 + 2] = static_cast<unsigned char>(cur[0][i] * 255.0f + 0.5f);
                level[i * 4 + 1] = static_cast<unsigned char>(cur[1][i] * 255.0f + 0.5f);
                level[i * 4 + 0] = static_cast<unsigned char>(cur[2][i] * 255.0f + 0.5f);
                level[i * 4 + 3] = static_cast<unsigned char>(cur[3][i] * 255.0f + 0.5f);
            }
            levels.push_back(std::move(level));
            const int half = size / 2;
            for (int c = 0; c < 4 && half > 0; ++c)
            {
                if (g_noiseCancel.load(std::memory_order_relaxed))
                {
                    g_noiseState.store(0, std::memory_order_release);
                    return 0;
                }
                std::vector<float> next(static_cast<size_t>(half) * half);
                for (int y = 0; y < half; ++y)
                    for (int x = 0; x < half; ++x)
                        next[y * half + x] = 0.25f * (cur[c][(2 * y) * size + 2 * x] + cur[c][(2 * y) * size + 2 * x + 1] +
                                                      cur[c][(2 * y + 1) * size + 2 * x] + cur[c][(2 * y + 1) * size + 2 * x + 1]);
                cur[c].swap(next);
            }
        }
        g_noiseLevels.swap(levels);
        Log("clouds: noise made, %dx%d, %d levels, %.0f ms", n, n, static_cast<int>(g_noiseLevels.size()),
            (Now() - t0) * 1000.0);
        g_noiseState.store(2, std::memory_order_release);
        return 0;
    }

    bool MakeNoise(IDirect3DDevice9* dev)
    {
        int expected = 0;
        if (g_noiseState.compare_exchange_strong(expected, 1))
        {
            if (g_noiseThread)
            {
                WaitForSingleObject(g_noiseThread, INFINITE);
                CloseHandle(g_noiseThread);
                g_noiseThread = nullptr;
            }
            g_noiseCancel.store(false, std::memory_order_release);
            if (HANDLE t = CreateThread(nullptr, 0, BuildNoise, nullptr, 0, nullptr))
                g_noiseThread = t;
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
        const int levels = static_cast<int>(g_noiseLevels.size());
        if (FAILED(dev->lpVtbl->CreateTexture(dev, kNoise, kNoise, levels, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &g_noise, nullptr)))
            return false;
        for (int l = 0, size = kNoise; l < levels; ++l, size /= 2)
        {
            D3DLOCKED_RECT lr = {};
            if (FAILED(g_noise->lpVtbl->LockRect(g_noise, l, &lr, nullptr, 0)))
            {
                SafeRelease(g_noise);
                return false;
            }
            for (int y = 0; y < size; ++y)
                memcpy(static_cast<unsigned char*>(lr.pBits) + y * lr.Pitch, &g_noiseLevels[l][static_cast<size_t>(y) * size * 4],
                       static_cast<size_t>(size) * 4);
            g_noise->lpVtbl->UnlockRect(g_noise, l);
        }
        return true;
    }

    bool MakeAtlas(IDirect3DDevice9* dev)
    {
        const unsigned char* src = CloudShapesAtlas();
        if (!src)
            return false;
        const int levels = 5;
        bool useA8L8 = false;
        IDirect3D9* d3d = nullptr;
        D3DDEVICE_CREATION_PARAMETERS cp = {};
        D3DDISPLAYMODE mode = {};
        if (SUCCEEDED(dev->lpVtbl->GetDirect3D(dev, &d3d)) && d3d)
        {
            if (SUCCEEDED(dev->lpVtbl->GetCreationParameters(dev, &cp)) &&
                SUCCEEDED(dev->lpVtbl->GetDisplayMode(dev, 0, &mode)))
            {
                useA8L8 = SUCCEEDED(d3d->lpVtbl->CheckDeviceFormat(
                    d3d, cp.AdapterOrdinal, cp.DeviceType, mode.Format, 0, D3DRTYPE_TEXTURE, D3DFMT_A8L8));
            }
            d3d->lpVtbl->Release(d3d);
        }
        const D3DFORMAT fmt = useA8L8 ? D3DFMT_A8L8 : D3DFMT_A8R8G8B8;
        if (!useA8L8)
            Log("clouds: D3DFMT_A8L8 not supported; falling back to D3DFMT_A8R8G8B8 for shape atlas");
        if (FAILED(dev->lpVtbl->CreateTexture(dev, kCloudAtlas, kCloudAtlas, levels, 0, fmt, D3DPOOL_MANAGED,
                                              &g_atlas, nullptr)))
        {
            Log("clouds: the shapes' texture could not be made: no shaped clouds");
            return false;
        }
        std::vector<float> cur(src, src + static_cast<size_t>(kCloudAtlas) * kCloudAtlas * 2);
        int size = kCloudAtlas;
        for (int l = 0; l < levels; ++l)
        {
            D3DLOCKED_RECT lr = {};
            if (FAILED(g_atlas->lpVtbl->LockRect(g_atlas, l, &lr, nullptr, 0)))
                return false;
            for (int y = 0; y < size; ++y)
            {
                unsigned char* row = static_cast<unsigned char*>(lr.pBits) + y * lr.Pitch;
                if (useA8L8)
                {
                    for (int x = 0; x < size * 2; ++x)
                        row[x] = static_cast<unsigned char>(cur[static_cast<size_t>(y) * size * 2 + x] + 0.5f);
                }
                else
                {
                    for (int x = 0; x < size; ++x)
                    {
                        const size_t idx = (static_cast<size_t>(y) * size + x) * 2;
                        const unsigned char lum = static_cast<unsigned char>(cur[idx] + 0.5f);
                        const unsigned char alp = static_cast<unsigned char>(cur[idx + 1] + 0.5f);
                        row[x * 4 + 0] = lum;
                        row[x * 4 + 1] = lum;
                        row[x * 4 + 2] = lum;
                        row[x * 4 + 3] = alp;
                    }
                }
            }
            g_atlas->lpVtbl->UnlockRect(g_atlas, l);
            const int half = size / 2;
            std::vector<float> next(static_cast<size_t>(half) * half * 2);
            for (int y = 0; y < half; ++y)
                for (int x = 0; x < half; ++x)
                    for (int c = 0; c < 2; ++c)
                    {
                        auto at = [&](int yy, int xx) { return cur[(static_cast<size_t>(yy) * size + xx) * 2 + c]; };
                        next[(static_cast<size_t>(y) * half + x) * 2 + c] =
                            0.25f * (at(2 * y, 2 * x) + at(2 * y, 2 * x + 1) + at(2 * y + 1, 2 * x) + at(2 * y + 1, 2 * x + 1));
                    }
            cur.swap(next);
            size = half;
        }
        return true;
    }

    OgBlob* Compile(const char* src, const char* name, const char* profile, const void* defines = nullptr)
    {
        auto compile = reinterpret_cast<PFN_D3DCompile>(CompilerProc("D3DCompile"));
        OgBlob* code = nullptr;
        OgBlob* errs = nullptr;
        if (!compile || FAILED(compile(src, strlen(src), name, defines, nullptr, "main", profile, 0, 0, &code, &errs)) || !code)
        {
            Log("clouds: %s failed to compile: %s", name,
                errs ? static_cast<const char*>(errs->lpVtbl->GetBufferPointer(errs)) : "(no compiler)");
            if (code) code->lpVtbl->Release(code);
            code = nullptr;
        }
        if (errs) errs->lpVtbl->Release(errs);
        return code;
    }

    IDirect3DVertexShader9* MakeVS(IDirect3DDevice9* dev, const char* src, const char* name)
    {
        IDirect3DVertexShader9* out = nullptr;
        if (OgBlob* code = Compile(src, name, "vs_3_0"))
        {
            if (FAILED(dev->lpVtbl->CreateVertexShader(dev, static_cast<const DWORD*>(code->lpVtbl->GetBufferPointer(code)), &out)))
                out = nullptr;
            code->lpVtbl->Release(code);
        }
        return out;
    }

    IDirect3DPixelShader9* MakePS(IDirect3DDevice9* dev, const char* src, const char* name, const void* defines = nullptr)
    {
        IDirect3DPixelShader9* out = nullptr;
        if (OgBlob* code = Compile(src, name, "ps_3_0", defines))
        {
            if (FAILED(dev->lpVtbl->CreatePixelShader(dev, static_cast<const DWORD*>(code->lpVtbl->GetBufferPointer(code)), &out)))
                out = nullptr;
            code->lpVtbl->Release(code);
        }
        return out;
    }

    bool MakeShaders(IDirect3DDevice9* dev)
    {
        static const char* const kShapedDefs[] = { "WITH_SHAPES", "1", nullptr, nullptr };
        if (!g_vs)          g_vs          = MakeVS(dev, kVsHlsl, "clouds_vs");
        if (!g_ps)          g_ps          = MakePS(dev, kPsHlsl, "clouds_ps");
        if (!g_psShaped && !g_psShapedTried)
        {
            g_psShapedTried = true;
            g_psShaped = MakePS(dev, kPsHlsl, "clouds_shaped_ps", kShapedDefs);
            if (!g_psShaped)
                Log("clouds: shaped pixel shader unavailable; falling back to unshaped clouds (style 0)");
        }
        if (!g_psWow)       g_psWow       = MakePS(dev, kWowPsHlsl, "clouds_wow_ps");
        if (!g_psWowShaped && !g_psWowShapedTried)
        {
            g_psWowShapedTried = true;
            g_psWowShaped = MakePS(dev, kWowPsHlsl, "clouds_wow_shaped_ps", kShapedDefs);
            if (!g_psWowShaped)
                Log("clouds: shaped WoW pixel shader unavailable; falling back to unshaped clouds (style 1)");
        }
        return g_vs && g_ps && g_psWow;
    }

    bool EnsureCompShader(IDirect3DDevice9* dev)
    {
        if (g_psComp)
            return true;
        if (g_psCompTried)
            return false;
        g_psCompTried = true;
        g_psComp = MakePS(dev, kCompPsHlsl, "clouds_comp_ps");
        if (!g_psComp)
            Log("clouds: composite pixel shader unavailable; falling back to full-resolution clouds");
        return g_psComp != nullptr;
    }

    // --- sky sampling & color computation -------------------------------------------------------

    bool NeedScreenSample(const CloudSettings& cl)
    {
        if (cl.colorSource == 0 || cl.colorSource == 6) return false;
        if (cl.colorSource == 1) return true;
        if (cl.colorSource <= 4) return !g_cloudColorValid;
        return !g_skyVValid;
    }

    void SampleSky(IDirect3DDevice9* dev, IDirect3DSurface9* rt, const D3DSURFACE_DESC& rd, const D3DMATRIX& view)
    {
        const CloudSettings& cl = g_cfg.clouds;
        if (g_sampleFailed) return;
        if (g_skyValid && g_frame - g_lastSampleFrame < static_cast<DWORD>(cl.skySampleEvery)) return;
        const float fwdUp = (cl.upAxis == 0 ? view.m[0][2] : (cl.upAxis == 1 ? view.m[1][2] : view.m[2][2])) * cl.upSign;
        if (fwdUp < 0.0f) return;
        if (rd.MultiSampleType != D3DMULTISAMPLE_NONE || (rd.Format != D3DFMT_A8R8G8B8 && rd.Format != D3DFMT_X8R8G8B8))
        {
            static bool loggedUnsupported = false;
            if (!loggedUnsupported)
            {
                loggedUnsupported = true;
                if (rd.MultiSampleType != D3DMULTISAMPLE_NONE)
                    Log("clouds: screen sky sampling disabled while MSAA is active (MultiSampleType=%u)",
                        static_cast<unsigned>(rd.MultiSampleType));
                else
                    Log("clouds: screen sky sampling disabled for unsupported backbuffer format (%u)",
                        static_cast<unsigned>(rd.Format));
            }
            g_sampleFailed = true;
            return;
        }
        auto* d = dev->lpVtbl;
        if (!g_smallRT || g_smallFmt != rd.Format)
        {
            ReleaseSampleBuffers();
            if (FAILED(d->CreateRenderTarget(dev, 8, 8, rd.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &g_smallRT, nullptr)) ||
                FAILED(d->CreateOffscreenPlainSurface(dev, 8, 8, rd.Format, D3DPOOL_SYSTEMMEM, &g_sysSurf, nullptr)))
            {
                ReleaseSampleBuffers();
                g_sampleFailed = true;
                return;
            }
            g_smallFmt = rd.Format;
        }
        RECT src;
        src.left   = static_cast<LONG>(rd.Width * 0.2f);
        src.right  = static_cast<LONG>(rd.Width * 0.8f);
        src.top    = 0;
        src.bottom = static_cast<LONG>(rd.Height * 0.18f);
        D3DLOCKED_RECT lr = {};
        if (FAILED(d->StretchRect(dev, rt, &src, g_smallRT, nullptr, D3DTEXF_LINEAR)) ||
            FAILED(d->GetRenderTargetData(dev, g_smallRT, g_sysSurf)) ||
            FAILED(g_sysSurf->lpVtbl->LockRect(g_sysSurf, &lr, nullptr, D3DLOCK_READONLY)))
        {
            g_sampleFailed = true;
            return;
        }
        float sum[3] = { 0.0f, 0.0f, 0.0f };
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x)
            {
                const BYTE* px = static_cast<const BYTE*>(lr.pBits) + y * lr.Pitch + x * 4;
                sum[0] += px[2]; sum[1] += px[1]; sum[2] += px[0];
            }
        g_sysSurf->lpVtbl->UnlockRect(g_sysSurf);
        float c[3];
        for (int i = 0; i < 3; ++i) c[i] = sum[i] / (64.0f * 255.0f);
        for (int i = 0; i < 3; ++i) g_skyColor[i] = g_skyValid ? g_skyColor[i] + (c[i] - g_skyColor[i]) * 0.3f : c[i];
        g_skyValid = true;
        g_lastSampleFrame = g_frame;
    }

    void Lerp3(const float a[3], const float b[3], float t, float out[3])
    {
        for (int i = 0; i < 3; ++i)
            out[i] = a[i] + (b[i] - a[i]) * t;
    }

    // ComfyAtmosphere clock + sun + WorldFogColor lighting.
    void ComputeClassicColors(const CloudSettings& cl, const float sun[3], float rain, float lit[3], float sh[3], float fog[3])
    {
        float hour = 12.0f;
        const float night = ClientHour(hour) ? NightWeight(hour) : Smooth(0.05f, -0.15f, sun[2]);
        const float warm = (1.0f - night) * Smooth(0.35f, 0.03f, sun[2]);
        const float dayLit[3]    = { 1.00f, 0.985f, 0.95f };
        const float sunsetLit[3] = { 1.00f, 0.70f, 0.48f };
        const float nightLit[3]  = { 0.30f, 0.34f, 0.45f };
        float tmp[3];
        Lerp3(dayLit, sunsetLit, warm, tmp);
        Lerp3(tmp, nightLit, night, lit);
        const float dk = cl.zonePresets ? g_zoneDarken : 1.0f;
        const float dim = cl.brightness * (1.0f - 0.5f * rain) * dk;
        for (int i = 0; i < 3; ++i) lit[i] *= dim;

        DWORD fogCol = 0;
        fog[0] = lit[0] * 0.75f; fog[1] = lit[1] * 0.78f; fog[2] = lit[2] * 0.85f;
        if (WorldFogColor(fogCol))
        {
            fog[0] = ((fogCol >> 16) & 0xFF) / 255.0f;
            fog[1] = ((fogCol >> 8) & 0xFF) / 255.0f;
            fog[2] = (fogCol & 0xFF) / 255.0f;
        }
        const float cool[3] = { 0.92f, 0.95f, 1.05f }, pink[3] = { 0.10f, 0.02f, 0.06f };
        for (int i = 0; i < 3; ++i)
            sh[i] = (lit[i] * 0.52f * cool[i]) * 0.65f + fog[i] * 0.85f * 0.35f + pink[i] * warm;
    }

    // WoW-Clouds sky-gradient / screen / original-cloud / DBC color tinting.
    void ComputeWowColors(const CloudSettings& cl, const float sun[3], float rain, float lit[3], float sh[3])
    {
        if (cl.colorSource == 6)
        {
            float fog[3];
            ComputeClassicColors(cl, sun, rain, lit, sh, fog);
            const float dk = 1.0f - (1.0f - cl.rainDarken) * rain;
            for (int i = 0; i < 3; ++i) { lit[i] *= dk; sh[i] *= dk; }
            return;
        }

        for (int i = 0; i < 3; ++i) { lit[i] = cl.sunColor[i]; sh[i] = cl.shadowColor[i]; }

        float msh = std::max({ cl.shadowColor[0], cl.shadowColor[1], cl.shadowColor[2], 1e-3f });

        const float* T = nullptr;
        const bool cloudMode = cl.colorSource >= 2 && cl.colorSource <= 4 && g_cloudColorValid;
        if (!cloudMode)
        {
            if (cl.colorSource == 5 && g_skyVValid)      T = g_skyVColor;
            else if (cl.colorSource != 0 && g_skyValid)  T = g_skyColor;
        }

        if (T)
        {
            const float lum = 0.299f * T[0] + 0.587f * T[1] + 0.114f * T[2];
            const float m = std::max({ T[0], T[1], T[2], 1e-3f });
            const float nb = cl.nightBrightness;
            const float bright = nb + (1.0f - nb) * Smooth(cl.skyLumNight, cl.skyLumDay, lum);
            const float mix = cl.zonePresets ? g_zoneTintMix : cl.tintMix;
            for (int i = 0; i < 3; ++i)
            {
                const float tn = T[i] / m;
                lit[i] = (cl.sunColor[i] * (1.0f - mix) + tn * mix) * bright;
                sh[i]  = (cl.shadowColor[i] * (1.0f - mix) + tn * 0.7f * mix) * bright;
                const float fl = cl.minLit * cl.shadowColor[i] / msh;
                if (lit[i] < fl) lit[i] = fl;
                if (sh[i] < fl * 0.6f) sh[i] = fl * 0.6f;
            }
        }
        else if (cloudMode)
        {
            for (int i = 0; i < 3; ++i)
            {
                float v = g_cloudColor[i] * cl.colorGain;
                const float fl = cl.minLit * cl.shadowColor[i] / msh;
                if (v < fl) v = fl;
                lit[i] = std::min(1.0f, v);
                sh[i]  = lit[i] * cl.shadowColor[i];
            }
        }

        const float zdk = cl.zonePresets ? g_zoneDarken : 1.0f;
        const float dk = (1.0f - (1.0f - cl.rainDarken) * rain) * zdk;
        for (int i = 0; i < 3; ++i) { lit[i] *= dk; sh[i] *= dk; }
    }

    float ComputeDayness(const CloudSettings& cl)
    {
        const float* T = nullptr;
        if (cl.colorSource == 5 && g_skyVValid)      T = g_skyVColor;
        else if (cl.colorSource != 0 && g_skyValid)  T = g_skyColor;
        if (T)
        {
            const float lum = 0.299f * T[0] + 0.587f * T[1] + 0.114f * T[2];
            return Smooth(cl.skyLumNight, cl.skyLumDay, lum);
        }
        float hour = 12.0f;
        if (ClientHour(hour))
            return 1.0f - NightWeight(hour);
        return 0.0f;
    }

    int FindPresetForArea(const CloudSettings& cl, int areaId)
    {
        for (size_t p = 0; p < cl.presets.size(); ++p)
            for (int id : cl.presets[p].areaIds)
                if (id == areaId) return static_cast<int>(p);
        return -1;
    }

    float StepToward(float cur, float target, float maxStep)
    {
        if (cur < target) return std::min(target, cur + maxStep);
        if (cur > target) return std::max(target, cur - maxStep);
        return target;
    }

    // --- shaped clouds ----------------------------------------------------------------------------

    struct Cloud
    {
        float rel[3];
        float half;
        int   cell;
        float flip;
        float weight;
        float bite;
        float dist;
    };

    uint32_t MapSalt()
    {
        char map[64] = {};
        uint32_t h = 0x9E3779B9u;
        if (ClientMapName(map, sizeof(map)))
            for (const char* c = map; *c; ++c)
                h = Mix(h ^ static_cast<unsigned char>(*c));
        return h;
    }

    void FindShapes(const CloudSettings& cl, const float cam[3], double now, const float wind[2], const double drift[2], float rain,
                    const D3DMATRIX& view, std::vector<Cloud>& out)
    {
        out.clear();
        const int animals = CloudShapesCount();
        const uint32_t salt = MapSalt();
        const float half = cl.shapeSize;
        if (animals > 0 && cl.testShape >= 0)
        {
            float fx = view.m[0][2], fy = view.m[1][2];
            const float len = sqrtf(fx * fx + fy * fy);
            if (len < 1e-3f) { fx = 1.0f; fy = 0.0f; } else { fx /= len; fy /= len; }
            Cloud c = { { fx * 3200.0f, fy * 3200.0f, cl.layerHeight }, half, cl.testShape % animals, 1.0f,
                        1.0f, 0.18f * cl.erode, 0.0f };
            out.push_back(c);
        }
        else if (animals > 0 && cl.shapesOn && cl.shapes > 0.0f && rain < 1.0f)
        {
            const double cell = std::max(kShapeRange * sqrt(3.14159265 / kShapesInLayer), cl.shapeSize * 2.6);
            const double ax = cam[0] - static_cast<double>(wind[0]) * now - drift[0];
            const double ay = cam[1] - static_cast<double>(wind[1]) * now - drift[1];
            const int reach = std::min(8, static_cast<int>(ceil(kShapeRange / cell)) + 1);
            const int cx = static_cast<int>(floor(ax / cell)), cy = static_cast<int>(floor(ay / cell));
            for (int dy = -reach; dy <= reach; ++dy)
                for (int dx = -reach; dx <= reach; ++dx)
                {
                    const int ix = cx + dx, iy = cy + dy;
                    const uint32_t h = Hash(ix, iy, 0u, salt);
                    if (U(Mix(h ^ 1u)) * 100.0f >= cl.shapes)
                        continue;
                    Cloud c = {};
                    c.cell = static_cast<int>(Mix(h ^ 2u) % static_cast<uint32_t>(animals));
                    c.flip = (Mix(h ^ 5u) & 1u) ? 1.0f : -1.0f;
                    c.half = half * (0.85f + 0.3f * U(Mix(h ^ 6u)));
                    c.bite = 0.18f * cl.erode;
                    const double m = std::min(0.45, c.half * 1.1 / cell);
                    c.rel[0] = static_cast<float>((ix + m + (1.0 - 2.0 * m) * U(Mix(h ^ 3u))) * cell - ax);
                    c.rel[1] = static_cast<float>((iy + m + (1.0 - 2.0 * m) * U(Mix(h ^ 4u))) * cell - ay);
                    c.rel[2] = cl.layerHeight;
                    const float flat = sqrtf(c.rel[0] * c.rel[0] + c.rel[1] * c.rel[1]);
                    c.weight = Smooth(kShapeRange, kShapeRange - 2500.0f, flat) * (1.0f - rain);
                    if (c.weight > 0.002f)
                        out.push_back(c);
                }
        }
        for (Cloud& c : out)
            c.dist = sqrtf(c.rel[0] * c.rel[0] + c.rel[1] * c.rel[1] + c.rel[2] * c.rel[2]);
        std::sort(out.begin(), out.end(), [](const Cloud& a, const Cloud& b) { return a.dist < b.dist; });
        if (out.size() > static_cast<size_t>(kShapesInLayer))
            out[kShapesInLayer - 1].weight *= Smooth(0.0f, 1500.0f, out[kShapesInLayer].dist - out[kShapesInLayer - 1].dist);
        if (out.size() > static_cast<size_t>(kShapesInLayer))
            out.resize(kShapesInLayer);
    }

    // --- pass helpers -----------------------------------------------------------------------------

    struct ClipVertex { float x, y, z, u, v; };
    struct CompVertex { float x, y, z, rhw, u, v; };

    const D3DRENDERSTATETYPE kTouched[] = {
        D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ZFUNC, D3DRS_ALPHATESTENABLE, D3DRS_ALPHABLENDENABLE,
        D3DRS_SRCBLEND, D3DRS_DESTBLEND, D3DRS_BLENDOP, D3DRS_CULLMODE, D3DRS_FOGENABLE,
        D3DRS_STENCILENABLE, D3DRS_SCISSORTESTENABLE, D3DRS_COLORWRITEENABLE, D3DRS_SRGBWRITEENABLE,
        D3DRS_SEPARATEALPHABLENDENABLE, D3DRS_SRCBLENDALPHA, D3DRS_DESTBLENDALPHA, D3DRS_BLENDOPALPHA,
        D3DRS_CLIPPING,
    };
    constexpr int kTouchedCount = sizeof(kTouched) / sizeof(kTouched[0]);

    std::vector<Cloud> g_shapes;

    void FillShapeConstants(const CloudSettings& cl, float* pc56, float* pc184, float rain)
    {
        for (size_t n = 0; n < g_shapes.size(); ++n)
        {
            const Cloud& c = g_shapes[n];
            float* q = &pc56[n * 16];
            const float f[3] = { c.rel[0] / c.dist, c.rel[1] / c.dist, c.rel[2] / c.dist };
            float r[3] = { f[1], -f[0], 0.0f };
            float rl = sqrtf(r[0] * r[0] + r[1] * r[1]);
            if (rl < 1e-3f) { r[0] = 1.0f; r[1] = 0.0f; rl = 1.0f; }
            r[0] /= rl; r[1] /= rl;
            const float u[3] = { r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0] };
            q[0] = f[0]; q[1] = f[1]; q[2] = f[2]; q[3] = c.dist / c.half;
            q[4] = r[0] * c.flip; q[5] = r[1] * c.flip; q[6] = 0.0f; q[7] = c.weight;
            q[8] = u[0]; q[9] = u[1]; q[10] = u[2]; q[11] = 0.0f;
            q[12] = (c.cell % kCloudCellsSide) * 0.25f; q[13] = (c.cell / kCloudCellsSide) * 0.25f; q[14] = c.bite;
            q[15] = -0.15f + cl.cutoutWidth * 0.3f;
        }
        for (size_t n = g_shapes.size(); n < static_cast<size_t>(kShapesInLayer); ++n)
        {
            memset(&pc56[n * 16], 0, 16 * sizeof(float));
            pc56[n * 16 + 2] = 1.0f;
        }
        pc184[0] = 0.02f + cl.softness * 0.15f;
        pc184[1] = cl.clearing;
        pc184[2] = cl.opacity;
        pc184[3] = rain;
    }

    void DrawQuad(IDirect3DDevice9* dev, UINT w, UINT h, float quadZ)
    {
        auto* d = dev->lpVtbl;
        const float halfPx[4] = { -1.0f / static_cast<float>(w), 1.0f / static_cast<float>(h), quadZ, 0.0f };
        d->SetVertexShaderConstantF(dev, 0, halfPx, 1);
        const ClipVertex q[4] = {
            { -1.0f,  1.0f, 0.0f, 0.0f, 0.0f },
            {  1.0f,  1.0f, 0.0f, 1.0f, 0.0f },
            { -1.0f, -1.0f, 0.0f, 0.0f, 1.0f },
            {  1.0f, -1.0f, 0.0f, 1.0f, 1.0f },
        };
        d->SetFVF(dev, D3DFVF_XYZ | D3DFVF_TEX1);
        d->DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof(ClipVertex));
    }

    bool DrawWowLayer(IDirect3DDevice9* dev, const CloudSettings& cl, const CloudLayerSettings& lc, float t,
                      const D3DMATRIX& inv, const float sun[3], const float lit[3], const float sh[3],
                      bool withShapes, bool offscreen, UINT w, UINT h, float quadZ)
    {
        auto* d = dev->lpVtbl;
        const float lcCoverage = ZoneCloudCover(lc.coverage);   // the zone's profile; rain closes the sky all the same
        const float rainCovTarget = (lc.rainCoverage >= 0.0f) ? lc.rainCoverage : lc.coverage + (cl.rainCoverage - cl.layer1.coverage);
        const float rainOpaTarget = (lc.rainOpacity >= 0.0f) ? lc.rainOpacity : lc.opacity + (cl.rainOpacity - cl.layer1.opacity);
        const float covAdd = cl.zonePresets ? g_zoneCoverageAdd : 0.0f;
        const float covBase = lcCoverage + (rainCovTarget - lcCoverage) * g_rainBlend + covAdd;
        const float cov = std::clamp(covBase, 0.0f, 1.0f);
        const float lcOpacity = ZoneCloudOpacity(lc.opacity);
        float opa = lcOpacity + (rainOpaTarget - lcOpacity) * g_rainBlend;

        const bool useDayTrans = (cl.dayTransparency < 0) ? (cl.style == 1) : (cl.dayTransparency != 0);
        if (useDayTrans)
            opa *= 1.0f - cl.dayTransparencyAmount * g_dayness * (1.0f - g_rainBlend);

        if (opa <= 0.001f && !cl.debug && !cl.testMode && (!withShapes || g_shapes.empty()))
            return false;

        const float thr = 0.74f + (cl.thrFloor - 0.74f) * powf(cov, 2.5f);

        const int a = cl.upAxis, b = (a + 1) % 3, c = (a + 2) % 3;
        float up[4] = {}, e1[4] = {}, e2[4] = {};
        up[a] = cl.upSign; e1[b] = 1.0f; e2[c] = 1.0f;

        float az, el;
        if (cl.useDynamicSun)
        {
            az = atan2f(sun[1], sun[0]);
            el = asinf(std::clamp(sun[2], -1.0f, 1.0f));
        }
        else
        {
            constexpr float deg = 0.01745329252f;
            az = cl.sunAzimuth * deg;
            el = cl.sunElevation * deg;
        }
        const float sunLen = 0.05f + 0.13f * (1.0f - sinf(std::max(el, 0.0f)));
        const float noiseOffX = lc.noiseSeed * 12.9898f;
        const float noiseOffY = lc.noiseSeed * 78.233f;

        float pc[47 * 4] = {};
        for (int r = 0; r < 4; ++r)
            for (int col = 0; col < 4; ++col)
                pc[r * 4 + col] = inv.m[r][col];
        pc[16] = t;
        pc[17] = lc.scale;
        pc[18] = thr;
        pc[19] = lc.softness < 0.01f ? 0.01f : lc.softness;
        pc[20] = lc.windX;
        pc[21] = lc.windY;
        pc[22] = opa;
        pc[23] = lc.horizonFade;
        pc[24] = cosf(az) * sunLen;
        pc[25] = sinf(az) * sunLen;
        pc[26] = cl.testMode ? 1.0f : 0.0f;
        pc[27] = lc.dome;
        pc[28] = up[0]; pc[29] = up[1]; pc[30] = up[2]; pc[31] = 0.0f;
        pc[32] = e1[0]; pc[33] = e1[1]; pc[34] = e1[2]; pc[35] = 0.0f;
        pc[36] = e2[0]; pc[37] = e2[1]; pc[38] = e2[2]; pc[39] = 0.0f;
        pc[40] = lit[0]; pc[41] = lit[1]; pc[42] = lit[2]; pc[43] = static_cast<float>(cl.debug);
        pc[44] = sh[0];  pc[45] = sh[1];  pc[46] = sh[2];  pc[47] = 1.0f;
        pc[48] = lc.evolve;
        pc[49] = lc.detail;
        pc[50] = lc.bandSoftness < 0.005f ? 0.005f : lc.bandSoftness;
        pc[51] = 0.0f;
        pc[52] = noiseOffX;
        pc[53] = noiseOffY;

        d->SetRenderState(dev, D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        d->SetRenderState(dev, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        if (offscreen)
        {
            // Rendering un-premultiplied (col, a) onto a cleared (0,0,0,0) target:
            // RGB = col*a + dst.rgb*(1-a) and A = a + dst.a*(1-a), producing exact premultiplied RGBA.
            d->SetRenderState(dev, D3DRS_SEPARATEALPHABLENDENABLE, TRUE);
            d->SetRenderState(dev, D3DRS_SRCBLENDALPHA, D3DBLEND_ONE);
            d->SetRenderState(dev, D3DRS_DESTBLENDALPHA, D3DBLEND_INVSRCALPHA);
            d->SetRenderState(dev, D3DRS_BLENDOPALPHA, D3DBLENDOP_ADD);
        }
        else
        {
            d->SetRenderState(dev, D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
        }
        if (withShapes && !g_shapes.empty() && g_psWowShaped)
        {
            FillShapeConstants(cl, &pc[56], &pc[184], g_rainBlend);
            d->SetPixelShader(dev, g_psWowShaped);
            d->SetPixelShaderConstantF(dev, 0, pc, 47);
        }
        else
        {
            d->SetPixelShader(dev, g_psWow);
            d->SetPixelShaderConstantF(dev, 0, pc, 14);
        }
        DrawQuad(dev, w, h, quadZ);
        return true;
    }

    void CompositeCloudRT(IDirect3DDevice9* dev, UINT dstW, UINT dstH)
    {
        auto* d = dev->lpVtbl;
        const CloudSettings& cl = g_cfg.clouds;

        IDirect3DSurface9* oldDS = nullptr;
        d->GetDepthStencilSurface(dev, &oldDS);
        g_sb->lpVtbl->Capture(g_sb);
        DWORD saved[kTouchedCount];
        for (int i = 0; i < kTouchedCount; ++i)
            d->GetRenderState(dev, kTouched[i], &saved[i]);
        IDirect3DBaseTexture9*       oldTex0 = nullptr;
        IDirect3DVertexShader9*      oldVS   = nullptr;
        IDirect3DPixelShader9*       oldPS   = nullptr;
        IDirect3DVertexDeclaration9* oldDecl = nullptr;
        DWORD                        oldFVF  = 0;
        d->GetTexture(dev, 0, &oldTex0);
        d->GetVertexShader(dev, &oldVS);
        d->GetPixelShader(dev, &oldPS);
        d->GetVertexDeclaration(dev, &oldDecl);
        d->GetFVF(dev, &oldFVF);

        d->SetDepthStencilSurface(dev, nullptr);
        d->SetRenderState(dev, D3DRS_ZENABLE,                  D3DZB_FALSE);
        d->SetRenderState(dev, D3DRS_ZWRITEENABLE,             FALSE);
        d->SetRenderState(dev, D3DRS_ALPHATESTENABLE,          FALSE);
        d->SetRenderState(dev, D3DRS_ALPHABLENDENABLE,         TRUE);
        d->SetRenderState(dev, D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
        d->SetRenderState(dev, D3DRS_SRCBLEND,                 D3DBLEND_ONE);
        d->SetRenderState(dev, D3DRS_DESTBLEND,                D3DBLEND_INVSRCALPHA);
        d->SetRenderState(dev, D3DRS_BLENDOP,                  D3DBLENDOP_ADD);
        d->SetRenderState(dev, D3DRS_CULLMODE,                 D3DCULL_NONE);
        d->SetRenderState(dev, D3DRS_FOGENABLE,                FALSE);
        d->SetRenderState(dev, D3DRS_STENCILENABLE,            FALSE);
        d->SetRenderState(dev, D3DRS_SCISSORTESTENABLE,        FALSE);
        d->SetRenderState(dev, D3DRS_CLIPPING,                 FALSE);
        d->SetRenderState(dev, D3DRS_COLORWRITEENABLE,
                          cl.writeAlpha ? 0xF : (D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE));
        d->SetRenderState(dev, D3DRS_SRGBWRITEENABLE,          FALSE);
        d->SetSamplerState(dev, 0, D3DSAMP_ADDRESSU,    D3DTADDRESS_CLAMP);
        d->SetSamplerState(dev, 0, D3DSAMP_ADDRESSV,    D3DTADDRESS_CLAMP);
        d->SetSamplerState(dev, 0, D3DSAMP_MINFILTER,   D3DTEXF_LINEAR);
        d->SetSamplerState(dev, 0, D3DSAMP_MAGFILTER,   D3DTEXF_LINEAR);
        d->SetSamplerState(dev, 0, D3DSAMP_MIPFILTER,   D3DTEXF_NONE);
        d->SetSamplerState(dev, 0, D3DSAMP_SRGBTEXTURE, 0);
        d->SetTexture(dev, 0, reinterpret_cast<IDirect3DBaseTexture9*>(g_cloudTex));
        d->SetVertexShader(dev, nullptr);
        d->SetPixelShader(dev, g_psComp);
        d->SetFVF(dev, D3DFVF_XYZRHW | D3DFVF_TEX1);

        const float fw = static_cast<float>(dstW) - 0.5f;
        const float fh = static_cast<float>(dstH) - 0.5f;
        const CompVertex q[4] = {
            { -0.5f, -0.5f, 0.0f, 1.0f, 0.0f, 0.0f },
            {  fw,   -0.5f, 0.0f, 1.0f, 1.0f, 0.0f },
            { -0.5f,  fh,   0.0f, 1.0f, 0.0f, 1.0f },
            {  fw,    fh,   0.0f, 1.0f, 1.0f, 1.0f },
        };
        d->DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof(CompVertex));

        for (int i = 0; i < kTouchedCount; ++i)
            d->SetRenderState(dev, kTouched[i], saved[i]);
        d->SetTexture(dev, 0, oldTex0);
        d->SetVertexShader(dev, oldVS);
        d->SetPixelShader(dev, oldPS);
        d->SetFVF(dev, oldFVF);
        if (oldDecl)
            d->SetVertexDeclaration(dev, oldDecl);
        d->SetDepthStencilSurface(dev, oldDS);
        g_sb->lpVtbl->Apply(g_sb);
        SafeRelease(oldDS);
        SafeRelease(oldTex0);
        SafeRelease(oldVS);
        SafeRelease(oldPS);
        SafeRelease(oldDecl);
    }

    bool DrawAllLayers(IDirect3DDevice9* dev, bool atSky, bool offscreen, UINT w, UINT h, const D3DMATRIX& view,
                       const D3DMATRIX& inv, const float cam[3], bool logThis)
    {
        const CloudSettings& cl = g_cfg.clouds;
        float sun[3] = { 0.5f, 0.3f, 0.81f };
        SunDirection(sun);

        const float rain = (cl.style == 1) ? g_rainBlend : g_overcast;
        const float wr = cl.windDeg * 0.0174532925f;
        const float windSpeed = cl.style == 1 ? cl.sky2ShapeWindSpeed : cl.windSpeed;
        const float wind[2] = { cosf(wr) * windSpeed, sinf(wr) * windSpeed };
        double drift[2] = {};
        if (cl.style != 1)
            WindCloudDrift(drift);   // what the shared wind has added (zones.cpp)
        const double now = UtcSeconds();
        const double shapeClock = cl.style == 1 && g_sky2ShapeClock > 0.0
            ? g_sky2ShapeClock : now + g_style0Offset;

        if (g_atlas && (cl.style == 0 || (cl.shapesOn && cl.shapes > 0.0f) || cl.testShape >= 0))
            FindShapes(cl, cam, shapeClock, wind, drift, rain, view, g_shapes);
        else
            g_shapes.clear();

        float classicLit[3] = {}, classicShade[3] = {}, fog[3] = {};
        ComputeClassicColors(cl, sun, g_overcast, classicLit, classicShade, fog);

        float wowLit[3] = {}, wowShade[3] = {};
        ComputeWowColors(cl, sun, g_rainBlend, wowLit, wowShade);

        const float covAdd = cl.zonePresets ? g_zoneCoverageAdd : 0.0f;
        const float clearCover = std::clamp(ZoneCloudCover(cl.cover) + covAdd, 0.0f, 1.0f);
        const float layerCover = clearCover + (1.5f - clearCover) * g_overcast;
        const bool drawClassic = (layerCover > 0.0f && cl.opacity > 0.0f) || !g_shapes.empty() || cl.debug != 0 || cl.testMode;

        if (logThis)
        {
            const int shapes = static_cast<int>(g_shapes.size());
            Log("clouds: style=%d layers=1%s%s renderScale=%.2f shapes=%d/%d rain=%.2f (wow=%.2f) "
                "zoneDarken=%.2f zoneSpeed=%.2f zoneCovAdd=%.2f",
                cl.style, cl.layer2.enabled ? "+2" : "", cl.layer3.enabled ? "+3" : "", cl.renderScale,
                shapes, CloudShapesCount(), g_overcast, g_rainBlend, g_zoneDarken, g_zoneSpeedMult, g_zoneCoverageAdd);
            Log("clouds: sun (%.2f %.2f %.2f) classicLit (%.2f %.2f %.2f) wowLit (%.2f %.2f %.2f) wowShade (%.2f %.2f %.2f)",
                sun[0], sun[1], sun[2], classicLit[0], classicLit[1], classicLit[2],
                wowLit[0], wowLit[1], wowLit[2], wowShade[0], wowShade[1], wowShade[2]);
            for (const Cloud& c : g_shapes)
                Log("clouds:   shape %s at (%.0f %.0f %.0f) yards, %.0f wide, formed %.2f",
                    CloudShapeName(c.cell), c.rel[0], c.rel[1], c.rel[2], c.half * 2.0f, c.weight);
        }

        // --- save state once across all layers ---
        auto* d = dev->lpVtbl;
        g_sb->lpVtbl->Capture(g_sb);
        DWORD saved[kTouchedCount];
        for (int i = 0; i < kTouchedCount; ++i)
            d->GetRenderState(dev, kTouched[i], &saved[i]);
        IDirect3DBaseTexture9*       oldTex[2] = {};
        IDirect3DVertexShader9*      oldVS     = nullptr;
        IDirect3DPixelShader9*       oldPS     = nullptr;
        IDirect3DVertexDeclaration9* oldDecl   = nullptr;
        DWORD                        oldFVF    = 0;
        d->GetTexture(dev, 0, &oldTex[0]);
        d->GetTexture(dev, 1, &oldTex[1]);
        d->GetVertexShader(dev, &oldVS);
        d->GetPixelShader(dev, &oldPS);
        d->GetVertexDeclaration(dev, &oldDecl);
        d->GetFVF(dev, &oldFVF);

        d->SetRenderState(dev, D3DRS_ZENABLE,           atSky ? D3DZB_FALSE : D3DZB_TRUE);
        d->SetRenderState(dev, D3DRS_ZWRITEENABLE,      FALSE);
        d->SetRenderState(dev, D3DRS_ZFUNC,             D3DCMP_LESSEQUAL);
        d->SetRenderState(dev, D3DRS_ALPHATESTENABLE,   FALSE);
        d->SetRenderState(dev, D3DRS_ALPHABLENDENABLE,  TRUE);
        d->SetRenderState(dev, D3DRS_BLENDOP,           D3DBLENDOP_ADD);
        d->SetRenderState(dev, D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
        d->SetRenderState(dev, D3DRS_CULLMODE,          D3DCULL_NONE);
        d->SetRenderState(dev, D3DRS_FOGENABLE,         FALSE);
        d->SetRenderState(dev, D3DRS_STENCILENABLE,     FALSE);
        d->SetRenderState(dev, D3DRS_SCISSORTESTENABLE, FALSE);
        d->SetRenderState(dev, D3DRS_CLIPPING,          TRUE);
        d->SetRenderState(dev, D3DRS_COLORWRITEENABLE,
                          (offscreen || cl.writeAlpha) ? 0xF : (D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE));
        d->SetRenderState(dev, D3DRS_SRGBWRITEENABLE,   FALSE);
        for (DWORD s = 0; s < 2; ++s)
        {
            const DWORD address = s == 0 ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP;
            d->SetSamplerState(dev, s, D3DSAMP_ADDRESSU,  address);
            d->SetSamplerState(dev, s, D3DSAMP_ADDRESSV,  address);
            d->SetSamplerState(dev, s, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
            d->SetSamplerState(dev, s, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
            d->SetSamplerState(dev, s, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
            d->SetSamplerState(dev, s, D3DSAMP_MAXMIPLEVEL, 0);
            d->SetSamplerState(dev, s, D3DSAMP_MIPMAPLODBIAS, 0);
            d->SetSamplerState(dev, s, D3DSAMP_SRGBTEXTURE, 0);
        }
        d->SetTexture(dev, 0, reinterpret_cast<IDirect3DBaseTexture9*>(g_noise));
        d->SetTexture(dev, 1, reinterpret_cast<IDirect3DBaseTexture9*>(g_atlas ? g_atlas : g_noise));
        d->SetVertexShader(dev, g_vs);

        const float quadZ = atSky ? 0.0f : cl.quadDepth;
        bool any = false;

        CloudCoverNow cover;
        if (cl.style == 2 && layerCover > 0.0f && CloudsCoverNow(dev, cam, cover))
        {
            CloudVolumeLook look = {};
            memcpy(look.sun, sun, sizeof(look.sun));
            memcpy(look.lit, classicLit, sizeof(look.lit));
            memcpy(look.shade, classicShade, sizeof(look.shade));
            memcpy(look.fog, fog, sizeof(look.fog));
            // White in the day's sun, and the shaded side in the sky's own colour, a little toward violet (the owner's
            // reference, 2026-12-27); the sunset's and the night's light keep theirs.
            const float top = (std::max)({ look.lit[0], look.lit[1], look.lit[2], 1e-3f });
            const float day = Smooth(0.75f, 0.94f, look.lit[2] / top) * (1.0f - Smooth(0.0f, 0.15f, look.lit[2] - look.lit[0]));
            const float bright = 0.30f * look.lit[0] + 0.59f * look.lit[1] + 0.11f * look.lit[2];
            const float skyLight = (std::max)(0.30f * fog[0] + 0.59f * fog[1] + 0.11f * fog[2], 0.03f);
            const float violet[3] = { 1.05f, 0.94f, 1.20f };
            for (int i = 0; i < 3; ++i)
            {
                look.lit[i] += (top - look.lit[i]) * 0.8f * day;
                const float hue = (0.55f + 0.45f * std::clamp(fog[i] / skyLight, 0.4f, 1.9f)) * violet[i];
                look.shade[i] += (bright * 0.60f * hue - look.shade[i]) * cl.volSkyTint;
                look.lit[i] *= cl.volBrightness;
                look.shade[i] *= cl.volBrightness;
            }
            look.opacity = (std::min)(ZoneCloudOpacity(cl.volOpacity), 1.0f);
            if (cl.volDayClear > 0.0f)
                look.opacity *= 1.0f - cl.volDayClear * g_dayness * (1.0f - g_overcast);
            look.horizon = (std::max)(cl.horizon * cl.volHorizon, 0.005f);
            look.puffiness = ZoneCloudPuffiness(cl.puffiness);
            look.detail = cl.volDetail;
            look.density = 1.0f;
            look.glow = cl.volGlow;
            look.shading = cl.volShading;
            look.soft = ZoneCloudSoftness(cl.softness);
            look.storm = cl.volStorm;
            look.cel = cl.celShading;
            look.fine = cl.renderScale >= 0.75f;
            look.bands = (std::max)(cl.bandSoftness, 0.005f);
            look.haze = cl.haze;
            look.rain = g_overcast;
            look.thickness = cover.height * 0.36f * cl.volThickness;
            any = CloudVolumeDraw(dev, g_vs, inv, cover, look, w, h, quadZ);
        }
        if (cl.style != 1)   // over the volumetric ones, the shaped clouds alone
        {
            if (cl.style == 2 ? any && !g_shapes.empty() && cl.shapesOn : drawClassic && g_noise)
            {
                const float big = cl.scale * (1.0f + cl.layerSoftness);
                const float size[4] = { big, big * 0.43f, big * 0.19f, cl.scale * 3.7f };
                const float base[4] = { 1.0f, 1.25f, 1.6f, 0.7f };
                float layers[16];
                for (int l = 0; l < 4; ++l)
                {
                    const float speed = 1.0f + (base[l] - 1.0f) * cl.reshape;
                    layers[l * 4 + 0] = static_cast<float>(Frac((cam[0] - (wind[0] * shapeClock + drift[0]) * speed) / size[l]));
                    layers[l * 4 + 1] = static_cast<float>(Frac((cam[1] - (wind[1] * shapeClock + drift[1]) * speed) / size[l]));
                    layers[l * 4 + 2] = 1.0f / size[l];
                    layers[l * 4 + 3] = 0.0f;
                }
                const float clearOpacity = ZoneCloudOpacity(cl.opacity);
                float opa = clearOpacity + (0.95f - clearOpacity) * g_overcast;
                if (cl.dayTransparency > 0)
                    opa *= 1.0f - cl.dayTransparencyAmount * g_dayness * (1.0f - g_overcast);

                float pc[48 * 4] = {};
                for (int r = 0; r < 4; ++r)
                    for (int col = 0; col < 4; ++col)
                        pc[r * 4 + col] = inv.m[r][col];
                pc[16] = sun[0]; pc[17] = sun[1]; pc[18] = sun[2]; pc[19] = cl.style == 2 ? 0.0f : layerCover;
                pc[20] = classicLit[0]; pc[21] = classicLit[1]; pc[22] = classicLit[2]; pc[23] = opa;
                pc[24] = classicShade[0]; pc[25] = classicShade[1]; pc[26] = classicShade[2]; pc[27] = cl.shadeSky;
                pc[28] = cl.layerHeight; pc[29] = 0.02f + cl.softness * 0.25f; pc[30] = 1.0f + cl.layerSoftness * 15.0f;
                pc[31] = static_cast<float>(cl.debug);
                memcpy(&pc[32], layers, sizeof(layers));
                pc[48] = fog[0]; pc[49] = fog[1]; pc[50] = fog[2]; pc[51] = 1.0f / cl.haze;
                pc[52] = cl.horizon; pc[53] = ZoneCloudSoftness(cl.layerSoftness); pc[54] = ZoneCloudPuffiness(cl.puffiness); pc[55] = cl.dome;
                FillShapeConstants(cl, &pc[56], &pc[184], g_overcast);
                pc[188] = cl.celShading ? 1.0f : 0.0f;
                pc[189] = cl.bandSoftness < 0.005f ? 0.005f : cl.bandSoftness;

                d->SetRenderState(dev, D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
                d->SetRenderState(dev, D3DRS_SRCBLEND, D3DBLEND_ONE);
                d->SetRenderState(dev, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
                d->SetPixelShader(dev, (g_shapes.empty() || !g_psShaped) ? g_ps : g_psShaped);
                d->SetPixelShaderConstantF(dev, 0, pc, 48);
                DrawQuad(dev, w, h, quadZ);
                any = true;
            }
        }
        else
        {
            const float t1 = static_cast<float>(fmod(g_animTime[0], 36000.0));
            const float t2 = static_cast<float>(fmod(g_animTime[1], 36000.0));
            const float t3 = static_cast<float>(fmod(g_animTime[2], 36000.0));
            if (DrawWowLayer(dev, cl, cl.layer1, t1, inv, sun, wowLit, wowShade, true, offscreen, w, h, quadZ))
                any = true;
            if (cl.layer2.enabled && DrawWowLayer(dev, cl, cl.layer2, t2, inv, sun, wowLit, wowShade, false, offscreen, w, h, quadZ))
                any = true;
            if (cl.layer3.enabled && DrawWowLayer(dev, cl, cl.layer3, t3, inv, sun, wowLit, wowShade, false, offscreen, w, h, quadZ))
                any = true;
        }

        // --- restore ---
        for (int i = 0; i < kTouchedCount; ++i)
            d->SetRenderState(dev, kTouched[i], saved[i]);
        d->SetTexture(dev, 0, oldTex[0]);
        d->SetTexture(dev, 1, oldTex[1]);
        d->SetVertexShader(dev, oldVS);
        d->SetPixelShader(dev, oldPS);
        d->SetFVF(dev, oldFVF);
        if (oldDecl)
            d->SetVertexDeclaration(dev, oldDecl);
        g_sb->lpVtbl->Apply(g_sb);
        SafeRelease(oldTex[0]);
        SafeRelease(oldTex[1]);
        SafeRelease(oldVS);
        SafeRelease(oldPS);
        SafeRelease(oldDecl);
        return any;
    }
}

bool CloudsDraw(IDirect3DDevice9* dev, bool atSky)
{
    const CloudSettings& cl = g_cfg.clouds;
    const bool logThis = g_probe;
    g_probe = false;
    float cam[3];
    D3DMATRIX view, proj;
    if (g_failed || !(ClientCamera(cam) || ClientPlayer(cam)) || !SunCamera(view, proj))
    {
        if (logThis)
            Log("clouds: skipped: %s", g_failed ? "resources failed" : "no camera yet");
        return false;
    }
    if (cl.shapesOn)
        CloudShapesStart();
    auto* d = dev->lpVtbl;
    if (!g_sb && FAILED(d->CreateStateBlock(dev, D3DSBT_ALL, &g_sb)))
        g_sb = nullptr;
    if (!g_sb || !MakeShaders(dev))
    {
        g_failed = true;
        Log("clouds: resources unavailable: no clouds until the next device reset");
        return false;
    }
    if (cl.style != 1 && !g_noise && !MakeNoise(dev))
    {
        if (logThis)
            Log("clouds: skipped: the noise is still being made");
        return false;
    }
    if (cl.shapesOn && !g_atlas && CloudShapesAtlas() && !MakeAtlas(dev))
        SafeRelease(g_atlas);

    IDirect3DSurface9* rt = nullptr;
    d->GetRenderTarget(dev, 0, &rt);
    if (!rt)
        return false;
    D3DSURFACE_DESC rd = {};
    rt->lpVtbl->GetDesc(rt, &rd);

    if (!atSky)
    {
        IDirect3DSurface9* zs = nullptr;
        const bool haveZ = SUCCEEDED(d->GetDepthStencilSurface(dev, &zs)) && zs != nullptr;
        if (zs) zs->lpVtbl->Release(zs);
        if (!haveZ)
        {
            rt->lpVtbl->Release(rt);
            return false;
        }
    }

    if (NeedScreenSample(cl) && (!atSky || cl.colorSource == 1))
        SampleSky(dev, rt, rd, view);

    D3DMATRIX vp, inv;
    Mul(view, proj, vp);
    if (!Invert(vp, inv))
    {
        rt->lpVtbl->Release(rt);
        return false;
    }

    bool drew = false;
    if (atSky && cl.renderScale < 0.999f && cl.renderScale > 0.0f && rd.MultiSampleType == D3DMULTISAMPLE_NONE)
    {
        UINT w = static_cast<UINT>(rd.Width * cl.renderScale);
        UINT h = static_cast<UINT>(rd.Height * cl.renderScale);
        if (w < 1) w = 1;
        if (h < 1) h = 1;
        if (EnsureCloudRT(dev, w, h) && EnsureCompShader(dev))
        {
            IDirect3DSurface9* oldDS = nullptr;
            d->GetDepthStencilSurface(dev, &oldDS);
            D3DVIEWPORT9 oldVp = {};
            const bool haveVp = SUCCEEDED(d->GetViewport(dev, &oldVp));
            DWORD oldScissor = 0;
            d->GetRenderState(dev, D3DRS_SCISSORTESTENABLE, &oldScissor);
            if (SUCCEEDED(d->SetRenderTarget(dev, 0, g_cloudRT)))
            {
                static bool loggedScale = false;
                if (!loggedScale)
                {
                    loggedScale = true;
                    Log("clouds: renderScale=%.2f active at %ux%u (A8R8G8B8 alpha-composited onto full-res sky)",
                        cl.renderScale, w, h);
                }
                d->SetDepthStencilSurface(dev, nullptr);
                d->SetRenderState(dev, D3DRS_SCISSORTESTENABLE, FALSE);
                const D3DVIEWPORT9 vp = { 0, 0, w, h, 0.0f, 1.0f };
                d->SetViewport(dev, &vp);
                const bool cleared = SUCCEEDED(d->Clear(dev, 0, nullptr, D3DCLEAR_TARGET, 0x00000000, 0.0f, 0));
                if (cleared)
                    drew = DrawAllLayers(dev, true, true, w, h, view, inv, cam, logThis);
                d->SetRenderTarget(dev, 0, rt);
                d->SetDepthStencilSurface(dev, oldDS);
                if (haveVp)
                    d->SetViewport(dev, &oldVp);
                d->SetRenderState(dev, D3DRS_SCISSORTESTENABLE, oldScissor);
                SafeRelease(oldDS);
                if (cleared)
                {
                    if (drew)
                        CompositeCloudRT(dev, rd.Width, rd.Height);
                    rt->lpVtbl->Release(rt);
                    return drew;
                }
            }
            else
            {
                SafeRelease(oldDS);
            }
        }
    }
    else if (atSky && cl.renderScale < 0.999f && cl.renderScale > 0.0f && rd.MultiSampleType != D3DMULTISAMPLE_NONE)
    {
        static bool loggedMsaa = false;
        if (!loggedMsaa)
        {
            loggedMsaa = true;
            Log("clouds: renderScale=%.2f disabled while MSAA is active (MultiSampleType=%u); rendering at full resolution",
                cl.renderScale, static_cast<unsigned>(rd.MultiSampleType));
        }
    }

    drew = DrawAllLayers(dev, atSky, false, rd.Width, rd.Height, view, inv, cam, logThis);
    rt->lpVtbl->Release(rt);
    return drew;
}

void CloudsFrameEnd()
{
    ++g_frame;
    const CloudSettings& cl = g_cfg.clouds;
    const double now = Now();
    float dt = (g_lastFrameAt < 0.0) ? (1.0f / 60.0f) : static_cast<float>(now - g_lastFrameAt);
    g_lastFrameAt = now;
    if (dt < 0.0f || dt > 0.25f)
        dt = 1.0f / 60.0f;

    if (!g_zoneTintInit)
    {
        g_zoneTintMix = cl.tintMix;
        g_zoneTintInit = true;
    }

    // Update sky-color weather baseline + CMapWeather slots/pulse/packet state.
    const bool haveSkyLum = g_skyVValid;
    const float skyLum = haveSkyLum ? (g_skyVColor[0] + g_skyVColor[1] + g_skyVColor[2]) / 3.0f : 0.0f;
    WeatherUpdate(now, haveSkyLum, skyLum);

    g_dayness = ComputeDayness(cl);

    float wgrade = 0.0f;
    const char* wxSrc = nullptr;
    const int wtype = WeatherEffective(wgrade, wxSrc);

    // Classic style 0 target (falls back to WaterRainAmount when neither packet nor client slot reports active weather)
    float classicAmount = (wtype >= 1 && wtype <= 3) ? wgrade : WaterRainAmount();
    const float classicTarget = std::min(1.0f, std::clamp(classicAmount, 0.0f, 1.0f) * 2.0f);
    const float ease = g_overcastLast > 0.0
        ? static_cast<float>(1.0 - exp(-(now - g_overcastLast) * (cl.zonePresets ? g_zoneWeatherBlendSpeedMult : 1.0f) / cl.transitionTime))
        : 1.0f;
    g_overcast += (classicTarget - g_overcast) * std::min(1.0f, ease);
    g_overcastLast = now;

    // WoW-Clouds style 1 linear weather blend
    const float wowTarget = (wtype >= 1 && wtype <= 3 && wgrade >= cl.wxIntensityMin) ? 1.0f : 0.0f;
    const float wxStep = cl.rainBlendSpeed * (cl.zonePresets ? g_zoneWeatherBlendSpeedMult : 1.0f) * dt;
    g_rainBlend = StepToward(g_rainBlend, wowTarget, wxStep);

    // Zone presets by AreaId and zone cloud profile (zones.cpp)
    const int areaId = ClientAreaId();
    if (cl.areaLog && (g_frame % 60) == 0)
        Log("clouds: [AREAID] frame=%lu areaId=%d", static_cast<unsigned long>(g_frame), areaId);

    const int idx = (cl.zonePresets && areaId >= 0) ? FindPresetForArea(cl, areaId) : -1;
    g_lastAreaId = areaId;
    g_lastPresetIdx = idx;

    const ZoneLook zone = g_cfg.zones.clouds ? ZoneLookOf(ZoneCurrent(), true) : ZoneLook();
    const float targetDarken   = g_cfg.zones.clouds ? zone.cloudBrightness
                                                    : ((idx >= 0) ? cl.presets[idx].darken                : 1.0f);
    const float targetSpeed    = g_cfg.zones.clouds ? zone.cloudSpeed
                                                    : ((idx >= 0) ? cl.presets[idx].speedMult             : 1.0f);
    const float targetCovAdd   = (idx >= 0) ? cl.presets[idx].coverageAdd           : 0.0f;
    const float targetTintMix  = g_cfg.zones.clouds ? (zone.cloudSkyTint >= 0.0f ? zone.cloudSkyTint : cl.tintMix)
                                                    : ((idx >= 0) ? cl.presets[idx].tintMix               : cl.tintMix);
    const float targetWxMult   = g_cfg.zones.clouds ? zone.cloudWeather
                                                    : ((idx >= 0) ? cl.presets[idx].weatherBlendSpeedMult : 1.0f);

    g_zoneDarken                = StepToward(g_zoneDarken,              targetDarken,  cl.zoneDarkenBlendSpeed * dt);
    g_zoneSpeedMult             = StepToward(g_zoneSpeedMult,           targetSpeed,   cl.zoneSpeedBlendSpeed * dt);
    g_zoneCoverageAdd           = StepToward(g_zoneCoverageAdd,         targetCovAdd,  cl.zoneCoverageBlendSpeed * dt);
    g_zoneTintMix               = StepToward(g_zoneTintMix,             targetTintMix, cl.zoneTintMixBlendSpeed * dt);
    g_zoneWeatherBlendSpeedMult = StepToward(g_zoneWeatherBlendSpeedMult, targetWxMult, cl.zoneWeatherBlendSpeedMultBlendSpeed * dt);

    float windDir[2], windNow = 1.0f;
    WindLive(windDir, windNow);   // the shared wind's strength speeds the Stylized layers too (zones.cpp)
    const double animDt = static_cast<double>(dt) * cl.animationSpeed * (cl.zonePresets ? g_zoneSpeedMult : 1.0f) * windNow;
    if (g_sky2ShapeClock == 0.0)
        g_sky2ShapeClock = UtcSeconds();
    g_sky2ShapeClock += animDt;
    g_animTime[0] += animDt * cl.layer1.timeScale;
    g_animTime[1] += animDt * cl.layer2.timeScale;
    g_animTime[2] += animDt * cl.layer3.timeScale;
    const double style0Rate = static_cast<double>(cl.animationSpeed) * (cl.zonePresets ? static_cast<double>(g_zoneSpeedMult) : 1.0);
    g_style0Offset += static_cast<double>(dt) * (style0Rate - 1.0);

    if (cl.presetLog && (g_frame % 60) == 0)
    {
        const char* name = (idx >= 0) ? cl.presets[idx].name.c_str() : "(none)";
        Log("clouds: [ZONEPRESET] areaId=%d preset=\"%s\" darken=%.3f speedMult=%.3f covAdd=%.3f tintMix=%.3f wxMult=%.3f",
            areaId, name, g_zoneDarken, g_zoneSpeedMult, g_zoneCoverageAdd, g_zoneTintMix, g_zoneWeatherBlendSpeedMult);
    }
}

void CloudsLeaveWorld()
{
    g_skyValid = g_skyVValid = g_cloudColorValid = false;
    CloudVolumeForget();
    g_lastFrameAt = -1.0;
    g_zoneTintInit = false;
}

void CloudsReset()
{
    CloudVolumeReset();
    SafeRelease(g_sb);
    SafeRelease(g_vs);
    SafeRelease(g_ps);
    SafeRelease(g_psShaped);
    SafeRelease(g_psWow);
    SafeRelease(g_psWowShaped);
    SafeRelease(g_psComp);
    g_psShapedTried    = false;
    g_psWowShapedTried = false;
    g_psCompTried      = false;
    SafeRelease(g_noise);
    SafeRelease(g_atlas);
    ReleaseCloudRT();
    ReleaseSampleBuffers();
    g_failed       = false;
    g_sampleFailed = false;
    g_skyValid     = false;
}

void CloudsDetach()
{
    g_noiseCancel.store(true, std::memory_order_release);
    if (HANDLE t = g_noiseThread)
    {
        g_noiseThread = nullptr;
        WaitForSingleObject(t, INFINITE);
        CloseHandle(t);
    }
    g_noiseCancel.store(false, std::memory_order_release);
    CloudsReset();
}

bool CloudsCoverNow(IDirect3DDevice9* dev, const float cam[3], CloudCoverNow& out)
{
    if (!g_noise && !MakeNoise(dev))
        return false;
    const CloudSettings& cl = g_cfg.clouds;
    const float wr = cl.windDeg * 0.0174532925f;
    const float speed = cl.style == 1 ? cl.sky2ShapeWindSpeed : cl.windSpeed;
    double drift[2] = {};
    if (cl.style != 1)
        WindCloudDrift(drift);
    const double clock = cl.style == 1 && g_sky2ShapeClock > 0.0 ? g_sky2ShapeClock : UtcSeconds() + g_style0Offset;
    const float big = cl.scale * (1.0f + cl.layerSoftness);
    const float size[3] = { big, big * 0.43f, cl.scale * 3.7f }, base[3] = { 1.0f, 1.25f, 0.7f };
    const double go[2] = { cosf(wr) * speed * clock + drift[0], sinf(wr) * speed * clock + drift[1] };
    for (int l = 0; l < 3; ++l)
    {
        const double k = 1.0f + (base[l] - 1.0f) * cl.reshape;
        out.layer[l][0] = static_cast<float>(Frac((cam[0] - go[0] * k) / size[l]));
        out.layer[l][1] = static_cast<float>(Frac((cam[1] - go[1] * k) / size[l]));
        out.layer[l][2] = 1.0f / size[l];
        out.layer[l][3] = 0.0f;
    }
    out.at[0] = cam[0] - go[0];
    out.at[1] = cam[1] - go[1];
    out.noise = g_noise;
    out.height = cl.layerHeight;
    const float clear = std::clamp(ZoneCloudCover(cl.style == 1 ? cl.layer1.coverage : cl.cover), 0.0f, 1.0f);
    const float over = cl.style == 1 ? g_rainBlend : g_overcast;
    out.cover = clear + (1.5f - clear) * over;
    out.edge = (0.02f + cl.softness * 0.25f) * (1.0f + ZoneCloudSoftness(cl.layerSoftness) * 3.0f);
    out.opacity = g_cfg.sky.clouds ? std::clamp(ZoneCloudOpacity(cl.style == 1 ? cl.layer1.opacity : cl.opacity), 0.0f, 1.0f) : 0.0f;
    return true;
}

void CloudsStatusText(char* out, size_t capacity)
{
    const auto& cl = g_cfg.clouds;
    const char* source = nullptr;
    float grade = 0.0f;
    const int type = WeatherEffective(grade, source);
    const char* weather = type == 1 ? "Rain" : type == 2 ? "Snow" : type == 3 ? "Dust" : "Clear";
    if (g_cfg.zones.clouds)
    {
        const ZoneLook zone = ZoneLookOf(ZoneCurrent(), true);
        snprintf(out, capacity, "%.40s (%d)%s%.40s\n%s %.0f%% (%s) | Cloud blend %.0f%%",
            ZoneCurrent() > 0 ? zone.name.c_str() : "Zone not known yet", ZoneCurrent(),
            zone.preset.empty() ? "" : " | Clouds: ", zone.preset.c_str(), weather, grade * 100.0f,
            source ? source : "unknown", (cl.style == 1 ? g_rainBlend : g_overcast) * 100.0f);
    }
    else
    {
        const int idx = FindPresetForArea(cl, g_lastAreaId);
        const char* preset = idx >= 0 ? cl.presets[idx].name.c_str() : "none";
        snprintf(out, capacity, "Area %d | Preset: %.48s%s\n%s %.0f%% (%s) | Cloud blend %.0f%%",
            g_lastAreaId, preset, cl.zonePresets ? "" : " (disabled)", weather, grade * 100.0f,
            source ? source : "unknown", (cl.style == 1 ? g_rainBlend : g_overcast) * 100.0f);
    }
}

void CloudsProbe()
{
    g_probe = true;
    const CloudSettings& cl = g_cfg.clouds;
    const ZoneLook zone = ZoneLookOf(ZoneCurrent(), true);
    const char* presetName = g_cfg.zones.clouds
        ? zone.preset.c_str()
        : ((g_lastPresetIdx >= 0 && g_lastPresetIdx < static_cast<int>(cl.presets.size()))
            ? cl.presets[g_lastPresetIdx].name.c_str()
            : "(none)");
    Log("clouds: areaId=%d preset=\"%s\" (%zu loaded) skyGrad=(%.3f %.3f %.3f valid=%d) dayness=%.2f",
        g_lastAreaId, presetName, cl.presets.size(),
        g_skyVColor[0], g_skyVColor[1], g_skyVColor[2], g_skyVValid ? 1 : 0, g_dayness);
}

bool CloudsWantSkyGradientSample()
{
    const CloudSettings& cl = g_cfg.clouds;
    return !g_skyVValid || (g_frame != g_lastSkyVFrame && (g_frame % static_cast<DWORD>(cl.skySampleEvery)) == 0);
}

void CloudsNoteSkyGradient(const float rgb[3])
{
    for (int i = 0; i < 3; ++i)
        g_skyVColor[i] = g_skyVValid ? g_skyVColor[i] + (rgb[i] - g_skyVColor[i]) * 0.3f : rgb[i];
    g_skyVValid = true;
    g_lastSkyVFrame = g_frame;
}

bool CloudsWantCloudColorSample(int& colorSource)
{
    const CloudSettings& cl = g_cfg.clouds;
    colorSource = cl.colorSource;
    if (colorSource < 2 || colorSource > 4)
        return false;
    if (colorSource == 2)
        return !g_cloudColorValid || (g_frame != g_lastCloudCFrame && (g_frame % static_cast<DWORD>(cl.skySampleEvery)) == 0);
    return true;
}

void CloudsNoteCloudColor(const float rgb[3])
{
    const CloudSettings& cl = g_cfg.clouds;
    if (cl.colorSource == 2)
    {
        for (int i = 0; i < 3; ++i)
            g_cloudColor[i] = g_cloudColorValid ? g_cloudColor[i] + (rgb[i] - g_cloudColor[i]) * 0.3f : rgb[i];
    }
    else
    {
        for (int i = 0; i < 3; ++i)
            g_cloudColor[i] = rgb[i];
    }
    g_cloudColorValid = true;
    g_lastCloudCFrame = g_frame;
}

// The shaders this pass compiles, as it compiles them, for the cache's worker (shadercache.cpp).
void CloudsShaderList()
{
    static const char* const kShapedDefs[] = { "WITH_SHAPES", "1", nullptr, nullptr };
    ShaderPrecompile("clouds_vs", kVsHlsl, "vs_3_0");
    ShaderPrecompile("clouds_ps", kPsHlsl, "ps_3_0");
    ShaderPrecompile("clouds_shaped_ps", kPsHlsl, "ps_3_0", kShapedDefs);
    ShaderPrecompile("clouds_wow_ps", kWowPsHlsl, "ps_3_0");
    ShaderPrecompile("clouds_wow_shaped_ps", kWowPsHlsl, "ps_3_0", kShapedDefs);
    ShaderPrecompile("clouds_comp_ps", kCompPsHlsl, "ps_3_0");
    CloudVolumeShaderList();
}
