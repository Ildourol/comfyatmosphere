// mapwmo: a building (WMO) read from the client's archives, for the shadow map.
//
// A WMO is a root file and one file for each group: "<root>_000.wmo" and on. The root's MOHD gives the
// group count and MOMT the materials (64 bytes each, the blend mode at +8). A group file holds MOGP: a
// 0x44-byte header and then its own chunks, among them MOPY (2 bytes a triangle: flags, material), MOVI
// (16-bit indices) and MOVT (vertices, in the building's own space, used as they are: the same as the
// core's vmap extractor, tools/vmap_extractor/vmapextract/wmo.cpp).
//
// Kept: the triangles drawn opaque. Material 0xFF marks a triangle that only collides and is never drawn.
// An alpha-keyed material (blend mode 1: a grate, a fence, a vine) is left out: the client's own draw of
// it keeps its cut-out shape in the cache, and a blended one (2 and up: glass, water) casts nothing.

#include "mapm2.h"
#include "mapwmo.h"
#include "mpq.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace
{
    uint32_t U32(const std::vector<uint8_t>& d, size_t o) { uint32_t v; memcpy(&v, &d[o], 4); return v; }
    bool RangeOk(size_t total, size_t off, size_t len)
    {
        return static_cast<uint64_t>(off) <= static_cast<uint64_t>(total) &&
               static_cast<uint64_t>(len) <= static_cast<uint64_t>(total) - static_cast<uint64_t>(off);
    }

    constexpr uint32_t kMOHD = 0x4D4F4844, kMOMT = 0x4D4F4D54, kMOGP = 0x4D4F4750;
    constexpr uint32_t kMOPY = 0x4D4F5059, kMOVI = 0x4D4F5649, kMOVT = 0x4D4F5654, kMOTX = 0x4D4F5458;
    constexpr uint32_t kMLIQ = 0x4D4C4951;

    float Dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

    // The sides of a rectangle that faces along n: u level, v up; for one in a roof, along x and y.
    void Sides(const float n[3], float u[3], float v[3])
    {
        const float flat = sqrtf(n[0] * n[0] + n[1] * n[1]);
        if (flat > 0.3f) { u[0] = -n[1] / flat; u[1] = n[0] / flat; u[2] = 0.0f; }
        else             { u[0] = 1.0f; u[1] = 0.0f; u[2] = -n[0] / (fabsf(n[2]) > 0.1f ? n[2] : 1.0f); }
        const float l = sqrtf(Dot3(u, u));
        if (l > 1e-6f)
            for (int j = 0; j < 3; ++j) u[j] /= l;
        v[0] = n[1] * u[2] - n[2] * u[1];
        v[1] = n[2] * u[0] - n[0] * u[2];
        v[2] = n[0] * u[1] - n[1] * u[0];
    }

    // A rectangle facing along o.n round the points: its middle and half sides.
    void Around(const std::vector<float>& p, WmoOpening& o)
    {
        Sides(o.n, o.u, o.v);
        const float* axis[3] = { o.u, o.v, o.n };
        float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
        for (size_t i = 0; i + 3 <= p.size(); i += 3)
            for (int a = 0; a < 3; ++a)
            {
                const float x = Dot3(&p[i], axis[a]);
                lo[a] = (std::min)(lo[a], x);
                hi[a] = (std::max)(hi[a], x);
            }
        for (int j = 0; j < 3; ++j)
            o.c[j] = o.u[j] * (lo[0] + hi[0]) * 0.5f + o.v[j] * (lo[1] + hi[1]) * 0.5f + o.n[j] * (lo[2] + hi[2]) * 0.5f;
        o.hu = (hi[0] - lo[0]) * 0.5f;
        o.hv = (hi[1] - lo[1]) * 0.5f;
    }

    // A room's window panes, 9 floats a triangle, into openings: triangles that touch are a window, and
    // windows of one wall less than a yard apart are one.
    void Panes(const std::vector<float>& tri, const float box[6], std::vector<WmoOpening>& out)
    {
        const size_t n = tri.size() / 9;
        if (n == 0 || n > 4000)
            return;
        struct Pane { std::vector<float> pts; float sum[3] = {}; float lo[3], hi[3]; bool gone = false; };
        std::vector<Pane> panes;
        for (size_t t = 0; t < n; ++t)
        {
            const float* a = &tri[t * 9];
            float e[3], f[3], c[3];
            for (int j = 0; j < 3; ++j) { e[j] = a[3 + j] - a[j]; f[j] = a[6 + j] - a[j]; }
            c[0] = (e[1] * f[2] - e[2] * f[1]) * 0.5f;
            c[1] = (e[2] * f[0] - e[0] * f[2]) * 0.5f;
            c[2] = (e[0] * f[1] - e[1] * f[0]) * 0.5f;
            if (!(Dot3(c, c) > 1e-8f))
                continue;
            Pane p;
            p.pts.assign(a, a + 9);
            memcpy(p.sum, c, sizeof(c));
            for (int j = 0; j < 3; ++j)
            {
                p.lo[j] = (std::min)({ a[j], a[3 + j], a[6 + j] });
                p.hi[j] = (std::max)({ a[j], a[3 + j], a[6 + j] });
            }
            panes.push_back(std::move(p));
        }
        for (const float gap : { 0.05f, 0.9f })
            for (bool again = true; again;)
            {
                again = false;
                for (size_t i = 0; i < panes.size(); ++i)
                    for (size_t k = i + 1; !panes[i].gone && k < panes.size(); ++k)
                    {
                        Pane &a = panes[i], &b = panes[k];
                        if (b.gone)
                            continue;
                        bool near_ = true;
                        for (int j = 0; j < 3 && near_; ++j)
                            near_ = a.lo[j] <= b.hi[j] + gap && b.lo[j] <= a.hi[j] + gap;
                        if (!near_)
                            continue;
                        // Touching panes are one window whichever way they face: the slanted sides of a deep frame
                        // cancel out in the sum. Apart, only what faces the same way is.
                        const float denom = sqrtf(Dot3(a.sum, a.sum) * Dot3(b.sum, b.sum));
                        if (gap > 0.1f && (!(denom > 0.0f) || Dot3(a.sum, b.sum) < 0.9f * denom))
                            continue;
                        a.pts.insert(a.pts.end(), b.pts.begin(), b.pts.end());
                        for (int j = 0; j < 3; ++j)
                        {
                            a.sum[j] += b.sum[j];
                            a.lo[j] = (std::min)(a.lo[j], b.lo[j]);
                            a.hi[j] = (std::max)(a.hi[j], b.hi[j]);
                        }
                        b = Pane();
                        b.gone = again = true;
                    }
            }
        for (const Pane& p : panes)
        {
            const float area = sqrtf(Dot3(p.sum, p.sum));
            if (p.gone || !(area >= 0.35f))
                continue;
            WmoOpening o = {};
            for (int j = 0; j < 3; ++j) o.n[j] = p.sum[j] / area;
            Around(p.pts, o);
            if ((std::min)(o.hu, o.hv) < 0.2f)
                continue;   // a sill
            // Panes set apart in one frame give less light than the frame's size.
            const float full = 4.0f * o.hu * o.hv;
            if (full > area) { const float k = sqrtf(area / full); o.hu *= k; o.hv *= k; }
            memcpy(o.lo, box, 12);
            memcpy(o.hi, box + 3, 12);
            o.window = true;
            out.push_back(o);
        }
    }

    // The root's portals between a room and the open air. MOPR gives, for each group's side of a portal, the group on
    // the other side and which side of the plane the first group is on.
    void Doors(const std::vector<uint8_t>& d, std::vector<WmoOpening>& out)
    {
        size_t at[4] = {}, size[4] = {};
        const uint32_t want[4] = { 0x4D4F4749, 0x4D4F5056, 0x4D4F5054, 0x4D4F5052 };   // MOGI, MOPV, MOPT, MOPR
        for (size_t o = 0; o + 8 <= d.size();)
        {
            const uint32_t tag = U32(d, o), n = U32(d, o + 4);
            if (!RangeOk(d.size(), o + 8, n))
                break;
            for (int k = 0; k < 4; ++k)
                if (tag == want[k]) { at[k] = o + 8; size[k] = n; }
            o += 8 + static_cast<size_t>(n);
        }
        const size_t groups = size[0] / 32, portals = size[2] / 20, refs = size[3] / 8;
        if (!groups || !portals || !refs || !size[1])
            return;
        const auto ref = [&](size_t i, uint16_t r[3]) { memcpy(r, &d[at[3] + i * 8], 6); };
        const auto flags = [&](size_t g) { return U32(d, at[0] + g * 32); };
        const auto room = [&](size_t g) { const uint32_t f = flags(g); return (f & 0x2000) && !(f & 0x48) && !(f & 0x80); };
        std::vector<std::vector<size_t>> of(portals);
        for (size_t i = 0; i < refs; ++i)
        {
            uint16_t r[3];
            ref(i, r);
            if (r[0] < portals && r[1] < groups)
                of[r[0]].push_back(i);
        }
        for (size_t p = 0; p < portals; ++p)
        {
            if (of[p].size() != 2)
                continue;
            uint16_t a[3], b[3];
            ref(of[p][0], a);
            ref(of[p][1], b);
            const bool ra = room(a[1]), rb = room(b[1]);
            if (ra == rb || (flags(ra ? b[1] : a[1]) & 0x88) == 0x80)
                continue;
            // The room's own side of it is the one that names the outdoors.
            const uint16_t* own = ra ? b : a;
            const size_t g = ra ? a[1] : b[1];
            uint16_t first, count;
            memcpy(&first, &d[at[2] + p * 20], 2);
            memcpy(&count, &d[at[2] + p * 20 + 2], 2);
            if (count < 3 || !RangeOk(size[1], static_cast<size_t>(first) * 12, static_cast<size_t>(count) * 12))
                continue;
            WmoOpening o = {};
            memcpy(o.n, &d[at[2] + p * 20 + 4], 12);
            const float l = sqrtf(Dot3(o.n, o.n));
            if (!(l > 0.5f && l < 2.0f))
                continue;
            for (float& x : o.n)
                x *= (static_cast<int16_t>(own[2]) > 0 ? 1.0f : -1.0f) / l;
            std::vector<float> pts(static_cast<size_t>(count) * 3u);
            memcpy(pts.data(), &d[at[1] + static_cast<size_t>(first) * 12u], pts.size() * 4);
            Around(pts, o);
            if (o.hu * o.hv < 0.3f)
                continue;
            memcpy(o.lo, &d[at[0] + g * 32 + 4], 12);
            memcpy(o.hi, &d[at[0] + g * 32 + 16], 12);
            out.push_back(o);
        }
    }

    // glass: the materials whose texture is a lamp's glass; the centre of each triangle drawn with one goes into
    // glassPts (see LampsInGeometry).
    bool Group(const std::vector<uint8_t>& d, const std::vector<uint32_t>& blend, const std::vector<bool>& glass,
               const std::vector<bool>& pane, std::vector<float>& glassPts, WmoMesh& out)
    {
        for (size_t o = 0; o + 8 <= d.size();)
        {
            const uint32_t tag = U32(d, o), size = U32(d, o + 4);
            if (!RangeOk(d.size(), o + 8, size))
                return false;
            if (tag != kMOGP)
            {
                o += 8 + static_cast<size_t>(size);
                continue;
            }
            const size_t end = o + 8 + static_cast<size_t>(size);
            // The group's header: flags at +8, its box at +12. 0x2000: an indoor group (a room, a cellar).
            // 0x80: unreachable. No portal leads to it, so the client never draws it. Stormwind has four, 100
            // to 250 yards up over the city ("Mage Quarter", "Command Center", "garrison_hall", "HB03"), and
            // they cast a large shadow over the Trade District from an empty sky (2026-09-30). Left out whole.
            // Unless it is also marked exterior (0x8, 2026-10-03): Darnassus's treetops ("treetops",
            // "Treetops02", "Treetops03", 0x89) are 0x80 too, and the client draws them. Left out, the tall
            // canopy cast only from the client's draws, and its shade went for good once the cache let them go.
            // Stormwind's four have no 0x8.
            if (o + 8 + 36 <= end && (U32(d, o + 8 + 8) & 0x88) == 0x80)
                return true;
            // Not indoor when the group is also lit by the exterior light (0x40) or marked exterior (0x8): the
            // client lights it as it lights the open air. Stormwind's canal tunnels are 0xa040, and walking through
            // them switched every indoor rule on and off (2026-10-01).
            const uint32_t flags = o + 8 + 36 <= end ? U32(d, o + 8 + 8) : 0;
            const bool indoor = (flags & 0x2000) && !(flags & 0x48);
            if (indoor)
            {
                float box[6];
                memcpy(box, &d[o + 8 + 12], 24);
                out.indoor.insert(out.indoor.end(), box, box + 6);
                out.indoorTris.emplace_back();
            }
            const uint8_t*  mopy = nullptr; size_t nTri = 0;
            const uint8_t*  movi = nullptr; size_t nIdx = 0;
            const uint8_t*  movt = nullptr; size_t nVert = 0;
            if (!RangeOk(end, o + 8, 0x44))
                return false;
            for (size_t s = o + 8 + 0x44; s + 8 <= end;)
            {
                const uint32_t t = U32(d, s), n = U32(d, s + 4);
                if (!RangeOk(end, s + 8, n))
                    break;
                if (t == kMOPY) { mopy = &d[s + 8]; nTri = n / 2; }
                if (t == kMOVI) { movi = &d[s + 8]; nIdx = n / 2; }
                if (t == kMOVT) { movt = &d[s + 8]; nVert = n / 12; }
                // The liquid: a 30-byte header (vertex and tile counts, the corner, a material), 8 bytes a vertex
                // (the height at +4), then a byte a tile.
                if (t == kMLIQ && n >= 30)
                {
                    int32_t c[4];
                    memcpy(c, &d[s + 8], 16);
                    const size_t verts = static_cast<size_t>(c[0]) * c[1], tiles = static_cast<size_t>(c[2]) * c[3];
                    if (c[0] >= 2 && c[1] >= 2 && c[0] <= 1024 && c[1] <= 1024 && c[2] == c[0] - 1 &&
                        c[3] == c[1] - 1 && 30 + verts * 8 + tiles <= n)
                    {
                        WmoLiquid l;
                        l.xv = c[0];
                        l.yv = c[1];
                        memcpy(l.corner, &d[s + 8 + 16], 12);
                        l.height.resize(verts);
                        for (size_t i = 0; i < verts; ++i)
                            memcpy(&l.height[i], &d[s + 8 + 30 + i * 8 + 4], 4);
                        l.flags.assign(&d[s + 8 + 30 + verts * 8], &d[s + 8 + 30 + verts * 8] + tiles);
                        l.indoor = indoor;
                        uint16_t mat;
                        memcpy(&mat, &d[s + 8 + 28], 2);
                        l.mat = mat;
                        for (const uint8_t t8 : l.flags)
                            l.wet += (t8 & 0x0F) != 0x0F ? 1 : 0;
                        out.liquids.push_back(std::move(l));
                    }
                }
                s += 8 + static_cast<size_t>(n);
            }
            if (!movi || !movt || !mopy)
                return nVert == 0;   // a group with no geometry
            nTri = (std::min)(nTri, nIdx / 3);
            // An indoor group keeps all its triangles, collision ones too, for the ceiling test.
            if (indoor)
            {
                std::vector<float>& t = out.indoorTris.back();
                for (size_t i = 0; i < nIdx / 3; ++i)
                {
                    uint16_t tri[3];
                    memcpy(tri, movi + i * 6, 6);
                    if (tri[0] >= nVert || tri[1] >= nVert || tri[2] >= nVert)
                        continue;
                    for (uint16_t k : tri)
                    {
                        float p[3];
                        memcpy(p, movt + k * 12, 12);
                        t.insert(t.end(), p, p + 3);
                    }
                }
            }
            const uint32_t base = static_cast<uint32_t>(out.v.size() / 3);
            const size_t vFirst = out.v.size();
            out.v.resize(vFirst + nVert * 3);
            memcpy(&out.v[vFirst], movt, nVert * 12);
            const size_t idxFirst = out.idx.size();
            std::vector<float> panes;
            for (size_t i = 0; i < nTri; ++i)
            {
                const uint8_t mat = mopy[i * 2 + 1];
                if (mat == 0xFF)
                    continue;   // collision only, never drawn
                if (mat < glass.size() && glass[mat])
                {
                    uint16_t tri[3];
                    memcpy(tri, movi + i * 6, 6);
                    if (tri[0] < nVert && tri[1] < nVert && tri[2] < nVert)
                    {
                        float c[3] = {};
                        for (uint16_t k : tri)
                            for (int j = 0; j < 3; ++j)
                            {
                                float v;
                                memcpy(&v, movt + k * 12 + j * 4, 4);
                                c[j] += v / 3.0f;
                            }
                        glassPts.insert(glassPts.end(), c, c + 3);
                    }
                }
                if (indoor && mat < pane.size() && pane[mat])
                {
                    uint16_t tri[3];
                    memcpy(tri, movi + i * 6, 6);
                    if (tri[0] < nVert && tri[1] < nVert && tri[2] < nVert)
                        for (uint16_t k : tri)
                        {
                            float p[3];
                            memcpy(p, movt + k * 12, 12);
                            panes.insert(panes.end(), p, p + 3);
                        }
                }
                if (mat >= blend.size() || blend[mat] != 0)
                {
                    ++out.other;
                    continue;
                }
                uint16_t tri[3];
                memcpy(tri, movi + i * 6, 6);
                if (tri[0] >= nVert || tri[1] >= nVert || tri[2] >= nVert)
                    continue;
                for (uint16_t k : tri)
                    out.idx.push_back(base + k);
                ++out.opaque;
            }
            if (!panes.empty())
                Panes(panes, &out.indoor[out.indoor.size() - 6], out.openings);
            // The group's span, with the box of the triangles kept.
            if (out.idx.size() > idxFirst)
            {
                WmoSpan s;
                s.first = static_cast<uint32_t>(idxFirst);
                s.count = static_cast<uint32_t>(out.idx.size() - idxFirst);
                for (int j = 0; j < 3; ++j) { s.lo[j] = 1e30f; s.hi[j] = -1e30f; }
                for (size_t i = idxFirst; i < out.idx.size(); ++i)
                    for (int j = 0; j < 3; ++j)
                    {
                        const float c = out.v[out.idx[i] * 3 + j];
                        s.lo[j] = (std::min)(s.lo[j], c);
                        s.hi[j] = (std::max)(s.hi[j], c);
                    }
                if (indoor)
                    s.room = static_cast<int>(out.indoor.size() / 6) - 1;
                out.spans.push_back(s);
            }
            return true;
        }
        return false;
    }
}

