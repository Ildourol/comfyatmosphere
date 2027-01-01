// The land under the weather: the clouds' shade on it, the haze over what is far, and wet ground after rain. See land.cpp.
#pragma once

#include <d3d9.h>

bool LandActive();                      // it draws this frame: the world's depth is needed
bool LandDraw(IDirect3DDevice9* dev);   // before the UI, after the sun shadows and before the fog; true if drawn
void LandReset();                       // before Reset
void LandProbe();                       // log the next draw
