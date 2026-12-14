#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <cstring>
#include <random>
#include <type_traits>
#include <vector>

#include "media/VideoPixelConvert.h"

// The references below are the loops the readers used before the shared
// kernels: WindowsHardwareVideoReader::BltFromSample's per-row conversion and
// FFmpegVideoReader's SnapNearBlack.
namespace {

constexpr uint8_t kGuard = 0xA5;

void ReferenceBlt(const uint8_t* base, size_t pitch, uint8_t* dstBase, size_t linesize,
                  uint32_t w, uint32_t h, uint8_t pb, bool bgrOut) {
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* src = base + (size_t)y * pitch;
        uint8_t* dst = dstBase + (size_t)y * linesize;
        for (uint32_t x = 0; x < w; ++x) {
            uint8_t b = src[x * 4 + 0];
            uint8_t g = src[x * 4 + 1];
            uint8_t r = src[x * 4 + 2];
            if (r <= 4 && g <= 4 && b <= 4) {
                r = 0;
                g = 0;
                b = 0;
            }
            if (bgrOut) {
                dst[x * pb + 0] = b;
                dst[x * pb + 1] = g;
                dst[x * pb + 2] = r;
            } else {
                dst[x * pb + 0] = r;
                dst[x * pb + 1] = g;
                dst[x * pb + 2] = b;
            }
            if (pb == 4) {
                dst[x * pb + 3] = src[x * 4 + 3];
            }
        }
    }
}

void ReferenceSnap(uint8_t* base, int stride, int width, int height, int channels) {
    for (int y = 0; y < height; ++y) {
        uint8_t* row = base + (size_t)y * stride;
        for (int x = 0; x < width; ++x) {
            uint8_t* p = row + (size_t)x * channels;
            if (p[0] <= 4 && p[1] <= 4 && p[2] <= 4) {
                p[0] = 0;
                p[1] = 0;
                p[2] = 0;
            }
        }
    }
}

// Channel values around the threshold and at the top of the range, so a wrong
// comparison (< 4, <= 5, signed bytes, alpha taking part) changes the output.
std::vector<uint8_t> EdgeValues() {
    return { 0, 1, 2, 3, 4, 5, 6, 7, 8, 0x7F, 0x80, 0x84, 0x85, 0xFB, 0xFC, 0xFE, 0xFF };
}

std::vector<uint8_t> EdgePixels() {
    std::vector<uint8_t> px;
    for (uint8_t b : EdgeValues()) {
        for (uint8_t g : EdgeValues()) {
            for (uint8_t r : EdgeValues()) {
                for (uint8_t a : { 0, 3, 4, 5, 0x80, 0xFF }) {
                    px.push_back(b);
                    px.push_back(g);
                    px.push_back(r);
                    px.push_back(a);
                }
            }
        }
    }
    return px;
}

std::vector<uint8_t> RandomBytes(size_t n, uint32_t seed) {
    std::mt19937 rng(seed);
    std::vector<uint8_t> v(n);
    for (auto& b : v) {
        // Half of the bytes near black so snapped and unsnapped pixels mix.
        uint32_t x = rng();
        b = (x & 0x100) ? (uint8_t)(x % 7) : (uint8_t)x;
    }
    return v;
}

struct ImageCase {
    uint32_t w;
    uint32_t h;
    size_t srcPad;
    size_t dstPad;
};

void CheckConvertImage(const ImageCase& c, uint8_t pb, bool bgrOut, uint32_t seed) {
    const size_t srcPitch = (size_t)c.w * 4 + c.srcPad;
    const size_t dstPitch = (size_t)c.w * pb + c.dstPad;
    const std::vector<uint8_t> src = RandomBytes(srcPitch * c.h, seed);
    std::vector<uint8_t> expected(dstPitch * c.h, kGuard);
    std::vector<uint8_t> actual(dstPitch * c.h, kGuard);

    ReferenceBlt(src.data(), srcPitch, expected.data(), dstPitch, c.w, c.h, pb, bgrOut);
    VideoPixelConvert::ConvertBGRAImage(src.data(), (ptrdiff_t)srcPitch, actual.data(), (ptrdiff_t)dstPitch,
                                        c.w, c.h, pb, bgrOut);
    REQUIRE(actual == expected);
    // Row padding is never written.
    for (uint32_t y = 0; y < c.h; ++y) {
        for (size_t i = (size_t)c.w * pb; i < dstPitch; ++i) {
            REQUIRE(actual[y * dstPitch + i] == kGuard);
        }
    }
}

} // namespace

