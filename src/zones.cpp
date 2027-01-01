// The place you are in (2026-12-26): water colour, clarity, waves and clouds by zone, and one wind that moves the
// clouds, the fog, the grass, the sea and the rain. The ideas, the zone values (zonetable.inc) and the wind
// (windsystem.h) are from friends-graphics by kasperfriend. All of it is off until switched on.
//
// The zone is the id the server names (ClientAreaId). A zone with no colour of its own, Turtle WoW's among them,
// leaves the water as it was. The INI's [Zone:id] sections, which the addon's zone editor writes, go on top.
#ifndef NOMINMAX
#define NOMINMAX   // windsystem.h uses std::min and std::max
#endif
#include "zones.h"

#include "climate.h"
#include "client.h"
#include "common.h"
#include "config.h"
#include "weather.h"
#include "windsystem.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace
{
    constexpr int kNoColour = -1;

    struct Row
    {
        int         id;
        const char* name;
        int         deep = kNoColour, tint = kNoColour, absorb = kNoColour;
        float       clarity = 1.0f, waves = 1.0f, cover = 1.0f, thickness = 1.0f, detail = 1.0f, puff = 0.0f;
    };
    const Row kZones[] = {
#include "zonetable.inc"
    };

    struct Air
    {
        int   id;
        float warmth, humidity, fog, haze;
        int   gradeDay, gradeNight;
        float saturation;
    };
    const Air kAirs[] = {
#include "climatetable.inc"
    };

    // How windy a place is; one not here has 1. Open coasts, high passes and plains over it, woods, bogs and caves under.
    struct Blow { int id; float wind; };
    const Blow kBlows[] = {
        { 1, 1.15f }, { 3, 1.1f }, { 4, 1.1f }, { 8, 0.6f }, { 10, 0.6f }, { 11, 1.1f }, { 12, 0.7f }, { 14, 1.1f },
        { 15, 0.8f }, { 16, 1.3f }, { 17, 1.1f }, { 25, 0.3f }, { 28, 0.8f }, { 33, 0.9f }, { 35, 1.2f }, { 36, 1.5f },
        { 38, 1.0f }, { 40, 1.3f }, { 41, 1.4f }, { 44, 0.95f }, { 45, 1.4f }, { 46, 1.1f }, { 47, 1.2f }, { 51, 0.9f },
        { 85, 0.7f }, { 130, 0.8f }, { 139, 0.9f }, { 141, 0.65f }, { 148, 1.2f }, { 215, 1.1f }, { 267, 1.0f }, { 331, 0.7f },
        { 357, 0.8f }, { 361, 0.5f }, { 400, 1.3f }, { 405, 1.2f }, { 406, 1.35f }, { 440, 1.3f }, { 490, 0.55f }, { 493, 0.5f },
        { 618, 1.4f }, { 1377, 1.35f }, { 1497, 0.15f }, { 1519, 0.8f }, { 1537, 0.15f }, { 1637, 0.9f }, { 1638, 1.4f },
        { 1657, 0.6f }, { 2040, 1.1f }, { 2597, 1.5f } };

    // What is on screen, on its way to the zone's values.
    struct State
    {
        float colour = 0.0f;       // 0: the water as it was; 1: the zone's colour
        float deep[3] = {}, absorb[3] = {};
        float clarity = 1.0f, waves = 1.0f, profile = 0.0f;
        float cover = 1.0f, thickness = 1.0f, detail = 1.0f, puff = 0.0f;
        float day[3] = { 1.0f, 1.0f, 1.0f }, night[3] = { 1.0f, 1.0f, 1.0f }, saturation = 1.0f;
        float wind = 1.0f;
    };
    State  g_now;
    bool   g_primed = false;
    double g_last = 0.0;
    int    g_zone = 0, g_seen = 0;
    double g_seenAt = 0.0;

    renderer::WindSystem g_wind;
    double               g_drift[2] = {};
    float                g_dir[2] = { 1.0f, 0.0f }, g_force = 0.0f;   // the wind once the land has bent it (climate.cpp)

    constexpr float kFade = 4.0f;   // seconds a border takes, to 95%

    void Channels(int c, float scale, float out[3])
    {
        out[0] = ((c >> 16) & 0xFF) / scale;
        out[1] = ((c >> 8) & 0xFF) / scale;
        out[2] = (c & 0xFF) / scale;
    }

    State Target(const ZoneLook& z)
    {
        const ZoneSettings& s = g_cfg.zones;
        State t;
        if (s.water)
        {
            if (z.deep >= 0)
            {
                // The mod multiplies the whole body by the tint, 0x80 being 1.
                float tint[3] = { 1.0f, 1.0f, 1.0f };
                if (z.tint >= 0)
                    Channels(z.tint, 128.0f, tint);
                Channels(z.deep, 255.0f, t.deep);
                for (int i = 0; i < 3; ++i)
                    t.deep[i] = (std::min)(t.deep[i] * tint[i], 1.0f);
                // 0.08: its clearest seas then keep the bed in view about as far as ours do.
                Channels(z.absorb >= 0 ? z.absorb : 0xFF8C6B, 128.0f, t.absorb);
                for (float& a : t.absorb)
                    a *= 0.08f;
                t.colour = 1.0f;
            }
            t.clarity = z.clarity;
        }
        if (s.waves)
            t.waves = z.waves;
        if (s.wind)
            t.wind = z.wind;
        if (s.grade)
        {
            if (z.gradeDay >= 0)
                Channels(z.gradeDay, 128.0f, t.day);
            if (z.gradeNight >= 0)
                Channels(z.gradeNight, 128.0f, t.night);
            t.saturation = z.saturation;
        }
        if (s.clouds)
        {
            t.cover = z.cloudCover;
            t.thickness = z.cloudThickness;
            t.detail = z.cloudDetail;
            t.puff = z.cloudPuff;
            t.profile = t.cover != 1.0f || t.thickness != 1.0f || t.detail != 1.0f || t.puff != 0.0f ? 1.0f : 0.0f;
        }
        return t;
    }

    void Ease(const State& t, float f)
    {
        const auto to = [f](float& v, float target) {
            v += (target - v) * f;
            if (fabsf(target - v) < 1e-4f)
                v = target;
        };
        // A zone's colour fades in from the sky's, and out to it, not through another zone's.
        if (t.colour > 0.0f)
            for (int i = 0; i < 3; ++i)
            {
                const float g = g_now.colour < 0.01f ? 1.0f : f;
                g_now.deep[i] += (t.deep[i] - g_now.deep[i]) * g;
                g_now.absorb[i] += (t.absorb[i] - g_now.absorb[i]) * g;
            }
        to(g_now.colour, t.colour);
        to(g_now.clarity, t.clarity);
        to(g_now.waves, t.waves);
        to(g_now.profile, t.profile);
        to(g_now.cover, t.cover);
        to(g_now.thickness, t.thickness);
        to(g_now.detail, t.detail);
        to(g_now.puff, t.puff);
        for (int i = 0; i < 3; ++i)
        {
            to(g_now.day[i], t.day[i]);
            to(g_now.night[i], t.night[i]);
        }
        to(g_now.saturation, t.saturation);
        to(g_now.wind, t.wind);
    }

    void WindFrame(float dt)
    {
        const WindSettings& w = g_cfg.wind;
        renderer::WindSettings s;
        s.enabled = w.enabled;
        s.strength = w.strength * g_now.wind;
        s.gustAmount = w.gusts;
        s.weatherResponse = w.storms;
        g_wind.Configure(s);
        if (!w.enabled)
            return;
        float grade = 0.0f;
        const char* source = nullptr;
        const int kind = WeatherEffective(grade, source);
        const renderer::WindState& n = g_wind.Update({ kind, grade }, dt);
        const CloudSettings& cl = g_cfg.clouds;
        const float a = cl.windDeg * 0.0174532925f;
        g_dir[0] = n.direction.x;
        g_dir[1] = n.direction.y;
        g_force = n.strength;
        ClimateWind(dt, g_dir, g_force);
        g_drift[0] += (g_dir[0] * g_force - cosf(a)) * cl.windSpeed * renderer::WindDelta(dt);
        g_drift[1] += (g_dir[1] * g_force - sinf(a)) * cl.windSpeed * renderer::WindDelta(dt);
    }

    // The sea under the wind (friends-graphics, WaterSeaState.h): a swell is left in a calm.
    float SeaEnergy()
    {
        return g_cfg.wind.enabled ? 0.2f + 0.8f * g_force : 1.0f;
    }

    float Agitation()
    {
        const float m = g_now.waves * SeaEnergy();
        return (std::min)((std::max)(m, 0.0f), 2.6f);
    }

    bool SeaChanged()
    {
        return g_now.waves != 1.0f || g_cfg.wind.enabled;
    }
}

