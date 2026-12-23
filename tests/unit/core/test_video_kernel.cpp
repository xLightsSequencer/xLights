#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

#include "effects/ispc/VideoFunctions.ispc.h"

// VideoEffectProcessRows (row spans, int maths) against VideoEffectProcess (one
// pixel per index, float maths), which is what Video drew with before.

namespace {

struct Geometry {
    int bw = 0;
    int bh = 0;
    int iw = 0;
    int ih = 0;
    int ch = 4;
    int xoffset = 0;
    int yoffset = 0;
    int startx = 0;
    int starty = 0;
    int maxPixels = 0;
    bool transparentBlack = false;
    int transparentBlackLevel = 0;
};

struct Image {
    std::vector<uint8_t> bytes;
};

Image MakeImage(const Geometry& g, std::mt19937& rng) {
    Image img;
    // Slack past the end: the per-index kernel may read the alpha byte of the
    // last 3-channel pixel.
    img.bytes.resize((size_t)g.iw * g.ih * g.ch + 8);
    for (auto& b : img.bytes) {
        uint32_t r = rng();
        // A quarter of the bytes near 0 so the transparent-black threshold is crossed both ways.
        b = (r & 3) == 0 ? (uint8_t)((r >> 8) & 3) : (uint8_t)(r >> 8);
    }
    return img;
}

ispc::VideoData MakeData(const Geometry& g, Image& img) {
    ispc::VideoData d{};
    d.width = (uint16_t)g.iw;
    d.height = (uint16_t)g.ih;
    d.buffer_width = (uint16_t)g.bw;
    d.buffer_height = (uint16_t)g.bh;
    d.yoffset = (int16_t)g.yoffset;
    d.xoffset = (int16_t)g.xoffset;
    d.ytail = 0;
    d.xtail = 0;
    d.transparentBlack = g.transparentBlack;
    d.transparentBlackLevel = (int16_t)g.transparentBlackLevel;
    d.image_width = (int16_t)g.iw;
    d.image_height = (int16_t)g.ih;
    d.startx = g.startx;
    d.starty = g.starty;
    d.sampleSpacing = 0;
    d.ch = (int8_t)g.ch;
    d.image = img.bytes.data();
    d.bufferData = nullptr;
    return d;
}

// The real allocation (maxPixels, which a variable sub-buffer can make smaller
// than bw * bh) plus guard bands on both sides. The front band is big enough
// for every destination the per-index kernel can compute below 0, the back
// band for every one it can compute up to bw * bh.
struct Dest {
    int front = 0;
    int size = 0;
    int back = 64;
    std::vector<uint8_t> bytes;

