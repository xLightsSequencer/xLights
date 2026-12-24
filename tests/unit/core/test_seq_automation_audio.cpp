// getAudioFeatures and addAnalysisTimingTrack (SeqAutomationAudio.cpp), on a
// synthetic song: a quiet 100 Hz bed with a noise floor, a noise click every 500 ms (120 BPM) and
// a loud 440 Hz section from 10 s to 12 s.

#include "test_seq_automation_common.h"

#include <catch2/catch_approx.hpp>
#include "media/AudioManager.h"
#include "render/SequenceFile.h"

#include <cmath>
#include <cstdint>
#include <memory>

using namespace seqauto_test;

namespace {

constexpr int kRate = 44100;
constexpr double kPi = 3.14159265358979323846;

std::string WavFile(const std::vector<int16_t>& s, int rate = kRate) {
    std::string out;
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) out.push_back((char)((v >> (8 * i)) & 0xff)); };
    auto u16 = [&](uint16_t v) { out.push_back((char)(v & 0xff)); out.push_back((char)(v >> 8)); };
    const uint32_t bytes = (uint32_t)s.size() * 2;
    out += "RIFF"; u32(36 + bytes); out += "WAVEfmt "; u32(16); u16(1); u16(1); u32((uint32_t)rate); u32((uint32_t)rate * 2); u16(2); u16(16);
    out += "data"; u32(bytes);
    for (int16_t v : s) u16((uint16_t)v);
    return out;
}

// seconds of audio; loud tone from loudFrom to loudTo (seconds), clicks every 0.5 s.
std::vector<int16_t> Song(double seconds, double loudFrom = 10.0, double loudTo = 12.0, bool clicks = true, double clickLevel = 0.5) {
    const size_t n = (size_t)(seconds * kRate);
    std::vector<double> x(n, 0.0);
    for (size_t i = 0; i < n; ++i) {
        const double t = double(i) / kRate;
        x[i] = 0.03 * std::sin(2.0 * kPi * 100.0 * t) + 0.004 * ((double((i * 2654435761u) >> 16 & 0xffff) / 32768.0) - 1.0);
        if (t >= loudFrom && t < loudTo) x[i] += 0.6 * std::sin(2.0 * kPi * 440.0 * t);
    }
    if (clicks) {
        uint32_t seed = 12345;
        for (double c = 0.5; c < seconds - 0.1; c += 0.5) {
            const size_t start = (size_t)(c * kRate);
            for (size_t i = 0; i < (size_t)(0.03 * kRate) && start + i < n; ++i) {
                seed = seed * 1664525u + 1013904223u;
                const double noise = (double((seed >> 8) & 0xffff) / 32768.0) - 1.0;
                x[start + i] += clickLevel * noise * std::exp(-double(i) / (0.004 * kRate));
            }
        }
    }
    std::vector<int16_t> out(n);
    for (size_t i = 0; i < n; ++i) out[i] = (int16_t)std::lround(std::clamp(x[i], -1.0, 1.0) * 32767.0);
    return out;
}

struct AudioFixture : AutoFixture {
    explicit AudioFixture(bool withAudio = true, double seconds = 20.0, double clickLevel = 0.5) {
        ClearAudioAnalysisCacheForTest();
        ctx._sequenceFile = std::make_unique<SequenceFile>(show.dir.File("Test.xsq"), 25);
        ctx._sequenceFile->SetSequenceDurationMS((int)(seconds * 1000));
        host.durationMS = (int)(seconds * 1000);
        if (withAudio) {
            const std::string wav = show.dir.Write("song.wav", WavFile(Song(seconds, 10.0, 12.0, true, clickLevel)));
            ctx._sequenceFile->SetMediaFile(show.dir.path.string(), wav, false);
            REQUIRE(ctx._sequenceFile->GetMedia() != nullptr);
            REQUIRE(ctx._sequenceFile->GetMedia()->IsOk());
        }
    }
    static void ClearAudioAnalysisCacheForTest() { SeqAuto::ClearAudioAnalysisCache(); }
    ~AudioFixture() { SeqAuto::ClearAudioAnalysisCache(); }
};

