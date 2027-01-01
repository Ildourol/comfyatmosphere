// leafart: the game's foliage textures painted anew (2026-12-26). They are 128 or 256 texels wide with a hard cut round
// blobs of leaves. Here one is doubled in size, single leaves are painted along the cut and in the gaps in the colours
// round them, and its smaller mips keep as much of it past the alpha test as the first, so far trees do not thin out.
// No Direct3D here: foliage.cpp runs it on a worker, and build-testing on the game's files.

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "leafart.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
    struct Rgb { float r, g, b; };

    uint32_t Mix(uint32_t h)
    {
        h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
        return h;
    }
    float Rand(uint32_t& s)
    {
        s += 0x9E3779B9u;
        return (Mix(s) >> 8) * (1.0f / 16777216.0f);
    }

    // A running mean over 2 r + 1 texels, across and down; past the edge counts as the edge.
    void Box(std::vector<float>& v, int w, int h, int r)
    {
        std::vector<float> t((std::max)(w, h));
        const float k = 1.0f / (2 * r + 1);
        const auto line = [&](float* p, int n, int step) {
            float sum = 0.0f;
            for (int i = -r; i <= r; ++i)
                sum += p[(std::min)((std::max)(i, 0), n - 1) * step];
            for (int i = 0; i < n; ++i)
            {
                t[i] = sum * k;
                sum += p[(std::min)(i + r + 1, n - 1) * step] - p[(std::max)(i - r, 0) * step];
            }
            for (int i = 0; i < n; ++i)
                p[i * step] = t[i];
        };
        for (int y = 0; y < h; ++y) line(&v[y * w], w, 1);
        for (int x = 0; x < w; ++x) line(&v[x], h, w);
    }

    // Green, or a strong yellow, orange, red or purple: a leaf's. Bark, rope and stone are neither.
    bool Leafy(const Rgb& c)
    {
        const float hi = (std::max)((std::max)(c.r, c.g), c.b), lo = (std::min)((std::min)(c.r, c.g), c.b);
        const float sat = hi > 1.0f ? (hi - lo) / hi : 0.0f;
        return (c.g >= c.r * 0.94f && c.g > c.b * 0.9f && sat > 0.12f) || sat > 0.5f || (c.b > c.r && sat > 0.18f);
    }
}

float LeafCoverage(const LeafImage& in, int ref)
{
    size_t n = 0;
    for (size_t i = 3; i < in.px.size(); i += 4)
        n += in.px[i] >= ref;
    return in.px.empty() ? 0.0f : static_cast<float>(n) * 4.0f / in.px.size();
}

