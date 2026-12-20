#include "test_seq_automation_common.h"

// The SeqAutomation dispatcher, its shared helpers and getEffect.

using namespace seqauto_test;

TEST_CASE("Automation: unknown commands fall through, bad args and no sequence are refused", "[automation]") {
    AutoFixture f;
    REQUIRE_FALSE(RunSeqAutomation(f.host, "noSuchCommand", json::object()).has_value());

    auto r = RunSeqAutomation(f.host, "getEffect", json::array());
    REQUIRE(r.has_value());
    REQUIRE(r->code == 400);
    REQUIRE(r->body["worked"] == false);

    f.host.open = false;
    auto noSeq = f.Run("getEffect", { { "uid", "1" } });
    REQUIRE(noSeq.code == 503);
}

TEST_CASE("Automation: getEffect finds effects by uid on model, submodel and timing rows", "[automation]") {
    AutoFixture f;
    Effect* e = f.Seed("Grid", 0, "Bars", 1000, 2000, "E_SLIDER_Bars_BarCount=4",
                       "C_BUTTON_Palette1=#ff0000,C_CHECKBOX_Palette1=1,C_BUTTON_Palette2=#00ff00,C_CHECKBOX_Palette2=0,C_BUTTON_Palette3=#0000FF,C_CHECKBOX_Palette3=1");
    Effect* sub = f.Seed("Grid/Top", 0, "On", 0, 500);
    f.AddTimingRow("Beats");
    Effect* mark = f.Seed("Beats", 0, "1", 0, 500);

    auto r = f.Run("getEffect", { { "uid", Uid(e) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    const json& j = r.body["effect"];
    REQUIRE(j["uid"] == Uid(e));
    REQUIRE(j["row"] == "Grid");
    REQUIRE(j["layer"] == 0);
    REQUIRE(j["name"] == "Bars");
    REQUIRE(j["start"] == 1000);
    REQUIRE(j["end"] == 2000);
    REQUIRE(j["settings"]["E_SLIDER_Bars_BarCount"] == "4");
    REQUIRE(j["colors"] == json::array({ "#FF0000", "#0000FF" }));

    auto rs = f.Run("getEffect", { { "uid", Uid(sub) }, { "include", json::array() } });
    REQUIRE(rs.code == 200);
    REQUIRE(rs.body["effect"]["row"] == "Grid/Top");
    REQUIRE_FALSE(rs.body["effect"].contains("settings"));

    auto rm = f.Run("getEffect", { { "uid", Uid(mark) } });
    REQUIRE(rm.code == 200);
    REQUIRE(rm.body["effect"]["row"] == "Beats");
    REQUIRE(rm.body["effect"]["name"] == "1");
}

TEST_CASE("Automation: an effect's uid survives a sort that changes its position id", "[automation]") {
    AutoFixture f;
    Effect* late = f.Seed("Grid", 0, "On", 5000, 6000);
    const std::string uid = Uid(late);
    const int idBefore = late->GetID();
    f.Seed("Grid", 0, "On", 0, 1000); // sorts in front of it
    REQUIRE(late->GetID() != idBefore);
    auto r = f.Run("getEffect", { { "uid", uid } });
    REQUIRE(r.code == 200);
    REQUIRE(r.body["effect"]["start"] == 5000);
}

TEST_CASE("Automation: getEffect argument errors", "[automation]") {
    AutoFixture f;
    REQUIRE(f.Run("getEffect").code == 400);
    REQUIRE(f.Run("getEffect", { { "uid", "abc" } }).code == 400);
    REQUIRE(f.Run("getEffect", { { "uid", "-3" } }).code == 400);
    REQUIRE(f.Run("getEffect", { { "uid", "987654321" } }).code == 404);
}

TEST_CASE("Automation helpers: settings conversion keeps commas, quotes and removals", "[automation]") {
    std::string err;
    json in = { { "E_TEXTCTRL_Text", "Hello, \"world\" & co" }, { "E_SLIDER_X", 5 }, { "E_CHECKBOX_Y", true } };
    auto native = SeqAuto::ToNativeSettings(in, err);
    REQUIRE(native.has_value());
    SettingsMap m;
    m.Parse(nullptr, *native, "");
    REQUIRE(m["E_TEXTCTRL_Text"] == "Hello, \"world\" & co");
    REQUIRE(m["E_SLIDER_X"] == "5");
    REQUIRE(m["E_CHECKBOX_Y"] == "1");

    auto ch = SeqAuto::ToSettingsChange(json{ { "A", "1" }, { "B", nullptr } }, false, err);
    REQUIRE(ch.has_value());
    REQUIRE_FALSE(ch->replaceAll);
    REQUIRE(ch->keys.at("A") == std::optional<std::string>("1"));
    REQUIRE(ch->keys.at("B") == std::nullopt);

    REQUIRE_FALSE(SeqAuto::ToSettingsChange(json{ { "A", json::array() } }, false, err).has_value());
    REQUIRE_FALSE(err.empty());
}

TEST_CASE("Automation helpers: argument readers accept numbers and numeric strings", "[automation]") {
    std::string err;
    json a = { { "n", 5 }, { "s", "7" }, { "f", 2.6 }, { "bad", "x" }, { "b", "true" } };
    REQUIRE(SeqAuto::IntOr(a, "n", 0, err) == 5);
    REQUIRE(SeqAuto::IntOr(a, "s", 0, err) == 7);
    REQUIRE(SeqAuto::IntOr(a, "f", 0, err) == 3);
    REQUIRE(SeqAuto::IntOr(a, "missing", 9, err) == 9);
    REQUIRE(err.empty());
    REQUIRE(SeqAuto::IntOr(a, "bad", 1, err) == 1);
    REQUIRE_FALSE(err.empty());
    err.clear();
    REQUIRE(SeqAuto::BoolOr(a, "b", false, err));
    REQUIRE(SeqAuto::ParseUid(json("12")) == std::optional<SeqObjectId>(12));
    REQUIRE_FALSE(SeqAuto::ParseUid(json("0")).has_value());
}

TEST_CASE("Automation helpers: frame snapping and row lookup", "[automation]") {
    AutoFixture f; // 25 ms frames
    REQUIRE(SeqAuto::SnapMS(f.host, 1012) == 1000);
    REQUIRE(SeqAuto::SnapMS(f.host, 1013) == 1025);
    REQUIRE(SeqAuto::FindRow(f.host, "Grid/Top") != nullptr);
    REQUIRE(SeqAuto::FindRow(f.host, "Grid/Strand 1") != nullptr);
    REQUIRE(SeqAuto::FindRow(f.host, "Nope") == nullptr);
    REQUIRE(SeqAuto::KindOf(f.host, SeqAuto::FindRow(f.host, "Grid/Top")) == SeqAuto::RowKind::SubModel);

    auto rows = SeqAuto::AllRows(f.host, true, false);
    std::vector<std::string> names;
    for (auto* r : rows) names.push_back(r->GetFullName());
    REQUIRE(names.front() == "Grid");
    REQUIRE(std::find(names.begin(), names.end(), "Grid/Top") != names.end());
    REQUIRE(std::find(names.begin(), names.end(), "Line") != names.end());
}

TEST_CASE("Automation helpers: RunEdit is one undo step, and a failure leaves no trace", "[automation]") {
    AutoFixture f;
    Element* grid = f.se.GetElement("Grid");
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();

    auto failed = SeqAuto::RunEdit(f.host, "Test Edit", false, [&]() {
        f.se.GetCommandExecutor().AddEffect(grid->GetEffectLayer(0), "On", "", "", 0, 1000, 0, false);
        return SeqAuto::Refused("changed my mind");
    });
    f.RequireNoChange(failed, before, undoBefore);

    const int edits = f.host.afterEdits;
    auto ok = SeqAuto::RunEdit(f.host, "Test Edit", false, [&]() {
        f.se.GetCommandExecutor().AddEffect(grid->GetEffectLayer(0), "On", "", "", 0, 1000, 0, false);
        f.se.GetCommandExecutor().AddEffect(grid->GetEffectLayer(0), "On", "", "", 2000, 3000, 0, false);
        return SeqAuto::Ok();
    });
    REQUIRE(ok.code == 200);
    REQUIRE(ok.body["undo"] == "Test Edit");
    REQUIRE(f.host.afterEdits == edits + 1);
    REQUIRE(grid->GetEffectLayer(0)->GetEffectCount() == 2);
    REQUIRE(f.Undo().GetUndoString() == "Undo: Test Edit");
    REQUIRE(f.Undo().UndoLastStep());
    REQUIRE(f.Describe() == before);
}

TEST_CASE("Automation helpers: RefOf and FindEffect report 0-based layer indexes", "[automation]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 0, 1000);
    Effect* second = f.Seed("Grid", 1, "On", 0, 1000);
    REQUIRE(SeqAuto::RefOf(second).layerIndex == 1);
    REQUIRE(SeqAuto::FindEffect(f.host, second->GetUid()).layerIndex == 1);
    auto r = f.Run("getEffect", { { "uid", Uid(second) } });
    REQUIRE(r.body["effect"]["layer"] == 1);
}
