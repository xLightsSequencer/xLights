#include "test_seq_automation_common.h"

#include "lyrics/PhonemeDictionary.h"
#include "support/TempDir.h"

#include <filesystem>

// Timing-track automation commands (phase 1).

using namespace seqauto_test;

namespace {

json Mark(int s, int e, const std::string& label = "") {
    return { { "start", s }, { "end", e }, { "label", label } };
}

std::string DictDir() {
    return (std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path() / "resources" / "dictionaries").string();
}

PhonemeDictionary& Dictionary() {
    static PhonemeDictionary d = [] {
        PhonemeDictionary p;
        p.LoadDictionaries({ DictDir() });
        return p;
    }();
    return d;
}

size_t UndoDepth(AutoFixture& f) {
    size_t n = 0;
    while (f.Undo().CanUndo()) {
        f.Undo().UndoLastStep();
        ++n;
    }
    return n;
}

// The command made exactly one undo step and undoing it restores `before`.
void RequireOneUndoStep(AutoFixture& f, const std::string& before, const std::string& label) {
    REQUIRE(f.Undo().CanUndo());
    REQUIRE(f.Undo().GetUndoString() == "Undo: " + label);
    REQUIRE(f.Undo().UndoLastStep());
    REQUIRE(f.Describe() == before);
    REQUIRE_FALSE(f.Undo().CanUndo());
}

} // namespace

TEST_CASE("Timing: getTimingTracks and getTimingMarks report tracks, layers and marks", "[automation][timing]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    f.Seed("Beats", 0, "1", 0, 500);
    f.Seed("Beats", 0, "2", 500, 1000);
    f.AddTimingRow("Lyrics", 3);
    Effect* phrase = f.Seed("Lyrics", 0, "Hello world", 0, 2000);
    f.Seed("Lyrics", 1, "Hello", 0, 1000);
    f.se.GetTimingElement(0)->SetFixedTiming(0);

    auto r = f.Run("getTimingTracks");
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    const json& tracks = r.body["tracks"];
    REQUIRE(tracks.size() == 2);
    REQUIRE(tracks[0]["name"] == "Beats");
    REQUIRE(tracks[0]["layers"] == 1);
    REQUIRE(tracks[0]["marks"] == json::array({ 2 }));
    REQUIRE(tracks[0]["fixed"] == 0);
    REQUIRE(tracks[0]["lyrics"] == false);
    REQUIRE(tracks[1]["name"] == "Lyrics");
    REQUIRE(tracks[1]["lyrics"] == true);
    REQUIRE(tracks[1]["marks"] == json::array({ 1, 1, 0 }));

    auto m = f.Run("getTimingMarks", { { "track", "Beats" } });
    REQUIRE(m.code == 200);
    REQUIRE(m.body["layers"].size() == 1);
    REQUIRE(m.body["layers"][0].size() == 2);
    REQUIRE(m.body["layers"][0][1]["label"] == "2");
    REQUIRE(m.body["layers"][0][1]["start"] == 500);

    auto l = f.Run("getTimingMarks", { { "track", "Lyrics" }, { "layer", 1 } });
    REQUIRE(l.code == 200);
    REQUIRE(l.body["layers"].size() == 1);
    REQUIRE(l.body["layerIndexes"] == json::array({ 1 }));
    REQUIRE(l.body["layers"][0][0]["label"] == "Hello");

    auto w = f.Run("getTimingMarks", { { "track", "Beats" }, { "start", 600 }, { "end", 900 } });
    REQUIRE(w.body["layers"][0].size() == 1);
    REQUIRE(w.body["layers"][0][0]["label"] == "2");

    auto uid = f.Run("getEffect", { { "uid", Uid(phrase) } });
    REQUIRE(uid.body["effect"]["row"] == "Lyrics");

    SECTION("errors") {
        REQUIRE(f.Run("getTimingMarks", { { "track", "Nope" } }).code == 404);
        REQUIRE(f.Run("getTimingMarks", { { "track", "Grid" } }).code == 404);
        REQUIRE(f.Run("getTimingMarks", { { "track", "Beats" }, { "layer", 5 } }).code == 404);
        REQUIRE(f.Run("getTimingMarks").code == 400);
    }
}