bool LeafPaint(const LeafImage& in, float fill, int ref, bool needles, LeafImage& out)
{
    if (in.w < 32 || in.h < 32 || in.w > 512 || in.h > 512)
        return false;
    ref = (std::min)((std::max)(ref, 1), 254);
    const float cover = LeafCoverage(in, ref);
    if (cover < 0.08f || cover > 0.97f)
        return false;
    const int w = in.w * 2, h = in.h * 2;
    const size_t n = static_cast<size_t>(w) * h;

    // Twice the size, the colours weighed by their alpha: the colour behind the cut does not bleed in.
    std::vector<float> a(n), cr(n), cg(n), cb(n);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            const float fx = (x + 0.5f) * 0.5f - 0.5f, fy = (y + 0.5f) * 0.5f - 0.5f;
            const int x0 = static_cast<int>(floorf(fx)), y0 = static_cast<int>(floorf(fy));
            float s[4] = {}, ws = 0.0f;
            for (int j = 0; j < 2; ++j)
                for (int i = 0; i < 2; ++i)
                {
                    const uint8_t* p = &in.px[4 * (static_cast<size_t>((std::min)((std::max)(y0 + j, 0), in.h - 1)) * in.w +
                                                   (std::min)((std::max)(x0 + i, 0), in.w - 1))];
                    const float k = (i ? fx - x0 : 1.0f - (fx - x0)) * (j ? fy - y0 : 1.0f - (fy - y0));
                    const float ka = k * (p[3] + 1.0f);
                    s[0] += ka * p[0]; s[1] += ka * p[1]; s[2] += ka * p[2]; s[3] += k * p[3];
                    ws += ka;
                }
            const size_t o = static_cast<size_t>(y) * w + x;
            cb[o] = s[0] / ws; cg[o] = s[1] / ws; cr[o] = s[2] / ws; a[o] = s[3];
        }

    // The colour the leaves have round every texel, and how much of the ground round it they cover.
    const int r1 = (std::max)(w / 40, 3), r2 = (std::max)(w / 64, 2);
    std::vector<float> near1(n), fr(n), fg(n), fb(n), fw(n);
    for (size_t o = 0; o < n; ++o)
    {
        const float m = a[o] >= ref ? 1.0f : 0.0f;
        near1[o] = m;
        fr[o] = cr[o] * m; fg[o] = cg[o] * m; fb[o] = cb[o] * m; fw[o] = m;
    }
    for (int k = 0; k < 2; ++k)
    {
        Box(near1, w, h, r2);
        Box(fr, w, h, r1); Box(fg, w, h, r1); Box(fb, w, h, r1); Box(fw, w, h, r1);
    }

    // A side of the picture with nothing on it stays empty: leaves cut off straight there would show the card.
    const auto sideOpen = [&](int x0, int y0, int dx, int dy, int count) {
        int solid = 0;
        for (int i = 0; i < count; ++i)
            solid += in.px[4 * (static_cast<size_t>(y0 + dy * i) * in.w + x0 + dx * i) + 3] >= ref;
        return solid * 50 > count;
    };
    const bool open[4] = { sideOpen(0, 0, 0, 1, in.h), sideOpen(in.w - 1, 0, 0, 1, in.h), sideOpen(0, 0, 1, 0, in.w),
                           sideOpen(0, in.h - 1, 1, 0, in.w) };

    out.w = w; out.h = h;
    out.px.resize(n * 4);
    const auto put = [&](size_t o, float r, float g, float b, float alpha) {
        const auto c = [](float v) { return static_cast<uint8_t>((std::min)((std::max)(v, 0.0f), 255.0f) + 0.5f); };
        uint8_t* p = &out.px[o * 4];
        p[0] = c(b); p[1] = c(g); p[2] = c(r); p[3] = c(alpha);
    };
    // A sharper cut than the doubled one's: the same line, a texel or two wide.
    for (size_t o = 0; o < n; ++o)
        put(o, cr[o], cg[o], cb[o], ref + (a[o] - ref) * 2.0f);

    // The leaves, from the back of the gaps to the front of the edges.
    struct Leaf { int x, y; float dx, dy, len, wide, shade; bool back; };
    std::vector<Leaf> leaves;
    const float size = w / 512.0f;
    const float len0 = (needles ? 20.0f : 15.0f) * (std::max)(size, 0.5f), wide0 = needles ? 0.13f : 0.36f;
    const float step = (needles ? 5.0f : 6.0f) * (std::max)(size, 0.5f);
    const float gap = 0.62f - 0.42f * (std::min)((std::max)(fill, 0.0f), 1.0f);   // this much cover round a gap fills it
    uint32_t seed = Mix(static_cast<uint32_t>(w * 7919 + h) ^ static_cast<uint32_t>(cover * 1e6f));
    size_t leafyN = 0, seen = 0;
    for (float gy = step * 0.5f; gy < h; gy += step)
        for (float gx = step * 0.5f; gx < w; gx += step)
        {
            const float jx = Rand(seed) - 0.5f, jy = Rand(seed) - 0.5f, turn = Rand(seed) - 0.5f, sz = Rand(seed),
                        sh = Rand(seed);
            const int x = (std::min)((std::max)(static_cast<int>(gx + jx * step), 1), w - 2);
            const int y = (std::min)((std::max)(static_cast<int>(gy + jy * step), 1), h - 2);
            const size_t o = static_cast<size_t>(y) * w + x;
            const float c = near1[o];
            if (fw[o] < 0.02f || c < 0.12f)
                continue;
            const Rgb col = { fr[o] / fw[o], fg[o] / fw[o], fb[o] / fw[o] };
            const bool solid = a[o] >= ref;
            ++seen;
            if (!Leafy(col))
                continue;
            ++leafyN;
            const bool hole = !solid && c > gap;
            const bool edge = solid && c < 0.93f;
            if (!hole && !edge)
                continue;
            // Out from the leaves where there is an out; any way inside a gap.
            const int d = r2;
            const auto at = [&](int xx, int yy) {
                return near1[static_cast<size_t>((std::min)((std::max)(yy, 0), h - 1)) * w + (std::min)((std::max)(xx, 0), w - 1)];
            };
            float nx = at(x - d, y) - at(x + d, y), ny = at(x, y - d) - at(x, y + d);
            const float l = sqrtf(nx * nx + ny * ny);
            float ang = l > 0.02f ? atan2f(ny, nx) : sh * 6.2831853f;
            ang += turn * (hole ? 2.8f : 1.7f);
            Leaf f;
            f.x = x; f.y = y;
            f.dx = cosf(ang); f.dy = sinf(ang);
            f.len = len0 * (0.7f + 0.6f * sz);
            f.wide = wide0 * (0.85f + 0.3f * sh);
            f.back = hole;
            f.shade = hole ? 0.58f + 0.24f * sh : 0.84f + 0.34f * sh;
            leaves.push_back(f);
        }
    if (seen == 0 || leafyN * 5 < seen * 2)
        return false;   // wood, cloth or rope for the most part
    std::stable_sort(leaves.begin(), leaves.end(), [](const Leaf& p, const Leaf& q) { return p.back && !q.back; });
    std::vector<uint8_t> own(n, 0);   // 1: painted by a leaf of the gaps, which no edge of the picture shows through
    for (const Leaf& f : leaves)
    {
        const size_t o0 = static_cast<size_t>(f.y) * w + f.x;
        const float kw = 1.0f / fw[o0];
        const Rgb col = { fr[o0] * kw, fg[o0] * kw, fb[o0] * kw };
        const int r = static_cast<int>(f.len) + 1;
        for (int y = (std::max)(f.y - r, 0); y <= (std::min)(f.y + r, h - 1); ++y)
            for (int x = (std::max)(f.x - r, 0); x <= (std::min)(f.x + r, w - 1); ++x)
            {
                if ((!open[0] && x < 3) || (!open[1] && x > w - 4) || (!open[2] && y < 3) || (!open[3] && y > h - 4))
                    continue;
                const float px = x - f.x + 0.0f, py = y - f.y + 0.0f;
                const float u = (px * f.dx + py * f.dy) / f.len + 0.3f;   // 0 the stalk, 1 the tip
                if (u <= 0.0f || u >= 1.0f)
                    continue;
                const float v = (py * f.dx - px * f.dy) / (f.len * f.wide);
                const float half = 1.9f * sqrtf(u) * (1.0f - u) * 0.72f;   // widest a third of the way up
                const float in01 = (half - fabsf(v)) * f.len * f.wide;      // texels inside its line
                if (in01 <= -0.7f)
                    continue;
                const size_t o = static_cast<size_t>(y) * w + x;
                const bool solid = a[o] >= ref;
                if (f.back && solid)
                    continue;   // behind the picture's own leaves
                const float cov = (std::min)((std::max)(in01 + 0.5f, 0.0f), 1.0f);
                // The middle vein and one half in the shade of the other.
                const float vein = fabsf(v) * f.len * f.wide < 0.55f ? 0.82f : 1.0f;
                const float light = f.shade * vein * (v > 0.0f ? 1.06f : 0.9f) * (0.86f + 0.24f * u);
                uint8_t* p = &out.px[o * 4];
                // On the picture's own leaves only a touch: its painting stays.
                const float k = solid ? cov * 0.4f : cov;
                p[0] = static_cast<uint8_t>((std::min)(p[0] + (col.b * light - p[0]) * k, 255.0f));
                p[1] = static_cast<uint8_t>((std::min)(p[1] + (col.g * light - p[1]) * k, 255.0f));
                p[2] = static_cast<uint8_t>((std::min)(p[2] + (col.r * light - p[2]) * k, 255.0f));
                const float al = ref + (cov - 0.5f) * 2.0f * (cov > 0.5f ? 255.0f - ref : static_cast<float>(ref));
                p[3] = (std::max)(p[3], static_cast<uint8_t>((std::min)((std::max)(al, 0.0f), 255.0f)));
                own[o] = 1;
            }
    }
    // As bright and as strong in its contrast as the client's: doubling it smoothed its paint, and the leaves in the
    // gaps are darker.
    {
        double m[3] = {}, v[3] = {}, m0[3] = {}, v0[3] = {};
        size_t c = 0, c0 = 0;
        const auto sum = [ref](const std::vector<uint8_t>& px, double* mean, double* var, size_t& count) {
            for (size_t o = 0; o + 3 < px.size(); o += 4)
                if (px[o + 3] >= ref)
                {
                    ++count;
                    for (int k = 0; k < 3; ++k)
                    {
                        mean[k] += px[o + k];
                        var[k] += static_cast<double>(px[o + k]) * px[o + k];
                    }
                }
            for (int k = 0; k < 3; ++k)
            {
                mean[k] /= (std::max)(count, static_cast<size_t>(1));
                var[k] = sqrt((std::max)(var[k] / (std::max)(count, static_cast<size_t>(1)) - mean[k] * mean[k], 1.0));
            }
        };
        sum(in.px, m0, v0, c0);
        sum(out.px, m, v, c);
        // One contrast for the three channels: each its own would change the hues.
        const double gain = (std::min)((std::max)((v0[0] + v0[1] + v0[2]) / (v[0] + v[1] + v[2]), 1.0), 1.45);
        for (size_t o = 0; o < out.px.size(); o += 4)
            for (int k = 0; k < 3; ++k)
                out.px[o + k] = static_cast<uint8_t>((std::min)((std::max)((out.px[o + k] - m[k]) * gain + m0[k], 0.0), 255.0) + 0.5);
        for (size_t o = 0; o < n; ++o)
            for (float* p : { &fb[o], &fg[o], &fr[o] })
            {
                const int k = p == &fb[o] ? 0 : p == &fg[o] ? 1 : 2;
                *p = static_cast<float>((std::min)((std::max)((*p / (std::max)(fw[o], 1e-3f) - m[k]) * gain + m0[k], 0.0), 255.0)) * fw[o];
            }
    }
    // The colour under the cut: the leaves' own, so the filtering finds no dark or white rim there.
    for (size_t o = 0; o < n; ++o)
        if (out.px[o * 4 + 3] < 24 && fw[o] > 1e-3f)
            put(o, fr[o] / fw[o], fg[o] / fw[o], fb[o] / fw[o], out.px[o * 4 + 3]);
    return true;
}

