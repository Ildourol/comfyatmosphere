// The server's weather, read from its packet (2026-10-12, the owner: the clouds waited for the drops, "waiting for the
// droplets seems weak"). The clouds took the rain from the game's rain draws (water.cpp, WaterNoteRain), so they
// gathered only once the drops showed, and cleared only once the drops had gone. The server sends SMSG_WEATHER
// (0x2F4) when a zone's weather changes and when a player enters a zone: a uint32 type (0 fine, 1 rain, 2 snow,
// 3 storm), a float grade 0..1, a uint32 sound and a uint8 (1 an instant change). The game then fades its drops in.
//
// The client registers one handler for many opcodes (0x0048F690, by SetMessageHandler 0x005AB650 at 0x0048F55B):
// __fastcall (param in ecx, opcode in edx; the time and the packet, a CDataStore, on the stack). Its first six bytes
// (push ebp; mov ebp, esp; sub esp, 0x34) go to a stub that reads the packet when edx is 0x2F4, without moving its
// read position, then runs them and goes back. The bytes are checked first: another mod's patch there is left alone.
// CDataStore: +0x04 the buffer, +0x10 the size, +0x14 the read position (after the opcode).

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>

#include "weather.h"
#include "client.h"
#include "common.h"
#include "config.h"

#include <cmath>