TEST_CASE("Timing: addTimingTrack creates a track with marks as one undo step", "[automation][timing]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    const std::string before = f.Describe();

    auto r = f.Run("addTimingTrack", { { "name", "Bars" }, { "marks", json::array({ Mark(0, 1000, "1"), Mark(1000, 2010, "2") }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["track"] == "Bars");
    REQUIRE(r.body["created"] == true);
    REQUIRE(r.body["layers"] == json::array({ 2 }));
    REQUIRE(r.body["undo"] == "Add Timing Track");
    REQUIRE(f.host.lastRowsChanged);

    auto m = f.Run("getTimingMarks", { { "track", "Bars" } });
    REQUIRE(m.body["layers"][0][1]["end"] == 2000); // snapped to the 25 ms grid
    // timing tracks sit after existing ones
    auto t = f.Run("getTimingTracks");
    REQUIRE(t.body["tracks"][1]["name"] == "Bars");

    SECTION("uids resolve via getEffect") {
        auto e = f.Run("getEffect", { { "uid", m.body["layers"][0][0]["uid"] } });
        REQUIRE(e.code == 200);
        REQUIRE(e.body["effect"]["name"] == "1");
        REQUIRE(e.body["effect"]["row"] == "Bars");
    }
    SECTION("one undo step") {
        RequireOneUndoStep(f, before, "Add Timing Track");
    }
}

TEST_CASE("Timing: addTimingTrack lyrics, layerMarks, label, index and snap options", "[automation][timing]") {
    AutoFixture f;
    f.AddTimingRow("Beats");

    auto lyr = f.Run("addTimingTrack", { { "name", "Lyr" }, { "lyrics", true }, { "layers", 1 },
                                         { "layerMarks", json::array({ json::array({ Mark(0, 100, "a") }) }) }, { "label", "Make Lyrics" }, { "index", 0 } });
    INFO(lyr.body.dump());
    REQUIRE(lyr.code == 200);
    REQUIRE(lyr.body["layers"] == json::array({ 1, 0, 0 }));
    REQUIRE(lyr.body["undo"] == "Make Lyrics");
    auto t = f.Run("getTimingTracks");
    REQUIRE(t.body["tracks"][0]["name"] == "Lyr");
    REQUIRE(t.body["tracks"][0]["lyrics"] == true);

    auto multi = f.Run("addTimingTrack", { { "name", "Multi" },
                                           { "layerMarks", json::array({ json::array({ Mark(0, 100) }), json::array({ Mark(10, 60) }) }) },
                                           { "snap", false } });
    REQUIRE(multi.code == 200);
    REQUIRE(multi.body["layers"] == json::array({ 1, 1 }));
    auto mm = f.Run("getTimingMarks", { { "track", "Multi" }, { "layer", 1 } });
    REQUIRE(mm.body["layers"][0][0]["start"] == 10); // not snapped
}

TEST_CASE("Timing: addTimingTrack ifExists error, unique and replace", "[automation][timing]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    f.Seed("Beats", 0, "old", 0, 500);

    SECTION("error is the default") {
        const std::string before = f.Describe();
        auto u = f.Undoable();
        f.RequireNoChange(f.Run("addTimingTrack", { { "name", "Beats" } }), before, u);
        REQUIRE(f.Run("addTimingTrack", { { "name", "Beats" } }).code == 409);
        f.RequireNoChange(f.Run("addTimingTrack", { { "name", "Grid" }, { "ifExists", "replace" } }), before, u);
    }
    SECTION("unique") {
        auto r = f.Run("addTimingTrack", { { "name", "Beats" }, { "ifExists", "unique" } });
        REQUIRE(r.code == 200);
        REQUIRE(r.body["track"] == "Beats-1");
        auto r2 = f.Run("addTimingTrack", { { "name", "Beats" }, { "ifExists", "unique" } });
        REQUIRE(r2.body["track"] == "Beats-2");
    }
    SECTION("replace clears and refills, one undo step") {
        const std::string before = f.Describe();
        auto r = f.Run("addTimingTrack", { { "name", "Beats" }, { "ifExists", "replace" }, { "marks", json::array({ Mark(0, 100, "n") }) } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        REQUIRE(r.body["created"] == false);
        auto m = f.Run("getTimingMarks", { { "track", "Beats" } });
        REQUIRE(m.body["layers"][0].size() == 1);
        REQUIRE(m.body["layers"][0][0]["label"] == "n");
        RequireOneUndoStep(f, before, "Add Timing Track");
    }
    SECTION("replace refuses locked marks") {
        f.Seed("Beats", 0, "locked", 600, 700)->SetLocked(true);
        const std::string before = f.Describe();
        auto u = f.Undoable();
        f.RequireNoChange(f.Run("addTimingTrack", { { "name", "Beats" }, { "ifExists", "replace" } }), before, u);
    }
}

TEST_CASE("Timing: addTimingTrack validates arguments before changing anything", "[automation][timing]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    const std::string before = f.Describe();
    auto u = f.Undoable();
    auto bad = [&](const json& args) { f.RequireNoChange(f.Run("addTimingTrack", args), before, u); };

    bad(json::object());
    bad({ { "name", "" } });
    bad({ { "name", "a/b" } });
    bad({ { "name", "X" }, { "ifExists", "maybe" } });
    bad({ { "name", "X" }, { "layers", 0 } });
    bad({ { "name", "X" }, { "layers", 99 } });
    bad({ { "name", "X" }, { "marks", json::array(), }, { "layerMarks", json::array() } });
    bad({ { "name", "X" }, { "marks", json::array({ Mark(0, 100), Mark(50, 200) }) } });
    bad({ { "name", "X" }, { "marks", json::array({ Mark(100, 100) }) } });
    bad({ { "name", "X" }, { "marks", json::array({ Mark(10, 12) }) } }); // both snap to 0
    bad({ { "name", "X" }, { "marks", json::array({ Mark(-5, 100) }) } });
    bad({ { "name", "X" }, { "marks", json::array({ json::object({ { "label", "x" } }) }) } });
    bad({ { "name", "X" }, { "marks", "nope" } });
    bad({ { "name", "X" }, { "layers", 1 }, { "layerMarks", json::array({ json::array(), json::array() }) } });
    bad({ { "name", "X" }, { "lyrics", true }, { "layerMarks", json::array({ json::array(), json::array(), json::array(), json::array() }) } });
}

TEST_CASE("Timing: setTimingMarks replaces a layer", "[automation][timing]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    f.Seed("Beats", 0, "a", 0, 500);
    f.Seed("Beats", 0, "b", 500, 1000);
    const std::string before = f.Describe();

    auto r = f.Run("setTimingMarks", { { "track", "Beats" }, { "marks", json::array({ Mark(0, 250, "x"), Mark(300, 700, "y"), Mark(700, 800, "z") }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["deleted"] == 2);
    REQUIRE(r.body["trimmed"] == 0);
    REQUIRE(r.body["added"] == 3);
    REQUIRE(r.body["marks"].size() == 3);
    REQUIRE(r.body["undo"] == "Set Timing Marks");
    auto e = f.Run("getEffect", { { "uid", r.body["marks"][1]["uid"] } });
    REQUIRE(e.body["effect"]["name"] == "y");
    auto m = f.Run("getTimingMarks", { { "track", "Beats" } });
    REQUIRE(m.body["layers"][0].size() == 3);
    RequireOneUndoStep(f, before, "Set Timing Marks");
}

TEST_CASE("Timing: setTimingMarks window trims, splits or deletes", "[automation][timing]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    f.Seed("Beats", 0, "left", 0, 600);
    f.Seed("Beats", 0, "mid", 600, 700);
    f.Seed("Beats", 0, "right", 700, 1500);
    f.Seed("Beats", 0, "far", 2000, 2500);
    const std::string before = f.Describe();

    SECTION("trim at the edges") {
        auto r = f.Run("setTimingMarks", { { "track", "Beats" }, { "start", 500 }, { "end", 1000 }, { "marks", json::array({ Mark(500, 900, "new") }) } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        REQUIRE(r.body["deleted"] == 1);
        REQUIRE(r.body["trimmed"] == 2);
        REQUIRE(r.body["added"] == 1);
        auto m = f.Run("getTimingMarks", { { "track", "Beats" } });
        const json& l = m.body["layers"][0];
        REQUIRE(l.size() == 4);
        REQUIRE(l[0]["label"] == "left");
        REQUIRE(l[0]["end"] == 500);
        REQUIRE(l[1]["label"] == "new");
        REQUIRE(l[2]["label"] == "right");
        REQUIRE(l[2]["start"] == 1000);
        REQUIRE(l[3]["label"] == "far");
        RequireOneUndoStep(f, before, "Set Timing Marks");
    }
    SECTION("trim:false deletes marks straddling an edge") {
        auto r = f.Run("setTimingMarks", { { "track", "Beats" }, { "start", 500 }, { "end", 1000 }, { "trim", false }, { "marks", json::array() } });
        REQUIRE(r.code == 200);
        REQUIRE(r.body["deleted"] == 3);
        REQUIRE(r.body["trimmed"] == 0);
        auto m = f.Run("getTimingMarks", { { "track", "Beats" } });
        REQUIRE(m.body["layers"][0].size() == 1);
    }
    SECTION("a mark covering the whole window is split") {
        auto r = f.Run("setTimingMarks", { { "track", "Beats" }, { "start", 800 }, { "end", 1000 }, { "marks", json::array() } });
        REQUIRE(r.code == 200);
        REQUIRE(r.body["trimmed"] == 1);
        auto m = f.Run("getTimingMarks", { { "track", "Beats" }, { "start", 700 }, { "end", 1500 } });
        const json& l = m.body["layers"][0];
        REQUIRE(l.size() == 2);
        REQUIRE(l[0]["end"] == 800);
        REQUIRE(l[1]["start"] == 1000);
        REQUIRE(l[1]["label"] == "right");
        RequireOneUndoStep(f, before, "Set Timing Marks");
    }
    SECTION("marks must lie inside the window") {
        auto u = f.Undoable();
        f.RequireNoChange(f.Run("setTimingMarks", { { "track", "Beats" }, { "start", 500 }, { "end", 1000 }, { "marks", json::array({ Mark(900, 1100) }) } }), before, u);
    }
}

TEST_CASE("Timing: setTimingMarks refusals leave nothing behind", "[automation][timing]") {
    AutoFixture f;
    TimingElement* fixed = f.AddTimingRow("Fixed");
    f.AddTimingRow("Beats");
    f.Seed("Beats", 0, "a", 0, 500);
    f.Seed("Beats", 0, "lock", 600, 700)->SetLocked(true);
    {
        SeqMutationGuard::Scope setup;
        fixed->SetFixedTiming(500);
    }
    const std::string before = f.Describe();
    auto u = f.Undoable();
    auto bad = [&](const json& args, int code) {
        auto r = f.Run("setTimingMarks", args);
        REQUIRE(r.code == code);
        f.RequireNoChange(r, before, u);
    };

    bad({ { "track", "Nope" }, { "marks", json::array() } }, 404);
    bad({ { "track", "Grid" }, { "marks", json::array() } }, 404);
    bad({ { "track", "Beats" }, { "layer", 3 }, { "marks", json::array() } }, 404);
    bad({ { "track", "Beats" } }, 400);
    bad({ { "marks", json::array() } }, 400);
    bad({ { "track", "Beats" }, { "marks", json::array({ Mark(0, 100), Mark(50, 150) }) } }, 400);
    bad({ { "track", "Beats" }, { "start", 100 }, { "end", 50 }, { "marks", json::array() } }, 400);
    bad({ { "track", "Fixed" }, { "marks", json::array({ Mark(0, 100) }) } }, 409);
    bad({ { "track", "Beats" }, { "marks", json::array({ Mark(0, 100) }) } }, 409); // locked mark in the replaced range
    bad({ { "track", "Beats" }, { "start", 550 }, { "end", 650 }, { "marks", json::array() } }, 409);
}

TEST_CASE("Timing: setTimingMarks is refused on a collab client", "[automation][timing]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    f.host.collabClient = true;
    REQUIRE(f.Run("setTimingMarks", { { "track", "Beats" }, { "marks", json::array() } }).code == 409);
    REQUIRE(f.Run("addTimingTrack", { { "name", "X" } }).code == 409);
    REQUIRE(f.Run("getTimingTracks").code == 200);
}

TEST_CASE("Timing: renameTimingTrack and deleteTimingTrack", "[automation][timing]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    f.Seed("Beats", 0, "a", 0, 500);
    f.AddTimingRow("Other");
    f.Seed("Grid", 0, "Faces", 0, 1000, "E_CHOICE_Faces_TimingTrack=Beats");
    const std::string before = f.Describe();
    auto u = f.Undoable();

    SECTION("rename follows references, one undo step") {
        auto r = f.Run("renameTimingTrack", { { "track", "Beats" }, { "name", "Drums" } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        REQUIRE(r.body["track"] == "Drums");
        REQUIRE(r.body["undo"] == "Rename Timing Track");
        REQUIRE(f.host.lastRowsChanged);
        REQUIRE(f.Run("getTimingMarks", { { "track", "Drums" } }).code == 200);
        REQUIRE(f.Run("getTimingMarks", { { "track", "Beats" } }).code == 404);
        RequireOneUndoStep(f, before, "Rename Timing Track");
    }
    SECTION("rename errors") {
        f.RequireNoChange(f.Run("renameTimingTrack", { { "track", "Nope" }, { "name", "X" } }), before, u);
        f.RequireNoChange(f.Run("renameTimingTrack", { { "track", "Beats" }, { "name", "Other" } }), before, u);
        f.RequireNoChange(f.Run("renameTimingTrack", { { "track", "Beats" }, { "name", "Grid" } }), before, u);
        f.RequireNoChange(f.Run("renameTimingTrack", { { "track", "Beats" }, { "name", "" } }), before, u);
        f.RequireNoChange(f.Run("renameTimingTrack", { { "track", "Beats" } }), before, u);
        f.RequireNoChange(f.Run("renameTimingTrack", { { "name", "X" } }), before, u);
        REQUIRE(f.Run("renameTimingTrack", { { "track", "Grid" }, { "name", "X" } }).code == 404);
    }
    SECTION("delete reports references, one undo step") {
        auto r = f.Run("deleteTimingTrack", { { "track", "Beats" } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        REQUIRE(r.body["referencedBy"] == 1);
        REQUIRE(r.body["undo"] == "Delete Timing Track");
        REQUIRE(f.Run("getTimingTracks").body["tracks"].size() == 1);
        RequireOneUndoStep(f, before, "Delete Timing Track");
    }
    SECTION("delete errors") {
        f.RequireNoChange(f.Run("deleteTimingTrack", { { "track", "Nope" } }), before, u);
        f.RequireNoChange(f.Run("deleteTimingTrack", { { "track", "Grid" } }), before, u);
        f.RequireNoChange(f.Run("deleteTimingTrack", json::object()), before, u);
    }
}

TEST_CASE("Timing: deleteTimingTrack refuses a track with locked marks", "[automation][timing]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    f.Seed("Beats", 0, "a", 0, 500)->SetLocked(true);
    const std::string before = f.Describe();
    auto u = f.Undoable();
    auto r = f.Run("deleteTimingTrack", { { "track", "Beats" } });
    REQUIRE(r.code == 409);
    f.RequireNoChange(r, before, u);
}

TEST_CASE("Timing: breakdownLyrics builds words and phonemes", "[automation][timing]") {
    AutoFixture f;
    f.host.phonemes = &Dictionary();
    f.AddTimingRow("Lyrics");
    f.Seed("Lyrics", 0, "hello zzqqxx", 0, 2000);
    f.Seed("Lyrics", 0, "world", 4000, 5000);
    const std::string before = f.Describe();

    auto r = f.Run("breakdownLyrics", { { "track", "Lyrics" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["words"] == 3);
    REQUIRE(r.body["phonemes"].get<int>() > 3);
    REQUIRE(r.body["unknownWords"] == json::array({ "zzqqxx" }));
    REQUIRE(r.body["undo"] == "Breakdown Lyrics");
    REQUIRE(f.host.lastRowsChanged);

    auto t = f.Run("getTimingTracks");
    REQUIRE(t.body["tracks"][0]["lyrics"] == true);
    auto words = f.Run("getTimingMarks", { { "track", "Lyrics" }, { "layer", 1 } });
    REQUIRE(words.body["layers"][0].size() == 3);
    REQUIRE(words.body["layers"][0][0]["label"] == "hello");
    REQUIRE(words.body["layers"][0][0]["start"] == 0);
    REQUIRE(words.body["layers"][0][1]["end"] == 2000);
    auto ph = f.Run("getTimingMarks", { { "track", "Lyrics" }, { "layer", 2 } });
    REQUIRE(ph.body["layers"][0].size() == r.body["phonemes"].get<int>());

    SECTION("a window leaves phrases outside it alone, and a rerun replaces") {
        const std::string built = f.Describe(false);
        auto again = f.Run("breakdownLyrics", { { "track", "Lyrics" }, { "start", 3900 }, { "end", 4100 } });
        REQUIRE(again.code == 200);
        REQUIRE(again.body["words"] == 1);
        REQUIRE(f.Describe(false) == built);
    }
    SECTION("one undo step") {
        RequireOneUndoStep(f, before, "Breakdown Lyrics");
    }
}

TEST_CASE("Timing: breakdownLyrics refuses a language that is not installed", "[automation][timing]") {
    AutoFixture f;
    f.host.phonemes = &Dictionary();
    f.AddTimingRow("Lyrics");
    f.Seed("Lyrics", 0, "hello", 0, 2000);
    const std::string before = f.Describe();
    auto u = f.Undoable();
    f.RequireNoChange(f.Run("breakdownLyrics", { { "track", "Lyrics" }, { "language", "xx" } }), before, u);
    f.RequireNoChange(f.Run("breakdownLyrics", { { "track", "Lyrics" }, { "language", "xx" }, { "phonemes", false } }), before, u);
    f.host.phonemes = nullptr;
    f.RequireNoChange(f.Run("breakdownLyrics", { { "track", "Lyrics" }, { "language", "xx" }, { "phonemes", false } }), before, u);
    f.host.phonemes = &Dictionary();
    REQUIRE(f.Run("breakdownLyrics", { { "track", "Lyrics" }, { "language", "en" } }).code == 200);
}

TEST_CASE("Timing: breakdownLyrics uses an installed language", "[automation][timing]") {
    TempDir dir;
    dir.Write("german_dictionary", "## code: de\nHAUS  A\n");
    dir.Write("german_phoneme_mapping", "A FV\n");
    PhonemeDictionary dictionary;
    dictionary.LoadDictionaries({ DictDir(), dir.path.string() });
    AutoFixture f;
    f.host.phonemes = &dictionary;
    f.AddTimingRow("Lyrics");
    f.Seed("Lyrics", 0, "haus", 0, 2000);
    REQUIRE(f.Run("breakdownLyrics", { { "track", "Lyrics" }, { "language", "DE" } }).code == 200);
    CHECK(f.Describe().find("FV") != std::string::npos);
}

TEST_CASE("Timing: breakdownLyrics tells why an installed language can't be used", "[automation][timing]") {
    TempDir dir;
    dir.Write("german_dictionary", "## code: de\nHAUS  A\n");
    dir.Write("german_phoneme_mapping", "# nothing\n");
    PhonemeDictionary dictionary;
    dictionary.LoadDictionaries({ DictDir(), dir.path.string() });
    AutoFixture f;
    f.host.phonemes = &dictionary;
    f.AddTimingRow("Lyrics");
    f.Seed("Lyrics", 0, "haus", 0, 2000);
    const auto r = f.Run("breakdownLyrics", { { "track", "Lyrics" }, { "language", "de" } });
    CHECK(r.code == 400);
    CHECK(r.body.dump().find("german_phoneme_mapping") != std::string::npos);
}

TEST_CASE("Timing: breakdownLyrics words only needs no dictionary", "[automation][timing]") {
    AutoFixture f;
    f.AddTimingRow("Lyrics");
    f.Seed("Lyrics", 0, "one two three", 0, 3000);
    const std::string before = f.Describe();
    auto u = f.Undoable();

    SECTION("phonemes without a dictionary is refused") {
        auto r = f.Run("breakdownLyrics", { { "track", "Lyrics" } });
        REQUIRE(r.code == 503);
        f.RequireNoChange(r, before, u);
    }
    SECTION("a dictionary that could not be read is refused and says why") {
        PhonemeDictionary empty;
        empty.LoadDictionaries({}, {}, false);
        f.host.phonemes = &empty;
        auto r = f.Run("breakdownLyrics", { { "track", "Lyrics" } });
        REQUIRE(r.code == 503);
        REQUIRE(r.body.dump().find("standard_dictionary") != std::string::npos);
        f.RequireNoChange(r, before, u);
    }
    SECTION("a dictionary file that is missing is a warning") {
        PhonemeDictionary partial;
        partial.LoadDictionaries({}, {}, false);
        partial.InsertPhoneme({ "ONE", "W" });
        f.host.phonemes = &partial;
        auto r = f.Run("breakdownLyrics", { { "track", "Lyrics" } });
        REQUIRE(r.code == 200);
        REQUIRE_FALSE(r.body["warnings"].empty());
    }
    SECTION("words only") {
        auto r = f.Run("breakdownLyrics", { { "track", "Lyrics" }, { "phonemes", false } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        REQUIRE(r.body["words"] == 3);
        REQUIRE(r.body["phonemes"] == 0);
        REQUIRE(f.host.phonemesAsked == 0);
        auto w = f.Run("getTimingMarks", { { "track", "Lyrics" }, { "layer", 1 } });
        REQUIRE(w.body["layers"][0].size() == 3);
        RequireOneUndoStep(f, before, "Breakdown Lyrics");
    }
}

TEST_CASE("Timing: breakdownLyrics keeps locked phonemes under words with no phrase", "[automation][timing]") {
    AutoFixture f;
    f.host.phonemes = &Dictionary();
    f.AddTimingRow("Lyrics", 3);
    // Words but no phrases in the window: the phoneme pass works from the words.
    f.Seed("Lyrics", 1, "hello", 0, 1000);
    f.Seed("Lyrics", 2, "AI", 100, 200)->SetLocked(true);
    const std::string before = f.Describe();
    auto u = f.Undoable();
    auto r = f.Run("breakdownLyrics", { { "track", "Lyrics" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 409);
    f.RequireNoChange(r, before, u);
}

TEST_CASE("Timing: breakdownLyrics refusals", "[automation][timing]") {
    AutoFixture f;
    f.host.phonemes = &Dictionary();
    TimingElement* fixed = f.AddTimingRow("Fixed");
    f.AddTimingRow("Lyrics", 2);
    f.Seed("Lyrics", 0, "hello", 0, 1000);
    f.Seed("Lyrics", 1, "locked", 100, 200)->SetLocked(true);
    {
        SeqMutationGuard::Scope setup;
        fixed->SetFixedTiming(500);
    }
    const std::string before = f.Describe();
    auto u = f.Undoable();
    f.RequireNoChange(f.Run("breakdownLyrics", { { "track", "Nope" } }), before, u);
    f.RequireNoChange(f.Run("breakdownLyrics", json::object()), before, u);
    f.RequireNoChange(f.Run("breakdownLyrics", { { "track", "Fixed" } }), before, u);
    f.RequireNoChange(f.Run("breakdownLyrics", { { "track", "Lyrics" } }), before, u);
    f.RequireNoChange(f.Run("breakdownLyrics", { { "track", "Lyrics" }, { "start", 10 }, { "end", 5 } }), before, u);
    f.host.open = false;
    REQUIRE(f.Run("breakdownLyrics", { { "track", "Lyrics" } }).code == 503);
}

TEST_CASE("Timing: commands are registered with schemas and flags", "[automation][timing]") {
    for (const char* n : { "getTimingTracks", "getTimingMarks", "addTimingTrack", "setTimingMarks", "breakdownLyrics", "renameTimingTrack", "deleteTimingTrack" }) {
        const SeqAutomationCommand* c = FindSeqAutomationCommand(n);
        INFO(n);
        REQUIRE(c != nullptr);
        REQUIRE_FALSE(c->description.empty());
        REQUIRE(c->inputSchema["type"] == "object");
        REQUIRE(c->needsSequence);
    }
    REQUIRE_FALSE(FindSeqAutomationCommand("getTimingMarks")->edits);
    for (const char* n : { "addTimingTrack", "setTimingMarks", "breakdownLyrics", "deleteTimingTrack" }) {
        REQUIRE(FindSeqAutomationCommand(n)->edits);
        REQUIRE(FindSeqAutomationCommand(n)->structural);
    }
}
