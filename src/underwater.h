// The view from under the water. See underwater.cpp.
#pragma once

#include <d3d9.h>

bool UnderwaterActive();                      // the eye is in water and the look is on: the world's depth is needed
bool UnderwaterDraw(IDirect3DDevice9* dev);   // before the UI, after the fog and the lamps; true if drawn
void UnderwaterReset();                       // before Reset
void UnderwaterProbe();                       // log the next draw
void UnderwaterShaderList();