void LeafMip(const LeafImage& in, int ref, float coverage, LeafImage& out)
{
    out.w = (std::max)(in.w / 2, 1); out.h = (std::max)(in.h / 2, 1);
    out.px.assign(static_cast<size_t>(out.w) * out.h * 4, 0);
    unsigned hist[256] = {};
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x)
        {
            float s[4] = {}, ws = 0.0f;
            for (int j = 0; j < 2; ++j)
                for (int i = 0; i < 2; ++i)
                {
                    const uint8_t* p = &in.px[4 * (static_cast<size_t>((std::min)(y * 2 + j, in.h - 1)) * in.w +
                                                   (std::min)(x * 2 + i, in.w - 1))];
                    const float k = p[3] + 1.0f;
                    s[0] += k * p[0]; s[1] += k * p[1]; s[2] += k * p[2]; s[3] += p[3] * 0.25f;
                    ws += k;
                }
            uint8_t* o = &out.px[4 * (static_cast<size_t>(y) * out.w + x)];
            for (int c = 0; c < 3; ++c)
                o[c] = static_cast<uint8_t>(s[c] / ws + 0.5f);
            o[3] = static_cast<uint8_t>(s[3] + 0.5f);
            ++hist[o[3]];
        }
    // The alpha that as many texels reach as the share asks for goes to the test's threshold.
    const float want = coverage * out.w * out.h;
    float have = 0.0f;
    int cut = 255;
    while (cut > 1 && have + hist[cut] < want)
        have += hist[cut--];
    const float k = static_cast<float>(ref) / cut;
    if (k > 1.0f)
        for (size_t i = 3; i < out.px.size(); i += 4)
            out.px[i] = static_cast<uint8_t>((std::min)(out.px[i] * k + 0.5f, 255.0f));
}