namespace
{
    constexpr uint32_t kMODN = 0x4D4F444E, kMODS = 0x4D4F4453, kMODD = 0x4D4F4444, kMOLT = 0x4D4F4C54;
    constexpr uint32_t kMODR = 0x4D4F4452, kMOTV = 0x4D4F5456;

    // The doodads that give light, by the name of their model, and how far their light reaches. Inside a
    // building the client has no point lights (probe, the Darkshire inn): its candles are particles, and the
    // lamps never saw them (2026-09-30). First match wins.
    struct LightWord { const char* word; float reach; };
    const LightWord kLightWords[] = {
        { "CHANDELIER", 10.0f }, { "CANDELABRA", 8.0f }, { "CANDLE", 6.0f }, { "SCONCE", 10.0f }, { "LANTERN", 10.0f },
        { "LAMP", 10.0f }, { "TORCH", 14.0f }, { "BRAZIER", 16.0f }, { "FIREPLACE", 16.0f },
        { "CAMPFIRE", 16.0f }, { "FIREPIT", 16.0f }, { "BONFIRE", 16.0f },
    };

    // What one doodad model gives as light, read once for every building (the loader thread alone runs this):
    // its word (null = none), reach, flames and colour. A model with no light word is read to see whether it
    // burns, so each model a building places is read once (2026-10-01).
    struct LightModelInfo
    {
        const char* word = nullptr;
        float       reach = 0.0f;
        int         count = 0;
        float       pos[kMaxFlames][3] = {};
        float       colour[3] = {};
        uint8_t     step = kStepUnknown;
    };
    std::unordered_map<std::string, LightModelInfo> g_lightModels;

