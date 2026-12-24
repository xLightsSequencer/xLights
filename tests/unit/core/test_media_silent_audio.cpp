#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "media/AudioManager.h"
#include "support/TempDir.h"
#include "utils/FloatChecks.h"

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kRate = 22050;
constexpr int kFrameMs = 50;

void Put16(std::string& s, uint16_t v) {
    s.push_back(char(v & 0xFF));
    s.push_back(char((v >> 8) & 0xFF));
}
void Put32(std::string& s, uint32_t v) {
    for (int i = 0; i < 4; i++) s.push_back(char((v >> (8 * i)) & 0xFF));
}

std::string MakeWav(const std::vector<int16_t>& samples) {
    std::string s;
    uint32_t dataBytes = uint32_t(samples.size() * 2);
    s += "RIFF";
    Put32(s, 36 + dataBytes);
    s += "WAVEfmt ";
    Put32(s, 16);
    Put16(s, 1);
    Put16(s, 1);
    Put32(s, uint32_t(kRate));
    Put32(s, uint32_t(kRate * 2));
    Put16(s, 2);
    Put16(s, 16);
    s += "data";
    Put32(s, dataBytes);
    for (int16_t v : samples) Put16(s, uint16_t(v));
    return s;
}

void CheckFramesFinite(AudioManager& am, int frames) {
    for (int f = 0; f < frames; f++) {
        const FrameData* pf = am.GetFrameData(f, "");
        REQUIRE(pf != nullptr);
        CHECK(xl::isfinite(pf->max));
        CHECK(xl::isfinite(pf->min));
        CHECK(xl::isfinite(pf->spread));
        for (float v : pf->vu) {
            REQUIRE(xl::isfinite(v));
        }
    }
}

} // namespace

TEST_CASE("Silent audio gives zero frame data rather than NaN", "[media]") {
    TempDir td;
    std::vector<int16_t> samples(size_t(2.0 * kRate), 0);
    AudioManager am(td.Write("silent.wav", MakeWav(samples)), kFrameMs);
    REQUIRE(am.IsOk());

    CheckFramesFinite(am, 30);

    const FrameData* pf = am.GetFrameData(10, "");
    REQUIRE(pf != nullptr);
    CHECK(pf->max == 0.0f);
    CHECK(pf->min == 0.0f);
    CHECK(pf->spread == 0.0f);
    REQUIRE_FALSE(pf->vu.empty());
    for (float v : pf->vu) {
        CHECK(v == 0.0f);
    }
}

TEST_CASE("Very quiet audio gives a finite spectrogram", "[media]") {
    // a few LSBs of tone: every FFT bucket magnitude is below 1, so every dB value clamps to 0
    TempDir td;
    std::vector<int16_t> samples(size_t(2.0 * kRate));
    for (size_t i = 0; i < samples.size(); i++) {
        samples[i] = int16_t(std::lround(3.0 * std::sin(2.0 * kPi * 440.0 * double(i) / kRate)));
    }
    AudioManager am(td.Write("quiet.wav", MakeWav(samples)), kFrameMs);
    REQUIRE(am.IsOk());

    CheckFramesFinite(am, 30);

    const FrameData* pf = am.GetFrameData(10, "");
    REQUIRE(pf != nullptr);
    CHECK(pf->max > 0.0f);
    for (float v : pf->vu) {
        CHECK(v == 0.0f);
    }
}

TEST_CASE("Audio ending just into a frame has frame data to the end", "[media]") {
    // the last frame is rounded up to 200 ms, which leaves whole spectrum windows past the end of the track
    constexpr int frameMs = 200;
    TempDir td;
    std::vector<int16_t> samples(size_t(2.01 * kRate));
    for (size_t i = 0; i < samples.size(); i++) {
        samples[i] = int16_t(std::lround(8000.0 * std::sin(2.0 * kPi * 440.0 * double(i) / kRate)));
    }
    AudioManager am(td.Write("tail.wav", MakeWav(samples)), frameMs);
    REQUIRE(am.IsOk());

    const long samplesPerFrame = am.GetRate() * frameMs / 1000;
    const int frames = int((am.LengthMS() + frameMs - 1) / frameMs);
    REQUIRE(frames * samplesPerFrame - am.GetTrackSize() > 2 * 2048);

    CheckFramesFinite(am, frames);
}
