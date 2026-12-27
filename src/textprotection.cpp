// Global world-space text protection (textprotection.h).
#define CINTERFACE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <d3d9.h>
#include "textprotection.h"
#include "common.h"
#include "config.h"
#include "depth.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace
{
    TextProtectionHooks g_hooks = {};

    // Two layers (semantically ported from paokkerkir 0b0ae68). The client draws a unit's name with its model:
    // before the water when the model stands under the surface, after it when not (0x70832D), so a wading unit's
    // name comes before the water and yet lies over it. Names in layer [0] therefore keep their own depth too,
    // and are dimmed only where the final world depth (after water) is nearer than the letter.
    struct TextLayer
    {
        IDirect3DTexture9* tex = nullptr;
        IDirect3DSurface9* rt = nullptr;
        bool cleared = false;   // this frame
        bool used = false;
    };
    TextLayer g_layers[2];
    IDirect3DTexture9* g_nameDepthTex = nullptr;    // the depth of [0]'s letters, one sample a pixel
    IDirect3DSurface9* g_nameDepth = nullptr;
    bool g_nameDepthCleared = false;   // this frame
    bool g_nameDepthFailed = false;    // none can be made: names stay at full brightness
    int g_layer = 0;                   // 1 once the frame's first water is drawn
    IDirect3DPixelShader9* g_dimPs = nullptr;
    bool g_dimFailed = false;
    IDirect3DStateBlock9* g_compositeState = nullptr;
    UINT g_textW = 0;
    UINT g_textH = 0;
    bool g_capturingText = false;
    IDirect3DSurface9* g_textDepth = nullptr;   // borrowed (depth.cpp): resolved depth this frame's names test against
    bool g_depthThisFrame = false;
    bool g_loggedCapture = false;
    bool g_loggedRefused = false;
    uint64_t g_frameIndex = 0;

    constexpr uint64_t kNegativeRecheckFrames = 120;

    // lexara112.dll, a font mod, draws the client's text through shaders of its own (paokkerkir ded6415):
    // the glyphs come from its atlas pages in s12 to s15, and the client's own atlas in s0 stays blank.
    // It binds them as a batch of text starts, the client may take them off again, and its hook under ours
    // puts them back at the draw itself, so here the shaders may be there or not. What holds for the whole
    // batch is its pixel constant c220, whose x is the font size, set to 0 as the batch ends. Nothing of the
    // mod's is changed: the draw goes on with all it bound.
    constexpr UINT kFontModControl = 220;
    struct ShaderCheck { IDirect3DPixelShader9* ps; bool font; };
    ShaderCheck g_shaderChecks[64] = {};
    int g_shaderCheckCount = 0;

    bool IsFontModShader(IDirect3DPixelShader9* ps)
    {
        if (!ps)
            return false;
        for (int i = 0; i < g_shaderCheckCount; ++i)
            if (g_shaderChecks[i].ps == ps)
                return g_shaderChecks[i].font;
        bool font = false;
        auto dis = reinterpret_cast<PFN_D3DDisassemble>(CompilerProc("D3DDisassemble"));
        UINT size = 0;
        if (dis && SUCCEEDED(ps->lpVtbl->GetFunction(ps, nullptr, &size)) && size > 0 && size <= 65536)
        {
            std::string code(size, '\0');
            OgBlob* text = nullptr;
            if (SUCCEEDED(ps->lpVtbl->GetFunction(ps, &code[0], &size)) &&
                SUCCEEDED(dis(code.data(), size, 0, nullptr, &text)) && text)
            {
                const std::string t(static_cast<const char*>(text->lpVtbl->GetBufferPointer(text)),
                                    text->lpVtbl->GetBufferSize(text));
                text->lpVtbl->Release(text);
                font = t.find("dcl_2d s12") != std::string::npos &&
                       t.find("dcl_2d s15") != std::string::npos &&
                       t.find("c220") != std::string::npos;
            }
        }
        if (font)
            Log("names: pixel shader %p is the font mod's (lexara112.dll)", ps);
        if (g_shaderCheckCount == 64)
            g_shaderCheckCount = 0;   // full: start again
        g_shaderChecks[g_shaderCheckCount++] = { ps, font };
        return font;
    }

    struct AtlasCheck
    {
        IDirect3DBaseTexture9* texture = nullptr;
        uint64_t recheckFrame = 0;   // used for non-glyph cooldown cache
    };
    std::array<AtlasCheck, 16> g_atlasChecks{};
    std::array<AtlasCheck, 32> g_nonGlyphChecks{};
    unsigned g_nextAtlas = 0;
    unsigned g_nextNonGlyph = 0;

    // Legacy glyph atlases are single-level monochrome ARGB4444 sheets. Require
    // sparse glyph strokes as well as a matching format before redirecting a draw.
    bool LooksLikeGlyphAtlas(IDirect3DBaseTexture9* base)
    {
        if (!base || base->lpVtbl->GetType(base) != D3DRTYPE_TEXTURE)
            return false;
        for (const auto& entry : g_atlasChecks)
            if (entry.texture == base)
                return true;
        for (auto& entry : g_nonGlyphChecks)
        {
            if (entry.texture == base)
            {
                if (g_frameIndex < entry.recheckFrame)
                    return false;
                entry.texture->lpVtbl->Release(entry.texture);
                entry = {};
                break;
            }
        }

        auto* texture = reinterpret_cast<IDirect3DTexture9*>(base);
        D3DSURFACE_DESC desc = {};
        if (FAILED(texture->lpVtbl->GetLevelDesc(texture, 0, &desc)) ||
            desc.Format != D3DFMT_A4R4G4B4 || desc.Width != 256 || desc.Height != 256 ||
            texture->lpVtbl->GetLevelCount(texture) != 1)
            return false;

        D3DLOCKED_RECT lock = {};
        if (FAILED(texture->lpVtbl->LockRect(texture, 0, &lock, nullptr, D3DLOCK_READONLY | D3DLOCK_DONOTWAIT)) ||
            !lock.pBits)
            return false;
        unsigned white = 0, covered = 0, strokeRows = 0;
        bool monochrome = true;
        for (UINT y = 0; y < desc.Height && monochrome; ++y)
        {
            const auto* row = reinterpret_cast<const uint16_t*>(
                static_cast<const char*>(lock.pBits) + static_cast<ptrdiff_t>(y) * lock.Pitch);
            unsigned strokes = 0;
            bool previousWhite = false;
            for (UINT x = 0; x < desc.Width; ++x)
            {
                const auto pixel = row[x];
                const auto rgb = pixel & 0x0fff;
                const bool opaque = (pixel & 0xf000) != 0;
                const bool lit = opaque && rgb == 0x0fff;
                if (opaque && rgb != 0 && !lit)
                {
                    monochrome = false;
                    break;
                }
                white += lit;
                covered += opaque;
                strokes += lit && !previousWhite;
                previousWhite = lit;
            }
            strokeRows += strokes >= 4;
        }
        texture->lpVtbl->UnlockRect(texture, 0);
        const bool glyphs = monochrome && white >= 128 && covered < desc.Width * desc.Height / 2 && strokeRows >= 8;
        if (glyphs)
        {
            auto& entry = g_atlasChecks[g_nextAtlas++ % g_atlasChecks.size()];
            if (entry.texture)
                entry.texture->lpVtbl->Release(entry.texture);
            base->lpVtbl->AddRef(base);
            entry = { base, 0 };
        }
        else
        {
            // Non-glyph 256x256 A4R4G4B4 texture: cooldown before re-checking (atlases may populate later).
            auto& entry = g_nonGlyphChecks[g_nextNonGlyph++ % g_nonGlyphChecks.size()];
            if (entry.texture)
                entry.texture->lpVtbl->Release(entry.texture);
            base->lpVtbl->AddRef(base);
            entry = { base, g_frameIndex + kNegativeRecheckFrames };
        }
        return glyphs;
    }

    void ForgetFrame()
    {
        for (TextLayer& l : g_layers)
            l.cleared = l.used = false;
        g_nameDepthCleared = false;
        g_layer = 0;
        g_depthThisFrame = false;
        g_textDepth = nullptr;
    }

    void ReleaseLayers()
    {
        for (TextLayer& l : g_layers)
        {
            if (l.rt) l.rt->lpVtbl->Release(l.rt);
            if (l.tex) l.tex->lpVtbl->Release(l.tex);
            l = TextLayer();
        }
        if (g_nameDepth) g_nameDepth->lpVtbl->Release(g_nameDepth);
        if (g_nameDepthTex) g_nameDepthTex->lpVtbl->Release(g_nameDepthTex);
        g_nameDepth = nullptr;
        g_nameDepthTex = nullptr;
        g_nameDepthCleared = g_nameDepthFailed = false;
    }

    bool EnsureNameDepth(IDirect3DDevice9* dev)
    {
        if (g_nameDepth || g_nameDepthFailed)
            return g_nameDepth != nullptr;
        const D3DFORMAT intz = static_cast<D3DFORMAT>(MAKEFOURCC('I', 'N', 'T', 'Z'));
        if (FAILED(dev->lpVtbl->CreateTexture(dev, g_textW, g_textH, 1, D3DUSAGE_DEPTHSTENCIL, intz, D3DPOOL_DEFAULT,
                                              &g_nameDepthTex, nullptr)) ||
            !g_nameDepthTex ||
            FAILED(g_nameDepthTex->lpVtbl->GetSurfaceLevel(g_nameDepthTex, 0, &g_nameDepth)) ||
            !g_nameDepth)
        {
            if (g_nameDepth) g_nameDepth->lpVtbl->Release(g_nameDepth);
            if (g_nameDepthTex) g_nameDepthTex->lpVtbl->Release(g_nameDepthTex);
            g_nameDepthTex = nullptr;
            g_nameDepth = nullptr;
            g_nameDepthFailed = true;
            Log("names: no depth buffer for names under the water: they show at full brightness");
        }
        return g_nameDepth != nullptr;
    }

    bool EnsureTextTarget(IDirect3DDevice9* dev, const D3DSURFACE_DESC& desc)
    {
        if (desc.Width == 0 || desc.Height == 0)
            return false;
        if (g_textW != desc.Width || g_textH != desc.Height)
        {
            ReleaseLayers();
            g_textW = desc.Width;
            g_textH = desc.Height;
        }
        TextLayer& l = g_layers[g_layer];
        if (!l.rt)
        {
            if (FAILED(dev->lpVtbl->CreateTexture(dev, desc.Width, desc.Height, 1, D3DUSAGE_RENDERTARGET,
                                                  D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &l.tex, nullptr)) ||
                !l.tex ||
                FAILED(l.tex->lpVtbl->GetSurfaceLevel(l.tex, 0, &l.rt)) ||
                !l.rt)
            {
                if (l.rt) l.rt->lpVtbl->Release(l.rt);
                if (l.tex) l.tex->lpVtbl->Release(l.tex);
                l = TextLayer();
                return false;
            }
        }
        if (!g_compositeState &&
            (FAILED(dev->lpVtbl->CreateStateBlock(dev, D3DSBT_ALL, &g_compositeState)) || !g_compositeState))
        {
            g_compositeState = nullptr;
            return false;
        }
        return g_compositeState != nullptr;
    }

    // A name under the water, as the game shows it (paokkerkir 0b0ae68). Its water, drawn over the name, leaves the
    // name's hue at about half its brightness. Our water over it would leave no hue at all, and transparency alone
    // mixes red with blue water to grey. So the name is darkened and made only slightly transparent where the world's
    // final depth (after water) is nearer than the letter's depth; solid objects before water hid the letter already.
    const char* kDimHlsl =
        "sampler2D sText  : register(s0);\n"
        "sampler2D sWorld : register(s1);\n"
        "sampler2D sName  : register(s2);\n"
        "float4 main(float2 uv : TEXCOORD0) : COLOR\n"
        "{\n"
        "    float4 t = tex2D(sText, uv);\n"
        "    float water = (tex2D(sName, uv).r - tex2D(sWorld, uv).r) > 0.000001 ? 1.0 : 0.0;\n"
        "    return t * lerp(float4(1.0, 1.0, 1.0, 1.0), float4(0.5, 0.5, 0.5, 0.85), water);\n"
        "}\n";

    IDirect3DPixelShader9* DimShader(IDirect3DDevice9* dev)
    {
        if (g_dimPs || g_dimFailed)
            return g_dimPs;
        auto compile = reinterpret_cast<PFN_D3DCompile>(CompilerProc("D3DCompile"));
        OgBlob* code = nullptr;
        OgBlob* errs = nullptr;
        if (!compile || FAILED(compile(kDimHlsl, strlen(kDimHlsl), "names", nullptr, nullptr, "main", "ps_2_0", 0, 0,
                                       &code, &errs)) || !code ||
            FAILED(dev->lpVtbl->CreatePixelShader(dev, static_cast<const DWORD*>(code->lpVtbl->GetBufferPointer(code)),
                                                  &g_dimPs)) ||
            !g_dimPs)
        {
            if (g_dimPs) g_dimPs->lpVtbl->Release(g_dimPs);
            g_dimPs = nullptr;
            g_dimFailed = true;
            Log("names: the shader for names under the water failed (%s): they show at full brightness",
                errs ? static_cast<const char*>(errs->lpVtbl->GetBufferPointer(errs)) : "no message");
        }
        if (code) code->lpVtbl->Release(code);
        if (errs) errs->lpVtbl->Release(errs);
        return g_dimPs;
    }

    bool IsWorldSpaceTextState(IDirect3DDevice9* dev)
    {
        // Depth writes say nothing (paokkerkir 0b0ae68): the client's floating numbers write none, but a unit's
        // name does, with an alpha test (0x5C8B70 in the client).
        DWORD zEnable = 0, alphaBlend = 0, srcBlend = 0, dstBlend = 0, lighting = 0, fog = 0, blendOp = 0;
        dev->lpVtbl->GetRenderState(dev, D3DRS_ALPHABLENDENABLE, &alphaBlend);
        dev->lpVtbl->GetRenderState(dev, D3DRS_SRCBLEND, &srcBlend);
        dev->lpVtbl->GetRenderState(dev, D3DRS_DESTBLEND, &dstBlend);
        dev->lpVtbl->GetRenderState(dev, D3DRS_LIGHTING, &lighting);
        dev->lpVtbl->GetRenderState(dev, D3DRS_FOGENABLE, &fog);

        if (FAILED(dev->lpVtbl->GetRenderState(dev, D3DRS_BLENDOP, &blendOp)) || blendOp != D3DBLENDOP_ADD)
            return false;
        if (!alphaBlend || srcBlend != D3DBLEND_SRCALPHA || dstBlend != D3DBLEND_INVSRCALPHA)
            return false;
        dev->lpVtbl->GetRenderState(dev, D3DRS_ZENABLE, &zEnable);

        IDirect3DPixelShader9* ps = nullptr;
        IDirect3DVertexShader9* vs = nullptr;
        dev->lpVtbl->GetPixelShader(dev, &ps);
        const bool fontMod = ps && IsFontModShader(ps);
        const bool otherPs = ps && !fontMod;
        if (ps) ps->lpVtbl->Release(ps);
        if (otherPs)
            return false;
        float control[4] = {};
        if (SUCCEEDED(dev->lpVtbl->GetPixelShaderConstantF(dev, kFontModControl, control, 1)) &&
            control[0] >= 1.0f && control[0] < 4096.0f)
            return true;   // a batch of the font mod's glyphs, whatever is bound at this moment
        dev->lpVtbl->GetVertexShader(dev, &vs);
        if (vs) vs->lpVtbl->Release(vs);
        if (!fontMod && (vs || !zEnable || lighting || fog))
            return false;

        IDirect3DBaseTexture9* tex = nullptr;
        dev->lpVtbl->GetTexture(dev, 0, &tex);
        const bool glyphAtlas = LooksLikeGlyphAtlas(tex);
        if (tex) tex->lpVtbl->Release(tex);
        return glyphAtlas;
    }

    // The letters once more, into their own depth only. The target stays bound with its colour writes off.
    template <class Draw>
    void DrawNameDepth(IDirect3DDevice9* dev, const D3DVIEWPORT9& viewport, const RECT& scissor, const Draw& draw)
    {
        auto* d = dev->lpVtbl;
        const D3DRENDERSTATETYPE rs[] = { D3DRS_COLORWRITEENABLE, D3DRS_ZWRITEENABLE, D3DRS_ZFUNC, D3DRS_ALPHATESTENABLE,
                                          D3DRS_ALPHAREF, D3DRS_ALPHAFUNC };
        const DWORD want[] = { 0, TRUE, D3DCMP_LESSEQUAL, TRUE, 1, D3DCMP_GREATEREQUAL };
        IDirect3DSurface9* bound = nullptr;
        d->GetDepthStencilSurface(dev, &bound);
        if (SUCCEEDED(d->SetDepthStencilSurface(dev, g_nameDepth)))
        {
            if (!g_nameDepthCleared)
            {
                const D3DVIEWPORT9 all = { 0, 0, g_textW, g_textH, 0.0f, 1.0f };
                const RECT full = { 0, 0, static_cast<LONG>(g_textW), static_cast<LONG>(g_textH) };
                d->SetViewport(dev, &all);
                d->SetScissorRect(dev, &full);
                g_nameDepthCleared = SUCCEEDED(d->Clear(dev, 0, nullptr, D3DCLEAR_ZBUFFER, 0, 1.0f, 0));
                d->SetViewport(dev, &viewport);
                d->SetScissorRect(dev, &scissor);
            }
            DWORD old[6] = {};
            for (int i = 0; i < 6; ++i)
            {
                d->GetRenderState(dev, rs[i], &old[i]);
                d->SetRenderState(dev, rs[i], want[i]);
            }
            draw();
            for (int i = 0; i < 6; ++i)
                d->SetRenderState(dev, rs[i], old[i]);
        }
        d->SetDepthStencilSurface(dev, bound);
        if (bound)
            bound->lpVtbl->Release(bound);
    }
}

