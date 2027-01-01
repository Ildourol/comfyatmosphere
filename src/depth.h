// A readable depth buffer (INTZ) swapped in for the client's. See depth.cpp.
#pragma once

#include <d3d9.h>

bool               DepthOwnsMSAA(IDirect3DSurface9* surface);
void               DepthBeginScene(IDirect3DDevice9* dev);                // swap in at the start of a frame
IDirect3DSurface9* DepthSubstitute(IDirect3DDevice9* dev, IDirect3DSurface9* clientSurface);  // for SetDepthStencilSurface
// Resolve a multisampled depth surface into a same-size single-sample INTZ texture.
HRESULT            DepthResolveMSAA(IDirect3DDevice9* dev, IDirect3DSurface9* source,
                                    IDirect3DTexture9* texture, IDirect3DSurface9* target);
void               DepthWorldEnded(IDirect3DDevice9* dev, bool resolve);  // remember which one holds the world;
                                                                          // resolve = resolve a multisampled one now
IDirect3DTexture9* DepthSurfaceTexture(IDirect3DSurface9* surface);       // borrowed, single-sample only
IDirect3DTexture9* DepthWorldTexture();                                   // the world's depth, readable; or null
IDirect3DSurface9* DepthWorldSurface();                                   // the world's depth surface (AddRef'd); or null
// A single-sample depth surface holding the bound depth as it stands: the bound one itself, or for a multisampled one
// its texture, resolved now. Borrowed; null when the depth is not ours or the resolve failed.
IDirect3DSurface9* DepthSingleSample(IDirect3DDevice9* dev);
// A stealthed unit's scratch depth (2026-10-04): bind a scratch the size of the world's depth instead of it,
// first copying the world's depth into it when copy is set. False: none could be made, nothing is bound.
bool               DepthScratchBegin(IDirect3DDevice9* dev, bool copy);
void               DepthScratchEnd(IDirect3DDevice9* dev);                // the world's depth bound again
void               DepthReset(IDirect3DDevice9* dev);                     // before Reset
void               DepthDetach(IDirect3DDevice9* dev);                    // the hot reload: the client's own bound again
void               DepthProbe();                                          // log the next frame's state
