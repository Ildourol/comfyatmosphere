// gameglow: the game's Full Screen Glow, turned up or down (2026-10-13, the owner: "the full screen glow is quite
// bright").
//
// With Full Screen Glow on, the client shrinks the world's image to a quarter, blurs it twice, and draws world and
// blur onto the screen in one full-screen pass. The probe of 2026-10-13 shows the three pixel shaders. The last one:
//
//     texld r1, t0, s0              the world
//     texld r0, t1, s1              the blur
//     lrp   r2.xyz, v0.z, r0, r1    the world mixed toward the blur by v0.z: the haze
//     mul   r0.xyz, r0, r0
//     mad   r0.xyz, r0, v0.w, r2    plus the blur squared by v0.w: the glow on what is bright
//
// Both amounts come in the full-screen quad's vertex colour, set by the zone and the hour. No CVar sets them. So each
// new pixel shader the client binds is disassembled once, and the one that matches is swapped for a copy that scales
// v0.z and v0.w by [colour] gameGlow (Game Glow), in c30, which no client pixel shader uses (the highest is c9;
// terrainshade.cpp takes c31). At 1 the client's own shader is bound.

#define CINTERFACE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <d3d9.h>

#include "common.h"
#include "gameglow.h"

#include <string>
#include <unordered_map>

namespace
{
    constexpr size_t kSeenMax = 4096;
    constexpr int    kRejectLogMax = 4;
    std::unordered_map<IDirect3DPixelShader9*, bool> g_seen;
    IDirect3DPixelShader9* g_rejectLogged[kRejectLogMax] = {};
    int g_rejectCount = 0;
    IDirect3DPixelShader9* g_copy = nullptr;
    bool g_copyFailed = false;

    const char* kCopyHlsl =
        "sampler2D sWorld : register(s0);\n"
        "sampler2D sBlur  : register(s1);\n"
        "float4 gScale : register(c30);\n"
        "float4 main(float2 t0 : TEXCOORD0, float2 t1 : TEXCOORD1, float4 v0 : COLOR0) : COLOR\n"
        "{\n"
        "    float3 world = tex2D(sWorld, t0).rgb;\n"
        "    float3 blur  = tex2D(sBlur, t1).rgb;\n"
        "    float3 rgb   = lerp(world, blur, saturate(v0.z * gScale.x)) + blur * blur * (v0.w * gScale.x);\n"
        "    return float4(rgb, 1.0);\n"
        "}\n";

    std::string Disassemble(IDirect3DPixelShader9* ps)
    {
        auto dis = reinterpret_cast<PFN_D3DDisassemble>(CompilerProc("D3DDisassemble"));
        UINT size = 0;
        if (!dis || FAILED(ps->lpVtbl->GetFunction(ps, nullptr, &size)) || size == 0 || size > 65536)
            return std::string();
        std::string code(size, '\0');
        if (FAILED(ps->lpVtbl->GetFunction(ps, &code[0], &size)))
            return std::string();
        OgBlob* text = nullptr;
        if (FAILED(dis(code.data(), size, 0, nullptr, &text)) || !text)
            return std::string();
        std::string t(static_cast<const char*>(text->lpVtbl->GetBufferPointer(text)), text->lpVtbl->GetBufferSize(text));
        text->lpVtbl->Release(text);
        return t;
    }

