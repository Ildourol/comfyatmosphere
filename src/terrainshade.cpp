// terrainshade: the terrain's baked shadow, weakened while the sun shadows draw.
//
// Each terrain chunk carries a 64 x 64 map, baked offline for one sun direction, with the shade of the
// hills, trees and buildings around it. The client's terrain pixel shader reads it as the alpha of the
// chunk's blend map (the same texture whose x, y and z mix the ground layers), and draws a shaded texel
// at 70% brightness and with its specular gone:
//
//     colour = lerp(layer0, layer1, map.x) ... lerp(.., layerN, map.y / map.z)
//     out    = colour x (map.w x 0.3 + 0.7) x diffuse + colour.a x map.w x specular
//
// (disassembled from the shaders the client binds, 2026-09-29: one for each number of ground layers).
// The shade points one way at every hour, so with the sun shadows on it disagreed with them. The CVar
// mapShadows, and the console command setShadow, flip the client's "terrain shadows" flag and nothing in
// this client reads it.
//
// So each new pixel shader the client binds is disassembled once, and one that matches that pattern is
// swapped for a copy with map.w replaced by lerp(1, map.w, keep): keep = 1 is the client's own shader,
// 0 no baked shade. keep is in c31, which no client pixel shader uses (the highest is c9). A shader that
// uses the 0.3 / 0.7 of the shade but does not match the pattern is logged and left alone.

#define CINTERFACE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <d3d9.h>

#include "common.h"
#include "terrainshade.h"

