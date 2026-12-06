#include "test_seq_automation_common.h"

// getSequenceSummary, getRows and findEffects.

using namespace seqauto_test;

namespace {

json Names(const json& effects) {
    json out = json::array();
    for (const auto& e : effects) out.push_back(e["name"]);
    return out;
}

json Starts(const json& effects) {
    json out = json::array();
    for (const auto& e : effects) out.push_back(e["start"]);
    return out;
}

struct QueryFixture : AutoFixture {
    Effect* bars1 = nullptr;
    Effect* bars2 = nullptr;
    Effect* on1 = nullptr;
    Effect* lineOn = nullptr;
    Effect* subOn = nullptr;
    Effect* layer1 = nullptr;
    Effect* mark = nullptr;

    QueryFixture() {
        bars2 = Seed("Grid", 0, "Bars", 5000, 6000, "E_CHOICE_Bars_Direction=down", "C_BUTTON_Palette1=#ff0000,C_CHECKBOX_Palette1=1");
        bars1 = Seed("Grid", 0, "Bars", 1000, 2000, "E_CHOICE_Bars_Direction=up,E_SLIDER_Bars_BarCount=4", "C_BUTTON_Palette1=#00ff00,C_CHECKBOX_Palette1=1");
        on1 = Seed("Grid", 0, "On", 3000, 4000);
        layer1 = Seed("Grid", 1, "Fire", 500, 9000);
        subOn = Seed("Grid/Top", 0, "On", 0, 700);
        lineOn = Seed("Line", 0, "On", 100, 200);
        AddTimingRow("Beats");
        mark = Seed("Beats", 0, "1", 1500, 1600);
        Seed("Beats", 0, "2", 3500, 3600);
    }
};

const json* RowNamed(const json& rows, const std::string& n) {
    for (const auto& r : rows) {
        if (r["name"] == n) return &r;
    }
    return nullptr;
}

} // namespace

TEST_CASE("Query: getSequenceSummary describes rows, counts and types", "[automation][query]") {
    QueryFixture f;
    auto r = f.Run("getSequenceSummary");
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["name"] == "Test");
    REQUIRE(r.body["frameMS"] == 25);
    REQUIRE(r.body["duration"] == 60000);
    REQUIRE(r.body.contains("file"));
    REQUIRE(r.body.contains("media"));
    REQUIRE(r.body["timingTracks"] == json::array({ "Beats" }));

    const json& rows = r.body["rows"];
    const json* grid = RowNamed(rows, "Grid");
    REQUIRE(grid != nullptr);
    REQUIRE((*grid)["type"] == "model");
    REQUIRE((*grid)["layers"] == 2);
    REQUIRE((*grid)["effects"] == 4);
    const json* top = RowNamed(rows, "Grid/Top");
    REQUIRE(top != nullptr);
    REQUIRE((*top)["type"] == "submodel");
    REQUIRE((*top)["parent"] == "Grid");
    REQUIRE((*top)["effects"] == 1);
    const json* beats = RowNamed(rows, "Beats");
    REQUIRE(beats != nullptr);
    REQUIRE((*beats)["type"] == "timing");
    REQUIRE((*beats)["effects"] == 2);
    REQUIRE((*RowNamed(rows, "Line"))["effects"] == 1);

    REQUIRE(r.body["effectTypes"]["Bars"] == 2);
    REQUIRE(r.body["effectTypes"]["On"] == 3);
    REQUIRE(r.body["effectTypes"]["Fire"] == 1);
    REQUIRE_FALSE(r.body["effectTypes"].contains("1"));
}