    const LightModelInfo& LightModelOf(const std::string& name)
    {
        auto it = g_lightModels.find(name);
        if (it != g_lightModels.end())
            return it->second;
        LightModelInfo info;
        const std::string file = name.substr(name.find_last_of('\\') + 1);
        M2Model m;
        const bool read = M2Load(name, m);
        float reach = 0.0f;
        if (const char* word = LightModelWord(file, read ? &m : nullptr, reach))
        {
            info.word  = word;
            info.reach = reach;
            info.count = LightFlames(read ? &m : nullptr, strcmp(word, "FLAME") != 0, info.pos, info.colour, &info.step);
        }
        return g_lightModels.emplace(name, info).first->second;
    }

    // The building's doodads that give light (MODN names, MODS sets, MODD placements: 40 bytes, the name's
    // offset in its low 24 bits, position, rotation as a quaternion x y z w, scale). The flame and its colour
    // come from the model (M2Load). Until 2026-10-01 every flame was orange and sat 85% of the way up the
    // model's box, which put the light 70 yards above an Undercity lantern (its chain is in the box) and 1.5
    // yards above the candles of the Goldshire inn's chandelier.
    void Lights(const std::vector<uint8_t>& d, WmoMesh& out)
    {
        size_t modn = 0, modnSize = 0, mods = 0, modsSize = 0, modd = 0, moddSize = 0;
        for (size_t o = 0; o + 8 <= d.size();)
        {
            const uint32_t tag = U32(d, o), size = U32(d, o + 4);
            if (!RangeOk(d.size(), o + 8, size))
                break;
            if (tag == kMODN) { modn = o + 8; modnSize = size; }
            if (tag == kMODS) { mods = o + 8; modsSize = size; }
            if (tag == kMODD) { modd = o + 8; moddSize = size; }
            o += 8 + static_cast<size_t>(size);
        }
        // The building's own lights (MOLT, 48 bytes: type, use attenuation, colour as BGRA, position,
        // intensity, 16 bytes unused, attenuation start and end). The client bakes the building's light from
        // them; a fireplace has one and no doodad named for it (the Goldshire inn: an orange light, 9.2 yards,
        // 2.8 yards from the owner standing at it, 2026-09-30). They come first, with their own colour and reach.
        for (size_t o = 0; o + 8 <= d.size();)
        {
            const uint32_t tag = U32(d, o), size = U32(d, o + 4);
            if (!RangeOk(d.size(), o + 8, size))
                break;
            if (tag == kMOLT)
                for (size_t k = o + 8; k + 48 <= o + 8 + static_cast<size_t>(size); k += 48)
                {
                    WmoLight L = {};
                    memcpy(L.pos, &d[k + 8], 12);
                    const uint32_t c = U32(d, k + 4);
                    float inten, end;
                    memcpy(&inten, &d[k + 20], 4);
                    memcpy(&end, &d[k + 44], 4);
                    if (!(inten > 0.0f) || !(end > 0.0f) || end > 200.0f)
                        continue;
                    inten = (std::min)(inten, 2.0f);
                    L.colour[0] = ((c >> 16) & 0xFF) / 255.0f * inten;
                    L.colour[1] = ((c >> 8) & 0xFF) / 255.0f * inten;
                    L.colour[2] = (c & 0xFF) / 255.0f * inten;
                    L.reach = (std::max)(end, 5.0f);
                    L.set = 0;
                    // It lights surfaces and draws no glow (2026-10-17, the owner: a light floating under the roof of
                    // a building in Auberdine). No lamp stands at it, so its glow was a ball in the air. A lamp at the
                    // same place replaces it below.
                    L.fill = true;
                    L.step = kStepBuilding;
                    strncpy_s(L.what, "BUILDING", _TRUNCATE);
                    out.lights.push_back(L);
                }
            o += 8 + static_cast<size_t>(size);
        }
        const size_t own = out.lights.size();
        if (!modnSize || !moddSize)
            return;
        std::vector<bool> replaced(own, false);
        const uint32_t nDoodads = static_cast<uint32_t>(moddSize / 40);
        for (uint32_t i = 0; i < nDoodads; ++i)
        {
            const size_t o = modd + i * 40ull;
            const uint32_t nameOff = U32(d, o) & 0xFFFFFF;
            if (nameOff >= modnSize)
                continue;
            std::string name;
            for (size_t k = modn + nameOff; k < modn + modnSize && d[k]; ++k)
                name += static_cast<char>(d[k] >= 'a' && d[k] <= 'z' ? d[k] - 32 : d[k]);
            const LightModelInfo& info = LightModelOf(name);
            if (!info.word)
                continue;
            float pos[3], q[4], scale;
            memcpy(pos, &d[o + 4], 12);
            memcpy(q, &d[o + 16], 16);
            memcpy(&scale, &d[o + 32], 4);
            if (!(scale > 0.0f && scale < 100.0f))
                scale = 1.0f;
            uint16_t set = 0;
            for (size_t sOff = mods; sOff + 32 <= mods + modsSize; sOff += 32)
            {
                const uint32_t first = U32(d, sOff + 20), count = U32(d, sOff + 24);
                if (i >= first && i < first + count)
                {
                    set = static_cast<uint16_t>((sOff - mods) / 32);
                    break;
                }
            }
            for (int f = 0; f < info.count; ++f)
            {
                // v' = q v q*, for the flame's offset scaled.
                const float v[3] = { info.pos[f][0] * scale, info.pos[f][1] * scale, info.pos[f][2] * scale };
                const float x = q[0], y = q[1], z = q[2], w = q[3];
                const float t[3] = { 2.0f * (y * v[2] - z * v[1]), 2.0f * (z * v[0] - x * v[2]), 2.0f * (x * v[1] - y * v[0]) };
                const float r[3] = { v[0] + w * t[0] + (y * t[2] - z * t[1]), v[1] + w * t[1] + (z * t[0] - x * t[2]),
                                     v[2] + w * t[2] + (x * t[1] - y * t[0]) };
                WmoLight L = {};
                for (int j = 0; j < 3; ++j)
                    L.pos[j] = pos[j] + r[j];
                for (size_t k = 0; k < own; ++k)
                {
                    const BuildingLightIs is = BuildingLightBy(out.lights[k].pos, L.pos);
                    if (is == BuildingLightIs::SameLamp)
                        replaced[k] = true;
                    else if (is == BuildingLightIs::Floor)
                        out.lights[k].fill = true;
                }
                memcpy(L.colour, info.colour, sizeof(L.colour));
                L.reach = info.reach * (std::min)((std::max)(scale, 0.5f), 2.0f);
                L.set = set;
                L.step = info.step;
                LightModelName(name, L.model, sizeof(L.model));
                strncpy_s(L.what, info.word, _TRUNCATE);
                out.lights.push_back(L);
            }
        }
        std::vector<WmoLight> kept;
        kept.reserve(out.lights.size());
        for (size_t k = 0; k < out.lights.size(); ++k)
            if (k >= own || !replaced[k])
                kept.push_back(out.lights[k]);
        out.lights.swap(kept);
    }
}

