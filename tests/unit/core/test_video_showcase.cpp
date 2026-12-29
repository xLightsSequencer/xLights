#include <catch2/catch_test_macros.hpp>

#include "media/VideoShowcase.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <numeric>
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

double ToLinear(uint8_t v) {
    const double c = v / 255.0;
    return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

// How far the glow of a centred square light reaches, as a fraction of the
// frame height: the root-mean-square distance of the added light. The light
// is the same fraction of the frame at every size.
double GlowSpread(int height, float glowSizePct) {
    const int w = height;
    const int h = height;
    auto frame = std::vector<uint8_t>((size_t)w * h * 3, 0);
    const int side = std::max(2, h / 90);
    const int x0 = (w - side) / 2;
    const int y0 = (h - side) / 2;
    auto inLight = [&](int x, int y) { return x >= x0 && x < x0 + side && y >= y0 && y < y0 + side; };
    for (int y = y0; y < y0 + side; ++y) {
        for (int x = x0; x < x0 + side; ++x) {
            std::fill_n(&frame[((size_t)y * w + x) * 3], 3, (uint8_t)255);
        }
    }
    VideoShowcaseSettings s = Neutral();
    s.glowStrength = 0.5f;
    s.glowSize = glowSizePct;
    s.glowThreshold = 0.2f;
    VideoShowcase showcase;
    showcase.SetSettings(s);
    showcase.Process(frame.data(), w, h);

    const double cx = w / 2.0;
    const double cy = h / 2.0;
    double sum = 0;
    double moment = 0;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (inLight(x, y)) {
                continue;
            }
            const double g = ToLinear(frame[((size_t)y * w + x) * 3]);
            const double dx = x + 0.5 - cx;
            const double dy = y + 0.5 - cy;
            sum += g;
            moment += g * (dx * dx + dy * dy);
        }
    }
    return sum > 0 ? std::sqrt(moment / sum) / h : 0.0;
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

TEST_CASE("VideoShowcase glow weights cover the same octaves at every size", "[video][showcase]") {
    for (int height : { 64, 360, 720, 1080, 2160, 4320 }) {
        for (float size : { 0.2f, 1.0f, 1.5f, 1.8f, 2.5f, 6.0f }) {
            CAPTURE(height, size);
            const auto w = VideoShowcase::GlowWeights(size, height);
            REQUIRE(!w.empty());
            CHECK(w.size() <= 10);
            CHECK(std::abs(std::accumulate(w.begin(), w.end(), 0.0f) - VideoShowcase::GLOW_OCTAVES) < 1e-4f);
            for (float v : w) {
                CHECK(v >= 0.0f);
            }
        }
    }
    // Twice the height is the same glow one level further down the pyramid.
    const auto hd = VideoShowcase::GlowWeights(1.8f, 1080);
    const auto uhd = VideoShowcase::GlowWeights(1.8f, 2160);
    REQUIRE(uhd.size() == hd.size() + 1);
    for (size_t i = 1; i < hd.size(); ++i) {
        CHECK(std::abs(uhd[i + 1] - hd[i]) < 1e-4f);
    }
}

TEST_CASE("VideoShowcase glow size changes smoothly", "[video][showcase]") {
    // A 1% change in size moves the glow by log2(1.01) = 0.014 octaves, so no
    // weight may move by more than that: no jumps.
    for (float size = 0.5f; size < 6.0f; size += 0.1f) {
        CAPTURE(size);
        auto a = VideoShowcase::GlowWeights(size, 1080);
        auto b = VideoShowcase::GlowWeights(size * 1.01f, 1080);
        a.resize(10, 0.0f);
        b.resize(10, 0.0f);
        for (size_t i = 0; i < a.size(); ++i) {
            CHECK(std::abs(a[i] - b[i]) < 0.02f);
        }
    }
    CHECK(GlowSpread(1080, 1.8f) > GlowSpread(1080, 1.5f) * 1.08);
}

TEST_CASE("VideoShowcase glow keeps its size relative to the frame", "[video][showcase]") {
    for (float size : { 1.0f, 1.8f, 3.0f }) {
        CAPTURE(size);
        const double hd = GlowSpread(1080, size);
        REQUIRE(hd > 0.0);
        for (int height : { 720, 2160 }) {
            CAPTURE(height);
            CHECK(std::abs(GlowSpread(height, size) / hd - 1.0) < 0.10);
        }
    }
}

TEST_CASE("Showcase: the look an automation request asks for", "[media][showcase]") {
    std::string error;
    auto none = ReadVideoShowcaseLook({}, error);
    REQUIRE(none);
    CHECK_FALSE(none->enabled);
    CHECK(none->IsNeutral());
    none = ReadVideoShowcaseLook({ { "look", "none" }, { "exposure", "null" } }, error);
    REQUIRE(none);
    CHECK_FALSE(none->enabled);

    for (const auto& p : VideoShowcasePresets()) {
        CAPTURE(p.name);
        const auto look = ReadVideoShowcaseLook({ { "look", p.name } }, error);
        REQUIRE(look);
        CHECK(look->enabled);
        CHECK(look->glowStrength == p.look.glowStrength);
        CHECK(look->glowSize == p.look.glowSize);
        CHECK(look->softHighlights == p.look.softHighlights);
    }

    auto look = ReadVideoShowcaseLook({ { "look", "vivid" }, { "glowSize", "4.5" }, { "softHighlights", "false" } }, error);
    REQUIRE(look);
    CHECK(look->glowSize == 4.5f);
    CHECK_FALSE(look->softHighlights);
    CHECK(look->glowStrength == VideoShowcasePresets().back().look.glowStrength);

    // A setting alone changes only that.
    look = ReadVideoShowcaseLook({ { "exposure", "-0.5" } }, error);
    REQUIRE(look);
    CHECK(look->enabled);
    CHECK(look->exposure == -0.5f);
    CHECK(look->glowStrength == 0.0f);
    CHECK(look->saturation == 1.0f);

    CHECK_FALSE(ReadVideoShowcaseLook({ { "look", "bright" } }, error));
    CHECK(error == "'look' must be none, subtle, showcase, vivid, not \"bright\".");
    CHECK_FALSE(ReadVideoShowcaseLook({ { "glowStrength", "3.5" } }, error));
    CHECK(error == "'glowStrength' must be a number from 0 to 3, not \"3.5\".");
    CHECK_FALSE(ReadVideoShowcaseLook({ { "softHighlights", "maybe" } }, error));
    CHECK_FALSE(error.empty());
}
