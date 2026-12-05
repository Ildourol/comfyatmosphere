// The server's weather, read from its packet as it arrives (SMSG_WEATHER). See weather.cpp.
#pragma once

void WeatherFrameEnd();                         // at Present: the packet handler's patch goes in, once
void WeatherDetach();                           // the hot reload: the patch taken out (at Present)
bool WeatherServer(int& type, float& grade);    // the last weather the server sent; false before the first
// Unified weather update (slots, pulse, sky-color fallback, server packet) called once per frame.
void WeatherUpdate(double now, bool haveSkyLum, float skyLum);
// Active weather type (0=clear, 1=rain, 2=snow, 3=sand) and grade (0..1, or 1 if binary).
int  WeatherEffective(float& grade, const char*& source);
void WeatherProbe();                            // the probe (F12): the last weather and the patch
