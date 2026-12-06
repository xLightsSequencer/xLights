/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Agents as participants (SeqAutomationAgents): their steps, presence, and
// undoing only their steps while the menu's Undo keeps going in order.

#include "test_seq_automation_common.h"

#include "render/CommandExecutor.h"
#include "render/SeqAutomationAgents.h"
#include "render/SeqAutomationConsent.h"
#include "render/SequenceCommands.h"

using namespace seqauto_test;
using json = nlohmann::json;

namespace {

struct AgentFixture {
    AutoFixture f;
    SeqAutomationSessions table;
    std::string token;

    AgentFixture() {
        f.host.sessions = &table;
        f.host.requireConsent = true;
        token = Approve("Claude");
    }

    std::string Approve(const std::string& client) {
        auto asked = f.Run("requestEditSession", { { "client", client }, { "purpose", "test" } });
        REQUIRE(asked.code == 200);
        const std::string id = asked.body["request"];
        REQUIRE(table.Approve(id, f.host.now));
        return f.Run("getEditSession", { { "request", id } }).body["session"];
    }

    SeqAutomationResult Add(const std::string& row, int s, int e, const std::string& label, const std::string& who = {}) {
        json op = { { "op", "add" }, { "row", row }, { "name", "On" }, { "start", s }, { "end", e } };
        return f.Run("editEffects", { { "session", who.empty() ? token : who }, { "label", label }, { "ops", json::array({ op }) } });
    }

    Effect* ByUid(const std::string& uid) { return SeqAuto::FindEffect(f.host, *SeqAuto::ParseUid(uid)).effect; }

    int Count(const std::string& row) {
        Element* el = f.se.GetElement(row);
        return el == nullptr ? 0 : el->GetEffectLayer(0)->GetEffectCount();
    }

    const SeqAutomationAgents::Agent* Agent() { return table.Agents().Find(token); }
    CommandExecutor& Exec() { return f.se.GetCommandExecutor(); }
    UndoManager& Undo() { return f.se.get_undo_mgr(); }
};

} // namespace

TEST_CASE("Agents: an agent's steps are recorded, the user's are not", "[automation][agents]") {
    AgentFixture a;
    REQUIRE(a.Add("Grid", 0, 1000, "Arch one").code == 200);
    REQUIRE(a.Add("Line", 1000, 2000, "Arch two").code == 200);
    // The user's own edit, made through the executor as the grid does.
    a.Undo().CreateUndoStep(); // the grid starts a step for each user edit
    a.Exec().AddEffect(a.f.se.GetElement("Grid")->GetEffectLayer(0), "On", "", "", 3000, 4000, 0, false);

    const auto* agent = a.Agent();
    REQUIRE(agent != nullptr);
    CHECK(agent->client == "Claude");
    REQUIRE(agent->steps.size() == 2);
    CHECK(agent->steps[0].label == "Arch one");
    CHECK(agent->steps[1].label == "Arch two");
    CHECK(agent->steps[1].rows == std::vector<std::string>{ "Line" });
    CHECK(agent->focusRows == std::vector<std::string>{ "Line" });

    auto act = a.f.Run("getAgentActivity", { { "session", a.token } });
    REQUIRE(act.code == 200);
    REQUIRE(act.body["agents"].size() == 1);
    const json& j = act.body["agents"][0];
    CHECK(j["client"] == "Claude");
    CHECK(j["active"] == true);
    CHECK(j["steps"].size() == 2);
    CHECK(j["colour"].get<std::string>().size() == 7);
    CHECK(act.body.dump().find(a.token) == std::string::npos); // tokens never leave

    // A failed edit (rolled back) leaves no step behind.
    json bad = { { "op", "add" }, { "row", "Nope" }, { "name", "On" }, { "start", 0 }, { "end", 100 } };
    CHECK(a.f.Run("editEffects", { { "session", a.token }, { "ops", json::array({ bad }) } }).code >= 400);
    CHECK(a.Agent()->steps.size() == 2);
}