    // Normalize vkd3d-shader (Wine/Mac) disassembly to Microsoft D3DDisassemble style:
    // strip identity ".xyzw" swizzles and collapse repeated single-channel swizzles (".xxxx" -> ".x").
    std::string NormalizeAsm(const std::string& s)
    {
        std::string out;
        out.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i)
        {
            if (s[i] == '.' && i + 5 <= s.size())
            {
                const char next = (i + 5 < s.size()) ? s[i + 5] : '\0';
                const bool boundary = (next == '\0' || next == ',' || next == ' ' || next == '\t' ||
                                       next == '\r' || next == '\n');
                if (boundary)
                {
                    if (s.compare(i, 5, ".xyzw") == 0)
                    {
                        i += 4;
                        continue;
                    }
                    const char c = s[i + 1];
                    if ((c == 'x' || c == 'y' || c == 'z' || c == 'w') &&
                        s[i + 2] == c && s[i + 3] == c && s[i + 4] == c)
                    {
                        out += '.';
                        out += c;
                        i += 4;
                        continue;
                    }
                }
            }
            out += s[i];
        }
        return out;
    }

    // The composite, by its three arithmetic lines and its two samplers.
    bool IsGlowComposite(const std::string& t)
    {
        return t.find("lrp r2.xyz, v0.z, r0, r1") != std::string::npos &&
               t.find("mul r0.xyz, r0, r0") != std::string::npos &&
               t.find("mad r0.xyz, r0, v0.w, r2") != std::string::npos &&
               t.find("dcl_2d s1") != std::string::npos && t.find("dcl_2d s2") == std::string::npos;
    }

    bool IsGlowCandidateHint(const std::string& t)
    {
        return t.find("ps_2_0") != std::string::npos &&
               t.find("dcl_2d s0") != std::string::npos &&
               t.find("dcl_2d s1") != std::string::npos &&
               t.find("dcl_2d s2") == std::string::npos &&
               t.find("lrp") != std::string::npos &&
               (t.find("v0.z") != std::string::npos || t.find("v0.w") != std::string::npos);
    }

    void LogGlowCandidateMismatch(IDirect3DPixelShader9* ps, const std::string& t)
    {
        if (g_rejectCount >= kRejectLogMax || !IsGlowCandidateHint(t))
            return;
        for (int i = 0; i < g_rejectCount; ++i)
            if (g_rejectLogged[i] == ps)
                return;
        g_rejectLogged[g_rejectCount++] = ps;
        const bool hasLrp = t.find("lrp r2.xyz, v0.z, r0, r1") != std::string::npos;
        const bool hasMul = t.find("mul r0.xyz, r0, r0") != std::string::npos;
        const bool hasMad = t.find("mad r0.xyz, r0, v0.w, r2") != std::string::npos;
        size_t pos = t.find("ps_2_0");
        if (pos == std::string::npos)
            pos = 0;
        std::string flat;
        flat.reserve(248);
        for (size_t i = pos; i < t.size() && flat.size() < 240; ++i)
        {
            const char c = t[i];
            if (c == '\0' || c == '\r')
                continue;
            if (c == '\n')
                flat += " | ";
            else
                flat += c;
        }
        Log("gameglow: unrecognized ps_2_0 glow candidate %p (lrp=%d mul=%d mad=%d): %s",
            ps, hasLrp ? 1 : 0, hasMul ? 1 : 0, hasMad ? 1 : 0, flat.c_str());
    }

    bool IsGlow(IDirect3DPixelShader9* ps)
    {
        auto it = g_seen.find(ps);
        if (it != g_seen.end())
            return it->second;
        const std::string asmText = Disassemble(ps);
        const std::string norm = NormalizeAsm(asmText);
        const bool glow = IsGlowComposite(norm);
        if (glow)
            Log("gameglow: pixel shader %p is the Full Screen Glow's composite", ps);
        else
            LogGlowCandidateMismatch(ps, norm);
        // Full: start again rather than stop remembering (matching 9904524). With a cap that refused new
        // entries, every shader past the 256th was disassembled on every draw of every frame.
        if (g_seen.size() >= kSeenMax)
            g_seen.clear();
        g_seen[ps] = glow;
        return glow;
    }

    IDirect3DPixelShader9* Copy(IDirect3DDevice9* dev)
    {
        if (g_copy || g_copyFailed)
            return g_copy;
        auto compile = reinterpret_cast<PFN_D3DCompile>(CompilerProc("D3DCompile"));
        OgBlob* code = nullptr;
        OgBlob* errs = nullptr;
        if (!compile || FAILED(compile(kCopyHlsl, strlen(kCopyHlsl), "gameglow", nullptr, nullptr, "main", "ps_2_0", 0, 0,
                                       &code, &errs)) || !code)
        {
            Log("gameglow: the copy failed to compile: %s",
                errs ? static_cast<const char*>(errs->lpVtbl->GetBufferPointer(errs)) : "(no compiler)");
            g_copyFailed = true;
        }
        else if (FAILED(dev->lpVtbl->CreatePixelShader(dev, static_cast<const DWORD*>(code->lpVtbl->GetBufferPointer(code)),
                                                       &g_copy)))
        {
            g_copy = nullptr;
            g_copyFailed = true;
            Log("gameglow: the copy could not be created");
        }
        else
            Log("gameglow: copy ready");
        if (code) code->lpVtbl->Release(code);
        if (errs) errs->lpVtbl->Release(errs);
        return g_copy;
    }
}

IDirect3DPixelShader9* GameGlowSwap(IDirect3DDevice9* dev, IDirect3DPixelShader9* ps, float scale)
{
    if (!ps || (scale > 0.999f && scale < 1.001f) || !IsGlow(ps))
        return ps;
    IDirect3DPixelShader9* copy = Copy(dev);
    if (!copy)
        return ps;
    const float k[4] = { scale < 0.0f ? 0.0f : scale, 0.0f, 0.0f, 0.0f };
    dev->lpVtbl->SetPixelShaderConstantF(dev, 30, k, 1);
    return copy;
}

bool GameGlowIsCopy(IDirect3DPixelShader9* ps)
{
    return ps && ps == g_copy;
}

// The client frees its glow shader and makes another at each zone's loading screen, and an address freed is used
// again (2026-12-26, a red and green checker over the whole screen under water): the wave shader the client draws the
// screen with there was made where a glow shader had been, was taken for it, and our copy drew its first texture, a
// bump map, as the world.
void GameGlowForget(IDirect3DPixelShader9* ps)
{
    if (!ps || ps == g_copy)
        return;
    g_seen.erase(ps);
    for (int i = 0; i < g_rejectCount; )
    {
        if (g_rejectLogged[i] == ps)
            g_rejectLogged[i] = g_rejectLogged[--g_rejectCount], g_rejectLogged[g_rejectCount] = nullptr;
        else
            ++i;
    }
}

void GameGlowReset()
{
    if (g_copy)
    {
        g_copy->lpVtbl->Release(g_copy);
        g_copy = nullptr;
    }
    g_copyFailed = false;
    g_seen.clear();
    for (int i = 0; i < kRejectLogMax; ++i)
        g_rejectLogged[i] = nullptr;
    g_rejectCount = 0;
}
