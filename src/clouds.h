// Our clouds: soft layers in the sky (ComfyAtmosphere cumulus + shaped clouds, and WoW-Clouds BotW 3-tone procedural layers). See clouds.cpp.
#pragma once

#include <d3d9.h>
#include <cstddef>

bool CloudsDraw(IDirect3DDevice9* dev, bool atSky = true);  // in the sky (atSky=true), or end-of-world depth-tested fallback (atSky=false)
void CloudsLeaveWorld();
void CloudsFrameEnd();                                      // once per frame at Present: weather, zone presets, and animation time
void CloudsReset();                                         // before Reset / device change: drop D3DPOOL_DEFAULT and device objects
void CloudsDetach();                                        // hot reload / unload: cancel and join the noise worker, then CloudsReset()
void CloudsStatusText(char* out, std::size_t capacity);
void CloudsProbe();                                         // log the next draw

// Sky-phase hooks for WoW-Clouds color sampling (called from comfyatmos.cpp).
bool CloudsWantSkyGradientSample();
void CloudsNoteSkyGradient(const float rgb[3]);
bool CloudsWantCloudColorSample(int& colorSource);
void CloudsNoteCloudColor(const float rgb[3]);