    ispc::uint8_t4* Pixels() { return reinterpret_cast<ispc::uint8_t4*>(bytes.data()) + front; }
    const uint8_t* Main() const { return bytes.data() + (size_t)front * 4; }
    size_t MainBytes() const { return (size_t)size * 4; }
};

Dest MakeDest(const Geometry& g, uint32_t seed) {
    Dest d;
    d.front = std::abs(g.starty) * g.bw + std::abs(g.startx) + g.bw + 64;
    d.size = g.maxPixels;
    d.back = g.bw * g.bh - g.maxPixels + 64;
    d.bytes.resize((size_t)(d.front + d.size + d.back) * 4);
    std::mt19937 rng(seed);
    for (auto& b : d.bytes) {
        b = (uint8_t)rng();
    }
    return d;
}

bool SameGuards(const Dest& a, const Dest& b) {
    size_t frontBytes = (size_t)a.front * 4;
    size_t backStart = frontBytes + a.MainBytes();
    return std::memcmp(a.bytes.data(), b.bytes.data(), frontBytes) == 0 &&
           std::memcmp(a.bytes.data() + backStart, b.bytes.data() + backStart, a.bytes.size() - backStart) == 0;
}

bool SameMain(const Dest& a, const Dest& b) {
    return std::memcmp(a.Main(), b.Main(), a.MainBytes()) == 0;
}

// The draw before row spans: 4096-index blocks over [0, maxPixels).
void RunPerIndex(const Geometry& g, ispc::VideoData& data, Dest& out) {
    constexpr int block = 4096;
    for (int start = 0; start < g.maxPixels; start += block) {
        ispc::VideoEffectProcess(data, start, std::min(start + block, g.maxPixels), out.Pixels());
    }
}

void RunRows(const Geometry& g, ispc::VideoData& data, Dest& out, int rowsPerBlock) {
    if (g.bw <= 0 || g.maxPixels <= 0) {
        return;
    }
    int rows = (g.maxPixels + g.bw - 1) / g.bw;
    for (int y0 = 0; y0 < rows; y0 += rowsPerBlock) {
        ispc::VideoEffectProcessRows(data, y0, std::min(rows, y0 + rowsPerBlock), g.maxPixels, out.Pixels());
    }
}

// Exact integer reference. Destinations outside [0, maxPixels) are skipped. Only for a
// non-negative transparentBlackLevel, where no operand conversion can change the test.
void RunReference(const Geometry& g, const Image& img, Dest& out) {
    uint8_t* dst = out.bytes.data() + (size_t)out.front * 4;
    for (int i = 0; i < g.maxPixels; ++i) {
        int y = i / g.bw;
        int x = i % g.bw;
        if (y >= g.bh) {
            continue;
        }
        int row = g.ih - 1 - y - g.yoffset;
        int col = g.xoffset + x;
        if (row < 0 || row >= g.ih || col < 0 || col >= g.iw) {
            continue;
        }
        int d = (y + g.starty) * g.bw + g.startx + x;
        if (d < 0 || d >= g.maxPixels) {
            continue;
        }
        const uint8_t* p = img.bytes.data() + ((size_t)row * g.iw + col) * g.ch;
        uint8_t c[4] = { p[0], p[1], p[2], (uint8_t)(g.ch == 3 ? 255 : p[3]) };
        if (g.transparentBlack && (int)c[0] + c[1] + c[2] <= g.transparentBlackLevel) {
            continue;
        }
        std::memcpy(dst + (size_t)d * 4, c, 4);
    }
}

// Whether the per-index kernel draws a pixel whose destination is below 0
// (before the buffer) or, at maxPixels and past, beyond the allocation.
bool HasDestination(const Geometry& g, bool negative) {
    for (int i = 0; i < g.maxPixels; ++i) {
        int y = i / g.bw;
        int x = i % g.bw;
        int row = g.ih - 1 - y - g.yoffset;
        int col = g.xoffset + x;
        if (y < g.bh && row >= 0 && row < g.ih && col >= 0 && col < g.iw) {
            int d = (y + g.starty) * g.bw + g.startx + x;
            if (negative ? d < 0 : (d >= g.maxPixels && d < g.bw * g.bh)) {
                return true;
            }
        }
    }
    return false;
}

bool HasNegativeDestination(const Geometry& g) {
    return HasDestination(g, true);
}

bool HasDestinationPastAllocation(const Geometry& g) {
    return HasDestination(g, false);
}

int Pick(std::mt19937& rng, int lo, int hi) {
    return std::uniform_int_distribution<int>(lo, hi)(rng);
}

Geometry RandomGeometry(std::mt19937& rng, bool large) {
    Geometry g;
    g.bw = large ? Pick(rng, 100, 300) : Pick(rng, 1, 40);
    g.bh = large ? Pick(rng, 50, 200) : Pick(rng, 1, 40);
    switch (Pick(rng, 0, 2)) {
    case 0: // smaller than the buffer
        g.iw = Pick(rng, 1, g.bw);
        g.ih = Pick(rng, 1, g.bh);
        break;
    case 1: // the same size
        g.iw = g.bw;
        g.ih = g.bh;
        break;
    default: // larger than the buffer
        g.iw = g.bw + Pick(rng, 1, 30);
        g.ih = g.bh + Pick(rng, 1, 30);
        break;
    }
    g.ch = Pick(rng, 0, 3) == 0 ? 3 : 4;
    switch (Pick(rng, 0, 3)) {
    case 0: // centred and uncropped, like VideoEffect
        g.xoffset = 0;
        g.yoffset = 0;
        g.startx = (g.bw - g.iw) / 2;
        g.starty = (g.bh - g.ih) / 2;
        break;
    case 1: { // cropped like VideoEffect: offsets from the crop, centred on the crop span
        int left = Pick(rng, 0, 40), right = Pick(rng, 60, 100);
        int bottom = Pick(rng, 0, 40), top = Pick(rng, 60, 100);
        g.xoffset = left * g.iw / 100;
        g.yoffset = bottom * g.ih / 100;
        g.startx = (g.bw - g.iw * (right - left) / 100) / 2;
        g.starty = (g.bh - g.ih * (top - bottom) / 100) / 2;
        break;
    }
    default: // anything, including negative offsets and partial overlap on every side
        g.xoffset = Pick(rng, -4, g.iw + 2);
        g.yoffset = Pick(rng, -4, g.ih + 2);
        g.startx = Pick(rng, -g.bw - 2, g.bw + 2);
        g.starty = Pick(rng, -g.bh - 2, g.bh + 2);
        break;
    }
    // Variable sub-buffers can have fewer pixels than BufferWi * BufferHt.
    g.maxPixels = Pick(rng, 0, 2) == 0 ? Pick(rng, 0, g.bw * g.bh) : g.bw * g.bh;
    g.transparentBlack = Pick(rng, 0, 1) == 1;
    static const int levels[] = { -1, 0, 1, 3, 100, 300, 764, 765 };
    g.transparentBlackLevel = levels[Pick(rng, 0, 7)];
    return g;
}

void CheckGeometry(const Geometry& g, std::mt19937& rng, int rowsPerBlock) {
    Image img = MakeImage(g, rng);
    ispc::VideoData data = MakeData(g, img);
    uint32_t seed = rng();

    Dest perIndex = MakeDest(g, seed);
    Dest rows = MakeDest(g, seed);
    const Dest untouched = MakeDest(g, seed);
    RunPerIndex(g, data, perIndex);
    RunRows(g, data, rows, rowsPerBlock);

    INFO("bw=" << g.bw << " bh=" << g.bh << " iw=" << g.iw << " ih=" << g.ih << " ch=" << g.ch
               << " xoffset=" << g.xoffset << " yoffset=" << g.yoffset << " startx=" << g.startx
               << " starty=" << g.starty << " maxPixels=" << g.maxPixels << " tb=" << g.transparentBlack
               << " level=" << g.transparentBlackLevel << " rowsPerBlock=" << rowsPerBlock);
    REQUIRE(SameMain(perIndex, rows));
    REQUIRE(SameGuards(rows, untouched));
    if (!HasNegativeDestination(g) && !HasDestinationPastAllocation(g)) {
        REQUIRE(SameGuards(perIndex, untouched));
    }
    if (g.transparentBlackLevel >= 0) {
        Dest ref = MakeDest(g, seed);
        RunReference(g, img, ref);
        REQUIRE(SameMain(ref, rows));
    }
}

} // namespace

