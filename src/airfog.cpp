// airfog (2026-12-27): the volumetric fog lies on a spell at the spell's distance, not at the wall's behind it.
//
// The fog is put over the finished world by the depth, and what is drawn additive or blended (spells, flames, smoke, sparks)
// writes none: it took the fog of whatever stands behind it, so a fireball in front of a far misty hill was as pale as the
// hill. Drawing such things after the fog (2026-10-12, spells.cpp, removed) meant holding draws back and making them again
// later, and Stormwind's fountain blinked.
//
// Here nothing is moved and nothing is drawn twice. The fog's own result of the last frame says, for each place on the
// screen, how much light it lets through from there (Tb) and what it adds (Fb). A draw is made where the client makes it,
// through a pixel shader that does what the client's texture stage does and then changes the colour so that the fog to come
// leaves what the fog at the draw's own distance would have:
//   additive:  C' = C Ta / Tb            since  C' Tb = C Ta
//   blended:   C' = (C Ta + Fa - Fb) / Tb
// Ta and Fa come from Tb and Fb by the share of the way through the fog that lies before it.
//
// Fixed-function draws (particles, ribbons) bring each pixel's place by the camera-space position in texture coordinate 1, as
// the rain splashes do (water.cpp). Models drawn by the client's vertex shader (auras) carry one distance, their first
// bone's, and only additive ones are taken: their blended batches are leaves and hair, which stand on their own depth.
// The idea of fogging each model at its own distance is Luxvelum's (Stormhand-dev, GPL-3.0); the way here is another.
#define CINTERFACE
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d9.h>

#include "airfog.h"
#include "common.h"
#include "config.h"
#include "shadercache.h"
#include "shadow.h"
#include "sun.h"
#include "sunshadows.h"
#include "underwater.h"
#include "volume.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
    constexpr DWORD kSampler = 13;
    constexpr int   kRegs = 9;

    // MOVED: fixed function, ps_2_b, the place in TEXCOORD1. Else ps_3_0 with the place on the screen from VPOS.
    const char* kPsHlsl = R"HLSL(
sampler2D sTex : register(s0);
sampler2D sFog : register(s13);    // the fog's last result: sun, sky, how much gets through, distance
float4 gVP[4] : register(c0);      // camera-relative world -> clip (fixed function)
float4 gOp    : register(c4);      // the stage's colour and alpha: 0 texture x colour, 1 texture, 2 colour; z the colour's
                                   // times 1, 2 or 4; w 1 for a blended draw, 0 for an additive one
                                   // by its alpha, -1 for one without
