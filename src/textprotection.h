// Global world-space text protection (textprotection.cpp).
// Isolates world-space floating text (NPC/player names, titles, guild tags, chat bubbles)
// into offscreen render targets sharing the world depth buffer (or a single-sample resolved
// copy when MSAA is active), then composites them after all atmospheric and post-processing
// passes (GameGlow, SunShadows, Volume, LampGlow, Rays, Beacon, Grade, AA) and right before
// 2D UI. Names drawn before the frame's water (layer 0) retain their depth so underwater
// letters keep their hue and darken naturally instead of being washed out by water shading.
#pragma once

#include <d3d9.h>
#include <cstdint>

struct TextProtectionHooks
{
    HRESULT (STDMETHODCALLTYPE* drawPrim)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT);
    HRESULT (STDMETHODCALLTYPE* drawIdxPrim)(IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
    HRESULT (STDMETHODCALLTYPE* drawPrimUP)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, const void*, UINT);
    HRESULT (STDMETHODCALLTYPE* drawIdxPrimUP)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT, UINT, const void*, D3DFORMAT, const void*, UINT);
};

void TextProtectionAttach(const TextProtectionHooks& hooks);
void TextProtectionBeginFrame(IDirect3DDevice9* dev);
void TextProtectionWaterBegan();                        // the frame's water is about to be drawn: names come in two layers from here on
void TextProtectionForget(IDirect3DPixelShader9* ps);   // a shader has just been made at this address (drop cached classification)
void TextProtectionReset();

// Returns true if the current draw call is a world-space text draw and was redirected
// into the text protection buffer; caller should skip forwarding to the world RT.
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
                                  D3DFORMAT indexFormat);

// Composites the captured world-space text onto the current render target (backbuffer)
// after all post-processing passes have finished.
void TextProtectionComposite(IDirect3DDevice9* dev);