TEST_CASE("Agents: undoing the agent's newest step on top of the history is a plain undo", "[automation][agents]") {
    AgentFixture a;
    REQUIRE(a.Add("Grid", 0, 1000, "First").code == 200);
    REQUIRE(a.Add("Grid", 2000, 3000, "Second").code == 200);
    REQUIRE(a.Count("Grid") == 2);

    auto r = a.f.Run("undoAgentSteps", { { "session", a.token } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["undone"] == json::array({ "Second" }));
    CHECK(a.Count("Grid") == 1);
    CHECK(a.Agent()->steps[1].undone);
    // It went through the history, so Redo brings it back, and the record follows.
    REQUIRE(a.Undo().CanRedo());
    REQUIRE(a.Undo().RedoLastStep());
    CHECK(a.Count("Grid") == 2);
    CHECK_FALSE(a.Agent()->steps[1].undone);
}

TEST_CASE("Agents: an older agent step is reverted without touching the user's later work", "[automation][agents]") {
    AgentFixture a;
    REQUIRE(a.Add("Grid", 0, 1000, "Claude's").code == 200);
    a.Undo().CreateUndoStep(); // the grid starts a step for each user edit
    a.Exec().AddEffect(a.f.se.GetElement("Line")->GetEffectLayer(0), "On", "", "", 0, 1000, 0, false); // the user's, on top
    REQUIRE(a.Count("Grid") == 1);
    REQUIRE(a.Count("Line") == 1);

    auto r = a.f.Run("undoAgentSteps", { { "session", a.token } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(a.Count("Grid") == 0);
    CHECK(a.Count("Line") == 1); // the menu's Undo would have taken this first
    CHECK(a.Agent()->steps[0].undone);
    CHECK(a.Undo().GetUndoString().find("Claude's") != std::string::npos);

    // The revert is an ordinary step: Undo from the menu brings the agent's step back.
    REQUIRE(a.Undo().UndoLastStep());
    CHECK(a.Count("Grid") == 1);
    CHECK_FALSE(a.Agent()->steps[0].undone);
    // Undo in order takes the user's step next, then the agent's: the record follows.
    REQUIRE(a.Undo().UndoLastStep());
    CHECK(a.Count("Line") == 0);
    REQUIRE(a.Undo().UndoLastStep());
    CHECK(a.Count("Grid") == 0);
    CHECK(a.Agent()->steps[0].undone);
    CHECK(a.f.Run("undoAgentSteps", { { "session", a.token } }).code == 409); // nothing left
}

TEST_CASE("Agents: undo refuses a step someone else changed since", "[automation][agents]") {
    AgentFixture a;
    auto added = a.Add("Grid", 0, 1000, "Claude's");
    REQUIRE(added.code == 200);
    Effect* e = a.ByUid(added.body["results"][0]["uid"]);
    REQUIRE(e != nullptr);
    a.Undo().CreateUndoStep(); // the grid starts a step for each user edit
    REQUIRE(a.Exec().MoveEffect(e, 2000, 3000)); // the user moves it

    auto r = a.f.Run("undoAgentSteps", { { "session", a.token } });
    INFO(r.body.dump());
    CHECK(r.code == 409);
    CHECK(r.body["changedSince"] == "user");
    CHECK(a.Count("Grid") == 1); // the user's move is kept
    CHECK_FALSE(a.Agent()->steps[0].undone);

    // Another agent's change names that agent.
    AgentFixture b;
    const std::string other = b.Approve("Helper");
    auto mine = b.Add("Grid", 0, 1000, "Claude's");
    REQUIRE(mine.code == 200);
    json move = { { "op", "move" }, { "uid", mine.body["results"][0]["uid"] }, { "start", 4000 } };
    REQUIRE(b.f.Run("editEffects", { { "session", other }, { "ops", json::array({ move }) } }).code == 200);
    auto r2 = b.f.Run("undoAgentSteps", { { "session", b.token } });
    CHECK(r2.code == 409);
    CHECK(r2.body["changedSince"] == "Helper");
}

TEST_CASE("Agents: undoing all stops at a conflict and keeps the rest", "[automation][agents]") {
    AgentFixture a;
    auto first = a.Add("Grid", 0, 1000, "First");
    REQUIRE(first.code == 200);
    REQUIRE(a.Add("Line", 0, 1000, "Second").code == 200);
    REQUIRE(a.Add("Line", 2000, 3000, "Third").code == 200);
    a.Undo().CreateUndoStep(); // the grid starts a step for each user edit
    REQUIRE(a.Exec().MoveEffect(a.ByUid(first.body["results"][0]["uid"]), 5000, 6000)); // the user touches the first

    auto r = a.f.Run("undoAgentSteps", { { "session", a.token }, { "all", true } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["undone"] == json::array({ "Third", "Second" }));
    CHECK(r.body["changedSince"] == "user");
    CHECK(a.Count("Line") == 0);
    CHECK(a.Count("Grid") == 1);
}

TEST_CASE("Agents: changes another participant made count as someone else's", "[automation][agents]") {
    AgentFixture a;
    auto added = a.Add("Grid", 0, 1000, "Claude's");
    REQUIRE(added.code == 200);
    Effect* e = a.ByUid(added.body["results"][0]["uid"]);
    REQUIRE(e != nullptr);
    // A live session applies a collaborator's move itself and reports it.
    MoveEffectCommand move(LocatorOf(e), 2000, 3000);
    CommandResult res;
    auto inverse = move.Apply(a.f.se, ApplyMode::Strict, &res);
    REQUIRE(inverse != nullptr);
    a.Exec().NotifyExternal(move, *inverse);
    auto r = a.f.Run("undoAgentSteps", { { "session", a.token } });
    CHECK(r.code == 409);
    CHECK(a.Count("Grid") == 1);
}

TEST_CASE("Agents: focus, and needing a session", "[automation][agents]") {
    AgentFixture a;
    auto r = a.f.Run("setAgentFocus", { { "session", a.token }, { "rows", json::array({ "Grid" }) }, { "start", 1000 }, { "end", 2000 }, { "message", "Lining up" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(a.Agent() != nullptr);
    CHECK(a.Agent()->message == "Lining up");
    CHECK(a.Agent()->focusRows == std::vector<std::string>{ "Grid" });
    CHECK(a.Agent()->focusStartMS == 1000);
    CHECK(a.f.Run("setAgentFocus", { { "session", a.token }, { "rows", json::array({ "Nope" }) } }).code == 404);
    CHECK(a.f.Run("setAgentFocus", { { "session", a.token }, { "start", 500 }, { "end", 100 } }).code == 400);

    a.f.host.requireConsent = false; // no session needed to edit, but these need one to know who
    CHECK(a.f.Run("setAgentFocus", { { "message", "x" } }).code == 409);
    CHECK(a.f.Run("undoAgentSteps", json::object()).code == 409);
}

TEST_CASE("Agents: the record is forgotten when the sequence closes", "[automation][agents]") {
    AgentFixture a;
    REQUIRE(a.Add("Grid", 0, 1000, "Claude's").code == 200);
    REQUIRE(a.table.Agents().All().size() == 1);
    a.table.EndSequenceSessions();
    CHECK(a.table.Agents().All().empty());
    CHECK_FALSE(a.table.Agents().Attached());
    // A user edit afterwards reaches nothing stale.
    a.Undo().CreateUndoStep(); // the grid starts a step for each user edit
    a.Exec().AddEffect(a.f.se.GetElement("Grid")->GetEffectLayer(0), "On", "", "", 3000, 4000, 0, false);
    CHECK(a.table.Agents().All().empty());
}

TEST_CASE("Agents: the panel's undo takes the token directly", "[automation][agents]") {
    AgentFixture a;
    REQUIRE(a.Add("Grid", 0, 1000, "Claude's").code == 200);
    a.table.End(a.token); // Stop: the session ends, its steps can still be undone
    auto r = UndoAgentSteps(a.f.host, a.token, 0);
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(a.Count("Grid") == 0);
    CHECK(UndoAgentSteps(a.f.host, "unknown", 1).code == 404);
}

TEST_CASE("Agents: a host that won't replay the top step gets a revert instead", "[automation][agents]") {
    AgentFixture a;
    REQUIRE(a.Add("Grid", 0, 1000, "Claude's").code == 200);
    a.f.host.refuseUndoRedo = true;
    auto r = a.f.Run("undoAgentSteps", { { "session", a.token } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(a.Count("Grid") == 0);
    CHECK(a.Agent()->steps[0].undone);
    CHECK(a.Undo().GetUndoString().find("Undo Claude") != std::string::npos);
}
