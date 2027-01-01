// Trees and bushes: they sway with the wind, and their leaves are painted finer. See foliage.cpp.
#pragma once

#include <cstdint>
#include <d3d9.h>
#include <vector>

void FoliageConstants(UINT reg, const float* data, UINT count);   // the client's vertex constants, each upload
// Round a model draw in the world. Begin puts our shader and texture in; true: End must follow the draw.
using FoliageSetVS = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, IDirect3DVertexShader9*);
using FoliageSetConst = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, UINT, const float*, UINT);
bool FoliageBegin(IDirect3DDevice9* dev, IDirect3DVertexShader9* vs, INT base, UINT start, UINT prims, FoliageSetVS setVS,
                  FoliageSetConst setConst);
void FoliageEnd(IDirect3DDevice9* dev, IDirect3DVertexShader9* vs, FoliageSetVS setVS, FoliageSetConst setConst);
void FoliageFrameEnd(IDirect3DDevice9* dev);      // at Present: the wind's clock, and at most one finished texture made
void FoliageForgetShader(IDirect3DVertexShader9* vs);   // a shader has just been made at this address
void FoliageReset();                              // before Reset or a new device
void FoliageDetach();                             // stop and join the leaf-painting worker before unload/HotDetach
void FoliageProbe();                              // the probe's lines
// The client's shader code with the sway spliced in before its position goes out; empty when it has no such place.
// (A pure function, for build-testing.)
// regs: the nine constants it reads for it.
bool FoliageSplice(const DWORD* code, size_t words, std::vector<DWORD>& out, uint8_t regs[9]);