void TextProtectionAttach(const TextProtectionHooks& hooks)
{
    g_hooks = hooks;
}

void TextProtectionBeginFrame(IDirect3DDevice9* /*dev*/)
{
    ++g_frameIndex;
    ForgetFrame();
}

void TextProtectionWaterBegan()
{
    g_layer = 1;
}

void TextProtectionForget(IDirect3DPixelShader9* ps)
{
    if (!ps)
        return;
    for (int i = 0; i < g_shaderCheckCount; ++i)
        if (g_shaderChecks[i].ps == ps)
        {
            g_shaderChecks[i] = g_shaderChecks[--g_shaderCheckCount];
            return;
        }
}

void TextProtectionReset()
{
    g_shaderCheckCount = 0;
    ForgetFrame();
    ReleaseLayers();
    if (g_dimPs)
    {
        g_dimPs->lpVtbl->Release(g_dimPs);
        g_dimPs = nullptr;
    }
    g_dimFailed = false;
    for (auto& entry : g_atlasChecks)
    {
        if (entry.texture)
            entry.texture->lpVtbl->Release(entry.texture);
        entry = {};
    }
    for (auto& entry : g_nonGlyphChecks)
    {
        if (entry.texture)
            entry.texture->lpVtbl->Release(entry.texture);
        entry = {};
    }
    g_nextAtlas = 0;
    g_nextNonGlyph = 0;
    g_frameIndex = 0;
    g_loggedCapture = false;
    g_loggedRefused = false;
    if (g_compositeState)
    {
        g_compositeState->lpVtbl->Release(g_compositeState);
        g_compositeState = nullptr;
    }
    g_textW = 0;
    g_textH = 0;
    g_capturingText = false;
}