TEST_CASE("Query: sub rows without effects only with allSubRows; groups are typed", "[automation][query]") {
    QueryFixture f;
    f.AddModelRow("All");
    auto plain = f.Run("getRows");
    REQUIRE(plain.code == 200);
    REQUIRE((*RowNamed(plain.body["rows"], "All"))["type"] == "group");
    bool anyStrand = false;
    for (const auto& r : plain.body["rows"]) {
        if (r["type"] == "strand") anyStrand = true;
    }
    REQUIRE_FALSE(anyStrand);

    auto all = f.Run("getRows", { { "allSubRows", true } });
    bool strandSeen = false;
    for (const auto& r : all.body["rows"]) {
        if (r["type"] == "strand") {
            strandSeen = true;
            const std::string n = r["name"];
            REQUIRE(r["parent"] == n.substr(0, n.find('/')));
            REQUIRE(r["effects"] == 0);
        }
    }
    REQUIRE(strandSeen);
    REQUIRE(all.body["rows"].size() > plain.body["rows"].size());
    REQUIRE_FALSE(all.body.contains("effectTypes"));

    json order = json::array();
    for (const auto& r : plain.body["rows"]) order.push_back(r["name"]);
    REQUIRE(order == json::array({ "Beats", "Grid", "Grid/Top", "Line", "All" }));
}

TEST_CASE("Query: findEffects without filters lists model and sub-row effects in order", "[automation][query]") {
    QueryFixture f;
    auto r = f.Run("findEffects");
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["total"] == 6);
    REQUIRE(r.body["truncated"] == false);
    const json& e = r.body["effects"];
    REQUIRE(Names(e) == json::array({ "Bars", "On", "Bars", "Fire", "On", "On" }));
    REQUIRE(Starts(e) == json::array({ 1000, 3000, 5000, 500, 0, 100 }));
    REQUIRE(e[3]["layer"] == 1);
    REQUIRE(e[4]["row"] == "Grid/Top");
    REQUIRE(e[5]["row"] == "Line");
    REQUIRE_FALSE(e[0].contains("settings"));
    REQUIRE(e[0]["uid"] == Uid(f.bars1));
}

TEST_CASE("Query: findEffects row filters", "[automation][query]") {
    QueryFixture f;
    auto g = f.Run("findEffects", { { "rows", json::array({ "Grid" }) } });
    REQUIRE(g.body["total"] == 5);
    auto gNoSub = f.Run("findEffects", { { "rows", json::array({ "Grid" }) }, { "includeSubRows", false } });
    REQUIRE(gNoSub.body["total"] == 4);
    auto sub = f.Run("findEffects", { { "rows", json::array({ "Grid/Top" }) }, { "includeSubRows", false } });
    REQUIRE(sub.body["total"] == 1);
    auto noSubAtAll = f.Run("findEffects", { { "includeSubRows", false } });
    REQUIRE(noSubAtAll.body["total"] == 5);
    auto pre = f.Run("findEffects", { { "rowPrefix", "Gr" } });
    REQUIRE(pre.body["total"] == 5);
    auto preLine = f.Run("findEffects", { { "rowPrefix", "Li" } });
    REQUIRE(preLine.body["total"] == 1);
    auto both = f.Run("findEffects", { { "rows", json::array({ "Grid", "Line" }) }, { "rowPrefix", "Li" } });
    REQUIRE(both.body["total"] == 1);
    auto single = f.Run("findEffects", { { "rows", "Line" } });
    REQUIRE(single.body["total"] == 1);
}

