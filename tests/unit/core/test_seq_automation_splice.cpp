// setSequenceDuration, spliceSequence and the audio-track commands
// (SeqAutomationSplice.cpp) and SetSequenceSettingsCommand.

#include "test_seq_automation_common.h"

#include "render/SequenceElementCommands.h"
#include "render/SequenceFile.h"
#include "render/SongStructureManager.h"
#include "collab/CollabRoles.h"

#include <cstdint>
#include <memory>

using namespace seqauto_test;

namespace {

struct CountingObserver : ICommandObserver {
    int applied = 0;
    void OnCommandApplied(const SequenceCommand&, const SequenceCommand&) override { ++applied; }
};

// A minimal 16-bit mono PCM WAV file.
std::string Wav(int ms = 500) {
    const uint32_t rate = 8000;
    const uint32_t samples = rate * (uint32_t)ms / 1000;
    const uint32_t dataBytes = samples * 2;
    std::string s;
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) s.push_back((char)((v >> (8 * i)) & 0xff)); };
    auto u16 = [&](uint16_t v) { s.push_back((char)(v & 0xff)); s.push_back((char)(v >> 8)); };
    s += "RIFF"; u32(36 + dataBytes); s += "WAVEfmt "; u32(16); u16(1); u16(1); u32(rate); u32(rate * 2); u16(2); u16(16);
    s += "data"; u32(dataBytes);
    for (uint32_t i = 0; i < samples; ++i) u16((uint16_t)((i % 40) < 20 ? 3000 : (uint16_t)-3000));
    return s;
}

struct SpliceFixture : AutoFixture {
    explicit SpliceFixture(int durationMS = 10000) {
        ctx._sequenceFile = std::make_unique<SequenceFile>(show.dir.File("Test.xsq"), 25);
        ctx._sequenceFile->SetSequenceDurationMS(durationMS);
        host.durationMS = durationMS;
    }
    SequenceFile& File() { return *ctx._sequenceFile; }
    int Duration() { return File().GetSequenceDurationMS(); }

    // Everything the commands change: effects and marks (with ids), the
    // duration, tags, song structure and the alternate tracks.
    std::string Full() {
        std::string s = Describe();
        s += "\nduration=" + std::to_string(Duration());
        for (int t = 0; t < SequenceElements::TagCount; ++t) s += " tag" + std::to_string(t) + "=" + std::to_string(se.GetTagPosition(t));
        for (const auto& v : se.GetSongStructureManager().GetViews()) {
            s += "\nview " + v.name + ":";
            for (const auto& r : v.regions) s += " [" + r.name + " " + std::to_string(r.startTimeMS) + "-" + std::to_string(r.endTimeMS) + "]";
        }
        for (int i = 0; i < File().GetAltTrackCount(); ++i) {
            s += "\ntrack " + File().GetAltTrack(i).path + "|" + File().GetAltTrack(i).shortname;
        }
        return s;
    }
    void Regions(const std::vector<SongStructureRegion>& regions) {
        SeqMutationGuard::Scope setup;
        SongStructureView v("Main");
        v.regions = regions;
        v.nextId = (int)regions.size() + 1;
        se.GetSongStructureManager().ReplaceViews({ v });
    }
    void Tag(int t, int pos) {
        SeqMutationGuard::Scope setup;
        se.SetTagPosition(t, pos);
    }
    Effect* Mark(const std::string& track, int start, int end, const std::string& label = "m") {
        SeqMutationGuard::Scope setup;
        Element* el = se.GetElement(track);
        REQUIRE(el != nullptr);
        Effect* e = el->GetEffectLayer(0)->AddEffect(0, label, "", "", start, end, 0, false);
        REQUIRE(e != nullptr);
        return e;
    }
    void Lock(Effect* e) {
        SeqMutationGuard::Scope setup;
        e->SetLocked(true);
    }
    size_t Steps() { return Undo().GetUndoStepCount(); }
    void NoChange(const SeqAutomationResult& r, const std::string& before, const UndoState& undoBefore) {
        INFO(r.body.dump());
        REQUIRE(r.code >= 400);
        REQUIRE(r.body.value("worked", true) == false);
        REQUIRE(Full() == before);
        REQUIRE(Undoable() == undoBefore);
    }
};