ZoneLook ZoneLookOf(int id, bool withIni)
{
    ZoneLook z;
    z.id = id;
    for (const Row& r : kZones)
        if (r.id == id)
        {
            z.name = r.name;
            z.deep = r.deep; z.tint = r.tint; z.absorb = r.absorb;
            z.clarity = r.clarity; z.waves = r.waves;
            z.cloudCover = r.cover; z.cloudThickness = r.thickness; z.cloudDetail = r.detail; z.cloudPuff = r.puff;
            break;
        }
    for (const Air& a : kAirs)
        if (a.id == id)
        {
            z.warmth = a.warmth; z.humidity = a.humidity; z.fog = a.fog; z.haze = a.haze;
            z.gradeDay = a.gradeDay; z.gradeNight = a.gradeNight; z.saturation = a.saturation;
            break;
        }
    for (const Blow& b : kBlows)
        if (b.id == id)
            z.wind = b.wind;
    // The cloud presets, one look shared by several zones. They go before the table: a zone in one takes no clouds from
    // the table. Their cover is an amount added; here it becomes a factor, as the table's is.
    const CloudSettings& cl = g_cfg.clouds;
    const auto holds = [&](const CloudZonePreset& p, int area) {
        return std::find(p.areaIds.begin(), p.areaIds.end(), area) != p.areaIds.end();
    };
    for (const CloudZonePreset& p : cl.presets)
        if (holds(p, id) || (id == 35 && holds(p, 33)))   // Booty Bay is in Stranglethorn's
        {
            z.preset = p.name;
            z.cloudBrightness = p.darken;
            z.cloudSpeed = p.speedMult;
            z.cloudSkyTint = p.tintMix;
            z.cloudWeather = p.weatherBlendSpeedMult;
            const float base = cl.style == 1 ? cl.layer1.coverage : cl.cover;
            z.cloudCover = base > 0.01f ? (std::max)(1.0f + p.coverageAdd / base, 0.0f) : 1.0f;
            z.cloudThickness = z.cloudDetail = 1.0f;
            z.cloudPuff = 0.0f;
            break;
        }
    if (withIni)
        for (const ZoneOverride& o : g_cfg.zones.overrides)
            if (o.id == id)
            {
                if (!o.name.empty()) z.name = o.name;
                if (o.deep != kZoneUnset) z.deep = o.deep;
                if (o.tint != kZoneUnset) z.tint = o.tint;
                if (o.absorb != kZoneUnset) z.absorb = o.absorb;
                if (o.clarity >= 0.0f) z.clarity = o.clarity;
                if (o.waves >= 0.0f) z.waves = o.waves;
                if (o.cloudCover >= 0.0f) z.cloudCover = o.cloudCover;
                if (o.cloudThickness >= 0.0f) z.cloudThickness = o.cloudThickness;
                if (o.cloudBrightness >= 0.0f) z.cloudBrightness = o.cloudBrightness;
                if (o.cloudSpeed >= 0.0f) z.cloudSpeed = o.cloudSpeed;
                if (o.cloudSkyTint >= 0.0f) z.cloudSkyTint = o.cloudSkyTint;
                if (o.cloudWeather >= 0.0f) z.cloudWeather = o.cloudWeather;
                if (o.gradeDay != kZoneUnset) z.gradeDay = o.gradeDay;
                if (o.gradeNight != kZoneUnset) z.gradeNight = o.gradeNight;
                if (o.warmth >= 0.0f) z.warmth = o.warmth;
                if (o.humidity >= 0.0f) z.humidity = o.humidity;
                if (o.fog >= 0.0f) z.fog = o.fog;
                if (o.haze >= 0.0f) z.haze = o.haze;
                if (o.saturation >= 0.0f) z.saturation = o.saturation;
                if (o.wind >= 0.0f) z.wind = o.wind;
                break;
            }
    if (z.name.empty())
        z.name = "Zone " + std::to_string(id);
    return z;
}