TEST_CASE("Video row kernel matches the per-index kernel on random geometry", "[video][ispc]") {
    std::mt19937 rng(0x5EED1234u);
    for (int i = 0; i < 4000; ++i) {
        Geometry g = RandomGeometry(rng, false);
        static const int blockRows[] = { 1, 2, 3, 7, 1 << 20 };
        CheckGeometry(g, rng, blockRows[i % 5]);
    }
    for (int i = 0; i < 60; ++i) {
        Geometry g = RandomGeometry(rng, true);
        CheckGeometry(g, rng, std::max(1, 16384 / g.bw));
    }
}

TEST_CASE("Video row kernel matches on odd widths and 1-pixel edges", "[video][ispc]") {
    std::mt19937 rng(77);
    for (int ch : { 3, 4 }) {
        for (bool tb : { false, true }) {
            for (int bw : { 1, 2, 3, 5, 17, 33 }) {
                for (int iw : { 1, 3, bw, bw + 1, bw * 2 + 1 }) {
                    Geometry g;
                    g.bw = bw;
                    g.bh = 7;
                    g.iw = iw;
                    g.ih = 9;
                    g.ch = ch;
                    g.transparentBlack = tb;
                    g.transparentBlackLevel = 3;
                    g.startx = (g.bw - g.iw) / 2;
                    g.starty = (g.bh - g.ih) / 2;
                    g.maxPixels = g.bw * g.bh;
                    CheckGeometry(g, rng, 1);
                    g.maxPixels = g.bw * g.bh - 1;
                    CheckGeometry(g, rng, 2);
                }
            }
        }
    }
}

