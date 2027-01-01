// The climate (2026-12-26). Each zone has a usual warmth and humidity (climatetable.inc, the zone editor). Here they are
// moved by the height you stand at, the sea or a lake near you, the hour and the rain that fell, and the result thickens
// or thins the fog, the far haze and the clouds: the Barrens are dry and clear, the Wetlands foggy, most so at dawn.
//
// The wind knows the land. The client's low map of the continent (the .wdl, 17 x 17 heights a tile) is read once and kept
// as 256 x 256 cells of 133 yards, with a blurred copy of where there is land and of the height. The blurred land's slope
// points inland. By day the land is warmer and the air comes in from the sea; at night it goes out to it. A place higher
// than the land round it has more wind, a valley less.
//
// Cost: the map is worked once, in a few ms. A frame is a few samples of it and some sums on the CPU, nothing on the GPU.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "climate.h"

#include "client.h"
#include "common.h"
#include "config.h"
#include "mapterrain.h"
#include "weather.h"
#include "zones.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{
    constexpr int   kN    = 256;            // cells a side
    constexpr float kTile = 1600.0f / 3.0f;
    constexpr float kCell = kTile * 64.0f / kN;
    constexpr float kHalf = kTile * 32.0f;

    struct Land
    {
        std::vector<float> share, height, mean;   // land 0..1 blurred; the height; the height blurred
        bool ready = false;
    };
    Land        g_land;
    std::string g_map;          // the map g_land is for, or is being read for
    bool        g_asked = false;

    struct State { float warmth = 0.5f, humidity = 0.5f, fog = 1.0f, haze = 1.0f, cloud = 1.0f; };
    State  g_now;
    float  g_wet = 0.0f;
    float  g_coast = 0.0f, g_ridge = 0.0f, g_breeze[2] = {};
    float  g_bend[2] = {}, g_gain = 1.0f;     // eased
    double g_nextLook = 0.0;
    float  g_sea = 0.0f;                      // 0..1: water near you

    float Clamp01(float v) { return (std::min)((std::max)(v, 0.0f), 1.0f); }

    void Blur(std::vector<float>& v, int r)
    {
        std::vector<float> t(kN);
        const float k = 1.0f / (2 * r + 1);
        const auto line = [&](float* p, int step) {
            float sum = 0.0f;
            for (int i = -r; i <= r; ++i)
                sum += p[(std::max)(i, 0) * step];
            for (int i = 0; i < kN; ++i)
            {
                t[i] = sum * k;
                sum += p[(std::min)(i + r + 1, kN - 1) * step] - p[(std::max)(i - r, 0) * step];
            }
            for (int i = 0; i < kN; ++i)
                p[i * step] = t[i];
        };
        for (int y = 0; y < kN; ++y) line(&v[y * kN], 1);
        for (int x = 0; x < kN; ++x) line(&v[x], kN);
    }

    // The .wdl: MAOF, 64 x 64 offsets (row by row, x going south), each to a MARE chunk of 17 x 17 heights.
    bool Read(const std::vector<uint8_t>& f, Land& out)
    {
        size_t at = 0, table = 0;
        while (f.size() - at >= 8)
        {
            uint32_t size;
            memcpy(&size, &f[at + 4], 4);
            if (memcmp(&f[at], "FOAM", 4) == 0 && size >= 64 * 64 * 4 && size <= f.size() - at - 8)
            {
                table = at + 8;
                break;
            }
            if (size > f.size() - at - 8)
                return false;
            at += 8 + size;
        }
        if (!table)
            return false;
        out.height.assign(kN * kN, -200.0f);   // no tile: open sea
        const int per = kN / 64, step = 16 / per;
        int tiles = 0;
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c)
            {
                uint32_t o;
                memcpy(&o, &f[table + (r * 64 + c) * 4], 4);
                if (!o || o > f.size() || f.size() - o < 8 + 17 * 17 * 2)
                    continue;
                uint32_t msize = 0;
                memcpy(&msize, &f[o + 4], 4);
                if (memcmp(&f[o], "ERAM", 4) != 0 || msize < 17 * 17 * 2 || msize > f.size() - o - 8)
                    continue;
                ++tiles;
                for (int y = 0; y < per; ++y)
                    for (int x = 0; x < per; ++x)
                    {
                        float sum = 0.0f;
                        for (int j = 0; j < step; ++j)
                            for (int i = 0; i < step; ++i)
                            {
                                int16_t h;
                                memcpy(&h, &f[o + 8 + ((y * step + j) * 17 + x * step + i) * 2], 2);
                                sum += h;
                            }
                        out.height[(r * per + y) * kN + c * per + x] = sum / (step * step);
                    }
            }
        if (!tiles)
            return false;
        out.share.resize(kN * kN);
        out.mean.resize(kN * kN);
        for (int i = 0; i < kN * kN; ++i)
        {
            out.share[i] = Clamp01((out.height[i] + 4.0f) / 8.0f);
            out.mean[i] = (std::max)(out.height[i], 0.0f);
        }
        for (int k = 0; k < 2; ++k)
        {
            Blur(out.share, 3);   // the sea is felt some 900 yards inland
            Blur(out.mean, 3);
        }
        out.ready = true;
        return true;
    }

    // At a world place, between the cells. Rows go south (-x), columns east (-y).
    float Sample(const std::vector<float>& v, float x, float y)
    {
        if (!std::isfinite(x) || !std::isfinite(y) || v.size() < static_cast<size_t>(kN * kN))
            return 0.0f;
        const float r = (std::min)((std::max)((kHalf - x) / kCell - 0.5f, 0.0f), kN - 1.001f);
        const float c = (std::min)((std::max)((kHalf - y) / kCell - 0.5f, 0.0f), kN - 1.001f);
        const int   i = static_cast<int>(r), j = static_cast<int>(c);
        const float fr = r - i, fc = c - j;
        const float* p = &v[i * kN + j];
        return (p[0] * (1 - fc) + p[1] * fc) * (1 - fr) + (p[kN] * (1 - fc) + p[kN + 1] * fc) * fr;
    }

    void Load()
    {
        char name[64] = {};
        if (!ClientMapName(name, sizeof(name)) || !name[0])
            return;
        if (g_map != name)
        {
            g_map = name;
            g_land = Land();
            g_asked = true;
        }
        if (!g_asked)
            return;
        std::vector<uint8_t> file;
        const int got = MapRequestFile(("World\\Maps\\" + g_map + "\\" + g_map + ".wdl").c_str(), file);
        if (got == 0)
            return;
        g_asked = false;
        const double t = Now();
        const bool ok = got > 0 && Read(file, g_land);
        Log("climate: the land of %s %s, %.1f ms", g_map.c_str(), ok ? "read" : "not found: no sea breeze here",
            (Now() - t) * 1000.0);
    }
}