bool LeafDecode(int format, const uint8_t* src, int pitch, int w, int h, LeafImage& out)
{
    if (!src || w < 1 || h < 1 || format < 0 || format > 3)
        return false;
    out.w = w; out.h = h;
    out.px.resize(static_cast<size_t>(w) * h * 4);
    if (format == 3)
    {
        for (int y = 0; y < h; ++y)
            memcpy(&out.px[static_cast<size_t>(y) * w * 4], src + static_cast<ptrdiff_t>(y) * pitch, static_cast<size_t>(w) * 4);
        return true;
    }
    const int bytes = format == 0 ? 8 : 16;
    for (int by = 0; by < (h + 3) / 4; ++by)
        for (int bx = 0; bx < (w + 3) / 4; ++bx)
        {
            const uint8_t* b = src + static_cast<ptrdiff_t>(by) * pitch + bx * bytes;
            uint8_t alpha[16];
            memset(alpha, 255, sizeof(alpha));
            if (format == 1)
                for (int i = 0; i < 16; ++i)
                    alpha[i] = static_cast<uint8_t>(((b[i / 2] >> ((i & 1) * 4)) & 15) * 17);
            else if (format == 2)
            {
                int t[8] = { b[0], b[1] };
                for (int i = 0; i < 6; ++i)
                    t[i + 2] = b[0] > b[1] ? ((6 - i) * b[0] + (1 + i) * b[1]) / 7
                                           : i < 4 ? ((4 - i) * b[0] + (1 + i) * b[1]) / 5 : i == 4 ? 0 : 255;
                uint64_t bits = 0;
                for (int i = 0; i < 6; ++i)
                    bits |= static_cast<uint64_t>(b[2 + i]) << (8 * i);
                for (int i = 0; i < 16; ++i)
                    alpha[i] = static_cast<uint8_t>(t[(bits >> (3 * i)) & 7]);
            }
            const uint8_t* c = b + (format == 0 ? 0 : 8);
            const unsigned c0 = c[0] | c[1] << 8, c1 = c[2] | c[3] << 8;
            int p[4][4];
            const auto wide = [&](unsigned v, int* o) {
                o[2] = ((v >> 11) & 31) * 255 / 31; o[1] = ((v >> 5) & 63) * 255 / 63; o[0] = (v & 31) * 255 / 31; o[3] = 255;
            };
            wide(c0, p[0]); wide(c1, p[1]);
            const bool four = format != 0 || c0 > c1;
            for (int k = 0; k < 4; ++k)
            {
                p[2][k] = four ? (2 * p[0][k] + p[1][k]) / 3 : (p[0][k] + p[1][k]) / 2;
                p[3][k] = four ? (p[0][k] + 2 * p[1][k]) / 3 : 0;
            }
            const uint32_t idx = c[4] | c[5] << 8 | c[6] << 16 | static_cast<uint32_t>(c[7]) << 24;
            for (int i = 0; i < 16; ++i)
            {
                const int x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
                if (x >= w || y >= h)
                    continue;
                const int* q = p[(idx >> (2 * i)) & 3];
                uint8_t* o = &out.px[4 * (static_cast<size_t>(y) * w + x)];
                o[0] = static_cast<uint8_t>(q[0]); o[1] = static_cast<uint8_t>(q[1]); o[2] = static_cast<uint8_t>(q[2]);
                o[3] = format == 0 ? static_cast<uint8_t>(q[3]) : alpha[i];
            }
        }
    return true;
}