bool TextProtectionTryCaptureDraw(IDirect3DDevice9* dev,
                                  bool inWorld,
                                  bool isIndexed,
                                  bool isUP,
                                  D3DPRIMITIVETYPE prim,
                                  INT baseVertexIndex,
                                  UINT minVertexIndex,
                                  UINT numVertices,
                                  UINT startIndex,
                                  UINT primCount,
                                  const void* vertexData,
                                  UINT vertexStride,
                                  const void* indexData,
                                  D3DFORMAT indexFormat)
{
    if (!g_cfg.master || !g_cfg.sky.preserveNameColor || g_capturingText || !dev || !inWorld || primCount == 0)
        return false;
    if (prim != D3DPT_TRIANGLELIST && prim != D3DPT_TRIANGLESTRIP)
        return false;
    if (!IsWorldSpaceTextState(dev))
        return false;
    IDirect3DSurface9* oldRT = nullptr;
    if (FAILED(dev->lpVtbl->GetRenderTarget(dev, 0, &oldRT)) || !oldRT)
        return false;

    // The world's target is the back buffer or, with the game's Full Screen Glow, a client RT of the same size.
    IDirect3DSurface9* backBuffer = nullptr;
    D3DSURFACE_DESC desc = {}, bbDesc = {};
    D3DVIEWPORT9 viewport = {};
    RECT scissor = {};
    bool ready = SUCCEEDED(dev->lpVtbl->GetBackBuffer(dev, 0, 0, D3DBACKBUFFER_TYPE_MONO, &backBuffer)) && backBuffer &&
        SUCCEEDED(backBuffer->lpVtbl->GetDesc(backBuffer, &bbDesc)) && SUCCEEDED(oldRT->lpVtbl->GetDesc(oldRT, &desc)) &&
        desc.Width == bbDesc.Width && desc.Height == bbDesc.Height &&
        SUCCEEDED(dev->lpVtbl->GetViewport(dev, &viewport)) && SUCCEEDED(dev->lpVtbl->GetScissorRect(dev, &scissor));
    if (backBuffer)
        backBuffer->lpVtbl->Release(backBuffer);

    // Names are hidden by what stands before them. Our target has one sample a pixel, so with multisampling they are
    // tested against the world's depth resolved, once a frame at the first name (paokkerkir ded6415). A multisampled
    // target of our own would be ~115 MB at 2560 x 1440 and 8x.
    const bool multisampled = desc.MultiSampleType != D3DMULTISAMPLE_NONE;
    IDirect3DSurface9* oldDepth = nullptr;
    if (ready && multisampled)
    {
        if (!g_depthThisFrame)
        {
            g_depthThisFrame = true;
            g_textDepth = DepthSingleSample(dev);
        }
        ready = g_textDepth != nullptr && SUCCEEDED(dev->lpVtbl->GetDepthStencilSurface(dev, &oldDepth)) && oldDepth;
    }
    ready = ready && EnsureTextTarget(dev, desc);
    if (!ready && !g_loggedRefused)
    {
        g_loggedRefused = true;
        Log("names: overhead names stay in the world's picture and take its colours (target %u x %u, multisample %d, "
            "back buffer %u x %u, depth %s)", desc.Width, desc.Height, static_cast<int>(desc.MultiSampleType),
            bbDesc.Width, bbDesc.Height, !multisampled ? "as bound" : g_textDepth ? "resolved" : "not resolved");
    }
    const auto putBack = [&]
    {
        if (oldDepth)
            dev->lpVtbl->SetDepthStencilSurface(dev, oldDepth);
        dev->lpVtbl->SetRenderTarget(dev, 0, oldRT);
        dev->lpVtbl->SetViewport(dev, &viewport);
        dev->lpVtbl->SetScissorRect(dev, &scissor);
        if (oldDepth)
            oldDepth->lpVtbl->Release(oldDepth);
        oldRT->lpVtbl->Release(oldRT);
    };
    if (!ready)
    {
        if (oldDepth)
            oldDepth->lpVtbl->Release(oldDepth);
        oldRT->lpVtbl->Release(oldRT);
        return false;
    }
    if (FAILED(dev->lpVtbl->SetRenderTarget(dev, 0, g_layers[g_layer].rt)) ||
        (oldDepth && FAILED(dev->lpVtbl->SetDepthStencilSurface(dev, g_textDepth))))
    {
        putBack();
        return false;
    }
    if (!g_layers[g_layer].cleared)
    {
        const D3DVIEWPORT9 all = { 0, 0, g_textW, g_textH, 0.0f, 1.0f };
        const RECT full = { 0, 0, static_cast<LONG>(g_textW), static_cast<LONG>(g_textH) };
        dev->lpVtbl->SetViewport(dev, &all);
        dev->lpVtbl->SetScissorRect(dev, &full);
        const bool cleared = SUCCEEDED(dev->lpVtbl->Clear(dev, 0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0));
        if (!cleared)
        {
            putBack();
            return false;
        }
        g_layers[g_layer].cleared = true;
    }
    if (FAILED(dev->lpVtbl->SetViewport(dev, &viewport)) || FAILED(dev->lpVtbl->SetScissorRect(dev, &scissor)))
    {
        putBack();
        return false;
    }
    if (!g_loggedCapture)
    {
        g_loggedCapture = true;
        Log("names: overhead names are kept out of the light, the shade and the colours (%u x %u, multisample %d)",
            desc.Width, desc.Height, static_cast<int>(desc.MultiSampleType));
    }

    DWORD oldSep = 0, oldSrcA = 0, oldDstA = 0, oldOpA = 0, oldWrite = 0;
    dev->lpVtbl->GetRenderState(dev, D3DRS_SEPARATEALPHABLENDENABLE, &oldSep);
    dev->lpVtbl->GetRenderState(dev, D3DRS_SRCBLENDALPHA, &oldSrcA);
    dev->lpVtbl->GetRenderState(dev, D3DRS_DESTBLENDALPHA, &oldDstA);

    dev->lpVtbl->GetRenderState(dev, D3DRS_BLENDOPALPHA, &oldOpA);
    dev->lpVtbl->SetRenderState(dev, D3DRS_BLENDOPALPHA, D3DBLENDOP_ADD);
    dev->lpVtbl->SetRenderState(dev, D3DRS_SEPARATEALPHABLENDENABLE, TRUE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_SRCBLENDALPHA, D3DBLEND_ONE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_DESTBLENDALPHA, D3DBLEND_INVSRCALPHA);

    dev->lpVtbl->GetRenderState(dev, D3DRS_COLORWRITEENABLE, &oldWrite);
    dev->lpVtbl->SetRenderState(dev, D3DRS_COLORWRITEENABLE, oldWrite | D3DCOLORWRITEENABLE_ALPHA);
    // Into the resolved copy a name's depth may go: a nearer name hides a farther one, and the copy is made again
    // at the world's end. Into the world's own depth it may not: water took the letters for things standing in it.
    DWORD oldZWrite = 0;
    dev->lpVtbl->GetRenderState(dev, D3DRS_ZWRITEENABLE, &oldZWrite);
    if (oldZWrite && !oldDepth)
        dev->lpVtbl->SetRenderState(dev, D3DRS_ZWRITEENABLE, FALSE);
    g_capturingText = true;
    const auto draw = [&]
    {
        HRESULT hr = E_FAIL;
        if (isUP)
        {
            if (isIndexed)
                hr = g_hooks.drawIdxPrimUP
                    ? g_hooks.drawIdxPrimUP(dev, prim, minVertexIndex, numVertices, primCount, indexData, indexFormat, vertexData, vertexStride)
                    : dev->lpVtbl->DrawIndexedPrimitiveUP(dev, prim, minVertexIndex, numVertices, primCount, indexData, indexFormat, vertexData, vertexStride);
            else
                hr = g_hooks.drawPrimUP
                    ? g_hooks.drawPrimUP(dev, prim, primCount, vertexData, vertexStride)
                    : dev->lpVtbl->DrawPrimitiveUP(dev, prim, primCount, vertexData, vertexStride);
        }
        else
        {
            if (isIndexed)
                hr = g_hooks.drawIdxPrim
                    ? g_hooks.drawIdxPrim(dev, prim, baseVertexIndex, minVertexIndex, numVertices, startIndex, primCount)
                    : dev->lpVtbl->DrawIndexedPrimitive(dev, prim, baseVertexIndex, minVertexIndex, numVertices, startIndex, primCount);
            else
                hr = g_hooks.drawPrim
                    ? g_hooks.drawPrim(dev, prim, startIndex, primCount)
                    : dev->lpVtbl->DrawPrimitive(dev, prim, startIndex, primCount);
        }
        return hr;
    };
    const HRESULT hr = draw();
    if (g_layer == 0 && SUCCEEDED(hr) && EnsureNameDepth(dev))
        DrawNameDepth(dev, viewport, scissor, draw);
    g_capturingText = false;
    dev->lpVtbl->SetRenderState(dev, D3DRS_COLORWRITEENABLE, oldWrite);
    if (oldZWrite && !oldDepth)
        dev->lpVtbl->SetRenderState(dev, D3DRS_ZWRITEENABLE, oldZWrite);

    dev->lpVtbl->SetRenderState(dev, D3DRS_SEPARATEALPHABLENDENABLE, oldSep);
    dev->lpVtbl->SetRenderState(dev, D3DRS_SRCBLENDALPHA, oldSrcA);
    dev->lpVtbl->SetRenderState(dev, D3DRS_DESTBLENDALPHA, oldDstA);
    dev->lpVtbl->SetRenderState(dev, D3DRS_BLENDOPALPHA, oldOpA);
    putBack();

    if (SUCCEEDED(hr))
    {
        g_layers[g_layer].used = true;
        return true;
    }
    return false;
}