void ClimateFrame(float dt, const ZoneLook& z, bool snap)
{
    const ClimateSettings& s = g_cfg.climate;
    float grade = 0.0f;
    const char* source = nullptr;
    const float rain = WeatherEffective(grade, source) == 1 ? Clamp01(grade) : 0.0f;
    // As Benilla's wetness: up in 90 seconds, down in 240, and a light rain does not soak all the way.
    const float wetTo = rain > 0.02f ? 0.55f + 0.45f * rain : 0.0f;
    const float step = dt / (wetTo > g_wet ? 90.0f : 240.0f);
    g_wet = wetTo > g_wet ? (std::min)(g_wet + step, wetTo) : (std::max)(g_wet - step, wetTo);

    if (s.enabled || (s.coast && g_cfg.wind.enabled))
        Load();
    float cam[3] = {};
    const bool haveCam = ClientCamera(cam);
    const double now = Now();
    if (haveCam && now >= g_nextLook)
    {
        g_nextLook = now + 0.5;
        float wz = 0.0f;
        int near_ = 0;
        for (int i = 0; i < 8; ++i)
            near_ += MapWaterHeight(cam[0] + 60.0f * cosf(i * 0.7853982f), cam[1] + 60.0f * sinf(i * 0.7853982f), wz) ? 1 : 0;
        g_sea = near_ / 8.0f;
        g_coast = g_ridge = 0.0f;
        g_breeze[0] = g_breeze[1] = 0.0f;
        if (g_land.ready)
        {
            const float d = kCell * 2.0f;
            const float gx = Sample(g_land.share, cam[0] + d, cam[1]) - Sample(g_land.share, cam[0] - d, cam[1]);
            const float gy = Sample(g_land.share, cam[0], cam[1] + d) - Sample(g_land.share, cam[0], cam[1] - d);
            const float l = sqrtf(gx * gx + gy * gy);
            g_coast = Clamp01(l * 2.2f);
            if (l > 1e-3f)
            {
                g_breeze[0] = gx / l;
                g_breeze[1] = gy / l;
            }
            g_ridge = (std::min)((std::max)((Sample(g_land.height, cam[0], cam[1]) - Sample(g_land.mean, cam[0], cam[1])) / 90.0f,
                                            -1.0f), 1.0f);
        }
    }

    State t;
    if (s.enabled)
    {
        float hour = 12.0f;
        ClientHour(hour);
        // Coldest near 5, warmest near 15. Dry land cools the most.
        const float sun = -cosf((hour - 3.0f) * 0.2617994f);
        const float high = haveCam ? Clamp01((cam[2] - 60.0f) / 900.0f) : 0.0f;
        t.warmth = Clamp01(z.warmth + sun * (0.07f + 0.10f * (1.0f - z.humidity)) - 0.35f * high - 0.08f * g_wet);
        // Cooler air is damper for the same water in it.
        t.humidity = Clamp01(z.humidity + 0.30f * (z.warmth - t.warmth) + 0.12f * g_sea + 0.10f * g_coast +
                             0.28f * g_wet * (1.0f - 0.5f * z.humidity));
        const float f = s.strength;
        t.fog = powf(z.fog, f) * exp2f((t.humidity - 0.5f) * 0.9f * f);
        t.fog = (std::min)((std::max)(t.fog, 0.25f), 3.0f);
        t.haze = powf(z.haze, f) * exp2f((t.humidity - 0.5f) * 0.6f * f);
        t.haze = (std::min)((std::max)(t.haze, 0.3f), 3.0f);
        // The zone's own clouds are Zone Clouds'. This is only the day's difference from them.
        t.cloud = (std::min)((std::max)(1.0f + 0.7f * f * (t.humidity - z.humidity), 0.7f), 1.35f);
    }
    const float k = snap ? 1.0f : 1.0f - expf(-dt / 2.0f);
    const auto to = [k](float& v, float w) { v += (w - v) * k; };
    to(g_now.warmth, t.warmth);
    to(g_now.humidity, t.humidity);
    to(g_now.fog, t.fog);
    to(g_now.haze, t.haze);
    to(g_now.cloud, t.cloud);
}

