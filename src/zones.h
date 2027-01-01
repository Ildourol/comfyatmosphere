// The place you are in: its water, its waves, its clouds, and one wind for all of it. See zones.cpp.
#pragma once

#include <string>

struct ZoneOverride;

// A zone's look. Colours are 0xRRGGBB, or -1: none, the water keeps the sky's colour.
struct ZoneLook
{
    int         id = 0;
    std::string name;
    int         deep = -1, tint = -1, absorb = -1;
    float       clarity = 1.0f, waves = 1.0f;
    float       cloudCover = 1.0f, cloudThickness = 1.0f;
    float       cloudDetail = 1.0f, cloudPuff = 0.0f;   // from the table only
    float       cloudBrightness = 1.0f, cloudSpeed = 1.0f, cloudWeather = 1.0f;
    float       cloudSkyTint = -1.0f;                    // below 0: Sky Tint, the slider
    float       warmth = 0.5f, humidity = 0.5f, fog = 1.0f, haze = 1.0f;   // climate.cpp
    int         gradeDay = -1, gradeNight = -1;          // the world's tint, 0x80 a channel changes nothing
    float       saturation = 1.0f;
    float       wind = 1.0f;                             // times Wind Strength
    std::string preset;                                  // the INI's [Preset:...] it takes part in, or empty
};

void ZonesFrameEnd();      // once a frame at Present, in the world, after the weather
void ZonesLeaveWorld();    // the next frame starts at its zone's values, without a fade
int  ZoneCurrent();        // the zone the values are for, 0 before one is known
ZoneLook ZoneLookOf(int id, bool withIni);   // the table and [Preset:...], and with the INI's [Zone:id] on top

// The water. Each leaves its input as it is with zone water off, or in a zone without values of its own.
void  ZoneWaterColour(float deep[3], float absorb[3]);   // absorb: a yard, before Water Clarity divides it
float ZoneClarity();       // times Water Clarity
float ZoneWaveHeight();    // [water] waveHeight for this place and wind
float ZoneChop();          // [water] waves
float ZoneWhitecaps();     // [water] whitecaps

// The clouds.
bool  ZoneCloudsOn();      // this zone has a cloud profile and the option is on, or its fade is still running
float ZoneCloudCover(float cover);
float ZoneCloudOpacity(float opacity);
float ZoneCloudSoftness(float softness);
float ZoneCloudPuffiness(float puffiness);


// The colours over the world (grade.cpp): the tint a channel is multiplied by, and the saturation; false: none.
bool  ZoneGradeNow(float night, float tint[3], float& saturation);

// The wind. dir points where it blows to, x north and y west; strength 1 is a breeze.
bool  WindLive(float dir[2], float& strength);
void  WindCloudDrift(double drift[2]);   // yards the wind has carried the clouds past [clouds] windDeg and windSpeed
