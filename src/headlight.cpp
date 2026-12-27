// headlight: a mounted unit's lamp throws a cone of light at night (ported from paokkerkir-comfyatmosphere):
// the lamp on the model is there but lights nothing.
//
// Every mounted unit in the object list whose mount's model file (CreatureDisplayInfo.dbc, then CreatureModelData.dbc)
// holds a word of [headlight] models gets a lamp, [headlight] forward yards ahead of the unit's place along its
// facing and [headlight] height up, pointing along the facing, tilted a little down. The model itself carries no
// light (the file has no M2 lights; its emitters are the exhaust at the back), so its place is a setting to tune
// ([headlight] forward, height, tilt).
//
// Adaptations for this branch (keeping client.h/client.cpp and mapterrain.h/mapterrain.cpp untouched):
//   - Unit facing is read locally with a SEH-guarded object-manager walk mirroring client.cpp (playerPosOff + 12).
//   - Mount model names are resolved locally by asynchronously fetching CreatureDisplayInfo.dbc and
//     CreatureModelData.dbc via MapRequestFile() on the existing loader thread with bounds-checked WDBC parsing.
//
// One pass per lamp, over the part of the screen its cone can show in (LampRect). Each pixel's line of sight runs to
// the surface the world's depth shows, and a pixel whose line misses the cone is done after a few instructions.
//   - On the surface: the cone's weight at that point, times how squarely the surface faces the lamp (its normal from
//     the depth's neighbours), so the ground and walls in front of the mount are lit.
//   - In the air: the cone's weight summed in steps along the part of the line of sight inside the cone, as far as the
//     surface, so dust and mist show the cone; brighter looking into the lamp.
// By night only, by the game clock (NightWeight), [headlight] day of it by day.

#define CINTERFACE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <d3d9.h>

#include "headlight.h"
#include "client.h"
#include "common.h"
#include "config.h"
#include "depth.h"
#include "mapterrain.h"
#include "shadow.h"
#include "sun.h"
#include "shadercache.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
    constexpr int kMax = 4;   // lamps drawn at once, the nearest

    const char* kVsHlsl = R"HLSL(
float4 gHalf : register(c0);   // D3D9 half-pixel offset, in clip units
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
sampler2D sDepth : register(s0);    // the scene's depth (INTZ)
float4 gInv0 : register(c0);        // rows of inverse(camera view-projection): clip -> camera-relative world
float4 gInv1 : register(c1);
float4 gInv2 : register(c2);
float4 gInv3 : register(c3);
float4 gZ    : register(c4);        // the world viewport's MinZ, 1 / (MaxZ - MinZ), the night's weight, the target's width
float4 gP    : register(c5);        // the cone seen in the air, the light on surfaces, its length, tan(half angle)
float4 gCol  : register(c6);        // the light's colour, the target's height
float4 gL    : register(c8);        // the lamp, camera-relative; w its strength by its distance
float4 gD    : register(c9);        // its way (xyz, unit); w how many of its radii out the light still shows

