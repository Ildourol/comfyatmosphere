// spells_light: Phase 1 semantic spell-light gathering from unit update fields and DBC metadata.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>

#include "spells_light.h"
#include "client.h"
#include "common.h"
#include "config.h"
#include "cvars.h"
#include "lamps.h"
#include "mapterrain.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
    // ---------------------------------------------------------------------------------------------
    // DBC reader (follows lights.cpp)

    struct Dbc
    {
        std::vector<uint8_t> data;
        uint32_t rows = 0, fields = 0, size = 0, strings = 0;

        bool Parse()
        {
            if (data.size() < 20 || memcmp(data.data(), "WDBC", 4) != 0)
                return false;
            memcpy(&rows, &data[4], 4);
            memcpy(&fields, &data[8], 4);
            memcpy(&size, &data[12], 4);
            memcpy(&strings, &data[16], 4);
            if (fields == 0 || size < fields * 4)
                return false;
            const uint64_t total = 20ull + static_cast<uint64_t>(rows) * size + strings;
            return total <= data.size();
        }

        void Free()
        {
            std::vector<uint8_t>().swap(data);
            rows = fields = size = strings = 0;
        }

        uint32_t U(uint32_t r, uint32_t f) const
        {
            if (r >= rows || f >= fields)
                return 0;
            const size_t off = 20 + static_cast<size_t>(r) * size + static_cast<size_t>(f) * 4;
            if (off + 4 > data.size())
                return 0;
            uint32_t v = 0;
            memcpy(&v, &data[off], 4);
            return v;
        }

        const char* S(uint32_t off) const
        {
            if (off >= strings)
                return "";
            const size_t base = 20 + static_cast<size_t>(rows) * size;
            if (base + strings > data.size())
                return "";
            const char* p = reinterpret_cast<const char*>(&data[base + off]);
            const size_t maxLen = strings - off;
            return memchr(p, '\0', maxLen) ? p : "";
        }
    };

    enum { kSpell, kVisual, kKit, kFxName, kFiles };
    const char* const kNames[kFiles] = {
        "DBFilesClient\\Spell.dbc",
        "DBFilesClient\\SpellVisual.dbc",
        "DBFilesClient\\SpellVisualKit.dbc",
        "DBFilesClient\\SpellVisualEffectName.dbc",
    };

    Dbc  g_dbc[kFiles];
    int  g_state[kFiles] = {};   // 0 unrequested/loading, 1 read, -1 failed
    bool g_ready = false;

    enum { kEnch, kItemVis, kItemVisFx, kEnchFiles };
    const char* const kEnchNames[kEnchFiles] = {
        "DBFilesClient\\SpellItemEnchantment.dbc",
        "DBFilesClient\\ItemVisuals.dbc",
        "DBFilesClient\\ItemVisualEffects.dbc",
    };

    Dbc  g_enchDbc[kEnchFiles];
    int  g_enchState[kEnchFiles] = {};   // 0 unrequested/loading, 1 read, -1 failed
    bool g_enchReady = false;

    // ---------------------------------------------------------------------------------------------
    // Spell metadata & FX classification

    enum FxFlags : uint8_t
    {
        kFxFire   = 1 << 0,
        kFxFrost  = 1 << 1,
        kFxShadow = 1 << 2,
        kFxHoly   = 1 << 3,
        kFxNature = 1 << 4,
        kFxArcane = 1 << 5,
        kFxHeal   = 1 << 6,
        kFxMana   = 1 << 7,
    };

    struct SpellMeta
    {
        float r = 0.0f, g = 0.0f, b = 0.0f;
        bool  hasColor    = false;
        bool  hasAuraGlow = false;   // true only for spells with SpellVisual != 0 && StateKit != 0
        bool  hasBuffGlow = false;   // true for spells with hasColor && SpellVisual != 0
        bool  isTotem     = false;
        bool  isHeal      = false;   // targeted heal/resurrection cast: also illuminates the target unit
    };

    struct EnchantMeta
    {
        float r = 0.0f, g = 0.0f, b = 0.0f;
        bool  hasColor = false;
    };

    std::unordered_map<uint32_t, SpellMeta>   g_spells;
    std::unordered_map<uint32_t, EnchantMeta> g_enchants;

    bool ContainsCI(const char* hay, const char* needle)
    {
        if (!hay || !*hay || !needle || !*needle)
            return false;
        for (const char* p = hay; *p; ++p)
        {
            const char* a = p;
            const char* b = needle;
            while (*a && *b && tolower(static_cast<unsigned char>(*a)) == *b)
            {
                ++a;
                ++b;
            }
            if (!*b)
                return true;
        }
        return false;
    }

    uint8_t ClassifyFxPath(const char* path)
    {
        if (!path || !*path)
            return 0;
        uint8_t flags = 0;
        if (ContainsCI(path, "fire") || ContainsCI(path, "flame") || ContainsCI(path, "molten"))
            flags |= kFxFire;
        if (ContainsCI(path, "frost") || ContainsCI(path, "_ice") || ContainsCI(path, "ice_") ||
            ContainsCI(path, "icebarrier") || ContainsCI(path, "iceblock") || ContainsCI(path, "blizz"))
            flags |= kFxFrost;
        if (ContainsCI(path, "shadow") || ContainsCI(path, "curse") || ContainsCI(path, "void") || ContainsCI(path, "dark"))
            flags |= kFxShadow;
        const bool holyLight = ContainsCI(path, "light") && !ContainsCI(path, "lightning");
        if (ContainsCI(path, "holy") || ContainsCI(path, "divine") || holyLight || ContainsCI(path, "heal"))
            flags |= kFxHoly;
        if (ContainsCI(path, "heal"))
            flags |= kFxHeal;
        if (ContainsCI(path, "nature") || ContainsCI(path, "leaf") || ContainsCI(path, "emerald") ||
            ContainsCI(path, "poison") || ContainsCI(path, "earth"))
            flags |= kFxNature;
        if (ContainsCI(path, "arcane") || ContainsCI(path, "magic") || ContainsCI(path, "mana") || ContainsCI(path, "portal"))
            flags |= kFxArcane;
        if (ContainsCI(path, "mana"))
            flags |= kFxMana;
        return flags;
    }

    void SchoolColor(uint32_t school, float& r, float& g, float& b, bool& hasColor)
    {
        hasColor = true;
        switch (school)
        {
            case 1: r = 1.00f; g = 0.85f; b = 0.45f; break;   // Holy
            case 2: r = 1.00f; g = 0.48f; b = 0.14f; break;   // Fire
            case 3: r = 0.35f; g = 0.92f; b = 0.35f; break;   // Nature
            case 4: r = 0.35f; g = 0.72f; b = 1.00f; break;   // Frost
            case 5: r = 0.62f; g = 0.28f; b = 0.95f; break;   // Shadow
            case 6: r = 0.72f; g = 0.45f; b = 1.00f; break;   // Arcane
            default: hasColor = false; break;
        }
    }

    void BuildSpellMeta()
    {
        g_spells.clear();

        // 1. SpellVisualEffectName.dbc: f[0] = id, f[2] = model path string
        std::unordered_map<uint32_t, uint8_t> fxFlags;
        if (g_state[kFxName] > 0 && g_dbc[kFxName].fields >= 3)
        {
            const Dbc& d = g_dbc[kFxName];
            fxFlags.reserve(d.rows);
            for (uint32_t r = 0; r < d.rows; ++r)
            {
                const uint8_t fl = ClassifyFxPath(d.S(d.U(r, 2)));
                if (fl)
                    fxFlags[d.U(r, 0)] = fl;
            }
        }

        // 2. SpellVisualKit.dbc: f[0] = id, f[4..12] = SpellVisualEffectName IDs (skip f[1..3] and f[13])
        std::unordered_map<uint32_t, uint8_t> kitFlags;
        if (g_state[kKit] > 0 && g_dbc[kKit].fields >= 13 && !fxFlags.empty())
        {
            const Dbc& d = g_dbc[kKit];
            kitFlags.reserve(d.rows);
            for (uint32_t r = 0; r < d.rows; ++r)
            {
                uint8_t fl = 0;
                for (uint32_t f = 4; f <= 12; ++f)
                {
                    const uint32_t fxId = d.U(r, f);
                    if (fxId)
                    {
                        auto it = fxFlags.find(fxId);
                        if (it != fxFlags.end())
                            fl |= it->second;
                    }
                }
                if (fl)
                    kitFlags[d.U(r, 0)] = fl;
            }
        }
        fxFlags.clear();

        // 3. SpellVisual.dbc: f[0] = id, f[1..5] = PrecastKit, CastKit, ImpactKit, StateKit, ChannelKit
        std::unordered_map<uint32_t, uint8_t> visualFlags;
        std::unordered_map<uint32_t, uint8_t> stateVisualFlags;
        std::unordered_map<uint32_t, bool>    hasStateKit;
        if (g_state[kVisual] > 0 && g_dbc[kVisual].fields >= 6)
        {
            const Dbc& d = g_dbc[kVisual];
            visualFlags.reserve(d.rows);
            stateVisualFlags.reserve(d.rows / 2);
            hasStateKit.reserve(d.rows / 2);
            for (uint32_t r = 0; r < d.rows; ++r)
            {
                const uint32_t visId = d.U(r, 0);
                uint8_t fl = 0;
                uint8_t sfl = 0;
                const uint32_t stateKit = d.U(r, 4);
                if (stateKit)
                {
                    hasStateKit[visId] = true;
                    if (!kitFlags.empty())
                    {
                        auto it = kitFlags.find(stateKit);
                        if (it != kitFlags.end())
                            sfl = it->second;
                    }
                }
                if (!kitFlags.empty())
                {
                    for (uint32_t f = 1; f <= 5; ++f)
                    {
                        const uint32_t kitId = d.U(r, f);
                        if (kitId)
                        {
                            auto it = kitFlags.find(kitId);
                            if (it != kitFlags.end())
                                fl |= it->second;
                        }
                    }
                }
                if (fl)
                    visualFlags[visId] = fl;
                if (sfl)
                    stateVisualFlags[visId] = sfl;
            }
        }
        kitFlags.clear();

        // 4. Spell.dbc: f[0]=id, f[1]=school, f[6]=Attributes, f[7]=AttributesEx, f[61..63]=Effect[0..2], f[115]=SpellVisual
        if (g_state[kSpell] > 0 && g_dbc[kSpell].fields >= 116)
        {
            const Dbc& d = g_dbc[kSpell];
            g_spells.reserve(d.rows / 2);
            size_t auraCount = 0;
            for (uint32_t r = 0; r < d.rows; ++r)
            {
                const uint32_t id      = d.U(r, 0);
                const uint32_t attrs   = d.U(r, 6);
                const uint32_t attrsEx = d.U(r, 7);
                // Skip passive (0x40), hidden clientside (0x80), and hidden-from-aura-bar (Ex 0x10000000) spells.
                if (!id || (attrs & (0x40u | 0x80u)) != 0 || (attrsEx & 0x10000000u) != 0)
                    continue;

                const uint32_t school = d.U(r, 1);
                bool isTotem = false;
                bool isHeal  = false;
                for (uint32_t f = 61; f <= 63; ++f)
                {
                    const uint32_t eff = d.U(r, f);
                    if (eff >= 87 && eff <= 90)
                        isTotem = true;
                    // Heal (10), Resurrect (18/113), Lay on Hands / Heal Max Health (67), Heal Pct (75).
                    if (eff == 10 || eff == 18 || eff == 67 || eff == 75 || eff == 113)
                        isHeal = true;
                }
                // Scripted heals that use non-heal effect types: Flash of Light, Holy Shock, Earth Shield.
                if (!isHeal)
                {
                    switch (id)
                    {
                        case 19750: case 19939: case 19940: case 19941:
                        case 19942: case 19943: case 51743:
                        case 20473: case 20929: case 20930: case 51786:
                        case 45525: case 51525: case 51526:
                            isHeal = true;
                            break;
                        default:
                            break;
                    }
                }
                // EffectApplyAuraName[0..2] at f[91..93]: PERIODIC_HEAL (8: Renew/Rejuv/Mend Pet/Health Funnel/Healing Rain),
                // SCHOOL_ABSORB (69: Power Word: Shield and custom shields).
                if (!isHeal && d.fields >= 94)
                {
                    for (uint32_t f = 91; f <= 93; ++f)
                    {
                        const uint32_t aura = d.U(r, f);
                        if (aura == 8 || aura == 69)
                            isHeal = true;
                    }
                }

                uint8_t fl = 0;
                uint8_t sfl = 0;
                bool spellHasStateKit = false;
                const uint32_t visId = d.U(r, 115);
                if (visId)
                {
                    if (!visualFlags.empty())
                    {
                        auto it = visualFlags.find(visId);
                        if (it != visualFlags.end())
                            fl = it->second;
                    }
                    if (!stateVisualFlags.empty())
                    {
                        auto it = stateVisualFlags.find(visId);
                        if (it != stateVisualFlags.end())
                            sfl = it->second;
                    }
                    auto sit = hasStateKit.find(visId);
                    spellHasStateKit = (sit != hasStateKit.end() && sit->second);
                }

                SpellMeta m;
                m.isTotem = isTotem;
                m.isHeal  = isHeal;
                SchoolColor(school, m.r, m.g, m.b, m.hasColor);

                if (!m.hasColor && fl != 0)
                {
                    if (fl & kFxFire)        SchoolColor(2, m.r, m.g, m.b, m.hasColor);
                    else if (fl & kFxFrost)  SchoolColor(4, m.r, m.g, m.b, m.hasColor);
                    else if (fl & kFxShadow) SchoolColor(5, m.r, m.g, m.b, m.hasColor);
                    else if (fl & kFxHoly)   SchoolColor(1, m.r, m.g, m.b, m.hasColor);
                    else if (fl & kFxNature) SchoolColor(3, m.r, m.g, m.b, m.hasColor);
                    else if (fl & kFxArcane) SchoolColor(6, m.r, m.g, m.b, m.hasColor);
                }

                // Slight refinement from effect path keywords
                if (m.hasColor)
                {
                    const uint8_t rfl = sfl ? sfl : fl;
                    if ((rfl & kFxHeal) && (school == 1 || school == 3 || school == 0))
                    {
                        m.r = m.r * 0.7f + 0.75f * 0.3f;
                        m.g = m.g * 0.7f + 0.96f * 0.3f;
                        m.b = m.b * 0.7f + 0.42f * 0.3f;
                    }
                    else if ((rfl & kFxMana) && school == 6)
                    {
                        m.r = 0.45f;
                        m.g = 0.65f;
                        m.b = 1.00f;
                    }
                }

                // Only emit continuous aura lights for spells with an actual persistent StateKit visual in game
                // unless includeBuffs is enabled (any spell with a SpellVisual).
                m.hasBuffGlow = m.hasColor && visId != 0;
                m.hasAuraGlow = m.hasBuffGlow && spellHasStateKit;
                if (m.hasAuraGlow)
                    ++auraCount;

                if (m.isHeal && !m.hasColor)
                {
                    m.r = 1.00f;
                    m.g = 0.88f;
                    m.b = 0.55f;
                }

                if (m.hasColor || m.isTotem || m.isHeal)
                    g_spells[id] = m;
            }
            Log("spells_light: cached %zu active spells (%zu with persistent aura StateKit)", g_spells.size(), auraCount);
            return;
        }

        Log("spells_light: cached %zu active spells", g_spells.size());
    }

    EnchantMeta ClassifyEnchantFxPath(const char* path)
    {
        EnchantMeta em;
        if (!path || !*path)
            return em;
        if (ContainsCI(path, "redflame") || ContainsCI(path, "redglow") ||
            ContainsCI(path, "fire") || ContainsCI(path, "molten"))
        {
            em.r = 1.00f; em.g = 0.48f; em.b = 0.14f; em.hasColor = true;
        }
        else if (ContainsCI(path, "blueflame") || ContainsCI(path, "blueglow") ||
                 ContainsCI(path, "frost") || ContainsCI(path, "ice"))
        {
            em.r = 0.35f; em.g = 0.72f; em.b = 1.00f; em.hasColor = true;
        }
        else if (ContainsCI(path, "poison") || ContainsCI(path, "green") || ContainsCI(path, "nature"))
        {
            em.r = 0.35f; em.g = 0.92f; em.b = 0.35f; em.hasColor = true;
        }
        else if (ContainsCI(path, "blackflame") || ContainsCI(path, "blackglow") ||
                 ContainsCI(path, "black") || ContainsCI(path, "shadow") || ContainsCI(path, "skull") ||
                 ContainsCI(path, "purple") || ContainsCI(path, "unholy"))
        {
            em.r = 0.62f; em.g = 0.28f; em.b = 0.95f; em.hasColor = true;
        }
        else if (ContainsCI(path, "shaman_rock"))
        {
            em.r = 0.85f; em.g = 0.65f; em.b = 0.35f; em.hasColor = true;
        }
        else if (ContainsCI(path, "shaman_wind"))
        {
            em.r = 0.65f; em.g = 0.85f; em.b = 1.00f; em.hasColor = true;
        }
        else if (ContainsCI(path, "yellow") || ContainsCI(path, "holy") ||
                 ContainsCI(path, "crusader") || ContainsCI(path, "golden"))
        {
            em.r = 1.00f; em.g = 0.85f; em.b = 0.45f; em.hasColor = true;
        }
        else if (ContainsCI(path, "sparkle") || ContainsCI(path, "white"))
        {
            em.r = 0.92f; em.g = 0.94f; em.b = 1.00f; em.hasColor = true;
        }
        return em;
    }

    void BuildEnchantMeta()
    {
        g_enchants.clear();

        // 1. ItemVisualEffects.dbc: f[0] = id, f[1] = model path string
        std::unordered_map<uint32_t, EnchantMeta> fxColors;
        if (g_enchState[kItemVisFx] > 0 && g_enchDbc[kItemVisFx].fields >= 2)
        {
            const Dbc& d = g_enchDbc[kItemVisFx];
            fxColors.reserve(d.rows);
            for (uint32_t r = 0; r < d.rows; ++r)
            {
                const EnchantMeta em = ClassifyEnchantFxPath(d.S(d.U(r, 1)));
                if (em.hasColor)
                    fxColors[d.U(r, 0)] = em;
            }
        }

        // 2. ItemVisuals.dbc: f[0] = id, f[1..5] = ItemVisualEffects ids
        std::unordered_map<uint32_t, EnchantMeta> visColors;
        if (g_enchState[kItemVis] > 0 && g_enchDbc[kItemVis].fields >= 6 && !fxColors.empty())
        {
            const Dbc& d = g_enchDbc[kItemVis];
            visColors.reserve(d.rows);
            for (uint32_t r = 0; r < d.rows; ++r)
            {
                float rSum = 0.0f, gSum = 0.0f, bSum = 0.0f;
                int count = 0;
                for (uint32_t f = 1; f <= 5; ++f)
                {
                    const uint32_t fxId = d.U(r, f);
                    if (!fxId)
                        continue;
                    auto it = fxColors.find(fxId);
                    if (it != fxColors.end())
                    {
                        rSum += it->second.r;
                        gSum += it->second.g;
                        bSum += it->second.b;
                        ++count;
                    }
                }
                if (count > 0)
                {
                    EnchantMeta em;
                    em.r = rSum / count;
                    em.g = gSum / count;
                    em.b = bSum / count;
                    em.hasColor = true;
                    visColors[d.U(r, 0)] = em;
                }
            }
        }
        fxColors.clear();

        // 3. SpellItemEnchantment.dbc: f[0] = id, f[22] = ItemVisuals id
        if (g_enchState[kEnch] > 0 && g_enchDbc[kEnch].fields >= 24 && !visColors.empty())
        {
            const Dbc& d = g_enchDbc[kEnch];
            g_enchants.reserve(d.rows / 2);
            for (uint32_t r = 0; r < d.rows; ++r)
            {
                const uint32_t id = d.U(r, 0);
                const uint32_t visId = d.U(r, 22);
                if (!id || !visId)
                    continue;
                auto it = visColors.find(visId);
                if (it != visColors.end())
                    g_enchants[id] = it->second;
            }
        }

        Log("spells_light: cached %zu weapon enchants", g_enchants.size());
    }

    // ---------------------------------------------------------------------------------------------
    // Frustum & math helpers (matching lamps.cpp)

    struct Frustum
    {
        float plane[5][4];
    };

    Frustum MakeFrustum(const D3DMATRIX& m)
    {
        auto col = [&](int c, float out[4]) {
            for (int r = 0; r < 4; ++r)
                out[r] = m.m[r][c];
        };
        float x[4], y[4], z[4], w[4];
        col(0, x);
        col(1, y);
        col(2, z);
        col(3, w);
        Frustum f;
        for (int k = 0; k < 4; ++k)
        {
            f.plane[0][k] = w[k] + x[k];
            f.plane[1][k] = w[k] - x[k];
            f.plane[2][k] = w[k] + y[k];
            f.plane[3][k] = w[k] - y[k];
            f.plane[4][k] = z[k];
        }
        for (float* p : f.plane)
        {
            const float len = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
            if (len > 1e-9f)
                for (int k = 0; k < 4; ++k)
                    p[k] /= len;
        }
        return f;
    }

    bool InView(const Frustum& f, const float p[3], float radius)
    {
        for (const float* q : f.plane)
            if (q[0] * p[0] + q[1] * p[1] + q[2] * p[2] + q[3] < -radius)
                return false;
        return true;
    }

    float Len3(const float v[3]) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

    // ---------------------------------------------------------------------------------------------
    // Clustering & smooth fade state

    struct Candidate
    {
        uint32_t spellId;
        float    abs[3];
        float    colour[3];
        float    reach;
        float    weightSum;
    };

    struct HeldSpellLight
    {
        uint32_t spellId = 0;
        int      cell[3] = {};
        float    abs[3]  = {};
        float    colour[3] = {};
        float    reach   = 0.0f;
        float    weight  = 0.0f;
        bool     active  = false;
    };

    struct ProjSighting
    {
        float abs[3];
        float colour[3];
        float size;
    };

    struct HeldProjLight
    {
        float  abs[3] = {};
        float  colour[3] = {};
        float  reach = 0.0f;
        float  weight = 0.0f;
        double lastMoveTime = 0.0;
        bool   active = false;
    };

    // Disambiguate shared spell textures (e.g. warlock drains sharing SoulBeam) using addon comfyCast hint.
    bool CastHintColour(const char* name, float out[3])
    {
        if (!name || !name[0])
            return false;
        struct Hint { const char* spell; float r, g, b; };
        static const Hint kHints[] = {
            { "Drain Life",      0.20f, 1.00f, 0.30f },
            { "Drain Soul",      0.72f, 0.25f, 1.00f },
            { "Drain Mana",      0.25f, 0.55f, 1.00f },
            { "Health Funnel",   1.00f, 0.22f, 0.18f },
            { "Mind Flay",       0.62f, 0.32f, 1.00f },
            { "Chain Lightning", 0.55f, 0.85f, 1.00f },
            { "Fireball",        1.00f, 0.48f, 0.14f },
            { "Pyroblast",       1.00f, 0.38f, 0.08f },
            { "Soul Fire",       1.00f, 0.42f, 0.10f },
            { "Frostbolt",       0.32f, 0.72f, 1.00f },
            { "Arcane Missiles", 0.78f, 0.48f, 1.00f },
            { "Shadow Bolt",     0.64f, 0.22f, 0.95f },
            { "Death Coil",      0.30f, 0.95f, 0.38f },
            { "Wrath",           0.40f, 1.00f, 0.45f },
            { "Lightning Bolt",  0.50f, 0.82f, 1.00f },
        };
        for (const Hint& h : kHints)
        {
            if (_stricmp(name, h.spell) == 0)
            {
                out[0] = h.r; out[1] = h.g; out[2] = h.b;
                return true;
            }
        }
        return false;
    }

    constexpr float  kClusterDist   = 2.5f;
    constexpr float  kProjCluster   = 3.0f;
    constexpr float  kFadeTau       = 0.18f;
    constexpr float  kHealFadeTau   = 0.09f;
    constexpr float  kProjFadeTau   = 0.08f;
    constexpr size_t kMaxHeldLights = 128;
    constexpr size_t kMaxProjSight  = 96;
    constexpr size_t kMaxProjHeld   = 32;

    std::vector<HeldSpellLight> g_held;
    std::vector<ProjSighting>   g_projSightings;
    std::vector<HeldProjLight>  g_projHeld;
    double g_lastTime = 0.0;
    double g_projLastTime = 0.0;

    int g_lastProjSight  = 0;
    int g_lastProjClust  = 0;
    int g_lastProjEmit   = 0;
    int g_lastProjSkipStatic = 0;
    int g_lastUnits      = 0;
    int g_lastCastRaw    = 0;
    int g_lastHealTgt    = 0;
    int g_lastChanRaw    = 0;
    int g_lastTotemRaw   = 0;
    int g_lastAuraRaw    = 0;
    int g_lastDynRaw     = 0;
    int g_lastEnchCand   = 0;
    int g_lastAoeCand    = 0;
    int g_lastDropDist   = 0;
    int g_lastDropView   = 0;
    int g_lastCandidates = 0;
    int g_lastClustered  = 0;
    int g_lastEmitted    = 0;
    bool g_lastSelfFound = false;
    bool g_lastSelfDead  = false;
    bool g_lastSelfStealth = false;
    uint32_t g_lastSelfCast = 0;
    uint32_t g_lastSelfChan = 0;
    uint32_t g_lastSelfCreated = 0;
    int g_lastSelfAuraCount = 0;
    uint32_t g_lastSelfAuras[8] = {};
    std::vector<LampLight> g_lastLights;
    bool g_prevEnabled = false;
    bool g_prevAuras   = false;
    bool g_logNextGather = false;

    void CellOf(const float p[3], int cell[3])
    {
        for (int i = 0; i < 3; ++i)
            cell[i] = static_cast<int>(floorf(p[i] / kClusterDist));
    }

    void ResetLastStats()
    {
        g_lastProjSight = g_lastProjClust = g_lastProjEmit = g_lastProjSkipStatic = 0;
        g_lastUnits = 0;
        g_lastCastRaw = g_lastHealTgt = g_lastChanRaw = g_lastTotemRaw = g_lastAuraRaw = 0;
        g_lastDynRaw = g_lastEnchCand = g_lastAoeCand = 0;
        g_lastDropDist = g_lastDropView = 0;
        g_lastCandidates = g_lastClustered = g_lastEmitted = 0;
        g_lastSelfFound = g_lastSelfDead = g_lastSelfStealth = false;
        g_lastSelfCast = g_lastSelfChan = g_lastSelfCreated = 0;
        g_lastSelfAuraCount = 0;
        memset(g_lastSelfAuras, 0, sizeof(g_lastSelfAuras));
        g_lastLights.clear();
    }

    void ClearFadeState()
    {
        g_held.clear();
        g_projSightings.clear();
        g_projHeld.clear();
        g_lastTime = 0.0;
        g_projLastTime = 0.0;
        ResetLastStats();
    }
}

