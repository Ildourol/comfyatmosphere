// land (2026-12-27): three things the weather does to the land, in one draw over the screen.
//
//   - The clouds' shade: each point looks up along the sun's rays to the clouds' height and reads their cover there, from
//     the same noise, sizes and wind as the clouds in the sky. Gone at night, indoors, and under a closed sky, which
//     has no edges of shade.
//   - The far haze: what is far fades into the horizon's colour, more so low down, so a row of hills stands paler than
//     the one before it. The mountains past the view distance are in it too: they are drawn with a camera of their own.
//     The colour's turn with the distance and its lobe toward the sun follow the modern fog of the Benilla forks.
//   - Wet ground: after rain, faces that look up are darker, hollows hold puddles, and the lamps and the sky shine in
//     both. How wet is ClimateWetness. A roof keeps the rain off (a grid of the roofs and the ground round the camera),
//     and puddles lie only on the map's own ground and streets: on a ship they stayed with the sea as the ship went. In a
//     puddle the scene is mirrored, and rain draws rings. The first numbers were WarcraftXL's by iThorgrim, by way of the
//     Benilla forks.
//
// The result is dst * a + rgb: no copy of the screen is needed. The wet part is a shader of its own, used only while
// something is wet.
#define CINTERFACE
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d9.h>