TEST_CASE("Video row kernel draws the image flipped vertically", "[video][ispc]") {
    Geometry g;
    g.bw = g.iw = 5;
    g.bh = g.ih = 3;
    g.ch = 4;
    g.maxPixels = g.bw * g.bh;
    Image img;
    img.bytes.resize((size_t)g.iw * g.ih * 4 + 8);
    for (int r = 0; r < g.ih; ++r) {
        for (int c = 0; c < g.iw; ++c) {
            uint8_t* p = img.bytes.data() + ((size_t)r * g.iw + c) * 4;
            p[0] = (uint8_t)(10 * r + c);
            p[1] = (uint8_t)(100 + r);
            p[2] = (uint8_t)(200 + c);
            p[3] = (uint8_t)(50 + r * g.iw + c);
        }
    }
    ispc::VideoData data = MakeData(g, img);
    Dest out = MakeDest(g, 1);
    RunRows(g, data, out, 1);
    for (int y = 0; y < g.bh; ++y) {
        for (int x = 0; x < g.bw; ++x) {
            const uint8_t* p = out.Main() + ((size_t)y * g.bw + x) * 4;
            int r = g.ih - 1 - y;
            CHECK(p[0] == 10 * r + x);
            CHECK(p[1] == 100 + r);
            CHECK(p[2] == 200 + x);
            CHECK(p[3] == 50 + r * g.iw + x);
        }
    }
}

TEST_CASE("Video row kernel never writes before the buffer", "[video][ispc]") {
    // An image bigger than the buffer (a native-size decode) centres to a
    // negative start. The per-index kernel wrote those pixels before the buffer.
    std::mt19937 rng(3);
    Geometry g;
    g.bw = 10;
    g.bh = 6;
    g.iw = 30;
    g.ih = 20;
    g.ch = 4;
    g.startx = (g.bw - g.iw) / 2;
    g.starty = (g.bh - g.ih) / 2;
    g.maxPixels = g.bw * g.bh;
    REQUIRE(HasNegativeDestination(g));

    Image img = MakeImage(g, rng);
    ispc::VideoData data = MakeData(g, img);
    REQUIRE(ispc::VideoEffectRowsUseIntPath(data, g.maxPixels));
    Dest perIndex = MakeDest(g, 9);
    Dest rows = MakeDest(g, 9);
    const Dest untouched = MakeDest(g, 9);
    RunPerIndex(g, data, perIndex);
    RunRows(g, data, rows, 2);
    CHECK_FALSE(SameGuards(perIndex, untouched));
    CHECK(SameGuards(rows, untouched));
    CHECK(SameMain(perIndex, rows));
}

TEST_CASE("Video row kernel's per-index fallback never writes before the buffer", "[video][ispc]") {
    // A native 4K-wide RGB frame is past the 2^24-byte RGB limit, so the rows
    // fall back to the per-index maths; centred on a small buffer it starts
    // at a negative destination.
    std::mt19937 rng(19);
    Geometry g;
    g.bw = 64;
    g.bh = 64;
    g.iw = 3841;
    g.ih = 2160;
    g.ch = 3;
    g.startx = (g.bw - g.iw) / 2;
    g.starty = (g.bh - g.ih) / 2;
    g.maxPixels = g.bw * g.bh;
    REQUIRE(HasNegativeDestination(g));

    Image img = MakeImage(g, rng);
    ispc::VideoData data = MakeData(g, img);
    REQUIRE_FALSE(ispc::VideoEffectRowsUseIntPath(data, g.maxPixels));
    Dest perIndex = MakeDest(g, 10);
    Dest rows = MakeDest(g, 10);
    const Dest untouched = MakeDest(g, 10);
    RunPerIndex(g, data, perIndex);
    RunRows(g, data, rows, 16);
    CHECK_FALSE(SameGuards(perIndex, untouched));
    CHECK(SameGuards(rows, untouched));
    CHECK(SameMain(perIndex, rows));
}

