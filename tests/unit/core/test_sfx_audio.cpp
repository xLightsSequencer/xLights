// The SFX effect driven by the sequence's audio, rendered end to end with a
// synthetic WAV as the sequence's media.

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "test_render_common.h"

#include "effects/SFXEffect.h"
#include "models/Model.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/SequenceElements.h"
#include "support/TempDir.h"

using namespace renderhelp;

namespace {

constexpr int kRate = 22050;

void Put(std::string& s, uint32_t v, int bytes) {
    for (int i = 0; i < bytes; ++i) {
        s.push_back((char)((v >> (8 * i)) & 0xFF));
    }
}

std::string Wav(const std::vector<int16_t>& samples) {
    std::string s = "RIFF";
    Put(s, 36 + (uint32_t)samples.size() * 2, 4);
    s += "WAVEfmt ";
    Put(s, 16, 4);
    Put(s, 1, 2);
    Put(s, 1, 2);
    Put(s, kRate, 4);
    Put(s, kRate * 2, 4);
    Put(s, 2, 2);
    Put(s, 16, 2);
    s += "data";
    Put(s, (uint32_t)samples.size() * 2, 4);
    for (const int16_t v : samples) {
        Put(s, (uint16_t)v, 2);
    }
    return s;
}

// 2 s of sound: `tone(seconds)` gives the frequency at a time, 0 for silence.
template <typename F>
std::vector<int16_t> Sound(F&& tone) {
    std::vector<int16_t> v((size_t)kRate * 2, 0);
    for (size_t i = 0; i < v.size(); ++i) {
        const double t = (double)i / kRate;
        const double hz = tone(t);
        if (hz > 0.0) {
            v[i] = (int16_t)(28000.0 * std::sin(2.0 * 3.14159265358979323846 * hz * t));
        }
    }
    return v;
}

// 4 nozzles; per nozzle: height only.
const char* kJets = "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" "
                    "EmitterHeads=\"4\" FountainColor=\"0\" EmitterResponse=\"0\"/>";

struct AudioShow {
    TempDir media;
    std::unique_ptr<Show> show;
    AudioShow(const std::vector<int16_t>& samples, const std::string& settings, const std::string& models = kJets) {
        ShowSpec s;
        s.models = models;
        s.modelElements = { "F" };
        s.durationMs = 2000;
        s.effects = { Eff("F", 0, "SFX", 0, 2000, Pal("#FF0000"), settings) };
        std::string xsq = BuildXsq(s);
        const std::string empty = "<mediaFile></mediaFile>";
        REQUIRE(xsq.find(empty) != std::string::npos);
        xsq.replace(xsq.find(empty), empty.size(), "<mediaFile>" + media.Write("a.wav", Wav(samples)) + "</mediaFile>");
        show = std::make_unique<Show>(s, xsq);
        REQUIRE(show->result.rendered);
    }
    [[nodiscard]] int at(int frame, int ch) const { return show->result.at(frame, ch); }
};

} // namespace

TEST_CASE("SFX follows the audio level", "[sfx][effect][audio]") {
    // A second of silence, then a second of a 440 Hz tone.
    const auto sound = Sound([](double t) { return t >= 1.0 ? 440.0 : 0.0; });
    AudioShow r(sound, "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Audio=Level,E_SLIDER_SFX_AudioFall=0,E_SLIDER_SFX_AudioGain=400");
    for (int k = 0; k < 4; ++k) {
        INFO("nozzle " << k);
        CHECK(r.at(10, k) <= 1);
        CHECK(r.at(30, k) == 255);
    }
    // Less gain, less height.
    AudioShow quiet(sound, "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Audio=Level,E_SLIDER_SFX_AudioFall=0,E_SLIDER_SFX_AudioGain=40");
    CHECK(quiet.at(30, 0) > 20);
    CHECK(quiet.at(30, 0) < 200);
    // Off: the pattern alone.
    AudioShow off(sound, "E_CHOICE_SFX_Pattern=Steady");
    CHECK(off.at(10, 0) == 255);
}

TEST_CASE("SFX lets the level fall slowly after the audio stops", "[sfx][effect][audio]") {
    const auto sound = Sound([](double t) { return t < 1.0 ? 440.0 : 0.0; });
    AudioShow sharp(sound, "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Audio=Level,E_SLIDER_SFX_AudioFall=0,E_SLIDER_SFX_AudioGain=400");
    AudioShow slow(sound, "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Audio=Level,E_SLIDER_SFX_AudioFall=1000,E_SLIDER_SFX_AudioGain=400");
    CHECK(sharp.at(10, 0) == 255);
    CHECK(sharp.at(26, 0) <= 1);
    CHECK(slow.at(26, 0) > 100);
    CHECK(slow.at(26, 0) < 255);
    CHECK(slow.at(36, 0) < slow.at(26, 0));
}

