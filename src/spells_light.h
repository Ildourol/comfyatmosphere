#pragma once
#include <d3d9.h>
struct LampLight;
bool SpellLightActive();
bool SpellsWantsDraws();
void SpellsFrame();
void SpellsNoteDrawSighting(const float absPos[3], const float colour[3], float size);
void SpellsWorldEnded();
int  SpellsGather(const float cam[3], const D3DMATRIX& viewProj, LampLight* out, int max,
                  const LampLight* staticLamps = nullptr, int staticCount = 0);
void SpellsReset();
void SpellsProbe();
