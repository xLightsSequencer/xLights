#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "media/AudioManager.h"
#include "support/TempDir.h"

// The decoders always hand AudioManager interleaved 16-bit stereo PCM, whatever
// the source file's channel count. The filtered playback buffers must use the
// same layout: for a mono file the filtered signal has to cover the whole track
// on both channels, and a 5.1 file must not write past the end of the buffer.
namespace {

constexpr double kPi = 3.14159265358979323846;

void Put16(std::string& s, uint16_t v) {
    s.push_back(char(v & 0xFF));
    s.push_back(char((v >> 8) & 0xFF));
}
void Put32(std::string& s, uint32_t v) {
    for (int i = 0; i < 4; i++) s.push_back(char((v >> (8 * i)) & 0xFF));
}

std::string MakeWav(int sampleRate, int channels, const std::vector<int16_t>& samples) {
    std::string s;
    uint32_t dataBytes = uint32_t(samples.size() * 2);
    s += "RIFF";
    Put32(s, 36 + dataBytes);
    s += "WAVEfmt ";
    Put32(s, 16);
    Put16(s, 1);
    Put16(s, uint16_t(channels));
    Put32(s, uint32_t(sampleRate));
    Put32(s, uint32_t(sampleRate * channels * 2));
    Put16(s, uint16_t(channels * 2));
    Put16(s, 16);
    s += "data";
    Put32(s, dataBytes);
    for (int16_t v : samples) Put16(s, uint16_t(v));
    return s;
}

// `channels` interleaved channels: a 200 Hz tone on channel 0, the same tone at 0.6x on
// channel 1 (so both the side and centre extractions are non-zero), silence elsewhere.
std::vector<int16_t> Tone(int sampleRate, int channels, double seconds) {
    size_t n = size_t(seconds * sampleRate);
    std::vector<int16_t> v(n * channels, 0);
    for (size_t i = 0; i < n; i++) {
        double t = 0.5 * 32767.0 * std::sin(2.0 * kPi * 200.0 * double(i) / sampleRate);
        v[i * channels] = int16_t(std::lround(t));
        if (channels > 1) v[i * channels + 1] = int16_t(std::lround(0.6 * t));
    }
    return v;
}

double LeftRms(const int16_t* pcm, long from, long to) {
    double acc = 0;
    for (long i = from; i < to; i++) acc += double(pcm[i * 2]) * pcm[i * 2];
    return std::sqrt(acc / double(to - from));
}

// MIDI 40..70 is roughly 82..466 Hz, so the 200 Hz tone passes.
constexpr int kLowNote = 40;
constexpr int kHighNote = 70;

} // namespace

TEST_CASE("Band filter on a mono file fills both stereo PCM channels for the whole track", "[media]") {
    TempDir td;
    std::string f = td.Write("mono.wav", MakeWav(44100, 1, Tone(44100, 1, 1.0)));
    AudioManager am(f, 50);
    REQUIRE(am.IsOk());
    REQUIRE(am.GetChannels() == 1);
    const long n = am.GetTrackSize();
    REQUIRE(n > 20000);

    FilteredAudioData* fad = am.EnsureFilteredAudioData(AUDIOSAMPLETYPE::CUSTOM, kLowNote, kHighNote);
    REQUIRE(fad != nullptr);
    REQUIRE(fad->pcmdata != nullptr);

    long lrMismatch = 0;
    for (long i = 0; i < n; i++) {
        if (fad->pcmdata[i * 2] != fad->pcmdata[i * 2 + 1]) lrMismatch++;
    }
    CHECK(lrMismatch == 0);

    double firstHalf = LeftRms(fad->pcmdata, n / 8, n / 2);
    double secondHalf = LeftRms(fad->pcmdata, n / 2, n - n / 8);
    CHECK(firstHalf > 1000.0);
    CHECK(secondHalf > firstHalf * 0.5);
}

TEST_CASE("Band filter on a mono file keeps the playback waveform intact after SwitchTo", "[media]") {
    TempDir td;
    std::string f = td.Write("mono.wav", MakeWav(44100, 1, Tone(44100, 1, 1.0)));
    AudioManager am(f, 50);
    REQUIRE(am.IsOk());
    REQUIRE(am.GetChannels() == 1);
    const long n = am.GetTrackSize();

    FilteredAudioData* fad = am.EnsureFilteredAudioData(AUDIOSAMPLETYPE::BASS, kLowNote, kHighNote);
    REQUIRE(fad != nullptr);
    REQUIRE(fad->data1 != nullptr);
    long dataMismatch = 0;
    for (long i = 0; i < n; i++) {
        if (std::fabs(fad->data1[i] - fad->data0[i]) > 1e-6f) dataMismatch++;
    }
    CHECK(dataMismatch == 0);

    am.SwitchTo(AUDIOSAMPLETYPE::BASS, kLowNote, kHighNote);
    long shownMismatch = 0;
    for (long i = 0; i < n; i++) {
        if (std::fabs(am.GetFilteredLeftData(i) - fad->data0[i]) > 1e-6f) shownMismatch++;
    }
    CHECK(shownMismatch == 0);
}