TEST_CASE("SFX bands follow one part of the spectrum", "[sfx][effect][audio]") {
    // A low tone for a second, then a high one.
    const auto sound = Sound([](double t) { return t < 1.0 ? 110.0 : 3520.0; });
    const std::string base = "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_AudioFall=0,E_SLIDER_SFX_AudioGain=100,E_CHOICE_SFX_Audio=";
    AudioShow low(sound, base + "Low");
    AudioShow high(sound, base + "High");
    CHECK(low.at(10, 0) > 150);
    CHECK(low.at(30, 0) < low.at(10, 0) / 3);
    CHECK(high.at(30, 0) > 150);
    CHECK(high.at(10, 0) < high.at(30, 0) / 3);

    // Spectrum: the low tone lifts the first nozzles, the high one the last.
    AudioShow spectrum(sound, base + "Spectrum");
    CHECK(spectrum.at(10, 0) + spectrum.at(10, 1) > 150);
    CHECK(spectrum.at(10, 3) < 60);
    CHECK(spectrum.at(30, 3) > 150);
    CHECK(spectrum.at(30, 0) < 60);
}

TEST_CASE("SFX Spectrum leaves a head low when its band is nearly silent", "[sfx][effect][audio]") {
    // Only a high tone: the first nozzle's band holds nothing but a little
    // spill, which must not be spread over the whole range.
    const auto sound = Sound([](double t) { return t >= 1.0 ? 3520.0 : 0.0; });
    AudioShow r(sound, "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Audio=Spectrum,E_SLIDER_SFX_AudioFall=0");
    CHECK(r.at(30, 3) > 200);
    CHECK(r.at(30, 0) < 150);
    CHECK(r.at(10, 3) <= 1);
}

namespace {
// The frequency of a MIDI note.
double Hz(int note) {
    return 440.0 * std::pow(2.0, (note - 69) / 12.0);
}
} // namespace

TEST_CASE("SFX plays the notes of a range across the heads", "[sfx][effect][audio][notes]") {
    // The default range, notes 48 to 84, over four nozzles: 48-56, 57-65,
    // 66-74, 75-84. A low note for a second, then a high one.
    const auto sound = Sound([](double t) { return t < 1.0 ? Hz(52) : Hz(80); });
    const std::string base = "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_AudioFall=0,E_CHOICE_SFX_Audio=";
    for (const char* mode : { "Notes", "Strongest Note" }) {
        INFO(mode);
        AudioShow r(sound, base + mode);
        CHECK(r.at(10, 0) > 150);
        CHECK(r.at(10, 1) <= 1);
        CHECK(r.at(10, 2) <= 1);
        CHECK(r.at(10, 3) <= 1);
        CHECK(r.at(30, 3) > 150);
        CHECK(r.at(30, 0) <= 1);
        CHECK(r.at(30, 1) <= 1);
        CHECK(r.at(30, 2) <= 1);
    }
    // A narrower range moves the notes to other heads: 48-55 over four
    // nozzles puts note 52 on the third.
    AudioShow narrow(sound, base + "Notes,E_SLIDER_SFX_NoteLow=48,E_SLIDER_SFX_NoteHigh=55");
    CHECK(narrow.at(10, 2) > 150);
    CHECK(narrow.at(10, 0) <= 1);

    // Note Range: every head follows the loudness of the range alone.
    AudioShow in(sound, base + "Note Range,E_SLIDER_SFX_NoteLow=48,E_SLIDER_SFX_NoteHigh=56");
    for (int k = 0; k < 4; ++k) {
        INFO("nozzle " << k);
        CHECK(in.at(10, k) > 150);
        CHECK(in.at(30, k) < in.at(10, k) / 2);
    }
}

TEST_CASE("SFX lights can take their colour from the pitch", "[sfx][effect][audio][notes]") {
    // 4 nozzles; per nozzle: height, R, G, B. Red for low notes, blue for high.
    const std::string lit = "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" "
                            "EmitterHeads=\"4\" FountainColor=\"1\" EmitterResponse=\"0\"/>";
    const auto sound = Sound([](double t) { return t < 1.0 ? Hz(50) : Hz(82); });
    ShowSpec s;
    s.models = lit;
    s.modelElements = { "F" };
    s.durationMs = 2000;
    s.effects = { Eff("F", 0, "SFX", 0, 2000, Pal("#FF0000", "#0000FF"), "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Lights=Follow Pitch") };
    TempDir media;
    std::string xsq = BuildXsq(s);
    const std::string empty = "<mediaFile></mediaFile>";
    REQUIRE(xsq.find(empty) != std::string::npos);
    xsq.replace(xsq.find(empty), empty.size(), "<mediaFile>" + media.Write("a.wav", Wav(sound)) + "</mediaFile>");
    Show show(s, xsq);
    REQUIRE(show.result.rendered);
    const Rendered& r = show.result;
    for (int k = 0; k < 4; ++k) {
        INFO("nozzle " << k);
        // The same colour on every head, unlike Per Head.
        CHECK(r.at(10, k * 4) == 255);
        CHECK(r.at(10, k * 4 + 1) > 200);
        CHECK(r.at(10, k * 4 + 3) < 60);
        CHECK(r.at(35, k * 4 + 1) < 60);
        CHECK(r.at(35, k * 4 + 3) > 200);
    }
}