// The building's own light at the same lamp (a lantern's sits 2 yards under the top of its model) gives way to
// the flame. Until 2026-10-01 it was the other way round, and most of Stormwind's torches showed as their building
// lights: (0.26 0.19 0.10), reaching 5 yards. So does one up to 4 yards straight over the flame (2026-10-02):
// Ironforge has a light 2.7 yards over each brazier's flame, (250 177 22), and it glowed in the air over the
// brazier. One 2.5 to 15 yards straight under the flame is there to light the floor: each Undercity lantern has
// one 10 yards under it, and its glow hung in the air under the lantern. It keeps its light on surfaces and draws
// no glow.
BuildingLightIs BuildingLightBy(const float building[3], const float flame[3])
{
    const float dx = building[0] - flame[0], dy = building[1] - flame[1], dz = building[2] - flame[2];
    const float across = dx * dx + dy * dy;
    if (across + dz * dz < 2.5f * 2.5f || (across < 1.0f && dz > 0.0f && dz < 4.0f))
        return BuildingLightIs::SameLamp;
    if (across < 2.5f * 2.5f && dz < 0.0f && dz > -15.0f)
        return BuildingLightIs::Floor;
    return BuildingLightIs::Other;
}

const char* LightModelWord(const std::string& file, const M2Model* m, float& reach)
{
    // An unlit candle (CANDLEOFF01: 69 in Stormwind) and a broken lamppost give no light. Both have no flame
    // in the file either.
    if (file.find("OFF") != std::string::npos || file.find("BROKEN") != std::string::npos)
        return nullptr;
    for (const LightWord& lw : kLightWords)
        if (file.find(lw.word) != std::string::npos)
        {
            reach = lw.reach;
            return lw.word;
        }
    if (m && !m->firePts.empty())
    {
        reach = 14.0f;
        return "FLAME";
    }
    return nullptr;
}