bool SpellLightActive()
{
    return g_cfg.spells.enabled && g_ready;
}

bool SpellsWantsDraws()
{
    return g_cfg.spells.enabled && g_cfg.spells.projectiles && g_ready;
}

void SpellsNoteDrawSighting(const float absPos[3], const float colour[3], float size)
{
    if (!SpellsWantsDraws() || g_projSightings.size() >= kMaxProjSight)
        return;
    ProjSighting s;
    for (int k = 0; k < 3; ++k)
    {
        s.abs[k] = absPos[k];
        s.colour[k] = colour[k];
    }
    s.size = size;
    g_projSightings.push_back(s);
}

void SpellsWorldEnded()
{
    if (!SpellsWantsDraws())
    {
        g_projSightings.clear();
        g_projHeld.clear();
        g_projLastTime = 0.0;
        ResetLastStats();
        return;
    }
    g_lastProjSight = static_cast<int>(g_projSightings.size());
    struct PCluster { float abs[3], col[3], size, w; };
    static std::vector<PCluster> clusters;
    clusters.clear();
    if (clusters.capacity() < kMaxProjSight)
        clusters.reserve(kMaxProjSight);
    const float c2 = kProjCluster * kProjCluster;
    for (const ProjSighting& s : g_projSightings)
    {
        const float sw = (std::max)(s.colour[0], (std::max)(s.colour[1], s.colour[2]));
        bool merged = false;
        for (PCluster& d : clusters)
        {
            const float dx = d.abs[0] - s.abs[0], dy = d.abs[1] - s.abs[1], dz = d.abs[2] - s.abs[2];
            if (dx * dx + dy * dy + dz * dz <= c2)
            {
                const float tw = d.w + sw;
                if (tw > 1e-6f)
                {
                    for (int k = 0; k < 3; ++k)
                        d.abs[k] = (d.abs[k] * d.w + s.abs[k] * sw) / tw;
                }
                if (sw > d.w)
                    for (int k = 0; k < 3; ++k) d.col[k] = s.colour[k];
                d.w = (std::max)(d.w, sw);
                d.size = (std::max)(d.size, s.size);
                merged = true;
                break;
            }
        }
        if (!merged)
        {
            PCluster pc;
            for (int k = 0; k < 3; ++k) { pc.abs[k] = s.abs[k]; pc.col[k] = s.colour[k]; }
            pc.size = s.size;
            pc.w = sw;
            clusters.push_back(pc);
        }
    }
    g_projSightings.clear();
    g_lastProjClust = static_cast<int>(clusters.size());

    const double now = Now();
    const double dtRaw = g_projLastTime > 0.0 ? (now - g_projLastTime) : 0.0;
    const bool fresh = g_projLastTime <= 0.0 || dtRaw < 0.0 || dtRaw > 0.5;
    const float dt = fresh ? 0.0f : static_cast<float>((std::min)(dtRaw, 0.2));
    const float alpha = fresh ? 1.0f : (1.0f - expf(-dt / kProjFadeTau));
    g_projLastTime = now;
    if (fresh)
        g_projHeld.clear();
    for (HeldProjLight& h : g_projHeld)
        h.active = false;

    const float radiusScale = (std::max)(0.0f, (std::min)(2.0f, g_cfg.spells.radiusScale * 0.01f));
    if (radiusScale <= 0.0f)
    {
        g_projHeld.clear();
        return;
    }
    float castHintCol[3] = {};
    const bool hasCastHint = CastHintColour(CVarsCastName(), castHintCol);
    for (const PCluster& c : clusters)
    {
        HeldProjLight* match = nullptr;
        float bestD2 = 2.5f * 2.5f;
        float colEff[3] = { c.col[0], c.col[1], c.col[2] };
        if (hasCastHint)
        {
            // Nudge toward active spell's canonical hue while retaining draw brightness/variation.
            for (int k = 0; k < 3; ++k)
                colEff[k] = colEff[k] * 0.45f + castHintCol[k] * 0.55f;
        }
        const float cLen = sqrtf(colEff[0] * colEff[0] + colEff[1] * colEff[1] + colEff[2] * colEff[2]);
        for (HeldProjLight& h : g_projHeld)
        {
            if (h.active)
                continue;
            const float dx = h.abs[0] - c.abs[0], dy = h.abs[1] - c.abs[1], dz = h.abs[2] - c.abs[2];
            const float d2 = dx * dx + dy * dy + dz * dz;
            if (d2 >= bestD2)
                continue;
            const float hLen = sqrtf(h.colour[0] * h.colour[0] + h.colour[1] * h.colour[1] + h.colour[2] * h.colour[2]);
            const float dot = (cLen > 1e-4f && hLen > 1e-4f)
                ? (colEff[0] * h.colour[0] + colEff[1] * h.colour[1] + colEff[2] * h.colour[2]) / (cLen * hLen)
                : 0.0f;
            if (dot < 0.70f)
                continue;
            bestD2 = d2;
            match = &h;
        }
        // Suppress lingering warm fire impact bursts stationary for > 0.22 s (ported from spelllight v13).
        if (match)
        {
            const float mdx = match->abs[0] - c.abs[0], mdy = match->abs[1] - c.abs[1], mdz = match->abs[2] - c.abs[2];
            const bool moved = (mdx * mdx + mdy * mdy + mdz * mdz) > (0.35f * 0.35f);
            if (moved || match->lastMoveTime <= 0.0)
                match->lastMoveTime = now;
            const bool warmFire = colEff[0] > colEff[2] * 1.6f && colEff[0] > 0.45f;
            if (warmFire && !moved && (now - match->lastMoveTime) > 0.22)
                continue;
        }
        if (!match && g_projHeld.size() < kMaxProjHeld)
        {
            HeldProjLight h;
            h.weight = fresh ? 1.0f : 0.35f;
            g_projHeld.push_back(h);
            match = &g_projHeld.back();
        }
        if (match)
        {
            for (int k = 0; k < 3; ++k) { match->abs[k] = c.abs[k]; match->colour[k] = c.col[k]; }
            match->reach = (std::min)(13.0f, (std::max)(6.0f, 4.5f + c.size * 2.5f)) * radiusScale;
            match->active = true;
        }
    }
    for (size_t i = 0; i < g_projHeld.size();)
    {
        HeldProjLight& h = g_projHeld[i];
        const float target = h.active ? 1.0f : 0.0f;
        h.weight += (target - h.weight) * alpha;
        if (!h.active && h.weight < 0.03f)
        {
            g_projHeld[i] = g_projHeld.back();
            g_projHeld.pop_back();
            continue;
        }
        ++i;
    }
}

