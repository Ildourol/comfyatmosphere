// The client takes the camera to be under water when the eye is, not when a corner of the near plane is. See eyewater.cpp.
// Ported from paokkerkir/comfyatmosphere-redux@287e180 (GPL-3.0).
#pragma once

void EyeWaterFrameEnd();   // at Present: the patch goes in while our water is on, and out while it is not
void EyeWaterDetach();     // the hot reload: the patch taken out