TEST_CASE("Filters on a 6-channel file stay inside the stereo PCM buffer", "[media]") {
    TempDir td;
    std::string f = td.Write("six.wav", MakeWav(44100, 6, Tone(44100, 6, 1.0)));
    AudioManager am(f, 50);
    REQUIRE(am.IsOk());
    REQUIRE(am.GetChannels() == 6);
    const long n = am.GetTrackSize();
    REQUIRE(n > 20000);

    for (auto type : { AUDIOSAMPLETYPE::CUSTOM, AUDIOSAMPLETYPE::NONVOCALS, AUDIOSAMPLETYPE::VOCALS }) {
        INFO("type " << int(type));
        FilteredAudioData* fad = am.EnsureFilteredAudioData(type, kLowNote, kHighNote);
        REQUIRE(fad != nullptr);
        double firstHalf = LeftRms(fad->pcmdata, n / 8, n / 2);
        double secondHalf = LeftRms(fad->pcmdata, n / 2, n - n / 8);
        CHECK(firstHalf > 100.0);
        CHECK(secondHalf > firstHalf * 0.5);
    }
}

TEST_CASE("The raw audio is held once, and stays raw while a filter is selected", "[media]") {
    TempDir td;
    const int channels = GENERATE(1, 2);
    INFO("channels " << channels);
    AudioManager am(td.Write("tone.wav", MakeWav(44100, channels, Tone(44100, channels, 1.0))), 0);
    REQUIRE(am.IsOk());
    const long n = am.GetTrackSize();
    REQUIRE(n > 20000);

    float* const left = am.GetRawLeftDataPtr(0);
    float* const right = am.GetRawRightDataPtr(0);
    REQUIRE(left != nullptr);
    REQUIRE(right != nullptr);
    CHECK(am.GetFilteredLeftDataPtr(0) == left);
    CHECK(am.GetFilteredRightDataPtr(0) == right);

    const FilteredAudioData* raw = am.GetFilteredAudioData(AUDIOSAMPLETYPE::RAW, -1, -1);
    REQUIRE(raw != nullptr);
    // Playback reads this buffer for as long as the track is open.
    const int16_t* const playback = raw->pcmdata;
    const std::vector<float> leftBefore(left, left + n);
    const std::vector<float> rightBefore(right, right + n);
    const std::vector<int16_t> pcmBefore(playback, playback + n * 2);

    for (auto type : { AUDIOSAMPLETYPE::CUSTOM, AUDIOSAMPLETYPE::VOCALS, AUDIOSAMPLETYPE::LUFS }) {
        INFO("type " << int(type));
        am.SwitchTo(type, kLowNote, kHighNote);
        FilteredAudioData* fad = am.EnsureFilteredAudioData(type, -1, -1);
        REQUIRE(fad != nullptr);

        // Analysis can hold the raw pointers across a switch.
        CHECK(std::equal(leftBefore.begin(), leftBefore.end(), left));
        CHECK(std::equal(rightBefore.begin(), rightBefore.end(), right));
        CHECK(am.GetRawLeftDataPtr(0) == left);
        CHECK(std::equal(pcmBefore.begin(), pcmBefore.end(), raw->pcmdata));

        // LUFS is only drawn: what is analysed and exported stays the song, as what is played does.
        const bool drawnOnly = type == AUDIOSAMPLETYPE::LUFS;
        const float* const wantLeft = drawnOnly ? left : fad->data0;
        const float* const wantRight = drawnOnly ? right : fad->data1;
        CHECK(std::equal(wantLeft, wantLeft + n, am.GetFilteredLeftDataPtr(0)));
        CHECK(std::equal(wantRight, wantRight + n, am.GetFilteredRightDataPtr(0)));
        CHECK(std::equal(fad->pcmdata, fad->pcmdata + n * 2, playback));

        // From one filter straight to another, except after the last two.
        if (type != AUDIOSAMPLETYPE::CUSTOM) {
            am.SwitchTo(AUDIOSAMPLETYPE::RAW, -1, -1);
            CHECK(am.GetFilteredLeftDataPtr(0) == left);
            CHECK(am.GetFilteredRightDataPtr(0) == right);
            CHECK(raw->pcmdata == playback);
            CHECK(std::equal(pcmBefore.begin(), pcmBefore.end(), playback));
        }
    }
}

