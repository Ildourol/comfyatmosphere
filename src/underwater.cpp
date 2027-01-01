// underwater (2026-12-27): the view from under the water.
//
// The client puts a fog of the water's colour over everything and no more. Water does this to light:
//   It takes the red first, so what is near keeps its colours and what is far turns the water's hue, then fades into it.
//   Its surface seen from below is a mirror, but for a round window overhead where the world above shows (Snell's window).
//   The waves gather the sun into bright lines that wander over the bed (caustics), and into shafts of light.
//
// Whether the eye is in water, and how far under, is the client's own answer (0x00C7F288 and 0x00C7BC60, from its query at
// 0x6809C0), so the look and the client's fog change on the same frame. Its fog's colour is the water's colour here: it
// follows the zone and the hour. The waves are the natural sea's (waterfield.cpp); until they are made the surface is flat.
//
// The two mirrors (the critical angle's window, the light from the medium on its underside) follow the way Luxvelum by
// Stormhand-dev goes about it (GPL-3.0).
#define CINTERFACE
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d9.h>

#include "underwater.h"
#include "client.h"
#include "common.h"
#include "config.h"
#include "depth.h"
#include "mapterrain.h"
#include "shadercache.h"
#include "shadow.h"
#include "sun.h"
#include "sunshadows.h"
#include "waterfield.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
    const char* kVsHlsl = R"HLSL(
float4 gHalf : register(c0);
struct O { float4 pos : POSITION; float2 uv : TEXCOORD0; };
O main(float3 pos : POSITION, float2 uv : TEXCOORD0)
{
    O o;
    o.pos = float4(pos.xy + gHalf.xy, 0.0, 1.0);
    o.uv  = uv;
    return o;
}
)HLSL";

    const char* kPsHlsl = R"HLSL(
sampler2D sDepth : register(s0);    // the scene's depth
sampler2D sScene : register(s1);    // the screen so far
sampler3D sWaves : register(s2);    // the sea's waves: slope, its square's mean, how sharp the crest
float4 gInv[4]  : register(c0);     // clip -> camera-relative world
float4 gZ       : register(c4);     // the world's MinZ, 1 / its depth range, the surface over the eye, how much of the look
float4 gSun     : register(c5);     // to the sun, bent by the surface; w its strength
float4 gMed     : register(c6);     // the water's light (linear); w 1: there are waves
float4 gAbs     : register(c7);     // the light it takes a yard; w how much the shafts and the caustics show
float4 gScr     : register(c8);     // 1 / the screen, the caustics, the shafts
float4 gWvT     : register(c9);     // the waves, as in the water's shader (c105 to c108)
float4 gWvS     : register(c10);
float4 gWvA     : register(c11);
float4 gWvB     : register(c12);

float4 Layer(float2 p, float2 a, float2 at, float inv, float now, float lod)
{
    const float4 m = tex3Dlod(sWaves, float4(float2(dot(p, a), dot(p, float2(-a.y, a.x))) * inv + at, now, lod));
    return float4(a * m.x + float2(-a.y, a.x) * m.y, m.z, m.w);
}
// The sun gathered by the waves, at a point p of the surface: 1 on average, bright thin lines.
float Caustic(float2 p, float blur)
{
    const float a = Layer(p, float2(0.2817, 0.9595), gWvB.xy, gWvS.z, gWvT.z, blur).w;
    const float b = Layer(p * 1.31, float2(0.8048, 0.5936), gWvB.zw, gWvS.w, gWvT.w, blur).w;
    return a + b;
}