namespace
{
    constexpr uintptr_t kHandler = 0x0048F690;
    constexpr uint8_t   kEntry[6] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x34 };
    constexpr DWORD     kOpcode = 0x2F4;

    DWORD    g_resume  = 0;       // the handler past its first six bytes
    DWORD    g_chain   = 0;       // existing hook target if another DLL already patched kHandler
    uint8_t  g_origBytes[6] = {}; // bytes replaced at kHandler
    uint8_t  g_ourBytes[6]  = {}; // bytes we wrote at kHandler
    bool     g_tried   = false;
    bool     g_patched = false;
    bool     g_have       = false;   // a packet has come
    int      g_haveAreaId = -1;      // AreaId when the last packet arrived
    int      g_type       = 0;
    float    g_grade      = 0.0f;
    unsigned g_count      = 0;
    unsigned g_bad        = 0;

    // Unified weather state (CMapWeather slots, pulse fallback, sky-color rate-of-change fallback).
    int      g_pulseHeld     = 0;
    bool     g_pulseEverSeen = false;

    bool     g_skyInit       = false;
    float    g_skyBaseline   = 0.0f;
    float    g_skyLastLum    = 0.0f;
    double   g_skyJumpAt     = -1.0;
    double   g_skyLastAt     = -1.0;
    double   g_skyCandSince  = -1.0;
    int      g_skyCand       = 0;
    int      g_skyWeather    = 0;

    int      g_effType       = 0;
    float    g_effGrade      = 0.0f;
    const char* g_effSource  = "none";
    unsigned g_wxLogFrame    = 0;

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

    bool WriteCode(uintptr_t at, const uint8_t* code, DWORD len)
    {
        DWORD prot = 0;
        if (!VirtualProtect(reinterpret_cast<void*>(at), len, PAGE_EXECUTE_READWRITE, &prot))
            return false;
        memcpy(reinterpret_cast<void*>(at), code, len);
        DWORD unused = 0;
        if (!VirtualProtect(reinterpret_cast<void*>(at), len, prot, &unused))
            Log("weather: restoring page protection at 0x%08X failed (%lu)", static_cast<DWORD>(at), GetLastError());
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(at), len);
        return true;
    }

    uintptr_t Site()
    {
        const intptr_t slide = reinterpret_cast<intptr_t>(GetModuleHandleW(nullptr)) - 0x00400000;
        return static_cast<uintptr_t>(static_cast<intptr_t>(kHandler) + slide);
    }

    void __stdcall OnWeather(uintptr_t store)
    {
        uintptr_t buf = 0;
        uint32_t size = 0, read = 0;
        if (!store || !SafeCopy(store + 0x04, &buf, 4) || !SafeCopy(store + 0x10, &size, 4) ||
            !SafeCopy(store + 0x14, &read, 4))
            return;
        uint32_t type = 0;
        float grade = 0.0f;
        // 13 bytes after the opcode: the packet as the server writes it (Weather::SendWeatherUpdateToPlayer).
        if (!buf || read > size || size - read != 13 || !SafeCopy(buf + read, &type, 4) ||
            !SafeCopy(buf + read + 4, &grade, 4) || type > 3 || !(grade >= 0.0f && grade <= 1.0f))
        {
            if (g_bad++ < 4)
                Log("weather: a weather packet not as expected (size %u, read at %u, type %u, grade %.3f): left out",
                    size, read, type, grade);
            return;
        }
        static const char* const kNames[] = { "fine", "rain", "snow", "a storm" };
        if (!g_have || static_cast<int>(type) != g_type || grade != g_grade)
            Log("weather: the server sends %s, grade %.2f", kNames[type], grade);
        g_type       = static_cast<int>(type);
        g_grade      = grade;
        g_haveAreaId = ClientAreaId();
        g_have       = true;
        ++g_count;
    }

    // At the handler's entry: [esp] the return, [esp+4] the time, [esp+8] the packet.
    __declspec(naked) void Stub()
    {
        __asm
        {
            cmp   edx, kOpcode
            jne   original
            pushad
            mov   eax, [esp + 32 + 8]
            push  eax
            call  OnWeather
            popad
        original:
            cmp   dword ptr [g_chain], 0
            jne   chained
            push  ebp
            mov   ebp, esp
            sub   esp, 0x34
            jmp   dword ptr [g_resume]
        chained:
            jmp   dword ptr [g_chain]
        }
    }

    void Install()
    {
        g_tried = true;
        const uintptr_t site = Site();
        uint8_t have[sizeof(kEntry)] = {};
        if (!SafeCopy(site, have, sizeof(have)))
        {
            Log("weather: the packet handler at 0x%08X is unreadable: not patched", static_cast<DWORD>(site));
            return;
        }
        memcpy(g_origBytes, have, sizeof(kEntry));
        DWORD chain = 0;
        if (memcmp(have, kEntry, sizeof(kEntry)) != 0)
        {
            if (have[0] == 0xE9 && have[5] == 0x90)
            {
                int32_t existingRel = 0;
                memcpy(&existingRel, have + 1, sizeof(existingRel));
                chain = static_cast<DWORD>(static_cast<intptr_t>(site) + 5 + existingRel);
                uint8_t probe = 0;
                if (!SafeCopy(chain, &probe, 1))
                {
                    Log("weather: existing hook at 0x%08X jumps to unreadable 0x%08X: not patched",
                        static_cast<DWORD>(site), chain);
                    return;
                }
                Log("weather: another DLL hooks 0x%08X (jump to 0x%08X): chaining through it",
                    static_cast<DWORD>(site), chain);
            }
            else
            {
                Log("weather: the packet handler at 0x%08X is not as expected (%02X %02X %02X %02X %02X %02X): not patched, "
                    "the clouds follow CMapWeather/rain drawn", static_cast<DWORD>(site), have[0], have[1], have[2],
                    have[3], have[4], have[5]);
                return;
            }
        }
        g_chain = chain;
        g_resume = static_cast<DWORD>(site + sizeof(kEntry));
        uint8_t code[sizeof(kEntry)] = { 0xE9, 0, 0, 0, 0, 0x90 };
        const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&Stub) - (site + 5));
        memcpy(code + 1, &rel, sizeof(rel));
        memcpy(g_ourBytes, code, sizeof(code));
        if (!WriteCode(site, code, sizeof(code)))
        {
            Log("weather: VirtualProtect failed (%lu), the packet handler is not patched", GetLastError());
            return;
        }
        g_patched = true;
        Log("weather: the packet handler at 0x%08X patched%s: the clouds follow the server's weather",
            static_cast<DWORD>(site), chain ? " (chained)" : "");
    }

    // Detects weather from sudden darkening of the sky gradient color relative to a slow baseline.
    void UpdateFromSky(double now, float lum)
    {
        const CloudSettings& cl = g_cfg.clouds;
        if (!g_skyInit)
        {
            g_skyBaseline  = lum;
            g_skyLastLum   = lum;
            g_skyJumpAt    = now;
            g_skyLastAt    = now;
            g_skyInit      = true;
            return;
        }
        float dt = static_cast<float>(now - g_skyLastAt);
        g_skyLastAt = now;
        if (dt < 0.0f || dt > 1.0f)
            dt = 1.0f / 60.0f;

        const double sinceJump = now - g_skyJumpAt;
        if (sinceJump >= cl.wxJumpWindow)
        {
            const float rate = sinceJump > 0.0001 ? fabsf(lum - g_skyLastLum) / static_cast<float>(sinceJump) : 0.0f;
            const bool jump = rate >= cl.wxJumpRate;
            g_skyLastLum = lum;
            g_skyJumpAt  = now;
            if (jump)
            {
                g_skyBaseline  = lum;
                g_skyCand      = g_skyWeather;
                g_skyCandSince = -1.0;
                if (cl.wxLog)
                    Log("weather: [sky] sudden jump (rate=%.3f/s in %.2fs) -> resyncing baseline", rate, sinceJump);
                return;
            }
        }
        if (g_skyWeather == 0 && cl.wxBaselineTau > 0.01f)
        {
            float alpha = dt / cl.wxBaselineTau;
            if (alpha > 1.0f) alpha = 1.0f;
            g_skyBaseline += (lum - g_skyBaseline) * alpha;
        }
        const float dev = g_skyBaseline - lum;
        const int cand = (dev >= cl.wxDevEnter) ? 1 : (dev <= cl.wxDevExit ? 0 : g_skyWeather);
        if (cand != g_skyCand)
        {
            g_skyCand      = cand;
            g_skyCandSince = now;
        }
        if (cand != g_skyWeather && g_skyCandSince >= 0.0 && (now - g_skyCandSince) >= cl.wxConfirmSec)
            g_skyWeather = cand;

        if (cl.wxLog && (g_wxLogFrame % 60) == 0)
            Log("weather: [sky] lum=%.3f base=%.3f dev=%.3f cand=%d confirmed=%d",
                lum, g_skyBaseline, dev, g_skyCand, g_skyWeather);
    }
}