#include "land.h"
#include "bodymask.h"
#include "client.h"
#include "climate.h"
#include "clouds.h"
#include "common.h"
#include "config.h"
#include "depth.h"
#include "lampglow.h"
#include "lamps.h"
#include "mapterrain.h"
#include "shadercache.h"
#include "shadow.h"
#include "sun.h"
#include "sunshadows.h"
#include "volume.h"
#include "water.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace
{
    constexpr int kLights = 8;
    constexpr int kRoof = 128;           // cells a side
    constexpr float kRoofCell = 2.0f;    // yards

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
sampler2D sNoise : register(s1);    // the clouds' noise: r, g billows at two sizes, b puffs, a the cover
float4 gInv[4]  : register(c0);     // clip -> camera-relative world
float4 gFar[4]  : register(c4);     // the same for the far scenery's camera
float4 gZ       : register(c8);     // the world's MinZ, 1 / its depth range, the far scenery's
float4 gSun     : register(c9);     // to the sun; w the clouds' shade, 0..1
float4 gCloud   : register(c10);    // their height over the camera, the cover, 1 / the edge's width, softness
float4 gL0      : register(c11);    // the clouds' layers: xy offset, z 1 / size
float4 gL1      : register(c12);
float4 gL3      : register(c13);
float4 gHaze    : register(c14);    // the horizon's colour; w how much, 0..1
float4 gGlow    : register(c15);    // the colour toward the sun; w its share
float4 gH       : register(c16);    // where the haze starts, 1 / its length, 1 / its height, its floor less the camera's height
float4 gDbg     : register(c17);    // x debug, y how hard it rains, z a pixel's size a yard off, in the noise's texels at size 1
#ifdef WET
sampler2D sUnder : register(s2);    // the depth under the water
sampler2D sBody  : register(s3);    // 1 on a player or a creature
sampler2D sRoof  : register(s4);    // r the roofs' heights, g the ground's or the floor's on it, less gRoof.z; b, a how level each is
sampler2D sScene : register(s5);    // the picture so far
float4 gWet     : register(c18);    // how wet, the puddles, the lights' strength, 1: there is a body mask
float4 gPud     : register(c19);    // the puddles' noise: xy its offset, z 1 / size, w the time
float4 gRoof    : register(c20);    // xy the camera in the grid (uv), z the reference height less the camera's, w 1 / the grid's size
float4 gSky     : register(c21);    // the colour of the sky in it
float4 gLPos[8] : register(c22);    // the lamps: place, 1 / reach
float4 gLCol[8] : register(c30);
float4 gVP[4]   : register(c38);    // camera-relative world -> clip
float2 Hash2(float2 i)
{
    float3 p = frac(i.xyx * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yzx + 33.33);
    return frac((p.xx + p.yz) * p.zy);
}
// The slope of one drop's ring in each cell: p in cells, 69 of them to the noise's square.
float2 Ring(float2 p, float t)
{
    const float2 c = floor(p), h = Hash2(fmod(c + 690.0, 69.0));
    const float  k = t + h.x * 7.0 + h.y, ph = frac(k);
    const float2 v = p - c - 0.5 - (Hash2(fmod(c + 690.0, 69.0) + floor(k) * 0.37) - 0.5) * 0.45;
    const float  l = length(v), w = (l - ph * 0.30) * 34.0;
    return v / max(l, 1e-3) * (sin(w) * exp(-w * w * 0.16) * (1.0 - ph) * (1.0 - ph));
}
// How far off along the view the scene is at a place on the screen.
float SceneW(float2 uv)
{
    const float z = saturate((tex2Dlod(sDepth, float4(uv, 0, 0)).r - gZ.x) * gZ.y);
    return 1.0 / max((uv.x * 2.0 - 1.0) * gInv[0].w + (1.0 - uv.y * 2.0) * gInv[1].w + z * gInv[2].w + gInv[3].w, 1e-7);
}
#endif

float Cover(float2 p, float lod)
{
    float a = tex2Dlod(sNoise, float4(p * gL0.z + gL0.xy, 0.0, lod)).r;
    float b = tex2Dlod(sNoise, float4(p * gL1.z + gL1.xy, 0.0, lod)).g;
    float big = tex2Dlod(sNoise, float4(p * gL3.z + gL3.xy, 0.0, 0.0)).a;
    float f = a * 0.62 + b * 0.38;
    return saturate((f - (1.0 - max(0.0, gCloud.y + (big - 0.5) * 0.6))) * gCloud.z);
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float raw = tex2Dlod(sDepth, float4(uv, 0, 0)).r;
    float d   = (raw - gZ.x) * gZ.y;
    float fd  = (raw - gZ.z) * gZ.w;
    bool  isFar = d > 1.0;
    float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    float4 h0 = ndc.x * gInv[0] + ndc.y * gInv[1] + saturate(d) * gInv[2] + gInv[3];
    float4 h1 = ndc.x * gFar[0] + ndc.y * gFar[1] + saturate(fd) * gFar[2] + gFar[3];
    float4 wp = isFar ? h1 : h0;
    float3 P  = wp.xyz / max(wp.w, 1e-7);
    float  len = length(P);
    float3 dir = P / max(len, 1e-4);
    bool   sky = raw >= 0.999998 || (isFar && (gZ.w <= 0.0 || fd >= 0.99998));
    float  keep = 1.0;
    float3 add  = 0.0;

    // The clouds' shade.
    float  sh = 0.0;
    [branch] if (gSun.w > 0.001 && !sky)
    {
        float2 hit = P.xy + gSun.xy * (max(gCloud.x - P.z, 0.0) / max(gSun.z, 0.2));
        float  c = Cover(hit, 1.5);
        sh = gSun.w * c;
        keep = 1.0 - sh;
    }

#ifdef WET
    float3 N = cross(ddx(P), ddy(P));
    N = normalize(N + float3(0.0, 0.0, 1e-7));
    N = dot(N, P) > 0.0 ? -N : N;
    float  jump = abs(ddx(len)) + abs(ddy(len));
    [branch] if (!sky && !isFar && len < 220.0 && (N.z > 0.2 || len > 12.0))
    {
        // The roofs and the ground here, from the four cells round the point (2026-12-28, the owner: on steps the wet lay in
        // squares, the grid's 2-yard cells). Between them the heights run straight, as steps do from afar.
        float2 gc = (gRoof.xy + P.xy * gRoof.w) * 128.0 - 0.5, gf = frac(gc), gb = (floor(gc) + 0.5) / 128.0;
        const float cs = 1.0 / 128.0;
        float4 r00 = tex2Dlod(sRoof, float4(gb, 0, 0)), r10 = tex2Dlod(sRoof, float4(gb + float2(cs, 0.0), 0, 0));
        float4 r01 = tex2Dlod(sRoof, float4(gb + float2(0.0, cs), 0, 0)), r11 = tex2Dlod(sRoof, float4(gb + cs, 0, 0));
        float4 gw = float4((1.0 - gf.x) * (1.0 - gf.y), gf.x * (1.0 - gf.y), (1.0 - gf.x) * gf.y, gf.x * gf.y);
        float4 rs = r00 * gw.x + r10 * gw.y + r01 * gw.z + r11 * gw.w;   // heights with an unknown cell among them are far below
        rs.xy += gRoof.z;
        float4 rh = float4(r00.r, r10.r, r01.r, r11.r) + gRoof.z;
        float  open = max(dot(gw, smoothstep(-1.5, -0.6, P.z - rh)), smoothstep(-1.5, -0.6, P.z - rs.x) * step(-5000.0, min(min(rh.x, rh.y), min(rh.z, rh.w))));
        float  onR = 1.0 - smoothstep(0.4, 1.2, abs(P.z - rs.x)), onG = 1.0 - smoothstep(0.4, 1.2, abs(P.z - rs.y));
        float  land = max(onR, onG);                           // on a surface the map knows
        float  flatK = max(onR * rs.z, onG * rs.w);              // and a level one
        // Steps: a surface the map knows that is not level. Their treads and fronts are a pixel or two far off, and wet by
        // their facing they shimmered as the camera turned. There all of it is damp alike, with no shine to speak of.
        float  steps = land * (1.0 - flatK) * smoothstep(12.0, 40.0, len);
        // There, and on all known ground far off, the facing is the grid's: the slope the steps make as a whole.
        float  soft = max(steps, land * smoothstep(30.0, 60.0, len));
        float4 sf = onR > onG ? rh : float4(r00.g, r10.g, r01.g, r11.g);
        float2 gr = float2(lerp(sf.y - sf.x, sf.w - sf.z, gf.y), lerp(sf.z - sf.x, sf.w - sf.y, gf.x)) * 0.5;   // 2-yard cells
        N = normalize(lerp(N, normalize(float3(-gr, 1.0)), soft));
        float up = smoothstep(0.35, 0.8, N.z);
        // Not across an outline, where the neighbours are of two things; not on water, a body, or under a roof.
        up *= lerp(1.0 - smoothstep(0.35, 0.9, jump * abs(dot(N, dir)) / (0.02 * len + 0.05)), 1.0, soft);
        up *= 1.0 - smoothstep(130.0, 220.0, len);
        float under = tex2Dlod(sUnder, float4(uv, 0, 0)).r;
        up *= under - raw > 2e-6 ? 0.0 : 1.0;
        up *= gWet.w > 0.5 ? 1.0 - tex2Dlod(sBody, float4(uv, 0, 0)).r : 1.0;
        float  inGrid = 1.0 - smoothstep(95.0, 120.0, max(abs(P.x), abs(P.y)));
        up *= lerp(1.0, open, saturate(inGrid * 4.0));
        float wet = gWet.x * up;
        [branch] if (wet > 0.004)
        {
            float2 pp = P.xy * gPud.z + gPud.xy;
            // The noise as fine as a pixel here can show and no finer (2026-12-28, the owner: steps shimmered as the camera
            // turned): read in full detail, its grain far off fell between the pixels.
            float  lod0 = log2(max(len * gDbg.z / max(abs(dot(N, dir)), 0.06), 1e-5));
            float  fine = tex2Dlod(sNoise, float4(pp * 13.0, 0, max(lod0 + 3.7, 1.0))).g;
            float  n  = tex2Dlod(sNoise, float4(pp, 0, max(lod0, 1.0))).a * 0.58 + tex2Dlod(sNoise, float4(pp * 4.0, 0, max(lod0 + 2.0, 1.0))).r * 0.32 + fine * 0.10;
            // Puddles on the ground and the streets the map knows, and on nothing that moves.
            float  level = smoothstep(0.93, 0.985, N.z) * flatK * (1.0 - steps) * inGrid * step(0.001, gWet.y);
            float  edge = lerp(0.86, 0.60, gWet.y * wet);
            float  damp = smoothstep(edge - 0.055, edge, n) * level;
            float  pud  = smoothstep(edge - 0.03, edge + 0.07, n) * level * wet;
            keep *= (1.0 - (0.22 + 0.12 * n) * wet) * (1.0 - 0.17 * damp * wet) * (1.0 - 0.18 * pud);
            // A rough film over all of it, the grain of the ground in its shine; still water in the hollows, but for the rain.
            float  near = 1.0 - smoothstep(18.0, 45.0, len);
            float2 e = float2(0.004, 0.0);
            float  lodG = max(lod0 + 5.55, 0.0);
            float  g0 = tex2Dlod(sNoise, float4(pp * 47.0, 0, lodG)).r;
            float2 grain = float2(tex2Dlod(sNoise, float4(pp * 47.0 + e.xy, 0, lodG)).r, tex2Dlod(sNoise, float4(pp * 47.0 + e.yx, 0, lodG)).r) - g0;
            float2 slope = grain * (2.2 * near * (1.0 - pud));
            [branch] if (gDbg.y > 0.01 && pud > 0.01 && near > 0.0)
            {
                float2 q = pp * 69.0;
                slope += (Ring(q, gPud.w) + Ring(q + 31.5, gPud.w * 1.13 + 0.4)) * (0.22 * near * gDbg.y);
            }
            float3 nn = normalize(lerp(normalize(lerp(N, float3(0.0, 0.0, 1.0), 0.5)), float3(0.0, 0.0, 1.0), pud) + float3(slope, 0.0));
            float3 v  = -dir;
            float  nv = saturate(dot(nn, v));
            float  fr = lerp(0.03 + 0.45 * pow(max(1.0 - nv, 1e-6), 5.0), 0.07 + 0.93 * pow(max(1.0 - nv, 1e-6), 4.0), pud);
            float  power = lerp(30.0, 90.0, pud);   // wide and soft (2026-12-28, the owner: distracting as the camera moves)
            float  gain  = lerp(0.30, 0.65, pud) * wet * gWet.z * (1.0 - 0.85 * steps);
            float3 sum = 0.0;
            [loop] for (int i = 0; i < 8; ++i)
            {
                float3 to = gLPos[i].xyz - P;
                float  ld = length(to);
                float  at = saturate(1.0 - ld * gLPos[i].w);
                float3 h  = normalize(to / max(ld, 0.01) + v);
                sum += gLCol[i].rgb * (at * at * pow(max(saturate(dot(nn, h)), 1e-6), power));
            }
            // What the water mirrors: the scene where the way there is on the screen, else the sky.
            float3 R = reflect(dir, nn);
            R.z = abs(R.z) + 0.01;
            float3 mir = gSky.rgb * lerp(1.0, 0.72, saturate(R.z * 1.6));
            [branch] if (pud > 0.02)
            {
                float t = 0.35, was = 0.0, found = 0.0;
                float2 at2 = uv;
                [loop] for (int j = 0; j < 14; ++j)
                {
                    float3 q3 = P + R * t;
                    float4 c4 = q3.x * gVP[0] + q3.y * gVP[1] + q3.z * gVP[2] + gVP[3];
                    float2 u2 = float2(c4.x, -c4.y) / max(c4.w, 1e-3) * 0.5 + 0.5;
                    if (c4.w < 0.2 || max(abs(u2.x - 0.5), abs(u2.y - 0.5)) > 0.5)
                        break;
                    float gap = c4.w - SceneW(u2);
                    if (gap > 0.0 && gap < (t - was) * 1.3 + 0.15)
                    {
                        found = 1.0;
                        at2 = u2;
                        break;
                    }
                    was = t;
                    t *= 1.42;
                }
                float2 rim = saturate((0.5 - abs(at2 - 0.5)) * 5.0);
                // Not a mirror but rough wet ground (2026-12-28): the further what it shows, the more it is spread out, most
                // up and down, and the fainter it gets.
                float2 br = float2(0.0022, 0.0050) * (0.5 + 6.0 * t / (t + len));
                float3 seen = 0.0;
                [unroll] for (int q = 0; q < 8; ++q)
                {
                    float ang = q * 2.399963;
                    seen += tex2Dlod(sScene, float4(saturate(at2 + float2(cos(ang), sin(ang)) * sqrt((q + 0.5) / 8.0) * br), 0, 0)).rgb;
                }
                mir = lerp(mir, seen * 0.125, found * rim.x * rim.y * (1.0 - smoothstep(6.0, 40.0, t)));
            }
            float m = fr * lerp(0.30, 0.60, pud) * wet * (1.0 - 0.7 * steps);
            keep *= 1.0 - m * pud;
            add = sum * gain * (0.25 + 2.0 * fr) + mir * m;
        }
    }
#endif

    // The far haze.
    [branch] if (gHaze.w > 0.001 && !sky)
    {
        float t = max(len - gH.x, 0.0) * gH.y;
        float low = exp(-max(P.z - gH.w, 0.0) * gH.z);
        float h = gHaze.w * (1.0 - exp(-t)) * lerp(0.45, 1.0, low);
        float s = saturate((dot(dir, gSun.xyz) - 0.55) / 0.45);
        float3 c = lerp(gHaze.rgb, gGlow.rgb, gGlow.w * s * s * s);
        keep *= 1.0 - h;
        add = add * (1.0 - h) + c * h;
    }
    add = (add >= 0.0 && add < 16.0) ? add : 0.0;
    if (gDbg.x > 0.5)
        return float4(add, 0.0);
    return float4(add, saturate(keep));
}
)HLSL";

    IDirect3DVertexShader9* g_vs = nullptr;
    IDirect3DPixelShader9*  g_ps = nullptr;
    IDirect3DPixelShader9*  g_psWet = nullptr;
    IDirect3DStateBlock9*   g_sb = nullptr;
    IDirect3DTexture9*      g_roof = nullptr;
    IDirect3DTexture9*      g_scene = nullptr;   // the picture so far, for the puddles to mirror
    UINT                    g_sceneW = 0, g_sceneH = 0;
    bool g_tried = false, g_failed = false, g_logNext = false;

    long long g_cell[kRoof * kRoof];     // which of the world's cells each texel holds
    bool      g_cellsNew = true;
    float     g_roofRef = 0.0f;
    int       g_scan = 0;

    template <typename T> void SafeRelease(T*& p)
    {
        if (p) { p->lpVtbl->Release(p); p = nullptr; }
    }

    const char* const kWetDefs[] = { "WET", "1", nullptr, nullptr };

    OgBlob* Compile(const char* src, const char* name, const char* profile, const void* defs)
    {
        auto compile = reinterpret_cast<PFN_D3DCompile>(CompilerProc("D3DCompile"));
        if (!compile)
            return nullptr;
        OgBlob* code = nullptr;
        OgBlob* errs = nullptr;
        const HRESULT hr = compile(src, strlen(src), name, defs, nullptr, "main", profile, 0, 0, &code, &errs);
        if (FAILED(hr) || !code)
        {
            Log("land: %s failed to compile hr=0x%08X: %s", name, hr,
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
            if (OgBlob* c = Compile(kVsHlsl, "land_vs", "vs_3_0", nullptr))
            {
                dev->lpVtbl->CreateVertexShader(dev, static_cast<const DWORD*>(c->lpVtbl->GetBufferPointer(c)), &g_vs);
                c->lpVtbl->Release(c);
            }
            for (int w = 0; w < 2; ++w)
                if (OgBlob* c = Compile(kPsHlsl, w ? "land_wet_ps" : "land_ps", "ps_3_0", w ? kWetDefs : nullptr))
                {
                    dev->lpVtbl->CreatePixelShader(dev, static_cast<const DWORD*>(c->lpVtbl->GetBufferPointer(c)), w ? &g_psWet : &g_ps);
                    c->lpVtbl->Release(c);
                }
            if (g_vs && g_ps && g_psWet)
                Log("land: shaders compiled");
        }
        if (!g_vs || !g_ps || !g_psWet)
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

    // The roofs round the camera, from it outwards: a cell of the texture stands for the world's cells 256 yards apart, and
    // one that holds another place's roof is read again. In the texture's own order the ground round you had no puddles for
    // seconds after a login or a teleport, with a straight edge where the read cells ended (2026-12-28).
    bool Roofs(IDirect3DDevice9* dev, const float cam[3])
    {
        auto* d = dev->lpVtbl;
        if (!g_roof)
        {
            if (FAILED(d->CreateTexture(dev, kRoof, kRoof, 1, 0, D3DFMT_A32B32G32R32F, D3DPOOL_MANAGED, &g_roof, nullptr)))
                return false;
            g_cellsNew = true;
        }
        const bool fresh = g_cellsNew || fabsf(cam[2] - g_roofRef) > 2000.0f;
        if (fresh)
        {
            D3DLOCKED_RECT r;
            if (FAILED(g_roof->lpVtbl->LockRect(g_roof, 0, &r, nullptr, 0)))
                return false;
            for (int y = 0; y < kRoof; ++y)
                std::fill_n(reinterpret_cast<float*>(static_cast<char*>(r.pBits) + y * r.Pitch), kRoof * 4, -1e4f);
            g_roof->lpVtbl->UnlockRect(g_roof, 0);
            std::fill_n(g_cell, kRoof * kRoof, -1LL);
            g_cellsNew = false;
            g_roofRef = floorf(cam[2]);
        }
        const int cx = static_cast<int>(floorf(cam[0] / kRoofCell)), cy = static_cast<int>(floorf(cam[1] / kRoofCell));
        static std::vector<int> order;   // the cells' places from the camera's, the nearest first
        if (order.empty())
        {
            order.resize(kRoof * kRoof);
            for (int i = 0; i < kRoof * kRoof; ++i)
                order[i] = i;
            const auto far2 = [](int i) { const int a = i % kRoof - kRoof / 2, b = i / kRoof - kRoof / 2; return a * a + b * b; };
            std::sort(order.begin(), order.end(), [&](int a, int b) { return far2(a) < far2(b); });
        }
        static int lastX = 0, lastY = 0;
        if (fresh || abs(cx - lastX) > 8 || abs(cy - lastY) > 8)
            g_scan = 0;   // another place: the ground at your feet first
        lastX = cx;
        lastY = cy;
        struct RoofWrite
        {
            int       tx, ty, k;
            long long id;
            float     v[4];
        } pending[64];
        int nPending = 0;
        int minX = kRoof, minY = kRoof, maxX = -1, maxY = -1;
        const int budget = g_scan < 1300 ? 64 : 24;
        // 40 yards round you hold 1,257 cells: read in 20 frames, the rest in some seconds.
        for (int n = 0; n < 2048 && nPending < budget; ++n)
        {
            const int o = order[g_scan];
            g_scan = (g_scan + 1) % (kRoof * kRoof);
            const int tx = (((cx + o % kRoof - kRoof / 2) % kRoof) + kRoof) % kRoof;
            const int ty = (((cy + o / kRoof - kRoof / 2) % kRoof) + kRoof) % kRoof;
            const int k = ty * kRoof + tx;
            // The world's cell nearest the camera that falls on this texel.
            const int wx = cx + (((tx - cx) % kRoof + kRoof + kRoof / 2) % kRoof) - kRoof / 2;
            const int wy = cy + (((ty - cy) % kRoof + kRoof + kRoof / 2) % kRoof) - kRoof / 2;
            const long long id = (static_cast<long long>(wx) << 32) ^ static_cast<unsigned>(wy);
            if (g_cell[k] == id)
                continue;
            const float x = (wx + 0.5f) * kRoofCell, y = (wy + 0.5f) * kRoofCell;
            float roof = 0.0f, ground = 0.0f;
            const bool has = MapFloorHeight(x, y, 1e5f, roof);
            // A floor that lies on the ground is no roof.
            const bool land = MapGroundHeight(x, y, ground);
            const bool over = has && !(land && roof - ground < 2.5f);
            if (land && has && !over && roof > ground)
                ground = roof;   // a street, a floor or steps laid on the ground: what is walked on
            // How level each is, from the heights a yard to each side: steps and steep slopes hold no puddles.
            float lo[2] = { roof, ground }, hi[2] = { roof, ground };
            for (int i = 0; i < 4; ++i)
            {
                const float sx = x + (i == 0 ? 1.0f : i == 1 ? -1.0f : 0.0f), sy = y + (i == 2 ? 1.0f : i == 3 ? -1.0f : 0.0f);
                float f = 0.0f, g = 0.0f;
                const bool hf = MapFloorHeight(sx, sy, 1e5f, f), hg = MapGroundHeight(sx, sy, g);
                if (over && hf) { lo[0] = (std::min)(lo[0], f); hi[0] = (std::max)(hi[0], f); }
                if (hg)
                {
                    if (hf && f > g && f - g < 2.5f) g = f;
                    lo[1] = (std::min)(lo[1], g); hi[1] = (std::max)(hi[1], g);
                }
            }
            const auto flat = [](float d) { const float t = (std::min)((std::max)((d - 0.4f) / 0.4f, 0.0f), 1.0f); return 1.0f - t * t * (3.0f - 2.0f * t); };
            RoofWrite& w = pending[nPending++];
            w.tx = tx;
            w.ty = ty;
            w.k  = k;
            w.id = land || has ? id : -1LL;   // not known yet: asked again
            w.v[0] = over ? roof - g_roofRef : -1e4f;
            w.v[1] = land ? ground - g_roofRef : -1e4f;
            w.v[2] = over ? flat(hi[0] - lo[0]) : 0.0f;
            w.v[3] = land ? flat(hi[1] - lo[1]) : 0.0f;
            minX = (std::min)(minX, tx);
            minY = (std::min)(minY, ty);
            maxX = (std::max)(maxX, tx);
            maxY = (std::max)(maxY, ty);
        }
        if (nPending > 0)
        {
            const RECT bounds = { minX, minY, maxX + 1, maxY + 1 };
            D3DLOCKED_RECT r;
            if (SUCCEEDED(g_roof->lpVtbl->LockRect(g_roof, 0, &r, &bounds, 0)))
            {
                char* base = static_cast<char*>(r.pBits);
                for (int i = 0; i < nPending; ++i)
                {
                    const RoofWrite& w = pending[i];
                    memcpy(base + (w.ty - minY) * r.Pitch + (w.tx - minX) * sizeof(w.v), w.v, sizeof(w.v));
                    g_cell[w.k] = w.id;
                }
                g_roof->lpVtbl->UnlockRect(g_roof, 0);
            }
        }
        return true;
    }

    const D3DRENDERSTATETYPE kTouched[] = {
        D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ALPHATESTENABLE, D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND,
        D3DRS_DESTBLEND, D3DRS_BLENDOP, D3DRS_CULLMODE, D3DRS_FOGENABLE, D3DRS_STENCILENABLE,
        D3DRS_SCISSORTESTENABLE, D3DRS_COLORWRITEENABLE, D3DRS_SRGBWRITEENABLE,
    };
    constexpr int kTouchedCount = sizeof(kTouched) / sizeof(kTouched[0]);

    float Wetness()
    {
        const LandSettings& s = g_cfg.land;
        if (!s.wet)
            return 0.0f;
        const float w = s.testWet > 0.0f ? s.testWet : ClimateWetness();
        return (std::min)(w * s.wetStrength, 1.0f);
    }

    double Frac(double v) { return v - floor(v); }
}

bool LandActive()
{
    const LandSettings& s = g_cfg.land;
    return g_cfg.master && !g_failed &&
           ((s.shade && s.shadeStrength > 0.0f) || (s.haze && s.hazeStrength > 0.0f) || Wetness() > 0.004f);
}

bool LandDraw(IDirect3DDevice9* dev)
{
    const bool logThis = g_logNext;
    g_logNext = false;
    if (!LandActive())
        return false;
    const LandSettings& s = g_cfg.land;
    IDirect3DTexture9* depth = DepthWorldTexture();
    float cam[3], player[3], sun[3] = { 0.4f, 0.3f, 0.86f };
    D3DMATRIX view, proj;
    if (!depth || !(ShadowWorldCamera(view, proj) || SunCamera(view, proj)) || !ClientCamera(cam) || !ClientPlayer(player))
    {
        if (logThis)
            Log("land: skipped: %s", depth ? "no camera, or not in the world" : "no readable depth");
        return false;
    }
    const bool haveSun = SunDirection(sun);

    // Indoors none of it is to be seen: eased over half a second.
    static float  inside = 0.0f;
    static double at = 0.0;
    const double now = Now();
    const float step = at > 0.0 ? static_cast<float>((std::min)(now - at, 0.5) * 2.0) : 1.0f;
    at = now;
    const float want = MapIndoors(player) ? 1.0f : 0.0f;
    inside += (std::min)((std::max)(want - inside, -step), step);
    const float out = 1.0f - inside;

    CloudCoverNow cover;
    const bool clouds = CloudsCoverNow(dev, cam, cover);
    float hour = 12.0f;
    const float night = ClientHour(hour) ? NightWeight(hour) : 0.0f;
    float shade = 0.0f;
    if (s.shade && clouds && haveSun)
        shade = s.shadeStrength * out * (1.0f - night) * (std::min)((std::max)((sun[2] - 0.06f) * 6.0f, 0.0f), 1.0f) *
                (std::min)((std::max)(1.6f - 1.3f * cover.cover, 0.0f), 1.0f) * cover.opacity;
    const float wet  = Wetness() * out;
    const float haze = s.haze ? (std::min)(s.hazeStrength * out, 1.0f) : 0.0f;
    if (shade <= 0.001f && wet <= 0.004f && haze <= 0.001f)
        return false;
    if (!Ensure(dev))
    {
        g_failed = true;
        Log("land: could not make its shaders or state block: off until the next reset");
        return false;
    }
    D3DMATRIX vp, inv, farInv = {};
    Mul(view, proj, vp);
    if (!Invert(vp, inv))
        return false;
    const D3DMATRIX nearVp = vp;
    float minZ = 0.0f, maxZ = 1.0f, farMin = 0.0f, farMax = 0.0f;
    ShadowWorldDepthRange(minZ, maxZ);
    D3DMATRIX fview, fproj;
    bool haveFar = ShadowFarCamera(fview, fproj, farMin, farMax);
    if (haveFar)
    {
        Mul(fview, fproj, vp);
        haveFar = Invert(vp, farInv);
    }
    const bool isWet = wet > 0.004f && Roofs(dev, cam) && clouds;

    auto* d = dev->lpVtbl;
    IDirect3DSurface9* target = nullptr;
    d->GetRenderTarget(dev, 0, &target);
    if (!target)
        return false;
    D3DSURFACE_DESC td = {};
    target->lpVtbl->GetDesc(target, &td);
    bool mirror = false;
    if (isWet && s.puddles > 0.0f)
    {
        if (g_scene && (g_sceneW != td.Width || g_sceneH != td.Height))
            SafeRelease(g_scene);
        if (!g_scene && SUCCEEDED(d->CreateTexture(dev, td.Width, td.Height, 1, D3DUSAGE_RENDERTARGET, td.Format, D3DPOOL_DEFAULT, &g_scene, nullptr)))
        {
            g_sceneW = td.Width;
            g_sceneH = td.Height;
        }
        IDirect3DSurface9* to = nullptr;
        if (g_scene && SUCCEEDED(g_scene->lpVtbl->GetSurfaceLevel(g_scene, 0, &to)) && to)
        {
            mirror = SUCCEEDED(d->StretchRect(dev, target, nullptr, to, nullptr, D3DTEXF_NONE));
            to->lpVtbl->Release(to);
        }
    }
    target->lpVtbl->Release(target);

    float pc[42 * 4] = {};
    memcpy(pc + 152, &nearVp, 64);
    memcpy(pc, &inv, 64);
    memcpy(pc + 16, &farInv, 64);
    pc[32] = minZ;
    pc[33] = maxZ - minZ > 1e-6f ? 1.0f / (maxZ - minZ) : 1.0f;
    pc[34] = farMin;
    pc[35] = haveFar && farMax - farMin > 1e-6f ? 1.0f / (farMax - farMin) : 0.0f;
    memcpy(pc + 36, sun, 12);
    pc[39] = shade;
    pc[40] = cover.height; pc[41] = cover.cover; pc[42] = 1.0f / (cover.edge * 1.6f);
    memcpy(pc + 44, cover.layer[0], 16);
    memcpy(pc + 48, cover.layer[1], 16);
    memcpy(pc + 52, cover.layer[2], 16);

    // The horizon's colour: the game's fog, which the far scenery ends in, turned toward the sky's glow.
    float hz[3] = { 0.62f, 0.68f, 0.76f }, glow[3];
    DWORD fogCol = 0;
    if (WorldFogColor(fogCol))
        for (int i = 0; i < 3; ++i)
            hz[i] = ((fogCol >> (16 - 8 * i)) & 0xFF) / 255.0f;
    const bool haveGlow = SkyGlowColour(glow);
    for (int i = 0; i < 3; ++i)
    {
        pc[56 + i] = haveGlow ? hz[i] * 0.55f + glow[i] * 0.45f : hz[i];
        pc[60 + i] = (std::min)(pc[56 + i] * 1.12f + (i == 0 ? 0.10f : i == 1 ? 0.06f : 0.0f), 1.0f);
    }
    pc[59] = haze;
    pc[63] = haveSun ? 0.7f * (1.0f - night) : 0.0f;
    pc[64] = 120.0f;
    // The morning fog whitens the far land by itself: the two together left the mountains white at dawn.
    pc[65] = ClimateHaze() / FogMorningNow() / (std::max)(s.hazeDistance, 100.0f);
    pc[66] = 1.0f / 160.0f;
    pc[67] = player[2] - cam[2] + 10.0f;
    pc[68] = s.debug ? 1.0f : 0.0f;
    int lit = 0;
    if (isWet)
    {
        pc[69] = s.testWet > 0.0f ? 1.0f : WaterRainAmount();
        pc[79] = static_cast<float>(fmod(now * 1.1, 512.0));
        pc[72] = wet; pc[73] = mirror ? s.puddles : 0.0f; pc[74] = s.wetLights; pc[75] = BodyMaskTexture() ? 1.0f : 0.0f;
        constexpr double kSize = 46.0;   // yards the puddles' noise covers
        D3DSURFACE_DESC nd = {};
        if (cover.noise)
            cover.noise->lpVtbl->GetLevelDesc(cover.noise, 0, &nd);
        pc[70] = static_cast<float>(2.0 / (fabs(proj.m[1][1]) * td.Height + 1e-6) * nd.Width / kSize);
        pc[76] = static_cast<float>(Frac(cam[0] / kSize));
        pc[77] = static_cast<float>(Frac(cam[1] / kSize));
        pc[78] = static_cast<float>(1.0 / kSize);
        constexpr double kSpan = kRoof * static_cast<double>(kRoofCell);
        pc[80] = static_cast<float>(Frac(cam[0] / kSpan));
        pc[81] = static_cast<float>(Frac(cam[1] / kSpan));
        pc[82] = g_roofRef - cam[2];
        pc[83] = static_cast<float>(1.0 / kSpan);
        for (int i = 0; i < 3; ++i)
            pc[84 + i] = pc[56 + i] * (1.0f - 0.25f * night);
        // The lamps of the last frame's glow, the ones that give the most light here.
        const LampLight* lights = nullptr;
        float lcam[3];
        const int n = LampGlowLights(lights, lcam);
        struct Pick { int i; float k; } pick[kLights];
        for (int i = 0; i < n; ++i)
        {
            const LampLight& L = lights[i];
            const float k = (L.colour[0] + L.colour[1] + L.colour[2]) * L.reach / (L.dist + 8.0f);
            if (L.fill || k <= 0.0f || L.dist > 160.0f)
                continue;
            int p = lit < kLights ? lit++ : kLights;
            while (p > 0 && pick[p - 1].k < k)
            {
                if (p < kLights) pick[p] = pick[p - 1];
                --p;
            }
            if (p < kLights)
                pick[p] = { i, k };
        }
        for (int i = 0; i < lit; ++i)
        {
            const LampLight& L = lights[pick[i].i];
            // The last one counted fades in from nothing: a lamp that comes and goes at the end of the list does not blink.
            const float edge = lit == kLights ? (std::min)((pick[i].k / (std::max)(pick[kLights - 1].k, 1e-6f) - 1.0f) * 3.0f, 1.0f) : 1.0f;
            for (int k = 0; k < 3; ++k)
            {
                pc[88 + i * 4 + k] = L.pos[k] + lcam[k] - cam[k];
                pc[120 + i * 4 + k] = L.colour[k] * edge;
            }
            pc[91 + i * 4] = 1.0f / (std::max)(L.reach * 1.8f, 4.0f);
        }
    }
    if (logThis)
        Log("land: shade %.2f (cover %.2f, clouds %s), haze %.2f x %.2f, wet %.2f with %d lamps, indoors %.2f, far camera %s "
            "(slice %.4f..%.4f)", shade, cover.cover, clouds ? "yes" : "no", haze, ClimateHaze(), wet, lit, inside,
            haveFar ? "yes" : "no", farMin, farMax);

    static double told = 0.0;   // once in ten minutes while it is wet: what the puddles have to go by
    if (isWet && (told <= 0.0 || now - told > 600.0) && now > 5.0)
    {
        told = now;
        float gz = 0.0f, fz = 0.0f;
        const bool g = MapGroundHeight(player[0], player[1], gz), f = MapFloorHeight(player[0], player[1], 1e5f, fz);
        Log("land: wet %.2f, puddles %.2f%s; you at %.1f, the ground %s %.1f, the highest floor %s %.1f", wet, s.puddles,
            mirror ? "" : " (no copy of the picture: none)", player[2], g ? "at" : "unknown", gz, f ? "at" : "none", fz);
    }

    // --- save ---------------------------------------------------------------------------------------
    IDirect3DSurface9* oldDS = nullptr;
    d->GetDepthStencilSurface(dev, &oldDS);
    g_sb->lpVtbl->Capture(g_sb);
    DWORD saved[kTouchedCount];
    for (int i = 0; i < kTouchedCount; ++i)
        d->GetRenderState(dev, kTouched[i], &saved[i]);
    IDirect3DBaseTexture9*       oldTex[6] = {};
    IDirect3DVertexShader9*      oldVS   = nullptr;
    IDirect3DPixelShader9*       oldPS   = nullptr;
    IDirect3DVertexDeclaration9* oldDecl = nullptr;
    DWORD                        oldFVF  = 0;
    for (DWORD i = 0; i < 6; ++i)
        d->GetTexture(dev, i, &oldTex[i]);
    d->GetVertexShader(dev, &oldVS);
    d->GetPixelShader(dev, &oldPS);
    d->GetVertexDeclaration(dev, &oldDecl);
    d->GetFVF(dev, &oldFVF);

    // --- draw ---------------------------------------------------------------------------------------
    d->SetDepthStencilSurface(dev, nullptr);   // the scene's depth is read, so it cannot be bound
    const DWORD states[kTouchedCount] = { D3DZB_FALSE, FALSE, FALSE, TRUE, D3DBLEND_ONE, D3DBLEND_SRCALPHA, D3DBLENDOP_ADD,
        D3DCULL_NONE, FALSE, FALSE, FALSE,
        D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE, FALSE };
    for (int i = 0; i < kTouchedCount; ++i)
        d->SetRenderState(dev, kTouched[i], states[i]);
    IDirect3DTexture9* tex[6] = { depth, cover.noise ? cover.noise : depth, WaterUnderDepth() ? WaterUnderDepth() : depth,
                                  BodyMaskTexture() ? BodyMaskTexture() : depth, g_roof, mirror ? g_scene : depth };
    for (DWORD i = 0; i < (isWet ? 6u : 2u); ++i)
    {
        const bool noise = i == 1 || i == 5, wrap = i == 1 || i == 4;
        d->SetTexture(dev, i, reinterpret_cast<IDirect3DBaseTexture9*>(tex[i]));
        d->SetSamplerState(dev, i, D3DSAMP_ADDRESSU, wrap ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
        d->SetSamplerState(dev, i, D3DSAMP_ADDRESSV, wrap ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
        d->SetSamplerState(dev, i, D3DSAMP_MINFILTER, noise ? D3DTEXF_LINEAR : D3DTEXF_POINT);
        d->SetSamplerState(dev, i, D3DSAMP_MAGFILTER, noise ? D3DTEXF_LINEAR : D3DTEXF_POINT);
        d->SetSamplerState(dev, i, D3DSAMP_MIPFILTER, noise ? D3DTEXF_LINEAR : D3DTEXF_NONE);
        d->SetSamplerState(dev, i, D3DSAMP_MIPMAPLODBIAS, 0);
        d->SetSamplerState(dev, i, D3DSAMP_MAXMIPLEVEL, 0);
        d->SetSamplerState(dev, i, D3DSAMP_SRGBTEXTURE, 0);
    }
    d->SetVertexShader(dev, g_vs);
    d->SetPixelShader(dev, isWet ? g_psWet : g_ps);
    d->SetPixelShaderConstantF(dev, 0, pc, isWet ? 42 : 18);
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
    for (DWORD i = 0; i < 6; ++i)
        d->SetTexture(dev, i, oldTex[i]);
    d->SetVertexShader(dev, oldVS);
    d->SetPixelShader(dev, oldPS);
    d->SetFVF(dev, oldFVF);
    if (oldDecl)
        d->SetVertexDeclaration(dev, oldDecl);
    d->SetDepthStencilSurface(dev, oldDS);
    g_sb->lpVtbl->Apply(g_sb);
    SafeRelease(oldDS);
    for (auto*& t : oldTex)
        SafeRelease(t);
    SafeRelease(oldVS);
    SafeRelease(oldPS);
    SafeRelease(oldDecl);
    return true;
}

void LandReset()
{
    SafeRelease(g_vs);
    SafeRelease(g_ps);
    SafeRelease(g_psWet);
    SafeRelease(g_sb);
    SafeRelease(g_roof);
    SafeRelease(g_scene);
    g_tried = g_failed = false;
    g_cellsNew = true;
}

void LandProbe() { g_logNext = true; }

void LandShaderList()
{
    ShaderPrecompile("land_vs", kVsHlsl, "vs_3_0");
    static const char* const kWet[] = { "WET", "1", nullptr, nullptr };
    ShaderPrecompile("land_ps", kPsHlsl, "ps_3_0");
    ShaderPrecompile("land_wet_ps", kPsHlsl, "ps_3_0", kWet);
}