float4 gSun   : register(c5);      // the colour of the fog's sunlight; w how far the fog reaches, yards
float4 gSky   : register(c6);      // the colour of its sky light; w the model's distance
float4 gScr   : register(c7);      // 1 / the screen; the game's fog: z its end, w 1 / (end - start), 0 for none
float4 gGame  : register(c8);      // the game's fog colour
#ifdef MOVED
struct I { float4 col : COLOR0; float2 uv : TEXCOORD0; float4 p : TEXCOORD1; };
float4 main(I i) : COLOR
{
    const float3 A = i.p.xyz / i.p.w;
    const float  far = length(A);
    const float4 clip4 = A.x * gVP[0] + A.y * gVP[1] + A.z * gVP[2] + gVP[3];
    const float2 at = float2(0.5, -0.5) * clip4.xy / max(clip4.w, 1e-3) + 0.5;
    const float4 fog = tex2D(sFog, at);
#else
struct I { float4 col : COLOR0; float2 uv : TEXCOORD0; };
float4 main(I i, float2 vpos : VPOS) : COLOR
{
    const float  far = gSky.w;
    const float4 fog = tex2Dlod(sFog, float4((vpos + 0.5) * gScr.xy, 0, 0));
#endif
    const float4 t = tex2D(sTex, i.uv);
    const float4 m = t * i.col;
    float3 c = gOp.x < 0.5 ? m.rgb : (gOp.x < 1.5 ? t.rgb : i.col.rgb);
    const float a = gOp.y < 0.5 ? m.a : (gOp.y < 1.5 ? t.a : i.col.a);
    c = saturate(c * gOp.z);
#ifndef MOVED
    // The client's own fog: the device lays it over a ps_2_0's colour, not over a ps_3_0's.
    c = gScr.w > 0.0 ? lerp(gGame.rgb, c, saturate((gScr.z - far) * gScr.w)) : c;
#endif
    const float  Tb = clamp(fog.b, 0.08, 1.0);
    const float  part = saturate(far / max(min(fog.a, gSun.w), 1.0));
    const float  Ta = pow(max(Tb, 1e-6), part);
    const float  thin = Tb < 0.995 ? (1.0 - Ta) / (1.0 - Tb) : part;
    const float3 Fb = gSun.rgb * fog.r + gSky.rgb * fog.g;
    // An additive draw grows in its alpha first, where the blend takes it (gOp.w 0): the colour ends at 1, and one channel
    // stopped there while the others grow turned a green aura white. So the colour grows only as far as its brightest
    // channel may, and the brightest things stay a little under what they should be.
    const float  want = min(Ta / Tb, 4.0);
    const float  a1 = gOp.w > -0.5 ? min(a * want, 1.0) : a;
    const float  rest = want * a / max(a1, 1e-4);
    const float3 add = c * min(gOp.w > -0.5 ? rest : want, max(1.1 / max(max(c.r, max(c.g, c.b)), 1e-3), 1.0));
    const float3 mix = max((c * Ta - Fb * (1.0 - thin)) / Tb, 0.0);
    return gOp.w > 0.5 ? float4(mix, a) : float4(add, a1);
}
)HLSL";
    const char* const kMoved[] = { "MOVED", "1", nullptr, nullptr };

    IDirect3DPixelShader9* g_ps[2] = {};      // 0 fixed function, 1 with the client's vertex shader
    bool     g_tried[2] = {};
    unsigned g_n[3] = {};    // this frame's draws put right: particles, models; and the ones looked at
    bool     g_logNext = false;

    // This frame's: whether there is a fog result to use, and its constants.
    int      g_ready = -1;                    // -1 not looked yet
    VolumeLast g_fog;
    D3DMATRIX  g_camVP = {}, g_back = {};

    struct Saved
    {
        IDirect3DBaseTexture9* tex = nullptr;
        DWORD tci = 0, ttf = 0, samp[5] = {};
        D3DMATRIX tex1 = {};
        float c[kRegs * 4] = {};
        bool moved = false;
    } g_saved;
    constexpr D3DSAMPLERSTATETYPE kSamp[5] = { D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_MIPFILTER, D3DSAMP_ADDRESSU,
                                               D3DSAMP_ADDRESSV };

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

    IDirect3DPixelShader9* Shader(IDirect3DDevice9* dev, int which)
    {
        if (g_tried[which])
            return g_ps[which];
        const char* name = which ? "airfog_ps" : "airfog_ff_ps";
        const char* profile = which ? "ps_3_0" : "ps_2_b";
        const char* const* defines = which ? nullptr : kMoved;
        if (!ShaderCacheReady(name, kPsHlsl, profile, defines))
            return nullptr;
        g_tried[which] = true;
        auto compile = reinterpret_cast<PFN_D3DCompile>(CompilerProc("D3DCompile"));
        OgBlob* code = nullptr;
        OgBlob* errs = nullptr;
        if (compile && SUCCEEDED(compile(kPsHlsl, strlen(kPsHlsl), name, defines, nullptr, "main", profile, 0, 0, &code, &errs)) &&
            code)
            dev->lpVtbl->CreatePixelShader(dev, static_cast<const DWORD*>(code->lpVtbl->GetBufferPointer(code)), &g_ps[which]);
        if (!g_ps[which])
            Log("airfog: %s could not be made: %s", name,
                errs ? static_cast<const char*>(errs->lpVtbl->GetBufferPointer(errs)) : "(no message)");
        if (code) code->lpVtbl->Release(code);
        if (errs) errs->lpVtbl->Release(errs);
        return g_ps[which];
    }

    bool Ready()
    {
        if (!g_cfg.master || !g_cfg.fog.spells)
            return false;
        if (g_ready < 0)
        {
            D3DMATRIX view, proj;
            g_ready = VolumeLastFog(g_fog) && !UnderwaterActive() &&
                      (ShadowWorldCamera(view, proj) || SunCamera(view, proj)) ? 1 : 0;
            if (g_ready)
            {
                Mul(view, proj, g_camVP);
                g_ready = Invert(g_camVP, g_back) ? 1 : 0;
            }
        }
        return g_ready == 1;
    }

    // What a stage's operation does with the texture and the colour; false for one the shader does not know.
    bool Stage(DWORD op, DWORD a1, DWORD a2, float& what, float& times)
    {
        const auto known = [](DWORD a) { return a == D3DTA_TEXTURE || a == D3DTA_DIFFUSE || a == D3DTA_CURRENT; };
        times = 1.0f;
        if (op == D3DTOP_SELECTARG1 || op == D3DTOP_SELECTARG2)
        {
            const DWORD a = op == D3DTOP_SELECTARG1 ? a1 : a2;
            what = a == D3DTA_TEXTURE ? 1.0f : 2.0f;
            return known(a);
        }
        what = 0.0f;
        times = op == D3DTOP_MODULATE2X ? 2.0f : op == D3DTOP_MODULATE4X ? 4.0f : 1.0f;
        return (op == D3DTOP_MODULATE || op == D3DTOP_MODULATE2X || op == D3DTOP_MODULATE4X) && known(a1) && known(a2) &&
               (a1 == D3DTA_TEXTURE) != (a2 == D3DTA_TEXTURE);
    }
}