float4 main(float2 uv : TEXCOORD0, float2 vpos : VPOS) : COLOR
{
    const float raw = tex2Dlod(sDepth, float4(uv, 0, 0)).r;
    const float d   = min(saturate((raw - gZ.x) * gZ.y), 0.99999);
    const float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    const float4 wp = ndc.x * gInv[0] + ndc.y * gInv[1] + d * gInv[2] + gInv[3];
    float3 P   = wp.xyz / max(wp.w, 1e-6);
    float  len = min(length(P), 5000.0);
    const float3 V = P / max(len, 1e-4);
    const float  up = gZ.z;
    const float3 was = tex2Dlod(sScene, float4(uv, 0, 0)).rgb;
    float3 c = pow(max(abs(was), 1e-6), 2.2);

    float3 N0 = cross(ddx(P), ddy(P));
    N0 = normalize(N0 + float3(0.0, 0.0, 1e-7));
    N0 = dot(N0, P) > 0.0 ? -N0 : N0;

    // The surface from below.
    const float to = up / max(V.z, 0.01);
    const bool  through = V.z > 0.01 && len > to * 0.98;
    // The light in the water along this line of sight: more from above, and round the sun.
    const float  cs  = saturate(dot(V, gSun.xyz));
    const float  glow = (0.35 * pow(max(cs, 1e-6), 5.0) + 0.9 * pow(max(cs, 1e-6), 40.0)) * gSun.w;
    const float3 medium = gMed.rgb * (0.85 + 0.45 * V.z + glow);
    [branch] if (through)
    {
        const float2 q = V.xy * to;
        float2 s = 0.0;
        if (gMed.w > 0.5)
        {
            const float lod = clamp(log2(max(to, 1.0) * 0.10 / max(V.z, 0.05)), 0.0, 6.0);
            s = Layer(q, float2(0.7071, 0.7071), gWvA.xy, gWvS.x, gWvT.x, lod).xy * 0.06
              + Layer(q, float2(0.9724, 0.2332), gWvA.zw, gWvS.y, gWvT.y, lod).xy * 0.07
              + Layer(q, float2(0.2817, 0.9595), gWvB.xy, gWvS.z, gWvT.z, lod).xy * 0.07
              + Layer(q, float2(0.8048, 0.5936), gWvB.zw, gWvS.w, gWvT.w, lod).xy * 0.06;
        }
        const float3 N  = normalize(float3(-s, 1.0));
        const float  ci = saturate(dot(V, N));
        const float  s2 = 1.7769 * (1.0 - ci * ci);
        const float  ct = sqrt(saturate(1.0 - s2));
        // Fresnel from water to air; all of it past the critical angle, eased over the rim.
        const float  rs = (1.333 * ci - ct) / max(1.333 * ci + ct, 1e-3), rp = (ct * 1.333 - ci) / max(ct * 1.333 + ci, 1e-3);
        const float  F  = max(saturate(0.5 * (rs * rs + rp * rp)), smoothstep(0.82, 1.04, s2));
        // The world above, bent: the screen's own, a little off.
        const float3 above = pow(max(abs(tex2Dlod(sScene, float4(saturate(uv + s * float2(0.35, 0.35) * saturate(len / 20.0)), 0, 0)).rgb), 1e-6), 2.2);
        const float3 R  = reflect(V, -N);
        const float3 T3 = normalize(float3(V.xy * 1.333 - s * 0.333, max(ct, 0.02)));
        const float  disc = pow(max(saturate(dot(T3, normalize(float3(gSun.xy * 1.333, sqrt(saturate(1.0 - 1.777 * dot(gSun.xy, gSun.xy))) + 1e-3)))), 1e-6), 90.0);
        const float3 window = max(above, gMed.rgb * 1.5) + (gMed.rgb * 1.5 + 0.12) * disc * gSun.w * 3.0;
        const float3 mirror = gMed.rgb * (0.62 + 0.5 * R.z + 0.25 * ci);
        c   = lerp(window, mirror, F);
        len = to;
        P   = V * to;
    }
    else [branch] if (gScr.z > 0.0 && gMed.w > 0.5)
    {
        // The lines of light on what lies in the water, dimmer and softer the deeper, none on undersides.
        const float  deep = max(up - P.z, 0.0);
        const float2 q = P.xy + gSun.xy / max(gSun.z, 0.4) * deep;
        const float  k = Caustic(q, clamp(log2(len * 0.12), 0.0, 5.0) + saturate(deep * 0.05) * 2.0);
        const float  face = saturate(dot(N0, gSun.xyz) * 1.5 + 0.1);
        c *= 1.0 + (pow(max(saturate(k * 0.55), 1e-6), 2.0) * 2.6 - 0.2) * gScr.z * face * saturate(deep * 1.5) * exp(-deep * 0.05) * exp(-len * 0.02);
    }

    const float3 T = exp(-gAbs.rgb * len);
    c = c * T + (1.0 - T) * medium;

    // The shafts: the waves' light in the water, summed along the line of sight.
    [branch] if (gScr.w > 0.0 && gMed.w > 0.5)
    {
        const float reach = min(len, 30.0);
        const float jit = frac(52.9829189 * frac(dot(vpos, float2(0.06711056, 0.00583715))));
        float sum = 0.0;
        [loop] for (int i = 0; i < 10; ++i)
        {
            const float  t = (i + jit) * 0.1 * reach;
            const float3 s = V * t;
            const float  deep = max(up - s.z, 0.0);
            const float  k = Caustic(s.xy + gSun.xy / max(gSun.z, 0.4) * deep, 2.0);
            sum += (pow(max(saturate(k * 0.6), 1e-6), 2.0) * 2.0) * exp(-deep * 0.09 - t * 0.05);
        }
        c += gMed.rgb * sum * (0.1 * reach) * gScr.w * (0.25 + glow) * 0.12;
    }
    c = pow(max(saturate(c), 1e-6), 1.0 / 2.2);
    return float4(lerp(was, c, gZ.w), 1.0);
}
)HLSL";

    IDirect3DVertexShader9* g_vs = nullptr;
    IDirect3DPixelShader9*  g_ps = nullptr;
    IDirect3DStateBlock9*   g_sb = nullptr;
    IDirect3DTexture9*      g_copy = nullptr;    // the screen, copied while the eye is in water; let go a while after
    UINT      g_w = 0, g_h = 0;
    D3DFORMAT g_fmt = D3DFMT_UNKNOWN;
    double    g_used = 0.0;
    bool g_tried = false, g_failed = false, g_logNext = false;

    template <typename T> void SafeRelease(T*& p)
    {
        if (p) { p->lpVtbl->Release(p); p = nullptr; }
    }

    OgBlob* Compile(const char* src, const char* name, const char* profile)
    {
        auto compile = reinterpret_cast<PFN_D3DCompile>(CompilerProc("D3DCompile"));
        if (!compile)
            return nullptr;
        OgBlob* code = nullptr;
        OgBlob* errs = nullptr;
        const HRESULT hr = compile(src, strlen(src), name, nullptr, nullptr, "main", profile, 0, 0, &code, &errs);
        if (FAILED(hr) || !code)
        {
            Log("underwater: %s failed to compile hr=0x%08X: %s", name, hr,
                errs ? static_cast<const char*>(errs->lpVtbl->GetBufferPointer(errs)) : "(no message)");
            if (code) code->lpVtbl->Release(code);
            code = nullptr;
        }
        if (errs) errs->lpVtbl->Release(errs);
        return code;
    }

    bool Ensure(IDirect3DDevice9* dev)
    {
        if (!g_tried)
        {
            g_tried = true;
            if (OgBlob* c = Compile(kVsHlsl, "underwater_vs", "vs_3_0"))
            {
                dev->lpVtbl->CreateVertexShader(dev, static_cast<const DWORD*>(c->lpVtbl->GetBufferPointer(c)), &g_vs);
                c->lpVtbl->Release(c);
            }
            if (OgBlob* c = Compile(kPsHlsl, "underwater_ps", "ps_3_0"))
            {
                dev->lpVtbl->CreatePixelShader(dev, static_cast<const DWORD*>(c->lpVtbl->GetBufferPointer(c)), &g_ps);
                c->lpVtbl->Release(c);
            }
            if (g_vs && g_ps)
                Log("underwater: shaders compiled");
        }
        if (!g_vs || !g_ps)
            return false;
        return g_sb || (SUCCEEDED(dev->lpVtbl->CreateStateBlock(dev, D3DSBT_ALL, &g_sb)) && g_sb);
    }

    void Mul(const D3DMATRIX& a, const D3DMATRIX& b, D3DMATRIX& out)
    {
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                out.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] + a.m[i][3] * b.m[3][j];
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
                for (int j = 0; j < 8; ++j) std::swap(a[c][j], a[p][j]);
            const double k = 1.0 / a[c][c];
            for (int j = 0; j < 8; ++j) a[c][j] *= k;
            for (int r = 0; r < 4; ++r)
                if (r != c)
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

    float Sat(float v) { return (std::min)((std::max)(v, 0.0f), 1.0f); }

    const D3DRENDERSTATETYPE kTouched[] = {
        D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ALPHATESTENABLE, D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND,
        D3DRS_DESTBLEND, D3DRS_BLENDOP, D3DRS_CULLMODE, D3DRS_FOGENABLE, D3DRS_STENCILENABLE,
        D3DRS_SCISSORTESTENABLE, D3DRS_COLORWRITEENABLE, D3DRS_SRGBWRITEENABLE,
    };
    constexpr int kTouchedCount = sizeof(kTouched) / sizeof(kTouched[0]);

    // The client's answer for the eye: in water, and how far under its surface. Not in lava or slime.
    bool EyeInWater(float& up)
    {
        int kind = 15;
        return ClientEyeLiquid(kind, up) && kind != 15 && (kind & 3) < 2 && up > 0.0f && up < 2000.0f;
    }

    // The screen's copy, as large as it and of its format.
    bool Copy(IDirect3DDevice9* dev, IDirect3DSurface9* target, const D3DSURFACE_DESC& td)
    {
        if (!g_copy || g_w != td.Width || g_h != td.Height || g_fmt != td.Format)
        {
            SafeRelease(g_copy);
            if (FAILED(dev->lpVtbl->CreateTexture(dev, td.Width, td.Height, 1, D3DUSAGE_RENDERTARGET, td.Format, D3DPOOL_DEFAULT,
                                                  &g_copy, nullptr)))
                g_copy = nullptr;
            g_w = td.Width;
            g_h = td.Height;
            g_fmt = td.Format;
        }
        IDirect3DSurface9* to = nullptr;
        if (!g_copy || FAILED(g_copy->lpVtbl->GetSurfaceLevel(g_copy, 0, &to)))
            return false;
        const HRESULT hr = dev->lpVtbl->StretchRect(dev, target, nullptr, to, nullptr, D3DTEXF_NONE);
        to->lpVtbl->Release(to);
        return SUCCEEDED(hr);
    }
}

