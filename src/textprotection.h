// Global world-space text protection (textprotection.cpp).
// Isolates world-space floating text (NPC/player names, titles, guild tags, chat bubbles)
// into an offscreen render target sharing the world depth buffer, then composites it
// after all atmospheric and post-processing passes (GameGlow, SunShadows, Volume,
// LampGlow, Rays, Beacon, Grade, AA) and right before 2D UI.
#pragma once

#include <d3d9.h>
#include <cstdint>

void TextProtectionBeginFrame(IDirect3DDevice9* dev);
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
