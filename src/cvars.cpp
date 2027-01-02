// cvars: the in-game controls. The ComfyAtmosphere addon adds tick boxes and sliders to Video > Atmosphere,
// and each one is a CVar. The client's options panel calls SetCVar as a slider moves, and this file reads
// the CVars back a few times a second and lays their values over the ini.
//
// The DLL registers the CVars itself, with the ini values as their defaults. That does two things:
//   - the panel's Defaults button (GetCVarDefault) puts the ini values back;
//   - the addon can tell the DLL is loaded: GetCVar on a CVar that does not exist raises a Lua error,
//     so the addon adds its controls only when these exist.
//
// Two client functions, found by disassembling the Lua RegisterCVar at 0x00488B00 in this WoW.exe:
//
//   0x0063DEC0  CVar* __fastcall Lookup(const char* name)
//               Returns 0 for an unknown name, and also for an entry that is not registered yet (flag
//               0x80000000 clear at +0x1C), which is what a Config.wtf line for a later CVar leaves.
//   0x0063DB90  CVar* __fastcall Register(name, help, flags, default, callback, category, arg5, cbArg)
//               ret 0x18. The Lua RegisterCVar calls Register(name, 0, 0, default, 0, 9, 0, 0) only
//               when Lookup misses, and that exact call is repeated here.
//
// The value string is at +0x20 (the Lua GetCVar reads it there). A CVar is never freed while the client
// runs, so the pointer Register returns is kept. The string it points to is not: SetCVar can replace it,
// so +0x20 is read again on every poll.
//
// The /atmos command (tune.cpp) uses the same two functions. The addon sets the string CVar comfyTune to
// "<number> <command>"; each new value is run once, and the answer is registered as new CVars, since the
// DLL can register a CVar but has no way to write chat: comfyTuneReply<number>_1 and on, one chat line
// each, then comfyTuneReply<number> holding how many. The addon waits for that last one and prints the
// lines. A CVar at its default value is not written to Config.wtf, so the answers are not saved; the
// addon sets comfyTune back to empty once answered, which is its default.
//
// Notices (2026-09-30), for a line in chat the DLL starts on its own, such as the benchmark's start and end:
// the same way, comfyNotice1, comfyNotice2 and on, one line each. The addon checks for the next one twice a
// second, and at load skips those already there, which a /reload would otherwise print again.
//
// Stats (2026-09-30): /atmos stats shows a few lines of figures on screen. comfyStats is registered with a
// default of kStatsLen spaces, and the DLL writes its text into that string in place, padded with spaces to
// the same length, so the client's buffer is never outgrown and never replaced. Only while its length is
// still kStatsLen: had anything set the CVar, the string would be another, and it is left alone.
//
// The time of day (2026-10-07): the Time section of the settings window and the key bindings send
// "<number> <verb> [value]" in comfyTimeSet, a new number each time, so the same verb twice runs twice. The verbs:
// set <hour>, step <steps> (in [time] step hours), daynight, lock <0 or 1>, local <0 or 1>. "lock 0" and "local 0"
// also carry the server's hour (TimeGiveBack). The first value read is left alone: it is what Config.wtf kept from the
// last session. comfyTimeShown carries "<hour> <state>" back (TimeState), written in place as comfyStats is, and
// only while it still holds kTimeLen characters. CVarsTime runs every frame, not every 0.2 s as the controls do: a
// held key steps the time every 0.03 s.
//
// All of this runs on the client's main thread (Present is called from the client's render), the same
// thread Lua runs on, so nothing here races the options panel.

#define WIN32_LEAN_AND_MEAN

#include <windows.h>

#include "cvars.h"
#include "common.h"
#include "client.h"
#include "clouds.h"
#include "config.h"
#include "zones.h"
#include "timeofday.h"
#include "tune.h"