const char* LightStepName(uint8_t step)
{
    switch (step)
    {
    case kStepFire:      return "flame emitters";
    case kStepGlow:      return "additive glow quads";
    case kStepGlass:     return "glass";
    case kStepQuad:      return "small blended quads";
    case kStepEmitter:   return "emitters";
    case kStepTop:       return "top of the box";
    case kStepBody:      return "body (a tall model)";
    case kStepNoModel:   return "no model read";
    case kStepBuilding:  return "the building's own light";
    case kStepWallGlass: return "glass in the walls";
    default:             return "unknown";
    }
}

void LightModelName(const std::string& path, char* out, size_t size)
{
    if (!size)
        return;
    const std::string file = path.substr(path.find_last_of("\\/") + 1);
    const size_t keep = (std::min)(file.size(), size - 1);
    memcpy(out, file.data() + file.size() - keep, keep);
    out[keep] = 0;
}

int LightFlames(const M2Model* m, bool byWord, float pos[][3], float colour[3], uint8_t* step)
{
    uint8_t stepOwn;
    uint8_t& how = step ? *step : stepOwn;
    // The orange the lights had before the colour was read, for a model that names none.
    colour[0] = 1.0f; colour[1] = 0.62f; colour[2] = 0.29f;
    pos[0][0] = pos[0][1] = 0.0f;
    pos[0][2] = 0.5f;
    how = kStepNoModel;
    if (!m || m->pos.empty())
        return 1;
    if (m->haveColour)
        memcpy(colour, m->flameColour, 3 * sizeof(float));
    // A model taken by its flames: those alone. One taken by its name: flame emitters, additive glow quads,
    // glass, small blended quads, other emitters (after Lumenveil).
    const std::vector<float>* chosen = &m->firePts;
    how = kStepFire;
    if (byWord)
    {
        const struct { const std::vector<float>* pts; LightStep step; } order[] = {
            { &m->firePts, kStepFire }, { &m->glowPts, kStepGlow }, { &m->glassPts, kStepGlass },
            { &m->quadPts, kStepQuad }, { &m->emitPts, kStepEmitter },
        };
        for (const auto& o : order)
            if (!o.pts->empty())
            {
                chosen = o.pts;
                how = o.step;
                break;
            }
    }
    const size_t n = chosen->size() / 3;
    if (!n)
    {
        how = m->height <= 6.0f ? kStepTop : kStepBody;
        memcpy(pos[0], m->height <= 6.0f ? m->top : m->middle, 3 * sizeof(float));
        return 1;
    }
    const std::vector<float>& pts = *chosen;
    // Points within 3 yards of each other, directly or through others, are one light at their middle.
    std::vector<int> group(n, -1);
    int groups = 0;
    for (size_t i = 0; i < n; ++i)
    {
        if (group[i] >= 0)
            continue;
        group[i] = groups;
        for (bool grew = true; grew;)
        {
            grew = false;
            for (size_t a = 0; a < n; ++a)
                if (group[a] == groups)
                    for (size_t b = 0; b < n; ++b)
                    {
                        if (group[b] >= 0)
                            continue;
                        const float dx = pts[a * 3] - pts[b * 3], dy = pts[a * 3 + 1] - pts[b * 3 + 1],
                                    dz = pts[a * 3 + 2] - pts[b * 3 + 2];
                        if (dx * dx + dy * dy + dz * dz < 9.0f)
                        {
                            group[b] = groups;
                            grew = true;
                        }
                    }
        }
        ++groups;
    }
    const int out = (std::min)(groups, kMaxFlames);
    for (int g = 0; g < out; ++g)
    {
        float sum[3] = {};
        int count = 0;
        for (size_t i = 0; i < n; ++i)
            if (group[i] == g)
            {
                for (int j = 0; j < 3; ++j)
                    sum[j] += pts[i * 3 + j];
                ++count;
            }
        for (int j = 0; j < 3; ++j)
            pos[g][j] = sum[j] / count;
    }
    return out;
}