double At(const json& arr, size_t i) { return arr.at(i).get<double>(); }

double Mean(const json& arr, size_t from, size_t to) {
    double s = 0;
    for (size_t i = from; i < to; ++i) s += At(arr, i);
    return s / double(to - from);
}

size_t Layers0(AudioFixture& f, const std::string& track) {
    return (size_t)f.se.GetElement(track)->GetEffectLayer(0)->GetEffectCount();
}

} // namespace

TEST_CASE("getAudioFeatures loudness is normalised against the whole track", "[automation][audio]") {
    AudioFixture f;
    auto r = f.Run("getAudioFeatures", { { "include", { "loudness" } }, { "resolutionMS", 500 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    const json& rms = r.body["loudness"]["rms"];
    REQUIRE(rms.size() == 40);
    CHECK(r.body["loudness"]["resolutionMS"] == 500);
    CHECK(Mean(rms, 21, 23) > 0.9);  // inside the loud section
    CHECK(Mean(rms, 2, 18) < 0.3);   // the quiet part

    // A window of only quiet music still reads quiet, not "1.0".
    auto q = f.Run("getAudioFeatures", { { "include", { "loudness" } }, { "resolutionMS", 500 }, { "start", 2000 }, { "end", 8000 } });
    REQUIRE(q.code == 200);
    CHECK(q.body["loudness"]["rms"].size() == 12);
    CHECK(Mean(q.body["loudness"]["rms"], 0, 12) < 0.3);
    CHECK(q.body["loudness"]["startMS"] == 2000);
    CHECK(q.body.contains("onsets") == false);
    CHECK(q.body.contains("highlights") == false);
}

TEST_CASE("getAudioFeatures coarsens a long window and says so", "[automation][audio]") {
    AudioFixture f;
    auto r = f.Run("getAudioFeatures", { { "include", { "loudness" } }, { "resolutionMS", 10 } });
    REQUIRE(r.code == 200);
    CHECK(r.body["loudness"]["rms"].size() <= 1000);
    CHECK(r.body["loudness"]["resolutionMS"].get<int>() == 20);
    REQUIRE(r.body.contains("notes"));
    CHECK(r.body["notes"][0].get<std::string>().find("coarsened") != std::string::npos);
    CHECK(f.Run("getAudioFeatures", { { "resolutionMS", 5 } }).code == 400);
}

TEST_CASE("getAudioFeatures band energies split low and high", "[automation][audio]") {
    AudioFixture f;
    // The quiet bed is 100 Hz (low band); the loud section is 440 Hz (mostly mid).
    auto r = f.Run("getAudioFeatures", { { "include", { "bands" } }, { "resolutionMS", 500 }, { "start", 8000 }, { "end", 14000 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    const json& b = r.body["bands"];
    // The window starts at 8 s: steps 4..7 are the loud 10-12 s section, 0..3 the bed.
    CHECK(Mean(b["mid"], 4, 8) > Mean(b["low"], 4, 8));
    CHECK(Mean(b["mid"], 4, 8) > Mean(b["high"], 4, 8));
    CHECK(Mean(b["mid"], 4, 8) > 0.5);
    CHECK(Mean(b["low"], 0, 4) > Mean(b["mid"], 0, 4));
    CHECK(Mean(b["low"], 0, 4) < 0.3);
}

TEST_CASE("getAudioFeatures finds the clicks as onsets and beats", "[automation][audio]") {
    AudioFixture f;
    auto r = f.Run("getAudioFeatures", { { "include", { "onsets", "beats" } }, { "start", 1000 }, { "end", 6000 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    const json& on = r.body["onsets"];
    // Clicks at 1.0, 1.5 ... 5.5 s: 10 of them in the window; the detector finds most.
    CHECK(on["count"].get<int>() >= 6);
    CHECK(on["count"].get<int>() <= 11);
    for (const auto& o : on["items"]) {
        const double ms = o["ms"].get<double>();
        const double off = std::fmod(ms + 250.0, 500.0) - 250.0; // distance to the nearest click
        CHECK(std::fabs(off) < 80.0);
        CHECK(o["strength"].get<double>() > 0.0);
        CHECK(o["strength"].get<double>() <= 1.0);
    }
    const json& beats = r.body["beats"];
    CHECK(beats["bpm"].get<double>() == Catch::Approx(120.0).margin(4.0));
    CHECK(beats["confidence"].get<double>() > 0.2);
    REQUIRE(beats["ms"].size() >= 8);
    for (const auto& b : beats["ms"]) {
        CHECK(b.get<double>() >= 1000.0);
        CHECK(b.get<double>() < 6000.0);
    }
    CHECK(beats["ms"][1].get<double>() - beats["ms"][0].get<double>() == Catch::Approx(500.0).margin(40.0));
}

TEST_CASE("getAudioFeatures highlights are ranked, spaced and explained", "[automation][audio]") {
    AudioFixture f;
    auto r = f.Run("getAudioFeatures", { { "include", { "highlights" } }, { "maxHighlights", 5 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    const json& h = r.body["highlights"];
    REQUIRE(h.size() >= 2);
    REQUIRE(h.size() <= 5);
    bool rise = false, drop = false;
    for (size_t i = 0; i < h.size(); ++i) {
        CHECK(h[i]["rank"].get<int>() == (int)i + 1);
        CHECK(!h[i]["why"].get<std::string>().empty());
        CHECK(h[i]["lengthMS"].get<int>() >= 100);
        if (i > 0) CHECK(h[i]["score"].get<double>() <= h[i - 1]["score"].get<double>());
        for (size_t j = 0; j < i; ++j) CHECK(std::llabs(h[i]["ms"].get<long long>() - h[j]["ms"].get<long long>()) >= 500);
        const long long ms = h[i]["ms"].get<long long>();
        if (std::llabs(ms - 10000) <= 200) rise = true;
        if (std::llabs(ms - 12000) <= 300) drop = true;
    }
    CHECK(rise); // the loud section's start and end are both among the highlights
    CHECK(drop);
    bool riseKind = false;
    for (const auto& x : h) riseKind = riseKind || (x["kind"] == "rise" && std::llabs(x["ms"].get<long long>() - 10000) <= 200);
    CHECK(riseKind);
    // The strongest moment belongs to the loud section's edges.
    const long long top = h[0]["ms"].get<long long>();
    CHECK(top >= 9800);
    CHECK(top <= 12300);

    // Deterministic: the same ask answers the same.
    auto again = f.Run("getAudioFeatures", { { "include", { "highlights" } }, { "maxHighlights", 5 } });
    CHECK(again.body["highlights"] == h);

    // Windowed: only moments inside it, and maxHighlights caps them.
    auto w = f.Run("getAudioFeatures", { { "include", { "highlights" } }, { "start", 9000 }, { "end", 11000 }, { "maxHighlights", 1 } });
    REQUIRE(w.code == 200);
    REQUIRE(w.body["highlights"].size() == 1);
    CHECK(w.body["highlights"][0]["ms"].get<long long>() >= 9000);
    CHECK(w.body["highlights"][0]["ms"].get<long long>() < 11000);

    // A bigger spacing leaves fewer.
    auto sparse = f.Run("getAudioFeatures", { { "include", { "highlights" } }, { "maxHighlights", 100 }, { "minSpacingMS", 4000 } });
    auto dense = f.Run("getAudioFeatures", { { "include", { "highlights" } }, { "maxHighlights", 100 }, { "minSpacingMS", 0 } });
    CHECK(sparse.body["highlights"].size() < dense.body["highlights"].size());
}

TEST_CASE("getAudioFeatures caches the whole-track analysis", "[automation][audio]") {
    AudioFixture f;
    const int base = SeqAuto::AudioAnalysisRuns();
    auto first = f.Run("getAudioFeatures", { { "start", 0 }, { "end", 5000 } });
    REQUIRE(first.code == 200);
    CHECK(first.body["cached"] == false);
    const int afterFirst = SeqAuto::AudioAnalysisRuns();
    CHECK(afterFirst > base);

    auto second = f.Run("getAudioFeatures", { { "start", 8000 }, { "end", 14000 } });
    REQUIRE(second.code == 200);
    CHECK(second.body["cached"] == true);
    CHECK(SeqAuto::AudioAnalysisRuns() == afterFirst);

    // Asking for something new analyses only that.
    auto bands = f.Run("getAudioFeatures", { { "include", { "bands" } } });
    CHECK(bands.body["cached"] == true);

    // A different file is a different cache entry.
    SeqAuto::ClearAudioAnalysisCache();
    auto cold = f.Run("getAudioFeatures", { { "include", { "loudness" } } });
    CHECK(cold.body["cached"] == false);
}

TEST_CASE("getAudioFeatures re-analyses when the audio file changes", "[automation][audio]") {
    AudioFixture f;
    auto a = f.Run("getAudioFeatures", { { "include", { "loudness" } }, { "resolutionMS", 1000 } });
    REQUIRE(a.code == 200);
    const double before = At(a.body["loudness"]["rms"], 5);
    // A different song loaded as the main audio (new manager, file and size).
    const std::string wav = f.show.dir.Write("other.wav", WavFile(Song(20.0, 4.0, 6.0, false)));
    f.ctx._sequenceFile->SetMediaFile(f.show.dir.path.string(), wav, false);
    auto b = f.Run("getAudioFeatures", { { "include", { "loudness" } }, { "resolutionMS", 1000 } });
    REQUIRE(b.code == 200);
    CHECK(b.body["cached"] == false);
    CHECK(At(b.body["loudness"]["rms"], 5) > 0.9);
    CHECK(before < 0.5);
}

TEST_CASE("getAudioFeatures reads an alternate audio track", "[automation][audio]") {
    AudioFixture f;
    const std::string stem = f.show.dir.Write("stem.wav", WavFile(Song(20.0, 2.0, 4.0, false)));
    f.ctx._sequenceFile->AddAltTrack(f.show.dir.path.string(), stem, "Drums");
    auto r = f.Run("getAudioFeatures", { { "track", "drums" }, { "include", { "loudness" } }, { "resolutionMS", 1000 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["track"] == "Drums");
    CHECK(At(r.body["loudness"]["rms"], 3) > 0.9);
    CHECK(At(r.body["loudness"]["rms"], 11) < 0.3);
    CHECK(f.Run("getAudioFeatures", { { "track", "Nope" } }).code == 404);
}

TEST_CASE("getAudioFeatures answers clearly when there is no audio", "[automation][audio]") {
    AudioFixture f(false);
    auto r = f.Run("getAudioFeatures");
    CHECK(r.code == 503);
    CHECK(r.body["msg"].get<std::string>().find("no audio") != std::string::npos);

    f.host.open = false;
    CHECK(f.Run("getAudioFeatures").code == 503);
    f.host.open = true;

    // A file xLights could not decode is a 503, not a hang.
    f.show.dir.Write("bad.mp3", "not audio at all");
    f.ctx._sequenceFile->SetMediaFile(f.show.dir.path.string(), f.show.dir.File("bad.mp3"), false);
    auto bad = f.Run("getAudioFeatures");
    INFO(bad.body.dump());
    CHECK(bad.code == 503);
}

TEST_CASE("getAudioFeatures checks its arguments", "[automation][audio]") {
    AudioFixture f;
    CHECK(f.Run("getAudioFeatures", { { "include", { "tuba" } } }).code == 400);
    CHECK(f.Run("getAudioFeatures", { { "start", 5000 }, { "end", 5000 } }).code == 400);
    CHECK(f.Run("getAudioFeatures", { { "start", 30000 } }).code == 400);
    CHECK(f.Run("getAudioFeatures", { { "maxHighlights", 0 } }).code == 400);
    CHECK(f.Run("getAudioFeatures", { { "start", "soon" } }).code == 400);
    // A window running past the end is clipped to it.
    auto r = f.Run("getAudioFeatures", { { "start", 18000 }, { "end", 99999 }, { "include", { "loudness" } }, { "resolutionMS", 1000 } });
    REQUIRE(r.code == 200);
    CHECK(r.body["end"] == 20000);
    CHECK(r.body["loudness"]["rms"].size() == 2);
}

TEST_CASE("getAudioFeatures needs no edit session and changes nothing", "[automation][audio]") {
    AudioFixture f;
    f.host.requireConsent = true;
    f.host.canPrompt = false;
    const std::string before = f.Describe();
    const auto undo = f.Undoable();
    auto r = f.Run("getAudioFeatures", { { "include", { "loudness" } } });
    CHECK(r.code == 200);
    CHECK(f.Describe() == before);
    CHECK(f.Undoable() == undo);
    CHECK(f.host.afterEdits == 0);
}

TEST_CASE("addAnalysisTimingTrack saves beats as one undo step", "[automation][audio]") {
    AudioFixture f;
    const std::string before = f.Describe();
    const size_t steps = f.Undo().GetUndoStepCount();
    auto r = f.Run("addAnalysisTimingTrack", { { "name", "Beats" }, { "what", "beats" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["track"] == "Beats");
    CHECK(r.body["what"] == "beats");
    CHECK(r.body["bpm"].get<double>() == Catch::Approx(120.0).margin(4.0));
    CHECK(r.body["marks"].get<int>() >= 30);
    CHECK(f.Undo().GetUndoStepCount() == steps + 1);
    EffectLayer* layer = f.se.GetElement("Beats")->GetEffectLayer(0);
    REQUIRE(layer->GetEffectCount() == r.body["marks"].get<int>());
    int prevEnd = 0;
    for (int i = 0; i < layer->GetEffectCount(); ++i) {
        Effect* e = layer->GetEffect(i);
        CHECK(e->GetStartTimeMS() % 25 == 0);
        CHECK(e->GetEndTimeMS() > e->GetStartTimeMS());
        CHECK(e->GetStartTimeMS() >= prevEnd);
        prevEnd = e->GetEndTimeMS();
    }
    REQUIRE(f.Run("undo").code == 200);
    CHECK(f.Describe() == before);
    CHECK(f.se.GetElement("Beats") == nullptr);
    REQUIRE(f.Run("redo").code == 200);
    CHECK(f.se.GetElement("Beats") != nullptr);
}

TEST_CASE("addAnalysisTimingTrack saves onsets and highlights in a window", "[automation][audio]") {
    AudioFixture f;
    auto on = f.Run("addAnalysisTimingTrack", { { "name", "Hits" }, { "what", "onsets" }, { "start", 2000 }, { "end", 6000 } });
    INFO(on.body.dump());
    REQUIRE(on.code == 200);
    EffectLayer* layer = f.se.GetElement("Hits")->GetEffectLayer(0);
    REQUIRE(layer->GetEffectCount() >= 6);
    for (int i = 0; i < layer->GetEffectCount(); ++i) {
        CHECK(layer->GetEffect(i)->GetStartTimeMS() >= 2000 - 25);
        CHECK(layer->GetEffect(i)->GetStartTimeMS() <= 6000);
    }

    auto hi = f.Run("addAnalysisTimingTrack", { { "name", "Highlights" }, { "what", "highlights" }, { "maxHighlights", 4 } });
    INFO(hi.body.dump());
    REQUIRE(hi.code == 200);
    layer = f.se.GetElement("Highlights")->GetEffectLayer(0);
    REQUIRE(layer->GetEffectCount() >= 2);
    CHECK(layer->GetEffectCount() <= 4);
    bool labelled = false;
    for (int i = 0; i < layer->GetEffectCount(); ++i) {
        const std::string label = layer->GetEffect(i)->GetEffectName();
        labelled = labelled || label == "rise" || label == "drop" || label == "peak" || label == "onset";
    }
    CHECK(labelled);
}

TEST_CASE("addAnalysisTimingTrack won't overwrite unless asked", "[automation][audio]") {
    AudioFixture f;
    f.AddTimingRow("Beats");
    f.Seed("Beats", 0, "keep", 100, 200);
    const std::string before = f.Describe();
    const auto undo = f.Undoable();
    auto r = f.Run("addAnalysisTimingTrack", { { "name", "Beats" }, { "what", "beats" } });
    f.RequireNoChange(r, before, undo);
    CHECK(r.code == 409);

    auto u = f.Run("addAnalysisTimingTrack", { { "name", "Beats" }, { "what", "beats" }, { "ifExists", "unique" } });
    REQUIRE(u.code == 200);
    CHECK(u.body["track"] == "Beats-1");

    auto rep = f.Run("addAnalysisTimingTrack", { { "name", "Beats" }, { "what", "beats" }, { "ifExists", "replace" } });
    REQUIRE(rep.code == 200);
    CHECK(Layers0(f, "Beats") == (size_t)rep.body["marks"].get<int>());
}

TEST_CASE("addAnalysisTimingTrack refuses what it cannot do", "[automation][audio]") {
    AudioFixture f;
    const std::string before = f.Describe();
    const auto undo = f.Undoable();
    CHECK(f.Run("addAnalysisTimingTrack", { { "name", "X" }, { "what", "melody" } }).code == 400);
    CHECK(f.Run("addAnalysisTimingTrack", { { "what", "beats" } }).code == 400);
    CHECK(f.Run("addAnalysisTimingTrack", { { "name", "X" } }).code == 400);
    // Nothing found: a window with no clicks in it.
    auto none = f.Run("addAnalysisTimingTrack", { { "name", "X" }, { "what", "onsets" }, { "start", 10500 }, { "end", 10520 } });
    f.RequireNoChange(none, before, undo);
    CHECK(none.code == 409);

    f.host.collabClient = true;
    auto collab = f.Run("addAnalysisTimingTrack", { { "name", "X" }, { "what", "beats" } });
    f.RequireNoChange(collab, before, undo);
    CHECK(collab.code == 409);
    f.host.collabClient = false;

    f.host.requireConsent = true;
    f.host.canPrompt = false;
    auto gated = f.Run("addAnalysisTimingTrack", { { "name", "X" }, { "what", "beats" } });
    CHECK(gated.code >= 400);
    CHECK(f.Describe() == before);
}

TEST_CASE("addAnalysisTimingTrack with no audio changes nothing", "[automation][audio]") {
    AudioFixture f(false);
    const std::string before = f.Describe();
    auto r = f.Run("addAnalysisTimingTrack", { { "name", "X" }, { "what", "beats" } });
    CHECK(r.code == 503);
    CHECK(f.Describe() == before);
}

TEST_CASE("getAudioFeatures highlights: strong beats in a quiet passage don't outrank the loud section", "[automation][audio]") {
    // Clicks as strong as the loud section's edges (onset strength is only
    // relative to the track's strongest onset, and decoders differ).
    AudioFixture f(true, 20.0, 1.0);
    auto r = f.Run("getAudioFeatures", { { "include", { "highlights" } }, { "maxHighlights", 4 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    for (const auto& x : r.body["highlights"]) {
        const long long ms = x["ms"].get<long long>();
        CHECK(ms >= 9800);
        CHECK(ms <= 12300);
    }
}
