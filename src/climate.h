// The climate where you stand: warmth, moisture, and the wind as the land bends it. See climate.cpp.
#pragma once

struct ZoneLook;

void ClimateFrame(float dt, const ZoneLook& zone, bool snap);   // once a frame, from ZonesFrameEnd, before the wind
void ClimateLeaveWorld();
float ClimateFog();        // times the fog's density; 1 with the climate off
float ClimateHaze();       // times the far haze
float ClimateCloud();      // times the clouds' cover: only what differs from the zone's usual weather
float ClimateWetness();    // 0 dry .. 1 soaked: fills in a minute and a half of rain, dries in four
// The shared wind bent by the coast and the relief: dir (unit, where it blows to) and strength are changed in place.
void ClimateWind(float dt, float dir[2], float& strength);
void ClimateStatus(char* out, int size);   // a line for the log's probe