TEST_CASE("Non Vocals on a mono file is the song, not silence", "[media]") {
    TempDir td;
    AudioManager am(td.Write("mono.wav", MakeWav(44100, 1, Tone(44100, 1, 1.0))), 0);
    REQUIRE(am.IsOk());
    const FilteredAudioData* fad = am.EnsureFilteredAudioData(AUDIOSAMPLETYPE::NONVOCALS, -1, -1);
    REQUIRE(fad != nullptr);
    const long n = am.GetTrackSize();
    CHECK(LeftRms(fad->pcmdata, n / 8, n - n / 8) > 1000.0);
}

TEST_CASE("A plugin's larger block keeps the track and the selected filter", "[media]") {
    TempDir td;
    const int channels = GENERATE(1, 2);
    INFO("channels " << channels);
    const std::string file = td.Write("tone.wav", MakeWav(44100, channels, Tone(44100, channels, 1.0)));
    AudioManager am(file, 0);
    REQUIRE(am.IsOk());
    const long n = am.GetTrackSize();
    const float* const held = am.GetRawLeftDataPtr(0);
    REQUIRE(held != nullptr);
    const std::vector<float> before(held, held + n);

    const bool filtered = GENERATE(false, true);
    INFO("filter selected " << filtered);
    if (filtered) {
        am.SwitchTo(AUDIOSAMPLETYPE::CUSTOM, kLowNote, kHighNote);
    }
    const std::vector<float> selected(am.GetFilteredLeftDataPtr(0), am.GetFilteredLeftDataPtr(0) + n);
    CHECK((selected != before) == filtered);
    // The file may be gone by the time a plugin runs.
    REQUIRE(std::remove(file.c_str()) == 0);
    constexpr int kBlock = 200000;
    am.SetStepBlock(kBlock, kBlock);
    REQUIRE(am.IsOk());
    REQUIRE(am.GetTrackSize() == n);
    CHECK(std::equal(before.begin(), before.end(), held));
    {
        const float* p = am.GetFilteredLeftDataPtr(0);
        CHECK(std::equal(selected.begin(), selected.end(), p));
        CHECK(std::all_of(p + n, p + n + kBlock, [](float v) { return v == 0.0f; }));
    }

    // A plugin reads up to a block past the end, whatever is selected.
    for (auto type : { AUDIOSAMPLETYPE::RAW, AUDIOSAMPLETYPE::CUSTOM, AUDIOSAMPLETYPE::RAW }) {
        INFO("type " << int(type));
        am.SwitchTo(type, type == AUDIOSAMPLETYPE::RAW ? -1 : kLowNote, type == AUDIOSAMPLETYPE::RAW ? -1 : kHighNote);
        const float* p = am.GetFilteredLeftDataPtr(0);
        CHECK(std::all_of(p + n, p + n + kBlock, [](float v) { return v == 0.0f; }));
    }
    CHECK(std::equal(before.begin(), before.end(), am.GetFilteredLeftDataPtr(0)));
    CHECK(std::equal(before.begin(), before.end(), held));
}

TEST_CASE("The audio hash does not depend on the selected filter", "[media]") {
    TempDir td;
    const std::string f = td.Write("tone.wav", MakeWav(44100, 2, Tone(44100, 2, 1.0)));
    AudioManager raw(f, 0);
    AudioManager filtered(f, 0);
    filtered.SwitchTo(AUDIOSAMPLETYPE::CUSTOM, kLowNote, kHighNote);
    CHECK(raw.Hash() == filtered.Hash());
}

TEST_CASE("A note range left over from Custom does not affect the other filters", "[media]") {
    TempDir td;
    AudioManager am(td.Write("tone.wav", MakeWav(44100, 2, Tone(44100, 2, 1.0))), 0);
    REQUIRE(am.IsOk());
    float* const left = am.GetRawLeftDataPtr(0);
    REQUIRE(left != nullptr);

    am.SwitchTo(AUDIOSAMPLETYPE::CUSTOM, kLowNote, kHighNote);
    CHECK(am.GetFilteredLeftDataPtr(0) != left);
    am.SwitchTo(AUDIOSAMPLETYPE::RAW, kLowNote, kHighNote);
    CHECK(am.GetFilteredLeftDataPtr(0) == left);

    for (auto type : { AUDIOSAMPLETYPE::NONVOCALS, AUDIOSAMPLETYPE::VOCALS, AUDIOSAMPLETYPE::LUFS, AUDIOSAMPLETYPE::BASS }) {
        INFO("type " << int(type));
        const FilteredAudioData* fad = am.EnsureFilteredAudioData(type, kLowNote, kHighNote);
        REQUIRE(fad != nullptr);
        CHECK(am.EnsureFilteredAudioData(type, kLowNote, kHighNote) == fad);
        CHECK(am.GetFilteredAudioData(type, kLowNote, kHighNote) == fad);
    }

}

