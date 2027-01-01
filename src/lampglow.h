// The fog glowing around lamps, lanterns and torches. See lampglow.cpp.
#pragma once

#include <d3d9.h>

bool LampGlowActive();                     // should the pass draw this frame (the lamps, or the night's darkness)?
bool LampGlowWantsLights();                // should the lights be tracked: the lamps are on
bool LampGlowDraw(IDirect3DDevice9* dev);  // before the UI, after the volumetric light; true if drawn
bool LampGlowDrewNight();                  // true if Night Darkness was drawn by the last LampGlowDraw
struct LampLight;
int  LampGlowLights(const LampLight*& lights, float cam[3]);
void LampGlowReset();                      // before Reset
void LampGlowProbe();                      // log the next draw

// The fog the world was drawn with, as sent to the device (comfyatmos.cpp): false before the client set one.
bool WorldFog(float& start, float& end);