bool UnderwaterActive()
{
    float up;
    return g_cfg.master && g_cfg.water.enabled && g_cfg.water.underwater && g_cfg.water.underwaterStrength > 0.0f && !g_failed &&
           EyeInWater(up);
}

bool UnderwaterDraw(IDirect3DDevice9* dev)
{
    const bool logThis = g_logNext;
    g_logNext = false;
    const double now = Now();
    float up = 0.0f;
    if (!UnderwaterActive() || !EyeInWater(up))
    {
        // The copy is as large as the screen: it is let go once you have been out of the water a while.
        if (g_copy && now - g_used > 20.0)
            SafeRelease(g_copy);
        return false;
    }
    const WaterSettings& w = g_cfg.water;
    IDirect3DTexture9* depth = DepthWorldTexture();
    float cam[3], sun[3] = { 0.0f, 0.0f, 1.0f };
    D3DMATRIX view, proj, vp, inv;
    if (!depth || !(ShadowWorldCamera(view, proj) || SunCamera(view, proj)) || !ClientCamera(cam))
        return false;
    if (!Ensure(dev))
    {
        g_failed = true;
        Log("underwater: could not make its shaders or state block: off until the next reset");
        return false;
    }
    Mul(view, proj, vp);
    if (!Invert(vp, inv))
        return false;

    auto* d = dev->lpVtbl;
    IDirect3DSurface9* target = nullptr;
    d->GetRenderTarget(dev, 0, &target);
    if (!target)
        return false;
    D3DSURFACE_DESC td = {};
    target->lpVtbl->GetDesc(target, &td);
    const bool copied = Copy(dev, target, td);
    target->lpVtbl->Release(target);
    if (!copied)
        return false;
    g_used = now;

    // The sun in the water stands steeper than in the air. Little of it by night, none in a room's pool.
    const bool  haveSun = SunDirection(sun);
    float       hour = 12.0f;
    const float night = ClientHour(hour) ? NightWeight(hour) : 0.0f;
    const float light = haveSun && !MapIndoors(cam) ? Sat(sun[2] * 4.0f) * (1.0f - 0.8f * night) : 0.0f;
    const float sx = sun[0] / 1.333f, sy = sun[1] / 1.333f;

    // The water's colour: the client's own fog down here.
    DWORD fog = 0x1D4A5C;
    WorldFogColor(fog);
    float med[3], most = 0.004f;
    for (int i = 0; i < 3; ++i)
    {
        med[i] = powf(static_cast<float>(fog >> (16 - 8 * i) & 255) / 255.0f, 2.2f);
        most = (std::max)(most, med[i]);
    }
    IDirect3DVolumeTexture9* waves = WaterWaveTexture(dev);
    float minZ = 0.0f, maxZ = 1.0f;
    ShadowWorldDepthRange(minZ, maxZ);
    float f[7 * 4];
    WaterFieldConstants(cam, now, w.waveScale, f);
    float pc[13 * 4] = {};
    memcpy(pc, &inv, 64);
    pc[16] = minZ;
    pc[17] = maxZ - minZ > 1e-6f ? 1.0f / (maxZ - minZ) : 1.0f;
    pc[18] = up;
    pc[19] = 1.0f;
    pc[20] = sx;
    pc[21] = sy;
    pc[22] = sqrtf((std::max)(1.0f - sx * sx - sy * sy, 0.0f));
    pc[23] = light;
    pc[27] = waves ? 1.0f : 0.0f;
    for (int i = 0; i < 3; ++i)
    {
        pc[24 + i] = med[i];
        // What the water's hue lacks goes first: the red in the sea, the blue in a brown pond.
        pc[28 + i] = (0.008f + 0.045f * (1.0f - med[i] / most)) * w.underwaterStrength;
    }
    pc[32] = 1.0f / td.Width;
    pc[33] = 1.0f / td.Height;
    pc[34] = light * w.underwaterCaustics;
    pc[35] = light * w.underwaterCaustics;
    memcpy(pc + 36, f, 64);
    static int said = 0;
    if (logThis || said++ == 90)
        Log("underwater: depth %.3f to %.3f, near %.2f far %.0f, %.2f yards under, fog colour %06lX, sun %.2f, waves %s, target %u x %u", minZ, maxZ, -proj.m[3][2] / proj.m[2][2], proj.m[3][2] / (1.0f - proj.m[2][2]), up, fog & 0xFFFFFF, light,
            waves ? "yes" : "not yet", td.Width, td.Height);

    // --- save ---------------------------------------------------------------------------------------
    IDirect3DSurface9* oldDS = nullptr;
    d->GetDepthStencilSurface(dev, &oldDS);
    g_sb->lpVtbl->Capture(g_sb);
    DWORD saved[kTouchedCount];
    for (int i = 0; i < kTouchedCount; ++i)
        d->GetRenderState(dev, kTouched[i], &saved[i]);
    IDirect3DBaseTexture9*       oldTex  = nullptr;
    IDirect3DVertexShader9*      oldVS   = nullptr;
    IDirect3DPixelShader9*       oldPS   = nullptr;
    IDirect3DVertexDeclaration9* oldDecl = nullptr;
    DWORD                        oldFVF  = 0;
    d->GetTexture(dev, 0, &oldTex);
    d->GetVertexShader(dev, &oldVS);
    d->GetPixelShader(dev, &oldPS);
    d->GetVertexDeclaration(dev, &oldDecl);
    DrawFvf(dev, &oldFVF);

    // --- draw ---------------------------------------------------------------------------------------
    d->SetDepthStencilSurface(dev, nullptr);   // the scene's depth is read, so it cannot be bound
    const DWORD states[kTouchedCount] = { D3DZB_FALSE, FALSE, FALSE, FALSE, D3DBLEND_ONE,
        D3DBLEND_ZERO, D3DBLENDOP_ADD, D3DCULL_NONE, FALSE, FALSE, FALSE,
        D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE, FALSE };
    for (int i = 0; i < kTouchedCount; ++i)
        d->SetRenderState(dev, kTouched[i], states[i]);
    IDirect3DBaseTexture9* const bound[3] = { reinterpret_cast<IDirect3DBaseTexture9*>(depth),
        reinterpret_cast<IDirect3DBaseTexture9*>(g_copy), reinterpret_cast<IDirect3DBaseTexture9*>(waves) };
    for (DWORD i = 0; i < 3; ++i)
    {
        const DWORD way = i == 2 ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP, look = i ? D3DTEXF_LINEAR : D3DTEXF_POINT;
        d->SetTexture(dev, i, bound[i]);
        d->SetSamplerState(dev, i, D3DSAMP_ADDRESSU, way);
        d->SetSamplerState(dev, i, D3DSAMP_ADDRESSV, way);
        d->SetSamplerState(dev, i, D3DSAMP_ADDRESSW, way);
        d->SetSamplerState(dev, i, D3DSAMP_MINFILTER, look);
        d->SetSamplerState(dev, i, D3DSAMP_MAGFILTER, look);
        d->SetSamplerState(dev, i, D3DSAMP_MIPFILTER, i == 2 ? D3DTEXF_LINEAR : D3DTEXF_NONE);
        d->SetSamplerState(dev, i, D3DSAMP_MIPMAPLODBIAS, 0);
        d->SetSamplerState(dev, i, D3DSAMP_MAXMIPLEVEL, 0);
        d->SetSamplerState(dev, i, D3DSAMP_SRGBTEXTURE, 0);
    }
    d->SetVertexShader(dev, g_vs);
    d->SetPixelShader(dev, g_ps);
    d->SetPixelShaderConstantF(dev, 0, pc, 13);
    const float half[4] = { -1.0f / td.Width, 1.0f / td.Height, 0.0f, 0.0f };
    d->SetVertexShaderConstantF(dev, 0, half, 1);
    d->SetFVF(dev, D3DFVF_XYZ | D3DFVF_TEX1);
    struct { float x, y, z, u, v; } const q[4] = {
        { -1.0f, 1.0f, 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 0.0f, 1.0f, 0.0f },
        { -1.0f, -1.0f, 0.0f, 0.0f, 1.0f }, { 1.0f, -1.0f, 0.0f, 1.0f, 1.0f } };
    d->DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof(q[0]));

    // --- restore ------------------------------------------------------------------------------------
    for (int i = 0; i < kTouchedCount; ++i)
        d->SetRenderState(dev, kTouched[i], saved[i]);
    d->SetTexture(dev, 0, oldTex);
    d->SetVertexShader(dev, oldVS);
    d->SetPixelShader(dev, oldPS);
    d->SetFVF(dev, oldFVF);
    if (oldDecl)
        d->SetVertexDeclaration(dev, oldDecl);
    d->SetDepthStencilSurface(dev, oldDS);
    g_sb->lpVtbl->Apply(g_sb);
    SafeRelease(oldDS);
    SafeRelease(oldTex);
    SafeRelease(oldVS);
    SafeRelease(oldPS);
    SafeRelease(oldDecl);
    return true;
}

void UnderwaterReset()
{
    SafeRelease(g_vs);
    SafeRelease(g_ps);
    SafeRelease(g_sb);
    SafeRelease(g_copy);
    g_tried = g_failed = false;
}

void UnderwaterProbe() { g_logNext = true; }

void UnderwaterShaderList()
{
    ShaderPrecompile("underwater_vs", kVsHlsl, "vs_3_0");
    ShaderPrecompile("underwater_ps", kPsHlsl, "ps_3_0");
}