TEST_CASE("VideoPixelConvert: every near-black edge pixel matches the reference", "[video][pixelconvert]") {
    const std::vector<uint8_t> src = EdgePixels();
    const uint32_t w = (uint32_t)(src.size() / 4);
    for (uint8_t pb : { (uint8_t)3, (uint8_t)4 }) {
        for (bool bgrOut : { false, true }) {
            CAPTURE(pb, bgrOut);
            std::vector<uint8_t> expected((size_t)w * pb + 8, kGuard);
            std::vector<uint8_t> row((size_t)w * pb + 8, kGuard);
            std::vector<uint8_t> image((size_t)w * pb + 8, kGuard);
            ReferenceBlt(src.data(), src.size(), expected.data(), expected.size(), w, 1, pb, bgrOut);

            VideoPixelConvert::ConvertBGRARow(src.data(), row.data(), w, pb, bgrOut);
            REQUIRE(row == expected);

            VideoPixelConvert::ConvertBGRAImage(src.data(), (ptrdiff_t)src.size(), image.data(), (ptrdiff_t)image.size(),
                                                w, 1, pb, bgrOut);
            REQUIRE(image == expected);
        }
    }
}

TEST_CASE("VideoPixelConvert: the scalar tail alone matches the reference", "[video][pixelconvert]") {
    // ConvertBGRARow hands only the last w % 4 pixels to the scalar loop on SSE2
    // targets; run the scalar loop over a whole row so it is checked on its own.
    const std::vector<uint8_t> src = EdgePixels();
    const uint32_t w = (uint32_t)(src.size() / 4);
    auto check = [&](auto bgrTag, auto pbTag) {
        constexpr bool bgrOut = decltype(bgrTag)::value;
        constexpr int pb = decltype(pbTag)::value;
        CAPTURE(bgrOut, pb);
        std::vector<uint8_t> expected((size_t)w * pb, kGuard);
        std::vector<uint8_t> actual((size_t)w * pb, kGuard);
        ReferenceBlt(src.data(), src.size(), expected.data(), expected.size(), w, 1, (uint8_t)pb, bgrOut);
        VideoPixelConvert::detail::ConvertBGRARowScalar<bgrOut, pb>(src.data(), actual.data(), 0, w);
        REQUIRE(actual == expected);
    };
    check(std::true_type{}, std::integral_constant<int, 4>{});
    check(std::false_type{}, std::integral_constant<int, 4>{});
    check(std::true_type{}, std::integral_constant<int, 3>{});
    check(std::false_type{}, std::integral_constant<int, 3>{});
}

TEST_CASE("VideoPixelConvert: odd widths and padded pitches match the reference", "[video][pixelconvert]") {
    const ImageCase cases[] = {
        { 1, 1, 0, 0 },
        { 1, 5, 12, 3 },
        { 2, 3, 4, 1 },
        { 3, 7, 0, 5 },
        { 5, 4, 8, 0 },
        { 7, 9, 64, 7 },
        { 15, 3, 4, 2 },
        { 16, 2, 0, 0 },
        { 17, 11, 28, 9 },
        { 33, 6, 60, 13 },
        { 641, 13, 256, 11 },
    };
    uint32_t seed = 1;
    for (const auto& c : cases) {
        for (uint8_t pb : { (uint8_t)3, (uint8_t)4 }) {
            for (bool bgrOut : { false, true }) {
                CAPTURE(c.w, c.h, c.srcPad, c.dstPad, pb, bgrOut);
                CheckConvertImage(c, pb, bgrOut, seed++);
            }
        }
    }
}