// Lamps built into a building's own walls (2026-10-01). Stormwind's street lamps in this client (its root from
// patch-3.mpq) are part of the city's geometry, drawn with STORMWINDSTREETLAMP.BLP and STORMWINDLAMPGLASS.BLP:
// no doodad, game object or building light stands at them, so they had no light. Each group of glass triangles
// within 1.5 yards of each other is one lamp, lit like a Stormwind lamppost's glow, (0.92 0.74 0.22).
static void LampsInGeometry(const std::vector<float>& pts, WmoMesh& out)
{
    const size_t n = pts.size() / 3;
    std::vector<int> group(n, -1);
    int groups = 0;
    for (size_t i = 0; i < n; ++i)
    {
        if (group[i] >= 0)
            continue;
        std::vector<size_t> open{ i };
        group[i] = groups;
        float sum[3] = {};
        int count = 0;
        while (!open.empty())
        {
            const size_t a = open.back();
            open.pop_back();
            for (int j = 0; j < 3; ++j)
                sum[j] += pts[a * 3 + j];
            ++count;
            for (size_t b = 0; b < n; ++b)
            {
                if (group[b] >= 0)
                    continue;
                const float dx = pts[a * 3] - pts[b * 3], dy = pts[a * 3 + 1] - pts[b * 3 + 1],
                            dz = pts[a * 3 + 2] - pts[b * 3 + 2];
                if (dx * dx + dy * dy + dz * dz < 1.5f * 1.5f)
                {
                    group[b] = groups;
                    open.push_back(b);
                }
            }
        }
        ++groups;
        WmoLight L = {};
        for (int j = 0; j < 3; ++j)
            L.pos[j] = sum[j] / count;
        L.colour[0] = 1.0f; L.colour[1] = 0.80f; L.colour[2] = 0.24f;
        L.reach = 10.0f;
        L.set = 0;
        L.step = kStepWallGlass;
        strncpy_s(L.what, "LAMP", _TRUNCATE);
        out.lights.push_back(L);
    }
}