std::string Times(const Effect* e) {
    return std::to_string(e->GetStartTimeMS()) + "-" + std::to_string(e->GetEndTimeMS());
}

std::vector<std::string> LayerTimes(SequenceElements& se, const std::string& row, int layer = 0) {
    std::vector<std::string> out;
    EffectLayer* l = se.GetElement(row)->GetEffectLayer(layer);
    for (int i = 0; i < l->GetEffectCount(); ++i) out.push_back(Times(l->GetEffect(i)));
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) { return std::strtol(a.c_str(), nullptr, 10) < std::strtol(b.c_str(), nullptr, 10); });
    return out;
}

} // namespace

TEST_CASE("setSequenceDuration grows the sequence as one undoable step", "[automation][splice]") {
    SpliceFixture f;
    const std::string before = f.Full();
    const size_t steps = f.Steps();
    auto r = f.Run("setSequenceDuration", { { "ms", 15010 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.Duration() == 15000); // snapped to the 25 ms frame
    CHECK(f.se.GetSequenceEnd() == 15000);
    CHECK(f.ctx.GetSeqData().NumFrames() == 600);
    CHECK(f.Steps() == steps + 1);
    CHECK(r.body["undo"] == "Change Sequence Duration");
    const std::string after = f.Full();

    REQUIRE(f.Run("undo").code == 200);
    CHECK(f.Full() == before);
    CHECK(f.ctx.GetSeqData().NumFrames() == 400);
    REQUIRE(f.Run("redo").code == 200);
    CHECK(f.Full() == after);
}

TEST_CASE("setSequenceDuration refuses to drop effects past the new end unless told", "[automation][splice]") {
    SpliceFixture f;
    Effect* spanning = f.Seed("Grid", 0, "On", 8000, 9500);
    f.Seed("Line", 0, "On", 9200, 9800);
    f.AddTimingRow("Beats");
    f.Mark("Beats", 9500, 9900);
    f.Seed("Line", 0, "On", 1000, 2000);
    const std::string before = f.Full();
    const auto undoBefore = f.Undoable();

    auto r = f.Run("setSequenceDuration", { { "ms", 9000 } });
    INFO(r.body.dump());
    f.NoChange(r, before, undoBefore);
    CHECK(r.code == 409);
    CHECK(r.body["pastEnd"] == 2);
    CHECK(r.body["overEnd"] == 1);

    SECTION("clip deletes and trims") {
        auto c = f.Run("setSequenceDuration", { { "ms", 9000 }, { "clip", true } });
        INFO(c.body.dump());
        REQUIRE(c.code == 200);
        CHECK(f.Duration() == 9000);
        CHECK(Times(spanning) == "8000-9000");
        CHECK(LayerTimes(f.se, "Line") == std::vector<std::string>{ "1000-2000" });
        CHECK(f.se.GetElement("Beats")->GetEffectLayer(0)->GetEffectCount() == 0);
        CHECK(c.body["clipped"]["deleted"] == 2);
        CHECK(c.body["clipped"]["trimmed"] == 1);
        REQUIRE(f.Run("undo").code == 200);
        CHECK(f.Full() == before);
    }
    SECTION("keepEffects leaves them, as Sequence Settings does") {
        auto k = f.Run("setSequenceDuration", { { "ms", 9000 }, { "keepEffects", true } });
        REQUIRE(k.code == 200);
        CHECK(f.Duration() == 9000);
        CHECK(Times(spanning) == "8000-9500");
        CHECK(k.body["keptPastEnd"] == 3);
    }
    SECTION("a locked effect blocks clip without includeLocked") {
        f.Lock(spanning);
        const std::string locked = f.Full();
        auto l = f.Run("setSequenceDuration", { { "ms", 9000 }, { "clip", true } });
        INFO(l.body.dump());
        CHECK(l.code == 409);
        CHECK(l.body["locked"].size() == 1);
        CHECK(f.Full() == locked);
        auto ok = f.Run("setSequenceDuration", { { "ms", 9000 }, { "clip", true }, { "includeLocked", true } });
        REQUIRE(ok.code == 200);
        CHECK(Times(spanning) == "8000-9000");
        CHECK(spanning->IsLocked());
    }
}

TEST_CASE("setSequenceDuration is refused for a sequence with audio, on a client and while locked", "[automation][splice]") {
    SpliceFixture f;
    const std::string before = f.Full();
    const auto undoBefore = f.Undoable();

    f.File().SetSequenceType("Media");
    auto m = f.Run("setSequenceDuration", { { "ms", 12000 } });
    f.NoChange(m, before, undoBefore);
    f.File().SetSequenceType("Animation");

    f.host.collabClient = true;
    auto c = f.Run("setSequenceDuration", { { "ms", 12000 } });
    f.NoChange(c, before, undoBefore);
    CHECK(c.code == 409);
    f.host.collabClient = false;

    f.ctx.SetSequenceSettingsLock(true, "the layout is being edited live");
    auto l = f.Run("setSequenceDuration", { { "ms", 12000 } });
    f.NoChange(l, before, undoBefore);
    CHECK(l.code == 409);
    CHECK(l.body["msg"].get<std::string>().find("the layout is being edited live") != std::string::npos);
    auto s = f.Run("spliceSequence", { { "insert", { { "at", 0 }, { "ms", 1000 } } } });
    f.NoChange(s, before, undoBefore);
    f.ctx.SetSequenceSettingsLock(false);

    f.ctx.abortSucceeds = false;
    auto a = f.Run("setSequenceDuration", { { "ms", 12000 } });
    f.NoChange(a, before, undoBefore);
    CHECK(a.code == 503);
}

TEST_CASE("spliceSequence cuts a range out of every row, track, tag and section", "[automation][splice]") {
    SpliceFixture f;
    Effect* a = f.Seed("Grid", 0, "On", 0, 1000);
    Effect* b = f.Seed("Grid", 0, "On", 1500, 2500);
    f.Seed("Grid", 0, "On", 2500, 3500);
    Effect* d = f.Seed("Grid", 0, "On", 3500, 5000);
    Effect* fx = f.Seed("Grid", 0, "On", 6000, 7000);
    Effect* e = f.Seed("Grid", 1, "On", 1000, 6000);
    Effect* top = f.Seed("Grid/Top", 0, "On", 4000, 4500);
    f.AddTimingRow("Lyrics");
    Effect* m1 = f.Mark("Lyrics", 0, 2000, "one");
    f.Mark("Lyrics", 2000, 4000, "two");
    Effect* m3 = f.Mark("Lyrics", 4000, 6000, "three");
    f.Tag(0, 3000);
    f.Tag(1, 5000);
    f.Regions({ { 1, 0, 2000, "Intro", 0 }, { 2, 2000, 5000, "Verse", 0 }, { 3, 5000, 10000, "Chorus", 0 } });
    const std::string before = f.Full();
    const size_t steps = f.Steps();

    auto r = f.Run("spliceSequence", { { "cuts", json::array({ { { "start", 2000 }, { "end", 4000 } } }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.Steps() == steps + 1);
    CHECK(f.Duration() == 8000);
    CHECK(Times(a) == "0-1000");
    CHECK(Times(b) == "1500-2000");
    CHECK(Times(d) == "2000-3000");
    CHECK(Times(fx) == "4000-5000");
    CHECK(Times(e) == "1000-4000");
    CHECK(Times(top) == "2000-2500");
    CHECK(f.se.GetElement("Grid")->GetEffectLayer(0)->GetEffectCount() == 4);
    CHECK(Times(m1) == "0-2000");
    CHECK(Times(m3) == "2000-4000");
    CHECK(f.se.GetElement("Lyrics")->GetEffectLayer(0)->GetEffectCount() == 2);
    CHECK(f.se.GetTagPosition(0) == 2000);
    CHECK(f.se.GetTagPosition(1) == 3000);
    const auto& regions = f.se.GetSongStructureManager().GetViews()[0].regions;
    REQUIRE(regions.size() == 3);
    CHECK(regions[1].startTimeMS == 2000);
    CHECK(regions[1].endTimeMS == 3000);
    CHECK(regions[2].endTimeMS == 8000);
    CHECK(r.body["effects"]["deleted"] == 1);
    CHECK(r.body["marks"]["deleted"] == 1);
    const std::string after = f.Full();

    REQUIRE(f.Run("undo").code == 200);
    CHECK(f.Full() == before);
    REQUIRE(f.Run("redo").code == 200);
    CHECK(f.Full() == after);
}

TEST_CASE("spliceSequence takes several cuts at once", "[automation][splice]") {
    SpliceFixture f;
    Effect* x = f.Seed("Line", 0, "On", 5000, 6000);
    auto r = f.Run("spliceSequence", { { "cuts", json::array({ { { "start", 3000 }, { "end", 4000 } }, { { "start", 0 }, { "end", 1000 } } }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(Times(x) == "3000-4000");
    CHECK(f.Duration() == 8000);

    auto overlap = f.Run("spliceSequence", { { "cuts", json::array({ { { "start", 0 }, { "end", 2000 } }, { { "start", 1000 }, { "end", 3000 } } }) } });
    CHECK(overlap.code == 400);
    auto past = f.Run("spliceSequence", { { "cuts", json::array({ { { "start", 7000 }, { "end", 9000 } } }) } });
    CHECK(past.code == 400);
}

TEST_CASE("spliceSequence inserts space, splitting or stretching what spans it", "[automation][splice]") {
    SpliceFixture f;
    Effect* across = f.Seed("Grid", 0, "On", 1000, 3000);
    Effect* at = f.Seed("Line", 0, "On", 2000, 2500);
    Effect* beforeIt = f.Seed("Line", 0, "On", 500, 2000);
    f.AddTimingRow("Beats");
    Effect* mark = f.Mark("Beats", 1500, 2500);
    f.Tag(2, 2000);
    f.Regions({ { 1, 0, 2000, "Intro", 0 }, { 2, 2000, 10000, "Rest", 0 } });
    const std::string before = f.Full();

    SECTION("split") {
        auto r = f.Run("spliceSequence", { { "insert", { { "at", 2000 }, { "ms", 1000 } } } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        CHECK(f.Duration() == 11000);
        CHECK(LayerTimes(f.se, "Grid") == std::vector<std::string>{ "1000-2000", "3000-4000" });
        CHECK(Times(at) == "3000-3500");
        CHECK(Times(beforeIt) == "500-2000");
        CHECK(LayerTimes(f.se, "Beats") == std::vector<std::string>{ "1500-2000", "3000-3500" });
        CHECK(f.se.GetTagPosition(2) == 3000);
        const auto& regions = f.se.GetSongStructureManager().GetViews()[0].regions;
        CHECK(regions[0].endTimeMS == 3000); // the section ending at the point stretches
        CHECK(regions[1].startTimeMS == 3000);
        CHECK(regions[1].endTimeMS == 11000);
        CHECK(r.body["effects"]["split"] == 1);
        CHECK(r.body["marks"]["split"] == 1);
        REQUIRE(f.Run("undo").code == 200);
        CHECK(f.Full() == before);
    }
    SECTION("stretch") {
        auto r = f.Run("spliceSequence", { { "insert", { { "at", 2000 }, { "ms", 1000 } } }, { "spanning", "stretch" } });
        REQUIRE(r.code == 200);
        CHECK(Times(across) == "1000-4000");
        CHECK(Times(mark) == "1500-3500");
        CHECK(f.se.GetElement("Grid")->GetEffectLayer(0)->GetEffectCount() == 1);
    }
}

TEST_CASE("spliceSequence refuses to change locked effects unless includeLocked", "[automation][splice]") {
    SpliceFixture f;
    Effect* early = f.Seed("Grid", 0, "On", 0, 1000);
    Effect* late = f.Seed("Grid", 0, "On", 5000, 6000);
    f.Lock(early); // before the cut: untouched, so it doesn't block
    f.Lock(late);
    const std::string before = f.Full();
    const auto undoBefore = f.Undoable();
    json cut = { { "cuts", json::array({ { { "start", 2000 }, { "end", 3000 } } }) } };

    auto r = f.Run("spliceSequence", cut);
    INFO(r.body.dump());
    f.NoChange(r, before, undoBefore);
    CHECK(r.code == 409);
    REQUIRE(r.body["locked"].size() == 1);
    CHECK(r.body["locked"][0] == Uid(late));

    cut["includeLocked"] = true;
    auto ok = f.Run("spliceSequence", cut);
    REQUIRE(ok.code == 200);
    CHECK(Times(late) == "4000-5000");
    CHECK(late->IsLocked());
    REQUIRE(f.Run("undo").code == 200);
    CHECK(f.Full() == before);
}

TEST_CASE("spliceSequence skips fixed-interval timing tracks", "[automation][splice]") {
    SpliceFixture f;
    TimingElement* t = f.AddTimingRow("Fixed");
    {
        SeqMutationGuard::Scope setup;
        t->SetFixedTiming(1000);
    }
    Effect* mark = f.Mark("Fixed", 5000, 6000);
    auto r = f.Run("spliceSequence", { { "cuts", json::array({ { { "start", 0 }, { "end", 1000 } } }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(Times(mark) == "5000-6000");
    CHECK(r.body["fixedTimingTracks"] == json::array({ "Fixed" }));
}

TEST_CASE("spliceSequence won't move a sequence's music unless the audio was edited", "[automation][splice]") {
    SpliceFixture f;
    f.Seed("Grid", 0, "On", 3000, 4000);
    f.File().SetSequenceType("Media");
    const std::string before = f.Full();
    const auto undoBefore = f.Undoable();
    json ins = { { "insert", { { "at", 1000 }, { "ms", 500 } } } };
    auto r = f.Run("spliceSequence", ins);
    f.NoChange(r, before, undoBefore);
    CHECK(r.code == 409);
    ins["audioEdited"] = true;
    auto ok = f.Run("spliceSequence", ins);
    REQUIRE(ok.code == 200);
    CHECK(f.Duration() == 10500);
}

TEST_CASE("a splice is published once; a refused one never", "[automation][splice]") {
    SpliceFixture f;
    f.Seed("Grid", 0, "On", 3000, 4000);
    f.Seed("Line", 0, "On", 3000, 4000);
    CountingObserver obs;
    f.se.GetCommandExecutor().AddObserver(&obs);
    auto r = f.Run("spliceSequence", { { "insert", { { "at", 1000 }, { "ms", 500 } } } });
    REQUIRE(r.code == 200);
    CHECK(obs.applied == 1);

    // The whole-sequence step can't be taken in a session limited to rows:
    // aborted before it is published.
    SeqAutomationSessions table;
    f.host.sessions = &table;
    f.host.requireConsent = true;
    auto req = f.Run("requestEditSession", { { "client", "Claude" }, { "purpose", "test" }, { "rows", json::array({ "Grid" }) } });
    REQUIRE(req.code == 200);
    REQUIRE(table.Approve(req.body["request"].get<std::string>(), f.host.now));
    const std::string token = f.Run("getEditSession", { { "request", req.body["request"] } }).body["session"];
    obs.applied = 0;
    const std::string before = f.Full();
    const auto undoBefore = f.Undoable();
    auto limited = f.Run("spliceSequence", { { "session", token }, { "insert", { { "at", 1000 }, { "ms", 500 } } } });
    INFO(limited.body.dump());
    f.NoChange(limited, before, undoBefore);
    CHECK(limited.code == 409);
    CHECK(limited.body["msg"].get<std::string>().find("whole sequence") != std::string::npos);
    CHECK(obs.applied == 0);
    auto dur = f.Run("setSequenceDuration", { { "session", token }, { "ms", 20000 } });
    f.NoChange(dur, before, undoBefore);
    CHECK(obs.applied == 0);
    f.se.GetCommandExecutor().RemoveObserver(&obs);
}

TEST_CASE("spliceSequence is refused on a collaboration client", "[automation][splice]") {
    SpliceFixture f;
    f.Seed("Grid", 0, "On", 3000, 4000);
    f.host.collabClient = true;
    const std::string before = f.Full();
    const auto undoBefore = f.Undoable();
    auto r = f.Run("spliceSequence", { { "insert", { { "at", 1000 }, { "ms", 500 } } } });
    f.NoChange(r, before, undoBefore);
    CHECK(r.code == 409);
}

TEST_CASE("SetSequenceSettingsCommand serializes for collaborators", "[automation][splice][collab]") {
    SetSequenceSettingsCommand cmd(12000, std::vector<AltTrackSetting>{ { "/a/b.wav", "Drums" }, { "/a/c.wav", "" } });
    auto back = CommandFromJson(cmd.ToJson());
    REQUIRE(back != nullptr);
    REQUIRE(back->Type() == CommandType::SetSequenceSettings);
    const auto& b = static_cast<const SetSequenceSettingsCommand&>(*back);
    CHECK(b.GetDurationMS() == 12000);
    REQUIRE(b.GetAltTracks().has_value());
    CHECK(*b.GetAltTracks() == *cmd.GetAltTracks());
    CHECK(back->ToJson() == cmd.ToJson());
    SetSequenceSettingsCommand durOnly(5000, std::nullopt);
    auto d = CommandFromJson(durOnly.ToJson());
    REQUIRE(d != nullptr);
    CHECK(!static_cast<const SetSequenceSettingsCommand&>(*d).GetAltTracks().has_value());
    CHECK(Collab::CommandRows(cmd).empty()); // a whole-sequence edit
    CHECK(UndoManager::CommandNeedsRenderStopped(cmd));

    // A collaborator applying it gets the same length.
    SpliceFixture f;
    auto inverse = SetSequenceSettingsCommand(9000, std::nullopt).Apply(f.se);
    REQUIRE(inverse != nullptr);
    CHECK(f.Duration() == 9000);
    REQUIRE(inverse->Apply(f.se) != nullptr);
    CHECK(f.Duration() == 10000);
}

TEST_CASE("audio tracks: add, rename and remove keep their users in step", "[automation][splice][audio]") {
    SpliceFixture f;
    const std::string drums = f.show.dir.Write("drums.wav", Wav());
    const std::string bass = f.show.dir.Write("bass.wav", Wav());
    const size_t stepsBefore = f.Steps();

    auto add = f.Run("addAudioTrack", { { "file", drums }, { "name", "Drums" } });
    INFO(add.body.dump());
    REQUIRE(add.code == 200);
    REQUIRE(f.File().GetAltTrackCount() == 1);
    CHECK(f.File().GetAltTrackDisplayName(0) == "Drums");
    CHECK(f.File().GetAltTrackMedia(0) != nullptr);
    REQUIRE(f.Run("addAudioTrack", { { "file", bass } }).code == 200);
    CHECK(f.File().GetAltTrackDisplayName(1) == "Track2");

    Effect* vu = f.Seed("Grid", 0, "VU Meter", 0, 1000, "E_CHOICE_VUMeter_AudioTrack=Drums");
    Effect* curve = f.Seed("Line", 0, "On", 0, 1000, "E_VALUECURVE_On_Transparency=Active=TRUE|Id=ID_VALUECURVE_On_Transparency|Type=Audio|Min=0.00|Max=100.00|AT=Drums|");
    Effect* stem2 = f.Seed("Line", 0, "On", 2000, 3000, "E_CHOICE_VUMeter_AudioTrack=Track2");

    auto list = f.Run("getAudioTracks");
    REQUIRE(list.code == 200);
    REQUIRE(list.body["tracks"].size() == 2);
    CHECK(list.body["tracks"][0]["usedBy"].size() == 2);
    CHECK(list.body["tracks"][1]["usedBy"][0]["uid"] == Uid(stem2));

    auto dup = f.Run("renameAudioTrack", { { "name", "Drums" }, { "newName", "Track2" } });
    CHECK(dup.code == 409);
    CHECK(f.Run("renameAudioTrack", { { "name", "Drums" }, { "newName", "main" } }).code == 400);

    const std::string beforeRename = f.Full();
    auto ren = f.Run("renameAudioTrack", { { "name", "Drums" }, { "newName", "Kit" } });
    INFO(ren.body.dump());
    REQUIRE(ren.code == 200);
    CHECK(f.File().GetAltTrackDisplayName(0) == "Kit");
    CHECK(vu->GetSettings().Get("E_CHOICE_VUMeter_AudioTrack", "") == "Kit");
    CHECK(curve->GetSettings().Get("E_VALUECURVE_On_Transparency", "").find("|AT=Kit|") != std::string::npos);
    CHECK(ren.body["effectsUpdated"] == 2);
    REQUIRE(f.Run("undo").code == 200);
    CHECK(f.Full() == beforeRename);

    // Removing Drums renumbers Track2 to Track1; its user follows. Drums'
    // own users block the removal until force.
    auto blocked = f.Run("removeAudioTrack", { { "name", "Drums" } });
    INFO(blocked.body.dump());
    CHECK(blocked.code == 409);
    CHECK(f.Full() == beforeRename);
    auto forced = f.Run("removeAudioTrack", { { "name", "Drums" }, { "force", true } });
    INFO(forced.body.dump());
    REQUIRE(forced.code == 200);
    REQUIRE(f.File().GetAltTrackCount() == 1);
    CHECK(f.File().GetAltTrackDisplayName(0) == "Track1");
    CHECK(stem2->GetSettings().Get("E_CHOICE_VUMeter_AudioTrack", "") == "Track1");
    CHECK(vu->GetSettings().Get("E_CHOICE_VUMeter_AudioTrack", "") == "Main");
    CHECK(curve->GetSettings().Get("E_VALUECURVE_On_Transparency", "").find("AT=") == std::string::npos);
    REQUIRE(f.Run("undo").code == 200);
    CHECK(f.Full() == beforeRename);
    CHECK(f.File().GetAltTrackMedia(0) != nullptr);

    // Undo back past the adds.
    while (f.Steps() > stepsBefore) REQUIRE(f.Run("undo").code == 200);
    CHECK(f.File().GetAltTrackCount() == 0);
    CHECK(f.Duration() == 10000);
}

TEST_CASE("audio tracks: remote callers stay in the show, sessions and locks refuse", "[automation][splice][audio]") {
    SpliceFixture f;
    TempDir outside;
    const std::string elsewhere = outside.Write("x.wav", Wav());
    f.show.dir.Write("in.wav", Wav());
    AutomationCaller remote;
    remote.kind = AutomationCaller::Kind::Remote;
    remote.id = "host:10.0.0.9";
    f.host.SetCaller(remote);
    const std::string before = f.Full();
    const auto undoBefore = f.Undoable();

    auto r = f.Run("addAudioTrack", { { "file", elsewhere } });
    f.NoChange(r, before, undoBefore);
    CHECK(r.code == 403);
    auto rel = f.Run("addAudioTrack", { { "file", "in.wav" } });
    INFO(rel.body.dump());
    REQUIRE(rel.code == 200);
    CHECK(f.File().GetAltTrackCount() == 1);
    f.host.SetCaller({});

    struct Gate : ICommandGate {
        bool AllowCommand(const SequenceCommand&, std::string&) override { return true; }
    } gate;
    f.se.GetCommandExecutor().SetGate(&gate);
    const std::string mid = f.Full();
    const auto undoMid = f.Undoable();
    auto inSession = f.Run("addAudioTrack", { { "file", elsewhere } });
    f.NoChange(inSession, mid, undoMid);
    CHECK(inSession.code == 409);
    f.se.GetCommandExecutor().SetGate(nullptr);

    f.ctx.SetSequenceSettingsLock(true, "live layout");
    auto locked = f.Run("removeAudioTrack", { { "name", "Track1" } });
    f.NoChange(locked, mid, undoMid);
    f.ctx.SetSequenceSettingsLock(false);
    f.host.collabClient = true;
    auto client = f.Run("renameAudioTrack", { { "name", "Track1" }, { "newName", "X" } });
    f.NoChange(client, mid, undoMid);
    f.host.collabClient = false;
}