#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
    constexpr size_t kSeenMax = 4096;
    // 0 = not a terrain shader, 1..4 = specular (layers), 5..8 = diffuse-only (layers + 4)
    std::unordered_map<IDirect3DPixelShader9*, int> g_seen;
    IDirect3DPixelShader9* g_copy[2][5] = {};   // [hasSpec][layers], layers 1..4
    bool g_copyFailed[2][5] = {};

    struct TerrainInfo
    {
        int layers;
        bool hasSpec;
    };

    int EncodeKind(int layers, bool hasSpec)
    {
        if (layers < 1 || layers > 4)
            return 0;
        return hasSpec ? layers : layers + 4;
    }

    TerrainInfo DecodeKind(int code)
    {
        if (code >= 1 && code <= 4)
            return { code, true };
        if (code >= 5 && code <= 8)
            return { code - 4, false };
        return { 0, false };
    }

    bool IsCopy(IDirect3DPixelShader9* ps)
    {
        for (int s = 0; s < 2; ++s)
            for (int i = 1; i < 5; ++i)
                if (g_copy[s][i] == ps)
                    return true;
        return false;
    }

    template <typename T> void SafeRelease(T*& p)
    {
        if (p) { p->lpVtbl->Release(p); p = nullptr; }
    }

    std::string Disassemble(IDirect3DPixelShader9* ps)
    {
        auto dis = reinterpret_cast<PFN_D3DDisassemble>(CompilerProc("D3DDisassemble"));
        UINT size = 0;
        if (!dis || FAILED(ps->lpVtbl->GetFunction(ps, nullptr, &size)) || size == 0 || size > 65536)
            return {};
        std::string code(size, '\0');
        if (FAILED(ps->lpVtbl->GetFunction(ps, &code[0], &size)))
            return {};
        OgBlob* text = nullptr;
        if (FAILED(dis(code.data(), size, 0, nullptr, &text)) || !text)
            return {};
        std::string out(static_cast<const char*>(text->lpVtbl->GetBufferPointer(text)),
                        text->lpVtbl->GetBufferSize(text));
        text->lpVtbl->Release(text);
        return out;
    }

    int Count(const std::string& s, const char* what)
    {
        int n = 0;
        for (size_t at = s.find(what); at != std::string::npos; at = s.find(what, at + 1))
            ++n;
        return n;
    }

    void SkipWs(const char*& p)
    {
        while (*p == ' ' || *p == '\t')
            ++p;
    }

    bool EatLit(const char*& p, const char* lit)
    {
        const size_t n = std::strlen(lit);
        if (std::strncmp(p, lit, n) != 0)
            return false;
        p += n;
        return true;
    }

    bool EatSep(const char*& p)
    {
        SkipWs(p);
        if (*p != ',')
            return false;
        ++p;
        SkipWs(p);
        return true;
    }

    bool EatEnd(const char* p)
    {
        SkipWs(p);
        return *p == '\0' || (p[0] == '/' && p[1] == '/');
    }

    bool ParseReg(const char*& p, char prefix, int& num)
    {
        if (*p != prefix)
            return false;
        ++p;
        if (*p < '0' || *p > '9')
            return false;
        int n = 0;
        while (*p >= '0' && *p <= '9')
        {
            if (n >= 100)
                return false;
            n = n * 10 + (*p - '0');
            ++p;
        }
        num = n;
        return true;
    }

    // Matches: mad rW.w, rY.w, c0.x, c0.y
    bool MatchMadShade(const std::string& line, int& outW)
    {
        const char* p = line.c_str();
        SkipWs(p);
        int w = -1, y = -1;
        if (!EatLit(p, "mad ")) return false;
        SkipWs(p);
        if (!ParseReg(p, 'r', w) || !EatLit(p, ".w") || !EatSep(p)) return false;
        if (!ParseReg(p, 'r', y) || !EatLit(p, ".w") || !EatSep(p)) return false;
        if (!EatLit(p, "c0.x") || !EatSep(p) || !EatLit(p, "c0.y") || !EatEnd(p)) return false;
        outW = w;
        return true;
    }

    // Matches: mul rX.xyz, rZ[.xyz], rW.w
    bool MatchMulShade(const std::string& line, int w, int& outX)
    {
        const char* p = line.c_str();
        SkipWs(p);
        int x = -1, z = -1, rw = -1;
        if (!EatLit(p, "mul ")) return false;
        SkipWs(p);
        if (!ParseReg(p, 'r', x) || !EatLit(p, ".xyz") || !EatSep(p)) return false;
        if (!ParseReg(p, 'r', z)) return false;
        EatLit(p, ".xyz");
        if (!EatSep(p)) return false;
        if (!ParseReg(p, 'r', rw) || rw != w || !EatLit(p, ".w") || !EatEnd(p)) return false;
        outX = x;
        return true;
    }

    // Matches: mul rX.xyz, rX[.xyz], v0[.xyz]
    bool MatchMulDiffuse(const std::string& line, int x)
    {
        const char* p = line.c_str();
        SkipWs(p);
        int d = -1, s = -1, v = -1;
        if (!EatLit(p, "mul ")) return false;
        SkipWs(p);
        if (!ParseReg(p, 'r', d) || d != x || !EatLit(p, ".xyz") || !EatSep(p)) return false;
        if (!ParseReg(p, 'r', s) || s != x) return false;
        EatLit(p, ".xyz");
        if (!EatSep(p)) return false;
        if (!ParseReg(p, 'v', v) || v != 0) return false;
        EatLit(p, ".xyz");
        return EatEnd(p);
    }

    // Matches: mov rX.w, c0.z
    bool MatchMovAlpha(const std::string& line, int x)
    {
        const char* p = line.c_str();
        SkipWs(p);
        int d = -1;
        if (!EatLit(p, "mov ")) return false;
        SkipWs(p);
        if (!ParseReg(p, 'r', d) || d != x || !EatLit(p, ".w") || !EatSep(p)) return false;
        return EatLit(p, "c0.z") && EatEnd(p);
    }

    // Matches: mov oC0, rX
    bool MatchMovOut(const std::string& line, int x)
    {
        const char* p = line.c_str();
        SkipWs(p);
        int s = -1;
        if (!EatLit(p, "mov ")) return false;
        SkipWs(p);
        if (!EatLit(p, "oC0") || !EatSep(p)) return false;
        if (!ParseReg(p, 'r', s) || s != x) return false;
        return EatEnd(p);
    }

    // Register-agnostic match for the diffuse-only terrain shader tail:
    //   mad rW.w, rY.w, c0.x, c0.y
    //   mul rX.xyz, rZ, rW.w
    //   mul rX.xyz, rX, v0
    //   mov rX.w, c0.z
    //   mov oC0, rX
    bool DiffuseOnlyTail(const std::string& t)
    {
        std::vector<std::string> lines;
        for (size_t pos = 0; pos < t.size(); )
        {
            const size_t nl = t.find('\n', pos);
            size_t end = (nl == std::string::npos) ? t.size() : nl;
            if (end > pos && t[end - 1] == '\r')
                --end;
            lines.push_back(t.substr(pos, end - pos));
            if (nl == std::string::npos)
                break;
            pos = nl + 1;
        }
        for (size_t i = 0; i < lines.size(); ++i)
        {
            int w = -1;
            if (!MatchMadShade(lines[i], w))
                continue;
            for (size_t j = i + 1; j < lines.size(); ++j)
            {
                int x = -1;
                if (!MatchMulShade(lines[j], w, x))
                    continue;
                bool gotDiff = false;
                bool gotAlpha = false;
                for (size_t k = j + 1; k < lines.size(); ++k)
                {
                    if (!gotDiff && MatchMulDiffuse(lines[k], x))
                        gotDiff = true;
                    else if (!gotAlpha && MatchMovAlpha(lines[k], x))
                        gotAlpha = true;
                    else if (gotDiff && gotAlpha && MatchMovOut(lines[k], x))
                        return true;
                }
            }
        }
        return false;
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

    // Matches either "def c0, 0.300000012, 0.699999988, 1, 0" (d3dcompiler_47) or
    // "def c0 = 3.00000012e-01, 6.99999988e-01, 1.00000000e+00, 0.00000000e+00" (vkd3d-shader).
    bool HasTerrainShadeDef(const std::string& t)
    {
        size_t pos = 0;
        while ((pos = t.find("def c0", pos)) != std::string::npos)
        {
            const char* p = t.c_str() + pos + 6;
            SkipWs(p);
            if (*p != ',' && *p != '=')
            {
                pos += 6;
                continue;
            }
            ++p;
            float vals[4] = {};
            bool ok = true;
            for (int i = 0; i < 4; ++i)
            {
                SkipWs(p);
                char* end = nullptr;
                vals[i] = std::strtof(p, &end);
                if (end == p)
                {
                    ok = false;
                    break;
                }
                p = end;
                if (i < 3)
                {
                    SkipWs(p);
                    if (*p != ',')
                    {
                        ok = false;
                        break;
                    }
                    ++p;
                }
            }
            if (ok &&
                std::fabs(vals[0] - 0.3f) < 1e-5f &&
                std::fabs(vals[1] - 0.7f) < 1e-5f &&
                std::fabs(vals[2] - 1.0f) < 1e-5f &&
                std::fabs(vals[3]) < 1e-5f)
                return true;
            pos += 6;
        }
        return false;
    }

    // Encoded kind (1..4 specular, 5..8 diffuse-only) if this is the client's terrain shader,
    // 0 if unrelated, or -1 if it uses the shade's constants in an unknown pattern.
    int TerrainLayers(const std::string& raw)
    {
        const std::string t = NormalizeAsm(raw);
        if (t.find("ps_2_0") == std::string::npos || !HasTerrainShadeDef(t))
            return 0;
        const int samplers = Count(t, "dcl_2d s");
        const int lerps    = Count(t, "lrp ");
        const int layers   = samplers - 1;
        const bool specTail = t.find("mad r2.w, r1.w, c0.x, c0.y") != std::string::npos &&
                              t.find("mul r0.w, r1.w, r0.w") != std::string::npos &&
                              t.find("mul r0.xyz, r0, r2.w") != std::string::npos &&
                              t.find("mul r1.xyz, r0.w, v1") != std::string::npos &&
                              t.find("mad r0.xyz, r0, v0, r1") != std::string::npos &&
                              Count(t, "texld ") == samplers;
        if (layers >= 1 && layers <= 4 && lerps == layers - 1 && Count(t, "texld ") == samplers)
        {
            if (specTail)
                return EncodeKind(layers, true);
            if (t.find("dcl v0.xyz") != std::string::npos &&
                t.find("dcl v1") == std::string::npos &&
                DiffuseOnlyTail(t))
                return EncodeKind(layers, false);
        }
        return -1;   // uses the shade's numbers, but not in the known pattern
    }

    IDirect3DPixelShader9* Copy(IDirect3DDevice9* dev, int layers, bool hasSpec)
    {
        if (layers < 1 || layers > 4)
            return nullptr;
        const int si = hasSpec ? 1 : 0;
        if (g_copy[si][layers] || g_copyFailed[si][layers])
            return g_copy[si][layers];
        static const char* kMix[4] = { "", "c = lerp(c, l1, m.x);", "c = lerp(c, l2, m.y);", "c = lerp(c, l3, m.z);" };
        std::string src = "struct In { float3 diffuse : COLOR0;";
        if (hasSpec)
            src += " float3 specular : COLOR1;";
        for (int i = 0; i <= layers; ++i)
            src += " float2 t" + std::to_string(i) + " : TEXCOORD" + std::to_string(i) + ";";
        src += " };\n";
        for (int i = 0; i <= layers; ++i)
            src += "sampler2D s" + std::to_string(i) + " : register(s" + std::to_string(i) + ");\n";
        src += "float4 gK : register(c31);\n"
               "float4 main(In i) : COLOR\n{\n";
        for (int i = 0; i < layers; ++i)
            src += "    float4 l" + std::to_string(i) + " = tex2D(s" + std::to_string(i) + ", i.t" +
                   std::to_string(i) + ");\n";
        src += "    float4 m = tex2D(s" + std::to_string(layers) + ", i.t" + std::to_string(layers) + ");\n"
               "    float4 c = l0;\n";
        for (int i = 1; i < layers; ++i)
            src += std::string("    ") + kMix[i] + "\n";
        src += "    float lit = lerp(1.0, m.w, gK.x);\n";
        if (hasSpec)
            src += "    float3 rgb = c.rgb * (lit * 0.3 + 0.7) * i.diffuse + (lit * c.w) * i.specular;\n";
        else
            src += "    float3 rgb = c.rgb * (lit * 0.3 + 0.7) * i.diffuse;\n";
        src += "    return float4(rgb, 1.0);\n}\n";

        auto compile = reinterpret_cast<PFN_D3DCompile>(CompilerProc("D3DCompile"));
        OgBlob* code = nullptr;
        OgBlob* errs = nullptr;
        const char* kind = hasSpec ? "specular" : "diffuse-only";
        if (!compile || FAILED(compile(src.c_str(), src.size(), "terrainshade", nullptr, nullptr, "main", "ps_2_0",
                                       0, 0, &code, &errs)) || !code)
        {
            Log("terrainshade: the %s copy for %d layers failed to compile: %s", kind, layers,
                errs ? static_cast<const char*>(errs->lpVtbl->GetBufferPointer(errs)) : "(no compiler)");
            g_copyFailed[si][layers] = true;
        }
        else if (FAILED(dev->lpVtbl->CreatePixelShader(dev, static_cast<const DWORD*>(code->lpVtbl->GetBufferPointer(code)),
                                                       &g_copy[si][layers])))
        {
            g_copy[si][layers] = nullptr;
            g_copyFailed[si][layers] = true;
            Log("terrainshade: the %s copy for %d layers could not be created", kind, layers);
        }
        else
        {
            Log("terrainshade: %s copy for %d ground layers ready", kind, layers);
        }
        if (code) code->lpVtbl->Release(code);
        if (errs) errs->lpVtbl->Release(errs);
        return g_copy[si][layers];
    }

    int Layers(IDirect3DPixelShader9* ps)
    {
        auto it = g_seen.find(ps);
        if (it != g_seen.end())
            return it->second;
        const std::string t = Disassemble(ps);
        const int code = t.empty() ? 0 : TerrainLayers(t);
        if (code > 0)
        {
            const TerrainInfo info = DecodeKind(code);
            Log("terrainshade: pixel shader %p is the terrain's, %d ground layers (%s)",
                ps, info.layers, info.hasSpec ? "specular" : "diffuse-only");
        }
        else if (code < 0)
            Log("terrainshade: pixel shader %p uses the terrain shade's numbers in an unknown way; left alone:\n%s",
                ps, t.c_str());
        // Full: start again rather than stop remembering (matching 9904524). With a cap that refused new
        // entries, every shader past the 256th was disassembled and logged on every draw of every frame.
        const int stored = code > 0 ? code : 0;
        if (g_seen.size() >= kSeenMax)
            g_seen.clear();
        g_seen[ps] = stored;
        return stored;
    }
}