#include <algorithm>
#include <deque>
#include <string>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace
{
    constexpr DWORD kLookup    = 0x0063DEC0;
    constexpr DWORD kRegister  = 0x0063DB90;
    constexpr DWORD kHashMask  = 0x00C4EDB8;   // -1 until the client's CVar table exists
    constexpr DWORD kCategory  = 9;            // what the Lua RegisterCVar passes

    // The client's Lua state: 0x007040D0 is "mov eax, [0x00CEEF74]; ret", which FrameScript uses to get
    // it. It stays 0 until the client's Lua is up.
    //
    // A registration as soon as the CVar table existed was too early. It fell on the client's first
    // frame, before the login screen had loaded, and the client drew nothing after it: a white window.
    // The next start registered after the login screen had drawn, and ran normally. So the DLL now waits
    // until Lua has been up for kLuaSettle seconds, which puts it where an addon's RegisterCVar would be.
    constexpr DWORD  kLuaStateGetter = 0x007040D0;
    constexpr DWORD  kLuaState       = 0x00CEEF74;
    constexpr double kLuaSettle      = 1.0;
    const int kLuaStateGetterHead[]  = { 0xA1, -1, -1, -1, -1, 0xC3 };

    // The first bytes of each function. -1 marks the four bytes of the absolute address 0x00C4EDB8,
    // which are skipped so a relocated image still matches.
    const int kLookupHead[]   = { 0x83, 0x3D, -1, -1, -1, -1, 0xFF, 0x53, 0x56, 0x57, 0x8B, 0xF9 };
    const int kRegisterHead[] = { 0x55, 0x8B, 0xEC, 0x51, 0x83, 0x3D, -1, -1, -1, -1, 0xFF, 0x53 };

    using LookupFn   = void* (__fastcall*)(const char* name);
    using RegisterFn = void* (__fastcall*)(const char* name, const char* help, DWORD flags,
                                           const char* dflt, void* callback, DWORD category,
                                           DWORD arg5, void* cbArg);

    // Live Sky #2 controls, in the same units as their INI keys.
#define CLOUD_FLOAT_CONTROLS(X) \
        X(L1Scale, clouds.layer1.scale, "cloudsLayer1.scale", 0.1f, 20.0f) \
        X(L1Cover, clouds.layer1.coverage, "cloudsLayer1.coverage", 0.0f, 1.0f) \
        X(L1Opacity, clouds.layer1.opacity, "cloudsLayer1.opacity", 0.0f, 2.0f) \
        X(L1Softness, clouds.layer1.softness, "cloudsLayer1.softness", 0.01f, 0.5f) \
        X(L1Horizon, clouds.layer1.horizonFade, "cloudsLayer1.horizonFade", 0.0f, 1.0f) \
        X(L1Dome, clouds.layer1.dome, "cloudsLayer1.dome", 0.0f, 2.0f) \
        X(L1WindX, clouds.layer1.windX, "cloudsLayer1.windX", -1.0f, 1.0f) \
        X(L1WindY, clouds.layer1.windY, "cloudsLayer1.windY", -1.0f, 1.0f) \
        X(L1Speed, clouds.layer1.timeScale, "cloudsLayer1.timeScale", 0.0f, 10.0f) \
        X(L1Band, clouds.layer1.bandSoftness, "cloudsLayer1.bandSoftness", 0.005f, 0.5f) \
        X(L2Scale, clouds.layer2.scale, "cloudsLayer2.scale", 0.1f, 20.0f) \
        X(L2Opacity, clouds.layer2.opacity, "cloudsLayer2.opacity", 0.0f, 2.0f) \
        X(L2Softness, clouds.layer2.softness, "cloudsLayer2.softness", 0.01f, 0.5f) \
        X(L2Horizon, clouds.layer2.horizonFade, "cloudsLayer2.horizonFade", 0.0f, 1.0f) \
        X(L2Dome, clouds.layer2.dome, "cloudsLayer2.dome", 0.0f, 2.0f) \
        X(L2WindX, clouds.layer2.windX, "cloudsLayer2.windX", -1.0f, 1.0f) \
        X(L2WindY, clouds.layer2.windY, "cloudsLayer2.windY", -1.0f, 1.0f) \
        X(L2Speed, clouds.layer2.timeScale, "cloudsLayer2.timeScale", 0.0f, 10.0f) \
        X(L2Evolve, clouds.layer2.evolve, "cloudsLayer2.evolve", 0.0f, 5.0f) \
        X(L2Detail, clouds.layer2.detail, "cloudsLayer2.detail", 0.0f, 5.0f) \
        X(L2Band, clouds.layer2.bandSoftness, "cloudsLayer2.bandSoftness", 0.005f, 0.5f) \
        X(L2RainCover, clouds.layer2.rainCoverage, "cloudsLayer2.rainCoverage", -1.0f, 2.0f) \
        X(L2RainOpacity, clouds.layer2.rainOpacity, "cloudsLayer2.rainOpacity", -1.0f, 2.0f) \
        X(L3Scale, clouds.layer3.scale, "cloudsLayer3.scale", 0.1f, 20.0f) \
        X(L3Opacity, clouds.layer3.opacity, "cloudsLayer3.opacity", 0.0f, 2.0f) \
        X(L3Softness, clouds.layer3.softness, "cloudsLayer3.softness", 0.01f, 0.5f) \
        X(L3Horizon, clouds.layer3.horizonFade, "cloudsLayer3.horizonFade", 0.0f, 1.0f) \
        X(L3Dome, clouds.layer3.dome, "cloudsLayer3.dome", 0.0f, 2.0f) \
        X(L3WindX, clouds.layer3.windX, "cloudsLayer3.windX", -1.0f, 1.0f) \
        X(L3WindY, clouds.layer3.windY, "cloudsLayer3.windY", -1.0f, 1.0f) \
        X(L3Speed, clouds.layer3.timeScale, "cloudsLayer3.timeScale", 0.0f, 10.0f) \
        X(L3Evolve, clouds.layer3.evolve, "cloudsLayer3.evolve", 0.0f, 5.0f) \
        X(L3Detail, clouds.layer3.detail, "cloudsLayer3.detail", 0.0f, 5.0f) \
        X(L3Band, clouds.layer3.bandSoftness, "cloudsLayer3.bandSoftness", 0.005f, 0.5f) \
        X(L3RainCover, clouds.layer3.rainCoverage, "cloudsLayer3.rainCoverage", -1.0f, 2.0f) \
        X(L3RainOpacity, clouds.layer3.rainOpacity, "cloudsLayer3.rainOpacity", -1.0f, 2.0f) \
        X(Sky2ShapeWind, clouds.sky2ShapeWindSpeed, "clouds.sky2ShapeWindSpeed", 0.0f, 500.0f) \
        X(Sky2Speed, clouds.animationSpeed, "clouds.animationSpeed", 0.0f, 10.0f) \
        X(SunAzimuth, clouds.sunAzimuth, "clouds.sunAzimuth", 0.0f, 360.0f) \
        X(SunElevation, clouds.sunElevation, "clouds.sunElevation", -90.0f, 90.0f) \
        X(NightBrightness, clouds.nightBrightness, "clouds.nightBrightness", 0.0f, 1.0f) \
        X(ColorGain, clouds.colorGain, "clouds.colorGain", 0.0f, 4.0f) \
        X(MinLit, clouds.minLit, "clouds.minLit", 0.0f, 1.0f) \
        X(RainCover, clouds.rainCoverage, "clouds.rainCoverage", 0.0f, 2.0f) \
        X(RainOpacity, clouds.rainOpacity, "clouds.rainOpacity", 0.0f, 2.0f) \
        X(RainBlend, clouds.rainBlendSpeed, "clouds.rainBlendSpeed", 0.01f, 5.0f) \
        X(WeatherThreshold, clouds.wxIntensityMin, "clouds.wxIntensityMin", 0.0f, 1.0f)

    enum Knob { kVolume, kVolumeStrength, kClouds, kRays, kRaysStrength, kVolumeQuality,
                kNightStrength, kRaysSoften, kRaysSmooth, kDebugView, kShadowResolution, kShadowSoftness,
                kShadowEvery, kSunShadows, kSunShadowStrength, kMaster, kSunlight, kVolumeDensity,
                kVolumeDistance, kVolumeDirection, kShadowsWorld, kShadowsUnits, kShadowsLock, kShadowsTilt,
                kShadeTint, kSunTint, kLampGlow, kLampDistance, kNightDarkness, kMoonlight, kFog, kFogDensity,
                kFogHeight, kFogBrightness, kFogSun, kFogPatches, kFogWind, kFogWindDir, kFogReach,
                kFogSky, kFogLow, kFogWater, kFogMorning, kFogLamps, kShadowsNight, kShadowsUnitStrength, kSunGlide, kLamps, kTorchLight, kLanternLight, kIndoorLamps, kLampsDay,
                kShadowsBody, kShadowNear, kTreeShade, kWaveHeight, kWaveSize, kWater, kWaterClarity, kWaterReflect, kWaterBend, kWaterCover, kWaterWake, kWaterFoam, kWaterSwash, kWaterGlint, kWaterMoonGlint, kWaterGlintSize, kWaterEdge, kWaterEdgeWidth, kWaterBright, kWaterRippleDepth, kWaterSwashHeight, kWaterSwashLength, kWaterSwashSpeed, kDaySaturation, kNightSaturation, kColour, kWaterRippleMoving, kWaterSpread, kWaterSpreadMoving, kFoamDrawn, kFoamSize, kFoamReach, kOpenFoam, kOpenFoamAmount, kFoamEdge, kWakeFoam, kObjectFoam, kObjectFoamWidth, kLakeSwash, kLakeFoam, kLakeWaves, kRainOnWater, kLighthouses, kLighthouseBeam, kLhBeacon, kLhLength, kLhWidth, kLhSpread, kLhSpeed, kLhTwo, kLhGlint, kLhFace, kLhTilt, kLhSoft, kLhWaterWidth, kRainDarkness, kShipWake, kShipForward, kShipDepth, kShadowWater, kWetSand, kLhReach,
                kGrass, kGrassWind, kGrassSpeed, kGrassLean, kGrassWave, kGrassWindDir, kGrassParting, kGrassRadius,
                kHotkeys, kWaterSunset, kFogToward, kFogHorizon, kFoliageRadius, kFoliageEdge, kFoliageSlack, kFoliageUnits,
                kCloudCover, kCloudShapes, kCloudSoftness, kCloudBillows, kCloudClearing,
                kCloudSpeed, kCloudTransition, kCloudScale, kCloudLayerSoftness, kCloudCutoutWidth, kCloudShapeSize, kCloudReshape, kCloudPuffiness, kCloudShapesOn,
                kJumpRipple, kGameGlow, kWetSandReach, kZoneSaturation, kRiseFrom, kHighest,
                kVolumeSteps, kVolumeDownscale, kLampMaxLights, kLampMaxDist, kShadowRange, kShadowMidRange, kShadowMinTriangles, kShadowFarEvery, kRaysPasses,
                kVolumeBlur, kVolumeOcclusion, kVolumeSmooth, kVolumeLeafShade,
                kShadowMidEvery, kShadowTerrainLeaves, kShadowHorizonDepth,
                kAaMode, kAaQuality, kAaSharpen,
                kCloudStyle, kCloudDome, kCloudCelShading, kCloudBandSoftness, kCloudRenderScale,
                kCloudZonePresets, kCloudDayTrans, kCloudRainDarken, kCloudTintMix,
                kCloudEvolve, kCloudDetail,
                kCloudLayer2, kCloudLayer2Cover, kCloudLayer3, kCloudLayer3Cover,
                kCloudHideOriginal, kCloudDynamicSun, kCloudDayEnabled, kCloudColorSource,
                kNightDarknessOn, kNightSky, kNightWeatherCompat, kNightIndoors, kNightKeepSpells,
                kNightDusk, kNightDawn, kNightFade,
                kShadowsTerrain, kShadowsBuildings, kShadowsTrees, kShadowsDoodads,
                kBrazierLight, kCampfireLight, kCarriedLight,
                kTerrainLights, kGameTerrainShadows,
                kAOEnabled, kAOStrength, kAORadius, kAOBias, kAODistance, kAOQuality,
                kSpells, kSpellQuality, kSpellIntensity, kSpellRadius, kSpellMaxLights,
                kSpellCasting, kSpellProjectiles, kSpellAuras, kSpellTotems, kSpellAirGlow, kSpellSurface,
                kSpellIncludeBuffs, kSpellWeaponEnchants, kSpellGroundAoe,
                kWaterObjects, kWaterObjectsReach,
                kWaterSplit, kWaterSeaR, kWaterSeaG, kWaterSeaB, kWaterLakeR, kWaterLakeG, kWaterLakeB,
                kHeadlights, kHeadlightStrength, kHeadlightAir, kHeadlightLength, kHeadlightAngle,
                kTyndall,
                kLampWalls, kShadowLowest,
                kWind, kWindStrength, kWindGusts, kWindStorms,
                kZoneWater, kZoneWaterStrength, kZoneWaves, kZoneClouds,
#define NATURE_SW_ENUM(key, field, sec, iniKey, label) kNatSw##key,
                NATURE_SWITCHES(NATURE_SW_ENUM)
#undef NATURE_SW_ENUM
#define NATURE_PCT_ENUM(key, field, sec, iniKey, label, lo, hi) kNatPct##key,
                NATURE_PERCENTS(NATURE_PCT_ENUM)
#undef NATURE_PCT_ENUM
#define CLOUD_ENUM(key, field, ini, lo, hi) kCloudExtra##key,
                CLOUD_FLOAT_CONTROLS(CLOUD_ENUM)
#undef CLOUD_ENUM
                kKnobs };

    const char* const kNames[kKnobs] = {
        "comfyVolume", "comfyVolumeStrength",
        "comfyClouds",
        "comfyRays", "comfyRaysStrength",
        "comfyVolumeQuality",
        "comfyNightStrength",
        "comfyRaysSoften",
        "comfyRaysSmooth",
        "comfyDebugView",
        "comfyShadowResolution",
        "comfyShadowSoftness",
        "comfyShadowEvery",
        "comfySunShadows",
        "comfySunShadowStrength",
        "comfyAtmosphere",
        "comfySunlight",
        "comfyVolumeDensity",
        "comfyVolumeDistance",
        "comfyVolumeDirection",
        "comfySunShadowsWorld",
        "comfySunShadowsUnits",
        "comfyShadowLock",
        "comfyShadowTilt",
        "comfyShadeTint",
        "comfySunTint",
        "comfyLampGlow",
        "comfyLampDistance",
        "comfyNightDarkness",
        "comfyMoonlight",
        // New names for the new fog (2026-09-30): Config.wtf may still hold the old fog's comfyFog values.
        "comfyMist",
        "comfyMistDensity",
        "comfyMistHeight",
        "comfyMistBrightness",
        "comfyMistSun",
        "comfyMistPatches",
        "comfyMistWind",
        "comfyMistWindDir",
        "comfyMistReach",
        "comfyMistSky",
        "comfyMistLow",
        "comfyMistWater",
        "comfyMistMorning",
        "comfyMistLamps",
        "comfySunShadowsNight",
        "comfySunShadowsUnitStrength",
        "comfySunGlide",
        "comfyLamps",
        "comfyTorchLight",
        "comfyLanternLight",
        "comfyIndoorLamps",
        "comfyLampsDay",
        "comfySunShadowsBody",
        "comfyShadowNear",
        "comfyTreeShade",
        "comfyWaveHeight",
        "comfyWaveSize",
        "comfyWater",
        "comfyWaterClarity",
        "comfyWaterReflect",
        "comfyWaterBend",
        "comfyWaterCover",
        "comfyWaterWake",
        "comfyWaterFoam",
        "comfyWaterSwash",
        "comfyWaterGlint",
        "comfyWaterMoonGlint",
        "comfyWaterGlintSize",
        "comfyWaterEdge",
        "comfyWaterEdgeWidth",
        "comfyWaterBright",
        "comfyWaterRippleDepth",
        "comfyWaterSwashHeight",
        "comfyWaterSwashLength",
        "comfyWaterSwashSpeed",
        "comfyDaySaturation",
        "comfyNightSaturation",
        "comfyColor",
        "comfyWaterRippleMoving",
        "comfyWaterRippleSpread",
        "comfyWaterRippleSpreadMoving",
        "comfyWaterFoamDrawn",
        "comfyWaterFoamSize",
        "comfyWaterFoamReach",
        "comfyWaterOpenFoam",
        "comfyWaterOpenFoamAmount",
        "comfyWaterFoamEdge",
        "comfyWaterWakeFoam",
        "comfyWaterObjectFoam",
        "comfyWaterObjectFoamWidth",
        "comfyWaterLakeSwash",
        "comfyWaterLakeFoam",
        "comfyWaterLakeWaves",
        "comfyWaterRain",
        "comfyLighthouses",
        "comfyLighthouseBeam",
        "comfyLighthouseBeacon",
        "comfyLighthouseLength",
        "comfyLighthouseWidth",
        "comfyLighthouseSpread",
        "comfyLighthouseSpeed",
        "comfyLighthouseTwoBeams",
        "comfyLighthouseGlint",
        "comfyLighthouseFace",
        "comfyLighthouseFaceTilt",
        "comfyLighthouseFaceSoft",
        "comfyLighthouseWaterWidth",
        "comfyRainDarkness",
        "comfyWaterShipWake",
        "comfyWaterShipForward",
        "comfyWaterShipDepth",
        "comfyShadowOnWater",
        "comfyWaterWetSand",
        "comfyLighthouseDistance",
        // The grass (2026-10-06, from comfygrass).
        "comfyGrass",
        "comfyGrassWind",
        "comfyGrassSpeed",
        "comfyGrassLean",
        "comfyGrassWaveLength",
        "comfyGrassWindDir",
        "comfyGrassParting",
        "comfyGrassPartingRadius",
        // The debug panel's Developer keys box (2026-10-07): [general] hotkeys.
        "comfyHotkeys",
        // Zone Colour (2026-10-07): [water] zone.
        // Sunset Water (2026-10-07): [water] sunset, as a percentage.
        "comfyWaterSunset",
        // Fog Toward the Sun (2026-10-08): [fog] toward, as a percentage.
        "comfyMistToward",
        // Fog Horizon Glow (2026-10-08): [fog] horizonGlow, as a percentage.
        "comfyMistHorizon",
        // The foliage's shade (2026-10-08): [sunshadows] foliageRadius and foliageSlack in tenths of a yard,
        // foliageEdge as a percentage.
        "comfyFoliageShadeSize",
        "comfyFoliageShadeEdge",
        "comfyFoliageSelfShade",
        // Creature Shadow on Foliage (2026-10-08): [sunshadows] foliageUnits, as a percentage.
        "comfyFoliageCreatureShadow",
        // Our clouds (2026-10-08).
        "comfyCloudCover",
        "comfyCloudShapes",
        "comfyCloudSoftness",
        "comfyCloudShapeBillows",
        "comfyCloudClearing",
        // Cloud Speed (2026-10-10): [clouds] windSpeed, yards a second.
        "comfyCloudSpeed",
        // Cloud Transition Time, Cloud Scale, Cloud Layer Softness (2026-10-11): [clouds] transitionTime in seconds, scale in
        // yards, layerSoftness as a percentage.
        "comfyCloudTransition",
        "comfyCloudScale",
        "comfyCloudLayerSoftness",
        // Cloud Shape Cutout Width (2026-10-11): [clouds] cutoutWidth, as a percentage.
        "comfyCloudCutoutWidth",
        // Cloud Shape Size (2026-10-11): [clouds] shapeSize, as the whole width in yards (twice the setting).
        "comfyCloudShapeSize",
        // Cloud Reshaping (2026-10-11): [clouds] reshape, as a percentage.
        "comfyCloudReshape",
        // Cloud Puffiness (2026-10-11): [clouds] puffiness, as a percentage.
        "comfyCloudPuffiness",
        // The Cloud Shapes box (2026-10-11): [clouds] shapesOn.
        "comfyCloudShapesOn",
        // Jump Ripple (2026-10-12): [water] jumpRipple, as a percentage.
        "comfyWaterJumpRipple",
        // Game Glow (2026-10-13): [colour] gameGlow, as a percentage.
        "comfyGameGlow",
        // Wet Sand Distance (2026-10-13): [water] wetSandReach, in yards.
        "comfyWaterWetSandDistance",
        // Zone Saturation and Zone Hue (2026-10-14): [water] zoneSaturation as a percentage, zoneHue in degrees.
        "comfyWaterZoneSaturation",
        // Low Sun From (2026-10-14) and Highest Sun (2026-10-15): [sunshadows] riseFrom and highest, in degrees.
        "comfyShadowRiseFrom",
        "comfyShadowHighest",
        // Extended Performance & Optimization Knobs
        "comfyVolumeSteps",
        "comfyVolumeDownscale",
        "comfyLampMaxLights",
        "comfyLampMaxDistance",
        "comfyShadowRange",
        "comfyShadowMidRange",
        "comfyShadowMinTriangles",
        "comfyShadowFarEvery",
        "comfyRaysPasses",
        // Extended Light Toggles & Sliders
        "comfyVolumeBlur",
        "comfyVolumeOcclusion",
        "comfyVolumeSmooth",
        "comfyVolumeLeafShade",
        // Extended Shadow Scalability & Culling
        "comfyShadowMidEvery",
        "comfyShadowTerrainLeaves",
        "comfyShadowHorizonDepth",
        // Post-process Anti-Aliasing (Off / FXAA / SMAA) & RCAS Sharpening
        "comfyAA",
        "comfyAAQuality",
        "comfySharpen",
        // WoW-Clouds BotW procedural & multi-layer controls
        "comfyCloudStyle",
        "comfyCloudDome",
        "comfyCloudCelShading",
        "comfyCloudBandSoftness",
        "comfyCloudRenderScale",
        "comfyCloudZonePresets",
        "comfyCloudDayTrans",
        "comfyCloudRainDarken",
        "comfyCloudTintMix",
        "comfyCloudEvolve",
        "comfyCloudDetail",
        "comfyCloudLayer2",
        "comfyCloudLayer2Cover",
        "comfyCloudLayer3",
        "comfyCloudLayer3Cover",
        "comfyCloudHideOriginal",
        "comfyCloudDynamicSun",
        "comfyCloudDayEnabled",
        "comfyCloudColorSource",
        "comfyNightDarknessOn",
        "comfyNightSky",
        "comfyNightWeatherCompat",
        "comfyNightIndoors",
        "comfyNightKeepSpells",
        "comfyNightDusk",
        "comfyNightDawn",
        "comfyNightFade",
        "comfySunShadowsTerrain",
        "comfySunShadowsBuildings",
        "comfySunShadowsTrees",
        "comfySunShadowsDoodads",
        "comfyBrazierLight",
        "comfyCampfireLight",
        "comfyCarriedLight",
        "comfyTerrainLights",
        "comfyGameTerrainShadows",
        "comfyAOEnabled", "comfyAOStrength", "comfyAORadius", "comfyAOBias", "comfyAODistance", "comfyAOQuality",
        "comfySpells", "comfySpellQuality", "comfySpellIntensity", "comfySpellRadius", "comfySpellMaxLights",
        "comfySpellCasting", "comfySpellProjectiles", "comfySpellAuras", "comfySpellTotems", "comfySpellAirGlow", "comfySpellSurface",
        "comfySpellIncludeBuffs", "comfySpellWeaponEnchants", "comfySpellGroundAoe",
        "comfyWaterObjects", "comfyWaterObjectsReach",
        "comfyWaterSplit", "comfyWaterSeaR", "comfyWaterSeaG", "comfyWaterSeaB",
        "comfyWaterLakeR", "comfyWaterLakeG", "comfyWaterLakeB",
        "comfyHeadlights", "comfyHeadlightStrength", "comfyHeadlightAir", "comfyHeadlightLength", "comfyHeadlightAngle",
        "comfyTyndall",
        "comfyLampWalls", "comfyShadowLowest",
        "comfyWind", "comfyWindStrength", "comfyWindGusts", "comfyWindStorms",
        "comfyZoneWater", "comfyZoneWaterStrength", "comfyZoneWaves", "comfyZoneClouds",
#define NATURE_SW_NAME(key, field, sec, iniKey, label) "comfy" #key,
        NATURE_SWITCHES(NATURE_SW_NAME)
#undef NATURE_SW_NAME
#define NATURE_PCT_NAME(key, field, sec, iniKey, label, lo, hi) "comfy" #key,
        NATURE_PERCENTS(NATURE_PCT_NAME)
#undef NATURE_PCT_NAME
#define CLOUD_NAME(key, field, ini, lo, hi) "comfyCloud" #key,
        CLOUD_FLOAT_CONTROLS(CLOUD_NAME)
#undef CLOUD_NAME
    };

    // The Debug View slider: one number for every effect's debug view, so a view is one move in the
    // options window instead of an ini edit and F11. 0 leaves the ini's own debug values alone. The panel
    // cannot draw a dropdown (it builds a page from a table of tick boxes and sliders), so the names are
    // in the slider's tooltip and in the log.
    struct DebugViewInfo { const char* name; int volume, sunShadows, lamps, rays, fog, water = 0, grass = 0, clouds = 0, sun = 0; };
    const DebugViewInfo kDebugViews[] = {
        { "off",                                              0, 0, 0, 0, 0 },
        { "volumetric light: the glow alone",                 1, 0, 0, 0, 0 },
        { "volumetric light: share of each line in sun",      5, 0, 0, 0, 0 },
        { "volumetric light: the shadow map",                 6, 0, 0, 0, 0 },
        { "volumetric light: the depth it reads",             3, 0, 0, 0, 0 },
        { "sun shadows: the shade alone",                     0, 1, 0, 0, 0 },
        { "lamps: the glow alone",                            0, 0, 1, 0, 0 },
        { "lamps: the distance read",                         0, 0, 2, 0, 0 },
        { "lamps: the light on surfaces alone",               0, 0, 3, 0, 0 },
        { "sun rays: the mask",                               0, 0, 0, 1, 0 },
        { "sun rays: the rays alone",                         0, 0, 0, 2, 0 },
        { "sun rays: the sky kept before the clouds",         0, 0, 0, 3, 0 },
        { "fog: how much gets through (white = clear)",       0, 0, 0, 0, 1 },
        { "fog: the sky's light on it alone",                 0, 0, 0, 0, 2 },
        { "fog: where mist collects (low ground, water)",     7, 0, 0, 0, 0 },
        { "sun shadows: the bodies it finds",                 0, 3, 0, 0, 0 },
        { "water: as drawn, over what lies under it: magenta the far slice, orange untextured draws, cyan terrain past 80 yards", 0, 0, 0, 0, 0, 1 },
        { "water: the foam alone",                            0, 0, 0, 0, 0, 2 },
        { "water: the wet sand alone",                        0, 0, 0, 0, 0, 3 },
        { "water: what lies under it (red: the far terrain, blue: only sky behind)", 0, 0, 0, 0, 0, 4 },
        { "water: ripples (red, green) and the wake (blue)",  0, 0, 0, 0, 0, 5 },
        { "water: the game's own water drawn (red), other liquid (magenta), ours off", 0, 0, 0, 0, 0, 6 },
        { "water: the height over the water, in contours every 0.1 yards (green above, red below, blue the dry cells)", 0, 0, 0, 0, 0, 7 },
        { "water: the slope the swash uses (dark to bright up to 0.3, a line every 0.05)", 0, 0, 0, 0, 0, 8 },
        { "sun shadows: where the shade comes from (red solid, green leaves, blue hills)", 0, 4, 0, 0, 0 },
        { "sun shadows: shade taken off behind a hill (red solid, green leaves, blue where the check runs)", 0, 5, 0, 0, 0 },
        { "sun shadows: the hill check's depths (red the solid caster before the hill, green behind it, blue the point behind the hill; 15 yards full at terrainBias 1.5)", 0, 6, 0, 0, 0 },
        { "water: the drawn foam (white) over its age (red), the open water's foam (blue)", 0, 0, 0, 0, 0, 9 },
        { "sun shadows: the water it finds (blue: the water's depth over a bed, grey: none, so the shade falls on what the depth shows)", 0, 7, 0, 0, 0 },
        { "water: the depth under it (0 to 256 yards, blue to red, a line at 1, 2, 4, 8 ... 256; hatched: the map's depth)", 0, 0, 0, 0, 0, 10 },
        { "grass: the bend (black still, white the tips; blue where it comes from the texture)", 0, 0, 0, 0, 0, 0, 1 },
        { "clouds: the shapes (red), the layer (blue)", 0, 0, 0, 0, 0, 0, 0, 1 },
        { "water: each foam by its source (red the shore, green round objects, blue the wake, yellow open water, white the lip and the ripples)", 0, 0, 0, 0, 0, 11 },
        { "water: the game's rain splashes left out; its other particles red under the water, green above", 0, 0, 0, 0, 0, 12 },
        { "sun: dots where the effects take it: yellow the light, red the shadows' sun, blue the other moon, white the sky's own sprites", 0, 0, 0, 0, 0, 0, 0, 0, 1 },
        { "water: what draws each pixel (grey our water, yellow the shore, red the bed bare under water, cyan foam, green glint, white not a number; dots in their own colour: none of ours)", 0, 0, 0, 0, 0, 13 },
        { "water: the waves (red the slope, full at 0.2; green the swell's height, half where flat, a yard up full; blue the whitecaps)", 0, 0, 0, 0, 0, 14 },
        { "water: the mix (red the reflection's share x5, green what gets through to the bed, blue the path under the surface, full at 10 yards)", 0, 0, 0, 0, 0, 15 },
    };
    constexpr int kDebugViewCount = sizeof(kDebugViews) / sizeof(kDebugViews[0]);
    int g_debugViewLogged = -1;

    struct Slot
    {
        void* cvar    = nullptr;
        bool  blocked = false;  // Ignore the old client value after an external INI edit.
        bool  polled  = false;  // First read completed (used to keep untouched defaults lossless).
        bool  seen    = false;     // a non-default or user-changed value was read
        float value   = 0.0f;
        char  last[32] = {};
        char  sync[32] = {};  // Mirror of the new INI default sent to the addon.
        unsigned long changeSeq = 0;
    };

    Slot     g_slots[kKnobs];
    unsigned long g_changeSeq = 0;
    Settings g_base;                // the settings as the ini gave them, before the controls
    bool     g_haveBase = false;
    bool     g_ready    = false;    // the CVars are registered
    bool     g_gaveUp   = false;    // wrong client build, or [general] sliders = 0
    bool     g_checked  = false;    // the function heads matched this WoW.exe
    double   g_luaSince = 0.0;      // when the Lua state was first seen, 0 while it is not there
    double   g_nextPoll = 0.0;
    void*    g_graphicsRequest = nullptr;
    unsigned g_initialGraphicsRequest = 0;
    void*    g_tune     = nullptr;  // comfyTune, the /atmos command
    char     g_tuneLast[256] = {};
    void*    g_cast     = nullptr;  // comfyCast, player's current spell/channel hint from addon
    char     g_castLast[96] = {};
    char     g_castName[96] = {};
    std::deque<std::string> g_tuneText;   // names and values given to Register, kept for good
    std::deque<std::string> g_notices;    // lines for chat, not yet registered
    constexpr size_t kStatsLen = 1000;   // 600 until 2026-10-07: the indoor pair made it longer; the addon sets as many
    constexpr size_t kCloudStatusLen = 160;
    void*    g_cloudStatus = nullptr;
    void*    g_stats = nullptr;             // comfyStats
    constexpr size_t kTimeLen = 16;
    void*    g_timeSet   = nullptr;         // comfyTimeSet
    void*    g_timeShown = nullptr;         // comfyTimeShown
    char     g_timeSetLast[64] = {};
    bool     g_timeSetSeen = false;
    char     g_timeShownLast[kTimeLen + 1] = {};
    unsigned long g_noticeSeq = 0;

    intptr_t Slide()
    {
        static const intptr_t slide = reinterpret_cast<intptr_t>(GetModuleHandleW(nullptr)) - 0x00400000;
        return slide;
    }

    bool SafeCopy(uintptr_t src, void* dst, size_t n)
    {
        __try
        {
            memcpy(dst, reinterpret_cast<const void*>(src), n);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    // Copies a C string one byte at a time, so a short string near the end of a page does not fault.
    bool SafeString(uintptr_t src, char* out, size_t cap)
    {
        __try
        {
            const char* s = reinterpret_cast<const char*>(src);
            size_t i = 0;
            for (; i + 1 < cap && s[i]; ++i)
                out[i] = s[i];
            out[i] = 0;
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            out[0] = 0;
            return false;
        }
    }

    bool HeadMatches(DWORD addr, const int* head, size_t n)
    {
        unsigned char b[16] = {};
        if (n > sizeof(b) || !SafeCopy(addr + Slide(), b, n))
            return false;
        for (size_t i = 0; i < n; ++i)
            if (head[i] >= 0 && b[i] != head[i])
                return false;
        return true;
    }

    float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

    // The ini value each control starts from, as the string Register takes for a default.
    void DefaultFor(int k, const Settings& s, char* out, size_t cap)
    {
        switch (k)
        {
        // The light draws nothing without the depth buffer and the shadow map, so the ini counts as
        // "on" only when all three are.
        case kVolume:         snprintf(out, cap, "%d",
                                       (s.volume.enabled && s.depth.enabled && s.shadow.enabled) ? 1 : 0);
                              break;
        case kVolumeStrength: snprintf(out, cap, "%.0f", s.volume.strength); break;
        case kClouds:         snprintf(out, cap, "%d", s.sky.clouds ? 1 : 0); break;
        case kRays:           snprintf(out, cap, "%d", s.rays.enabled ? 1 : 0); break;
        case kRaysStrength:   snprintf(out, cap, "%.0f", s.rays.strength); break;
        case kVolumeQuality:  snprintf(out, cap, "%d", s.volume.quality); break;
        case kNightStrength:  snprintf(out, cap, "%.0f", s.night.strength); break;
        case kRaysSoften:     snprintf(out, cap, "%.0f", s.rays.soften); break;
        case kRaysSmooth:     snprintf(out, cap, "%.0f", s.rays.smooth * 100.0f); break;   // a percentage
        case kDebugView:      snprintf(out, cap, "0"); break;                                // never from the ini
        // 1, 2 or 3: 1024, 2048 or 4096 texels a side.
        case kShadowResolution: snprintf(out, cap, "%d", s.shadow.size <= 1024 ? 1 : s.shadow.size <= 2048 ? 2 : 3);
                              break;
        case kShadowSoftness: snprintf(out, cap, "%.0f", s.sunShadows.softness); break;
        case kShadowEvery:    snprintf(out, cap, "%d", s.shadow.mapEvery); break;
        case kShadowNear:     snprintf(out, cap, "%.0f", s.shadow.nearRange); break;   // yards
        case kSunShadows:     snprintf(out, cap, "%d", s.sunShadows.enabled ? 1 : 0); break;
        case kSunShadowStrength: snprintf(out, cap, "%.0f", s.sunShadows.strength); break;
        case kMaster:         snprintf(out, cap, "%d", s.master ? 1 : 0); break;
        case kSunlight:       snprintf(out, cap, "%.0f", s.sunShadows.sunlight * 100.0f); break;   // percent
        case kTreeShade:      snprintf(out, cap, "%.0f", s.sunShadows.leafShade * 100.0f); break;  // percent
        case kWaveHeight:     snprintf(out, cap, "%.0f", s.water.waveHeight * 10.0f); break;       // tenths of a yard
        case kWaveSize:       snprintf(out, cap, "%.0f", s.water.waveScale * 100.0f); break;       // percent
        case kWater:          snprintf(out, cap, "%d", s.water.enabled ? 1 : 0); break;
        case kWaterClarity:   snprintf(out, cap, "%.0f", s.water.clarity * 100.0f); break;     // percent
        case kWaterReflect:   snprintf(out, cap, "%.0f", s.water.reflection * 100.0f); break;  // percent
        case kWaterBend:      snprintf(out, cap, "%.0f", s.water.refraction * 200.0f); break;  // 100 = half a yard
        case kWaterCover:     snprintf(out, cap, "%.0f", s.water.cover * 100.0f); break;       // percent
        case kWaterWake:      snprintf(out, cap, "%.0f", s.water.wake * 100.0f); break;        // percent
        case kWaterFoam:      snprintf(out, cap, "%.0f", s.water.foam * 100.0f); break;        // percent
        case kWaterSwash:     snprintf(out, cap, "%d", s.water.swash > 0.0f ? 1 : 0); break;    // on or off
        case kWaterGlint:     snprintf(out, cap, "%.0f", s.water.glint * 100.0f); break;       // percent
        case kWaterMoonGlint: snprintf(out, cap, "%.0f", s.water.moonGlint * 100.0f); break;   // percent
        case kWaterGlintSize: snprintf(out, cap, "%.0f", s.water.glintSize * 100.0f); break;   // percent
        case kWaterEdge:      snprintf(out, cap, "%.0f", s.water.edgeLine * 100.0f); break;    // percent
        case kWaterEdgeWidth: snprintf(out, cap, "%.0f", s.water.edgeWidth * 10.0f); break;    // tenths of a yard
        case kWaterBright:    snprintf(out, cap, "%.0f", s.water.brightness * 100.0f); break;  // percent
        case kWaterRippleDepth: snprintf(out, cap, "%.0f", s.water.rippleDepth * 100.0f); break; // percent
        case kWaterRippleMoving: snprintf(out, cap, "%.0f", s.water.rippleDepthMoving * 100.0f); break;
        case kWaterSpread:    snprintf(out, cap, "%.0f", s.water.rippleSpread * 100.0f); break;        // percent
        case kWaterSpreadMoving: snprintf(out, cap, "%.0f", s.water.rippleSpreadMoving * 100.0f); break;
        case kFoamDrawn:      snprintf(out, cap, "%d", s.water.foamDrawn ? 1 : 0); break;
        case kFoamSize:       snprintf(out, cap, "%.0f", s.water.foamCell * 10.0f); break;      // tenths of a yard
        case kFoamReach:      snprintf(out, cap, "%.0f", s.water.foamLife * 10.0f); break;      // tenths of a yard
        case kOpenFoam:       snprintf(out, cap, "%d", s.water.openFoam ? 1 : 0); break;
        case kOpenFoamAmount: snprintf(out, cap, "%.0f", s.water.whitecaps * 100.0f); break;    // percent
        case kFoamEdge:       snprintf(out, cap, "%.0f", s.water.foamEdge * 100.0f); break;     // percent
        case kWakeFoam:       snprintf(out, cap, "%.0f", s.water.wakeFoam * 100.0f); break;     // percent
        case kObjectFoam:     snprintf(out, cap, "%.0f", s.water.objectFoam * 100.0f); break;   // percent
        case kObjectFoamWidth: snprintf(out, cap, "%.0f", s.water.objectFoamWidth * 10.0f); break; // tenths of a yard
        case kLakeSwash:      snprintf(out, cap, "%.0f", s.water.lakeSwash * 100.0f); break;    // percent
        case kLakeFoam:       snprintf(out, cap, "%.0f", s.water.lakeFoam * 100.0f); break;     // percent
        case kLakeWaves:      snprintf(out, cap, "%.0f", s.water.lakeWaves * 100.0f); break;    // percent
        case kRainOnWater:    snprintf(out, cap, "%.0f", s.water.rain * 100.0f); break;         // percent
        case kLighthouses:    snprintf(out, cap, "%d", s.lighthouse.enabled ? 1 : 0); break;
        case kLighthouseBeam: snprintf(out, cap, "%.0f", s.lighthouse.beam * 100.0f); break;    // percent
        case kLhBeacon:       snprintf(out, cap, "%.0f", s.lighthouse.beacon * 100.0f); break;  // percent
        case kLhLength:       snprintf(out, cap, "%.0f", s.lighthouse.beamLength); break;       // yards
        case kLhWidth:        snprintf(out, cap, "%.0f", s.lighthouse.beamWidth * 10.0f); break; // tenths of a yard
        case kLhSpread:       snprintf(out, cap, "%.0f", s.lighthouse.beamSpread * 1000.0f); break; // thousandths
        case kLhSpeed:        snprintf(out, cap, "%.0f", s.lighthouse.beamSpeed); break;        // seconds a turn
        case kLhTwo:          snprintf(out, cap, "%d", s.lighthouse.beamCount >= 2 ? 1 : 0); break;
        case kLhGlint:        snprintf(out, cap, "%.0f", s.lighthouse.glint * 100.0f); break;        // percent
        case kLhFace:         snprintf(out, cap, "%.0f", s.lighthouse.faceStrength * 100.0f); break; // percent
        case kLhTilt:         snprintf(out, cap, "%.0f", s.lighthouse.faceTilt * 1000.0f); break;    // thousandths
        case kLhSoft:         snprintf(out, cap, "%.0f", s.lighthouse.faceSoft * 1000.0f); break;    // thousandths
        case kLhWaterWidth:   snprintf(out, cap, "%.0f", s.lighthouse.waterWidth * 100.0f); break;   // percent
        case kRainDarkness:   snprintf(out, cap, "%.0f", s.night.rain * 100.0f); break;   // percent
        case kShipWake:       snprintf(out, cap, "%.0f", s.water.shipWake); break;
        case kShipForward:    snprintf(out, cap, "%.0f", s.water.shipWakeForward); break;
        case kShipDepth:      snprintf(out, cap, "%.0f", s.water.shipWakeDepth * 100.0f); break;   // percent
        case kShadowWater:    snprintf(out, cap, "%.0f", s.sunShadows.water * 100.0f); break;   // percent
        case kWetSand:        snprintf(out, cap, "%.0f", s.water.wetSand * 100.0f); break;     // percent
        case kLhReach:        snprintf(out, cap, "%.0f", s.lighthouse.reach); break;          // yards
        case kGrass:          snprintf(out, cap, "%d", s.grass.enabled ? 1 : 0); break;
        case kGrassWind:      snprintf(out, cap, "%.0f", s.grass.scale * 100.0f); break;         // percent
        case kGrassSpeed:     snprintf(out, cap, "%.0f", s.grass.speed * 10.0f); break;          // tenths of a yard a second
        case kGrassLean:      snprintf(out, cap, "%.0f", s.grass.lean * 100.0f); break;          // percent
        case kGrassWave:      snprintf(out, cap, "%.0f", s.grass.wavelength); break;             // yards
        case kGrassWindDir:   snprintf(out, cap, "%.0f", fmodf(fmodf(s.grass.directionDeg, 360.0f) + 360.0f, 360.0f)); break;
        case kGrassParting:   snprintf(out, cap, "%.0f", s.grass.forceCenter * 100.0f); break;   // percent
        case kGrassRadius:    snprintf(out, cap, "%.0f", s.grass.radius * 10.0f); break;         // tenths of a yard
        case kHotkeys:        snprintf(out, cap, "%d", s.hotkeys ? 1 : 0); break;
        case kWaterSunset:    snprintf(out, cap, "%.0f", s.water.sunset * 100.0f); break;   // percent
        case kFogToward:      snprintf(out, cap, "%.0f", s.fog.toward * 100.0f); break;     // percent
        case kFogHorizon:     snprintf(out, cap, "%.0f", s.fog.horizonGlow * 100.0f); break; // percent
        case kFoliageRadius:  snprintf(out, cap, "%.0f", s.sunShadows.foliageRadius * 10.0f); break; // tenths of a yard
        case kFoliageEdge:    snprintf(out, cap, "%.0f", s.sunShadows.foliageEdge * 100.0f); break;  // percent
        case kFoliageSlack:   snprintf(out, cap, "%.0f", s.sunShadows.foliageSlack * 10.0f); break;  // tenths of a yard
        case kFoliageUnits:   snprintf(out, cap, "%.0f", s.sunShadows.foliageUnits * 100.0f); break; // percent
        case kCloudCover:     snprintf(out, cap, "%.0f", s.clouds.cover * 100.0f); break;        // percent
        case kCloudShapes:    snprintf(out, cap, "%.0f", s.clouds.shapes); break;                // percent already
        case kCloudSoftness:  snprintf(out, cap, "%.0f", s.clouds.softness * 100.0f); break;     // percent
        case kCloudBillows:   snprintf(out, cap, "%.0f", s.clouds.erode * 100.0f); break;        // percent
        case kCloudClearing:  snprintf(out, cap, "%.0f", s.clouds.clearing * 100.0f); break;     // percent
        case kCloudSpeed:     snprintf(out, cap, "%.0f", s.clouds.windSpeed); break;              // yards a second
        case kCloudTransition:  snprintf(out, cap, "%.0f", s.clouds.transitionTime); break;               // seconds
        case kCloudScale:     snprintf(out, cap, "%.0f", s.clouds.scale); break;                  // yards
        case kCloudLayerSoftness: snprintf(out, cap, "%.0f", s.clouds.layerSoftness * 100.0f); break; // percent
        case kCloudCutoutWidth: snprintf(out, cap, "%.0f", s.clouds.cutoutWidth * 100.0f); break;    // percent
        case kCloudShapeSize: snprintf(out, cap, "%.0f", s.clouds.shapeSize * 2.0f); break;         // yards across
        case kCloudReshape:   snprintf(out, cap, "%.0f", s.clouds.reshape * 100.0f); break;          // percent
        case kCloudPuffiness: snprintf(out, cap, "%.0f", s.clouds.puffiness * 100.0f); break;        // percent
        case kCloudShapesOn:  snprintf(out, cap, "%d", s.clouds.shapesOn ? 1 : 0); break;
        case kJumpRipple:     snprintf(out, cap, "%.0f", s.water.jumpRipple * 100.0f); break;         // percent
        case kWaterSwashHeight: snprintf(out, cap, "%.0f", s.water.swashHeight * 100.0f); break; // hundredths of a yard
        case kWaterSwashLength: snprintf(out, cap, "%.0f", s.water.swashLength); break;          // yards
        case kWaterSwashSpeed:  snprintf(out, cap, "%.0f", s.water.swashSpeed * 100.0f); break;  // percent
        // Thousandths: density 0.015 is 15, anisotropy 0.025 is 25. Distance in yards.
        case kVolumeDensity:  snprintf(out, cap, "%.0f", s.volume.density * 1000.0f); break;
        case kVolumeDistance: snprintf(out, cap, "%.0f", s.volume.maxDistance); break;
        case kVolumeDirection: snprintf(out, cap, "%.0f", s.volume.anisotropy * 1000.0f); break;
        case kShadowsWorld:   snprintf(out, cap, "%d", s.sunShadows.world ? 1 : 0); break;
        case kShadowsTerrain:   snprintf(out, cap, "%d", s.sunShadows.worldTerrain ? 1 : 0); break;
        case kShadowsBuildings: snprintf(out, cap, "%d", s.sunShadows.worldBuildings ? 1 : 0); break;
        case kShadowsTrees:     snprintf(out, cap, "%d", s.sunShadows.worldTrees ? 1 : 0); break;
        case kShadowsDoodads:   snprintf(out, cap, "%d", s.sunShadows.worldDoodads ? 1 : 0); break;
        case kBrazierLight:     snprintf(out, cap, "%.0f", s.lamps.brazierLight * 100.0f); break;
        case kCampfireLight:    snprintf(out, cap, "%.0f", s.lamps.campfireLight * 100.0f); break;
        case kCarriedLight:     snprintf(out, cap, "%.0f", s.lamps.carriedLight * 100.0f); break;
        case kTerrainLights:    snprintf(out, cap, "%d", s.lamps.terrainLights ? 1 : 0); break;
        case kGameTerrainShadows: snprintf(out, cap, "%d", s.sunShadows.gameTerrainShadows ? 1 : 0); break;
        case kAOEnabled:  snprintf(out, cap, "%d", s.sunShadows.aoEnabled ? 1 : 0); break;
        case kAOStrength: snprintf(out, cap, "%.6g", s.sunShadows.aoStrength); break;
        case kAORadius:   snprintf(out, cap, "%.6g", s.sunShadows.aoRadius); break;
        case kAOBias:     snprintf(out, cap, "%.6g", s.sunShadows.aoBias); break;
        case kAODistance: snprintf(out, cap, "%.6g", s.sunShadows.aoDistance); break;
        case kAOQuality:  snprintf(out, cap, "%d", s.sunShadows.aoQuality); break;
        case kSpells:         snprintf(out, cap, "%d", s.spells.enabled ? 1 : 0); break;
        case kSpellQuality:   snprintf(out, cap, "%d", s.spells.quality); break;
        case kSpellIntensity: snprintf(out, cap, "%.0f", s.spells.intensity); break;
        case kSpellRadius:    snprintf(out, cap, "%.0f", s.spells.radiusScale); break;
        case kSpellMaxLights: snprintf(out, cap, "%d", s.spells.maxLights); break;
        case kSpellCasting:     snprintf(out, cap, "%d", s.spells.casting ? 1 : 0); break;
        case kSpellProjectiles: snprintf(out, cap, "%d", s.spells.projectiles ? 1 : 0); break;
        case kSpellAuras:     snprintf(out, cap, "%d", s.spells.auras ? 1 : 0); break;
        case kSpellTotems:    snprintf(out, cap, "%d", s.spells.totems ? 1 : 0); break;
        case kSpellAirGlow:   snprintf(out, cap, "%d", s.spells.airGlow ? 1 : 0); break;
        case kSpellSurface:   snprintf(out, cap, "%d", s.spells.surface ? 1 : 0); break;
        case kSpellIncludeBuffs:   snprintf(out, cap, "%d", s.spells.includeBuffs ? 1 : 0); break;
        case kSpellWeaponEnchants: snprintf(out, cap, "%d", s.spells.weaponEnchants ? 1 : 0); break;
        case kSpellGroundAoe:      snprintf(out, cap, "%d", s.spells.groundAoe ? 1 : 0); break;
        case kWaterObjects:        snprintf(out, cap, "%.0f", s.water.objects * 100.0f); break;
        case kWaterObjectsReach:   snprintf(out, cap, "%.0f", s.water.objectsReach); break;
        case kWaterSplit:          snprintf(out, cap, "%d", s.water.splitColour ? 1 : 0); break;
        case kWaterSeaR:           snprintf(out, cap, "%d", static_cast<int>((s.water.seaColour >> 16) & 0xFF)); break;
        case kWaterSeaG:           snprintf(out, cap, "%d", static_cast<int>((s.water.seaColour >> 8) & 0xFF)); break;
        case kWaterSeaB:           snprintf(out, cap, "%d", static_cast<int>(s.water.seaColour & 0xFF)); break;
        case kWaterLakeR:          snprintf(out, cap, "%d", static_cast<int>((s.water.lakeColour >> 16) & 0xFF)); break;
        case kWaterLakeG:          snprintf(out, cap, "%d", static_cast<int>((s.water.lakeColour >> 8) & 0xFF)); break;
        case kWaterLakeB:          snprintf(out, cap, "%d", static_cast<int>(s.water.lakeColour & 0xFF)); break;
        case kHeadlights:          snprintf(out, cap, "%d", s.headlight.enabled ? 1 : 0); break;
        case kHeadlightStrength:   snprintf(out, cap, "%.0f", s.headlight.strength * 100.0f); break;
        case kHeadlightAir:        snprintf(out, cap, "%.0f", s.headlight.air * 100.0f); break;
        case kHeadlightLength:     snprintf(out, cap, "%.0f", s.headlight.length); break;
        case kHeadlightAngle:      snprintf(out, cap, "%.0f", s.headlight.angle); break;
        case kTyndall:             snprintf(out, cap, "%.0f", s.volume.tyndall); break;
        case kLampWalls:           snprintf(out, cap, "%d", s.lamps.walls ? 1 : 0); break;
        case kShadowLowest:        snprintf(out, cap, "%.0f", s.sunShadows.lowest); break;
        case kWind:                snprintf(out, cap, "%d", s.wind.enabled ? 1 : 0); break;
        case kWindStrength:        snprintf(out, cap, "%.0f", s.wind.strength * 100.0f); break;
        case kWindGusts:           snprintf(out, cap, "%.0f", s.wind.gusts * 100.0f); break;
        case kWindStorms:          snprintf(out, cap, "%.0f", s.wind.storms * 100.0f); break;
        case kZoneWater:           snprintf(out, cap, "%d", s.zones.water ? 1 : 0); break;
        case kZoneWaterStrength:   snprintf(out, cap, "%.0f", s.zones.waterStrength * 100.0f); break;
        case kZoneWaves:           snprintf(out, cap, "%d", s.zones.waves ? 1 : 0); break;
        case kZoneClouds:          snprintf(out, cap, "%d", s.zones.clouds ? 1 : 0); break;
#define NATURE_SW_DEF(key, field, sec, iniKey, label) case kNatSw##key: snprintf(out, cap, "%d", s.field ? 1 : 0); break;
        NATURE_SWITCHES(NATURE_SW_DEF)
#undef NATURE_SW_DEF
#define NATURE_PCT_DEF(key, field, sec, iniKey, label, lo, hi) case kNatPct##key: snprintf(out, cap, "%.0f", s.field * 100.0f); break;
        NATURE_PERCENTS(NATURE_PCT_DEF)
#undef NATURE_PCT_DEF
        case kShadowsUnits:   snprintf(out, cap, "%d", s.sunShadows.units ? 1 : 0); break;
        case kShadowsLock:    snprintf(out, cap, "%d", s.sunShadows.lock ? 1 : 0); break;
        case kShadowsTilt:    snprintf(out, cap, "%.0f", s.sunShadows.lockTilt); break;
        // Percentages of the 0..1 values.
        case kShadeTint:      snprintf(out, cap, "%.0f", s.sunShadows.shadeTint * 100.0f); break;
        case kSunTint:        snprintf(out, cap, "%.0f", s.sunShadows.sunTint * 100.0f); break;
        case kLampGlow:       snprintf(out, cap, "%.0f", s.lamps.strength); break;
        case kLampDistance:   snprintf(out, cap, "%.0f", s.lamps.fogReach * 100.0f); break;
        case kNightDarkness:  snprintf(out, cap, "%.0f", s.night.darkness * 100.0f); break;
        case kMoonlight:      snprintf(out, cap, "%.0f", s.night.tint * 100.0f); break;
        case kDaySaturation:  snprintf(out, cap, "%.0f", s.colour.day); break;      // percent already
        case kNightSaturation: snprintf(out, cap, "%.0f", s.colour.night); break;
        case kGameGlow:       snprintf(out, cap, "%.0f", s.colour.gameGlow); break;    // percent already
        case kWetSandReach:   snprintf(out, cap, "%.0f", s.water.wetSandReach); break;   // yards
        case kZoneSaturation: snprintf(out, cap, "%.0f", s.water.zoneSaturation * 100.0f); break;   // percent
        case kRiseFrom:       snprintf(out, cap, "%.0f", s.sunShadows.riseFrom); break;   // degrees
        case kHighest:        snprintf(out, cap, "%.0f", s.sunShadows.highest); break;  // degrees
        case kColour:         snprintf(out, cap, "%d", s.colour.enabled ? 1 : 0); break;
        case kFog:            snprintf(out, cap, "%d", s.fog.enabled ? 1 : 0); break;
        // Ten-thousandths a yard (40 is 0.004), yards, and percentages.
        case kFogDensity:     snprintf(out, cap, "%.0f", s.fog.density * 10000.0f); break;
        case kFogHeight:      snprintf(out, cap, "%.0f", s.fog.height); break;
        case kFogBrightness:  snprintf(out, cap, "%.0f", s.fog.brightness * 100.0f); break;
        case kFogSun:         snprintf(out, cap, "%.0f", s.fog.sunLight * 10.0f); break;
        case kFogLow:         snprintf(out, cap, "%.0f", s.fog.lowGround * 100.0f); break;   // percent
        case kFogWater:       snprintf(out, cap, "%.0f", s.fog.water * 100.0f); break;
        case kFogMorning:     snprintf(out, cap, "%.0f", s.fog.morning * 100.0f); break;
        case kFogLamps:       snprintf(out, cap, "%.0f", s.fog.lampMist * 100.0f); break;
        case kShadowsNight:   snprintf(out, cap, "%.0f", s.sunShadows.night); break;
        case kShadowsUnitStrength: snprintf(out, cap, "%.0f", s.sunShadows.unitStrength); break;
        case kSunGlide:       snprintf(out, cap, "%.0f", s.sun.glide); break;            // seconds
        case kLamps:          snprintf(out, cap, "%d", s.lamps.enabled ? 1 : 0); break;
        case kTorchLight:     snprintf(out, cap, "%.0f", s.lamps.torchLight * 100.0f); break;     // percent
        case kLanternLight:   snprintf(out, cap, "%.0f", s.lamps.lanternLight * 100.0f); break;
        case kIndoorLamps:    snprintf(out, cap, "%.0f", s.lamps.indoors * 100.0f); break;
        case kLampsDay:       snprintf(out, cap, "%.0f", s.lamps.day); break;               // percent already
        case kShadowsBody:    snprintf(out, cap, "%.0f", s.sunShadows.bodyShade); break;    // percent already
        case kFogReach:       snprintf(out, cap, "%.0f", s.fog.reach); break;         // yards
        case kFogSky:         snprintf(out, cap, "%.0f", s.fog.skyDistance); break;
        case kFogPatches:     snprintf(out, cap, "%.0f", s.fog.patchiness * 100.0f); break;
        case kFogWind:        snprintf(out, cap, "%.0f", s.fog.windSpeed * 10.0f); break;   // tenths of a yard a second
        case kFogWindDir:     snprintf(out, cap, "%.0f", fmodf(fmodf(s.fog.windDeg, 360.0f) + 360.0f, 360.0f)); break;
        case kVolumeSteps:    snprintf(out, cap, "%d", s.volume.steps); break;
        case kVolumeDownscale: snprintf(out, cap, "%d", s.volume.downscale); break;
        case kLampMaxLights:  snprintf(out, cap, "%d", s.lamps.maxLights); break;
        case kLampMaxDist:    snprintf(out, cap, "%.0f", s.lamps.maxDistance); break;
        case kShadowRange:    snprintf(out, cap, "%.0f", s.shadow.range); break;
        case kShadowMidRange: snprintf(out, cap, "%.0f", s.shadow.midRange); break;
        case kShadowMinTriangles: snprintf(out, cap, "%d", s.shadow.minTriangles); break;
        case kShadowFarEvery: snprintf(out, cap, "%d", s.shadow.farEvery); break;
        case kRaysPasses:     snprintf(out, cap, "%d", s.rays.passes); break;
        case kVolumeBlur:     snprintf(out, cap, "%d", s.volume.blur ? 1 : 0); break;
        case kVolumeOcclusion: snprintf(out, cap, "%d", s.volume.occlusion ? 1 : 0); break;
        case kVolumeSmooth:   snprintf(out, cap, "%.0f", s.volume.smooth * 100.0f); break;
        case kVolumeLeafShade: snprintf(out, cap, "%.0f", s.volume.leafShade * 100.0f); break;
        case kShadowMidEvery:  snprintf(out, cap, "%d", s.shadow.midEvery); break;
        case kShadowTerrainLeaves: snprintf(out, cap, "%d", s.shadow.terrainLeaves ? 1 : 0); break;
        case kShadowHorizonDepth:  snprintf(out, cap, "%.0f", s.shadow.horizonDepth); break;
        case kAaMode:              snprintf(out, cap, "%d", s.aa.mode); break;
        case kAaQuality:           snprintf(out, cap, "%d", s.aa.quality); break;
        case kAaSharpen:           snprintf(out, cap, "%.0f", s.aa.sharpen * 100.0f); break;
        case kCloudStyle:          snprintf(out, cap, "%d", s.clouds.style); break;
        case kCloudDome:           snprintf(out, cap, "%.0f", s.clouds.dome * 100.0f); break;
        case kCloudCelShading:     snprintf(out, cap, "%d", s.clouds.celShading ? 1 : 0); break;
        case kCloudBandSoftness:   snprintf(out, cap, "%.0f", s.clouds.bandSoftness * 100.0f); break;
        case kCloudRenderScale:    snprintf(out, cap, "%.0f", s.clouds.renderScale * 100.0f); break;
        case kCloudZonePresets:    snprintf(out, cap, "%d", s.clouds.zonePresets ? 1 : 0); break;
        case kCloudDayTrans:      snprintf(out, cap, "%.0f", s.clouds.dayTransparencyAmount * 100.0f); break;
        case kCloudRainDarken:     snprintf(out, cap, "%.0f", s.clouds.rainDarken * 100.0f); break;
        case kCloudTintMix:        snprintf(out, cap, "%.0f", s.clouds.tintMix * 100.0f); break;
        case kCloudEvolve:         snprintf(out, cap, "%.0f", s.clouds.layer1.evolve * 100.0f); break;
        case kCloudDetail:         snprintf(out, cap, "%.0f", s.clouds.layer1.detail * 100.0f); break;
        case kCloudLayer2:         snprintf(out, cap, "%d", s.clouds.layer2.enabled ? 1 : 0); break;
        case kCloudLayer2Cover:    snprintf(out, cap, "%.0f", s.clouds.layer2.coverage * 100.0f); break;
        case kCloudLayer3:         snprintf(out, cap, "%d", s.clouds.layer3.enabled ? 1 : 0); break;
        case kCloudHideOriginal:  snprintf(out, cap, "%d", s.sky.hideOriginalClouds ? 1 : 0); break;
        case kCloudDynamicSun:    snprintf(out, cap, "%d", s.clouds.useDynamicSun ? 1 : 0); break;
        case kCloudColorSource:   snprintf(out, cap, "%d", s.clouds.colorSource); break;
        case kCloudDayEnabled:
        {
            const bool on = s.clouds.dayTransparency < 0 ? (s.clouds.style == 1) : (s.clouds.dayTransparency > 0);
            snprintf(out, cap, "%d", on ? 1 : 0);
            break;
        }
        case kNightDarknessOn:    snprintf(out, cap, "%d", s.night.enabled ? 1 : 0); break;
        case kNightSky:           snprintf(out, cap, "%.0f", s.night.sky * 100.0f); break;          // percent
        case kNightWeatherCompat: snprintf(out, cap, "%d", s.night.weatherCompat ? 1 : 0); break;
        case kNightIndoors:       snprintf(out, cap, "%d", s.night.indoors ? 1 : 0); break;
        case kNightKeepSpells:    snprintf(out, cap, "%.0f", s.night.keepSpells); break;
        case kNightDusk:          snprintf(out, cap, "%.0f", s.night.dusk); break;                  // hour
        case kNightDawn:          snprintf(out, cap, "%.0f", s.night.dawn); break;                  // hour
        case kNightFade:          snprintf(out, cap, "%.0f", s.night.fade * 60.0f); break;          // minutes
#define CLOUD_DEFAULT(key, field, ini, lo, hi) case kCloudExtra##key: snprintf(out, cap, "%.6g", s.field); break;
        CLOUD_FLOAT_CONTROLS(CLOUD_DEFAULT)
#undef CLOUD_DEFAULT
        case kCloudLayer3Cover:    snprintf(out, cap, "%.0f", s.clouds.layer3.coverage * 100.0f); break;
        }
    }

    // The controls laid over a copy of the ini settings. Only a control that has been read counts.
    void Apply(Settings& s, bool applyMaster = true)
    {
        const Slot* c = g_slots;
        if (c[kVolumeStrength].seen) s.volume.strength = Clamp(c[kVolumeStrength].value, 0.0f, 100.0f);
        if (c[kClouds].seen)         s.sky.clouds      = c[kClouds].value != 0.0f;
        if (c[kRays].seen)           s.rays.enabled    = c[kRays].value != 0.0f;
        if (c[kRaysStrength].seen)   s.rays.strength   = Clamp(c[kRaysStrength].value, 0.0f, 100.0f);
        if (c[kNightStrength].seen)  s.night.strength  = Clamp(c[kNightStrength].value, 0.0f, 100.0f);
        if (c[kRaysSoften].seen)     s.rays.soften     = Clamp(c[kRaysSoften].value, 0.0f, 32.0f);
        if (c[kRaysSmooth].seen)     s.rays.smooth     = Clamp(c[kRaysSmooth].value * 0.01f, 0.0f, 0.95f);
        if (c[kShadowResolution].seen)
            s.shadow.size = 512 << static_cast<int>(Clamp(c[kShadowResolution].value, 1.0f, 3.0f) + 0.5f);
        if (c[kShadowSoftness].seen) s.sunShadows.softness = Clamp(c[kShadowSoftness].value, 0.0f, 8.0f);
        if (c[kShadowEvery].seen)    s.shadow.mapEvery = static_cast<int>(Clamp(c[kShadowEvery].value, 1.0f, 8.0f) + 0.5f);
        if (c[kShadowNear].seen)     s.shadow.nearRange = Clamp(c[kShadowNear].value, 0.0f, 200.0f);
        if (c[kSunShadows].seen)     s.sunShadows.enabled = c[kSunShadows].value != 0.0f;
        if (c[kSunShadowStrength].seen) s.sunShadows.strength = Clamp(c[kSunShadowStrength].value, 0.0f, 100.0f);
        if (c[kMaster].seen)         s.master          = c[kMaster].value != 0.0f;
        if (c[kSunlight].seen)       s.sunShadows.sunlight = Clamp(c[kSunlight].value * 0.01f, 0.0f, 0.5f);
        if (c[kTreeShade].seen)      s.sunShadows.leafShade = Clamp(c[kTreeShade].value * 0.01f, 0.0f, 1.0f);
        if (c[kWaveHeight].seen)     s.water.waveHeight = Clamp(c[kWaveHeight].value * 0.1f, 0.0f, 3.0f);
        if (c[kWaveSize].seen)       s.water.waveScale = Clamp(c[kWaveSize].value * 0.01f, 0.25f, 4.0f);
        if (c[kWater].seen)          s.water.enabled   = c[kWater].value != 0.0f;
        if (c[kWaterClarity].seen)   s.water.clarity   = Clamp(c[kWaterClarity].value * 0.01f, 0.1f, 10.0f);
        if (c[kWaterReflect].seen)   s.water.reflection = Clamp(c[kWaterReflect].value * 0.01f, 0.0f, 1.0f);
        if (c[kWaterBend].seen)      s.water.refraction = Clamp(c[kWaterBend].value * 0.005f, 0.0f, 0.5f);
        if (c[kWaterCover].seen)     s.water.cover     = Clamp(c[kWaterCover].value * 0.01f, 0.0f, 1.0f);
        if (c[kWaterWake].seen)      s.water.wake      = Clamp(c[kWaterWake].value * 0.01f, 0.0f, 1.0f);
        if (c[kWaterFoam].seen)      s.water.foam      = Clamp(c[kWaterFoam].value * 0.01f, 0.0f, 1.0f);
        if (c[kWaterSwash].seen)     s.water.swash     = c[kWaterSwash].value > 0.0f ? 1.0f : 0.0f;
        if (c[kWaterGlint].seen)     s.water.glint     = Clamp(c[kWaterGlint].value * 0.01f, 0.0f, 3.0f);
        if (c[kWaterMoonGlint].seen) s.water.moonGlint = Clamp(c[kWaterMoonGlint].value * 0.01f, 0.0f, 3.0f);
        if (c[kWaterGlintSize].seen) s.water.glintSize = Clamp(c[kWaterGlintSize].value * 0.01f, 0.25f, 4.0f);
        if (c[kWaterEdge].seen)      s.water.edgeLine  = Clamp(c[kWaterEdge].value * 0.01f, 0.0f, 1.0f);
        if (c[kWaterEdgeWidth].seen) s.water.edgeWidth = Clamp(c[kWaterEdgeWidth].value * 0.1f, 0.05f, 3.0f);
        if (c[kWaterBright].seen)    s.water.brightness = Clamp(c[kWaterBright].value * 0.01f, 0.25f, 2.0f);
        if (c[kWaterRippleDepth].seen) s.water.rippleDepth = Clamp(c[kWaterRippleDepth].value * 0.01f, 0.0f, 4.0f);
        if (c[kWaterRippleMoving].seen) s.water.rippleDepthMoving = Clamp(c[kWaterRippleMoving].value * 0.01f, 0.0f, 4.0f);
        if (c[kWaterSpread].seen)    s.water.rippleSpread = Clamp(c[kWaterSpread].value * 0.01f, 0.1f, 3.0f);
        if (c[kWaterSpreadMoving].seen) s.water.rippleSpreadMoving = Clamp(c[kWaterSpreadMoving].value * 0.01f, 0.1f, 3.0f);
        if (c[kFoamDrawn].seen)      s.water.foamDrawn = c[kFoamDrawn].value != 0.0f;
        if (c[kFoamSize].seen)       s.water.foamCell  = Clamp(c[kFoamSize].value * 0.1f, 0.2f, 4.0f);
        if (c[kFoamReach].seen)      s.water.foamLife  = Clamp(c[kFoamReach].value * 0.1f, 0.5f, 10.0f);
        if (c[kOpenFoam].seen)       s.water.openFoam  = c[kOpenFoam].value != 0.0f;
        if (c[kOpenFoamAmount].seen) s.water.whitecaps = Clamp(c[kOpenFoamAmount].value * 0.01f, 0.0f, 1.0f);
        if (c[kFoamEdge].seen)       s.water.foamEdge  = Clamp(c[kFoamEdge].value * 0.01f, 0.0f, 0.9f);
        if (c[kWakeFoam].seen)       s.water.wakeFoam  = Clamp(c[kWakeFoam].value * 0.01f, 0.0f, 1.0f);
        if (c[kObjectFoam].seen)     s.water.objectFoam = Clamp(c[kObjectFoam].value * 0.01f, 0.0f, 1.0f);
        if (c[kObjectFoamWidth].seen) s.water.objectFoamWidth = Clamp(c[kObjectFoamWidth].value * 0.1f, 0.2f, 3.0f);
        if (c[kLakeSwash].seen)      s.water.lakeSwash = Clamp(c[kLakeSwash].value * 0.01f, 0.0f, 1.0f);
        if (c[kLakeFoam].seen)       s.water.lakeFoam  = Clamp(c[kLakeFoam].value * 0.01f, 0.0f, 1.0f);
        if (c[kLakeWaves].seen)      s.water.lakeWaves = Clamp(c[kLakeWaves].value * 0.01f, 0.0f, 1.0f);
        if (c[kRainOnWater].seen)    s.water.rain      = Clamp(c[kRainOnWater].value * 0.01f, 0.0f, 2.0f);
        if (c[kLighthouses].seen)    s.lighthouse.enabled = c[kLighthouses].value != 0.0f;
        if (c[kLighthouseBeam].seen) s.lighthouse.beam = Clamp(c[kLighthouseBeam].value * 0.01f, 0.0f, 1.0f);
        if (c[kLhBeacon].seen)       s.lighthouse.beacon = Clamp(c[kLhBeacon].value * 0.01f, 0.0f, 3.0f);
        if (c[kLhLength].seen)       s.lighthouse.beamLength = Clamp(c[kLhLength].value, 10.0f, 2000.0f);
        if (c[kLhWidth].seen)        s.lighthouse.beamWidth = Clamp(c[kLhWidth].value * 0.1f, 0.05f, 10.0f);
        if (c[kLhSpread].seen)       s.lighthouse.beamSpread = Clamp(c[kLhSpread].value * 0.001f, 0.0f, 0.5f);
        if (c[kLhSpeed].seen)        s.lighthouse.beamSpeed = Clamp(c[kLhSpeed].value, 1.0f, 120.0f);
        if (c[kLhTwo].seen)          s.lighthouse.beamCount = c[kLhTwo].value != 0.0f ? 2 : 1;
        if (c[kLhGlint].seen)        s.lighthouse.glint = Clamp(c[kLhGlint].value * 0.01f, 0.0f, 3.0f);
        if (c[kLhFace].seen)         s.lighthouse.faceStrength = Clamp(c[kLhFace].value * 0.01f, 0.0f, 4.0f);
        if (c[kLhTilt].seen)         s.lighthouse.faceTilt = Clamp(c[kLhTilt].value * 0.001f, 0.0f, 0.3f);
        if (c[kLhSoft].seen)         s.lighthouse.faceSoft = Clamp(c[kLhSoft].value * 0.001f, 0.005f, 0.3f);
        if (c[kLhWaterWidth].seen)   s.lighthouse.waterWidth = Clamp(c[kLhWaterWidth].value * 0.01f, 0.25f, 4.0f);
        if (c[kRainDarkness].seen)   s.night.rain = Clamp(c[kRainDarkness].value * 0.01f, 0.0f, 1.0f);
        if (c[kShipWake].seen)       s.water.shipWake = Clamp(c[kShipWake].value, 0.0f, 20.0f);
        if (c[kShipForward].seen)    s.water.shipWakeForward = Clamp(c[kShipForward].value, 0.0f, 60.0f);
        if (c[kShipDepth].seen)      s.water.shipWakeDepth = Clamp(c[kShipDepth].value * 0.01f, 0.0f, 6.0f);
        if (c[kShadowWater].seen)    s.sunShadows.water = Clamp(c[kShadowWater].value * 0.01f, 0.0f, 1.0f);
        if (c[kWetSand].seen)        s.water.wetSand   = Clamp(c[kWetSand].value * 0.01f, 0.0f, 1.0f);
        if (c[kLhReach].seen)        s.lighthouse.reach = Clamp(c[kLhReach].value, 50.0f, 1500.0f);
        if (c[kGrass].seen)          s.grass.enabled = c[kGrass].value != 0.0f;
        if (c[kGrassWind].seen)      s.grass.scale = Clamp(c[kGrassWind].value * 0.01f, 0.0f, 5.0f);
        if (c[kGrassSpeed].seen)     s.grass.speed = Clamp(c[kGrassSpeed].value * 0.1f, 0.0f, 20.0f);
        if (c[kGrassLean].seen)      s.grass.lean = Clamp(c[kGrassLean].value * 0.01f, -2.0f, 2.0f);
        if (c[kGrassWave].seen)      s.grass.wavelength = Clamp(c[kGrassWave].value, 0.5f, 200.0f);
        if (c[kGrassWindDir].seen)   s.grass.directionDeg = Clamp(c[kGrassWindDir].value, 0.0f, 360.0f);
        if (c[kGrassParting].seen)   s.grass.forceCenter = Clamp(c[kGrassParting].value * 0.01f, 0.0f, 3.0f);
        if (c[kGrassRadius].seen)    s.grass.radius = Clamp(c[kGrassRadius].value * 0.1f, 0.1f, 20.0f);
        if (c[kHotkeys].seen)        s.hotkeys = c[kHotkeys].value != 0.0f;
        if (c[kWaterSunset].seen)    s.water.sunset = Clamp(c[kWaterSunset].value * 0.01f, 0.0f, 3.0f);
        if (c[kFogToward].seen)      s.fog.toward = Clamp(c[kFogToward].value * 0.01f, 0.0f, 0.9f);
        if (c[kFogHorizon].seen)     s.fog.horizonGlow = Clamp(c[kFogHorizon].value * 0.01f, 0.0f, 2.0f);
        if (c[kFoliageRadius].seen)  s.sunShadows.foliageRadius = Clamp(c[kFoliageRadius].value * 0.1f, 0.0f, 10.0f);
        if (c[kFoliageEdge].seen)    s.sunShadows.foliageEdge = Clamp(c[kFoliageEdge].value * 0.01f, 0.0f, 0.5f);
        if (c[kFoliageSlack].seen)   s.sunShadows.foliageSlack = Clamp(c[kFoliageSlack].value * 0.1f, 0.0f, 10.0f);
        if (c[kFoliageUnits].seen)   s.sunShadows.foliageUnits = Clamp(c[kFoliageUnits].value * 0.01f, 0.0f, 1.0f);
        if (c[kCloudCover].seen)
        {
            s.clouds.cover = Clamp(c[kCloudCover].value * 0.01f, 0.0f, 1.0f);
        }
        if (c[kCloudShapes].seen)    s.clouds.shapes = Clamp(c[kCloudShapes].value, 0.0f, 100.0f);
        if (c[kCloudSoftness].seen)  s.clouds.softness = Clamp(c[kCloudSoftness].value * 0.01f, 0.05f, 1.0f);
        if (c[kCloudBillows].seen)   s.clouds.erode = Clamp(c[kCloudBillows].value * 0.01f, 0.0f, 1.0f);
        if (c[kCloudClearing].seen)  s.clouds.clearing = Clamp(c[kCloudClearing].value * 0.01f, 0.0f, 1.0f);
        if (c[kCloudSpeed].seen)     s.clouds.windSpeed = Clamp(c[kCloudSpeed].value, 0.0f, 500.0f);
        if (c[kCloudTransition].seen)  s.clouds.transitionTime = Clamp(c[kCloudTransition].value, 1.0f, 120.0f);
        if (c[kCloudScale].seen)     s.clouds.scale = Clamp(c[kCloudScale].value, 200.0f, 50000.0f);
        if (c[kCloudLayerSoftness].seen) s.clouds.layerSoftness = Clamp(c[kCloudLayerSoftness].value * 0.01f, 0.0f, 1.0f);
        if (c[kCloudCutoutWidth].seen) s.clouds.cutoutWidth = Clamp(c[kCloudCutoutWidth].value * 0.01f, 0.0f, 1.0f);
        if (c[kCloudShapeSize].seen) s.clouds.shapeSize = Clamp(c[kCloudShapeSize].value * 0.5f, 50.0f, 5000.0f);
        if (c[kCloudReshape].seen)   s.clouds.reshape = Clamp(c[kCloudReshape].value * 0.01f, 0.0f, 1.0f);
        if (c[kCloudPuffiness].seen) s.clouds.puffiness = Clamp(c[kCloudPuffiness].value * 0.01f, 0.0f, 1.0f);
        if (c[kCloudShapesOn].seen)  s.clouds.shapesOn = c[kCloudShapesOn].value != 0.0f;
        if (c[kJumpRipple].seen)     s.water.jumpRipple = Clamp(c[kJumpRipple].value * 0.01f, 0.0f, 6.0f);
        if (c[kWaterSwashHeight].seen) s.water.swashHeight = Clamp(c[kWaterSwashHeight].value * 0.01f, 0.0f, 1.0f);
        if (c[kWaterSwashLength].seen) s.water.swashLength = Clamp(c[kWaterSwashLength].value, 5.0f, 200.0f);
        if (c[kWaterSwashSpeed].seen)  s.water.swashSpeed  = Clamp(c[kWaterSwashSpeed].value * 0.01f, 0.1f, 4.0f);
        if (c[kVolumeDensity].seen)  s.volume.density  = Clamp(c[kVolumeDensity].value * 0.001f, 0.0f, 1.0f);
        if (c[kVolumeDistance].seen) s.volume.maxDistance = Clamp(c[kVolumeDistance].value, 1.0f, 1000.0f);
        if (c[kVolumeDirection].seen) s.volume.anisotropy = Clamp(c[kVolumeDirection].value * 0.001f, 0.0f, 0.95f);
        if (c[kShadowsWorld].seen)   s.sunShadows.world = c[kShadowsWorld].value != 0.0f;
        if (c[kShadowsTerrain].seen)   s.sunShadows.worldTerrain   = c[kShadowsTerrain].value != 0.0f;
        if (c[kShadowsBuildings].seen) s.sunShadows.worldBuildings = c[kShadowsBuildings].value != 0.0f;
        if (c[kShadowsTrees].seen)     s.sunShadows.worldTrees     = c[kShadowsTrees].value != 0.0f;
        if (c[kShadowsDoodads].seen)   s.sunShadows.worldDoodads   = c[kShadowsDoodads].value != 0.0f;
        if (c[kBrazierLight].seen)     s.lamps.brazierLight  = Clamp(c[kBrazierLight].value * 0.01f, 0.0f, 2.0f);
        if (c[kCampfireLight].seen)    s.lamps.campfireLight = Clamp(c[kCampfireLight].value * 0.01f, 0.0f, 2.0f);
        if (c[kCarriedLight].seen)     s.lamps.carriedLight  = Clamp(c[kCarriedLight].value * 0.01f, 0.0f, 2.0f);
        if (c[kTerrainLights].seen)    s.lamps.terrainLights = c[kTerrainLights].value != 0.0f;
        if (c[kGameTerrainShadows].seen) s.sunShadows.gameTerrainShadows = c[kGameTerrainShadows].value != 0.0f;
        if (c[kAOEnabled].seen)  s.sunShadows.aoEnabled  = c[kAOEnabled].value != 0.0f;
        if (c[kAOStrength].seen) s.sunShadows.aoStrength = Clamp(c[kAOStrength].value, 0.0f, 200.0f);
        if (c[kAORadius].seen)   s.sunShadows.aoRadius   = Clamp(c[kAORadius].value, 0.1f, 5.0f);
        if (c[kAOBias].seen)     s.sunShadows.aoBias     = Clamp(c[kAOBias].value, 0.0f, 0.5f);
        if (c[kAODistance].seen) s.sunShadows.aoDistance = Clamp(c[kAODistance].value, 5.0f, 150.0f);
        if (c[kAOQuality].seen)  s.sunShadows.aoQuality  = static_cast<int>(Clamp(c[kAOQuality].value, 1.0f, 3.0f) + 0.5f);
        if (c[kSpells].seen)         s.spells.enabled     = c[kSpells].value != 0.0f;
        if (c[kSpellQuality].seen)
        {
            s.spells.quality = static_cast<int>(Clamp(c[kSpellQuality].value, 1.0f, 3.0f) + 0.5f);
            if (c[kSpellQuality].changeSeq > 0)
            {
                if (s.spells.quality <= 1)
                {
                    s.spells.maxLights = 4;
                    s.spells.airGlow   = false;
                }
                else if (s.spells.quality == 2)
                {
                    s.spells.maxLights = 6;
                    s.spells.airGlow   = false;
                }
                else
                {
                    s.spells.maxLights = 8;
                    s.spells.airGlow   = true;
                }
            }
        }
        if (c[kSpellIntensity].seen) s.spells.intensity   = Clamp(c[kSpellIntensity].value, 0.0f, 200.0f);
        if (c[kSpellRadius].seen)    s.spells.radiusScale = Clamp(c[kSpellRadius].value, 0.0f, 200.0f);
        if (c[kSpellMaxLights].seen &&
            (!c[kSpellQuality].seen || c[kSpellQuality].changeSeq == 0 ||
             c[kSpellMaxLights].changeSeq > c[kSpellQuality].changeSeq))
            s.spells.maxLights = static_cast<int>(Clamp(c[kSpellMaxLights].value, 1.0f, 16.0f) + 0.5f);
        if (c[kSpellCasting].seen)     s.spells.casting     = c[kSpellCasting].value != 0.0f;
        if (c[kSpellProjectiles].seen) s.spells.projectiles = c[kSpellProjectiles].value != 0.0f;
        if (c[kSpellAuras].seen)     s.spells.auras       = c[kSpellAuras].value != 0.0f;
        if (c[kSpellTotems].seen)    s.spells.totems      = c[kSpellTotems].value != 0.0f;
        if (c[kSpellAirGlow].seen &&
            (!c[kSpellQuality].seen || c[kSpellQuality].changeSeq == 0 ||
             c[kSpellAirGlow].changeSeq > c[kSpellQuality].changeSeq))
            s.spells.airGlow = c[kSpellAirGlow].value != 0.0f;
        if (c[kSpellSurface].seen)   s.spells.surface     = c[kSpellSurface].value != 0.0f;
        if (c[kSpellIncludeBuffs].seen)   s.spells.includeBuffs   = c[kSpellIncludeBuffs].value != 0.0f;
        if (c[kSpellWeaponEnchants].seen) s.spells.weaponEnchants = c[kSpellWeaponEnchants].value != 0.0f;
        if (c[kSpellGroundAoe].seen)      s.spells.groundAoe      = c[kSpellGroundAoe].value != 0.0f;
        if (c[kWaterObjects].seen)        s.water.objects         = Clamp(c[kWaterObjects].value * 0.01f, 0.0f, 1.0f);
        if (c[kWaterObjectsReach].seen)   s.water.objectsReach    = Clamp(c[kWaterObjectsReach].value, 50.0f, 2000.0f);
        if (c[kWaterSplit].seen)          s.water.splitColour     = c[kWaterSplit].value != 0.0f;
        if (c[kWaterSeaR].seen || c[kWaterSeaG].seen || c[kWaterSeaB].seen)
        {
            const DWORD r = static_cast<DWORD>(Clamp(c[kWaterSeaR].seen ? c[kWaterSeaR].value : static_cast<float>((s.water.seaColour >> 16) & 0xFF), 0.0f, 255.0f) + 0.5f);
            const DWORD g = static_cast<DWORD>(Clamp(c[kWaterSeaG].seen ? c[kWaterSeaG].value : static_cast<float>((s.water.seaColour >> 8) & 0xFF), 0.0f, 255.0f) + 0.5f);
            const DWORD b = static_cast<DWORD>(Clamp(c[kWaterSeaB].seen ? c[kWaterSeaB].value : static_cast<float>(s.water.seaColour & 0xFF), 0.0f, 255.0f) + 0.5f);
            s.water.seaColour = (r << 16) | (g << 8) | b;
        }
        if (c[kWaterLakeR].seen || c[kWaterLakeG].seen || c[kWaterLakeB].seen)
        {
            const DWORD r = static_cast<DWORD>(Clamp(c[kWaterLakeR].seen ? c[kWaterLakeR].value : static_cast<float>((s.water.lakeColour >> 16) & 0xFF), 0.0f, 255.0f) + 0.5f);
            const DWORD g = static_cast<DWORD>(Clamp(c[kWaterLakeG].seen ? c[kWaterLakeG].value : static_cast<float>((s.water.lakeColour >> 8) & 0xFF), 0.0f, 255.0f) + 0.5f);
            const DWORD b = static_cast<DWORD>(Clamp(c[kWaterLakeB].seen ? c[kWaterLakeB].value : static_cast<float>(s.water.lakeColour & 0xFF), 0.0f, 255.0f) + 0.5f);
            s.water.lakeColour = (r << 16) | (g << 8) | b;
        }
        if (c[kHeadlights].seen)          s.headlight.enabled     = c[kHeadlights].value != 0.0f;
        if (c[kHeadlightStrength].seen)   s.headlight.strength    = Clamp(c[kHeadlightStrength].value * 0.01f, 0.0f, 3.0f);
        if (c[kHeadlightAir].seen)        s.headlight.air         = Clamp(c[kHeadlightAir].value * 0.01f, 0.0f, 3.0f);
        if (c[kHeadlightLength].seen)     s.headlight.length      = Clamp(c[kHeadlightLength].value, 5.0f, 200.0f);
        if (c[kHeadlightAngle].seen)      s.headlight.angle       = Clamp(c[kHeadlightAngle].value, 3.0f, 45.0f);
        if (c[kTyndall].seen)             s.volume.tyndall        = Clamp(c[kTyndall].value, 0.0f, 300.0f);
        if (c[kLampWalls].seen)           s.lamps.walls           = c[kLampWalls].value != 0.0f;
        if (c[kShadowLowest].seen)        s.sunShadows.lowest     = Clamp(c[kShadowLowest].value, 0.0f, 60.0f);
        if (c[kWind].seen)                s.wind.enabled          = c[kWind].value != 0.0f;
        if (c[kWindStrength].seen)        s.wind.strength         = Clamp(c[kWindStrength].value * 0.01f, 0.0f, 3.0f);
        if (c[kWindGusts].seen)           s.wind.gusts            = Clamp(c[kWindGusts].value * 0.01f, 0.0f, 1.0f);
        if (c[kWindStorms].seen)          s.wind.storms           = Clamp(c[kWindStorms].value * 0.01f, 0.0f, 2.0f);
        if (c[kZoneWater].seen)           s.zones.water           = c[kZoneWater].value != 0.0f;
        if (c[kZoneWaterStrength].seen)   s.zones.waterStrength   = Clamp(c[kZoneWaterStrength].value * 0.01f, 0.0f, 1.0f);
        if (c[kZoneWaves].seen)           s.zones.waves           = c[kZoneWaves].value != 0.0f;
        if (c[kZoneClouds].seen)          s.zones.clouds          = c[kZoneClouds].value != 0.0f;
#define NATURE_SW_APP(key, field, sec, iniKey, label) if (c[kNatSw##key].seen) s.field = c[kNatSw##key].value != 0.0f;
        NATURE_SWITCHES(NATURE_SW_APP)
#undef NATURE_SW_APP
#define NATURE_PCT_APP(key, field, sec, iniKey, label, lo, hi) if (c[kNatPct##key].seen) s.field = Clamp(c[kNatPct##key].value * 0.01f, lo, hi);
        NATURE_PERCENTS(NATURE_PCT_APP)
#undef NATURE_PCT_APP
        if (c[kShadowsUnits].seen)   s.sunShadows.units = c[kShadowsUnits].value != 0.0f;
        if (c[kShadowsLock].seen)    s.sunShadows.lock  = c[kShadowsLock].value != 0.0f;
        if (c[kShadowsTilt].seen)    s.sunShadows.lockTilt = Clamp(c[kShadowsTilt].value, 0.0f, 80.0f);
        if (c[kShadeTint].seen)      s.sunShadows.shadeTint = Clamp(c[kShadeTint].value * 0.01f, 0.0f, 1.0f);
        if (c[kSunTint].seen)        s.sunShadows.sunTint   = Clamp(c[kSunTint].value * 0.01f, 0.0f, 1.0f);
        if (c[kLampGlow].seen)       s.lamps.strength = Clamp(c[kLampGlow].value, 0.0f, 100.0f);
        if (c[kLampDistance].seen)   s.lamps.fogReach = Clamp(c[kLampDistance].value * 0.01f, 0.5f, 4.0f);
        if (c[kNightDarkness].seen)  s.night.darkness = Clamp(c[kNightDarkness].value * 0.01f, 0.0f, 1.0f);
        if (c[kNightDarknessOn].seen) s.night.enabled = c[kNightDarknessOn].value != 0.0f;
        if (c[kNightSky].seen)       s.night.sky      = Clamp(c[kNightSky].value * 0.01f, 0.0f, 1.0f);
        if (c[kNightWeatherCompat].seen) s.night.weatherCompat = c[kNightWeatherCompat].value != 0.0f;
        if (c[kNightIndoors].seen)   s.night.indoors  = c[kNightIndoors].value != 0.0f;
        if (c[kNightKeepSpells].seen)
        {
            s.night.keepSpells = Clamp(c[kNightKeepSpells].value, 0.0f, 100.0f);
            s.spellabove.enabled = s.night.keepSpells > 0.0f;
        }
        // Enforce mutual exclusivity AFTER all overrides including kNightKeepSpells (last writer wins via changeSeq).
        if (s.fog.spells && s.spellabove.enabled)
        {
            if (c[kNightKeepSpells].changeSeq > c[kNatSwSpellFog].changeSeq)
                s.fog.spells = false;
            else
                s.spellabove.enabled = false;
        }
        if (s.water.splitColour && s.zones.water)
        {
            if (c[kZoneWater].changeSeq > c[kWaterSplit].changeSeq)
                s.water.splitColour = false;
            else
                s.zones.water = false;
        }
        if (c[kNightDusk].seen)      s.night.dusk     = Clamp(c[kNightDusk].value, 0.0f, 24.0f);
        if (c[kNightDawn].seen)      s.night.dawn     = Clamp(c[kNightDawn].value, 0.0f, 24.0f);
        if (c[kNightFade].seen)      s.night.fade     = Clamp(c[kNightFade].value / 60.0f, 0.0f, 6.0f);
        if (c[kMoonlight].seen)      s.night.tint     = Clamp(c[kMoonlight].value * 0.01f, 0.0f, 1.0f);
        if (c[kDaySaturation].seen)  s.colour.day     = Clamp(c[kDaySaturation].value, 0.0f, 200.0f);
        if (c[kNightSaturation].seen) s.colour.night  = Clamp(c[kNightSaturation].value, 0.0f, 200.0f);
        if (c[kGameGlow].seen)        s.colour.gameGlow = Clamp(c[kGameGlow].value, 0.0f, 200.0f);
        if (c[kWetSandReach].seen)    s.water.wetSandReach = Clamp(c[kWetSandReach].value, 20.0f, 300.0f);
        if (c[kZoneSaturation].seen)  s.water.zoneSaturation = Clamp(c[kZoneSaturation].value * 0.01f, 0.0f, 3.0f);
        if (c[kRiseFrom].seen)        s.sunShadows.riseFrom = Clamp(c[kRiseFrom].value, 0.0f, 60.0f);
        if (c[kHighest].seen)         s.sunShadows.highest = Clamp(c[kHighest].value, 10.0f, 89.0f);
        if (c[kColour].seen)         s.colour.enabled = c[kColour].value != 0.0f;
        if (c[kFog].seen)            s.fog.enabled    = c[kFog].value != 0.0f;
        if (c[kFogDensity].seen)     s.fog.density    = Clamp(c[kFogDensity].value * 0.0001f, 0.0f, 0.1f);
        if (c[kFogHeight].seen)      s.fog.height     = Clamp(c[kFogHeight].value, 1.0f, 2000.0f);
        if (c[kFogBrightness].seen)  s.fog.brightness = Clamp(c[kFogBrightness].value * 0.01f, 0.0f, 4.0f);
        if (c[kFogSun].seen)         s.fog.sunLight   = Clamp(c[kFogSun].value * 0.1f, 0.0f, 50.0f);
        if (c[kFogLow].seen)         s.fog.lowGround  = Clamp(c[kFogLow].value * 0.01f, 0.0f, 10.0f);
        if (c[kFogWater].seen)       s.fog.water      = Clamp(c[kFogWater].value * 0.01f, 0.0f, 10.0f);
        if (c[kFogMorning].seen)     s.fog.morning    = Clamp(c[kFogMorning].value * 0.01f, 0.0f, 10.0f);
        if (c[kFogLamps].seen)       s.fog.lampMist   = Clamp(c[kFogLamps].value * 0.01f, 0.0f, 10.0f);
        if (c[kShadowsNight].seen)   s.sunShadows.night = Clamp(c[kShadowsNight].value, 0.0f, 100.0f);
        if (c[kShadowsUnitStrength].seen)
            s.sunShadows.unitStrength = Clamp(c[kShadowsUnitStrength].value, 0.0f, 100.0f);
        if (c[kSunGlide].seen)       s.sun.glide = Clamp(c[kSunGlide].value, 0.0f, 60.0f);
        if (c[kLamps].seen)          s.lamps.enabled = c[kLamps].value != 0.0f;
        if (c[kTorchLight].seen)     s.lamps.torchLight = Clamp(c[kTorchLight].value * 0.01f, 0.0f, 2.0f);
        if (c[kLanternLight].seen)   s.lamps.lanternLight = Clamp(c[kLanternLight].value * 0.01f, 0.0f, 2.0f);
        if (c[kIndoorLamps].seen)    s.lamps.indoors = Clamp(c[kIndoorLamps].value * 0.01f, 0.0f, 1.0f);
        if (c[kLampsDay].seen)       s.lamps.day = Clamp(c[kLampsDay].value, 0.0f, 100.0f);
        if (c[kShadowsBody].seen)    s.sunShadows.bodyShade = Clamp(c[kShadowsBody].value, 0.0f, 100.0f);
        if (c[kFogReach].seen)       s.fog.reach      = Clamp(c[kFogReach].value, 20.0f, 5000.0f);
        if (c[kFogSky].seen)         s.fog.skyDistance = Clamp(c[kFogSky].value, 0.0f, 5000.0f);
        if (c[kFogPatches].seen)     s.fog.patchiness = Clamp(c[kFogPatches].value * 0.01f, 0.0f, 1.0f);
        if (c[kFogWind].seen)        s.fog.windSpeed  = Clamp(c[kFogWind].value * 0.1f, 0.0f, 50.0f);
        if (c[kFogWindDir].seen)     s.fog.windDeg    = Clamp(c[kFogWindDir].value, 0.0f, 360.0f);
        if (c[kDebugView].seen)
        {
            const int v = static_cast<int>(Clamp(c[kDebugView].value, 0.0f, kDebugViewCount - 1.0f) + 0.5f);
            if (v > 0)
            {
                const DebugViewInfo& d = kDebugViews[v];
                s.volume.debug     = d.volume;
                s.sunShadows.debug = d.sunShadows;
                s.lamps.debug      = d.lamps;
                s.rays.debugView   = d.rays;
                s.fog.debug        = d.fog;
                s.water.debug      = d.water;
                s.grass.debug      = d.grass;
                s.clouds.debug     = d.clouds;
                s.sun.debug        = d.sun;
            }
            if (v != g_debugViewLogged)
            {
                g_debugViewLogged = v;
                Log("--- debug view %d: %s ---", v, v > 0 ? kDebugViews[v].name : "off (the ini's debug values apply)");
            }
        }
        if (c[kVolumeQuality].seen)  s.volume.quality  = static_cast<int>(Clamp(c[kVolumeQuality].value, 1.0f, 3.0f) + 0.5f);

        // One tick box for the light, so it turns on what the light needs. Off, the depth buffer and the
        // shadow map go back to what the ini says.
        if (c[kVolume].seen)
        {
            const bool on = c[kVolume].value != 0.0f;
            s.volume.enabled = on;
            if (on)
                s.depth.enabled = s.shadow.enabled = true;
        }
        // The fog reads the depth buffer, and draws without the light since 2026-10-02.
        if (c[kFog].seen && c[kFog].value != 0.0f)
            s.depth.enabled = true;

        // Last: the quality level replaces the values it covers, whichever of the ini and the controls
        // set it.
        ApplyVolumeQuality(s);

        // Extended performance and scalability overrides:
        if (c[kLampMaxLights].seen)     s.lamps.maxLights = static_cast<int>(Clamp(c[kLampMaxLights].value, 1.0f, 32.0f) + 0.5f);
        if (c[kLampMaxDist].seen)       s.lamps.maxDistance = Clamp(c[kLampMaxDist].value, 5.0f, 1000.0f);
        if (c[kShadowRange].seen)       s.shadow.range = Clamp(c[kShadowRange].value, 5.0f, 1000.0f);
        if (c[kShadowMidRange].seen)    s.shadow.midRange = Clamp(c[kShadowMidRange].value, 0.0f, 250.0f);
        if (c[kShadowMinTriangles].seen) s.shadow.minTriangles = static_cast<int>(Clamp(c[kShadowMinTriangles].value, 0.0f, 2000.0f) + 0.5f);
        if (c[kShadowFarEvery].seen)    s.shadow.farEvery = static_cast<int>(Clamp(c[kShadowFarEvery].value, 1.0f, 8.0f) + 0.5f);
        if (c[kRaysPasses].seen)        s.rays.passes = static_cast<int>(Clamp(c[kRaysPasses].value, 1.0f, 3.0f) + 0.5f);

        // User explicit steps / downscale overrides: apply when Quality is High (3) or when
        // the user explicitly moved the individual slider more recently than the Quality preset.
        if (c[kVolumeSteps].seen &&
            (s.volume.quality >= 3 || (c[kVolumeSteps].changeSeq > 0 && c[kVolumeSteps].changeSeq > c[kVolumeQuality].changeSeq)))
            s.volume.steps = static_cast<int>(Clamp(c[kVolumeSteps].value, 8.0f, 128.0f) + 0.5f);
        if (c[kVolumeDownscale].seen &&
            (s.volume.quality >= 3 || (c[kVolumeDownscale].changeSeq > 0 && c[kVolumeDownscale].changeSeq > c[kVolumeQuality].changeSeq)))
            s.volume.downscale = static_cast<int>(Clamp(c[kVolumeDownscale].value, 1.0f, 8.0f) + 0.5f);
        if (c[kVolumeBlur].seen)        s.volume.blur = (c[kVolumeBlur].value != 0.0f);
        if (c[kVolumeOcclusion].seen)   s.volume.occlusion = (c[kVolumeOcclusion].value != 0.0f);
        if (c[kVolumeSmooth].seen)      s.volume.smooth = Clamp(c[kVolumeSmooth].value * 0.01f, 0.0f, 0.95f);
        if (c[kVolumeLeafShade].seen)   s.volume.leafShade = Clamp(c[kVolumeLeafShade].value * 0.01f, 0.0f, 1.0f);
        if (c[kShadowMidEvery].seen)      s.shadow.midEvery = static_cast<int>(Clamp(c[kShadowMidEvery].value, 1.0f, 8.0f) + 0.5f);
        if (c[kShadowTerrainLeaves].seen) s.shadow.terrainLeaves = (c[kShadowTerrainLeaves].value != 0.0f);
        if (c[kShadowHorizonDepth].seen)  s.shadow.horizonDepth = Clamp(c[kShadowHorizonDepth].value, 0.0f, 5000.0f);
        if (c[kAaMode].seen)              s.aa.mode = static_cast<int>(Clamp(c[kAaMode].value, 0.0f, 2.0f) + 0.5f);
        if (c[kAaQuality].seen)           s.aa.quality = static_cast<int>(Clamp(c[kAaQuality].value, 1.0f, 3.0f) + 0.5f);
        if (c[kAaSharpen].seen)           s.aa.sharpen = Clamp(c[kAaSharpen].value * 0.01f, 0.0f, 1.0f);
        if (c[kCloudStyle].seen)          s.clouds.style = static_cast<int>(Clamp(c[kCloudStyle].value, 0.0f, 2.0f) + 0.5f);
        if (c[kCloudDome].seen)
        {
            s.clouds.dome = Clamp(c[kCloudDome].value * 0.01f, 0.0f, 2.0f);
        }
        if (c[kCloudCelShading].seen)     s.clouds.celShading = (c[kCloudCelShading].value != 0.0f);
        if (c[kCloudBandSoftness].seen)
        {
            s.clouds.bandSoftness = Clamp(c[kCloudBandSoftness].value * 0.01f, 0.005f, 0.5f);
        }
        if (c[kCloudRenderScale].seen)    s.clouds.renderScale = Clamp(c[kCloudRenderScale].value * 0.01f, 0.25f, 1.0f);
        if (c[kCloudZonePresets].seen)    s.clouds.zonePresets = (c[kCloudZonePresets].value != 0.0f);
        if (c[kCloudDayTrans].seen)
        {
            const float amt = Clamp(c[kCloudDayTrans].value * 0.01f, 0.0f, 1.0f);
            s.clouds.dayTransparencyAmount = amt;
        }
        if (c[kCloudRainDarken].seen)     s.clouds.rainDarken = Clamp(c[kCloudRainDarken].value * 0.01f, 0.0f, 1.0f);
        if (c[kCloudTintMix].seen)        s.clouds.tintMix = Clamp(c[kCloudTintMix].value * 0.01f, 0.0f, 2.0f);
        if (c[kCloudEvolve].seen)         s.clouds.layer1.evolve = Clamp(c[kCloudEvolve].value * 0.01f, 0.0f, 5.0f);
        if (c[kCloudDetail].seen)         s.clouds.layer1.detail = Clamp(c[kCloudDetail].value * 0.01f, 0.0f, 5.0f);
        if (c[kCloudLayer2].seen)         s.clouds.layer2.enabled = (c[kCloudLayer2].value != 0.0f);
        if (c[kCloudLayer2Cover].seen)    s.clouds.layer2.coverage = Clamp(c[kCloudLayer2Cover].value * 0.01f, 0.0f, 1.0f);
        if (c[kCloudLayer3].seen)         s.clouds.layer3.enabled = (c[kCloudLayer3].value != 0.0f);
        if (c[kCloudLayer3Cover].seen)    s.clouds.layer3.coverage = Clamp(c[kCloudLayer3Cover].value * 0.01f, 0.0f, 1.0f);

        if (c[kCloudColorSource].seen)
            s.clouds.colorSource = static_cast<int>(Clamp(c[kCloudColorSource].value, 0.0f, 6.0f) + 0.5f);
        if (c[kCloudHideOriginal].seen) s.sky.hideOriginalClouds = (c[kCloudHideOriginal].value != 0.0f);
        if (c[kCloudDynamicSun].seen)   s.clouds.useDynamicSun = (c[kCloudDynamicSun].value != 0.0f);
        if (c[kCloudDayEnabled].seen)
        {
            const bool effectiveDayTrans = s.clouds.dayTransparency < 0
                ? (s.clouds.style == 1)
                : (s.clouds.dayTransparency > 0);
            if ((c[kCloudDayEnabled].value != 0.0f) != effectiveDayTrans)
                s.clouds.dayTransparency = c[kCloudDayEnabled].value != 0.0f ? 1 : 0;
        }
#define CLOUD_APPLY(key, field, ini, lo, hi) if (c[kCloudExtra##key].seen) s.field = Clamp(c[kCloudExtra##key].value, lo, hi);
        CLOUD_FLOAT_CONTROLS(CLOUD_APPLY)
#undef CLOUD_APPLY

        // The Atmosphere Effects box: off, every effect is off, whatever its own box says. The depth
        // buffer and the shadow map go too, since nothing reads them.
        if (applyMaster && !s.master)
        {
            s.volume.enabled = s.depth.enabled = s.shadow.enabled = s.fog.enabled = false;
            s.rays.enabled = s.sunShadows.enabled = s.lamps.enabled = s.colour.enabled = false;
            s.night.enabled = false;
            s.water.enabled = s.grass.enabled = s.sky.clouds = s.lighthouse.enabled = false;
            s.headlight.enabled = false;
            s.spells.enabled = false;
            s.fog.spells = s.spellabove.enabled = false;
            s.climate.enabled = false;
            s.foliage.enabled = s.foliage.leaves = false;
            s.land.shade = s.land.haze = s.land.wet = false;
            s.daylight.enabled = false;
            s.wind.enabled = false;
            s.zones.water = s.zones.waves = s.zones.clouds = s.zones.grade = s.zones.wind = false;
            s.water.natural = s.water.realRipples = s.water.underwater = false;
            s.aa.mode = 0; s.aa.sharpen = 0.0f;
        }
    }

    std::vector<std::string> CloudTune(bool save, bool& reloaded)
    {
        Settings live = g_base;
        Apply(live, false);
        std::map<std::string, std::string> values;
        std::vector<std::string> replies;
        auto collect = [&](Knob knob, const char* iniKey, double value, double base)
        {
            if (!g_slots[knob].seen)
                return;
            char initial[32];
            DefaultFor(knob, g_base, initial, sizeof(initial));
            if (save && value != base && g_slots[knob].value != static_cast<float>(atof(initial)))
            {
                char text[32];
                snprintf(text, sizeof(text), "%.8g", value);
                values.emplace(iniKey, text);
            }
            else if (!save)
            {
                if (strcmp(initial, g_slots[knob].last) != 0)
                    replies.emplace_back(std::string("cloud-cvar ") + kNames[knob] + " " + initial);
            }
        };
        collect(kClouds, "sky.clouds", live.sky.clouds, g_base.sky.clouds);
        collect(kCloudHideOriginal, "sky.hideOriginalClouds", live.sky.hideOriginalClouds, g_base.sky.hideOriginalClouds);
        collect(kCloudStyle, "clouds.style", live.clouds.style, g_base.clouds.style);
        collect(kCloudCover, "clouds.cover", live.clouds.cover, g_base.clouds.cover);
        collect(kCloudSoftness, "clouds.softness", live.clouds.softness, g_base.clouds.softness);
        collect(kCloudDome, "clouds.dome", live.clouds.dome, g_base.clouds.dome);
        collect(kCloudCelShading, "clouds.celShading", live.clouds.celShading, g_base.clouds.celShading);
        collect(kCloudBandSoftness, "clouds.bandSoftness", live.clouds.bandSoftness, g_base.clouds.bandSoftness);
        collect(kCloudPuffiness, "clouds.puffiness", live.clouds.puffiness, g_base.clouds.puffiness);
        collect(kCloudScale, "clouds.scale", live.clouds.scale, g_base.clouds.scale);
        collect(kCloudLayerSoftness, "clouds.layerSoftness", live.clouds.layerSoftness, g_base.clouds.layerSoftness);
        collect(kCloudReshape, "clouds.reshape", live.clouds.reshape, g_base.clouds.reshape);
        collect(kCloudSpeed, "clouds.windSpeed", live.clouds.windSpeed, g_base.clouds.windSpeed);
        collect(kCloudTransition, "clouds.transitionTime", live.clouds.transitionTime, g_base.clouds.transitionTime);
        collect(kCloudShapesOn, "clouds.shapesOn", live.clouds.shapesOn, g_base.clouds.shapesOn);
        collect(kCloudShapes, "clouds.shapes", live.clouds.shapes, g_base.clouds.shapes);
        collect(kCloudShapeSize, "clouds.shapeSize", live.clouds.shapeSize, g_base.clouds.shapeSize);
        collect(kCloudBillows, "clouds.erode", live.clouds.erode, g_base.clouds.erode);
        collect(kCloudClearing, "clouds.clearing", live.clouds.clearing, g_base.clouds.clearing);
        collect(kCloudCutoutWidth, "clouds.cutoutWidth", live.clouds.cutoutWidth, g_base.clouds.cutoutWidth);
        collect(kCloudRenderScale, "clouds.renderScale", live.clouds.renderScale, g_base.clouds.renderScale);
        collect(kCloudZonePresets, "clouds.zonePresets", live.clouds.zonePresets, g_base.clouds.zonePresets);
        collect(kCloudLayer2Cover, "cloudsLayer2.coverage", live.clouds.layer2.coverage, g_base.clouds.layer2.coverage);
        collect(kCloudLayer3Cover, "cloudsLayer3.coverage", live.clouds.layer3.coverage, g_base.clouds.layer3.coverage);
        collect(kCloudEvolve, "cloudsLayer1.evolve", live.clouds.layer1.evolve, g_base.clouds.layer1.evolve);
        collect(kCloudDetail, "cloudsLayer1.detail", live.clouds.layer1.detail, g_base.clouds.layer1.detail);
        collect(kCloudColorSource, "clouds.colorSource", live.clouds.colorSource, g_base.clouds.colorSource);
        collect(kCloudTintMix, "clouds.tintMix", live.clouds.tintMix, g_base.clouds.tintMix);
        collect(kCloudDynamicSun, "clouds.useDynamicSun", live.clouds.useDynamicSun, g_base.clouds.useDynamicSun);
        collect(kCloudRainDarken, "clouds.rainDarken", live.clouds.rainDarken, g_base.clouds.rainDarken);
        const int baseDayTrans = g_base.clouds.dayTransparency < 0
            ? (g_base.clouds.style == 1 ? 1 : 0)
            : (g_base.clouds.dayTransparency > 0 ? 1 : 0);
        collect(kCloudDayEnabled, "clouds.dayTransparency", g_slots[kCloudDayEnabled].value != 0.0f ? 1 : 0,
                baseDayTrans);
        collect(kCloudDayTrans, "clouds.dayTransparencyAmount", live.clouds.dayTransparencyAmount, g_base.clouds.dayTransparencyAmount);
        collect(kCloudLayer2, "cloudsLayer2.enabled", live.clouds.layer2.enabled, g_base.clouds.layer2.enabled);
        collect(kCloudLayer3, "cloudsLayer3.enabled", live.clouds.layer3.enabled, g_base.clouds.layer3.enabled);
#define CLOUD_COLLECT(key, field, ini, lo, hi) collect(kCloudExtra##key, ini, live.field, g_base.field);
        CLOUD_FLOAT_CONTROLS(CLOUD_COLLECT)
#undef CLOUD_COLLECT
#undef CLOUD_FLOAT_CONTROLS
        if (!save)
        {
            replies.emplace_back("Cloud settings restored from comfyatmos.ini.");
            return replies;
        }
        if (values.empty())
            return { "No cloud settings to save." };
        std::string error;
        if (!TuneWriteIni(values, error))
            return { error };
        LoadSettings(ConfigIniPath());
        reloaded = true;
        return { "Cloud settings saved to comfyatmos.ini." };
    }

    std::vector<std::string> ZoneTune(const char* args, bool& reloaded)
    {
        const int area = ClientAreaId();
        const CloudZonePreset* preset = nullptr;
        for (const auto& entry : g_base.clouds.presets)
        {
            for (int id : entry.areaIds)
                if (id == area)
                    preset = &entry;
            if (preset)
                break;
        }
        if (!preset)
            return { "This area has no cloud preset. Assign it in comfyatmos.ini first." };

        char fields[96];
        snprintf(fields, sizeof(fields), "%.8g %.8g %.8g %.8g %.8g", preset->speedMult, preset->coverageAdd,
            preset->darken, preset->tintMix, preset->weatherBlendSpeedMult);
        unsigned revision = 2166136261u;
        for (unsigned char ch : preset->name + " " + fields)
            revision = (revision ^ ch) * 16777619u;
        for (int id : preset->areaIds)
            revision = (revision ^ static_cast<unsigned>(id)) * 16777619u;
        if (!*args)
            return { "cloud-zone " + std::to_string(area) + " " + std::to_string(revision) + " " +
                fields + " " + preset->name };

        int target = -1;
        unsigned loadedRevision = 0;
        float speed = 0, coverage = 0, darken = 0, tint = 0, weather = 0;
        char extra[2];
        if (sscanf_s(args, "%d %u %f %f %f %f %f %1s", &target, &loadedRevision, &speed, &coverage, &darken, &tint, &weather,
                     extra, static_cast<unsigned>(sizeof(extra))) != 7 ||
            !std::isfinite(speed) || !std::isfinite(coverage) || !std::isfinite(darken) ||
            !std::isfinite(tint) || !std::isfinite(weather))
            return { "Enter five numeric preset values." };
        if (target != area)
            return { "The area changed. Load the current preset before saving." };
        if (loadedRevision != revision)
            return { "The preset changed. Load it again before saving." };
        WIN32_FILE_ATTRIBUTE_DATA current = {};
        if (GetFileAttributesExW(ConfigIniPath(), GetFileExInfoStandard, &current) && ConfigIniChanged(current))
            return { "The INI changed. Reload it and load the zone preset again before saving." };
        const std::string prefix = "Preset:" + preset->name + ".";
        std::map<std::string, std::string> values = {
            { prefix + "SpeedMult", std::to_string(Clamp(speed, 0.0f, 10.0f)) },
            { prefix + "CoverageAdd", std::to_string(Clamp(coverage, -1.0f, 1.0f)) },
            { prefix + "Darken", std::to_string(Clamp(darken, 0.0f, 4.0f)) },
            { prefix + "TintMix", std::to_string(Clamp(tint, 0.0f, 2.0f)) },
            { prefix + "WeatherBlendSpeedMult", std::to_string(Clamp(weather, 0.05f, 10.0f)) },
        };
        std::string error;
        if (!TuneWriteIni(values, error))
            return { error };
        LoadSettings(ConfigIniPath());
        reloaded = true;
        return { "cloud-zone-saved", "Saved cloud preset " + preset->name + " to comfyatmos.ini." };
    }

    // The addon's zone editor (2026-12-26). "zonelook": the zone you are in, as
    // "zone-look id deep tint absorb daytint nighttint clarity waves cover thickness brightness speed skytint weather warmth
    // humidity fog haze saturation wind name", colours in
    // hex or none, the rest in percent. "zonelook reset id" goes back to the built-in values, "zonelook id deep ... wind" writes what differs to [Zone:id].
    std::vector<std::string> ZoneLookTune(const char* args, bool& reloaded)
    {
        const int zone = ZoneCurrent();
        if (zone <= 0)
            return { "The zone is not known yet." };
        const auto hex = [](int c) {
            char t[16];
            snprintf(t, sizeof(t), "%06X", static_cast<unsigned>(c));
            return c < 0 ? std::string("none") : std::string(t);
        };
        constexpr int kNumbers = 14, kHues = 5;
        const struct { const char* key; float lo, hi; } kFields[kNumbers] = {
            { "Clarity", 0.1f, 4.0f }, { "Waves", 0.0f, 3.0f }, { "CloudCover", 0.0f, 3.0f },
            { "CloudThickness", 0.0f, 3.0f }, { "CloudBrightness", 0.0f, 4.0f }, { "CloudSpeed", 0.0f, 10.0f },
            { "CloudSkyTint", 0.0f, 2.0f }, { "CloudWeather", 0.05f, 10.0f },
            { "Warmth", 0.0f, 1.0f }, { "Humidity", 0.0f, 1.0f }, { "Fog", 0.0f, 4.0f }, { "Haze", 0.0f, 4.0f },
            { "Saturation", 0.0f, 2.0f }, { "Wind", 0.0f, 3.0f } };
        const char* const kColours[kHues] = { "Deep", "Tint", "Absorb", "DayTint", "NightTint" };
        const ZoneLook z = ZoneLookOf(zone, true);
        const float shown[kNumbers] = { z.clarity, z.waves, z.cloudCover, z.cloudThickness, z.cloudBrightness, z.cloudSpeed,
            z.cloudSkyTint < 0.0f ? g_cfg.clouds.tintMix : z.cloudSkyTint, z.cloudWeather,
            z.warmth, z.humidity, z.fog, z.haze, z.saturation, z.wind };
        const std::string shownColour[kHues] = { hex(z.deep), hex(z.tint), hex(z.absorb), hex(z.gradeDay), hex(z.gradeNight) };
        const auto percent = [](float x) { return static_cast<int>(x * 100.0f + 0.5f); };
        if (!*args)
        {
            std::string reply = "zone-look " + std::to_string(zone);
            for (const std::string& c : shownColour)
                reply += " " + c;
            for (float x : shown)
                reply += " " + std::to_string(percent(x));
            return { reply + " " + z.name };
        }
        int id = 0;
        float v[kNumbers] = {};
        std::string colour[kHues];
        const bool reset = sscanf_s(args, "reset %d", &id) == 1;
        if (!reset)
        {
            char c[kHues][8] = {};
            if (sscanf_s(args, "%d %7s %7s %7s %7s %7s %f %f %f %f %f %f %f %f %f %f %f %f %f %f", &id, c[0], 8u, c[1], 8u,
                         c[2], 8u, c[3], 8u, c[4], 8u, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8],
                         &v[9], &v[10], &v[11], &v[12], &v[13]) != 1 + kHues + kNumbers)
                return { "Enter a number in every zone field." };
            for (int i = 0; i < kHues; ++i)
            {
                const bool six = strlen(c[i]) == 6 && strspn(c[i], "0123456789abcdefABCDEF") == 6;
                if (!six && _stricmp(c[i], "none") != 0)
                    return { "A colour is six hex digits, as 0D2F4A, or empty for the sky's colour." };
                colour[i] = c[i];
            }
        }
        if (id != zone)
            return { "The zone changed. Load the zone again first." };
        for (float x : v)
            if (!std::isfinite(x) || x < 0.0f)
                return { "Enter a number in every zone field." };
        WIN32_FILE_ATTRIBUTE_DATA current = {};
        if (GetFileAttributesExW(ConfigIniPath(), GetFileExInfoStandard, &current) && ConfigIniChanged(current))
            return { "The INI changed. Reload it and load the zone again before saving." };
        const std::string prefix = "Zone:" + std::to_string(id) + ".";
        // Only what was changed: the rest keeps following its [Preset:...] and the sliders. An empty value is an unset one.
        std::map<std::string, std::string> values;
        if (reset && std::none_of(g_cfg.zones.overrides.begin(), g_cfg.zones.overrides.end(),
                                  [id](const ZoneOverride& o) { return o.id == id; }))
            return { "zone-look-saved", "Nothing was changed." };
        for (int i = 0; i < kHues; ++i)
            if (reset || _stricmp(colour[i].c_str(), shownColour[i].c_str()) != 0)
                values[prefix + kColours[i]] = colour[i];
        for (int i = 0; i < kNumbers; ++i)
            if (reset || fabsf(v[i] - percent(shown[i])) > 0.01f)
            {
                char t[16] = "";
                if (!reset)
                    snprintf(t, sizeof(t), "%.4g", Clamp(v[i] * 0.01f, kFields[i].lo, kFields[i].hi));
                values[prefix + kFields[i].key] = t;
            }
        if (values.empty())
            return { "zone-look-saved", "Nothing was changed." };
        std::string error;
        if (!TuneWriteIni(values, error))
            return { error };
        LoadSettings(ConfigIniPath());
        reloaded = true;
        return { "zone-look-saved", (reset ? "Reset " : "Saved ") + z.name + " in comfyatmos.ini." };
    }

    // False when this is not the WoW.exe the addresses were found in, or [general] sliders = 0.
    bool Check()
    {
        if (!g_cfg.sliders)
        {
            Log("[general] sliders = 0: the in-game controls are not registered");
            return false;
        }
        if (!HeadMatches(kLookup, kLookupHead, sizeof(kLookupHead) / sizeof(kLookupHead[0])) ||
            !HeadMatches(kRegister, kRegisterHead, sizeof(kRegisterHead) / sizeof(kRegisterHead[0])) ||
            !HeadMatches(kLuaStateGetter, kLuaStateGetterHead,
                         sizeof(kLuaStateGetterHead) / sizeof(kLuaStateGetterHead[0])))
        {
            Log("the CVar functions are not where this WoW.exe keeps them: no in-game controls");
            return false;
        }
        return true;
    }

    // True once the client's Lua has been up for kLuaSettle seconds.
    bool LuaSettled(double now)
    {
        DWORD state = 0;
        if (!SafeCopy(kLuaState + Slide(), &state, 4) || !state)
        {
            g_luaSince = 0.0;
            return false;
        }
        if (g_luaSince == 0.0)
            g_luaSince = now;
        return now - g_luaSince >= kLuaSettle;
    }

    void Register()
    {
        const auto lookup   = reinterpret_cast<LookupFn>(kLookup + Slide());
        const auto registerFn = reinterpret_cast<RegisterFn>(kRegister + Slide());
        for (int k = 0; k < kKnobs; ++k)
        {
            void* cv = lookup(kNames[k]);
            if (!cv)
            {
                char dflt[32];
                DefaultFor(k, g_base, dflt, sizeof(dflt));
                cv = registerFn(kNames[k], nullptr, 0, dflt, nullptr, kCategory, 0, nullptr);
            }
            g_slots[k].cvar = cv;
            if (!cv)
                Log("could not register CVar %s", kNames[k]);
        }
        g_stats = lookup("comfyStats");
        if (!g_stats)
        {
            g_tuneText.push_back(std::string(kStatsLen, ' '));
            g_stats = registerFn("comfyStats", nullptr, 0, g_tuneText.back().c_str(), nullptr, kCategory, 0, nullptr);
        }
        g_cloudStatus = lookup("comfyCloudStatus");
        if (!g_cloudStatus)
        {
            g_tuneText.emplace_back(kCloudStatusLen, ' ');
            g_cloudStatus = registerFn("comfyCloudStatus", nullptr, 0, g_tuneText.back().c_str(), nullptr, kCategory, 0, nullptr);
        }
        g_timeSet = lookup("comfyTimeSet");
        if (!g_timeSet)
            g_timeSet = registerFn("comfyTimeSet", nullptr, 0, "", nullptr, kCategory, 0, nullptr);
        g_timeShown = lookup("comfyTimeShown");
        if (!g_timeShown)
        {
            g_tuneText.push_back(std::string(kTimeLen, ' '));
            g_timeShown = registerFn("comfyTimeShown", nullptr, 0, g_tuneText.back().c_str(), nullptr, kCategory, 0,
                                     nullptr);
        }
        g_graphicsRequest = lookup("comfyGxPrepare");
        if (!g_graphicsRequest)
            g_graphicsRequest = registerFn("comfyGxPrepare", nullptr, 0, "0", nullptr, kCategory, 0, nullptr);
        // Ignore an archived request on initial registration. Lua will issue
        // a new, distinct request only when the user explicitly applies video.
        if (g_graphicsRequest)
        {
            DWORD str = 0;
            char value[16] = {};
            if (SafeCopy(reinterpret_cast<uintptr_t>(g_graphicsRequest) + 0x20, &str, 4)
                && str && SafeString(str, value, sizeof(value)) && value[0] != '0')
            {
                char* end = nullptr;
                const unsigned id = strtoul(value, &end, 10);
                if (end != value && !*end && id > 0 && id <= 1000000)
                    g_initialGraphicsRequest = id;
            }
        }
        g_tune = lookup("comfyTune");
        if (!g_tune)
            g_tune = registerFn("comfyTune", nullptr, 0, "", nullptr, kCategory, 0, nullptr);
        if (!g_tune)
            Log("could not register CVar comfyTune: no /atmos");
        g_cast = lookup("comfyCast");
        if (!g_cast)
            g_cast = registerFn("comfyCast", nullptr, 0, "", nullptr, kCategory, 0, nullptr);
        if (!g_cast)
            Log("could not register CVar comfyCast: spell lights cannot use cast-name hints");
        Log("in-game controls: %d CVars registered, %.1f s after the client's Lua came up", kKnobs,
            Now() - g_luaSince);
    }
}

unsigned CVarsGraphicsRequest()
{
    DWORD str = 0;
    char value[16] = {};
    if (!g_graphicsRequest || !SafeCopy(reinterpret_cast<uintptr_t>(g_graphicsRequest) + 0x20, &str, 4)
        || !str || !SafeString(str, value, sizeof(value)))
        return 0;
    if (value[0] == '0')
    {
        g_initialGraphicsRequest = 0;
        return 0;
    }
    char* end = nullptr;
    const unsigned id = strtoul(value, &end, 10);
    return end != value && !*end && id > 0 && id != g_initialGraphicsRequest && id <= 1000000 ? id : 0;
}

// A fresh reply per restart, as for comfyTune. Lua checks it on the next update.
void CVarsGraphicsReady(unsigned request)
{
    if (!request || request > 1000000)
        return;
    char name[48];
    snprintf(name, sizeof(name), "comfyGxReady%u", request);
    const auto lookup = reinterpret_cast<LookupFn>(kLookup + Slide());
    if (lookup(name))
        return;
    g_tuneText.push_back(name);
    const auto registerFn = reinterpret_cast<RegisterFn>(kRegister + Slide());
    registerFn(g_tuneText.back().c_str(), nullptr, 0, "1", nullptr, kCategory, 0, nullptr);
}

void CVarsAfterLoad(bool externalEdit)
{
    if (externalEdit && g_ready)
    {
        for (int k = 0; k < kKnobs; ++k)
        {
            Slot& slot = g_slots[k];
            if (!slot.polled)
                continue;
            char before[32], after[32];
            DefaultFor(k, g_base, before, sizeof(before));
            DefaultFor(k, g_cfg, after, sizeof(after));
            if (strcmp(before, after) == 0)
                continue;
            slot.blocked = true;
            slot.seen = false;
            slot.changeSeq = 0;
            strcpy_s(slot.sync, after);
            if (g_notices.size() < 16)
                g_notices.emplace_back(std::string("ini-cvar ") + kNames[k] + " " + slot.last + " " + after);
        }
    }
    g_base = g_cfg;
    g_haveBase = true;
    Apply(g_cfg);
}

bool CVarsPoll()
{
    if (g_gaveUp || !g_haveBase)
        return false;

    const double now = Now();
    if (now < g_nextPoll)
    {
        // A new /atmos command is run at once (2026-10-09): one string read a frame. Waiting for the 0.2 s poll, a
        // test's eight /atmos lines took 1.6 s, as the addon sends the next only after this one's answer.
        char tune[256];
        DWORD tstr = 0;
        if (!g_tune || !SafeCopy(reinterpret_cast<uintptr_t>(g_tune) + 0x20, &tstr, 4) || !tstr ||
            !SafeString(tstr, tune, sizeof(tune)) || strcmp(tune, g_tuneLast) == 0)
            return false;
    }
    g_nextPoll = now + 0.2;

    if (!g_ready)
    {
        if (!g_checked)
        {
            if (!Check())
            {
                g_gaveUp = true;
                return false;
            }
            g_checked = true;
        }
        if (!LuaSettled(now))
            return false;
        DWORD mask = 0xFFFFFFFF;
        if (!SafeCopy(kHashMask + Slide(), &mask, 4) || mask == 0xFFFFFFFF)
            return false;
        Register();
        g_ready = true;
    }

    bool changed = false;
    bool changedThisPoll[kKnobs] = {};
    for (int k = 0; k < kKnobs; ++k)
    {
        Slot& s = g_slots[k];
        DWORD str = 0;
        char  buf[32];
        if (!s.cvar || !SafeCopy(reinterpret_cast<uintptr_t>(s.cvar) + 0x20, &str, 4) || !str ||
            !SafeString(str, buf, sizeof(buf)))
            continue;
        const bool firstRead = !s.polled;
        if (firstRead)
        {
            s.polled = true;
            strcpy_s(s.last, buf);
            char dflt[32];
            DefaultFor(k, g_base, dflt, sizeof(dflt));
            if (strcmp(buf, dflt) == 0)
                continue;   // Untouched default: preserve exact raw INI value (fractions, nearRange=0, etc.).
        }
        else if (strcmp(buf, s.last) == 0)
            continue;
        if (s.blocked && strcmp(buf, s.sync) == 0)
        {
            strcpy_s(s.last, buf);
            continue;
        }
        char* end = nullptr;
        const float parsed = strtof(buf, &end);
        if (end == buf || !std::isfinite(parsed))
            continue;
        if (!firstRead)
        {
            s.changeSeq = ++g_changeSeq;
            changedThisPoll[k] = true;
        }
        s.blocked = false;
        strcpy_s(s.last, buf);
        s.value = parsed;
        s.seen = true;
        changed = true;
        Log("--- control: %s = %s ---", kNames[k], buf);
    }

    // Quality knobs sit earlier in enum Knob than their child overrides. When a quality knob and a child
    // change in the same poll batch (e.g. a preset or macro), bump the quality knob's changeSeq past the
    // children so the preset wins; a child changed alone in a later poll still gets a higher changeSeq.
    if (changedThisPoll[kVolumeQuality])
    {
        const unsigned long maxChild = (std::max)(g_slots[kVolumeSteps].changeSeq, g_slots[kVolumeDownscale].changeSeq);
        if (g_slots[kVolumeQuality].changeSeq <= maxChild)
            g_slots[kVolumeQuality].changeSeq = ++g_changeSeq;
    }
    if (changedThisPoll[kSpellQuality])
    {
        const unsigned long maxChild = (std::max)(g_slots[kSpellMaxLights].changeSeq, g_slots[kSpellAirGlow].changeSeq);
        if (g_slots[kSpellQuality].changeSeq <= maxChild)
            g_slots[kSpellQuality].changeSeq = ++g_changeSeq;
    }

    // Notices waiting for chat.
    if (!g_notices.empty())
    {
        const auto lookup     = reinterpret_cast<LookupFn>(kLookup + Slide());
        const auto registerFn = reinterpret_cast<RegisterFn>(kRegister + Slide());
        char name[64];
        while (!g_notices.empty())
        {
            // Past the numbers already there: a copy loaded by the hot reload starts counting at 1 again.
            do
                snprintf(name, sizeof(name), "comfyNotice%lu", ++g_noticeSeq);
            while (lookup(name));
            g_tuneText.push_back(name);
            const char* n = g_tuneText.back().c_str();
            g_tuneText.push_back(g_notices.front());
            g_notices.pop_front();
            registerFn(n, nullptr, 0, g_tuneText.back().c_str(), nullptr, kCategory, 0, nullptr);
        }
    }

    // /atmos: a new "<number> <command>" in comfyTune.
    char tune[256];
    DWORD tstr = 0;
    if (g_tune && SafeCopy(reinterpret_cast<uintptr_t>(g_tune) + 0x20, &tstr, 4) && tstr &&
        SafeString(tstr, tune, sizeof(tune)) && strcmp(tune, g_tuneLast) != 0)
    {
        strcpy_s(g_tuneLast, tune);
        char* rest = nullptr;
        const unsigned long seq = strtoul(tune, &rest, 10);
        if (seq && rest && (*rest == ' ' || !*rest))
        {
            bool reloaded = false;
            const char* command = *rest ? rest + 1 : "";
            std::vector<std::string> lines;
            if (strcmp(command, "cloud save") == 0)
                lines = CloudTune(true, reloaded);
            else if (strcmp(command, "cloud discard") == 0)
                lines = CloudTune(false, reloaded);
            else if (strcmp(command, "zone") == 0 || strncmp(command, "zone ", 5) == 0)
                lines = ZoneTune(strlen(command) > 4 ? command + 5 : "", reloaded);
            else if (strcmp(command, "zonelook") == 0 || strncmp(command, "zonelook ", 9) == 0)
                lines = ZoneLookTune(strlen(command) > 8 ? command + 9 : "", reloaded);
            else
                lines = TuneRun(command, reloaded);
            if (reloaded)
            {
                CVarsAfterLoad();
                TimeAfterTune();
                changed = true;
            }
            const auto registerFn = reinterpret_cast<RegisterFn>(kRegister + Slide());
            char name[64];
            for (size_t i = 0; i < lines.size(); ++i)
            {
                snprintf(name, sizeof(name), "comfyTuneReply%lu_%u", seq, static_cast<unsigned>(i + 1));
                g_tuneText.push_back(name);
                const char* n = g_tuneText.back().c_str();
                g_tuneText.push_back(lines[i]);
                registerFn(n, nullptr, 0, g_tuneText.back().c_str(), nullptr, kCategory, 0, nullptr);
            }
            snprintf(name, sizeof(name), "comfyTuneReply%lu", seq);
            g_tuneText.push_back(name);
            const char* n = g_tuneText.back().c_str();
            g_tuneText.push_back(std::to_string(lines.size()));
            registerFn(n, nullptr, 0, g_tuneText.back().c_str(), nullptr, kCategory, 0, nullptr);
        }
    }

    // Player's active cast/channel hint written by addon into comfyCast.
    if (g_cast)
    {
        DWORD cstr = 0;
        char cast[96];
        if (SafeCopy(reinterpret_cast<uintptr_t>(g_cast) + 0x20, &cstr, 4) && cstr &&
            SafeString(cstr, cast, sizeof(cast)) && strcmp(cast, g_castLast) != 0)
        {
            strcpy_s(g_castLast, cast);
            strcpy_s(g_castName, cast);
            if (cast[0])
                Log("--- player cast: %s ---", cast);
        }
    }

    if (changed)
    {
        g_cfg = g_base;
        Apply(g_cfg);
    }
    return changed;
}

void CVarsNotice(const char* text)
{
    if (g_gaveUp || g_notices.size() >= 16)
        return;
    g_notices.push_back(text);
}

const char* CVarsCastName()
{
    return g_castName;
}

void CVarsControlsText(std::string& out)
{
    if (!g_ready)
    {
        out = g_gaveUp ? "none (wrong client build, or [general] sliders = 0)" : "not registered yet";
        return;
    }
    out.clear();
    for (int k = 0; k < kKnobs; ++k)
        if (g_slots[k].seen)
            out += std::string(out.empty() ? "" : " ") + kNames[k] + "=" + g_slots[k].last;
}

namespace
{
    bool SafeWrite(uintptr_t dst, const void* src, size_t n)
    {
        __try
        {
            memcpy(reinterpret_cast<void*>(dst), src, n);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }
}

void CVarsTime()
{
    if (!g_ready)
        return;

    char cmd[64];
    DWORD str = 0;
    if (g_timeSet && SafeCopy(reinterpret_cast<uintptr_t>(g_timeSet) + 0x20, &str, 4) && str &&
        SafeString(str, cmd, sizeof(cmd)) && (!g_timeSetSeen || strcmp(cmd, g_timeSetLast) != 0))
    {
        const bool first = !g_timeSetSeen;
        g_timeSetSeen = true;
        strcpy_s(g_timeSetLast, cmd);
        // The number only makes each command new; it is skipped.
        char verb[16] = {};
        float value = 0.0f, server = 0.0f;
        const int n = first ? 0 : sscanf_s(cmd, "%*s %15s %f %f", verb, static_cast<unsigned>(sizeof(verb)), &value,
                                           &server);
        if (n == 2 && strcmp(verb, "set") == 0)
            TimeSet(value);
        else if (n == 2 && strcmp(verb, "step") == 0)
            TimeStep(value * g_cfg.time.step);
        else if (n >= 1 && strcmp(verb, "daynight") == 0)
            TimeToggleDayNight();
        else if (n >= 2 && (strcmp(verb, "lock") == 0 || strcmp(verb, "local") == 0))
        {
            const bool written = strcmp(verb, "local") == 0 ? TimeLocalWrite(value != 0.0f) : TimeLockWrite(value != 0.0f);
            if (written)
            {
                LoadSettings(ConfigIniPath());
                CVarsAfterLoad();
                TimeReload();
                if (n == 3)
                    TimeGiveBack(server);
            }
        }
        else if (!first && cmd[0])
            Log("comfyTimeSet: \"%s\" is not a command", cmd);
    }

    TimePersistTick();

    char shown[kTimeLen + 1];
    snprintf(shown, sizeof(shown), "%.4f %d", TimeCurrentHour(), TimeState());
    const size_t len = strlen(shown);
    memset(shown + len, ' ', kTimeLen - len);
    shown[kTimeLen] = 0;
    if (strcmp(shown, g_timeShownLast) == 0)
        return;
    char probe[kTimeLen + 2];
    str = 0;
    if (!g_timeShown || !SafeCopy(reinterpret_cast<uintptr_t>(g_timeShown) + 0x20, &str, 4) || !str ||
        !SafeString(str, probe, sizeof(probe)) || strlen(probe) != kTimeLen)
        return;
    if (SafeWrite(str, shown, kTimeLen))
        strcpy_s(g_timeShownLast, shown);
}

void CVarsStats(const std::string& text)
{
    if (g_cloudStatus)
    {
        char status[kCloudStatusLen + 1] = {};
        CloudsStatusText(status, sizeof(status));
        const size_t len = strlen(status);
        memset(status + len, ' ', kCloudStatusLen - len);
        DWORD ptr = 0;
        char current[kCloudStatusLen + 2];
        if (SafeCopy(reinterpret_cast<uintptr_t>(g_cloudStatus) + 0x20, &ptr, 4) && ptr &&
            SafeString(ptr, current, sizeof(current)) && strlen(current) == kCloudStatusLen)
            SafeWrite(ptr, status, kCloudStatusLen);
    }
    if (!g_ready || !g_stats)
        return;
    DWORD str = 0;
    char probe[kStatsLen + 2];
    if (!SafeCopy(reinterpret_cast<uintptr_t>(g_stats) + 0x20, &str, 4) || !str ||
        !SafeString(str, probe, sizeof(probe)) || strlen(probe) != kStatsLen)
        return;
    std::string padded = text.substr(0, kStatsLen);
    padded.resize(kStatsLen, ' ');
    SafeWrite(str, padded.data(), kStatsLen);
}