bool AirFogActive()
{
    return g_cfg.master && g_cfg.fog.spells && !UnderwaterActive();
}

bool AirFogBegin(IDirect3DDevice9* dev, bool vertexShader)
{
    if (!g_cfg.master || !g_cfg.fog.spells || !Ready())
        return false;
    auto* d = dev->lpVtbl;
    DWORD on = 0, zw = 1, src = 0, dst = 0, op = 0;
    d->GetRenderState(dev, D3DRS_ALPHABLENDENABLE, &on);
    if (!on)
        return false;
    d->GetRenderState(dev, D3DRS_ZWRITEENABLE, &zw);
    if (zw)
        return false;
    d->GetRenderState(dev, D3DRS_SRCBLEND, &src);
    d->GetRenderState(dev, D3DRS_DESTBLEND, &dst);
    d->GetRenderState(dev, D3DRS_BLENDOP, &op);
    const bool additive = dst == D3DBLEND_ONE && (src == D3DBLEND_ONE || src == D3DBLEND_SRCALPHA);
    const bool blended = src == D3DBLEND_SRCALPHA && dst == D3DBLEND_INVSRCALPHA;
    if (op != D3DBLENDOP_ADD || !(additive || (blended && !vertexShader)))
        return false;
    ++g_n[2];

    // The place: each pixel's for a fixed-function draw, the first bone's for a model.
    D3DMATRIX proj = {}, t;
    float far_ = 0.0f;
    if (vertexShader)
    {
        float bone[12];
        if (FAILED(d->GetVertexShaderConstantF(dev, 31, bone, 3)))
            return false;
        far_ = sqrtf(bone[3] * bone[3] + bone[7] * bone[7] + bone[11] * bone[11]);
        if (!(far_ > 0.3f && far_ < g_fog.reach))
            return false;
    }
    else
    {
        // Particles alone (their vertex: a place, a colour, one texture coordinate), in the world: a perspective.
        DWORD fvf = 0;
        DrawFvf(dev, &fvf);
        if (fvf != 0x142 || FAILED(d->GetTransform(dev, D3DTS_PROJECTION, &proj)) || proj.m[2][3] == 0.0f)
            return false;
        Mul(proj, g_back, t);
    }

    IDirect3DPixelShader9* was = nullptr;
    IDirect3DBaseTexture9* tex = nullptr;
    d->GetPixelShader(dev, &was);
    if (was)
    {
        was->lpVtbl->Release(was);
        return false;
    }
    d->GetTexture(dev, 0, &tex);
    if (!tex)
        return false;
    tex->lpVtbl->Release(tex);
    DWORD s[7] = {}, next = 0;
    d->GetTextureStageState(dev, 1, D3DTSS_COLOROP, &next);
    d->GetTextureStageState(dev, 0, D3DTSS_COLOROP, &s[0]);
    d->GetTextureStageState(dev, 0, D3DTSS_COLORARG1, &s[1]);
    d->GetTextureStageState(dev, 0, D3DTSS_COLORARG2, &s[2]);
    d->GetTextureStageState(dev, 0, D3DTSS_ALPHAOP, &s[3]);
    d->GetTextureStageState(dev, 0, D3DTSS_ALPHAARG1, &s[4]);
    d->GetTextureStageState(dev, 0, D3DTSS_ALPHAARG2, &s[5]);
    float k[kRegs * 4] = {}, alphaTimes;
    if (next != D3DTOP_DISABLE || !Stage(s[0], s[1], s[2], k[16], k[18]) || !Stage(s[3], s[4], s[5], k[17], alphaTimes) ||
        alphaTimes != 1.0f)
        return false;
    IDirect3DPixelShader9* ps = Shader(dev, vertexShader ? 1 : 0);
    if (!ps)
        return false;

    Saved& sv = g_saved;
    sv.moved = !vertexShader;
    d->GetTexture(dev, kSampler, &sv.tex);
    for (int i = 0; i < 5; ++i)
        d->GetSamplerState(dev, kSampler, kSamp[i], &sv.samp[i]);
    d->GetPixelShaderConstantF(dev, 0, sv.c, kRegs);

    memcpy(k, &g_camVP, 64);
    k[19] = !additive ? 1.0f : src == D3DBLEND_ONE ? -1.0f : 0.0f;
    for (int i = 0; i < 3; ++i)
    {
        k[20 + i] = g_fog.sun[i];
        k[24 + i] = g_fog.sky[i];
    }
    k[23] = g_fog.reach;
    k[27] = far_;
    k[28] = 1.0f / g_fog.width;
    k[29] = 1.0f / g_fog.height;
    if (vertexShader)
    {
        DWORD fogOn = 0, start = 0, end = 0, colour = 0;
        d->GetRenderState(dev, D3DRS_FOGENABLE, &fogOn);
        if (fogOn)
        {
            d->GetRenderState(dev, D3DRS_FOGSTART, &start);
            d->GetRenderState(dev, D3DRS_FOGEND, &end);
            d->GetRenderState(dev, D3DRS_FOGCOLOR, &colour);
            float a, b;
            memcpy(&a, &start, 4);
            memcpy(&b, &end, 4);
            k[30] = b;
            k[31] = b - a > 0.1f ? 1.0f / (b - a) : 0.0f;
            for (int i = 0; i < 3; ++i)
                k[32 + i] = static_cast<float>(colour >> (16 - 8 * i) & 255) / 255.0f;
        }
    }
    else
    {
        d->GetTextureStageState(dev, 1, D3DTSS_TEXCOORDINDEX, &sv.tci);
        d->GetTextureStageState(dev, 1, D3DTSS_TEXTURETRANSFORMFLAGS, &sv.ttf);
        d->GetTransform(dev, D3DTS_TEXTURE1, &sv.tex1);
        d->SetTextureStageState(dev, 1, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEPOSITION | 1);
        d->SetTextureStageState(dev, 1, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT4);
        d->SetTransform(dev, D3DTS_TEXTURE1, &t);
    }
    d->SetPixelShaderConstantF(dev, 0, k, kRegs);
    d->SetTexture(dev, kSampler, reinterpret_cast<IDirect3DBaseTexture9*>(g_fog.tex));
    const DWORD want[5] = { D3DTEXF_LINEAR, D3DTEXF_LINEAR, D3DTEXF_NONE, D3DTADDRESS_CLAMP, D3DTADDRESS_CLAMP };
    for (int i = 0; i < 5; ++i)
        d->SetSamplerState(dev, kSampler, kSamp[i], want[i]);
    d->SetPixelShader(dev, ps);
    ++g_n[vertexShader ? 1 : 0];
    return true;
}

