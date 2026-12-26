// Global world-space text protection (textprotection.h).
#define CINTERFACE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <d3d9.h>
#include "common.h"
#include "textprotection.h"
#include "config.h"
#include <array>
#include <cstdint>

namespace
{
    TextProtectionHooks g_hooks = {};
    IDirect3DTexture9* g_textTex = nullptr;
    IDirect3DSurface9* g_textRT = nullptr;
    IDirect3DStateBlock9* g_compositeState = nullptr;
    UINT g_textW = 0;
    UINT g_textH = 0;
    bool g_clearedThisFrame = false;
    bool g_hasCapturedText = false;
    bool g_capturingText = false;
    bool g_msaaChecked = false;
    bool g_msaaActive = false;
    bool g_loggedMsaa = false;
    uint64_t g_frameIndex = 0;

    constexpr uint64_t kNegativeRecheckFrames = 120;

    struct AtlasCheck
    {
        IDirect3DBaseTexture9* texture = nullptr;
        uint64_t recheckFrame = 0;   // used for non-glyph cooldown cache
    };
    std::array<AtlasCheck, 16> g_atlasChecks{};
    std::array<AtlasCheck, 32> g_nonGlyphChecks{};
    unsigned g_nextAtlas = 0;
    unsigned g_nextNonGlyph = 0;