void SpellsFrame()
{
    if (!g_cfg.spells.enabled)
    {
        g_prevEnabled = false;
        g_prevAuras   = g_cfg.spells.auras;
        ClearFadeState();
        if (!g_ready)
        {
            for (int i = 0; i < kFiles; ++i)
            {
                if (g_state[i] != 0)
                {
                    g_dbc[i].Free();
                    g_state[i] = 0;
                }
            }
        }
        if (!g_cfg.spells.weaponEnchants && !g_enchReady)
        {
            for (int i = 0; i < kEnchFiles; ++i)
            {
                if (g_enchState[i] != 0)
                {
                    g_enchDbc[i].Free();
                    g_enchState[i] = 0;
                }
            }
        }
        return;
    }
    if (!g_prevEnabled || g_prevAuras != g_cfg.spells.auras)
    {
        g_prevEnabled   = true;
        g_prevAuras     = g_cfg.spells.auras;
        g_logNextGather = true;
    }
    if (!g_ready)
    {
        bool all = true;
        for (int i = 0; i < kFiles; ++i)
        {
            if (g_state[i] == 0)
            {
                const int r = MapRequestFile(kNames[i], g_dbc[i].data);
                if (r != 0)
                {
                    g_state[i] = (r > 0 && g_dbc[i].Parse()) ? 1 : -1;
                    Log("spells_light: %s %s", kNames[i], g_state[i] > 0 ? "read" : "could not be read");
                }
            }
            all = all && g_state[i] != 0;
        }
        if (all)
        {
            BuildSpellMeta();
            for (int i = 0; i < kFiles; ++i)
                g_dbc[i].Free();
            g_ready = true;
        }
    }

    if (g_cfg.spells.weaponEnchants && !g_enchReady)
    {
        bool allEnch = true;
        for (int i = 0; i < kEnchFiles; ++i)
        {
            if (g_enchState[i] == 0)
            {
                const int r = MapRequestFile(kEnchNames[i], g_enchDbc[i].data);
                if (r != 0)
                {
                    g_enchState[i] = (r > 0 && g_enchDbc[i].Parse()) ? 1 : -1;
                    Log("spells_light: %s %s", kEnchNames[i], g_enchState[i] > 0 ? "read" : "could not be read");
                }
            }
            allEnch = allEnch && g_enchState[i] != 0;
        }
        if (allEnch)
        {
            BuildEnchantMeta();
            for (int i = 0; i < kEnchFiles; ++i)
                g_enchDbc[i].Free();
            g_enchReady = true;
        }
    }
    else if (!g_cfg.spells.weaponEnchants && !g_enchReady)
    {
        for (int i = 0; i < kEnchFiles; ++i)
        {
            if (g_enchState[i] != 0)
            {
                g_enchDbc[i].Free();
                g_enchState[i] = 0;
            }
        }
    }
}

