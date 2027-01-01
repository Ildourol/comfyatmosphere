// The volumetric fog on spells and particles at their own distance. See airfog.cpp.
#pragma once

#include <d3d9.h>

// True when airfog is enabled (master + fog.spells) and not underwater.
// Intended as a mutually-exclusive alternative to spellabove.cpp (comfySpellFog vs comfyNightKeepSpells).
bool AirFogActive();
// A draw about to be made in the world. Begin: true when it is an additive or blended draw that writes no depth and the fog
// is there to be put right; make the draw, then End puts the client's state back.
bool AirFogBegin(IDirect3DDevice9* dev, bool vertexShader);
void AirFogEnd(IDirect3DDevice9* dev);
void AirFogReset();       // before Reset
void AirFogFrameEnd();    // at Present
void AirFogProbe();       // log the frame's count
void AirFogShaderList();
