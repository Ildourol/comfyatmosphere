// The sea's waves as a texture that loops in time, and the ripples that bodies make, worked out as waves. See waterfield.cpp.
#pragma once

struct IDirect3DDevice9;
struct IDirect3DVolumeTexture9;
struct IDirect3DTexture9;

// One push on the water for the next step: a body's footprint held in it, moved from `from` to `to` (world, yards), or a
// splash (held false) added once.
struct RippleStamp
{
    float from[2] = {}, to[2] = {};
    float radius = 0.5f;   // yards
    float level  = 0.0f;   // how high the footprint holds the water, or how much the splash adds
    float foam   = 0.0f;   // 0..1, the churned water it leaves
    bool  held   = true;
};

// The waves' texture, made once on a thread; null until it is ready.
IDirect3DVolumeTexture9* WaterWaveTexture(IDirect3DDevice9* dev);
// How many steps of the ripples are due now (0 most frames). Then WaterRippleStep once for each, inside our own pass.
int  WaterRipplesDue(double now);
void WaterRippleStep(IDirect3DDevice9* dev, const float cam[3], const RippleStamp* stamps, int count);
IDirect3DTexture9* WaterRippleTexture();   // null while the water is at rest
// c105 to c111 for the water's shader: the waves' and the ripples' places. scale: Wave Size.
void WaterFieldConstants(const float cam[3], double now, float scale, float out[7 * 4]);
void WaterFieldReset();        // before a device reset
void WaterFieldDetach();       // before hot reload / DLL unload: stops and joins wave-gen thread, releases resources
void WaterFieldShaderList();