// A variable sub-buffer with fewer pixels than bw * bh and an image centred
// lower down: the old kernel bounded destinations by bw * bh, not by the
// allocation, and wrote past its end.
void CheckShortSubBuffer(Geometry g, uint32_t seed, bool intPath) {
    std::mt19937 rng(seed);
    REQUIRE(HasDestinationPastAllocation(g));
    Image img = MakeImage(g, rng);
    ispc::VideoData data = MakeData(g, img);
    REQUIRE(ispc::VideoEffectRowsUseIntPath(data, g.maxPixels) == intPath);
    Dest perIndex = MakeDest(g, seed);
    Dest rows = MakeDest(g, seed);
    const Dest untouched = MakeDest(g, seed);
    RunPerIndex(g, data, perIndex);
    RunRows(g, data, rows, 16);
    CHECK_FALSE(SameGuards(perIndex, untouched));
    CHECK(SameGuards(rows, untouched));
    CHECK(SameMain(perIndex, rows));
}

TEST_CASE("Video row kernel never writes past a short sub-buffer's allocation", "[video][ispc]") {
    Geometry g;
    g.bw = 40;
    g.bh = 30;
    g.iw = 40;
    g.ih = 20;
    g.ch = 4;
    g.startx = 0;
    g.starty = 10;
    g.maxPixels = g.bw * g.bh - 75;
    CheckShortSubBuffer(g, 25, true);

    // The same on the per-index fallback: an RGB frame past 2^24 bytes.
    g.bw = 64;
    g.bh = 64;
    g.iw = 3841;
    g.ih = 2160;
    g.ch = 3;
    g.starty = 10;
    g.maxPixels = g.bw * g.bh - 100;
    CheckShortSubBuffer(g, 27, false);
}

TEST_CASE("Video row kernel bounds the whole destination sum for the int path", "[video][ispc]") {
    // The per-index kernel adds x + startx and (y + starty) * bw in float. The
    // int path is only taken while the sum of their magnitudes stays within
    // 2^24, so no partial sum can round, in any order of addition.
    std::mt19937 rng(23);
    Geometry g;
    g.bw = 4096;
    g.bh = 1;
    g.iw = 8;
    g.ih = 8;
    g.ch = 4;
    g.maxPixels = g.bw * g.bh;
    Image img = MakeImage(g, rng);

    // (|starty| + bh) * bw is 2^24 - 4096 and |startx| + bw is 4096: exactly 2^24.
    g.starty = -4094;
    g.startx = 0;
    CHECK(ispc::VideoEffectRowsUseIntPath(MakeData(g, img), g.maxPixels));
    // One more pixel of startx puts the sum past 2^24, though each part is within it.
    g.startx = -1;
    CHECK_FALSE(ispc::VideoEffectRowsUseIntPath(MakeData(g, img), g.maxPixels));
    g.startx = 1;
    CHECK_FALSE(ispc::VideoEffectRowsUseIntPath(MakeData(g, img), g.maxPixels));
}

TEST_CASE("Video row kernel keeps the per-index float maths for images over 2^24 pixels", "[video][ispc]") {
    // 7681 x 2300 is over 2^24 pixels, so a source offset in the top rows is
    // past 2^26, where float cannot hold every multiple of 4. The rows must
    // fall back to the per-index maths and draw what it draws, rounding included.
    std::mt19937 rng(11);
    Geometry g;
    g.bw = 64;
    g.bh = 64;
    g.iw = 7681;
    g.ih = 2300;
    g.ch = 4;
    g.xoffset = 1;
    g.maxPixels = g.bw * g.bh;

    Image img = MakeImage(g, rng);
    ispc::VideoData data = MakeData(g, img);
    REQUIRE_FALSE(ispc::VideoEffectRowsUseIntPath(data, g.maxPixels));
    Dest perIndex = MakeDest(g, 5);
    Dest rows = MakeDest(g, 5);
    RunPerIndex(g, data, perIndex);
    RunRows(g, data, rows, 16);
    CHECK(SameMain(perIndex, rows));
}

