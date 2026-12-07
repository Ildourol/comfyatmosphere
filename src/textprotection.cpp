// Global world-space text protection (textprotection.h).
#define CINTERFACE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <d3d9.h>
#include "textprotection.h"

namespace
{
    TextProtectionHooks g_hooks = {};
    IDirect3DTexture9* g_textTex = nullptr;
    IDirect3DSurface9* g_textRT = nullptr;
    UINT g_textW = 0;
    UINT g_textH = 0;
    bool g_clearedThisFrame = false;
    bool g_hasCapturedText = false;
    bool g_capturingText = false;

    bool EnsureTextTarget(IDirect3DDevice9* dev)
    {
        IDirect3DSurface9* bb = nullptr;
        if (FAILED(dev->lpVtbl->GetBackBuffer(dev, 0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) || !bb)
            return false;

        D3DSURFACE_DESC desc = {};
        bb->lpVtbl->GetDesc(bb, &desc);
        bb->lpVtbl->Release(bb);

        if (desc.Width == 0 || desc.Height == 0)
            return false;

        if (g_textTex && (g_textW != desc.Width || g_textH != desc.Height))
            TextProtectionReset();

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
        return g_textRT != nullptr;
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

        DWORD zEnable = 0, zWrite = 0, alphaBlend = 0, srcBlend = 0, dstBlend = 0, lighting = 0, fog = 0;
        dev->lpVtbl->GetRenderState(dev, D3DRS_ZENABLE, &zEnable);
        dev->lpVtbl->GetRenderState(dev, D3DRS_ZWRITEENABLE, &zWrite);
        dev->lpVtbl->GetRenderState(dev, D3DRS_ALPHABLENDENABLE, &alphaBlend);
        dev->lpVtbl->GetRenderState(dev, D3DRS_SRCBLEND, &srcBlend);
        dev->lpVtbl->GetRenderState(dev, D3DRS_DESTBLEND, &dstBlend);
        dev->lpVtbl->GetRenderState(dev, D3DRS_LIGHTING, &lighting);
        dev->lpVtbl->GetRenderState(dev, D3DRS_FOGENABLE, &fog);

        if (!zEnable || zWrite)
            return false;
        if (!alphaBlend || srcBlend != D3DBLEND_SRCALPHA || dstBlend != D3DBLEND_INVSRCALPHA)
            return false;
        if (lighting || fog)
            return false;

        IDirect3DBaseTexture9* tex = nullptr;
        dev->lpVtbl->GetTexture(dev, 0, &tex);
        const bool hasTex = (tex != nullptr);
        if (tex) tex->lpVtbl->Release(tex);
        return hasTex;
    }
}

void TextProtectionAttach(const TextProtectionHooks& hooks)
{
    g_hooks = hooks;
}

void TextProtectionBeginFrame(IDirect3DDevice9* /*dev*/)
{
    g_clearedThisFrame = false;
    g_hasCapturedText = false;
}

void TextProtectionReset()
{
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
    if (g_capturingText || !dev || !inWorld || primCount == 0)
        return false;
    if (prim != D3DPT_TRIANGLELIST && prim != D3DPT_TRIANGLESTRIP)
        return false;
    if (!IsWorldSpaceTextState(dev))
        return false;
    if (!EnsureTextTarget(dev))
        return false;

    IDirect3DSurface9* oldRT = nullptr;
    if (FAILED(dev->lpVtbl->GetRenderTarget(dev, 0, &oldRT)) || !oldRT)
        return false;

    if (FAILED(dev->lpVtbl->SetRenderTarget(dev, 0, g_textRT)))
    {
        oldRT->lpVtbl->Release(oldRT);
        return false;
    }

    if (!g_clearedThisFrame)
    {
        dev->lpVtbl->Clear(dev, 0, nullptr, D3DCLEAR_TARGET, 0x00000000, 1.0f, 0);
        g_clearedThisFrame = true;
    }

    DWORD oldSep = 0, oldSrcA = 0, oldDstA = 0;
    dev->lpVtbl->GetRenderState(dev, D3DRS_SEPARATEALPHABLENDENABLE, &oldSep);
    dev->lpVtbl->GetRenderState(dev, D3DRS_SRCBLENDALPHA, &oldSrcA);
    dev->lpVtbl->GetRenderState(dev, D3DRS_DESTBLENDALPHA, &oldDstA);

    dev->lpVtbl->SetRenderState(dev, D3DRS_SEPARATEALPHABLENDENABLE, TRUE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_SRCBLENDALPHA, D3DBLEND_ONE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_DESTBLENDALPHA, D3DBLEND_INVSRCALPHA);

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

    dev->lpVtbl->SetRenderState(dev, D3DRS_SEPARATEALPHABLENDENABLE, oldSep);
    dev->lpVtbl->SetRenderState(dev, D3DRS_SRCBLENDALPHA, oldSrcA);
    dev->lpVtbl->SetRenderState(dev, D3DRS_DESTBLENDALPHA, oldDstA);
    dev->lpVtbl->SetRenderTarget(dev, 0, oldRT);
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

    IDirect3DStateBlock9* sb = nullptr;
    if (SUCCEEDED(dev->lpVtbl->CreateStateBlock(dev, D3DSBT_ALL, &sb)) && sb)
        sb->lpVtbl->Capture(sb);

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
    dev->lpVtbl->SetRenderState(dev, D3DRS_ALPHABLENDENABLE, TRUE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_SRCBLEND, D3DBLEND_ONE);
    dev->lpVtbl->SetRenderState(dev, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->lpVtbl->SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    dev->lpVtbl->SetTextureStageState(dev, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    dev->lpVtbl->SetTextureStageState(dev, 0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    dev->lpVtbl->SetTextureStageState(dev, 0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    dev->lpVtbl->SetSamplerState(dev, 0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    dev->lpVtbl->SetSamplerState(dev, 0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);

    if (g_hooks.drawPrimUP)
        g_hooks.drawPrimUP(dev, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(QuadVert));
    else
        dev->lpVtbl->DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(QuadVert));

    if (sb)
    {
        sb->lpVtbl->Apply(sb);
        sb->lpVtbl->Release(sb);
    }
    g_hasCapturedText = false;
}
