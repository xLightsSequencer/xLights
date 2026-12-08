// Every AudioManager plays through one shared output device, so stopping,
// reloading or destroying one of them must not stop the others. xSchedule relies
// on this: it suspends a background show, plays another playlist over it, and
// destroys that playlist after the background has resumed.

#include <catch2/catch_test_macros.hpp>

#ifndef __APPLE__ // these exercise the SDL output

#include <SDL.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>

#include "media/AudioManager.h"
#include "support/TempDir.h"

namespace {

void Wait(int ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

// A silent 44.1 kHz stereo 16 bit WAV file.
std::string SilentWav(int seconds) {
    const uint32_t rate = 44100;
    const uint32_t bytes = rate * 4 * seconds;
    std::string w;
    auto u32 = [&w](uint32_t v) { for (int i = 0; i < 4; ++i) w.push_back(static_cast<char>((v >> (8 * i)) & 0xFF)); };
    auto u16 = [&w](uint16_t v) { for (int i = 0; i < 2; ++i) w.push_back(static_cast<char>((v >> (8 * i)) & 0xFF)); };
    w += "RIFF";
    u32(36 + bytes);
    w += "WAVEfmt ";
    u32(16);
    u16(1);
    u16(2);
    u32(rate);
    u32(rate * 4);
    u16(4);
    u16(16);
    w += "data";
    u32(bytes);
    w.append(bytes, '\0');
    return w;
}

// The dummy driver needs no sound card and consumes audio at real time speed.
void UseDummyAudioDriver() {
#if !defined(NDEBUG) && defined(__linux__)
    // fill_audio() asserts that no SDL error is pending, but SDL leaves "setpriority()
    // failed" pending on its audio thread when it may not raise the thread's priority.
    SKIP("needs a build without assertions to play audio");
#endif
    static bool done = false;
    if (!done) {
        SDL_AudioQuit();
        REQUIRE(SDL_AudioInit("dummy") == 0);
        done = true;
    }
}

std::unique_ptr<AudioManager> Load(const std::string& file) {
    auto am = std::make_unique<AudioManager>(file, 50);
    REQUIRE(am->IsOk());
    for (int i = 0; i < 200 && !am->IsDataLoaded(); ++i) {
        Wait(25);
    }
    REQUIRE(am->IsDataLoaded());
    return am;
}

// How far the track plays in 400 ms.
long Advance(const AudioManager& am) {
    Wait(100);
    const long before = am.Tell();
    Wait(400);
    return am.Tell() - before;
}

// Start a background track, suspend it, play a second one over it.
void Interrupt(AudioManager& background, AudioManager& other) {
    background.Play(0, background.LengthMS());
    REQUIRE(Advance(background) > 0);
    background.Pause();
    other.Play(0, other.LengthMS());
    REQUIRE(Advance(other) > 0);
}

} // namespace

TEST_CASE("destroying a finished track leaves a resumed track playing", "[audio]") {
    UseDummyAudioDriver();
    TempDir td;
    const std::string file = td.Write("silence.wav", SilentWav(20));
    auto background = Load(file);
    auto show = Load(file);

    Interrupt(*background, *show);
    show->Stop();       // the show reaches its end
    background->Play(); // the background resumes
    REQUIRE(Advance(*background) > 0);

    show.reset(); // later the finished playlist is deleted
    CHECK(Advance(*background) > 0);
}

TEST_CASE("stopping one track leaves another playing", "[audio]") {
    UseDummyAudioDriver();
    TempDir td;
    const std::string file = td.Write("silence.wav", SilentWav(20));
    auto background = Load(file);
    auto effect = Load(file);

    background->Play(0, background->LengthMS());
    effect->Play(0, effect->LengthMS()); // a sound played over the show
    REQUIRE(Advance(*background) > 0);

    SECTION("Stop") {
        effect->Stop();
    }
    SECTION("AbsoluteStop") {
        effect->AbsoluteStop();
    }
    SECTION("destruction") {
        effect.reset();
    }
    CHECK(Advance(*background) > 0);
}

TEST_CASE("stopping the only playing track stops it", "[audio]") {
    UseDummyAudioDriver();
    TempDir td;
    const std::string file = td.Write("silence.wav", SilentWav(20));
    auto only = Load(file);

    only->Play(0, only->LengthMS());
    REQUIRE(Advance(*only) > 0);
    only->Stop();
    CHECK(Advance(*only) == 0);

    only->Play(); // and it can be started again
    CHECK(Advance(*only) > 0);
}

TEST_CASE("a track that was only positioned does not start by itself", "[audio]") {
    UseDummyAudioDriver();
    TempDir td;
    const std::string file = td.Write("silence.wav", SilentWav(20));
    auto waiting = Load(file);
    auto playing = Load(file);

    waiting->Seek(1000); // positioned, for example for a delayed start, but not played
    const long start = waiting->Tell();
    playing->Play(0, playing->LengthMS());
    REQUIRE(Advance(*playing) > 0);
    CHECK(waiting->Tell() == start);

    playing->Stop();
    CHECK(Advance(*playing) == 0);
    CHECK(waiting->Tell() == start);
}

#endif
