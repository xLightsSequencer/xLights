#include <catch2/catch_test_macros.hpp>

#include "media/VideoShowcase.h"

#include <cstdint>
#include <cstdlib>
#include <vector>

namespace {
std::vector<uint8_t> Solid(int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    std::vector<uint8_t> px((size_t)w * h * 3);
    for (size_t i = 0; i < px.size(); i += 3) {
        px[i] = r;
        px[i + 1] = g;
        px[i + 2] = b;
    }
    return px;
}

const uint8_t* At(const std::vector<uint8_t>& px, int w, int x, int y) {
    return &px[((size_t)y * w + x) * 3];
}

VideoShowcaseSettings Neutral() {
    VideoShowcaseSettings s;
    s.enabled = true;
    s.exposure = 0.0f;
    s.glowStrength = 0.0f;
    s.saturation = 1.0f;
    s.vibrance = 0.0f;
    s.softHighlights = false;
    return s;
}
}

TEST_CASE("VideoShowcase leaves the frame alone when off or neutral", "[video][showcase]") {
    std::vector<uint8_t> frame((size_t)17 * 9 * 3);
    for (size_t i = 0; i < frame.size(); ++i) {
        frame[i] = (uint8_t)(i * 37);
    }
    const auto original = frame;

    VideoShowcase showcase;
    VideoShowcaseSettings off; // enabled = false, default look
    showcase.SetSettings(off);
    showcase.Process(frame.data(), 17, 9);
    CHECK(frame == original);

    REQUIRE(Neutral().IsNeutral());
    showcase.SetSettings(Neutral());
    showcase.Process(frame.data(), 17, 9);
    CHECK(frame == original);
}

TEST_CASE("VideoShowcase round-trips greys through linear light", "[video][showcase]") {
    // Vibrance only touches saturated colour, so greys must come back exactly;
    // this also proves the sRGB <-> linear tables lose nothing.
    std::vector<uint8_t> ramp(256 * 3);
    for (int v = 0; v < 256; ++v) {
        ramp[v * 3] = ramp[v * 3 + 1] = ramp[v * 3 + 2] = (uint8_t)v;
    }
    const auto original = ramp;
    VideoShowcaseSettings s = Neutral();
    s.vibrance = 0.5f;
    VideoShowcase showcase;
    showcase.SetSettings(s);
    showcase.Process(ramp.data(), 256, 1);
    CHECK(ramp == original);
}

TEST_CASE("VideoShowcase glow spreads a light's own colour around it", "[video][showcase]") {
    const int w = 64, h = 64;
    auto frame = Solid(w, h, 0, 0, 0);
    // a 2x2 pure red light in the middle
    for (int y = 31; y <= 32; ++y) {
        for (int x = 31; x <= 32; ++x) {
            frame[((size_t)y * w + x) * 3] = 255;
        }
    }
    VideoShowcaseSettings s = Neutral();
    s.glowStrength = 2.0f;
    s.glowSize = 10.0f;
    s.glowThreshold = 0.2f;
    VideoShowcase showcase;
    showcase.SetSettings(s);
    showcase.Process(frame.data(), w, h);

    const uint8_t* near = At(frame, w, 35, 31);
    CHECK(near[0] > 0);    // light reached a pixel that was black
    CHECK(near[1] == 0);   // and it is red light, not grey
    CHECK(near[2] == 0);
    const uint8_t* far = At(frame, w, 0, 0);
    CHECK((int)far[0] < (int)near[0]); // falls off with distance
    CHECK(At(frame, w, 31, 31)[0] == 255);
}

TEST_CASE("VideoShowcase glow ignores light below the threshold", "[video][showcase]") {
    auto frame = Solid(32, 32, 40, 40, 40); // ~2% linear, far below 0.5
    const auto original = frame;
    VideoShowcaseSettings s = Neutral();
    s.glowStrength = 3.0f;
    s.glowThreshold = 0.5f;
    VideoShowcase showcase;
    showcase.SetSettings(s);
    showcase.Process(frame.data(), 32, 32);
    CHECK(frame == original);
}

TEST_CASE("VideoShowcase saturation 0 gives grey", "[video][showcase]") {
    auto frame = Solid(4, 4, 200, 30, 90);
    VideoShowcaseSettings s = Neutral();
    s.saturation = 0.0f;
    VideoShowcase showcase;
    showcase.SetSettings(s);
    showcase.Process(frame.data(), 4, 4);
    const uint8_t* p = At(frame, 4, 1, 1);
    CHECK(std::abs((int)p[0] - (int)p[1]) <= 1);
    CHECK(std::abs((int)p[1] - (int)p[2]) <= 1);
}

TEST_CASE("VideoShowcase soft highlights roll off but keep order", "[video][showcase]") {
    std::vector<uint8_t> ramp(256 * 3);
    for (int v = 0; v < 256; ++v) {
        ramp[v * 3] = (uint8_t)v; // red ramp
    }
    VideoShowcaseSettings s = Neutral();
    s.softHighlights = true;
    VideoShowcase showcase;
    showcase.SetSettings(s);
    showcase.Process(ramp.data(), 256, 1);
    CHECK(ramp[255 * 3] < 255);
    CHECK(ramp[255 * 3] > 230);
    CHECK(ramp[100 * 3] == 100); // below the knee is untouched
    for (int v = 1; v < 256; ++v) {
        CHECK(ramp[v * 3] >= ramp[(v - 1) * 3]);
    }
}

TEST_CASE("VideoShowcase glow levels follow the frame height", "[video][showcase]") {
    CHECK(VideoShowcase::GlowLevels(2.0f, 2160) == VideoShowcase::GlowLevels(2.0f, 1080) + 1);
    CHECK(VideoShowcase::GlowLevels(0.1f, 100) >= 1);
    CHECK(VideoShowcase::GlowLevels(100.0f, 100000) <= 10);
}
