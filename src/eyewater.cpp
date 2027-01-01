// Which side of the water the camera is on, as the client decides it (2026-12-26).
// Ported from paokkerkir/comfyatmosphere-redux@287e180 (GPL-3.0).
//
// Each frame the client (0x6809C0) asks for the liquid at the camera, and under water it changes the light, the fog and
// the sky, leaves out the clouds, and draws the water in another order. It asks not at the camera's height but at the
// lowest corner of the near plane, 0.1 yards in front of it (the loop at 0x6809E0 over the corners at 0x00C7BCD8). With
// the camera a few centimetres over the water, a tilt took a corner under, and the whole picture went to the dark blue of
// the deep while the eye, and our water, were still above it (Durotar, the owner). A jump over the loop leaves the
// camera's own height, which is what WaterReplacesSurface asks at: both change sides at the same moment.
#include "eyewater.h"
#include "common.h"
#include "config.h"

#include <windows.h>
#include <cstdint>
#include <cstring>

namespace
{
    constexpr uintptr_t kLoop = 0x006809E0;   // xor ecx, ecx: the loop's start; it ends at 0x00680A03
    // The whole loop; the corners' address (twice) is not compared.
    const uint8_t kCode[] = { 0x33, 0xC9, 0xD9, 0x81, 0, 0, 0, 0, 0xD8, 0x5D, 0xF4, 0xDF, 0xE0, 0xF6, 0xC4, 0x41, 0x74, 0x09,
                              0xD9, 0x81, 0, 0, 0, 0, 0xD9, 0x5D, 0xF4, 0x83, 0xC1, 0x0C, 0x83, 0xF9, 0x24, 0x76, 0xDF };
    const uint8_t kJump[2] = { 0xEB, sizeof(kCode) - 2 };
    bool g_checked = false, g_known = false, g_in = false;

    uintptr_t Site()
    {
        return kLoop - 0x00400000 + reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    }

    bool SafeRead(uintptr_t at, void* to, size_t n)
    {
        __try
        {
            memcpy(to, reinterpret_cast<const void*>(at), n);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    bool Check()
    {
        uint8_t have[sizeof(kCode)] = {};
        bool same = SafeRead(Site(), have, sizeof(have));
        for (size_t i = 0; same && i < sizeof(kCode); ++i)
            same = (i >= 4 && i < 8) || (i >= 20 && i < 24) || have[i] == kCode[i];
        if (!same)
            Log("water: the client's test for the camera under water is not as expected: left as it is");
        return same;
    }

    void Put(bool in)
    {
        const uintptr_t at = Site();
        const uint8_t* from = in ? kCode : kJump;
        uint8_t now[2] = {};
        if (!SafeRead(at, now, 2) || memcmp(now, from, 2) != 0)
        {
            g_known = false;   // another module changed it: hands off
            Log("water: the client's test for the camera under water was changed by another module: left as it is");
            return;
        }
        DWORD prot = 0;
        if (!VirtualProtect(reinterpret_cast<void*>(at), 2, PAGE_EXECUTE_READWRITE, &prot))
        {
            g_known = false;
            return;
        }
        memcpy(reinterpret_cast<void*>(at), in ? kJump : kCode, 2);
        VirtualProtect(reinterpret_cast<void*>(at), 2, prot, &prot);
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(at), 2);
        g_in = in;
        static bool logged = false;
        if (in && !logged)
            Log("water: the client asks for the water at the eye, not at the near plane's lowest corner");
        logged = logged || in;
    }
}

void EyeWaterFrameEnd()
{
    if (!g_checked)
    {
        g_checked = true;
        g_known = Check();
    }
    const bool want = g_cfg.master && g_cfg.water.enabled && g_cfg.water.surface > 0.0f;
    if (g_known && want != g_in)
        Put(want);
}

void EyeWaterDetach()
{
    if (g_known && g_in)
        Put(false);
}
