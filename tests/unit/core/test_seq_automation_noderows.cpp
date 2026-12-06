#include "test_seq_automation_common.h"

#include "collab/CollabRoles.h"
#include "render/CommandExecutor.h"

// Node rows: the per-node layers a strand row expands into, addressed as
// "Model/Strand N/Node M".

using namespace seqauto_test;

namespace {

json AddOp(const std::string& row, int start, int end, const char* name = "On") {
    return { { "op", "add" }, { "row", row }, { "name", name }, { "start", start }, { "end", end } };
}

json Edit(AutoFixture& f, const json& ops, const json& extra = json::object()) {
    json args = extra;
    args["ops"] = ops;
    return f.Run("editEffects", args).body;
}

struct Recorder : ICommandObserver {
    std::vector<std::vector<SeqObjectId>> rows;
    void OnCommandApplied(const SequenceCommand& applied, const SequenceCommand&) override { rows.push_back(Collab::CommandRows(applied)); }
};

} // namespace

TEST_CASE("Node rows: names resolve, and getRows lists them only on request", "[automation][noderows]") {
    AutoFixture f;
    auto* strand = dynamic_cast<StrandElement*>(f.se.GetElement("Grid/Strand 2"));
    REQUIRE(strand != nullptr);
    REQUIRE(strand->GetNodeLayerCount() >= 2);

    auto node = SeqAuto::FindNodeRow(f.host, "Grid/Strand 2/Node 2");
    REQUIRE(node);
    CHECK(node.strand == strand);
    CHECK(node.node == 1);
    CHECK(node.layer == strand->GetNodeLayer(1));
    CHECK(SeqAuto::NodeRowName(strand, 1) == "Grid/Strand 2/Node 2");
    CHECK_FALSE(SeqAuto::FindNodeRow(f.host, "Grid/Strand 2/Node 0"));
    CHECK_FALSE(SeqAuto::FindNodeRow(f.host, "Grid/Strand 2/Node 99"));
    CHECK_FALSE(SeqAuto::FindNodeRow(f.host, "Grid/Strand 2/Node x"));
    CHECK_FALSE(SeqAuto::FindNodeRow(f.host, "Grid/Nope/Node 1"));
    CHECK(SeqAuto::FindRow(f.host, "Grid/Strand 2/Node 2") == nullptr);

    // A name the model gave the node finds it too, while the number keeps working.
    {
        SeqMutationGuard::Scope setup;
        strand->GetNodeLayer(2)->SetNodeName("Tip");
    }
    CHECK(SeqAuto::FindNodeRow(f.host, "Grid/Strand 2/Tip").node == 2);
    CHECK(SeqAuto::FindNodeRow(f.host, "Grid/Strand 2/Node 3").node == 2);

    json plain = f.Run("getRows", { { "allSubRows", true } }).body;
    for (const auto& r : plain["rows"]) CHECK(r["type"] != "node");

    f.Run("editEffects", { { "ops", json::array({ AddOp("Grid/Strand 2/Node 2", 0, 500) }) } });
    json some = f.Run("getRows", { { "includeNodes", true } }).body;
    int nodes = 0;
    for (const auto& r : some["rows"]) {
        if (r["type"] != "node") continue;
        ++nodes;
        CHECK(r["name"] == "Grid/Strand 2/Node 2");
        CHECK(r["parent"] == "Grid/Strand 2");
        CHECK(r["layers"] == 1);
        CHECK(r["effects"] == 1);
    }
    CHECK(nodes == 1);
    json all = f.Run("getRows", { { "includeNodes", true }, { "allSubRows", true } }).body;
    int every = 0;
    for (const auto& r : all["rows"]) every += r["type"] == "node";
    CHECK(every > 1);
}