void WeatherFrameEnd()
{
    if (!g_tried)
        Install();
}

void WeatherDetach()
{
    if (!g_patched)
        return;
    const uintptr_t site = Site();
    uint8_t cur[sizeof(g_ourBytes)] = {};
    if (SafeCopy(site, cur, sizeof(cur)) && memcmp(cur, g_ourBytes, sizeof(g_ourBytes)) != 0)
    {
        Log("weather: another hook sits on ours at 0x%08X; patch stays", static_cast<DWORD>(site));
        return;
    }
    if (WriteCode(site, g_origBytes, sizeof(g_origBytes)))
    {
        g_patched = false;
        Log("weather: the packet handler's patch is taken out");
    }
    else
        Log("weather: VirtualProtect failed (%lu), the packet handler's patch stays", GetLastError());
}

bool WeatherServer(int& type, float& grade)
{
    if (!g_have)
        return false;
    type  = g_type;
    grade = g_grade;
    return true;
}

void WeatherUpdate(double now, bool haveSkyLum, float skyLum)
{
    ++g_wxLogFrame;
    if (haveSkyLum)
        UpdateFromSky(now, skyLum);

    const CloudSettings& cl = g_cfg.clouds;
    const int curAreaId = ClientAreaId();
    if (g_have && curAreaId > 0 && g_haveAreaId > 0 && curAreaId != g_haveAreaId)
    {
        if (cl.wxLog)
            Log("weather: area changed (%d -> %d): clearing stale weather packet", g_haveAreaId, curAreaId);
        g_have       = false;
        g_haveAreaId = -1;
        g_type       = 0;
        g_grade      = 0.0f;
    }
    int type = 0;
    const char* src = "sky";
    bool haveClientState = false;
    bool haveSlots = false;

    if (cl.wxUseSlots)
    {
        const int slots = ClientWeatherSlots();
        if (slots >= 0)
        {
            type = slots;
            src = "slots";
            haveClientState = true;
            haveSlots = true;
        }
    }
    if (!haveClientState && cl.wxUsePulse)
    {
        const int pulse = ClientWeatherPulse();
        if (pulse >= 0 && pulse <= 3)
        {
            g_pulseHeld = pulse;
            g_pulseEverSeen = true;
        }
        if (g_pulseEverSeen)
        {
            type = g_pulseHeld;
            src = "pulse";
            haveClientState = true;
        }
    }
    if (!haveClientState)
        type = g_skyWeather;

    float grade = (type != 0) ? 1.0f : 0.0f;
    if (g_have)
    {
        // CMapWeather slots have final say on whether any weather effect is currently alive (after zoning into
        // clear weather, the last SMSG_WEATHER packet can be stale).
        if (haveClientState && type == 0)
        {
            grade = 0.0f;
        }
        else if (g_type == 0)
        {
            // Do not let a stale fine packet override live non-zero CMapWeather slots.
            if (!haveSlots || type == 0)
            {
                type  = 0;
                grade = 0.0f;
                src   = "packet";
            }
        }
        else if (g_grade < cl.wxIntensityMin)
        {
            type  = 0;
            grade = 0.0f;
            src   = "packet-below-min";
        }
        else
        {
            type  = g_type;
            grade = g_grade;
            src   = "packet";
        }
    }

    g_effType   = type;
    g_effGrade  = grade;
    g_effSource = src;

    if (cl.wxLog && (g_wxLogFrame % 60) == 0)
        Log("weather: effective=%d grade=%.2f source=%s (pktHave=%d pktType=%d pktGrade=%.2f)",
            g_effType, g_effGrade, g_effSource, g_have ? 1 : 0, g_type, g_grade);
}

int WeatherEffective(float& grade, const char*& source)
{
    grade  = g_effGrade;
    source = g_effSource;
    return g_effType;
}

void WeatherProbe()
{
    static const char* const kNames[] = { "fine", "rain", "snow", "a storm" };
    Log("weather: the packet handler %s%s; %u weather packets, %u left out; %s", g_patched ? "patched" :
        g_tried ? "NOT patched" : "not patched yet", g_chain ? " (chained)" : "", g_count, g_bad,
        g_have ? kNames[g_type] : "no weather from the server yet");
    if (g_have)
        Log("weather: the last from the server: %s, grade %.2f", kNames[g_type], g_grade);
    Log("weather: effective state %s (type %d, grade %.2f, source %s)",
        (g_effType >= 0 && g_effType <= 3) ? kNames[g_effType] : "unknown", g_effType, g_effGrade, g_effSource);
}