void AirFogEnd(IDirect3DDevice9* dev)
{
    auto* d = dev->lpVtbl;
    Saved& sv = g_saved;
    d->SetPixelShader(dev, nullptr);
    d->SetTexture(dev, kSampler, sv.tex);   // never left bound: the fog's pass draws into it later in the frame
    for (int i = 0; i < 5; ++i)
        d->SetSamplerState(dev, kSampler, kSamp[i], sv.samp[i]);
    d->SetPixelShaderConstantF(dev, 0, sv.c, kRegs);
    if (sv.moved)
    {
        d->SetTextureStageState(dev, 1, D3DTSS_TEXCOORDINDEX, sv.tci);
        d->SetTextureStageState(dev, 1, D3DTSS_TEXTURETRANSFORMFLAGS, sv.ttf);
        d->SetTransform(dev, D3DTS_TEXTURE1, &sv.tex1);
    }
    if (sv.tex) sv.tex->lpVtbl->Release(sv.tex);
    sv.tex = nullptr;
}

void AirFogFrameEnd()
{
    if (g_logNext)
        Log("airfog: %s; %u particle draws and %u models put right, of %u additive or blended draws", g_ready == 1 ? "on" : "off",
            g_n[0], g_n[1], g_n[2]);
    g_logNext = false;
    g_n[0] = g_n[1] = g_n[2] = 0;
    g_ready = -1;
}

void AirFogReset()
{
    for (int i = 0; i < 2; ++i)
    {
        if (g_ps[i]) g_ps[i]->lpVtbl->Release(g_ps[i]);
        g_ps[i] = nullptr;
        g_tried[i] = false;
    }
    g_ready = -1;
}

void AirFogProbe() { g_logNext = true; }

void AirFogShaderList()
{
    ShaderPrecompile("airfog_ff_ps", kPsHlsl, "ps_2_b", kMoved);
    ShaderPrecompile("airfog_ps", kPsHlsl, "ps_3_0");
}