    void UpdateMsaaStatus(IDirect3DDevice9* dev)
    {
        g_msaaChecked = false;
        g_msaaActive = false;
        if (!dev)
            return;
        IDirect3DSurface9* backBuffer = nullptr;
        if (SUCCEEDED(dev->lpVtbl->GetBackBuffer(dev, 0, 0, D3DBACKBUFFER_TYPE_MONO, &backBuffer)) && backBuffer)
        {
            D3DSURFACE_DESC desc = {};
            if (SUCCEEDED(backBuffer->lpVtbl->GetDesc(backBuffer, &desc)))
            {
                g_msaaChecked = true;
                g_msaaActive = (desc.MultiSampleType != D3DMULTISAMPLE_NONE);
            }
            backBuffer->lpVtbl->Release(backBuffer);
        }
        if (g_msaaActive && !g_loggedMsaa)
        {
            g_loggedMsaa = true;
            Log("textprotection: MSAA is active; world-space text protection disabled (requires non-MSAA back buffer)");
        }
    }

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
        if (FAILED(texture->lpVtbl->LockRect(texture, 0, &lock, nullptr, D3DLOCK_READONLY | D3DLOCK_DONOTWAIT)))
            return false;
        unsigned white = 0, covered = 0, strokeRows = 0;
        bool monochrome = true;
        for (UINT y = 0; y < desc.Height && monochrome; ++y)
        {
            const auto* row = reinterpret_cast<const uint16_t*>(static_cast<const char*>(lock.pBits) + y * lock.Pitch);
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

    bool EnsureTextTarget(IDirect3DDevice9* dev, const D3DSURFACE_DESC& desc)
    {
        if (desc.Width == 0 || desc.Height == 0)
            return false;

        if (g_textTex && (g_textW != desc.Width || g_textH != desc.Height))
        {
            g_textRT->lpVtbl->Release(g_textRT);
            g_textTex->lpVtbl->Release(g_textTex);
            g_textRT = nullptr;
            g_textTex = nullptr;
            g_clearedThisFrame = false;
            g_hasCapturedText = false;
        }

        if (!g_textTex)
        {
            if (FAILED(dev->lpVtbl->CreateTexture(dev, desc.Width, desc.Height, 1,
                                                  D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                                                  D3DPOOL_DEFAULT, &g_textTex, nullptr)))
            {
                g_textTex = nullptr;
                return false;
            }
            if (FAILED(g_textTex->lpVtbl->GetSurfaceLevel(g_textTex, 0, &g_textRT)))
            {
                g_textTex->lpVtbl->Release(g_textTex);
                g_textTex = nullptr;
                g_textRT = nullptr;
                return false;
            }
            g_textW = desc.Width;
            g_textH = desc.Height;
        }
        if (!g_compositeState && FAILED(dev->lpVtbl->CreateStateBlock(dev, D3DSBT_ALL, &g_compositeState)))
            return false;
        return g_textRT && g_compositeState;
    }

    bool IsWorldSpaceTextState(IDirect3DDevice9* dev)
    {
        IDirect3DPixelShader9* ps = nullptr;
        IDirect3DVertexShader9* vs = nullptr;
        dev->lpVtbl->GetPixelShader(dev, &ps);
        dev->lpVtbl->GetVertexShader(dev, &vs);
        const bool fixedFunc = (ps == nullptr && vs == nullptr);
        if (ps) ps->lpVtbl->Release(ps);
        if (vs) vs->lpVtbl->Release(vs);
        if (!fixedFunc)
            return false;

        DWORD zEnable = 0, zWrite = 0, alphaBlend = 0, srcBlend = 0, dstBlend = 0, lighting = 0, fog = 0, blendOp = 0;
        dev->lpVtbl->GetRenderState(dev, D3DRS_ZENABLE, &zEnable);
        dev->lpVtbl->GetRenderState(dev, D3DRS_ZWRITEENABLE, &zWrite);
        dev->lpVtbl->GetRenderState(dev, D3DRS_ALPHABLENDENABLE, &alphaBlend);
        dev->lpVtbl->GetRenderState(dev, D3DRS_SRCBLEND, &srcBlend);
        dev->lpVtbl->GetRenderState(dev, D3DRS_DESTBLEND, &dstBlend);
        dev->lpVtbl->GetRenderState(dev, D3DRS_LIGHTING, &lighting);
        dev->lpVtbl->GetRenderState(dev, D3DRS_FOGENABLE, &fog);

        if (!zEnable || zWrite)
            return false;
        if (FAILED(dev->lpVtbl->GetRenderState(dev, D3DRS_BLENDOP, &blendOp)) || blendOp != D3DBLENDOP_ADD)
            return false;
        if (!alphaBlend || srcBlend != D3DBLEND_SRCALPHA || dstBlend != D3DBLEND_INVSRCALPHA)
            return false;
        if (lighting || fog)
            return false;

        IDirect3DBaseTexture9* tex = nullptr;
        dev->lpVtbl->GetTexture(dev, 0, &tex);
        const bool glyphAtlas = LooksLikeGlyphAtlas(tex);
        if (tex) tex->lpVtbl->Release(tex);
        return glyphAtlas;
    }
}

void TextProtectionAttach(const TextProtectionHooks& hooks)
{
    g_hooks = hooks;
}

void TextProtectionBeginFrame(IDirect3DDevice9* dev)
{
    ++g_frameIndex;
    g_clearedThisFrame = false;
    g_hasCapturedText = false;
    UpdateMsaaStatus(dev);
}

void TextProtectionReset()
{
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
    g_msaaChecked = false;
    g_msaaActive = false;
    g_loggedMsaa = false;
    if (g_compositeState)
    {
        g_compositeState->lpVtbl->Release(g_compositeState);
        g_compositeState = nullptr;
    }
    if (g_textRT)
    {
        g_textRT->lpVtbl->Release(g_textRT);
        g_textRT = nullptr;
    }
    if (g_textTex)
    {
        g_textTex->lpVtbl->Release(g_textTex);
        g_textTex = nullptr;
    }
    g_textW = 0;
    g_textH = 0;
    g_clearedThisFrame = false;
    g_hasCapturedText = false;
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
    if (!g_msaaChecked)
        UpdateMsaaStatus(dev);
    if (g_msaaActive)
        return false;
    if (!IsWorldSpaceTextState(dev))
        return false;
    IDirect3DSurface9* oldRT = nullptr;
    if (FAILED(dev->lpVtbl->GetRenderTarget(dev, 0, &oldRT)) || !oldRT)
        return false;

    IDirect3DSurface9* backBuffer = nullptr;
    D3DSURFACE_DESC desc = {};
    D3DVIEWPORT9 viewport = {};
    const bool ready = SUCCEEDED(dev->lpVtbl->GetBackBuffer(dev, 0, 0, D3DBACKBUFFER_TYPE_MONO, &backBuffer)) &&
        backBuffer == oldRT && SUCCEEDED(oldRT->lpVtbl->GetDesc(oldRT, &desc)) &&
        desc.MultiSampleType == D3DMULTISAMPLE_NONE && SUCCEEDED(dev->lpVtbl->GetViewport(dev, &viewport));
    if (backBuffer)
        backBuffer->lpVtbl->Release(backBuffer);
    if (!ready || !EnsureTextTarget(dev, desc) || FAILED(dev->lpVtbl->SetRenderTarget(dev, 0, g_textRT)))
    {
        oldRT->lpVtbl->Release(oldRT);
        return false;
    }

    if ((!g_clearedThisFrame && FAILED(dev->lpVtbl->Clear(dev, 0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0))) ||
        FAILED(dev->lpVtbl->SetViewport(dev, &viewport)))
    {
        dev->lpVtbl->SetRenderTarget(dev, 0, oldRT);
        dev->lpVtbl->SetViewport(dev, &viewport);
        oldRT->lpVtbl->Release(oldRT);
        return false;
    }
    g_clearedThisFrame = true;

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
    g_capturingText = true;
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
    g_capturingText = false;
    dev->lpVtbl->SetRenderState(dev, D3DRS_COLORWRITEENABLE, oldWrite);

    dev->lpVtbl->SetRenderState(dev, D3DRS_SEPARATEALPHABLENDENABLE, oldSep);
    dev->lpVtbl->SetRenderState(dev, D3DRS_SRCBLENDALPHA, oldSrcA);
    dev->lpVtbl->SetRenderState(dev, D3DRS_DESTBLENDALPHA, oldDstA);
    dev->lpVtbl->SetRenderState(dev, D3DRS_BLENDOPALPHA, oldOpA);
    dev->lpVtbl->SetRenderTarget(dev, 0, oldRT);
    dev->lpVtbl->SetViewport(dev, &viewport);
    oldRT->lpVtbl->Release(oldRT);

    if (SUCCEEDED(hr))
    {
        g_hasCapturedText = true;
        return true;
    }
    return false;
}

void TextProtectionComposite(IDirect3DDevice9* dev)
{
    if (!dev || !g_hasCapturedText || !g_textTex || g_textW == 0 || g_textH == 0)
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
    dev->lpVtbl->SetTexture(dev, 0, reinterpret_cast<IDirect3DBaseTexture9*>(g_textTex));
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

    if (g_hooks.drawPrimUP)
        g_hooks.drawPrimUP(dev, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(QuadVert));
    else
        dev->lpVtbl->DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(QuadVert));

    sb->lpVtbl->Apply(sb);
    g_hasCapturedText = false;
}