TEST_CASE("Video row kernel takes the int path for a 4K RGBA frame and matches", "[video][ispc]") {
    // 4-byte source offsets stay exact in float up to 2^26, so a native 4K RGBA
    // frame (row offsets past 2^25) must draw the same pixels as both kernels.
    std::mt19937 rng(13);
    Geometry g;
    g.bw = 64;
    g.bh = 64;
    g.iw = 3840;
    g.ih = 2160;
    g.ch = 4;
    g.xoffset = 1;
    g.maxPixels = g.bw * g.bh;

    Image img = MakeImage(g, rng);
    ispc::VideoData data = MakeData(g, img);
    REQUIRE(ispc::VideoEffectRowsUseIntPath(data, g.maxPixels));
    Dest perIndex = MakeDest(g, 6);
    Dest rows = MakeDest(g, 6);
    Dest exact = MakeDest(g, 6);
    RunPerIndex(g, data, perIndex);
    RunRows(g, data, rows, 16);
    RunReference(g, img, exact);
    CHECK(SameMain(perIndex, exact));
    CHECK(SameMain(perIndex, rows));
}

TEST_CASE("Video row kernel keeps the per-index float maths for RGB rows past 2^24 bytes", "[video][ispc]") {
    // 3-byte pixels with an odd row stride give odd source offsets, which float
    // cannot hold past 2^24, so the RGB limit is 2^24 bytes, not 2^26: this
    // frame is under 2^26 bytes but must still fall back.
    std::mt19937 rng(17);
    Geometry g;
    g.bw = 64;
    g.bh = 64;
    g.iw = 3841;
    g.ih = 2160;
    g.ch = 3;
    g.maxPixels = g.bw * g.bh;

    Image img = MakeImage(g, rng);
    ispc::VideoData data = MakeData(g, img);
    REQUIRE_FALSE(ispc::VideoEffectRowsUseIntPath(data, g.maxPixels));
    Dest perIndex = MakeDest(g, 8);
    Dest rows = MakeDest(g, 8);
    RunPerIndex(g, data, perIndex);
    RunRows(g, data, rows, 16);
    CHECK(SameMain(perIndex, rows));
}

TEST_CASE("Video row kernel ignores empty and invalid input", "[video][ispc]") {
    std::mt19937 rng(21);
    Geometry g;
    g.bw = 8;
    g.bh = 8;
    g.iw = 8;
    g.ih = 8;
    g.ch = 4;
    g.maxPixels = 64;
    Image img = MakeImage(g, rng);
    const Dest untouched = MakeDest(g, 2);

    auto drawsNothing = [&](ispc::VideoData data, int yStart, int yEnd, int maxPixels) {
        Dest out = MakeDest(g, 2);
        ispc::VideoEffectProcessRows(data, yStart, yEnd, maxPixels, out.Pixels());
        return SameMain(out, untouched) && SameGuards(out, untouched);
    };
    ispc::VideoData data = MakeData(g, img);
    CHECK(drawsNothing(data, 0, 8, 0));
    CHECK(drawsNothing(data, 3, 3, 64));
    CHECK(drawsNothing(data, 5, 2, 64));
    CHECK(drawsNothing(data, -1, 8, 64));
    ispc::VideoData bad = data;
    bad.ch = 2;
    CHECK(drawsNothing(bad, 0, 8, 64));
    bad = data;
    bad.image_width = 0;
    CHECK(drawsNothing(bad, 0, 8, 64));
    bad = data;
    bad.buffer_height = 0;
    CHECK(drawsNothing(bad, 0, 8, 64));
}