int ZoneCurrent()
{
    return g_zone;
}

void ZonesFrameEnd()
{
    const double now = Now();
    const float dt = g_last > 0.0 ? static_cast<float>((std::min)((std::max)(now - g_last, 0.0), 0.25)) : 0.0f;
    g_last = now;

    // A new id counts once it has stood for 0.3 seconds. 0 and an unreadable id keep the zone before.
    int id = ClientAreaId();
    if (id == 33 && ClientInArea(35))
        id = 35;   // Booty Bay has water of its own
    if (id > 0)
    {
        if (id != g_seen)
        {
            g_seen = id;
            g_seenAt = now;
        }
        if (id != g_zone && (!g_primed || now - g_seenAt >= 0.3))
        {
            g_zone = id;
            const ZoneLook z = ZoneLookOf(id, true);
            char deep[16] = "the sky's";
            if (z.deep >= 0)
                snprintf(deep, sizeof(deep), "%06X", static_cast<unsigned>(z.deep));
            Log("zones: %d %s: water colour %s, clarity %.2f, waves %.2f, clouds %.2f", id, z.name.c_str(), deep,
                z.clarity, z.waves, z.cloudCover);
        }
    }
    const ZoneSettings& s = g_cfg.zones;
    const bool snap = !g_primed;
    const ZoneLook look = ZoneLookOf(g_zone, true);
    if (s.water || s.waves || s.clouds || s.grade || s.wind || g_now.wind != 1.0f || g_now.saturation != 1.0f ||
        g_now.day[0] != 1.0f || g_now.day[1] != 1.0f || g_now.day[2] != 1.0f ||
        g_now.night[0] != 1.0f || g_now.night[1] != 1.0f || g_now.night[2] != 1.0f ||
        g_now.colour > 0.0f || g_now.profile > 0.0f || g_now.waves != 1.0f ||
        g_now.clarity != 1.0f)
        Ease(Target(look), g_primed ? 1.0f - expf(-3.0f * dt / kFade) : 1.0f);
    if (g_zone > 0)
        g_primed = true;
    ClimateFrame(dt, look, snap);
    WindFrame(dt);
}