void LeafEncodeDxt5(const LeafImage& in, uint8_t* dst, int pitch)
{
    for (int by = 0; by < (in.h + 3) / 4; ++by)
        for (int bx = 0; bx < (in.w + 3) / 4; ++bx)
        {
            uint8_t* b = dst + static_cast<ptrdiff_t>(by) * pitch + bx * 16;
            const uint8_t* t[16];
            int lo[4] = { 255, 255, 255, 255 }, hi[4] = {};
            for (int i = 0; i < 16; ++i)
            {
                t[i] = &in.px[4 * (static_cast<size_t>((std::min)(by * 4 + (i >> 2), in.h - 1)) * in.w +
                                   (std::min)(bx * 4 + (i & 3), in.w - 1))];
                for (int k = 0; k < 4; ++k)
                {
                    lo[k] = (std::min)(lo[k], static_cast<int>(t[i][k]));
                    hi[k] = (std::max)(hi[k], static_cast<int>(t[i][k]));
                }
            }
            // Alpha: eight steps from the highest to the lowest.
            b[0] = static_cast<uint8_t>(hi[3]); b[1] = static_cast<uint8_t>(lo[3]);
            uint64_t bits = 0;
            if (hi[3] > lo[3])
                for (int i = 0; i < 16; ++i)
                {
                    const int s = ((hi[3] - t[i][3]) * 7 + (hi[3] - lo[3]) / 2) / (hi[3] - lo[3]);   // 0 highest .. 7 lowest
                    bits |= static_cast<uint64_t>(s == 0 ? 0 : s == 7 ? 1 : s + 1) << (3 * i);
                }
            for (int i = 0; i < 6; ++i)
                b[2 + i] = static_cast<uint8_t>(bits >> (8 * i));
            // Colour: along the box's diagonal, turned where green falls as red or blue rises, pulled in a little.
            int cov[2] = {};
            const int mid[3] = { (lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2 };
            for (int i = 0; i < 16; ++i)
            {
                cov[0] += (t[i][0] - mid[0]) * (t[i][1] - mid[1]);
                cov[1] += (t[i][2] - mid[2]) * (t[i][1] - mid[1]);
            }
            int e0[3], e1[3];
            for (int k = 0; k < 3; ++k)
            {
                const int inset = (hi[k] - lo[k]) / 16;
                e0[k] = hi[k] - inset; e1[k] = lo[k] + inset;
            }
            if (cov[0] < 0) std::swap(e0[0], e1[0]);
            if (cov[1] < 0) std::swap(e0[2], e1[2]);
            const auto pack = [](const int* e) {
                return static_cast<unsigned>(((e[2] * 31 + 127) / 255) << 11 | ((e[1] * 63 + 127) / 255) << 5 | ((e[0] * 31 + 127) / 255));
            };
            unsigned c0 = pack(e0), c1 = pack(e1);
            if (c0 < c1) { std::swap(c0, c1); for (int k = 0; k < 3; ++k) std::swap(e0[k], e1[k]); }
            uint32_t idx = 0;
            const int d[3] = { e0[0] - e1[0], e0[1] - e1[1], e0[2] - e1[2] };
            const int dd = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
            if (c0 != c1 && dd > 0)
                for (int i = 0; i < 16; ++i)
                {
                    const int u = (t[i][0] - e1[0]) * d[0] + (t[i][1] - e1[1]) * d[1] + (t[i][2] - e1[2]) * d[2];
                    const int s = (std::min)((std::max)((u * 6 + dd) / (2 * dd), 0), 3);   // 0 at e1 .. 3 at e0
                    static const uint32_t code[4] = { 1, 3, 2, 0 };
                    idx |= code[s] << (2 * i);
                }
            b[8] = static_cast<uint8_t>(c0); b[9] = static_cast<uint8_t>(c0 >> 8);
            b[10] = static_cast<uint8_t>(c1); b[11] = static_cast<uint8_t>(c1 >> 8);
            for (int i = 0; i < 4; ++i)
                b[12 + i] = static_cast<uint8_t>(idx >> (8 * i));
        }
}