void TextProtectionComposite(IDirect3DDevice9* dev)
{
    if (!dev || (!g_layers[0].used && !g_layers[1].used) || g_textW == 0 || g_textH == 0)
        return;

    struct QuadVert
    {
        float x, y, z, rhw;
        float u, v;
    };
    const float w = static_cast<float>(g_textW);
    const float h = static_cast<float>(g_textH);
    const QuadVert quad[4] = {
        { -0.5f,     -0.5f,     0.0f, 1.0f, 0.0f, 0.0f },
        { w - 0.5f,  -0.5f,     0.0f, 1.0f, 1.0f, 0.0f },
        { -0.5f,     h - 0.5f,  0.0f, 1.0f, 0.0f, 1.0f },
        { w - 0.5f,  h - 0.5f,  0.0f, 1.0f, 1.0f, 1.0f },
    };

    auto* sb = g_compositeState;
    if (!sb || FAILED(sb->lpVtbl->Capture(sb)))
        return;

    dev->lpVtbl->SetPixelShader(dev, nullptr);
    dev->lpVtbl->SetVertexShader(dev, nullptr);
    dev->lpVtbl->SetFVF(dev, D3DFVF_XYZRHW | D3DFVF_TEX1);
    dev->lpVtbl->SetRenderState(dev, D3DRS_ZENABLE, FALSE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_ZWRITEENABLE, FALSE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_LIGHTING, FALSE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_FOGENABLE, FALSE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_ALPHATESTENABLE, FALSE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_CULLMODE, D3DCULL_NONE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_SCISSORTESTENABLE, FALSE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_STENCILENABLE, FALSE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_ALPHABLENDENABLE, TRUE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_BLENDOP, D3DBLENDOP_ADD);
    dev->lpVtbl->SetRenderState(dev, D3DRS_SRCBLEND, D3DBLEND_ONE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->lpVtbl->SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    dev->lpVtbl->SetTextureStageState(dev, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    dev->lpVtbl->SetTextureStageState(dev, 0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    dev->lpVtbl->SetTextureStageState(dev, 0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    dev->lpVtbl->SetTextureStageState(dev, 1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    dev->lpVtbl->SetTextureStageState(dev, 1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    dev->lpVtbl->SetSamplerState(dev, 0, D3DSAMP_SRGBTEXTURE, FALSE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_SRGBWRITEENABLE, FALSE);
    dev->lpVtbl->SetSamplerState(dev, 0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    dev->lpVtbl->SetSamplerState(dev, 0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);

    // Names beyond the water first: the nearer ones go over them.
    IDirect3DTexture9* world = DepthWorldTexture();
    D3DSURFACE_DESC wd = {};
    const bool dim = g_layers[0].used && g_layer == 1 && world && g_nameDepthCleared &&
        SUCCEEDED(world->lpVtbl->GetLevelDesc(world, 0, &wd)) && wd.Width == g_textW && wd.Height == g_textH &&
        DimShader(dev);
    for (int i = 0; i < 2; ++i)
    {
        if (!g_layers[i].used)
            continue;
        dev->lpVtbl->SetTexture(dev, 0, reinterpret_cast<IDirect3DBaseTexture9*>(g_layers[i].tex));
        dev->lpVtbl->SetPixelShader(dev, i == 0 && dim ? g_dimPs : nullptr);
        if (i == 0 && dim)
        {
            IDirect3DTexture9* depth[2] = { world, g_nameDepthTex };
            for (DWORD s = 1; s < 3; ++s)
            {
                dev->lpVtbl->SetTexture(dev, s, reinterpret_cast<IDirect3DBaseTexture9*>(depth[s - 1]));
                dev->lpVtbl->SetSamplerState(dev, s, D3DSAMP_MINFILTER, D3DTEXF_POINT);
                dev->lpVtbl->SetSamplerState(dev, s, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
                dev->lpVtbl->SetSamplerState(dev, s, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
                dev->lpVtbl->SetSamplerState(dev, s, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
                dev->lpVtbl->SetSamplerState(dev, s, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
                dev->lpVtbl->SetSamplerState(dev, s, D3DSAMP_SRGBTEXTURE, FALSE);
                dev->lpVtbl->SetTextureStageState(dev, s, D3DTSS_TEXCOORDINDEX, s);
                dev->lpVtbl->SetTextureStageState(dev, s, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
            }
        }
        if (g_hooks.drawPrimUP)
            g_hooks.drawPrimUP(dev, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(QuadVert));
        else
            dev->lpVtbl->DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(QuadVert));
    }

    sb->lpVtbl->Apply(sb);
    g_layers[0].used = g_layers[1].used = false;
}