int SpellsGather(const float cam[3], const D3DMATRIX& viewProj, LampLight* out, int max,
                 const LampLight* staticLamps, int staticCount)
{
    if (!g_cfg.spells.enabled)
    {
        ClearFadeState();
        return 0;
    }
    if (!g_ready || !out || max <= 0 || g_cfg.spells.intensity <= 0.0f || g_cfg.spells.radiusScale <= 0.0f ||
        (!g_cfg.spells.airGlow && !g_cfg.spells.surface))
    {
        ClearFadeState();
        return 0;
    }

    static ClientSpellUnit units[256];
    const int unitCount = ClientSpellUnits(units, 256);
    g_lastUnits = unitCount;
    g_lastCastRaw = g_lastHealTgt = g_lastChanRaw = g_lastTotemRaw = g_lastAuraRaw = 0;
    g_lastDynRaw = g_lastEnchCand = g_lastAoeCand = 0;
    g_lastDropDist = g_lastDropView = 0;
    g_lastSelfFound = g_lastSelfDead = g_lastSelfStealth = false;
    g_lastSelfCast = g_lastSelfChan = g_lastSelfCreated = 0;
    g_lastSelfAuraCount = 0;
    memset(g_lastSelfAuras, 0, sizeof(g_lastSelfAuras));

    const float intensityScale = (std::max)(0.0f, (std::min)(2.0f, g_cfg.spells.intensity * 0.01f));
    const float radiusScale    = (std::max)(0.0f, (std::min)(2.0f, g_cfg.spells.radiusScale * 0.01f));
    const float maxDist        = g_cfg.spells.quality <= 1 ? 45.0f : (g_cfg.spells.quality == 2 ? 55.0f : 65.0f);
    const Frustum frustum      = MakeFrustum(viewProj);

    static std::vector<Candidate> raw;
    raw.clear();
    if (raw.capacity() < 64)
        raw.reserve(64);

    auto pushCandidate = [&](uint32_t spellId, const float basePos[3], float zOff, float reach,
                             float strength, float r, float g, float b) {
        const float absPos[3] = { basePos[0], basePos[1], basePos[2] + zOff };
        const float relPos[3] = { absPos[0] - cam[0], absPos[1] - cam[1], absPos[2] - cam[2] };
        const float dist = Len3(relPos);
        if (dist > maxDist)
        {
            ++g_lastDropDist;
            return;
        }
        if (!InView(frustum, relPos, reach))
        {
            ++g_lastDropView;
            return;
        }

        Candidate c;
        c.spellId   = spellId;
        c.abs[0]    = absPos[0];
        c.abs[1]    = absPos[1];
        c.abs[2]    = absPos[2];
        c.colour[0] = r * strength;
        c.colour[1] = g * strength;
        c.colour[2] = b * strength;
        c.reach     = reach;
        c.weightSum = (std::max)(c.colour[0], (std::max)(c.colour[1], c.colour[2]));
        raw.push_back(c);
    };

    for (int i = 0; i < unitCount; ++i)
    {
        const ClientSpellUnit& u = units[i];
        float uPos[3] = { u.pos[0], u.pos[1], u.pos[2] };
        if (u.self && hypotf(u.pos[0] - cam[0], u.pos[1] - cam[1]) > 200.0f)
        {
            uPos[0] = cam[0];
            uPos[1] = cam[1];
            uPos[2] = cam[2];
        }
        if (u.self)
        {
            g_lastSelfFound     = true;
            g_lastSelfDead      = u.dead;
            g_lastSelfStealth   = u.stealthed;
            g_lastSelfCast      = u.castingSpell;
            g_lastSelfChan      = u.channelSpell;
            g_lastSelfCreated   = u.createdBySpell;
            g_lastSelfAuraCount = u.auraCount;
            const int na = (std::min)(u.auraCount, 8);
            for (int a = 0; a < na; ++a)
                g_lastSelfAuras[a] = u.auras[a];
        }
        if (u.castingSpell != 0)   ++g_lastCastRaw;
        if (u.channelSpell != 0)   ++g_lastChanRaw;
        if (u.createdBySpell != 0) ++g_lastTotemRaw;
        if (u.auraCount > 0)       ++g_lastAuraRaw;
        if (u.dead || (u.stealthed && !u.self))
            continue;

        const uint32_t activeCast = u.channelSpell ? u.channelSpell : u.castingSpell;
        if (g_cfg.spells.casting && activeCast != 0)
        {
            auto it = g_spells.find(activeCast);
            if (it != g_spells.end() && (it->second.hasColor || it->second.isHeal))
            {
                pushCandidate(activeCast, uPos, 1.3f, 9.0f * radiusScale, 0.85f * intensityScale,
                              it->second.r, it->second.g, it->second.b);
                // When casting a targeted heal/HoT/shield/resurrect on another unit, illuminate the target too.
                if (it->second.isHeal && (u.targetLo != 0 || u.targetHi != 0) &&
                    (u.targetLo != u.guidLo || u.targetHi != u.guidHi))
                {
                    for (int t = 0; t < unitCount; ++t)
                    {
                        const ClientSpellUnit& tgt = units[t];
                        if (tgt.guidLo == u.targetLo && tgt.guidHi == u.targetHi)
                        {
                            ++g_lastHealTgt;
                            pushCandidate(0xC0000000u | activeCast, tgt.pos, 1.1f, 7.0f * radiusScale,
                                          0.78f * intensityScale, it->second.r, it->second.g, it->second.b);
                            break;
                        }
                    }
                }
            }
            else if (u.channelSpell != 0)
            {
                pushCandidate(activeCast, uPos, 1.3f, 9.0f * radiusScale, 0.85f * intensityScale,
                              0.95f, 0.90f, 0.80f);
            }
        }

        if (g_cfg.spells.totems && u.createdBySpell != 0)
        {
            auto it = g_spells.find(u.createdBySpell);
            if (it != g_spells.end() && it->second.isTotem)
            {
                const float r = it->second.hasColor ? it->second.r : 0.95f;
                const float g = it->second.hasColor ? it->second.g : 0.90f;
                const float b = it->second.hasColor ? it->second.b : 0.80f;
                pushCandidate(u.createdBySpell, uPos, 0.9f, 8.0f * radiusScale, 0.70f * intensityScale, r, g, b);
            }
        }

        if (g_cfg.spells.auras && u.auraCount > 0)
        {
            for (int a = 0; a < u.auraCount; ++a)
            {
                auto it = g_spells.find(u.auras[a]);
                if (it != g_spells.end() &&
                    (g_cfg.spells.includeBuffs ? it->second.hasBuffGlow : it->second.hasAuraGlow))
                {
                    pushCandidate(u.auras[a], uPos, 1.1f, 4.5f * radiusScale, 0.28f * intensityScale,
                                  it->second.r, it->second.g, it->second.b);
                }
            }
        }

        if (g_cfg.spells.weaponEnchants && g_enchReady && u.isPlayer)
        {
            auto tryEnchant = [&](uint32_t tempId, uint32_t permId) {
                const uint32_t ids[2] = { tempId, permId };
                for (uint32_t eid : ids)
                {
                    if (eid == 0)
                        continue;
                    auto it = g_enchants.find(eid);
                    if (it != g_enchants.end() && it->second.hasColor)
                    {
                        ++g_lastEnchCand;
                        pushCandidate(0xE0000000u | eid, uPos, 1.0f, 4.0f * radiusScale,
                                      0.42f * intensityScale, it->second.r, it->second.g, it->second.b);
                        return;
                    }
                }
            };
            tryEnchant(u.mainHandTempEnchant, u.mainHandPermEnchant);
            tryEnchant(u.offHandTempEnchant, u.offHandPermEnchant);
        }
    }

    if (g_cfg.spells.groundAoe)
    {
        static ClientDynamicObject dynObjs[64];
        const int dynCount = ClientDynamicObjects(dynObjs, 64);
        g_lastDynRaw = dynCount;
        for (int i = 0; i < dynCount; ++i)
        {
            const ClientDynamicObject& d = dynObjs[i];
            auto it = g_spells.find(d.spellId);
            if (it != g_spells.end() && it->second.hasColor)
            {
                ++g_lastAoeCand;
                const float reach = (std::max)(5.0f, (std::min)(16.0f, d.radius + 3.0f)) * radiusScale;
                pushCandidate(0xD0000000u | d.spellId, d.pos, 0.6f, reach, 0.90f * intensityScale,
                              it->second.r, it->second.g, it->second.b);
            }
        }
    }

    g_lastCandidates = static_cast<int>(raw.size());

    // Spatial clustering within 2.5 yd (3D)
    static std::vector<Candidate> clustered;
    clustered.clear();
    if (clustered.capacity() < raw.size())
        clustered.reserve(raw.size());
    const float clusterDistSq = kClusterDist * kClusterDist;

    for (const Candidate& c : raw)
    {
        bool merged = false;
        for (Candidate& dst : clustered)
        {
            const float dx = dst.abs[0] - c.abs[0];
            const float dy = dst.abs[1] - c.abs[1];
            const float dz = dst.abs[2] - c.abs[2];
            if (dx * dx + dy * dy + dz * dz <= clusterDistSq)
            {
                const float totalW = dst.weightSum + c.weightSum;
                const bool stronger = c.weightSum > dst.weightSum;
                if (totalW > 1e-6f)
                {
                    for (int k = 0; k < 3; ++k)
                        dst.abs[k] = (dst.abs[k] * dst.weightSum + c.abs[k] * c.weightSum) / totalW;
                }
                // Preserve strongest contributor's hue instead of channel-max washing complementary auras to grey.
                if (stronger)
                {
                    for (int k = 0; k < 3; ++k)
                        dst.colour[k] = c.colour[k] * 0.75f + dst.colour[k] * 0.25f;
                    dst.weightSum = c.weightSum;
                }
                else
                {
                    for (int k = 0; k < 3; ++k)
                        dst.colour[k] = dst.colour[k] * 0.75f + c.colour[k] * 0.25f;
                }
                dst.reach = (std::max)(dst.reach, c.reach);
                merged = true;
                break;
            }
        }
        if (!merged)
            clustered.push_back(c);
    }

    g_lastClustered = static_cast<int>(clustered.size());

    // Smooth fade-in/out tracked per (worldPos cell / spellId)
    const double now   = Now();
    const double dtRaw = g_lastTime > 0.0 ? (now - g_lastTime) : 0.0;
    const bool   fresh = g_lastTime <= 0.0 || dtRaw < 0.0 || dtRaw > 1.0;
    const float  dt    = fresh ? 0.0f : static_cast<float>((std::min)(dtRaw, 0.25));
    const float  alpha = fresh ? 1.0f : (1.0f - expf(-dt / kFadeTau));
    g_lastTime = now;

    if (fresh)
        g_held.clear();

    for (HeldSpellLight& h : g_held)
        h.active = false;

    static std::vector<const Candidate*> pending;
    pending.clear();
    if (pending.capacity() < clustered.size())
        pending.reserve(clustered.size());

    // First refresh existing lights, collecting unmatched candidates for admission after pruning.
    for (const Candidate& c : clustered)
    {
        int cell[3];
        CellOf(c.abs, cell);

        HeldSpellLight* match = nullptr;
        for (HeldSpellLight& h : g_held)
        {
            if (h.active || h.spellId != c.spellId)
                continue;
            if (abs(h.cell[0] - cell[0]) <= 1 && abs(h.cell[1] - cell[1]) <= 1 && abs(h.cell[2] - cell[2]) <= 1)
            {
                match = &h;
                break;
            }
        }

        if (match)
        {
            match->cell[0] = cell[0];
            match->cell[1] = cell[1];
            match->cell[2] = cell[2];
            for (int k = 0; k < 3; ++k)
            {
                match->abs[k]    = c.abs[k];
                match->colour[k] = c.colour[k];
            }
            match->reach  = c.reach;
            match->active = true;
        }
        else
        {
            pending.push_back(&c);
        }
    }

    // Fade existing lights and prune inactive entries before admitting new candidates so a full table
    // never drops a priority-0 target heal while faded entries still occupy slots.
    const float alphaHeal = fresh ? 1.0f : (1.0f - expf(-dt / kHealFadeTau));
    for (size_t i = 0; i < g_held.size();)
    {
        HeldSpellLight& h = g_held[i];
        const bool isTargetHeal = (h.spellId & 0xF0000000u) == 0xC0000000u;
        const float target = h.active ? 1.0f : 0.0f;
        const float a = (!h.active && isTargetHeal) ? alphaHeal : alpha;
        h.weight += (target - h.weight) * a;

        if (!h.active && h.weight < 0.01f)
        {
            g_held[i] = g_held.back();
            g_held.pop_back();
            continue;
        }
        ++i;
    }

    for (const Candidate* cp : pending)
    {
        if (g_held.size() >= kMaxHeldLights)
            break;
        const Candidate& c = *cp;
        int cell[3];
        CellOf(c.abs, cell);
        HeldSpellLight h;
        h.spellId = c.spellId;
        for (int k = 0; k < 3; ++k)
        {
            h.cell[k]   = cell[k];
            h.abs[k]    = c.abs[k];
            h.colour[k] = c.colour[k];
        }
        h.reach = c.reach;
        // Start heal targets bright enough to read on fast 1.5s heals without a hard pop.
        const bool isTargetHeal = (c.spellId & 0xF0000000u) == 0xC0000000u;
        h.weight = fresh ? 1.0f : (isTargetHeal ? 0.35f : alpha);
        h.active = true;
        g_held.push_back(h);
    }

    struct EmittedItem { LampLight light; int priority; };
    static std::vector<EmittedItem> emitted;
    emitted.clear();
    if (emitted.capacity() < g_held.size() + kMaxProjHeld)
        emitted.reserve(g_held.size() + kMaxProjHeld);

    for (size_t i = 0; i < g_held.size(); ++i)
    {
        const HeldSpellLight& h = g_held[i];
        if (h.weight >= 0.01f)
        {
            LampLight L = {};
            for (int k = 0; k < 3; ++k)
            {
                L.pos[k]    = h.abs[k] - cam[k];
                L.colour[k] = h.colour[k] * h.weight;
            }
            L.dist     = Len3(L.pos);
            L.reach    = h.reach;
            L.kind     = 2;
            L.fire     = false;
            L.fireKind = 0;
            L.fill     = false;
            L.spell    = true;
            if (L.dist <= maxDist && InView(frustum, L.pos, L.reach))
            {
                const uint32_t tag = h.spellId & 0xF0000000u;
                const int prio = (tag == 0xC0000000u) ? 0 : (tag == 0xE0000000u ? 2 : 1);
                emitted.push_back({ L, prio });
            }
        }
    }

    // Append transient projectile / cast-glow / impact lights (excluding positions near static lamps/torches).
    g_lastProjEmit = 0;
    g_lastProjSkipStatic = 0;
    if (g_cfg.spells.projectiles && !g_projHeld.empty())
    {
        for (const HeldProjLight& h : g_projHeld)
        {
            if (h.weight < 0.03f)
                continue;
            float rel[3] = { h.abs[0] - cam[0], h.abs[1] - cam[1], h.abs[2] - cam[2] };
            const float dist = Len3(rel);
            if (dist > maxDist || !InView(frustum, rel, h.reach))
                continue;
            bool nearStatic = false;
            if (staticLamps && staticCount > 0)
            {
                for (int s = 0; s < staticCount; ++s)
                {
                    const float dx = rel[0] - staticLamps[s].pos[0];
                    const float dy = rel[1] - staticLamps[s].pos[1];
                    const float dz = rel[2] - staticLamps[s].pos[2];
                    if (dx * dx + dy * dy + dz * dz <= 3.5f * 3.5f)
                    {
                        nearStatic = true;
                        break;
                    }
                }
            }
            if (nearStatic)
            {
                ++g_lastProjSkipStatic;
                continue;
            }
            LampLight L = {};
            for (int k = 0; k < 3; ++k)
            {
                L.pos[k] = rel[k];
                L.colour[k] = h.colour[k] * (1.15f * intensityScale * h.weight);
            }
            L.dist = dist;
            L.reach = h.reach;
            L.kind = 2;
            L.fire = false;
            L.fireKind = 0;
            L.fill = false;
            L.spell = true;
            emitted.push_back({ L, 1 });
            ++g_lastProjEmit;
        }
    }

    // Prioritize heal targets (0) before casts/AoEs/projectiles (1) and passive weapon enchants (2).
    std::sort(emitted.begin(), emitted.end(), [](const EmittedItem& a, const EmittedItem& b) {
        if (a.priority != b.priority)
            return a.priority < b.priority;
        return a.light.dist < b.light.dist;
    });

    const int cap   = (std::max)(1, (std::min)(16, g_cfg.spells.maxLights));
    const int limit = (std::min)(max, cap);
    const int count = (std::min)(static_cast<int>(emitted.size()), limit);

    for (int i = 0; i < count; ++i)
        out[i] = emitted[i].light;

    g_lastEmitted = count;
    g_lastLights.assign(out, out + count);
    if (g_logNextGather)
    {
        g_logNextGather = false;
        SpellsProbe();
    }
    return count;
}