IDirect3DPixelShader9* TerrainShadeSwap(IDirect3DDevice9* dev, IDirect3DPixelShader9* ps, float keep)
{
    if (!ps || keep >= 0.999f)
        return ps;
    const TerrainInfo info = DecodeKind(Layers(ps));
    if (info.layers <= 0)
        return ps;
    IDirect3DPixelShader9* copy = Copy(dev, info.layers, info.hasSpec);
    if (!copy)
        return ps;
    const float k[4] = { keep < 0.0f ? 0.0f : keep, 0.0f, 0.0f, 0.0f };
    dev->lpVtbl->SetPixelShaderConstantF(dev, 31, k, 1);
    return copy;
}

bool TerrainShadeIsTerrainPs(IDirect3DPixelShader9* ps)
{
    if (!ps)
        return false;
    if (IsCopy(ps))
        return true;
    return Layers(ps) > 0;
}

bool TerrainShadeIsTerrain(IDirect3DPixelShader9* ps)
{
    if (!ps)
        return false;
    if (IsCopy(ps))
        return true;
    auto it = g_seen.find(ps);
    return it != g_seen.end() && it->second > 0;
}

void TerrainShadeForget(IDirect3DPixelShader9* ps)
{
    if (!ps || IsCopy(ps))
        return;
    g_seen.erase(ps);
}

void TerrainShadeReset()
{
    for (int s = 0; s < 2; ++s)
    {
        for (int i = 0; i < 5; ++i)
        {
            SafeRelease(g_copy[s][i]);
            g_copyFailed[s][i] = false;
        }
    }
    g_seen.clear();
}