TEST_CASE("VideoPixelConvert: frames large enough to split across the pool match the reference", "[video][pixelconvert]") {
    // Above the serial threshold (256K pixels), with a height that does not
    // divide into whole row blocks.
    const ImageCase cases[] = {
        { 700, 401, 0, 0 },
        { 1001, 300, 36, 3 },
    };
    uint32_t seed = 100;
    for (const auto& c : cases) {
        for (uint8_t pb : { (uint8_t)3, (uint8_t)4 }) {
            for (bool bgrOut : { false, true }) {
                CAPTURE(c.w, c.h, pb, bgrOut);
                CheckConvertImage(c, pb, bgrOut, seed++);
            }
        }
    }
}

TEST_CASE("VideoPixelConvert: in-place converts match the reference", "[video][pixelconvert]") {
    const std::vector<uint8_t> orig = RandomBytes(4 * 1027, 7);
    for (bool bgrOut : { false, true }) {
        CAPTURE(bgrOut);
        std::vector<uint8_t> expected(orig.size());
        ReferenceBlt(orig.data(), orig.size(), expected.data(), expected.size(), 1027, 1, 4, bgrOut);
        std::vector<uint8_t> buf = orig;
        VideoPixelConvert::ConvertBGRARow(buf.data(), buf.data(), 1027, 4, bgrOut);
        REQUIRE(buf == expected);
    }
}

TEST_CASE("VideoPixelConvert: SnapNearBlackImage matches FFmpeg's per-pixel snap", "[video][pixelconvert]") {
    struct SnapCase {
        int w;
        int h;
        int pad;
    };
    const SnapCase cases[] = {
        { 1, 1, 0 },
        { 3, 5, 1 },
        { 13, 7, 3 },
        { 64, 4, 0 },
        { 641, 9, 31 },
        { 700, 401, 0 },  // past the serial threshold
        { 1001, 300, 5 },
    };
    uint32_t seed = 500;
    for (const auto& c : cases) {
        for (int channels : { 3, 4 }) {
            CAPTURE(c.w, c.h, c.pad, channels);
            const int stride = c.w * channels + c.pad;
            std::vector<uint8_t> expected = RandomBytes((size_t)stride * c.h, seed++);
            std::vector<uint8_t> actual = expected;
            ReferenceSnap(expected.data(), stride, c.w, c.h, channels);
            VideoPixelConvert::SnapNearBlackImage(actual.data(), stride, (uint32_t)c.w, (uint32_t)c.h, channels);
            REQUIRE(actual == expected);
        }
    }

    for (int channels : { 3, 4 }) {
        CAPTURE(channels);
        const std::vector<uint8_t> bgra = EdgePixels();
        std::vector<uint8_t> px;
        for (size_t i = 0; i < bgra.size(); i += 4) {
            px.insert(px.end(), bgra.begin() + i, bgra.begin() + i + channels);
        }
        const int w = (int)(px.size() / channels);
        std::vector<uint8_t> expected = px;
        ReferenceSnap(expected.data(), (int)px.size(), w, 1, channels);
        VideoPixelConvert::SnapNearBlackImage(px.data(), (ptrdiff_t)px.size(), (uint32_t)w, 1, channels);
        REQUIRE(px == expected);
    }
}

TEST_CASE("VideoPixelConvert: zero-sized frames write nothing", "[video][pixelconvert]") {
    std::vector<uint8_t> src(64, 1);
    std::vector<uint8_t> dst(64, kGuard);
    VideoPixelConvert::ConvertBGRAImage(src.data(), 16, dst.data(), 16, 0, 4, 4, false);
    VideoPixelConvert::ConvertBGRAImage(src.data(), 16, dst.data(), 16, 4, 0, 4, false);
    VideoPixelConvert::SnapNearBlackImage(dst.data(), 16, 0, 4, 4);
    VideoPixelConvert::SnapNearBlackImage(dst.data(), 16, 4, 0, 3);
    REQUIRE(dst == std::vector<uint8_t>(64, kGuard));
}