void ZonesLeaveWorld()
{
    g_primed = false;
    g_seen = 0;
    g_last = 0.0;
    g_drift[0] = g_drift[1] = 0.0;
    ClimateLeaveWorld();
}

void ZoneWaterColour(float deep[3], float absorb[3])
{
    const float f = g_now.colour * g_cfg.zones.waterStrength;
    if (f <= 0.0f)
        return;
    for (int i = 0; i < 3; ++i)
    {
        deep[i] += (g_now.deep[i] - deep[i]) * f;
        absorb[i] += (g_now.absorb[i] - absorb[i]) * f;
    }
}

float ZoneClarity()
{
    return 1.0f + (g_now.clarity - 1.0f) * g_cfg.zones.waterStrength;
}

float ZoneWaveHeight()
{
    const float h = g_cfg.water.waveHeight;
    return SeaChanged() ? (std::min)(h * Agitation(), 3.0f) : h;
}

float ZoneChop()
{
    const float w = g_cfg.water.waves;
    return SeaChanged() ? (std::min)(w * sqrtf(Agitation()), 3.0f) : w;
}

float ZoneWhitecaps()
{
    const float c = g_cfg.water.whitecaps;
    if (!SeaChanged())
        return c;
    const float air = g_cfg.wind.enabled ? g_force : 1.0f;
    return (std::min)(c * air * (0.45f + 0.55f * Agitation()), 1.0f);
}

bool ZoneCloudsOn()
{
    return g_now.profile > 0.0f;
}

float ZoneCloudCover(float cover)
{
    return (ZoneCloudsOn() ? cover * g_now.cover : cover) * ClimateCloud();
}

float ZoneCloudOpacity(float opacity)
{
    return ZoneCloudsOn() ? (std::min)(opacity * g_now.thickness, (std::max)(opacity, 0.95f)) : opacity;
}

float ZoneCloudSoftness(float softness)
{
    return ZoneCloudsOn() ? (std::min)(softness + (1.0f - g_now.detail) * 0.6f, (std::max)(softness, 1.0f)) : softness;
}

float ZoneCloudPuffiness(float puffiness)
{
    return ZoneCloudsOn() ? (std::min)((std::max)(puffiness + g_now.puff * 0.35f, 0.0f), 1.0f) : puffiness;
}


bool ZoneGradeNow(float night, float tint[3], float& saturation)
{
    if (!g_cfg.zones.grade)
    {
        tint[0] = tint[1] = tint[2] = 1.0f;
        saturation = 1.0f;
        return false;
    }
    const float k = g_cfg.zones.gradeStrength;
    float far1 = 0.0f;
    for (int i = 0; i < 3; ++i)
    {
        tint[i] = 1.0f + (g_now.day[i] + (g_now.night[i] - g_now.day[i]) * night - 1.0f) * k;
        far1 = (std::max)(far1, fabsf(tint[i] - 1.0f));
    }
    saturation = (std::max)(1.0f + (g_now.saturation - 1.0f) * k, 0.0f);
    return far1 > 0.004f || fabsf(saturation - 1.0f) > 0.004f;
}

bool WindLive(float dir[2], float& strength)
{
    if (!g_cfg.wind.enabled)
        return false;
    dir[0] = g_dir[0];
    dir[1] = g_dir[1];
    strength = g_force;
    return true;
}

void WindCloudDrift(double drift[2])
{
    drift[0] = g_drift[0];
    drift[1] = g_drift[1];
}
