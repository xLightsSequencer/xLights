#include "test_seq_automation_common.h"
#include <catch2/generators/catch_generators.hpp>

#include "render/EffectSymbolManager.h"
#include "render/SequenceFaces.h"

#include <filesystem>
#include <map>
#include <utility>
#include <vector>

// Symbols, sequence faces, tags, row render-disable and timing fixed interval.

using namespace seqauto_test;

namespace {

void RequireOneUndoStep(AutoFixture& f, const std::string& before, const std::string& label) {
    REQUIRE(f.Undo().CanUndo());
    REQUIRE(f.Undo().GetUndoString() == "Undo: " + label);
    REQUIRE(f.Undo().UndoLastStep());
    REQUIRE(f.Describe() == before);
}

using Times = std::vector<std::pair<int, int>>;
Times MarkTimes(TimingElement* t) {
    Times out;
    for (const Effect* e : t->GetEffectLayer(0)->GetEffects()) out.emplace_back(e->GetStartTimeMS(), e->GetEndTimeMS());
    return out;
}

struct MiscFixture : AutoFixture {
    SeqAutomationSessions table;
    MiscFixture() { host.sessions = &table; }
    std::string Approved(const json& rows = json()) {
        host.requireConsent = true;
        json args = { { "client", "Claude" } };
        if (!rows.is_null()) args["rows"] = rows;
        auto r = Run("requestEditSession", args);
        REQUIRE(r.code == 200);
        const std::string id = r.body["request"];
        REQUIRE(table.Approve(id, host.now));
        return Run("getEditSession", { { "request", id } }).body["session"];
    }
};

} // namespace

