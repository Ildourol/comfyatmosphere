// Daylight through doorways and windows into the rooms of buildings. See daylight.cpp.
#pragma once

#include <d3d9.h>

bool DaylightActive();                      // it may draw this frame: the world's depth is needed
bool DaylightDraw(IDirect3DDevice9* dev);   // before the UI, after the land pass and before the fog; true if drawn
void DaylightReset();                       // before Reset
void DaylightProbe();                       // log the next draw
void DaylightShaderList();