TEST_CASE("Node rows: effects can be added, read, updated, moved and deleted", "[automation][noderows]") {
    AutoFixture f;
    const std::string row = "Grid/Strand 1/Node 3";
    json add = Edit(f, json::array({ AddOp(row, 100, 600) }));
    INFO(add.dump());
    REQUIRE(add["results"][0]["row"] == row);
    REQUIRE(add["results"][0]["layer"] == 0);
    const std::string uid = add["results"][0]["uid"];
    auto* strand = dynamic_cast<StrandElement*>(f.se.GetElement("Grid/Strand 1"));
    REQUIRE(strand->GetNodeLayer(2)->GetEffectCount() == 1);
    REQUIRE(strand->GetNodeLayer(0)->GetEffectCount() == 0);

    json got = f.Run("getEffect", { { "uid", uid } }).body;
    CHECK(got["effect"]["row"] == row);
    CHECK(got["effect"]["name"] == "On");
    CHECK(got["effect"]["layer"] == 0);

    // findEffects: named explicitly, or on request; not by default.
    json named = f.Run("findEffects", { { "rows", json::array({ row }) } }).body;
    REQUIRE(named["total"] == 1);
    CHECK(named["effects"][0]["row"] == row);
    CHECK(f.Run("findEffects", json::object()).body["total"] == 0);
    CHECK(f.Run("findEffects", { { "includeNodes", true } }).body["total"] == 1);
    CHECK(f.Run("findEffects", { { "rows", json::array({ "Grid/Strand 1" }) }, { "includeNodes", true } }).body["total"] == 1);
    CHECK(f.Run("findEffects", { { "rows", json::array({ "Grid/Strand 2" }) }, { "includeNodes", true } }).body["total"] == 0);
    CHECK(f.Run("findEffects", { { "rows", json::array({ "Grid/Strand 1/Node 9" }) } }).code == 404);

    // One undo step per command.
    CHECK(f.Run("undo").code == 200);
    CHECK(strand->GetNodeLayer(2)->GetEffectCount() == 0);
    CHECK(f.Run("redo").code == 200);
    REQUIRE(strand->GetNodeLayer(2)->GetEffectCount() == 1);
    const std::string uid2 = Uid(strand->GetNodeLayer(2)->GetEffect(0));

    // update, retime
    json upd = Edit(f, json::array({ { { "op", "update" }, { "uid", uid2 }, { "start", 200 }, { "end", 800 }, { "name", "Bars" } } }));
    INFO(upd.dump());
    CHECK(upd["results"][0]["start"] == 200);
    CHECK(upd["results"][0]["name"] == "Bars");
    CHECK(upd["results"][0]["row"] == row);

    // move to another node row, and onto an ordinary row
    json mv = Edit(f, json::array({ { { "op", "move" }, { "uid", uid2 }, { "row", "Grid/Strand 1/Node 1" } } }));
    INFO(mv.dump());
    REQUIRE(mv["results"][0]["row"] == "Grid/Strand 1/Node 1");
    CHECK(strand->GetNodeLayer(2)->GetEffectCount() == 0);
    CHECK(strand->GetNodeLayer(0)->GetEffectCount() == 1);
    const std::string uid3 = mv["results"][0]["uid"];
    json mv2 = Edit(f, json::array({ { { "op", "move" }, { "uid", uid3 }, { "row", "Line" }, { "layer", 0 } } }));
    REQUIRE(mv2["results"][0]["row"] == "Line");
    CHECK(strand->GetNodeLayer(0)->GetEffectCount() == 0);
    json mv3 = Edit(f, json::array({ { { "op", "move" }, { "uid", mv2["results"][0]["uid"] }, { "row", "Grid/Strand 1/Node 2" } } }));
    REQUIRE(mv3["results"][0]["row"] == "Grid/Strand 1/Node 2");

    // overlap handling on a one-layer row
    json clash = f.Run("editEffects", { { "ops", json::array({ AddOp("Grid/Strand 1/Node 2", 300, 400) }) } }).body;
    CHECK(clash["worked"] == false);
    json autoLayer = f.Run("editEffects", { { "ops", json::array({ { { "op", "add" }, { "row", "Grid/Strand 1/Node 2" }, { "name", "On" }, { "start", 300 }, { "end", 400 }, { "layer", "auto" } } }) } }).body;
    CHECK(autoLayer["worked"] == false);
    json deeper = f.Run("editEffects", { { "ops", json::array({ { { "op", "add" }, { "row", "Grid/Strand 1/Node 2" }, { "name", "On" }, { "start", 900 }, { "end", 1000 }, { "layer", 1 } } }) } }).body;
    CHECK(deeper["worked"] == false);
    CHECK(strand->GetNodeLayer(1)->GetEffectCount() == 1);
    json trimmed = Edit(f, json::array({ AddOp("Grid/Strand 1/Node 2", 300, 400) }), { { "onOverlap", "trim" } });
    INFO(trimmed.dump());
    CHECK(strand->GetNodeLayer(1)->GetEffectCount() == 3); // split around the new one

    const std::string last = Uid(strand->GetNodeLayer(1)->GetEffect(1));
    json del = Edit(f, json::array({ { { "op", "delete" }, { "uid", last } } }));
    INFO(del.dump());
    CHECK(strand->GetNodeLayer(1)->GetEffectCount() == 2);
}