// The cone's weight at a point: across, a soft edge that widens with the distance; along, a fall-off and an end.
float ConeW(float3 p)
{
    float3 v = p - gL.xyz;
    float  t = dot(v, gD.xyz);
    float  tanA = max(gP.w, 1e-4);
    float  coneLen = max(gP.z, 1.0);
    float  r = max(max(t, 0.0) * tanA + 0.15, 0.01);
    float3 q = v - t * gD.xyz;
    float  x = dot(q, q) / max(r * r, 1e-6);
    float  att = 1.0 + max(t * t, 0.0) * 0.02;
    return exp(-min(x * 2.0, 80.0)) * smoothstep(0.0, 1.2, t) * (1.0 - smoothstep(0.6 * coneLen, coneLen, t)) / max(att, 1.0);
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float  raw = tex2Dlod(sDepth, float4(uv, 0, 0)).r;
    float  d   = min(saturate((raw - gZ.x) * gZ.y), 0.99999);
    float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    float4 wp  = ndc.x * gInv0 + ndc.y * gInv1 + d * gInv2 + gInv3;
    float3 P   = wp.xyz / max(wp.w, 1e-6);
    bool   sky = d >= 0.99998;
    float  len = length(P);
    float3 dir = P / max(len, 1e-4);
    len = sky ? 1e6 : len;
    // The surface's normal from the world position's change across the pixel.
    float3 Nraw = cross(ddx(P), ddy(P));
    float  Nlen = length(Nraw);
    float3 N    = Nlen > 1e-6 ? (Nraw / Nlen) : float3(0.0, 0.0, 1.0);
    float  light = 0.0;
    // On the surface.
    float  onS = sky ? 0.0 : ConeW(P);
    [branch] if (onS > 0.0005)
    {
        float3 toL = gL.xyz - P;
        float  toLLen = length(toL);
        toL = toLLen > 1e-5 ? (toL / toLLen) : float3(0.0, 0.0, 1.0);
        light = gP.y * 3.0 * onS * lerp(0.35, 1.0, abs(dot(N, toL)));
    }
    // In the air. The part of the line of sight inside the cone: where a s^2 + 2 b s + c is not below 0 (the cone from its
    // own tip, a little behind the lamp), between the lamp and the light's end, before the surface.
    float  tanA    = max(gP.w, 1e-4);
    float  coneLen = max(gP.z, 1.0);
    float  tn      = gD.w * tanA;
    float3 tip     = gL.xyz - gD.xyz * (0.15 / tanA);
    float  dd      = dot(dir, gD.xyz);
    dd = abs(dd) < 1e-4 ? (dd < 0.0 ? -1e-4 : 1e-4) : dd;
    float  od  = -dot(tip, gD.xyz);
    float  m   = 1.0 + tn * tn;
    float  a   = m * dd * dd - 1.0;
    a = abs(a) < 1e-5 ? -1e-5 : a;
    float  b   = m * dd * od + dot(tip, dir);
    float  c   = m * od * od - dot(tip, tip);
    float  q   = b * b - a * c;
    float  ld  = dot(gL.xyz, gD.xyz);
    float  e0  = ld / dd, e1 = (ld + coneLen) / dd;
    float  s0  = max(min(e0, e1), 0.0);
    float  s1  = min(max(e0, e1), len);
    float  sq  = sqrt(max(q, 0.0)) / max(abs(a), 1e-5);
    float  mid = -b / a;
    // Below 0 the line crosses the cone: between the two roots. Over 0 it runs down the cone's way: past the far one.
    s0 = a < 0.0 ? max(s0, mid - sq) : (q > 0.0 && dd > 0.0 ? max(s0, mid + sq) : s0);
    s1 = a < 0.0 ? min(s1, mid + sq) : (q > 0.0 && dd < 0.0 ? min(s1, mid - sq) : s1);
    s1 = a < 0.0 && q <= 0.0 ? -1.0 : s1;
    [branch] if (s1 > s0)
    {
        // Interleaved gradient noise to start the steps at a different place on each pixel.
        float jit = frac(52.9829189 * frac(dot(uv * float2(gZ.w, gCol.w), float2(0.06711056, 0.00583715))));
        float stp = (s1 - s0) / 12.0;
        float air = 0.0;
        [loop] for (int k = 0; k < 12; ++k)
            air += ConeW(dir * (s0 + (k + jit) * stp));
        float look = saturate(-dd);
        light += gP.x * 0.4 * air * stp * (0.35 + 2.5 * look * look * look);
    }
    float3 sum = gCol.rgb * (light * gL.w * gZ.z);
    sum = (sum >= 0.0 && sum < 16.0) ? sum : 0.0;
    return float4(sum, 0.0);
}
)HLSL";

    IDirect3DVertexShader9* g_vs = nullptr;
    IDirect3DPixelShader9*  g_ps = nullptr;
    IDirect3DStateBlock9*   g_sb = nullptr;
    bool                    g_tried = false;
    bool                    g_failed = false;
    bool                    g_logNext = false;

    template <typename T> void SafeRelease(T*& p)
    {
        if (p) { p->lpVtbl->Release(p); p = nullptr; }
    }

    // Routed through shadercache via CompilerProc("D3DCompile") -> TimedCompile -> ShaderCacheCompile.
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
            Log("headlight: %s failed to compile hr=0x%08X: %s", name, hr,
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
            if (OgBlob* code = Compile(kVsHlsl, "headlight_vs", "vs_3_0"))
            {
                if (FAILED(dev->lpVtbl->CreateVertexShader(dev, static_cast<const DWORD*>(code->lpVtbl->GetBufferPointer(code)), &g_vs)))
                    g_vs = nullptr;
                code->lpVtbl->Release(code);
            }
            if (OgBlob* code = Compile(kPsHlsl, "headlight_ps", "ps_3_0"))
            {
                if (FAILED(dev->lpVtbl->CreatePixelShader(dev, static_cast<const DWORD*>(code->lpVtbl->GetBufferPointer(code)), &g_ps)))
                    g_ps = nullptr;
                code->lpVtbl->Release(code);
            }
            if (!g_vs || !g_ps)
            {
                SafeRelease(g_vs);
                SafeRelease(g_ps);
            }
            else
            {
                Log("headlight: shaders compiled");
            }
        }
        if (!g_vs || !g_ps)
            return false;
        if (!g_sb && (FAILED(dev->lpVtbl->CreateStateBlock(dev, D3DSBT_ALL, &g_sb)) || !g_sb))
            return false;
        return true;
    }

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

    // --- Local SEH-guarded object-manager reader for mounted units + facing ------------------------
    bool SafeCopy(uintptr_t src, void* dst, size_t n)
    {
        __try
        {
            memcpy(dst, reinterpret_cast<const void*>(src), n);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    intptr_t Slide()
    {
        static const intptr_t slide = reinterpret_cast<intptr_t>(GetModuleHandleW(nullptr)) - 0x00400000;
        return slide;
    }

    bool SaneWorld(const float p[3])
    {
        for (int i = 0; i < 3; ++i)
            if (!std::isfinite(p[i]) || p[i] < -20000.0f || p[i] > 20000.0f)
                return false;
        return true;
    }

    struct MountedUnit
    {
        float    pos[3];
        unsigned mount;
        float    facing;
    };

    // Walks the WoW 1.12.1 object manager matching client.cpp, collecting live mounted units with valid facing.
    int ReadMountedUnits(MountedUnit* out, int max, int* totalUnits)
    {
        if (totalUnits)
            *totalUnits = 0;
        const ClientSettings& b = g_cfg.client;
        if (!b.objMgrAddr || !b.playerPosOff || max <= 0)
            return 0;
        DWORD mgr = 0;
        if (!SafeCopy(static_cast<uintptr_t>(b.objMgrAddr + Slide()), &mgr, 4) || !mgr)
            return 0;
        DWORD link = 0, obj = 0, me[2] = {};
        if (!SafeCopy(mgr + 0xA4, &link, 4) || !SafeCopy(mgr + 0xAC, &obj, 4) || !SafeCopy(mgr + 0xC0, me, 8))
            return 0;
        int n = 0;
        int unitsSeen = 0;
        for (int i = 0; i < 16384 && obj && !(obj & 1); ++i)
        {
            DWORD type = 0;
            if (!SafeCopy(obj + 0x14, &type, 4))
                break;
            if (type == 3 || type == 4)
            {
                ++unitsSeen;
                if (n < max)
                {
                    float pos[3] = {};
                    DWORD fields = 0, mount = 0;
                    if (SafeCopy(obj + b.playerPosOff, pos, 12) && SaneWorld(pos) &&
                        SafeCopy(obj + 0x8, &fields, 4) && fields &&
                        SafeCopy(fields + 0x85 * 4, &mount, 4) && mount != 0)
                    {
                        DWORD guid[2] = {};
                        const bool self = SafeCopy(obj + 0x30, guid, 8) && guid[0] == me[0] && guid[1] == me[1];
                        DWORD health = 1, playerFlags = 0;
                        SafeCopy(fields + 0x16 * 4, &health, 4);
                        if (self)
                            SafeCopy(fields + 0xBE * 4, &playerFlags, 4);
                        const bool dead = health == 0 || (playerFlags & 0x10) != 0;
                        float facing = 0.0f;
                        const bool facingOk = !dead && SafeCopy(obj + b.playerPosOff + 12, &facing, 4) &&
                                              std::isfinite(facing) && facing > -20.0f && facing < 20.0f;
                        if (facingOk)
                        {
                            MountedUnit& u = out[n++];
                            memcpy(u.pos, pos, sizeof(pos));
                            u.mount = mount;
                            u.facing = facing;
                        }
                    }
                }
            }
            DWORD next = 0;
            if (!SafeCopy(obj + link + 4, &next, 4))
                break;
            obj = next;
        }
        if (totalUnits)
            *totalUnits = unitsSeen;
        return n;
    }

    // --- Asynchronous WDBC mount model resolver via MapRequestFile() --------------------------------
    uint32_t U32(const std::vector<uint8_t>& b, size_t off)
    {
        uint32_t v = 0;
        if (off + 4 <= b.size())
            memcpy(&v, b.data() + off, 4);
        return v;
    }

    bool RangeOk(size_t total, size_t off, uint64_t len)
    {
        return off <= total && len <= static_cast<uint64_t>(total - off);
    }

    enum DbcState { kDbcWaiting, kDbcReady, kDbcFailed };

    const std::string* LookupMountModel(unsigned display, bool& ready)
    {
        static DbcState                              cdiState = kDbcWaiting;
        static DbcState                              cmdState = kDbcWaiting;
        static std::unordered_map<unsigned, unsigned> displayModel;
        static std::unordered_map<unsigned, std::string> modelName;

        if (cdiState == kDbcWaiting)
        {
            std::vector<uint8_t> dbc;
            const int r = MapRequestFile("DBFilesClient\\CreatureDisplayInfo.dbc", dbc);
            if (r == 1)
            {
                if (dbc.size() >= 20 && U32(dbc, 0) == 0x43424457)   // "WDBC"
                {
                    const uint32_t rows = U32(dbc, 4), recSize = U32(dbc, 12);
                    const uint64_t tableBytes = static_cast<uint64_t>(rows) * recSize;
                    if (recSize >= 8 && RangeOk(dbc.size(), 20, tableBytes))
                    {
                        for (uint32_t row = 0; row < rows; ++row)
                        {
                            const size_t base = 20 + static_cast<size_t>(row) * recSize;
                            displayModel[U32(dbc, base)] = U32(dbc, base + 4);
                        }
                    }
                }
                cdiState = kDbcReady;
                Log("headlight: CreatureDisplayInfo.dbc loaded (%u displays)", static_cast<unsigned>(displayModel.size()));
            }
            else if (r < 0)
            {
                cdiState = kDbcFailed;
                Log("headlight: failed to read CreatureDisplayInfo.dbc");
            }
        }
        if (cmdState == kDbcWaiting)
        {
            std::vector<uint8_t> dbc;
            const int r = MapRequestFile("DBFilesClient\\CreatureModelData.dbc", dbc);
            if (r == 1)
            {
                if (dbc.size() >= 20 && U32(dbc, 0) == 0x43424457)   // "WDBC"
                {
                    const uint32_t rows = U32(dbc, 4), recSize = U32(dbc, 12), strSize = U32(dbc, 16);
                    const uint64_t tableBytes = static_cast<uint64_t>(rows) * recSize;
                    if (recSize >= 12 && RangeOk(dbc.size(), 20, tableBytes + strSize))
                    {
                        const size_t strs = 20 + static_cast<size_t>(tableBytes);
                        for (uint32_t row = 0; row < rows; ++row)
                        {
                            const size_t base = 20 + static_cast<size_t>(row) * recSize;
                            const uint32_t off = U32(dbc, base + 8);
                            std::string name;
                            if (off < strSize)
                            {
                                for (size_t k = strs + off; k < strs + strSize && k < dbc.size() && dbc[k]; ++k)
                                    name += static_cast<char>(dbc[k]);
                            }
                            modelName[U32(dbc, base)] = std::move(name);
                        }
                    }
                }
                cmdState = kDbcReady;
                Log("headlight: CreatureModelData.dbc loaded (%u models)", static_cast<unsigned>(modelName.size()));
            }
            else if (r < 0)
            {
                cmdState = kDbcFailed;
                Log("headlight: failed to read CreatureModelData.dbc");
            }
        }

        if (cdiState == kDbcWaiting || cmdState == kDbcWaiting)
        {
            ready = false;
            return nullptr;
        }
        ready = true;
        if (cdiState != kDbcReady || cmdState != kDbcReady)
            return nullptr;
        const auto d = displayModel.find(display);
        if (d == displayModel.end())
            return nullptr;
        const auto m = modelName.find(d->second);
        if (m == modelName.end() || m->second.empty())
            return nullptr;
        return &m->second;
    }

    struct ClipVertex { float x, y, z, u, v; };

    struct Lamp { float pos[3], dir[3], fade, d2; };

    // The part of the screen a cone can show in, in clip units (left, bottom, right, top): the box round it, a square at
    // the lamp and a larger one at the light's end, its 12 edges cut at the camera's plane. False when it shows in none.
    bool LampRect(const D3DMATRIX& vp, const float pos[3], const float dir[3], float length, float r0, float r1, float rect[4])
    {
        const float flat = sqrtf(dir[0] * dir[0] + dir[1] * dir[1]);
        const float u[3] = { flat > 1e-4f ? -dir[1] / flat : 1.0f, flat > 1e-4f ? dir[0] / flat : 0.0f, 0.0f };
        const float v[3] = { dir[1] * u[2] - dir[2] * u[1], dir[2] * u[0] - dir[0] * u[2], dir[0] * u[1] - dir[1] * u[0] };
        float h[8][4];
        for (int c = 0; c < 8; ++c)
        {
            const bool  end = (c & 4) != 0;
            const float r = end ? r1 : r0, a = (c & 1) ? r : -r, b = (c & 2) ? r : -r;
            float p[3];
            for (int k = 0; k < 3; ++k)
                p[k] = pos[k] + (end ? dir[k] * length : 0.0f) + u[k] * a + v[k] * b;
            for (int k = 0; k < 4; ++k)
                h[c][k] = p[0] * vp.m[0][k] + p[1] * vp.m[1][k] + p[2] * vp.m[2][k] + vp.m[3][k];
        }
        rect[0] = rect[1] = 1e9f;
        rect[2] = rect[3] = -1e9f;
        constexpr float kNear = 0.05f;
        for (int c = 0; c < 8; ++c)
            for (int axis = 1; axis < 8; axis <<= 1)
            {
                if (c & axis)
                    continue;
                const float* p = h[c];
                const float* q = h[c | axis];
                if (p[3] < kNear && q[3] < kNear)
                    continue;
                for (const float* e : { p, q })
                {
                    float x = e[0], y = e[1], w = e[3];
                    if (w < kNear)
                    {
                        const float denom = q[3] - p[3];
                        const float t = fabsf(denom) > 1e-6f ? (kNear - p[3]) / denom : 0.0f;
                        x = p[0] + (q[0] - p[0]) * t;
                        y = p[1] + (q[1] - p[1]) * t;
                        w = kNear;
                    }
                    rect[0] = (std::min)(rect[0], x / w); rect[1] = (std::min)(rect[1], y / w);
                    rect[2] = (std::max)(rect[2], x / w); rect[3] = (std::max)(rect[3], y / w);
                }
            }
        rect[0] = (std::max)(rect[0], -1.0f); rect[1] = (std::max)(rect[1], -1.0f);
        rect[2] = (std::min)(rect[2], 1.0f);  rect[3] = (std::min)(rect[3], 1.0f);
        return rect[2] > rect[0] && rect[3] > rect[1];
    }

    const D3DRENDERSTATETYPE kTouched[] = {
        D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ALPHATESTENABLE, D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND,
        D3DRS_DESTBLEND, D3DRS_BLENDOP, D3DRS_CULLMODE, D3DRS_FOGENABLE, D3DRS_STENCILENABLE,
        D3DRS_SCISSORTESTENABLE, D3DRS_COLORWRITEENABLE, D3DRS_SRGBWRITEENABLE,
    };
    constexpr int kTouchedCount = sizeof(kTouched) / sizeof(kTouched[0]);

    // The night's weight now, eased over a second so a clock jump does not switch the lights on in one frame.
    float Night()
    {
        static float  now = 0.0f;
        static double last = 0.0;
        float hour = 0.0f;
        const float target = ClientHour(hour) ? NightWeight(hour) : 0.0f;
        const double t = Now();
        if (last <= 0.0 || t - last > 2.0)
            now = target;
        else
            now += (target - now) * static_cast<float>(1.0 - exp(-(t - last) / 0.5));
        last = t;
        return now;
    }

    // Whether a mount display's model file holds one of the words of [headlight] models, by display id, once the
    // creature DBCs have been loaded on the loader thread.
    bool HasLamp(unsigned display, const HeadlightSettings& s)
    {
        static std::unordered_map<unsigned, bool> known;
        static std::string                        forModels;
        if (forModels != s.models)
        {
            forModels = s.models;
            known.clear();
        }
        const auto it = known.find(display);
        if (it != known.end())
            return it->second;
        bool ready = false;
        const std::string* file = LookupMountModel(display, ready);
        if (!ready)
            return false;
        if (!file)
        {
            known[display] = false;
            return false;
        }
        std::string name = *file;
        for (char& c : name)
            c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
        bool yes = false;
        const std::string list = s.models;
        for (size_t at = 0; at < list.size();)
        {
            size_t end = list.find(',', at);
            if (end == std::string::npos)
                end = list.size();
            std::string word = list.substr(at, end - at);
            while (!word.empty() && isspace(static_cast<unsigned char>(word.front())))
                word.erase(word.begin());
            while (!word.empty() && isspace(static_cast<unsigned char>(word.back())))
                word.pop_back();
            for (char& c : word)
                c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
            if (!word.empty() && name.find(word) != std::string::npos)
                yes = true;
            at = end + 1;
        }
        known[display] = yes;
        Log("headlight: mount display %u wears %s: %s", display, file->c_str(), yes ? "a lamp" : "no lamp");
        return yes;
    }
}

void HeadlightProbe()
{
    g_logNext = true;
}

bool HeadlightDraw(IDirect3DDevice9* dev)
{
    const bool logThis = g_logNext;
    g_logNext = false;
    const HeadlightSettings& s = g_cfg.headlight;
    if (!g_cfg.master || !s.enabled || g_failed || s.strength <= 0.0f || s.reach <= 0.0f)
        return false;
    const float night = s.day + (1.0f - s.day) * Night();
    if (night <= 0.01f)
        return false;
    float cam[3];
    if (!ClientCamera(cam))
        return false;

    // The lamps: every mounted unit with a lamp on its mount, within reach, the nearest kMax. With none about, the client's
    // list is walked four times a second, not each frame.
    static double nextLook = 0.0;
    const double now = Now();
    if (!logThis && now < nextLook && nextLook - now < 1.0)
        return false;
    nextLook = 0.0;
    static MountedUnit units[512];
    int totalUnits = 0;
    const int count = ReadMountedUnits(units, 512, &totalUnits);
    Lamp lamps[kMax];
    int n = 0;
    for (int i = 0; i < count; ++i)
    {
        const MountedUnit& u = units[i];
        if (!HasLamp(u.mount, s))
            continue;
        const float dx = u.pos[0] - cam[0], dy = u.pos[1] - cam[1];
        const float dist = sqrtf(dx * dx + dy * dy);
        const float x = (dist - 0.75f * s.reach) / (0.25f * s.reach);
        const float fade = x <= 0.0f ? 1.0f : x >= 1.0f ? 0.0f : 1.0f - x * x * (3.0f - 2.0f * x);
        if (fade <= 0.0f)
            continue;
        Lamp l;
        const float cf = cosf(u.facing), sf = sinf(u.facing);
        l.pos[0] = u.pos[0] + cf * s.forward;
        l.pos[1] = u.pos[1] + sf * s.forward;
        l.pos[2] = u.pos[2] + s.height;
        const float k = 1.0f / sqrtf(1.0f + s.tilt * s.tilt);
        l.dir[0] = cf * k; l.dir[1] = sf * k; l.dir[2] = s.tilt * k;
        l.fade = fade;
        l.d2 = dist * dist;
        if (n < kMax)
            lamps[n++] = l;
        else
        {
            int worst = 0;
            for (int j = 1; j < kMax; ++j)
                if (lamps[j].d2 > lamps[worst].d2) worst = j;
            if (l.d2 < lamps[worst].d2)
                lamps[worst] = l;
        }
        if (logThis)
            Log("headlight: lamp at (%.1f %.1f %.1f), facing %.2f rad (unit at (%.1f %.1f %.1f), mount display %u), "
                "%.0f yards off, strength %.2f", l.pos[0], l.pos[1], l.pos[2], u.facing, u.pos[0], u.pos[1], u.pos[2],
                u.mount, dist, fade);
    }
    if (logThis)
        Log("headlight: %d lamps of %d mounted (%d units), night %.2f", n, count, totalUnits, night);
    if (n == 0)
    {
        nextLook = now + 0.25;
        return false;
    }

    IDirect3DTexture9* depth = DepthWorldTexture();
    D3DMATRIX view, proj;
    if (!depth || !(ShadowWorldCamera(view, proj) || SunCamera(view, proj)))
        return false;
    if (!Ensure(dev))
    {
        g_failed = true;
        Log("headlight: could not make its shaders or state block: no headlights until the next reset");
        return false;
    }
    D3DMATRIX vp, inv;
    Mul(view, proj, vp);
    if (!Invert(vp, inv))
        return false;
    // Where each shows on the screen. The light's edge has no end of its own: as many radii out as leave it under half a
    // step of an 8-bit colour, by how bright it is set.
    const float coneLen = (std::max)(1.0f, s.length);
    const float angleDeg = (std::max)(1.0f, (std::min)(80.0f, s.angle));
    const float tanA = tanf(angleDeg * 3.14159265f / 180.0f);
    const float airVal = (std::max)(0.0f, s.air);
    const float surfVal = (std::max)(0.0f, s.surface);
    const float bright = night * s.strength * (3.0f * surfVal + 4.0f * airVal);
    const float radii  = sqrtf(0.5f * logf((std::max)(510.0f * bright, 3.0f)));
    float rect[kMax][4];
    bool  any = false, shows[kMax] = {};
    for (int i = 0; i < n; ++i)
    {
        const float rel[3] = { lamps[i].pos[0] - cam[0], lamps[i].pos[1] - cam[1], lamps[i].pos[2] - cam[2] };
        shows[i] = LampRect(vp, rel, lamps[i].dir, coneLen, radii * 0.15f, radii * (coneLen * tanA + 0.15f), rect[i]);
        any = any || shows[i];
    }
    if (!any)
        return false;
    auto* d = dev->lpVtbl;
    IDirect3DSurface9* target = nullptr;
    d->GetRenderTarget(dev, 0, &target);
    if (!target)
        return false;
    D3DSURFACE_DESC td = {};
    target->lpVtbl->GetDesc(target, &td);
    target->lpVtbl->Release(target);
    if (!td.Width || !td.Height)
        return false;

    // --- save ---------------------------------------------------------------------------------------
    IDirect3DSurface9* oldDS = nullptr;
    d->GetDepthStencilSurface(dev, &oldDS);
    g_sb->lpVtbl->Capture(g_sb);
    DWORD saved[kTouchedCount];
    for (int i = 0; i < kTouchedCount; ++i)
        d->GetRenderState(dev, kTouched[i], &saved[i]);
    IDirect3DBaseTexture9*       oldTex0 = nullptr;
    IDirect3DVertexShader9*      oldVS   = nullptr;
    IDirect3DVertexDeclaration9* oldDecl = nullptr;
    DWORD                        oldFVF  = 0;
    d->GetTexture(dev, 0, &oldTex0);
    d->GetVertexShader(dev, &oldVS);
    d->GetVertexDeclaration(dev, &oldDecl);
    d->GetFVF(dev, &oldFVF);

    // --- draw ---------------------------------------------------------------------------------------
    d->SetDepthStencilSurface(dev, nullptr);   // the scene's depth is read, so it cannot be bound
    d->SetRenderState(dev, D3DRS_ZENABLE,           D3DZB_FALSE);
    d->SetRenderState(dev, D3DRS_ZWRITEENABLE,      FALSE);
    d->SetRenderState(dev, D3DRS_ALPHATESTENABLE,   FALSE);
    d->SetRenderState(dev, D3DRS_CULLMODE,          D3DCULL_NONE);
    d->SetRenderState(dev, D3DRS_FOGENABLE,         FALSE);
    d->SetRenderState(dev, D3DRS_STENCILENABLE,     FALSE);
    d->SetRenderState(dev, D3DRS_SCISSORTESTENABLE, FALSE);
    d->SetRenderState(dev, D3DRS_SRGBWRITEENABLE,   FALSE);
    d->SetRenderState(dev, D3DRS_COLORWRITEENABLE,  D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN |
                                                    D3DCOLORWRITEENABLE_BLUE);
    d->SetRenderState(dev, D3DRS_ALPHABLENDENABLE,  TRUE);
    d->SetRenderState(dev, D3DRS_BLENDOP,           D3DBLENDOP_ADD);
    d->SetRenderState(dev, D3DRS_SRCBLEND,          D3DBLEND_ONE);
    d->SetRenderState(dev, D3DRS_DESTBLEND,         D3DBLEND_ONE);
    d->SetTexture(dev, 0, reinterpret_cast<IDirect3DBaseTexture9*>(depth));
    d->SetSamplerState(dev, 0, D3DSAMP_ADDRESSU,  D3DTADDRESS_CLAMP);
    d->SetSamplerState(dev, 0, D3DSAMP_ADDRESSV,  D3DTADDRESS_CLAMP);
    d->SetSamplerState(dev, 0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    d->SetSamplerState(dev, 0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    d->SetSamplerState(dev, 0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    d->SetSamplerState(dev, 0, D3DSAMP_SRGBTEXTURE, 0);
    d->SetVertexShader(dev, g_vs);
    d->SetPixelShader(dev, g_ps);

    float pc[7 * 4] = {};
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            pc[r * 4 + c] = inv.m[r][c];
    float minZ = 0.0f, maxZ = 1.0f;
    ShadowWorldDepthRange(minZ, maxZ);
    pc[16] = minZ;
    pc[17] = (maxZ - minZ) > 1e-6f ? 1.0f / (maxZ - minZ) : 1.0f;
    pc[18] = night * s.strength;
    pc[19] = static_cast<float>(td.Width);
    pc[20] = airVal;
    pc[21] = surfVal;
    pc[22] = coneLen;
    pc[23] = tanA;
    pc[24] = ((s.color >> 16) & 0xFF) / 255.0f;
    pc[25] = ((s.color >> 8) & 0xFF) / 255.0f;
    pc[26] = (s.color & 0xFF) / 255.0f;
    pc[27] = static_cast<float>(td.Height);
    // c0 to c6, then c8 and c9: the compiler keeps constants of its own (def) in c7 (verified via fxc).
    d->SetPixelShaderConstantF(dev, 0, pc, 7);
    const float half[4] = { -1.0f / td.Width, 1.0f / td.Height, 0.0f, 0.0f };
    d->SetVertexShaderConstantF(dev, 0, half, 1);
    d->SetFVF(dev, D3DFVF_XYZ | D3DFVF_TEX1);
    for (int i = 0; i < n; ++i)
    {
        if (!shows[i])
            continue;
        const Lamp& l = lamps[i];
        const float lc[8] = { l.pos[0] - cam[0], l.pos[1] - cam[1], l.pos[2] - cam[2], l.fade,
                              l.dir[0], l.dir[1], l.dir[2], radii };
        d->SetPixelShaderConstantF(dev, 8, lc, 2);
        const float* r = rect[i];
        const float u0 = r[0] * 0.5f + 0.5f, u1 = r[2] * 0.5f + 0.5f, v0 = 0.5f - r[3] * 0.5f, v1 = 0.5f - r[1] * 0.5f;
        const ClipVertex q[4] = {
            { r[0], r[3], 0.0f, u0, v0 }, { r[2], r[3], 0.0f, u1, v0 },
            { r[0], r[1], 0.0f, u0, v1 }, { r[2], r[1], 0.0f, u1, v1 },
        };
        d->DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof(ClipVertex));
    }

    // --- restore ------------------------------------------------------------------------------------
    for (int i = 0; i < kTouchedCount; ++i)
        d->SetRenderState(dev, kTouched[i], saved[i]);
    d->SetTexture(dev, 0, oldTex0);
    d->SetVertexShader(dev, oldVS);
    d->SetFVF(dev, oldFVF);
    if (oldDecl)
        d->SetVertexDeclaration(dev, oldDecl);
    d->SetDepthStencilSurface(dev, oldDS);
    g_sb->lpVtbl->Apply(g_sb);
    SafeRelease(oldDS);
    SafeRelease(oldTex0);
    SafeRelease(oldVS);
    SafeRelease(oldDecl);
    return true;
}

void HeadlightReset()
{
    SafeRelease(g_vs);
    SafeRelease(g_ps);
    SafeRelease(g_sb);
    g_tried = false;
    g_failed = false;
}

// The shaders this pass compiles, as it compiles them, for the cache's worker (shadercache.cpp).
void HeadlightShaderList()
{
    ShaderPrecompile("headlight_vs", kVsHlsl, "vs_3_0");
    ShaderPrecompile("headlight_ps", kPsHlsl, "ps_3_0");
}