void ClimateWind(float dt, float dir[2], float& strength)
{
    float bx = 0.0f, by = 0.0f, gain = 1.0f;
    if (g_cfg.climate.coast && g_land.ready)
    {
        float hour = 12.0f;
        ClientHour(hour);
        // In from the sea from mid-morning, strongest near 15; out to it at night, weaker.
        const float day = sinf((hour - 9.0f) * 0.2617994f);
        const float k = g_coast * (day > 0.0f ? 1.3f : 0.9f) * day;
        bx = g_breeze[0] * k;
        by = g_breeze[1] * k;
        gain = 1.0f + 0.4f * g_ridge;
    }
    const float e = 1.0f - expf(-dt / 6.0f);
    g_bend[0] += (bx - g_bend[0]) * e;
    g_bend[1] += (by - g_bend[1]) * e;
    g_gain += (gain - g_gain) * e;
    const float s = (std::max)(strength, 0.0f);
    const float vx = dir[0] + g_bend[0], vy = dir[1] + g_bend[1];
    const float l = sqrtf(vx * vx + vy * vy);
    if (l > 1e-3f)
    {
        dir[0] = vx / l;
        dir[1] = vy / l;
    }
    // Two winds that meet head on leave a lull, not a stop.
    strength = s * (std::min)((std::max)(l, 0.35f), 1.6f) * g_gain;
}

float ClimateFog()     { return g_now.fog; }
float ClimateHaze()    { return g_now.haze; }
float ClimateCloud()   { return g_now.cloud; }
float ClimateWetness() { return g_wet; }

void ClimateLeaveWorld()
{
    g_nextLook = 0.0;
    g_wet = 0.0f;
}

void ClimateStatus(char* out, int size)
{
    snprintf(out, size, "warmth %.2f, humidity %.2f, wet %.2f; fog x%.2f, haze x%.2f, clouds x%.2f; coast %.2f (inland %.2f "
             "%.2f), ridge %.2f, water near %.2f", g_now.warmth, g_now.humidity, g_wet, g_now.fog, g_now.haze, g_now.cloud,
             g_coast, g_breeze[0], g_breeze[1], g_ridge, g_sea);
}