void SpellsReset()
{
    ClearFadeState();
}

void SpellsProbe()
{
    Log("spells_light: ready=%d states=(%d %d %d %d) cached=%zu enchReady=%d enchStates=(%d %d %d) cachedEnch=%zu cfg=(on=%d cast=%d totem=%d aura=%d inclBuff=%d wEnch=%d aoe=%d glow=%d surf=%d int=%.0f rad=%.0f max=%d)",
        g_ready ? 1 : 0, g_state[0], g_state[1], g_state[2], g_state[3], g_spells.size(),
        g_enchReady ? 1 : 0, g_enchState[0], g_enchState[1], g_enchState[2], g_enchants.size(),
        g_cfg.spells.enabled ? 1 : 0, g_cfg.spells.casting ? 1 : 0, g_cfg.spells.totems ? 1 : 0,
        g_cfg.spells.auras ? 1 : 0, g_cfg.spells.includeBuffs ? 1 : 0,
        g_cfg.spells.weaponEnchants ? 1 : 0, g_cfg.spells.groundAoe ? 1 : 0,
        g_cfg.spells.airGlow ? 1 : 0, g_cfg.spells.surface ? 1 : 0,
        g_cfg.spells.intensity, g_cfg.spells.radiusScale, g_cfg.spells.maxLights);
    Log("spells_light: proj(sight=%d clust=%d skipStatic=%d emit=%d held=%zu) units=%d raw(cast=%d healTgt=%d chan=%d createdBy=%d withAuras=%d dynRaw=%d) cand(enchCand=%d aoeCand=%d) drop(dist=%d view=%d) last=(cand=%d clust=%d emit=%d)",
        g_lastProjSight, g_lastProjClust, g_lastProjSkipStatic, g_lastProjEmit, g_projHeld.size(),
        g_lastUnits, g_lastCastRaw, g_lastHealTgt, g_lastChanRaw, g_lastTotemRaw, g_lastAuraRaw, g_lastDynRaw,
        g_lastEnchCand, g_lastAoeCand, g_lastDropDist, g_lastDropView,
        g_lastCandidates, g_lastClustered, g_lastEmitted);
    Log("spells_light: self(found=%d dead=%d stealth=%d cast=%u chan=%u createdBy=%u auras=%d) first=[%u:%d %u:%d %u:%d %u:%d %u:%d %u:%d]",
        g_lastSelfFound ? 1 : 0, g_lastSelfDead ? 1 : 0, g_lastSelfStealth ? 1 : 0,
        g_lastSelfCast, g_lastSelfChan, g_lastSelfCreated, g_lastSelfAuraCount,
        g_lastSelfAuras[0], g_lastSelfAuras[0] && g_spells.count(g_lastSelfAuras[0]) ? 1 : 0,
        g_lastSelfAuras[1], g_lastSelfAuras[1] && g_spells.count(g_lastSelfAuras[1]) ? 1 : 0,
        g_lastSelfAuras[2], g_lastSelfAuras[2] && g_spells.count(g_lastSelfAuras[2]) ? 1 : 0,
        g_lastSelfAuras[3], g_lastSelfAuras[3] && g_spells.count(g_lastSelfAuras[3]) ? 1 : 0,
        g_lastSelfAuras[4], g_lastSelfAuras[4] && g_spells.count(g_lastSelfAuras[4]) ? 1 : 0,
        g_lastSelfAuras[5], g_lastSelfAuras[5] && g_spells.count(g_lastSelfAuras[5]) ? 1 : 0);

    const size_t n = (std::min)(g_lastLights.size(), static_cast<size_t>(16));
    for (size_t i = 0; i < n; ++i)
    {
        const LampLight& L = g_lastLights[i];
        Log("spells_light:   [%zu] rel=(%.1f %.1f %.1f) dist=%.1f reach=%.1f col=(%.2f %.2f %.2f)",
            i, L.pos[0], L.pos[1], L.pos[2], L.dist, L.reach, L.colour[0], L.colour[1], L.colour[2]);
    }
}