TEST_CASE("Misc: createSymbol from an effect, listSymbols, undo", "[automation][misc]") {
    AutoFixture f;
    Effect* e = f.Seed("Grid", 0, "Bars", 0, 1000, "E_SLIDER_Bars_BarCount=5");
    const std::string before = f.Describe();

    auto r = f.Run("createSymbol", { { "name", "Stripes" }, { "effect", Uid(e) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["name"] == "Stripes");
    REQUIRE(r.body["effect"] == "Bars");
    REQUIRE(r.body["linked"].size() == 1);
    REQUIRE(e->IsLinkedToSymbol());

    auto list = f.Run("listSymbols");
    REQUIRE(list.body["symbols"].size() == 1);
    REQUIRE(list.body["symbols"][0]["linked"][0] == Uid(e));

    RequireOneUndoStep(f, before, "Create Symbol");
    REQUIRE(f.Run("listSymbols").body["symbols"].empty());
    REQUIRE_FALSE(e->IsLinkedToSymbol());
}

TEST_CASE("Misc: createSymbol from a definition, bad args", "[automation][misc]") {
    AutoFixture f;
    auto r = f.Run("createSymbol", { { "name", "Glow" }, { "effectType", "On" }, { "settings", { { "E_TEXTCTRL_Eff_On_Start", "50" } } }, { "palette", "C_BUTTON_Palette1=#FF0000" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["effect"] == "On");
    REQUIRE(r.body["settings"].get<std::string>().find("E_TEXTCTRL_Eff_On_Start=50") != std::string::npos);
    REQUIRE(r.body["linked"].empty());

    Effect* e = f.Seed("Grid", 0, "Bars", 0, 1000);
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    f.RequireNoChange(f.Run("createSymbol", { { "name", "Glow" }, { "effectType", "On" } }), before, undoBefore);
    REQUIRE(f.Run("createSymbol", { { "name", "" }, { "effectType", "On" } }).code == 400);
    REQUIRE(f.Run("createSymbol", { { "name", "X" } }).code == 400);
    REQUIRE(f.Run("createSymbol", { { "name", "X" }, { "effectType", "On" }, { "effect", Uid(e) } }).code == 400);
    REQUIRE(f.Run("createSymbol", { { "name", "X" }, { "effectType", "NoSuchEffect" } }).code == 400);
    REQUIRE(f.Run("createSymbol", { { "name", "X" }, { "effect", "99999999" } }).code == 404);
    REQUIRE(f.Run("createSymbol", { { "name", "X" }, { "effect", "abc" } }).code == 400);
}

TEST_CASE("Misc: link, unlink, update, rename, delete symbols", "[automation][misc]") {
    AutoFixture f;
    Effect* a = f.Seed("Grid", 0, "Bars", 0, 1000, "E_SLIDER_Bars_BarCount=5");
    Effect* b = f.Seed("Line", 0, "Bars", 0, 1000, "E_SLIDER_Bars_BarCount=2");
    Effect* c = f.Seed("Line", 0, "Bars", 1000, 2000, "E_SLIDER_Bars_BarCount=9");
    REQUIRE(f.Run("createSymbol", { { "name", "Stripes" }, { "effect", Uid(a) } }).code == 200);

    // link by name
    std::string before = f.Describe();
    auto link = f.Run("linkSymbol", { { "symbol", "Stripes" }, { "effects", json::array({ Uid(b), Uid(c) }) } });
    INFO(link.body.dump());
    REQUIRE(link.code == 200);
    REQUIRE(link.body["linked"] == 2);
    REQUIRE(b->IsLinkedToSymbol());
    REQUIRE(b->GetSettings().Get("E_SLIDER_Bars_BarCount", "") == "5");
    RequireOneUndoStep(f, before, "Link to Symbol");
    REQUIRE_FALSE(b->IsLinkedToSymbol());
    REQUIRE(b->GetSettings().Get("E_SLIDER_Bars_BarCount", "") == "2");

    REQUIRE(f.Run("linkSymbol", { { "symbol", "Stripes" }, { "effects", json::array({ Uid(b), Uid(c) }) } }).code == 200);

    // update from another effect: linked effects follow
    before = f.Describe();
    REQUIRE(f.Run("updateSymbol", { { "symbol", "Stripes" }, { "effect", Uid(a) } }).code == 200);
    RequireOneUndoStep(f, before, "Update Symbol");
    REQUIRE(f.Undo().CanUndo()); // the link steps above remain

    // rename
    before = f.Describe();
    auto rn = f.Run("renameSymbol", { { "symbol", "Stripes" }, { "name", "Bands" } });
    INFO(rn.body.dump());
    REQUIRE(rn.code == 200);
    REQUIRE(f.Run("listSymbols").body["symbols"][0]["name"] == "Bands");
    RequireOneUndoStep(f, before, "Rename Symbol");
    REQUIRE(f.Run("listSymbols").body["symbols"][0]["name"] == "Stripes");
    REQUIRE(f.Run("renameSymbol", { { "symbol", "Nope" }, { "name", "X" } }).code == 404);
    REQUIRE(f.Run("renameSymbol", { { "symbol", "Stripes" }, { "name", "" } }).code == 400);
    REQUIRE(f.Run("createSymbol", { { "name", "Other" }, { "effectType", "On" } }).code == 200);
    REQUIRE(f.Run("renameSymbol", { { "symbol", "Stripes" }, { "name", "Other" } }).code == 409);

    // unlink
    before = f.Describe();
    auto un = f.Run("unlinkSymbol", { { "effects", json::array({ Uid(b), Uid(a) }) } });
    REQUIRE(un.code == 200);
    REQUIRE(un.body["unlinked"] == 2);
    REQUIRE_FALSE(b->IsLinkedToSymbol());
    RequireOneUndoStep(f, before, "Unlink from Symbol");
    REQUIRE(b->IsLinkedToSymbol());

    // delete unlinks
    before = f.Describe();
    auto del = f.Run("deleteSymbol", { { "symbol", "Stripes" } });
    INFO(del.body.dump());
    REQUIRE(del.code == 200);
    REQUIRE(del.body["unlinked"] == 3);
    REQUIRE_FALSE(c->IsLinkedToSymbol());
    RequireOneUndoStep(f, before, "Delete Symbol");
    REQUIRE(c->IsLinkedToSymbol());
    REQUIRE(f.Run("deleteSymbol", { { "symbol", "Missing" } }).code == 404);
    REQUIRE(f.Run("deleteSymbol").code == 400);
    REQUIRE(f.Run("linkSymbol", { { "symbol", "Stripes" } }).code == 400);
    REQUIRE(f.Run("linkSymbol", { { "symbol", "Stripes" }, { "effects", json::array({ "99999999" }) } }).code == 404);
}

TEST_CASE("Misc: sequence faces", "[automation][misc]") {
    AutoFixture f;
    REQUIRE(f.Run("getSequenceFaces").body["faces"].empty());
    const std::string before = f.Describe();

    json def = { { "Type", "Matrix" }, { "Mouth-AI-EyesOpen", "ai.png" } };
    auto r = f.Run("setSequenceFace", { { "name", "Sam" }, { "definition", def } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(f.Run("getSequenceFaces").body["faces"]["Sam"] == def);
    REQUIRE(f.se.GetSequenceFaces().GetFace("Sam") != nullptr);
    RequireOneUndoStep(f, before, "Set Sequence Face");
    REQUIRE(f.se.GetSequenceFaces().GetFace("Sam") == nullptr);

    REQUIRE(f.Run("setSequenceFace", { { "name", "Sam" }, { "definition", def } }).code == 200);
    const std::string withFace = f.Describe();
    auto del = f.Run("setSequenceFace", { { "name", "Sam" }, { "definition", nullptr } });
    REQUIRE(del.code == 200);
    REQUIRE(del.body["deleted"] == true);
    REQUIRE(f.se.GetSequenceFaces().GetFace("Sam") == nullptr);
    REQUIRE(f.Undo().UndoLastStep());
    REQUIRE(f.se.GetSequenceFaces().GetFace("Sam") != nullptr);

    REQUIRE(f.Run("setSequenceFace", { { "name", "Nope" }, { "definition", nullptr } }).code == 404);
    REQUIRE(f.Run("setSequenceFace", { { "name", "" }, { "definition", def } }).code == 400);
    REQUIRE(f.Run("setSequenceFace", { { "name", "X" } }).code == 400);
    REQUIRE(f.Run("setSequenceFace", { { "name", "X" }, { "definition", 5 } }).code == 400);
    REQUIRE(f.Run("setSequenceFace", { { "name", "X" }, { "definition", { { "a", 1 } } } }).code == 400);
}

TEST_CASE("Misc: tags", "[automation][misc]") {
    AutoFixture f;
    auto tags = f.Run("getTags");
    REQUIRE(tags.body["tags"].size() == 10);
    REQUIRE(tags.body["tags"][3]["ms"].is_null());
    const std::string before = f.Describe();

    auto r = f.Run("setTag", { { "index", 3 }, { "ms", 1010 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(f.se.GetTagPosition(3) == 1000); // 25 ms frames
    REQUIRE(f.se.GetTagPosition(2) == -1);
    REQUIRE(f.Run("getTags").body["tags"][3]["ms"] == 1000);
    REQUIRE(f.Undo().CanUndo());
    REQUIRE(f.Undo().GetUndoString() == "Undo: Set Tag");
    REQUIRE(f.Undo().UndoLastStep());
    REQUIRE(f.se.GetTagPosition(3) == -1);

    REQUIRE(f.Run("setTag", { { "index", 3 }, { "ms", 500 } }).code == 200);
    REQUIRE(f.Run("setTag", { { "index", 3 }, { "ms", nullptr } }).code == 200);
    REQUIRE(f.se.GetTagPosition(3) == -1);
    REQUIRE(f.Run("setTag", { { "index", 3 } }).code == 200);

    REQUIRE(f.Run("setTag", { { "index", 10 }, { "ms", 5 } }).code == 400);
    REQUIRE(f.Run("setTag", { { "index", -1 }, { "ms", 5 } }).code == 400);
    REQUIRE(f.Run("setTag", { { "ms", 5 } }).code == 400);
    REQUIRE(f.Run("setTag", { { "index", 1 }, { "ms", -5 } }).code == 400);
    REQUIRE(f.Run("setTag", { { "index", 1 }, { "ms", "soon" } }).code == 400);
    REQUIRE(f.se.GetTagPosition(1) == -1);
    (void)before;
}

TEST_CASE("Misc: setRowRenderDisabled", "[automation][misc]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    const std::string before = f.Describe();

    auto r = f.Run("setRowRenderDisabled", { { "rows", json::array({ "Grid", "Grid/Top", "Beats" }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["changed"].size() == 3);
    REQUIRE(f.se.GetElement("Grid")->IsRenderDisabledFlag());
    REQUIRE_FALSE(f.se.GetElement("Line")->IsRenderDisabledFlag());
    REQUIRE(f.se.GetElement("Beats")->IsRenderDisabledFlag());

    auto again = f.Run("setRowRenderDisabled", { { "row", "Grid" } });
    REQUIRE(again.code == 200);
    REQUIRE(again.body["changed"].empty());

    REQUIRE(f.Undo().GetUndoString() == "Undo: Disable Rendering");
    REQUIRE(f.Undo().UndoLastStep());
    REQUIRE_FALSE(f.se.GetElement("Grid")->IsRenderDisabledFlag());
    REQUIRE_FALSE(f.se.GetElement("Beats")->IsRenderDisabledFlag());

    REQUIRE(f.Run("setRowRenderDisabled", { { "row", "Line" } }).code == 200);
    auto en = f.Run("setRowRenderDisabled", { { "row", "Line" }, { "disabled", false } });
    REQUIRE(en.body["changed"].size() == 1);
    REQUIRE_FALSE(f.se.GetElement("Line")->IsRenderDisabledFlag());

    REQUIRE(f.Run("setRowRenderDisabled").code == 400);
    REQUIRE(f.Run("setRowRenderDisabled", { { "row", "Nope" } }).code == 404);
    REQUIRE(f.Run("setRowRenderDisabled", { { "rows", json::array({ "Line", "Nope" }) } }).code == 404);
    REQUIRE_FALSE(f.se.GetElement("Line")->IsRenderDisabledFlag());
    (void)before;
}

TEST_CASE("Misc: setTimingFixed", "[automation][misc]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    f.Seed("Beats", 0, "1", 0, 500);
    auto* t = dynamic_cast<TimingElement*>(f.se.GetElement("Beats"));
    const std::string before = f.Describe();

    auto r = f.Run("setTimingFixed", { { "track", "Beats" }, { "ms", 500 }, { "discardMarks", true } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(t->GetFixedTiming() == 500);
    REQUIRE(f.Run("getTimingTracks").body.dump().find("500") != std::string::npos);
    RequireOneUndoStep(f, before, "Set Timing Interval");
    REQUIRE(t->GetFixedTiming() == 0);

    REQUIRE(f.Run("setTimingFixed", { { "track", "Beats" }, { "ms", 250 }, { "discardMarks", true } }).code == 200);
    REQUIRE(f.Run("setTimingFixed", { { "track", "Beats" }, { "ms", 0 } }).code == 200);
    REQUIRE(t->GetFixedTiming() == 0);

    REQUIRE(f.Run("setTimingFixed", { { "track", "Beats" }, { "ms", -1 } }).code == 400);
    REQUIRE(f.Run("setTimingFixed", { { "track", "Beats" } }).code == 400);
    REQUIRE(f.Run("setTimingFixed", { { "ms", 5 } }).code == 400);
    REQUIRE(f.Run("setTimingFixed", { { "track", "Nope" }, { "ms", 5 } }).code == 404);
    REQUIRE(f.Run("setTimingFixed", { { "track", "Grid" }, { "ms", 5 } }).code == 400);
}

TEST_CASE("Misc: edit sessions limited to rows", "[automation][misc]") {
    MiscFixture f;
    const std::string token = f.Approved(json::array({ "Grid" }));

    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    auto tag = f.Run("setTag", { { "session", token }, { "index", 2 }, { "ms", 1000 } });
    INFO(tag.body.dump());
    REQUIRE(tag.code == 409);
    REQUIRE(tag.body["msg"].get<std::string>().find("whole sequence") != std::string::npos);
    f.RequireNoChange(tag, before, undoBefore);
    REQUIRE(f.se.GetTagPosition(2) == -1);

    auto face = f.Run("setSequenceFace", { { "session", token }, { "name", "Sam" }, { "definition", { { "Type", "Matrix" } } } });
    REQUIRE(face.code == 409);
    REQUIRE(f.se.GetSequenceFaces().GetFace("Sam") == nullptr);

    auto ok = f.Run("setRowRenderDisabled", { { "session", token }, { "row", "Grid" } });
    INFO(ok.body.dump());
    REQUIRE(ok.code == 200);
    REQUIRE(f.se.GetElement("Grid")->IsRenderDisabledFlag());

    auto out = f.Run("setRowRenderDisabled", { { "session", token }, { "row", "Line" } });
    REQUIRE(out.code == 409);
    REQUIRE_FALSE(f.se.GetElement("Line")->IsRenderDisabledFlag());

    const std::string whole = f.Approved();
    REQUIRE(f.Run("setTag", { { "session", whole }, { "index", 2 }, { "ms", 1000 } }).code == 200);
    REQUIRE(f.se.GetTagPosition(2) == 1000);
}

TEST_CASE("Misc: a row-limited session can't hide a whole-sequence change behind an allowed row", "[automation][misc]") {
    MiscFixture f;
    Effect* e = f.Seed("Grid", 0, "Bars", 0, 1000, "E_SLIDER_Bars_BarCount=5");
    const std::string token = f.Approved(json::array({ "Grid" }));
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();

    // Creating the symbol is a sequence-wide change; linking the Grid effect
    // to it is a change on Grid. Both go in one batch.
    auto r = f.Run("createSymbol", { { "session", token }, { "name", "Stripes" }, { "effect", Uid(e) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 409);
    REQUIRE(r.body["msg"].get<std::string>().find("whole sequence") != std::string::npos);
    f.RequireNoChange(r, before, undoBefore);
    REQUIRE(f.Run("listSymbols").body["symbols"].empty());
    REQUIRE_FALSE(e->IsLinkedToSymbol());
}

TEST_CASE("Misc: setRowVisible keeps to a session's rows", "[automation][misc]") {
    MiscFixture f;
    const std::string token = f.Approved(json::array({ "Grid" }));
    auto out = f.Run("setRowVisible", { { "session", token }, { "rows", { "Grid", "Line" } }, { "visible", false } });
    INFO(out.body.dump());
    REQUIRE(out.code == 409);
    CHECK(f.se.GetElement("Line")->GetVisible());
    CHECK(f.se.GetElement("Grid")->GetVisible());
    REQUIRE(f.Run("setRowVisible", { { "session", token }, { "row", "Grid" }, { "visible", false } }).code == 200);
    CHECK_FALSE(f.se.GetElement("Grid")->GetVisible());
}

TEST_CASE("Misc: commands advertise their edit flags", "[automation][misc]") {
    for (const char* n : { "createSymbol", "updateSymbol", "linkSymbol", "unlinkSymbol", "renameSymbol", "deleteSymbol", "setSequenceFace", "setTag", "setRowRenderDisabled", "setTimingFixed" }) {
        const auto* c = FindSeqAutomationCommand(n);
        INFO(n);
        REQUIRE(c != nullptr);
        REQUIRE(c->edits);
        REQUIRE_FALSE(c->structural);
        REQUIRE(c->needsSequence);
    }
    for (const char* n : { "listSymbols", "getSequenceFaces", "getTags" }) {
        const auto* c = FindSeqAutomationCommand(n);
        INFO(n);
        REQUIRE(c != nullptr);
        REQUIRE_FALSE(c->edits);
    }
}

TEST_CASE("Misc: commands that wait until dialogs are closed", "[automation][misc]") {
    using Kind = AutomationCaller::Kind;
    // The old-style ones free or change the models a dialog edits. A script run
    // inside xLights gets no exception: its window isn't modal, so an open
    // dialog is always another one.
    for (const char* n : { "changeShowFolder", "setModelProperty", "deleteAllAliases", "cleanupFileLocations", "addEthernetController" }) {
        INFO(n);
        CHECK(FindSeqAutomationCommand(n) == nullptr);
        for (Kind k : { Kind::Local, Kind::Browser, Kind::Remote, Kind::InProcess }) {
            CHECK(AutomationNeedsDialogsClosed(n, k));
        }
    }
    for (const auto& c : SeqAutomationCommands()) {
        INFO(c.name);
        for (Kind k : { Kind::Local, Kind::Browser, Kind::Remote }) {
            CHECK(AutomationNeedsDialogsClosed(c.name, k) == (c.edits || c.layout));
        }
        CHECK_FALSE(AutomationNeedsDialogsClosed(c.name, Kind::InProcess));
    }
    for (const char* n : { "getVersion", "getModel", "getModels", "openController", "noSuchCommand" }) {
        INFO(n);
        CHECK_FALSE(AutomationNeedsDialogsClosed(n, Kind::Local));
    }
}

TEST_CASE("Misc: symbol commands refuse timing marks", "[automation][misc]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    Effect* mark = f.Seed("Beats", 0, "verse", 0, 500);
    Effect* e = f.Seed("Grid", 0, "Bars", 0, 1000);
    REQUIRE(f.Run("createSymbol", { { "name", "M" }, { "effect", Uid(mark) } }).code == 400);
    REQUIRE(f.Run("createSymbol", { { "name", "S" }, { "effect", Uid(e) }, { "link", false } }).code == 200);
    REQUIRE(f.Run("linkSymbol", { { "symbol", "S" }, { "effects", { Uid(mark) } } }).code == 400);
    REQUIRE(f.Run("updateSymbol", { { "symbol", "S" }, { "effect", Uid(mark) } }).code == 400);
    CHECK(mark->GetEffectName() == "verse");
}

TEST_CASE("Misc: a row-limited session can't rename a timing track used outside its rows", "[automation][misc]") {
    MiscFixture f;
    f.AddTimingRow("Beats");
    Effect* user = f.Seed("Line", 0, "Faces", 0, 1000, "E_CHOICE_Faces_TimingTrack=Beats");
    const std::string token = f.Approved(json::array({ "Beats", "Grid" }));
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    auto r = f.Run("renameTimingTrack", { { "session", token }, { "track", "Beats" }, { "name", "Beat" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 409);
    f.RequireNoChange(r, before, undoBefore);
    CHECK(user->GetSettings().Get("E_CHOICE_Faces_TimingTrack", "") == "Beats");

    const std::string whole = f.Approved();
    REQUIRE(f.Run("editEffects", { { "session", whole }, { "ops", json::array({ { { "op", "delete" }, { "uid", Uid(user) } } }) } }).code == 200);
    auto ok = f.Run("renameTimingTrack", { { "session", token }, { "track", "Beats" }, { "name", "Beat" } });
    INFO(ok.body.dump());
    CHECK(ok.code == 200);
}

TEST_CASE("Misc: callers that can't use files may not point faces or effects outside the show", "[automation][misc]") {
    MiscFixture f;
    AutomationCaller page;
    page.kind = AutomationCaller::Kind::Browser;
    page.id = "origin:https://a.test";
    page.origin = "https://a.test";
    f.host.SetCaller(page);
    std::filesystem::create_directories(f.show.dir.path / "Faces");
    std::filesystem::create_directories(f.show.dir.path / "Images");
    f.show.dir.Write("Faces/m.png", "x");
    f.show.dir.Write("Images/a.png", "x");
    const std::string token = f.Approved();
    const std::string before = f.Describe();
    auto face = f.Run("setSequenceFace", { { "session", token }, { "name", "Sam" }, { "definition", { { "Type", "Matrix" }, { "Mouth-AI-EyesOpen", "/etc/secret.png" } } } });
    CHECK(face.code == 403);
    CHECK(f.se.GetSequenceFaces().GetFace("Sam") == nullptr);
    CHECK(f.Run("setSequenceFace", { { "session", token }, { "name", "Sam" }, { "definition", { { "Type", "Matrix" }, { "Mouth-AI-EyesOpen", "Faces/m.png" } } } }).code == 200);

    auto add = f.Run("editEffects", { { "session", token }, { "ops", json::array({ { { "op", "add" }, { "row", "Grid" }, { "name", "Pictures" }, { "start", 0 }, { "end", 1000 },
                                                                                       { "settings", { { "E_TEXTCTRL_Pictures_Filename", "C:\\Users\\x\\a.png" } } } } }) } });
    CHECK(add.code == 403);
    auto native = f.Run("editEffects", { { "session", token }, { "ops", json::array({ { { "op", "add" }, { "row", "Grid" }, { "name", "Pictures" }, { "start", 0 }, { "end", 1000 },
                                                                                          { "settings", "E_TEXTCTRL_Pictures_Filename=../../a.png" } } }) } });
    CHECK(native.code == 403);
    auto ok = f.Run("editEffects", { { "session", token }, { "ops", json::array({ { { "op", "add" }, { "row", "Grid" }, { "name", "Pictures" }, { "start", 0 }, { "end", 1000 },
                                                                                      { "settings", { { "E_TEXTCTRL_Pictures_Filename", "Images/a.png" } } } } }) } });
    CHECK(ok.code == 200);
}

TEST_CASE("Misc: names from callers that can't use files must exist in the show", "[automation][misc]") {
    MiscFixture f;
    AutomationCaller page;
    page.kind = AutomationCaller::Kind::Browser;
    page.id = "origin:https://a.test";
    page.origin = "https://a.test";
    f.host.SetCaller(page);
    std::filesystem::create_directories(f.show.dir.path / "Images");
    f.show.dir.Write("Images/a.png", "x");
    const std::string token = f.Approved();
    auto add = [&](const json& settings) {
        return f.Run("editEffects", { { "session", token }, { "ops", json::array({ { { "op", "add" }, { "row", "Grid" }, { "name", "Pictures" }, { "start", 0 }, { "end", 1000 }, { "settings", settings } } }) } });
    };

    // A relative name with nothing behind it in the show or media folders
    // would fall through to the app's working directory.
    auto missing = add({ { "E_TEXTCTRL_Pictures_Filename", ".bash_history" } });
    INFO(missing.body.dump());
    CHECK(missing.code == 403);
    CHECK(add({ { "E_TEXTCTRL_Pictures_Filename", "Images/a.png" } }).code == 200);

    // createSymbol's settings reach effects through linkSymbol.
    auto sym = f.Run("createSymbol", { { "session", token }, { "name", "S" }, { "effectType", "Pictures" }, { "settings", { { "E_TEXTCTRL_Pictures_Filename", "/etc/passwd" } } } });
    INFO(sym.body.dump());
    CHECK(sym.code == 403);
    CHECK_FALSE(f.se.GetEffectSymbolManager().SymbolNameExists("S"));
    auto rel = f.Run("createSymbol", { { "session", token }, { "name", "S" }, { "effectType", "Text" }, { "settings", "E_FILEPICKERCTRL_Text_File=notes.txt" } });
    CHECK(rel.code == 403);
    CHECK(f.Run("createSymbol", { { "session", token }, { "name", "S" }, { "effectType", "Pictures" }, { "settings", { { "E_TEXTCTRL_Pictures_Filename", "Images/a.png" } } } }).code == 200);

    // A program on this computer may name any file.
    MiscFixture g;
    CHECK(g.Run("createSymbol", { { "name", "S" }, { "effectType", "Pictures" }, { "settings", { { "E_TEXTCTRL_Pictures_Filename", "/etc/passwd" } } } }).code == 200);
}

TEST_CASE("Misc: a row-limited session can't rename a track a Fireworks effect elsewhere uses", "[automation][misc]") {
    MiscFixture f;
    f.AddTimingRow("Beats");
    Effect* fw = f.Seed("Line", 0, "Fireworks", 0, 1000, "E_CHOICE_FIRETIMINGTRACK=Beats");
    const std::string token = f.Approved(json::array({ "Beats", "Grid" }));
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    auto r = f.Run("renameTimingTrack", { { "session", token }, { "track", "Beats" }, { "name", "Beat" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 409);
    f.RequireNoChange(r, before, undoBefore);
    CHECK(fw->GetSettings().Get("E_CHOICE_FIRETIMINGTRACK", "") == "Beats");
}

TEST_CASE("Misc: setTimingFixed won't silently drop marks", "[automation][misc]") {
    AutoFixture f;
    auto* t = f.AddTimingRow("Words");
    f.Seed("Words", 0, "hello", 0, 500);
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    auto r = f.Run("setTimingFixed", { { "track", "Words" }, { "ms", 500 } });
    INFO(r.body.dump());
    CHECK(r.code == 409);
    f.RequireNoChange(r, before, undoBefore);
    CHECK(f.Run("setTimingFixed", { { "track", "Words" }, { "ms", 5 }, { "discardMarks", true } }).code == 400); // below the 25 ms frame
    CHECK(f.Run("setTimingFixed", { { "track", "Words" }, { "ms", 500 }, { "discardMarks", "yes" } }).code == 400);
    CHECK(f.Run("setTimingFixed", { { "track", "Words" }, { "ms", 500 }, { "discardMarks", true } }).code == 200);
    CHECK(t->GetFixedTiming() == 500);
    f.AddTimingRow("Empty");
    CHECK(f.Run("setTimingFixed", { { "track", "Empty" }, { "ms", 50 } }).code == 200);
}

TEST_CASE("Misc: setTimingFixed makes the marks at once", "[automation][misc]") {
    AutoFixture f;
    auto* t = f.AddTimingRow("Words", 3);
    f.Seed("Words", 0, "hello world", 0, 1000, "X_Effect_Locked=True");
    f.Seed("Words", 1, "hello", 0, 500, "X_Effect_Locked=True");
    f.Seed("Words", 2, "etc", 0, 100);
    f.host.durationMS = 2010;
    const std::string before = f.Describe();

    auto r = f.Run("setTimingFixed", { { "track", "Words" }, { "ms", 500 }, { "discardMarks", true } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.host.lastRowsChanged);
    REQUIRE(t->GetEffectLayerCount() == 1);
    CHECK(MarkTimes(t) == Times{ { 0, 500 }, { 500, 1000 }, { 1000, 1500 }, { 1500, 2000 } });
    for (int i = 0; i < t->GetEffectLayer(0)->GetEffectCount(); ++i) {
        const Effect* e = t->GetEffectLayer(0)->GetEffect(i);
        CHECK(e->GetID() == i);
        CHECK(e->GetEffectName().empty());
        CHECK_FALSE(e->IsLocked());
    }
    RequireOneUndoStep(f, before, "Set Timing Interval");
    REQUIRE(f.Undo().RedoLastStep());
    CHECK(t->GetFixedTiming() == 500);
    CHECK(MarkTimes(t).size() == 4);

    // Another interval makes them again.
    const std::string half = f.Describe();
    REQUIRE(f.Run("setTimingFixed", { { "track", "Words" }, { "ms", 750 } }).code == 200);
    CHECK_FALSE(f.host.lastRowsChanged);
    CHECK(MarkTimes(t) == Times{ { 0, 750 }, { 750, 1500 }, { 1500, 2250 } });
    RequireOneUndoStep(f, half, "Set Timing Interval");

    // The same one changes nothing, and a variable track keeps its marks.
    const auto undoable = f.Undoable();
    REQUIRE(f.Run("setTimingFixed", { { "track", "Words" }, { "ms", 500 } }).code == 200);
    CHECK(f.Describe() == half);
    CHECK(f.Undoable() == undoable);
    REQUIRE(f.Run("setTimingFixed", { { "track", "Words" }, { "ms", 0 } }).code == 200);
    CHECK(MarkTimes(t).size() == 4);
}

TEST_CASE("Misc: setTimingFixed gives the marks the track has when it is opened again", "[automation][misc]") {
    const int ms = GENERATE(25, 60, 300, 5000);
    AutoShow show;
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(show.dir.path.string()));
    REQUIRE(ctx.OpenSequence(show.dir.Write("seq.xsq",
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xsequence BaseChannel=\"0\" ChanCtrlBasic=\"0\" ChanCtrlColor=\"0\" FixedPointTiming=\"1\" ModelBlending=\"true\">"
        "<head><version>2026.24</version><mediaFile></mediaFile><sequenceTiming>25 ms</sequenceTiming><sequenceType>Animation</sequenceType><sequenceDuration>1.010</sequenceDuration></head>"
        "<DisplayElements><Element collapsed=\"0\" type=\"timing\" name=\"Saved\" visible=\"1\" active=\"1\" views=\"\"/>"
        "<Element collapsed=\"0\" type=\"timing\" name=\"Made\" visible=\"1\" active=\"0\" views=\"\"/></DisplayElements>"
        "<EffectDB/><ColorPalettes/><ElementEffects><Element type=\"timing\" name=\"Saved\" fixed=\"" + std::to_string(ms) + "\"><EffectLayer/></Element>"
        "<Element type=\"timing\" name=\"Made\"><EffectLayer/></Element></ElementEffects></xsequence>")));
    auto* saved = dynamic_cast<TimingElement*>(ctx.GetSequenceElements().GetElement("Saved"));
    auto* made = dynamic_cast<TimingElement*>(ctx.GetSequenceElements().GetElement("Made"));
    REQUIRE(saved != nullptr);
    REQUIRE(made != nullptr);
    const std::map<int, size_t> marks = { { 25, 40 }, { 60, 20 }, { 300, 4 }, { 5000, 1 } };
    CHECK(MarkTimes(saved).size() == marks.at(ms));
    CHECK(saved->GetFixedTiming() == (ms == 60 ? 50 : ms));

    TestHost host(ctx);
    host.durationMS = 1010;
    auto r = RunSeqAutomation(host, "setTimingFixed", { { "track", "Made" }, { "ms", ms } });
    REQUIRE(r.has_value());
    INFO(r->body.dump());
    REQUIRE(r->code == 200);
    CHECK(r->body["ms"] == saved->GetFixedTiming());
    CHECK(made->GetFixedTiming() == saved->GetFixedTiming());
    CHECK(MarkTimes(made) == MarkTimes(saved));
}

TEST_CASE("Misc: setTimingFixed on a collaboration client only makes a track variable", "[automation][misc]") {
    AutoFixture f;
    auto* t = f.AddTimingRow("Beats");
    {
        SeqMutationGuard::Scope setup;
        t->SetFixedTiming(500);
    }
    f.host.collabClient = true;
    CHECK(f.Run("setTimingFixed", { { "track", "Beats" }, { "ms", 250 } }).code == 409);
    CHECK(t->GetFixedTiming() == 500);
    CHECK(f.Run("setTimingFixed", { { "track", "Beats" }, { "ms", 0 } }).code == 200);
    CHECK(t->GetFixedTiming() == 0);
}

TEST_CASE("Misc: symbols don't change locked effects", "[automation][misc]") {
    AutoFixture f;
    Effect* src = f.Seed("Grid", 0, "Bars", 0, 1000);
    Effect* locked = f.Seed("Line", 0, "On", 0, 1000);
    REQUIRE(f.Run("createSymbol", { { "name", "S" }, { "effect", Uid(src) } }).code == 200);
    locked->SetLocked(true);
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    auto link = f.Run("linkSymbol", { { "symbol", "S" }, { "effects", { Uid(locked) } } });
    INFO(link.body.dump());
    CHECK(link.code == 409);
    f.RequireNoChange(link, before, undoBefore);
    CHECK(locked->GetEffectName() == "On");

    // Linked while unlocked, then locked: an update would rewrite it.
    locked->SetLocked(false);
    REQUIRE(f.Run("linkSymbol", { { "symbol", "S" }, { "effects", { Uid(locked) } } }).code == 200);
    locked->SetLocked(true);
    Effect* other = f.Seed("Grid", 0, "Twinkle", 2000, 3000);
    auto upd = f.Run("updateSymbol", { { "symbol", "S" }, { "effect", Uid(other) } });
    INFO(upd.body.dump());
    CHECK(upd.code == 409);
    CHECK(locked->GetEffectName() == "Bars");
}