TEST_CASE("Query: findEffects type, window, layer and settings filters", "[automation][query]") {
    QueryFixture f;
    auto t = f.Run("findEffects", { { "types", json::array({ "Bars", "Fire" }) } });
    REQUIRE(t.body["total"] == 3);

    auto w = f.Run("findEffects", { { "rows", json::array({ "Grid" }) }, { "start", 1500 }, { "end", 3500 } });
    REQUIRE(Starts(w.body["effects"]) == json::array({ 1000, 3000, 500 }));
    auto edge = f.Run("findEffects", { { "rows", json::array({ "Grid" }) }, { "start", 2000 }, { "end", 3000 } });
    REQUIRE(Names(edge.body["effects"]) == json::array({ "Fire" }));
    auto startOnly = f.Run("findEffects", { { "rows", json::array({ "Grid" }) }, { "start", 5500 } });
    REQUIRE(Starts(startOnly.body["effects"]) == json::array({ 5000, 500 }));
    auto endOnly = f.Run("findEffects", { { "rows", json::array({ "Grid" }) }, { "includeSubRows", false }, { "end", 1000 } });
    REQUIRE(Names(endOnly.body["effects"]) == json::array({ "Fire" }));

    auto l0 = f.Run("findEffects", { { "layers", json::array({ 0 }) } });
    REQUIRE(l0.body["total"] == 5);
    auto l1 = f.Run("findEffects", { { "layers", json::array({ 1 }) } });
    REQUIRE(l1.body["total"] == 1);
    REQUIRE(l1.body["effects"][0]["name"] == "Fire");

    auto up = f.Run("findEffects", { { "settingsMatch", { { "E_CHOICE_Bars_Direction", "up" } } } });
    REQUIRE(up.body["total"] == 1);
    REQUIRE(up.body["effects"][0]["uid"] == Uid(f.bars1));
    auto pal = f.Run("findEffects", { { "settingsMatch", { { "C_BUTTON_Palette1", "#ff0000" } } } });
    REQUIRE(pal.body["total"] == 1);
    REQUIRE(pal.body["effects"][0]["uid"] == Uid(f.bars2));
    auto num = f.Run("findEffects", { { "settingsMatch", { { "E_SLIDER_Bars_BarCount", 4 } } } });
    REQUIRE(num.body["total"] == 1);
    auto none = f.Run("findEffects", { { "settingsMatch", { { "E_CHOICE_Bars_Direction", "left" } } } });
    REQUIRE(none.body["total"] == 0);
    auto missingKey = f.Run("findEffects", { { "settingsMatch", { { "E_NOPE", "" } } } });
    REQUIRE(missingKey.body["total"] == 0);
    auto both = f.Run("findEffects", { { "settingsMatch", { { "E_CHOICE_Bars_Direction", "up" }, { "E_SLIDER_Bars_BarCount", "9" } } } });
    REQUIRE(both.body["total"] == 0);

    auto combined = f.Run("findEffects", { { "rows", json::array({ "Grid" }) }, { "types", json::array({ "Bars" }) },
                                           { "start", 4000 }, { "layers", json::array({ 0 }) },
                                           { "settingsMatch", { { "E_CHOICE_Bars_Direction", "down" } } } });
    REQUIRE(combined.body["total"] == 1);
    REQUIRE(combined.body["effects"][0]["uid"] == Uid(f.bars2));
}

TEST_CASE("Query: findEffects paging reports total and truncated", "[automation][query]") {
    QueryFixture f;
    auto p1 = f.Run("findEffects", { { "limit", 2 } });
    REQUIRE(p1.body["effects"].size() == 2);
    REQUIRE(p1.body["total"] == 6);
    REQUIRE(p1.body["truncated"] == true);
    auto p2 = f.Run("findEffects", { { "limit", 2 }, { "offset", 2 } });
    REQUIRE(p2.body["effects"].size() == 2);
    REQUIRE(p2.body["truncated"] == true);
    REQUIRE(p2.body["effects"][0]["start"] == 5000);
    auto p3 = f.Run("findEffects", { { "limit", 2 }, { "offset", 4 } });
    REQUIRE(p3.body["effects"].size() == 2);
    REQUIRE(p3.body["truncated"] == false);
    auto past = f.Run("findEffects", { { "offset", 50 } });
    REQUIRE(past.body["effects"].empty());
    REQUIRE(past.body["total"] == 6);
    REQUIRE(past.body["truncated"] == false);
    REQUIRE(f.Run("findEffects", { { "limit", 20000 } }).code == 200);
}

TEST_CASE("Query: findEffects include options", "[automation][query]") {
    QueryFixture f;
    auto r = f.Run("findEffects", { { "rows", json::array({ "Grid" }) }, { "types", json::array({ "Bars" }) },
                                    { "include", json::array({ "settings", "colors" }) } });
    const json& e = r.body["effects"][0];
    REQUIRE(e["settings"]["E_CHOICE_Bars_Direction"] == "up");
    REQUIRE(e["colors"] == json::array({ "#00FF00" }));
    REQUIRE_FALSE(e.contains("palette"));
    auto all = f.Run("findEffects", { { "types", json::array({ "Bars" }) }, { "include", "all" } });
    REQUIRE(all.body["effects"][0].contains("palette"));
}

