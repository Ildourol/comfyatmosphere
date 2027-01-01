// daylight (2026-12-27): the light of the sky comes into rooms through their doors and windows.
//
// The client lights a room with its baked colours alone, the same at noon and at midnight. The building files say where
// the open air meets a room: the portals to an outdoor group, and the panes of the window textures (WmoOpening). Each is a
// rectangle that shines into its own room and no further: the room's box, with a soft edge, holds it, so little goes through
// a wall. Where the sun stands before an opening, its beam falls through too and lies on the floor and the walls in the
// opening's shape.
//
// It multiplies what is drawn (dst + dst * light): a dark corner stays dark and a red carpet stays red. The nearest
// kOpenings count; the last ones fade, so none blinks as you walk. At night nothing is drawn at all.
#define CINTERFACE
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d9.h>

#include "daylight.h"
#include "client.h"
#include "clouds.h"
#include "common.h"
#include "config.h"
#include "depth.h"
#include "mapterrain.h"
#include "shadercache.h"
#include "shadow.h"
#include "sun.h"
#include "sunshadows.h"
#include "water.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace
{
    constexpr int   kOpenings = 10;
    constexpr int   kRegs = 6;            // constants an opening
    constexpr int   kFirst = 10;          // the first one's
    constexpr float kFar = 70.0f;         // yards from the camera: openings past this are left out
    constexpr double kGather = 0.2;       // seconds between two looks at the map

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
float4 gInv[4]  : register(c0);     // clip -> camera-relative world
float4 gZ       : register(c4);     // the world's MinZ, 1 / its depth range, the farthest point lit squared
float4 gSun     : register(c5);     // to the sun
float4 gLift    : register(c6);     // the room you are in: a little light from everywhere; w: there is one
float4 gRoom    : register(c7);     // its middle; w cos
float4 gHalf    : register(c8);     // half its sides; w sin
float4 gBeam   : register(c9);     // the colour of its beam
float4 gO[60]   : register(c10);    // the openings: middle, 1 / reach; into the room, half u; u, half v; colour, the
                                    // sun's share; the room's middle, cos; half its sides, sin

// 1 inside a room's box, falling to 0 over a yard and a half outside it.
float Room(float3 P, float4 m, float4 h)
{
    float3 q = P - m.xyz;
    float3 o = abs(float3(q.x * m.w + q.y * h.w, q.y * m.w - q.x * h.w, q.z)) - h.xyz;
    return saturate(1.0 - max(o.x, max(o.y, o.z)) * 0.66);
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float raw = tex2Dlod(sDepth, float4(uv, 0, 0)).r;
    float d   = (raw - gZ.x) * gZ.y;
    float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    float4 wp = ndc.x * gInv[0] + ndc.y * gInv[1] + saturate(d) * gInv[2] + gInv[3];
    float3 P  = wp.xyz / max(wp.w, 1e-7);
    float3 N  = cross(ddx(P), ddy(P));
    N = normalize(N + float3(0.0, 0.0, 1e-7));
    N = dot(N, P) > 0.0 ? -N : N;
    // Across an outline the neighbours are of two things and N is of neither: such a pixel is lit as if it faced half way.
    float  far_ = sqrt(dot(P, P));
    float  edge = smoothstep(0.5, 1.0, (abs(ddx(far_)) + abs(ddy(far_))) * abs(dot(N, P)) / (0.02 * far_ * far_ + 0.05 * far_));
    float3 light = 0.0;
    [branch] if (d < 1.0 && dot(P, P) < gZ.z)
    {
        light = gLift.rgb * (gLift.w * Room(P, gRoom, gHalf));
        [unroll] for (int i = 0; i < 10; ++i)
        {
            float4 c = gO[i * 6], n = gO[i * 6 + 1];
            float3 r = P - c.xyz;
            float  f = dot(r, n.xyz);
            float  fall = saturate(1.0 - dot(r, r) * c.w * c.w);
            [branch] if (fall > 0.0 && f > -0.7)
            {
                float4 u = gO[i * 6 + 2], col = gO[i * 6 + 3];
                float3 v = cross(n.xyz, u.xyz);
                float2 h = float2(n.w, u.w);
                float2 e = float2(dot(r, u.xyz), dot(r, v));
                // The rectangle as a light: from the point of it between the nearest one and its middle.
                float2 k = clamp(e, -h, h) * 0.7;
                float3 L = u.xyz * k.x + v * k.y - r;
                float  d2 = dot(L, L) + 0.05;
                L /= sqrt(d2);
                float  area = 4.0 * h.x * h.y;
                float  seen = saturate(-dot(L, n.xyz) * 0.85 + 0.15);
                float  a = area * seen / (0.9 * d2 + area) * (lerp(saturate(dot(N, L)), 0.5, edge) * 0.8 + 0.2);
                // The sun's beam: back along it to the opening's plane.
                float  s = dot(gSun.xyz, n.xyz);
                float  b = 0.0;
                [branch] if (col.w > 0.0)
                {
                    float  t = f / max(-s, 0.05);
                    float2 m = (h - abs(e + t * float2(dot(gSun.xyz, u.xyz), dot(gSun.xyz, v)))) / (0.12 + t * 0.025);
                    b = col.w * saturate(m.x) * saturate(m.y) * lerp(saturate(dot(N, gSun.xyz) * 1.5), 0.5, edge);
                }
                float in_ = Room(P, gO[i * 6 + 4], gO[i * 6 + 5]) * saturate(f * 2.0 + 0.4);
                // The panes: the day behind them.
                float2 pane = saturate((h + 0.1 - abs(e)) * 8.0);
                light += col.rgb * (0.16 * pane.x * pane.y * saturate(1.6 - abs(f + 0.2) * 3.0));
                light += (col.rgb * a * fall + gBeam.rgb * b * saturate(fall * 3.0)) * (fall * in_);
            }
        }
    }
    light = light / (1.0 + max(light.r, max(light.g, light.b)) * 0.35);
    return float4(light, 1.0);
}
)HLSL";

    IDirect3DVertexShader9* g_vs = nullptr;
    IDirect3DPixelShader9*  g_ps = nullptr;
    IDirect3DStateBlock9*   g_sb = nullptr;
    bool g_tried = false, g_failed = false, g_logNext = false;

    MapOpening g_near[kOpenings + 1];
    float      g_beam[kOpenings + 1] = {};    // the sun reaches it: eased
    int        g_n = 0;
    double     g_gathered = 0.0;
    float      g_lift = 0.0f, g_room[10] = {};
    bool       g_inRoom = false;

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
            Log("daylight: %s failed to compile hr=0x%08X: %s", name, hr,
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
            if (OgBlob* c = Compile(kVsHlsl, "daylight_vs", "vs_3_0"))
            {
                dev->lpVtbl->CreateVertexShader(dev, static_cast<const DWORD*>(c->lpVtbl->GetBufferPointer(c)), &g_vs);
                c->lpVtbl->Release(c);
            }
            if (OgBlob* c = Compile(kPsHlsl, "daylight_ps", "ps_3_0"))
            {
                dev->lpVtbl->CreatePixelShader(dev, static_cast<const DWORD*>(c->lpVtbl->GetBufferPointer(c)), &g_ps);
                c->lpVtbl->Release(c);
            }
            if (g_vs && g_ps)
                Log("daylight: shaders compiled");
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

    // The open air before an opening: false under the ground, where a "way out" leads into a mountain or a cellar.
    bool Open(const MapOpening& o)
    {
        const float x = o.c[0] - o.n[0] * 3.0f, y = o.c[1] - o.n[1] * 3.0f;
        float gz;
        return !MapGroundHeight(x, y, gz) || gz < o.c[2] + o.hv + 1.5f;
    }

    // The sun falls on it from outside: no ground and no roof on the way, looked for at five places.
    bool SunReaches(const MapOpening& o, const float sun[3])
    {
        if (sun[0] * o.n[0] + sun[1] * o.n[1] + sun[2] * o.n[2] > -0.05f)
            return false;
        for (const float s : { 2.0f, 5.0f, 10.0f, 18.0f, 32.0f })
        {
            float p[3], z;
            for (int j = 0; j < 3; ++j)
                p[j] = o.c[j] - o.n[j] * 1.0f + sun[j] * s;
            if (MapGroundHeight(p[0], p[1], z) && z > p[2])
                return false;
            // A roof right over the opening is its own eaves: the sun comes in under them.
            const float flat = sqrtf((p[0] - o.c[0]) * (p[0] - o.c[0]) + (p[1] - o.c[1]) * (p[1] - o.c[1]));
            if (flat > 3.0f && MapFloorHeight(p[0], p[1], 1e6f, z) && z > p[2] + 0.5f)
                return false;
        }
        return true;
    }

    // The openings round the camera, with each one's sun eased over about a second.
    void Gather(const float cam[3], const float player[3], const float sun[3], double now)
    {
        if (g_gathered > 0.0 && now - g_gathered < kGather && now >= g_gathered)
            return;
        const float step = g_gathered > 0.0 ? static_cast<float>((std::min)(now - g_gathered, 1.0)) : 1.0f;
        g_gathered = now;
        MapOpening all[48];
        const int n = MapOpeningsNear(cam, kFar, all, 48);
        MapOpening was[kOpenings + 1];
        float      wasBeam[kOpenings + 1];
        const int  wasN = g_n;
        memcpy(was, g_near, sizeof(was));
        memcpy(wasBeam, g_beam, sizeof(wasBeam));
        g_n = 0;
        for (int i = 0; i < n && g_n <= kOpenings; ++i)
        {
            if (!Open(all[i]))
                continue;
            float from = -1.0f;
            for (int k = 0; k < wasN && from < 0.0f; ++k)
                if (memcmp(was[k].c, all[i].c, sizeof(was[k].c)) == 0)
                    from = wasBeam[k];
            const float to = SunReaches(all[i], sun) ? 1.0f : 0.0f;
            g_near[g_n] = all[i];
            g_beam[g_n] = from < 0.0f ? to : from + (std::min)((std::max)(to - from, -step), step);
            ++g_n;
        }
        // The room you stand in, if it is a house's and not a cave's: a little light from everywhere.
        float box[10], gz;
        bool in = MapIndoors(player, nullptr, 0, box) &&
                  !(MapGroundHeight(player[0], player[1], gz) && gz > player[2] + 3.0f);
        // MapIndoors goes by the floor, and the ground can lie a hand over a cut-out floor (the Goldshire inn): the
        // openings' own rooms count too, the smallest you are in.
        float least = 1e30f;
        for (int i = 0; i < n && !in; ++i)
        {
            const MapOpening& o = all[i];
            const float q[3] = { player[0] - o.room[0], player[1] - o.room[1], player[2] + 1.0f - o.room[2] };
            const float size = o.half[0] * o.half[1] * o.half[2];
            if (size >= least || fabsf(q[0] * o.turn[0] + q[1] * o.turn[1]) > o.half[0] ||
                fabsf(q[1] * o.turn[0] - q[0] * o.turn[1]) > o.half[1] || fabsf(q[2]) > o.half[2])
                continue;
            least = size;
            memcpy(box, o.room, 12);
            memcpy(box + 3, o.half, 12);
            box[6] = o.turn[0];
            box[7] = o.turn[1];
        }
        in = in || least < 1e29f;
        if (in)
            memcpy(g_room, box, sizeof(g_room));
        g_inRoom = in;
        g_lift = (std::min)((std::max)(g_lift + (in ? step : -step), 0.0f), 1.0f);
    }

    const D3DRENDERSTATETYPE kTouched[] = {
        D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ALPHATESTENABLE, D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND,
        D3DRS_DESTBLEND, D3DRS_BLENDOP, D3DRS_CULLMODE, D3DRS_FOGENABLE, D3DRS_STENCILENABLE,
        D3DRS_SCISSORTESTENABLE, D3DRS_COLORWRITEENABLE, D3DRS_SRGBWRITEENABLE,
    };
    constexpr int kTouchedCount = sizeof(kTouched) / sizeof(kTouched[0]);
}