TEST_CASE("Only the latest Custom range is kept", "[media]") {
    TempDir td;
    AudioManager am(td.Write("tone.wav", MakeWav(44100, 2, Tone(44100, 2, 1.0))), 0);
    REQUIRE(am.IsOk());
    const long n = am.GetTrackSize();
    am.SwitchTo(AUDIOSAMPLETYPE::CUSTOM, kLowNote, kHighNote);
    const FilteredAudioData* bass = am.EnsureFilteredAudioData(AUDIOSAMPLETYPE::BASS, -1, -1);
    REQUIRE(am.GetFilteredAudioData(AUDIOSAMPLETYPE::CUSTOM, kLowNote, kHighNote) != nullptr);
    const std::vector<float> selected(am.GetFilteredLeftDataPtr(0), am.GetFilteredLeftDataPtr(0) + n);

    const FilteredAudioData* next = am.EnsureFilteredAudioData(AUDIOSAMPLETYPE::CUSTOM, kLowNote + 1, kHighNote);
    REQUIRE(next != nullptr);
    CHECK(next->lowNote == kLowNote + 1);
    CHECK(am.GetFilteredAudioData(AUDIOSAMPLETYPE::CUSTOM, kLowNote, kHighNote) == nullptr);
    CHECK(am.GetFilteredAudioData(AUDIOSAMPLETYPE::BASS, -1, -1) == bass);
    // The selection is a copy, so it outlives the range it came from.
    CHECK(std::equal(selected.begin(), selected.end(), am.GetFilteredLeftDataPtr(0)));
}

TEST_CASE("A band filter does not move the audio in time", "[media]") {
    TempDir td;
    constexpr long kClick = 20000;
    // The rate tracks are decoded to, so the click stays on its sample.
#ifdef __APPLE__
    constexpr int kRate = 48000;
#else
    constexpr int kRate = 44100;
#endif
    std::vector<int16_t> click(kRate * 2, 0);
    click[kClick * 2] = click[kClick * 2 + 1] = 32767;
    AudioManager am(td.Write("click.wav", MakeWav(kRate, 2, click)), 0);
    REQUIRE(am.IsOk());
    REQUIRE(am.GetRate() == kRate);
    REQUIRE(am.GetRawLeftDataPtr(0)[kClick] > 0.9f);

    for (auto type : { AUDIOSAMPLETYPE::BASS, AUDIOSAMPLETYPE::TREBLE, AUDIOSAMPLETYPE::ALTO, AUDIOSAMPLETYPE::CUSTOM }) {
        INFO("type " << int(type));
        const FilteredAudioData* fad = am.EnsureFilteredAudioData(type, kLowNote, kHighNote);
        REQUIRE(fad != nullptr);
        CHECK(std::max_element(fad->data0, fad->data0 + am.GetTrackSize()) - fad->data0 == kClick);
        CHECK(std::max_element(fad->data1, fad->data1 + am.GetTrackSize()) - fad->data1 == kClick);
    }
}

TEST_CASE("A Custom range of a single note is not silent", "[media]") {
    TempDir td;
    AudioManager am(td.Write("tone.wav", MakeWav(44100, 2, Tone(44100, 2, 1.0))), 0);
    REQUIRE(am.IsOk());
    const int note = GENERATE(0, 55, 127);
    INFO("note " << note);
    const FilteredAudioData* fad = am.EnsureFilteredAudioData(AUDIOSAMPLETYPE::CUSTOM, note, note);
    REQUIRE(fad != nullptr);
    CHECK(am.GetFilteredAudioData(AUDIOSAMPLETYPE::CUSTOM, note, note) == fad);
    const long n = am.GetTrackSize();
    CHECK(std::any_of(fad->data0, fad->data0 + n, [](float v) { return v != 0.0f; }));
    if (note == 55) { // 196 Hz, next to the tone
        CHECK(LeftRms(fad->pcmdata, n / 8, n - n / 8) > 1000.0);
    }
}

TEST_CASE("A band filter that overshoots full scale clips instead of wrapping", "[media]") {
    TempDir td;
    // The filter rings past full scale at the edges of a square wave.
    std::vector<int16_t> square(44100 * 2);
    for (size_t i = 0; i < square.size(); i++) {
        square[i] = (i / 2 / 100) % 2 ? -32767 : 32767;
    }
    AudioManager am(td.Write("square.wav", MakeWav(44100, 2, square)), 0);
    REQUIRE(am.IsOk());
    const FilteredAudioData* fad = am.EnsureFilteredAudioData(AUDIOSAMPLETYPE::CUSTOM, 0, 120);
    REQUIRE(fad != nullptr);

    long wrapped = 0;
    for (long i = 0; i < am.GetTrackSize(); i++) {
        if (fad->data0[i] * fad->pcmdata[i * 2] < 0) wrapped++;
        if (fad->data1[i] * fad->pcmdata[i * 2 + 1] < 0) wrapped++;
    }
    CHECK(wrapped == 0);
}