TEST_CASE("Node rows: clearTimeRange works and layer commands refuse them", "[automation][noderows]") {
    AutoFixture f;
    f.Run("editEffects", { { "ops", json::array({ AddOp("Grid/Strand 1/Node 1", 0, 1000), AddOp("Grid/Strand 1/Node 2", 0, 1000) }) } });
    auto* strand = dynamic_cast<StrandElement*>(f.se.GetElement("Grid/Strand 1"));
    auto r = f.Run("clearTimeRange", { { "row", "Grid/Strand 1/Node 1" }, { "start", 250 }, { "end", 750 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["split"] == 1);
    CHECK(strand->GetNodeLayer(0)->GetEffectCount() == 2);
    CHECK(strand->GetNodeLayer(1)->GetEffectCount() == 1);
    CHECK(f.Run("undo").code == 200);
    CHECK(strand->GetNodeLayer(0)->GetEffectCount() == 1);
    CHECK(f.Run("clearTimeRange", { { "row", "Grid/Strand 1/Node 1" }, { "start", 0 }, { "end", 100 }, { "layers", json::array({ 1 }) } }).code == 404);

    auto add = f.Run("insertLayer", { { "row", "Grid/Strand 1/Node 1" } });
    INFO(add.body.dump());
    CHECK(add.code == 409);
    CHECK(add.body["msg"].get<std::string>().find("node row") != std::string::npos);
}

TEST_CASE("Node rows: edits are recorded against the strand row and session limits hold", "[automation][noderows]") {
    AutoFixture f;
    Recorder rec;
    f.se.GetCommandExecutor().AddObserver(&rec);
    f.Run("editEffects", { { "ops", json::array({ AddOp("Grid/Strand 1/Node 1", 0, 1000) }) } });
    f.se.GetCommandExecutor().RemoveObserver(&rec);
    auto* strand = dynamic_cast<StrandElement*>(f.se.GetElement("Grid/Strand 1"));
    REQUIRE(rec.rows.size() == 1);
    REQUIRE(rec.rows[0] == std::vector<SeqObjectId>{ strand->GetUid() });
    const SeqObjectId top = f.se.GetElement("Grid")->GetUid();
    // The layer is found again from its identifiers, as a collaborator's copy would.
    LayerLocator loc = LocatorOf(strand->GetNodeLayer(0));
    CHECK(FindLayer(f.se, loc) == strand->GetNodeLayer(0));
    REQUIRE(f.host.applied.size() == 1);
    CHECK(f.host.applied[0].rows == std::vector<SeqObjectId>{ top }); // collaborators see the model row
}

TEST_CASE("Node rows: a row-limited session can't reach node rows outside its rows", "[automation][noderows][consent]") {
    AutoFixture f;
    SeqAutomationSessions table;
    f.host.sessions = &table;
    f.host.requireConsent = true;
    auto approve = [&](const json& rows) {
        json args = { { "client", "Claude" } };
        if (!rows.is_null()) args["rows"] = rows;
        auto r = f.Run("requestEditSession", args);
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        REQUIRE(table.Approve(r.body["request"], f.host.now));
        return f.Run("getEditSession", { { "request", r.body["request"] } }).body["session"].get<std::string>();
    };
    // A node row can't itself limit a session.
    auto bad = f.Run("requestEditSession", { { "client", "Claude" }, { "rows", json::array({ "Grid/Strand 1/Node 1" }) } });
    CHECK(bad.code == 400);
    CHECK(bad.body["msg"].get<std::string>().find("node row") != std::string::npos);

    const std::string onLine = approve(json::array({ "Line" }));
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    auto denied = f.Run("editEffects", { { "session", onLine }, { "ops", json::array({ AddOp("Grid/Strand 1/Node 1", 0, 1000) }) } });
    INFO(denied.body.dump());
    REQUIRE(denied.code == 409);
    f.RequireNoChange(denied, before, undoBefore);

    const std::string onStrand = approve(json::array({ "Grid/Strand 1" }));
    CHECK(f.Run("editEffects", { { "session", onStrand }, { "ops", json::array({ AddOp("Grid/Strand 1/Node 1", 0, 1000) }) } }).code == 200);
    auto other = f.Run("editEffects", { { "session", onStrand }, { "ops", json::array({ AddOp("Grid/Strand 2/Node 1", 0, 1000) }) } });
    INFO(other.body.dump());
    CHECK(other.code == 409);

    const std::string onGrid = approve(json::array({ "Grid" }));
    CHECK(f.Run("editEffects", { { "session", onGrid }, { "ops", json::array({ AddOp("Grid/Strand 2/Node 1", 0, 1000) }) } }).code == 200);
}