// The floors, from the opaque triangles (2026-10-01). The winding of a WMO's triangles is not relied on, so a
// ceiling counts as a floor here: MapFloorHeight takes the highest one under a height, which is the floor.
static void Floors(WmoMesh& out)
{
    WmoFloors& f = out.floors;
    const float* v = out.v.data();
    float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
    size_t g = 0;   // the group of triangle t: the spans lie in idx in order
    for (size_t t = 0; t + 2 < out.idx.size(); t += 3)
    {
        while (g < out.spans.size() && t >= out.spans[g].first + out.spans[g].count)
            ++g;
        const int room = g < out.spans.size() && t >= out.spans[g].first ? out.spans[g].room : -1;
        const float* a = v + out.idx[t] * 3;
        const float* b = v + out.idx[t + 1] * 3;
        const float* c = v + out.idx[t + 2] * 3;
        if (!std::isfinite(a[0]) || !std::isfinite(a[1]) || !std::isfinite(a[2]) ||
            !std::isfinite(b[0]) || !std::isfinite(b[1]) || !std::isfinite(b[2]) ||
            !std::isfinite(c[0]) || !std::isfinite(c[1]) || !std::isfinite(c[2]))
            continue;
        const float e0[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
        const float e1[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
        const float n[3] = { e0[1] * e1[2] - e0[2] * e1[1], e0[2] * e1[0] - e0[0] * e1[2], e0[0] * e1[1] - e0[1] * e1[0] };
        const float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (!std::isfinite(len) || len < 1e-6f || fabsf(n[2]) < 0.5f * len)
            continue;   // a wall, or steeper than 60 degrees
        f.room.push_back(static_cast<int16_t>(room));
        for (const float* p : { a, b, c })
        {
            f.tris.insert(f.tris.end(), p, p + 3);
            for (int j = 0; j < 2; ++j)
            {
                lo[j] = (std::min)(lo[j], p[j]);
                hi[j] = (std::max)(hi[j], p[j]);
            }
        }
    }
    const size_t nTri = f.tris.size() / 9;
    if (nTri == 0)
        return;
    if (!std::isfinite(lo[0]) || !std::isfinite(lo[1]) || !std::isfinite(hi[0]) || !std::isfinite(hi[1]) ||
        hi[0] < lo[0] || hi[1] < lo[1])
    {
        f = WmoFloors();
        return;
    }
    const double dx = (static_cast<double>(hi[0]) - static_cast<double>(lo[0])) / static_cast<double>(WmoFloors::kCell);
    const double dy = (static_cast<double>(hi[1]) - static_cast<double>(lo[1])) / static_cast<double>(WmoFloors::kCell);
    if (!std::isfinite(dx) || !std::isfinite(dy) || dx < 0.0 || dy < 0.0 || dx >= 4000000.0 || dy >= 4000000.0)
    {
        f = WmoFloors();
        return;
    }
    const uint64_t nx = static_cast<uint64_t>(dx) + 1;
    const uint64_t ny = static_cast<uint64_t>(dy) + 1;
    if (nx > 4000000 || ny > 4000000 || nx * ny > 4000000)
    {
        f = WmoFloors();   // over 8 km across: not a building
        return;
    }
    f.lo[0] = lo[0];
    f.lo[1] = lo[1];
    f.nx = static_cast<int>(nx);
    f.ny = static_cast<int>(ny);
    // Two passes: count each cell's triangles, then place them.
    auto span = [&](size_t t, int& x0, int& x1, int& y0, int& y1)
    {
        auto clampi = [](int v, int hi) { return v < 0 ? 0 : (v > hi ? hi : v); };
        const float* p = &f.tris[t * 9];
        const float mnx = (std::min)({ p[0], p[3], p[6] }), mxx = (std::max)({ p[0], p[3], p[6] });
        const float mny = (std::min)({ p[1], p[4], p[7] }), mxy = (std::max)({ p[1], p[4], p[7] });
        x0 = clampi(static_cast<int>((mnx - f.lo[0]) / WmoFloors::kCell), f.nx - 1);
        x1 = clampi(static_cast<int>((mxx - f.lo[0]) / WmoFloors::kCell), f.nx - 1);
        y0 = clampi(static_cast<int>((mny - f.lo[1]) / WmoFloors::kCell), f.ny - 1);
        y1 = clampi(static_cast<int>((mxy - f.lo[1]) / WmoFloors::kCell), f.ny - 1);
    };
    f.first.assign(static_cast<size_t>(f.nx) * f.ny + 1, 0);
    for (size_t t = 0; t < nTri; ++t)
    {
        int x0, x1, y0, y1;
        span(t, x0, x1, y0, y1);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                ++f.first[static_cast<size_t>(y) * f.nx + x + 1];
    }
    for (size_t c = 1; c < f.first.size(); ++c)
        f.first[c] += f.first[c - 1];
    f.list.resize(f.first.back());
    std::vector<uint32_t> at(f.first.begin(), f.first.end() - 1);
    for (size_t t = 0; t < nTri; ++t)
    {
        int x0, x1, y0, y1;
        span(t, x0, x1, y0, y1);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                f.list[at[static_cast<size_t>(y) * f.nx + x]++] = static_cast<uint32_t>(t);
    }
}

bool WmoLoad(const std::string& rootName, WmoMesh& out)
{
    out = WmoMesh();
    std::vector<uint8_t> d;
    if (!MpqRead(rootName.c_str(), d))
        return false;
    std::vector<uint32_t> blend, texOff, matDiff;
    std::string motx;
    for (size_t o = 0; o + 8 <= d.size();)
    {
        const uint32_t tag = U32(d, o), size = U32(d, o + 4);
        if (!RangeOk(d.size(), o + 8, size))
            break;
        if (tag == kMOHD && size >= 60)
        {
            out.groups = U32(d, o + 8 + 4);
            memcpy(out.lo, &d[o + 8 + 36], 12);
            memcpy(out.hi, &d[o + 8 + 48], 12);
        }
        if (tag == kMOMT)
            for (size_t m = 0; m + 64 <= size; m += 64)
            {
                blend.push_back(U32(d, o + 8 + m + 8));
                texOff.push_back(U32(d, o + 8 + m + 12));   // its first texture, an offset into MOTX
                matDiff.push_back(U32(d, o + 8 + m + 28));
            }
        if (tag == kMOTX)
            motx.assign(reinterpret_cast<const char*>(&d[o + 8]), size);
        o += 8 + static_cast<size_t>(size);
    }
    std::vector<bool> glass(texOff.size(), false), pane(texOff.size(), false);
    for (size_t m = 0; m < texOff.size(); ++m)
        if (texOff[m] < motx.size())
        {
            std::string t(motx.c_str() + texOff[m]);
            for (char& ch : t)
                ch = ch >= 'a' && ch <= 'z' ? static_cast<char>(ch - 32) : ch;
            glass[m] = t.find("LAMPGLASS") != std::string::npos;
            // Not Ironforge's or Blackrock's: their windows look into the mountain.
            pane[m] = (t.find("_WND_") != std::string::npos || t.find("WINDOW") != std::string::npos) &&
                      t.find("IRNFG") == std::string::npos && t.find("BRSPIRE") == std::string::npos;
        }
    std::vector<float> glassPts;
    if (out.groups == 0 || out.groups > 1024)
        return false;
    Lights(d, out);
    Doors(d, out.openings);
    // "<root>_000.wmo": the root's name without its ".wmo".
    const size_t dot = rootName.size() >= 4 ? rootName.size() - 4 : rootName.size();
    const std::string stem = rootName.substr(0, dot);
    for (unsigned g = 0; g < out.groups; ++g)
    {
        char name[16];
        _snprintf_s(name, sizeof(name), _TRUNCATE, "_%03u.wmo", g);
        if (MpqRead((stem + name).c_str(), d) && Group(d, blend, glass, pane, glassPts, out))
            ++out.groupsRead;
    }
    for (WmoLiquid& l : out.liquids)
        if (l.mat >= 0 && static_cast<size_t>(l.mat) < matDiff.size())
            for (int k = 0; k < 3; ++k)
                l.colour[k] = ((matDiff[l.mat] >> (16 - 8 * k)) & 0xFF) / 255.0f;
    LampsInGeometry(glassPts, out);
    Floors(out);
    return out.groupsRead > 0 && !out.idx.empty();
}

bool WmoLeavesLoad(const std::string& rootName, WmoLeaves& out)
{
    out = WmoLeaves();
    std::vector<uint8_t> d;
    if (!MpqRead(rootName.c_str(), d))
        return false;
    unsigned groups = 0;
    std::vector<uint32_t> blend, texOff;
    std::string motx;
    for (size_t o = 0; o + 8 <= d.size();)
    {
        const uint32_t tag = U32(d, o), size = U32(d, o + 4);
        if (!RangeOk(d.size(), o + 8, size))
            break;
        if (tag == kMOHD && size >= 60) groups = U32(d, o + 8 + 4);
        if (tag == kMOMT)
            for (size_t m = 0; m + 64 <= size; m += 64)
            {
                blend.push_back(U32(d, o + 8 + m + 8));
                texOff.push_back(U32(d, o + 8 + m + 12));
            }
        if (tag == kMOTX)
            motx.assign(reinterpret_cast<const char*>(&d[o + 8]), size);
        o += 8 + static_cast<size_t>(size);
    }
    if (groups == 0 || groups > 1024)
        return false;
    // Each alpha-keyed material's texture, once.
    std::vector<int> slot(blend.size(), -1);
    for (size_t m = 0; m < blend.size(); ++m)
        if (blend[m] == 1 && texOff[m] < motx.size())
        {
            const std::string t(motx.c_str() + texOff[m]);
            if (t.empty())
                continue;
            auto it = std::find(out.tex.begin(), out.tex.end(), t);
            slot[m] = static_cast<int>(it - out.tex.begin());
            if (it == out.tex.end())
                out.tex.push_back(t);
        }
    if (out.tex.empty())
        return true;
    const size_t dot = rootName.size() >= 4 ? rootName.size() - 4 : rootName.size();
    const std::string stem = rootName.substr(0, dot);
    for (unsigned g = 0; g < groups; ++g)
    {
        char name[16];
        _snprintf_s(name, sizeof(name), _TRUNCATE, "_%03u.wmo", g);
        if (!MpqRead((stem + name).c_str(), d))
            continue;
        for (size_t o = 0; o + 8 <= d.size();)
        {
            const uint32_t tag = U32(d, o), size = U32(d, o + 4);
            if (!RangeOk(d.size(), o + 8, size))
                break;
            const size_t end = o + 8 + static_cast<size_t>(size);
            if (tag == kMOGP && RangeOk(end, o + 8, 0x44))
            {
                const uint32_t flags = U32(d, o + 8 + 8);
                if ((flags & 0x88) == 0x80 || ((flags & 0x2000) && !(flags & 0x48)))
                    break;   // unreachable, or indoors: the roof shades it
                const uint8_t* mopy = nullptr; size_t nTri = 0;
                const uint8_t* movi = nullptr; size_t nIdx = 0;
                const uint8_t* movt = nullptr; size_t nVert = 0;
                const uint8_t* motv = nullptr; size_t nUv = 0;
                for (size_t s = o + 8 + 0x44; s + 8 <= end;)
                {
                    const uint32_t t = U32(d, s), n = U32(d, s + 4);
                    if (!RangeOk(end, s + 8, n))
                        break;
                    if (t == kMOPY) { mopy = &d[s + 8]; nTri = n / 2; }
                    if (t == kMOVI) { movi = &d[s + 8]; nIdx = n / 2; }
                    if (t == kMOVT) { movt = &d[s + 8]; nVert = n / 12; }
                    if (t == kMOTV && !motv) { motv = &d[s + 8]; nUv = n / 8; }   // the first set
                    s += 8 + static_cast<size_t>(n);
                }
                if (!mopy || !movi || !movt || !motv)
                    break;
                nTri = (std::min)(nTri, nIdx / 3);
                for (size_t i = 0; i < nTri; ++i)
                {
                    const uint8_t mat = mopy[i * 2 + 1];
                    if (mat == 0xFF || mat >= slot.size() || slot[mat] < 0)
                        continue;
                    uint16_t tri[3];
                    memcpy(tri, movi + i * 6, 6);
                    if (tri[0] >= nVert || tri[1] >= nVert || tri[2] >= nVert ||
                        tri[0] >= nUv || tri[1] >= nUv || tri[2] >= nUv)
                        continue;
                    for (uint16_t k : tri)
                    {
                        float p[5];
                        memcpy(p, movt + k * 12, 12);
                        memcpy(p + 3, motv + k * 8, 8);
                        out.tri.insert(out.tri.end(), p, p + 5);
                    }
                    out.texOf.push_back(static_cast<uint16_t>(slot[mat]));
                }
                break;
            }
            o = end;
        }
    }
    return true;
}

bool WmoDoodads(const std::string& rootName, std::vector<WmoDoodad>& out)
{
    out.clear();
    std::vector<uint8_t> d;
    if (!MpqRead(rootName.c_str(), d))
        return false;
    unsigned groups = 0;
    size_t modn = 0, modnSize = 0, mods = 0, modsSize = 0, modd = 0, moddSize = 0;
    for (size_t o = 0; o + 8 <= d.size();)
    {
        const uint32_t tag = U32(d, o), size = U32(d, o + 4);
        if (!RangeOk(d.size(), o + 8, size))
            break;
        if (tag == kMOHD && size >= 60) groups = U32(d, o + 8 + 4);
        if (tag == kMODN) { modn = o + 8; modnSize = size; }
        if (tag == kMODS) { mods = o + 8; modsSize = size; }
        if (tag == kMODD) { modd = o + 8; moddSize = size; }
        o += 8 + static_cast<size_t>(size);
    }
    if (!modnSize || !moddSize || groups == 0 || groups > 1024)
        return false;
    const uint32_t nDoodads = static_cast<uint32_t>(moddSize / 40);
    std::vector<uint8_t> root;
    root.swap(d);
    // Which doodads an outdoor group lists (MODR: 16-bit indices into MODD), by the same rule as Group's:
    // indoor is 0x2000 without 0x40 or 0x8, and an unreachable group (0x80 without 0x8) lists nothing the
    // client draws.
    std::vector<bool> outdoor(nDoodads, false);
    const size_t dot = rootName.size() >= 4 ? rootName.size() - 4 : rootName.size();
    const std::string stem = rootName.substr(0, dot);
    for (unsigned g = 0; g < groups; ++g)
    {
        char name[16];
        _snprintf_s(name, sizeof(name), _TRUNCATE, "_%03u.wmo", g);
        if (!MpqRead((stem + name).c_str(), d))
            continue;
        for (size_t o = 0; o + 8 <= d.size();)
        {
            const uint32_t tag = U32(d, o), size = U32(d, o + 4);
            if (!RangeOk(d.size(), o + 8, size))
                break;
            const size_t end = o + 8 + static_cast<size_t>(size);
            if (tag == kMOGP && RangeOk(end, o + 8, 0x44))
            {
                const uint32_t flags = U32(d, o + 8 + 8);
                if ((flags & 0x88) != 0x80 && !((flags & 0x2000) && !(flags & 0x48)))
                    for (size_t s = o + 8 + 0x44; s + 8 <= end;)
                    {
                        const uint32_t t = U32(d, s), n = U32(d, s + 4);
                        if (!RangeOk(end, s + 8, n))
                            break;
                        if (t == kMODR)
                            for (size_t k = s + 8; k + 2 <= s + 8 + static_cast<size_t>(n); k += 2)
                            {
                                uint16_t i;
                                memcpy(&i, &d[k], 2);
                                if (i < nDoodads)
                                    outdoor[i] = true;
                            }
                        s += 8 + static_cast<size_t>(n);
                    }
            }
            o = end;
        }
    }
    for (uint32_t i = 0; i < nDoodads; ++i)
    {
        if (!outdoor[i])
            continue;
        const size_t o = modd + i * 40ull;
        const uint32_t nameOff = U32(root, o) & 0xFFFFFF;
        if (nameOff >= modnSize)
            continue;
        WmoDoodad w = {};
        for (size_t k = modn + nameOff; k < modn + modnSize && root[k]; ++k)
            w.name += static_cast<char>(root[k] >= 'a' && root[k] <= 'z' ? root[k] - 32 : root[k]);
        memcpy(w.pos, &root[o + 4], 12);
        memcpy(w.q, &root[o + 16], 16);
        memcpy(&w.scale, &root[o + 32], 4);
        if (!(w.scale > 0.0f && w.scale < 100.0f))
            w.scale = 1.0f;
        for (size_t sOff = mods; sOff + 32 <= mods + modsSize; sOff += 32)
        {
            const uint32_t first = U32(root, sOff + 20), count = U32(root, sOff + 24);
            if (i >= first && i < first + count)
            {
                w.set = static_cast<uint16_t>((sOff - mods) / 32);
                break;
            }
        }
        if (!w.name.empty())
            out.push_back(std::move(w));
    }
    return true;
}