TEST_CASE("SFX fires shots on the beats it finds", "[sfx][effect][audio]") {
    // 150 ms bursts starting at 250, 750, 1250 and 1750 ms.
    const auto sound = Sound([](double t) { return std::fmod(t + 0.25, 0.5) < 0.15 ? 440.0 : 0.0; });
    AudioShow r(sound, "E_CHOICE_SFX_Pattern=Shot,E_SLIDER_SFX_ShotMs=100,E_CHOICE_SFX_Audio=Onsets,E_SLIDER_SFX_AudioSensitivity=90");
    int starts = 0;
    int first = -1;
    for (int f = 1; f < 40; ++f) {
        if (r.at(f, 0) > 1 && r.at(f - 1, 0) <= 1) {
            ++starts;
            first = first < 0 ? f : first;
        }
    }
    CHECK(starts == 4);
    CHECK(first >= 4);
    CHECK(first <= 6);
    // Without the audio, Shot with one cycle fires once, at the start.
    AudioShow plain(sound, "E_CHOICE_SFX_Pattern=Shot,E_SLIDER_SFX_ShotMs=100");
    CHECK(plain.at(0, 0) == 255);
    CHECK(plain.at(6, 0) <= 1);
}

TEST_CASE("SFX spreads the audio between its quiet and loud parts", "[sfx][effect][audio]") {
    // Never silent: a second at a third of full volume, then a second at full.
    std::vector<int16_t> sound((size_t)kRate * 2, 0);
    for (size_t i = 0; i < sound.size(); ++i) {
        const double t = (double)i / kRate;
        sound[i] = (int16_t)((t < 1.0 ? 9000.0 : 28000.0) * std::sin(2.0 * 3.14159265358979323846 * 440.0 * t));
    }
    AudioShow r(sound, "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Audio=Level,E_SLIDER_SFX_AudioFall=0");
    CHECK(r.at(10, 0) <= 12);
    CHECK(r.at(30, 0) == 255);
}

TEST_CASE("SFX reads the audio ahead by a slow head's delay", "[sfx][effect][audio]") {
    const auto sound = Sound([](double t) { return t >= 1.0 ? 440.0 : 0.0; });
    const std::string slow = "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" "
                             "EmitterHeads=\"4\" FountainColor=\"0\" EmitterResponse=\"0\" FountainPumpDelay=\"300\"/>";
    const std::string settings = "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Audio=Level,E_SLIDER_SFX_AudioFall=0,E_SLIDER_SFX_AudioGain=400";
    auto firstOn = [](const AudioShow& r) {
        for (int f = 0; f < 40; ++f) {
            if (r.at(f, 0) > 100) {
                return f;
            }
        }
        return -1;
    };
    AudioShow on(sound, settings, slow);
    AudioShow now(sound, settings);
    REQUIRE(firstOn(now) > 10);
    CHECK(firstOn(on) == firstOn(now) - 6);
}

TEST_CASE("Check Sequence warns when an audio-driven SFX effect has no audio", "[sfx][effect][audio][check]") {
    ShowSpec s;
    s.models = kJets;
    s.modelElements = { "F" };
    s.effects = { Eff("F", 0, "SFX", 0, 1000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Audio=Level") };
    Show show(s);
    REQUIRE(show.result.rendered);
    CHECK(show.result.at(10, 0) == 0);
    Effect* e = show.ctx->GetSequenceElements().GetElement("F")->GetEffectLayer(0)->GetEffect(0);
    std::string all;
    for (const auto& line : show.ctx->GetEffectManager().GetEffect("SFX")->CheckEffectSettings(e->GetSettings(), nullptr, show.ctx->AllModels.GetModel("F"), e, false)) {
        all += line;
    }
    CHECK(all.find("driven by the audio but the sequence has none") != std::string::npos);

    // The same for lights that follow the pitch.
    ShowSpec p = s;
    p.effects = { Eff("F", 0, "SFX", 0, 1000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Lights=Follow Pitch") };
    Show pitch(p);
    REQUIRE(pitch.result.rendered);
    Effect* pe = pitch.ctx->GetSequenceElements().GetElement("F")->GetEffectLayer(0)->GetEffect(0);
    std::string said;
    for (const auto& line : pitch.ctx->GetEffectManager().GetEffect("SFX")->CheckEffectSettings(pe->GetSettings(), nullptr, pitch.ctx->AllModels.GetModel("F"), pe, false)) {
        said += line;
    }
    CHECK(said.find("follow the pitch of the audio but the sequence has none") != std::string::npos);
    CHECK(all.find("follow the pitch") == std::string::npos);
}
