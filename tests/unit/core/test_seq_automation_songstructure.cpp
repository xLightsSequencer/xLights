#include "test_seq_automation_common.h"

// getSongStructure / setSongStructure.

using namespace seqauto_test;

namespace {

json TwoViews() {
    return json::array({
        { { "name", "Main" }, { "regions", json::array({
            { { "name", "Intro" }, { "start", 0 }, { "end", 10000 }, { "color", "#FF0000" } },
            { { "name", "Verse" }, { "start", 10000 }, { "end", 30000 } } }) } },
        { { "name", "Alt" }, { "regions", json::array({ { { "name", "All" }, { "start", 0 }, { "end", 60000 }, { "color", "#80112233" } } }) } } });
}

} // namespace

TEST_CASE("Song structure: get on an empty sequence", "[automation][songstructure]") {
    AutoFixture f;
    auto r = f.Run("getSongStructure");
    REQUIRE(r.code == 200);
    REQUIRE(r.body["views"].empty());
    REQUIRE(r.body["activeView"] == -1);
}

TEST_CASE("Song structure: set then get round-trips in one undo step", "[automation][songstructure]") {
    AutoFixture f;
    auto r = f.Run("setSongStructure", { { "views", TwoViews() }, { "label", "Structure" }, { "activeView", 1 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["changed"] == true);
    REQUIRE(r.body["undo"] == "Structure");

    auto g = f.Run("getSongStructure");
    REQUIRE(g.body["views"].size() == 2);
    REQUIRE(g.body["activeView"] == 1);
    REQUIRE(g.body["views"][0]["name"] == "Main");
    auto& regs = g.body["views"][0]["regions"];
    REQUIRE(regs.size() == 2);
    REQUIRE(regs[0]["name"] == "Intro");
    REQUIRE(regs[0]["start"] == 0);
    REQUIRE(regs[0]["end"] == 10000);
    REQUIRE(regs[0]["color"] == "#40FF0000");
    REQUIRE(regs[1]["color"] == "#404CAF50"); // second palette colour
    REQUIRE(g.body["views"][1]["regions"][0]["color"] == "#80112233");

    // Setting the same structure again changes nothing and records nothing.
    const auto undoBefore = f.Undoable();
    auto again = f.Run("setSongStructure", { { "views", g.body["views"] } });
    REQUIRE(again.code == 200);
    REQUIRE(again.body["changed"] == false);
    REQUIRE(f.Undoable() == undoBefore);
}

TEST_CASE("Song structure: undo restores the previous structure", "[automation][songstructure]") {
    AutoFixture f;
    REQUIRE(f.Run("setSongStructure", { { "views", TwoViews() } }).code == 200);
    json second = json::array({ { { "name", "Only" }, { "regions", json::array({ { { "name", "X" }, { "start", 5 }, { "end", 50 } } }) } } });
    REQUIRE(f.Run("setSongStructure", { { "views", second } }).code == 200);
    REQUIRE(f.Run("getSongStructure").body["views"].size() == 1);

    REQUIRE(f.se.get_undo_mgr().CanUndo());
    f.se.get_undo_mgr().UndoLastStep();
    auto g = f.Run("getSongStructure");
    REQUIRE(g.body["views"].size() == 2);
    REQUIRE(g.body["views"][0]["regions"].size() == 2);

    f.se.get_undo_mgr().UndoLastStep();
    REQUIRE(f.Run("getSongStructure").body["views"].empty());
}

TEST_CASE("Song structure: bad arguments are refused and change nothing", "[automation][songstructure]") {
    AutoFixture f;
    REQUIRE(f.Run("setSongStructure", { { "views", TwoViews() } }).code == 200);
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    const json beforeJson = f.Run("getSongStructure").body;

    auto region = [](json r) { return json::array({ { { "name", "V" }, { "regions", json::array({ r }) } } }); };
    const std::vector<json> bad = {
        json::object(),                                                     // no views
        json("nope"),                                                       // not an array (as the views value)
        json::array({ 5 }),                                                 // view not an object
        json::array({ { { "regions", json::array() } } }),                  // no name
        json::array({ { { "name", "V" } } }),                               // no regions
        json::array({ { { "name", "V" }, { "regions", json::array() } }, { { "name", "V" }, { "regions", json::array() } } }), // dup name
        region({ { "start", 0 } }),                                         // no end
        region({ { "start", 100 }, { "end", 100 }, { "name", "x" } }),      // empty region
        region({ { "start", 200 }, { "end", 100 }, { "name", "x" } }),      // backwards
        region({ { "start", -5 }, { "end", 100 }, { "name", "x" } }),       // negative
        region({ { "start", 0 }, { "end", 60001 }, { "name", "x" } }),      // beyond the sequence
        region({ { "start", 0 }, { "end", 100 }, { "color", "red" } }),     // bad color
        json::array({ { { "name", "V" }, { "regions", json::array({
            { { "start", 1000 }, { "end", 2000 } }, { { "start", 1500 }, { "end", 2500 } } }) } } }), // overlap
        json::array({ { { "name", "V" }, { "regions", json::array({
            { { "start", 3000 }, { "end", 4000 } }, { { "start", 1000 }, { "end", 2000 } } }) } } }), // unsorted
    };
    int i = 0;
    for (const json& v : bad) {
        INFO("case " << i++);
        json args = { { "views", v } };
        if (v.is_object() && v.empty()) args = json::object();
        auto r = f.Run("setSongStructure", args);
        INFO(r.body.dump());
        f.RequireNoChange(r, before, undoBefore);
        REQUIRE(r.code == 400);
        REQUIRE(f.Run("getSongStructure").body == beforeJson);
    }
    REQUIRE(f.Run("setSongStructure", { { "views", TwoViews() }, { "activeView", 5 } }).code == 400);
}

TEST_CASE("Song structure: an empty views array clears it", "[automation][songstructure]") {
    AutoFixture f;
    REQUIRE(f.Run("setSongStructure", { { "views", TwoViews() } }).code == 200);
    REQUIRE(f.Run("setSongStructure", { { "views", json::array() } }).code == 200);
    REQUIRE(f.Run("getSongStructure").body["views"].empty());
}

TEST_CASE("Song structure: a row-limited session refuses it", "[automation][songstructure]") {
    AutoFixture f;
    SeqAutomationSessions table;
    f.host.sessions = &table;
    f.host.requireConsent = true;
    auto req = f.Run("requestEditSession", { { "client", "Claude" }, { "purpose", "Structure" }, { "rows", json::array({ "Grid" }) } });
    REQUIRE(req.code == 200);
    const std::string id = req.body["request"];
    REQUIRE(table.Approve(id, f.host.now));
    const std::string token = f.Run("getEditSession", { { "request", id } }).body["session"];

    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    auto r = f.Run("setSongStructure", { { "session", token }, { "views", TwoViews() } });
    INFO(r.body.dump());
    REQUIRE(r.code == 409);
    f.RequireNoChange(r, before, undoBefore);
    REQUIRE(f.se.GetSongStructureManager().GetViews().empty());
}

TEST_CASE("Song structure: changing only the active view is an undoable edit", "[automation][songstructure]") {
    AutoFixture f;
    REQUIRE(f.Run("setSongStructure", { { "views", TwoViews() }, { "activeView", 0 } }).code == 200);
    const unsigned changes = f.se.GetChangeCount();
    const auto views = f.Run("getSongStructure").body["views"];

    auto r = f.Run("setSongStructure", { { "views", views }, { "activeView", 1 } });
    REQUIRE(r.code == 200);
    CHECK(r.body["changed"] == true);
    CHECK(r.body["activeView"] == 1);
    CHECK(f.se.GetChangeCount() > changes);

    f.se.get_undo_mgr().UndoLastStep();
    CHECK(f.Run("getSongStructure").body["activeView"] == 0);
    f.se.get_undo_mgr().RedoLastStep();
    CHECK(f.Run("getSongStructure").body["activeView"] == 1);

    // Naming the view that is already active changes nothing.
    const auto undoBefore = f.Undoable();
    auto same = f.Run("setSongStructure", { { "views", views }, { "activeView", 1 } });
    CHECK(same.body["changed"] == false);
    CHECK(f.Undoable() == undoBefore);
}