TEST_CASE("Query: timing marks only when asked", "[automation][query]") {
    QueryFixture f;
    f.AddTimingRow("Other");
    f.Seed("Other", 0, "x", 0, 100);
    REQUIRE(f.Run("findEffects").body["total"] == 6);

    auto all = f.Run("findEffects", { { "includeTiming", true } });
    REQUIRE(all.body["total"] == 9);
    REQUIRE(all.body["effects"][0]["row"] == "Beats");
    REQUIRE(all.body["effects"][2]["row"] == "Other");

    auto named = f.Run("findEffects", { { "rows", json::array({ "Beats" }) } });
    REQUIRE(named.body["total"] == 2);
    REQUIRE(named.body["effects"][0]["uid"] == Uid(f.mark));
    REQUIRE(named.body["effects"][0]["label"] == "1");
    REQUIRE(named.body["effects"][0]["start"] == 1500);

    auto win = f.Run("findEffects", { { "rows", json::array({ "Beats" }) }, { "start", 3000 } });
    REQUIRE(win.body["total"] == 1);
}

TEST_CASE("Query: argument errors", "[automation][query]") {
    QueryFixture f;
    auto unknown = f.Run("findEffects", { { "rows", json::array({ "Grid", "Nope", "Nada" }) } });
    REQUIRE(unknown.code == 404);
    const std::string msg = unknown.body["msg"].get<std::string>();
    REQUIRE(msg.find("Nope") != std::string::npos);
    REQUIRE(msg.find("Nada") != std::string::npos);

    REQUIRE(f.Run("findEffects", { { "rows", 5 } }).code == 400);
    REQUIRE(f.Run("findEffects", { { "types", json::array({ 1 }) } }).code == 400);
    REQUIRE(f.Run("findEffects", { { "start", "abc" } }).code == 400);
    REQUIRE(f.Run("findEffects", { { "start", 10 }, { "end", 5 } }).code == 400);
    REQUIRE(f.Run("findEffects", { { "limit", 0 } }).code == 400);
    REQUIRE(f.Run("findEffects", { { "limit", 20001 } }).code == 400);
    REQUIRE(f.Run("findEffects", { { "offset", -1 } }).code == 400);
    REQUIRE(f.Run("findEffects", { { "layers", json::array({ "a" }) } }).code == 400);
    REQUIRE(f.Run("findEffects", { { "layers", json::array({ -1 }) } }).code == 400);
    REQUIRE(f.Run("findEffects", { { "settingsMatch", "x" } }).code == 400);
    REQUIRE(f.Run("findEffects", { { "settingsMatch", { { "k", nullptr } } } }).code == 400);
    REQUIRE(f.Run("findEffects", { { "includeTiming", "maybe" } }).code == 400);
    REQUIRE(f.Run("getSequenceSummary", { { "allSubRows", "maybe" } }).code == 400);
    REQUIRE(f.Run("getRows", { { "allSubRows", "maybe" } }).code == 400);

    f.host.open = false;
    REQUIRE(f.Run("getSequenceSummary").code == 503);
    REQUIRE(f.Run("getRows").code == 503);
    REQUIRE(f.Run("findEffects").code == 503);
}

TEST_CASE("Query: reads never change the sequence or the undo history", "[automation][query]") {
    QueryFixture f;
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    const uint64_t serial = f.History();
    f.Run("getSequenceSummary", { { "allSubRows", true } });
    f.Run("getRows");
    f.Run("findEffects", { { "include", "all" }, { "includeTiming", true } });
    f.Run("findEffects", { { "rows", json::array({ "Nope" }) } });
    REQUIRE(f.Describe() == before);
    REQUIRE(f.Undoable() == undoBefore);
    REQUIRE(f.History() == serial);
    REQUIRE(f.host.afterEdits == 0);
}

TEST_CASE("Query: the commands are registered read-only", "[automation][query]") {
    for (const char* n : { "getSequenceSummary", "getRows", "findEffects" }) {
        const SeqAutomationCommand* c = FindSeqAutomationCommand(n);
        REQUIRE(c != nullptr);
        REQUIRE_FALSE(c->edits);
        REQUIRE_FALSE(c->structural);
        REQUIRE(c->needsSequence);
        REQUIRE_FALSE(c->description.empty());
        REQUIRE(c->inputSchema["type"] == "object");
    }
}