bool DaylightActive()
{
    if (!g_cfg.master || g_failed || !g_cfg.daylight.enabled || g_cfg.daylight.strength <= 0.0f)
        return false;
    float hour = 12.0f;
    return !ClientHour(hour) || NightWeight(hour) < 0.98f;
}

bool DaylightDraw(IDirect3DDevice9* dev)
{
    const bool logThis = g_logNext;
    g_logNext = false;
    if (!DaylightActive())
        return false;
    const DaylightSettings& s = g_cfg.daylight;
    IDirect3DTexture9* depth = DepthWorldTexture();
    float cam[3], player[3], sun[3] = { 0.4f, 0.3f, 0.86f };
    D3DMATRIX view, proj;
    if (!depth || !(ShadowWorldCamera(view, proj) || SunCamera(view, proj)) || !ClientCamera(cam) || !ClientPlayer(player))
        return false;
    const bool haveSun = SunDirection(sun);
    Gather(cam, player, sun, Now());
    if (g_n == 0 && g_lift <= 0.0f)
    {
        if (logThis)
            Log("daylight: no door or window within %.0f yards", kFar);
        return false;
    }
    if (!Ensure(dev))
    {
        g_failed = true;
        Log("daylight: could not make its shaders or state block: off until the next reset");
        return false;
    }
    D3DMATRIX vp, inv;
    Mul(view, proj, vp);
    if (!Invert(vp, inv))
        return false;

    // How bright the day is, and its colour: the sky's own, half way to white; warm while the sun is low.
    float hour = 12.0f;
    const float night = ClientHour(hour) ? NightWeight(hour) : 0.0f;
    CloudCoverNow cover;
    const float closed = CloudsCoverNow(dev, cam, cover) ? Sat(cover.cover * 1.2f - 0.4f) : 0.0f;
    const float day = (1.0f - night) * (1.0f - 0.45f * closed) * s.strength;
    const float high = haveSun ? Sat(sun[2] * 2.2f) : 1.0f;
    float sky[3] = { 0.74f, 0.87f, 1.0f }, glow[3];
    if (SkyGlowColour(glow))
    {
        const float top = (std::max)({ glow[0], glow[1], glow[2], 0.05f });
        for (int i = 0; i < 3; ++i)
            sky[i] = sky[i] * 0.55f + glow[i] / top * 0.45f;
    }
    const float beamCol[3] = { 1.0f, 0.62f + 0.32f * high, 0.36f + 0.46f * high };

    auto* d = dev->lpVtbl;
    IDirect3DSurface9* target = nullptr;
    d->GetRenderTarget(dev, 0, &target);
    if (!target)
        return false;
    D3DSURFACE_DESC td = {};
    target->lpVtbl->GetDesc(target, &td);
    target->lpVtbl->Release(target);

    float minZ = 0.0f, maxZ = 1.0f;
    ShadowWorldDepthRange(minZ, maxZ);
    float pc[(kFirst + kOpenings * kRegs) * 4] = {};
    memcpy(pc, &inv, 64);
    pc[16] = minZ;
    pc[17] = maxZ - minZ > 1e-6f ? 1.0f / (maxZ - minZ) : 1.0f;
    pc[18] = (kFar + 40.0f) * (kFar + 40.0f);
    memcpy(pc + 20, sun, 12);
    for (int i = 0; i < 3; ++i)
    {
        pc[24 + i] = sky[i] * 0.16f * day;
        pc[28 + i] = g_room[i] - cam[i];
        pc[32 + i] = g_room[3 + i];
        pc[36 + i] = beamCol[i] * 2.0f * day * Sat(1.5f - 1.4f * closed);
    }
    pc[27] = g_lift;
    pc[31] = g_room[6];
    pc[35] = g_room[7];
    const int n = (std::min)(g_n, kOpenings);
    const float last = g_n > kOpenings ? g_near[kOpenings].dist : kFar;
    for (int i = 0; i < kOpenings; ++i)
    {
        float* c = pc + (kFirst + i * kRegs) * 4;
        if (i >= n)
        {
            c[3] = 1.0f;       // a reach of a yard, far under the ground
            c[2] = -1e5f;
            continue;
        }
        const MapOpening& o = g_near[i];
        for (int j = 0; j < 3; ++j)
        {
            c[j] = o.c[j] - cam[j];
            c[4 + j] = o.n[j];
            c[8 + j] = o.u[j];
            c[16 + j] = o.room[j] - cam[j];
            c[20 + j] = o.half[j];
        }
        const float size = sqrtf(4.0f * o.hu * o.hv);
        const float reach = (std::min)((std::max)(size * 5.0f, 8.0f), 45.0f) * s.reach;
        c[3] = 1.0f / reach;
        c[7] = o.hu;
        c[11] = o.hv;
        const float edge = Sat((last - o.dist) / 8.0f);
        for (int j = 0; j < 3; ++j)
            c[12 + j] = sky[j] * 6.5f * day * edge;
        c[15] = g_beam[i] * edge * (haveSun ? 1.0f : 0.0f);
        c[19] = o.turn[0];
        c[23] = o.turn[1];
    }
    static int said = -1;
    if (logThis || (s.debug && said != g_n))
    {
        char why[160] = "";
        MapIndoors(player, why, sizeof(why));
        Log("  daylight: you: %s; to the sun %.2f %.2f %.2f", why, sun[0], sun[1], sun[2]);
        for (int i = 0; i < g_n; ++i)
            for (const float t : { 2.0f, 5.0f, 10.0f, 18.0f, 32.0f })
            {
                float p[3], gz = -1.0f, fz = -1.0f;
                for (int j = 0; j < 3; ++j)
                    p[j] = g_near[i].c[j] - g_near[i].n[j] + sun[j] * t;
                MapGroundHeight(p[0], p[1], gz);
                MapFloorHeight(p[0], p[1], 1e6f, fz);
                Log("    %d: %2.0f yd out, height %.1f, ground %.1f, roof %.1f", i, t, p[2], gz, fz);
            }
        said = g_n;
        for (int i = 0; i < g_n; ++i)
            Log("  daylight: %s at %.1f %.1f %.1f into %.2f %.2f %.2f, %.1f x %.1f, %.1f yd, sun %.2f", g_near[i].window ? "window" : "door",
                g_near[i].c[0], g_near[i].c[1], g_near[i].c[2], g_near[i].n[0], g_near[i].n[1], g_near[i].n[2],
                g_near[i].hu * 2.0f, g_near[i].hv * 2.0f, g_near[i].dist, g_beam[i]);
        Log("daylight: %d openings (the nearest %s %.1f yards away, %.1f x %.1f, sun %.2f), day %.2f, in a room %s", g_n,
            g_n && g_near[0].window ? "a window" : "a door", g_n ? g_near[0].dist : 0.0f, g_n ? g_near[0].hu * 2.0f : 0.0f,
            g_n ? g_near[0].hv * 2.0f : 0.0f, g_beam[0], day, g_inRoom ? "yes" : "no");
    }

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
    d->GetFVF(dev, &oldFVF);

    // --- draw ---------------------------------------------------------------------------------------
    d->SetDepthStencilSurface(dev, nullptr);   // the scene's depth is read, so it cannot be bound
    const DWORD states[kTouchedCount] = { D3DZB_FALSE, FALSE, FALSE, TRUE, static_cast<DWORD>(s.debug ? D3DBLEND_ONE : D3DBLEND_DESTCOLOR),
        static_cast<DWORD>(s.debug ? D3DBLEND_ZERO : D3DBLEND_ONE), D3DBLENDOP_ADD, D3DCULL_NONE, FALSE, FALSE, FALSE,
        D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE, FALSE };
    for (int i = 0; i < kTouchedCount; ++i)
        d->SetRenderState(dev, kTouched[i], states[i]);
    d->SetTexture(dev, 0, reinterpret_cast<IDirect3DBaseTexture9*>(depth));
    d->SetSamplerState(dev, 0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    d->SetSamplerState(dev, 0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    d->SetSamplerState(dev, 0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    d->SetSamplerState(dev, 0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    d->SetSamplerState(dev, 0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    d->SetSamplerState(dev, 0, D3DSAMP_MIPMAPLODBIAS, 0);
    d->SetSamplerState(dev, 0, D3DSAMP_MAXMIPLEVEL, 0);
    d->SetSamplerState(dev, 0, D3DSAMP_SRGBTEXTURE, 0);
    d->SetVertexShader(dev, g_vs);
    d->SetPixelShader(dev, g_ps);
    d->SetPixelShaderConstantF(dev, 0, pc, kFirst + kOpenings * kRegs);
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

void DaylightReset()
{
    SafeRelease(g_vs);
    SafeRelease(g_ps);
    SafeRelease(g_sb);
    g_tried = g_failed = false;
    g_gathered = 0.0;
    g_n = 0;
}

void DaylightProbe() { g_logNext = true; }

void DaylightShaderList()
{
    ShaderPrecompile("daylight_vs", kVsHlsl, "vs_3_0");
    ShaderPrecompile("daylight_ps", kPsHlsl, "ps_3_0");
}
