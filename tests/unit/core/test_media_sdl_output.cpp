// SDL plays the audio on Windows and Linux only.
#ifndef __APPLE__

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "media/SDLAudioOutput.h"

TEST_CASE("Changing a track's samples is heard at a playback speed other than 1x", "[media]") {
    constexpr int kRate = 44100;
    constexpr long kFrames = kRate * 2;
    std::vector<int16_t> pcm(kFrames * 2);
    for (long i = 0; i < kFrames; i++) {
        pcm[i * 2] = pcm[i * 2 + 1] = int16_t(10000 * std::sin(i * 0.05));
    }

    OutputSDL out("");
    out.SetRate(0.5f);
    const int id = out.AddAudio(long(pcm.size() * 2), (uint8_t*)pcm.data(), 100, kRate, kFrames, 2000);
    out.Pause(id, true);
    AudioData* ad = out.GetData(id);
    REQUIRE(ad != nullptr);
    REQUIRE(ad->_stretchedBuffer != nullptr);

    auto silent = [&] {
        const int16_t* p = (const int16_t*)ad->_stretchedBuffer;
        return std::all_of(p, p + ad->_stretchedLen / 2, [](int16_t v) { return v == 0; });
    };
    REQUIRE_FALSE(silent());

    out.SeekAndLimitPlayLength(id, 500, 400);
    const long pos = out.Tell(id);
    const long left = ad->_audio_len;
    const long offset = long(ad->_audio_pos - ad->_stretchedBuffer);
    REQUIRE(left > 0);

    std::fill(pcm.begin(), pcm.end(), int16_t(0));
    out.BufferChanged(id);
    CHECK(silent());
    CHECK(out.Tell(id) == pos);
    // The stretched length varies by a few ms with the samples.
    CHECK(std::abs(ad->_audio_len - left) < kRate * 4 / 20);
    CHECK(ad->_audio_pos - ad->_stretchedBuffer == offset);

    out.RemoveAudio(id);
    out.BufferChanged(id);
}

TEST_CASE("The play position is right when only part of a track is played", "[media]") {
    constexpr int kRate = 44100;
    constexpr long kFrames = kRate * 3 + 17;
    constexpr long kLengthMS = kFrames * 1000 / kRate;
    std::vector<int16_t> pcm(kFrames * 2, 1000);

    const float speed = GENERATE(1.0f, 0.5f, 1.5f, 4.0f);
    INFO("speed " << speed);
    OutputSDL out("");
    out.SetRate(speed);
    const int id = out.AddAudio(long(pcm.size() * 2), (uint8_t*)pcm.data(), 100, kRate, kFrames, kLengthMS);
    out.Pause(id, true);
    AudioData* ad = out.GetData(id);
    REQUIRE(ad != nullptr);
    REQUIRE(ad->IsStretched() == (speed != 1.0f));

    // What the audio callback does once it has played everything it was given.
    auto finish = [&] {
        ad->_audio_pos += ad->_audio_len;
        ad->_audio_len = 0;
    };
    auto near = [](long a, long b) { return std::abs(a - b) <= 1; };
    auto playedMS = [&] { return long(ad->_audio_len / 4 * double(speed) * 1000 / kRate); };

    SECTION("part of the track") {
        out.SeekAndLimitPlayLength(id, 500, 400);
        CHECK(near(out.Tell(id), 500));
        CHECK(near(playedMS(), 400));
        finish();
        CHECK(near(out.Tell(id), 900));
    }
    SECTION("the whole track ends at its length") {
        out.SeekAndLimitPlayLength(id, 0, kLengthMS);
        CHECK(out.Tell(id) == 0);
        finish();
        CHECK(out.Tell(id) == kLengthMS);
    }
    SECTION("a seek plays to the end") {
        out.Seek(id, 1234);
        CHECK(near(out.Tell(id), 1234));
        finish();
        CHECK(out.Tell(id) == kLengthMS);
    }
    SECTION("a length past the end stops at the end") {
        out.SeekAndLimitPlayLength(id, kLengthMS - 100, 60000);
        CHECK(ad->_audio_pos + ad->_audio_len == ad->BufferStart() + ad->BufferLen());
    }
    SECTION("a speed change keeps the position and the limit") {
        out.SeekAndLimitPlayLength(id, 500, 400);
        out.SetRate(0.75f);
        CHECK(std::abs(out.Tell(id) - 500) <= 2);
        finish();
        CHECK(std::abs(out.Tell(id) - 900) <= 3);
    }
}

#endif
