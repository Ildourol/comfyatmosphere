// Volumetric clouds ([clouds] style 2): marched into a map of the sky a part a frame, and drawn from it. See cloudvolume.cpp.
#pragma once

#include <d3d9.h>

struct CloudCoverNow;
struct CloudVolumeLook
{
    float sun[3];                 // to the sun or the moon
    float lit[3], shade[3], fog[3];
    float opacity, horizon, haze, rain;   // haze: the yards at which they fade into the horizon
    float thickness;              // yards
    float puffiness, detail, density, glow, shading, soft, storm, bands;   // 1: as made; puffiness and soft 0..1
    bool  cel, fine;              // fine: the map in its full size
    float at[2];                  // the camera less the wind's way, yards (reduced to the noise's periods is not needed)
};
// Inside the clouds' own saved state, at the sky; w x h is the target. False: nothing drawn.
bool CloudVolumeDraw(IDirect3DDevice9* dev, IDirect3DVertexShader9* vs, const D3DMATRIX& inv, const CloudCoverNow& cover,
                     const CloudVolumeLook& look, UINT w, UINT h, float quadZ);
void CloudVolumeForget();         // the next draw makes the whole map at once
void CloudVolumeReset();          // before Reset
void CloudVolumeDetach();         // on DLL detach/unload: stop and join the noise worker, free buffers, and Reset
void CloudVolumeShaderList();
void CloudVolumeStatus(char* out, int size);
