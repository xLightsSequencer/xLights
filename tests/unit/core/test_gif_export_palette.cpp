#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "render/ModelGifExporter.h"

#include "support/TempDir.h"

namespace {

std::string ReadAll(const std::string& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// Leaves a byte pattern on the stack where the encoder's next frame will sit.
[[gnu::noinline]] void DirtyStack(uint8_t v) {
    volatile uint8_t buf[16384];
    for (auto& b : buf) {
        b = v;
    }
}

} // namespace

// A frame with fewer colors than the 256 palette slots must not write whatever
// was left on the stack into the unused slots.
TEST_CASE("GIF export bytes don't depend on leftover stack contents", "[export][gif]") {
    const int w = 4, h = 5, frames = 4;
    std::vector<std::vector<uint8_t>> rgba(frames, std::vector<uint8_t>((size_t)w * h * 4));
    for (int fr = 0; fr < frames; ++fr) {
        for (size_t i = 0; i < rgba[fr].size(); ++i) {
            rgba[fr][i] = (i % 4 == 3) ? 255 : (uint8_t)((fr * 31 + i * 7 + 40) & 0xFF);
        }
    }

    TempDir d;
    std::vector<std::string> out;
    for (uint8_t noise : { (uint8_t)0x00, (uint8_t)0xAB, (uint8_t)0x5C }) {
        const std::string file = d.File("noise" + std::to_string(noise) + ".gif");
        REQUIRE(ModelGifExporter::WriteRgbaGif(file, w, h, frames, 5, [&](int fr) {
            DirtyStack(noise);
            return rgba[fr].data();
        }));
        out.push_back(ReadAll(file));
        REQUIRE_FALSE(out.back().empty());
    }
    // Parenthesized so a mismatch reports false, not both GIFs as raw bytes.
    CHECK((out[1] == out[0]));
    CHECK((out[2] == out[0]));
}
