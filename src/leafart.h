// leafart: a foliage texture painted anew, with leaves along its edges and in its gaps. See leafart.cpp.
#pragma once

#include <cstdint>
#include <vector>

struct LeafImage
{
    int w = 0, h = 0;
    std::vector<uint8_t> px;   // B G R A, a row after the other
};

// fill 0..1: how much of the gaps between the leaves is closed. ref: the alpha test's threshold, 0..255. needles: thin
// leaves, for pines and palms. The result is twice the size (never over 1024). False: not a picture of leaves.
bool LeafPaint(const LeafImage& in, float fill, int ref, bool needles, LeafImage& out);
// The next level of its mips, with as much of it past the alpha test as coverage says (0..1).
void LeafMip(const LeafImage& in, int ref, float coverage, LeafImage& out);
float LeafCoverage(const LeafImage& in, int ref);
// Any D3D9 foliage format to B G R A: 0 DXT1, 1 DXT3, 2 DXT5, 3 A8R8G8B8. src's rows (of blocks) are pitch apart.
bool LeafDecode(int format, const uint8_t* src, int pitch, int w, int h, LeafImage& out);
void LeafEncodeDxt5(const LeafImage& in, uint8_t* dst, int pitch);
