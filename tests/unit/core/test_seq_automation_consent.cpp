#include "test_seq_automation_common.h"

// Edit-session consent: the session table, the dispatcher's token check, the
// request / poll / end commands and row-limited sessions.

using namespace seqauto_test;

namespace {

struct ConsentFixture : AutoFixture {
    SeqAutomationSessions table;
    ConsentFixture() {
        host.sessions = &table;
        host.requireConsent = true;
    }
    // Requests a session as a client would and approves it as the user would.
    std::string Approved(const json& rows = json()) {
        json args = { { "client", "Claude" }, { "purpose", "Align the arches" } };
        if (!rows.is_null()) args["rows"] = rows;
        auto r = Run("requestEditSession", args);
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        const std::string id = r.body["request"];
        REQUIRE(table.Approve(id, host.now));
        auto p = Run("getEditSession", { { "request", id } });
        REQUIRE(p.body["status"] == "approved");
        return p.body["session"];
    }
    json AddOn(const std::string& row, int start, int end) {
        return { { "op", "add" }, { "row", row }, { "layer", 0 }, { "name", "On" }, { "start", start }, { "end", end } };
    }
};

} // namespace

TEST_CASE("Consent table: request, approve, token on every poll", "[automation][consent]") {
    SeqAutomationSessions t;
    const std::string id = t.Request("Claude", "p", {}, "/a.xsq", 0);
    REQUIRE(id.size() == 32);
    REQUIRE(t.Poll(id, 1).state == SeqAutomationSessions::State::Pending);
    REQUIRE(t.NextPending(1).has_value());
    REQUIRE(t.Approve(id, 2));
    REQUIRE_FALSE(t.Approve(id, 2));
    auto first = t.Poll(id, 3);
    REQUIRE(first.state == SeqAutomationSessions::State::Approved);
    REQUIRE(first.token.size() == 32);
    REQUIRE(first.token != id);
    auto second = t.Poll(id, 4); // a poll whose answer was lost can be repeated
    REQUIRE(second.token == first.token);
    std::string why;
    REQUIRE(t.Use(first.token, "/a.xsq", 5, why) != nullptr);
    REQUIRE(t.Use(first.token, "/b.xsq", 5, why) == nullptr);
    REQUIRE_FALSE(why.empty());
    REQUIRE_FALSE(t.NextPending(6).has_value());
}

TEST_CASE("Consent table: deny, expiry, idle timeout, end all, pending cap", "[automation][consent]") {
    SeqAutomationSessions t(1000);
    const std::string denied = t.Request("A", "", {}, "/a.xsq", 0);
    REQUIRE(t.Deny(denied));
    REQUIRE(t.Poll(denied, 1).state == SeqAutomationSessions::State::Denied);

    const std::string stale = t.Request("A", "", {}, "/a.xsq", 0);
    REQUIRE(t.Poll(stale, SeqAutomationSessions::kPendingMS + 1).state == SeqAutomationSessions::State::Expired);

    const std::string id = t.Request("A", "", {}, "/a.xsq", 100);
    REQUIRE(t.Approve(id, 100));
    const std::string token = t.Poll(id, 100).token;
    std::string why;
    REQUIRE(t.Use(token, "/a.xsq", 900, why) != nullptr);  // refreshes the idle timer
    REQUIRE(t.Use(token, "/a.xsq", 1800, why) != nullptr);
    REQUIRE(t.Use(token, "/a.xsq", 2801, why) == nullptr); // idle > 1000 ms
    REQUIRE(t.Poll(id, 2802).state == SeqAutomationSessions::State::Expired);

    const std::string id2 = t.Request("A", "", {}, "/a.xsq", 3000);
    REQUIRE(t.Approve(id2, 3000));
    const std::string waiting = t.Request("B", "", {}, "/a.xsq", 3000);
    t.EndAll();
    REQUIRE(t.Active(3001).empty());
    REQUIRE(t.Poll(waiting, 3001).state == SeqAutomationSessions::State::Expired);

    SeqAutomationSessions cap;
    for (size_t i = 0; i < SeqAutomationSessions::kMaxPending; ++i) {
        REQUIRE_FALSE(cap.Request("A", "", {}, "/a.xsq", 0).empty());
    }
    REQUIRE(cap.Request("A", "", {}, "/a.xsq", 0).empty());
}

TEST_CASE("Consent table: a prompt can tell its request is no longer waiting", "[automation][consent]") {
    SeqAutomationSessions t;
    const std::string stale = t.Request("A", "", {}, "/a.xsq", 0);
    REQUIRE(t.IsPending(stale, SeqAutomationSessions::kPendingMS));
    REQUIRE_FALSE(t.IsPending(stale, SeqAutomationSessions::kPendingMS + 1));
    REQUIRE_FALSE(t.Approve(stale, SeqAutomationSessions::kPendingMS + 2)); // answering it late does nothing

    const std::string denied = t.Request("A", "", {}, "/a.xsq", 0);
    REQUIRE(t.Deny(denied));
    REQUIRE_FALSE(t.IsPending(denied, 1));

    const std::string closed = t.Request("A", "", {}, "/a.xsq", 0);
    t.EndAll();
    REQUIRE_FALSE(t.IsPending(closed, 1));
    REQUIRE_FALSE(t.IsPending("nope", 1));
}

TEST_CASE("Consent: edits need an approved session; reads don't", "[automation][consent]") {
    ConsentFixture f;
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    auto refused = f.Run("editEffects", { { "ops", json::array({ f.AddOn("Grid", 0, 1000) }) } });
    REQUIRE(refused.code == 401);
    f.RequireNoChange(refused, before, undoBefore);
    REQUIRE(f.Run("editEffects", { { "session", "deadbeef" }, { "ops", json::array({ f.AddOn("Grid", 0, 1000) }) } }).code == 401);

    REQUIRE(f.Run("getSequenceSummary").code == 200);

    const std::string token = f.Approved();
    REQUIRE(f.host.prompted.size() == 1);
    auto ok = f.Run("editEffects", { { "session", token }, { "ops", json::array({ f.AddOn("Grid", 0, 1000) }) } });
    INFO(ok.body.dump());
    REQUIRE(ok.code == 200);
    REQUIRE(f.table.Active(f.host.now).front().edits == 1);

    f.host.sequenceFile = "/show/Other.xsq";
    REQUIRE(f.Run("editEffects", { { "session", token }, { "ops", json::array({ f.AddOn("Grid", 2000, 3000) }) } }).code == 401);
    f.host.sequenceFile = "/show/Test.xsq";

    auto end = f.Run("endEditSession", { { "session", token } });
    REQUIRE(end.body["ended"] == true);
    REQUIRE(f.Run("editEffects", { { "session", token }, { "ops", json::array({ f.AddOn("Grid", 2000, 3000) }) } }).code == 401);
}

TEST_CASE("Consent: requestEditSession arguments, no prompt, not required", "[automation][consent]") {
    ConsentFixture f;
    REQUIRE(f.Run("requestEditSession").code == 400);
    REQUIRE(f.Run("requestEditSession", { { "client", std::string(65, 'x') } }).code == 400);
    REQUIRE(f.Run("requestEditSession", { { "client", "Claude" }, { "rows", json::array({ "Nope" }) } }).code == 404);
    auto pending = f.Run("requestEditSession", { { "client", "Claude" } });
    REQUIRE(pending.body["status"] == "pending");
    const std::string id = pending.body["request"];
    REQUIRE(f.Run("getEditSession", { { "request", id } }).body["status"] == "pending");
    REQUIRE(f.table.Deny(id));
    REQUIRE(f.Run("getEditSession", { { "request", id } }).body["status"] == "denied");
    REQUIRE(f.Run("getEditSession", { { "request", "nope" } }).code == 404);

    f.host.canPrompt = false;
    auto noUi = f.Run("requestEditSession", { { "client", "Claude" } });
    REQUIRE(noUi.code == 503);

    f.host.requireConsent = false;
    auto notRequired = f.Run("requestEditSession", { { "client", "Claude" } });
    REQUIRE(notRequired.code == 200);
    REQUIRE(notRequired.body["status"] == "notRequired");
    REQUIRE(f.Run("editEffects", { { "ops", json::array({ f.AddOn("Grid", 0, 1000) }) } }).code == 200);
}

TEST_CASE("Consent: a row-limited session can only change its rows", "[automation][consent]") {
    ConsentFixture f;
    const std::string token = f.Approved(json::array({ "Grid" }));

    auto inScope = f.Run("editEffects", { { "session", token }, { "ops", json::array({ f.AddOn("Grid", 0, 1000), f.AddOn("Grid/Top", 0, 1000) }) } });
    INFO(inScope.body.dump());
    REQUIRE(inScope.code == 200);

    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    auto outOfScope = f.Run("editEffects", { { "session", token }, { "ops", json::array({ f.AddOn("Grid", 2000, 3000), f.AddOn("Line", 0, 1000) }) } });
    INFO(outOfScope.body.dump());
    REQUIRE(outOfScope.code == 409);
    REQUIRE(outOfScope.body["msg"].get<std::string>().find("only allows changes to: Grid") != std::string::npos);
    f.RequireNoChange(outOfScope, before, undoBefore);

    REQUIRE(f.Run("undo", { { "session", token } }).code == 409);
    REQUIRE(f.se.GetCommandExecutor().GetGate() == nullptr);
}

TEST_CASE("Consent: a row limit applies only to its own session's commands", "[automation][consent]") {
    ConsentFixture f;
    const std::string limited = f.Approved(json::array({ "Grid" }));
    REQUIRE(f.Run("editEffects", { { "session", limited }, { "ops", json::array({ f.AddOn("Line", 0, 1000) }) } }).code == 409);
    const std::string whole = f.Approved();
    auto r = f.Run("editEffects", { { "session", whole }, { "ops", json::array({ f.AddOn("Line", 0, 1000) }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
}

TEST_CASE("Consent: edit commands advertise the session argument", "[automation][consent]") {
    for (const auto& c : SeqAutomationCommands()) {
        INFO(c.name);
        const bool has = c.inputSchema.contains("properties") && c.inputSchema["properties"].contains("session");
        if (c.name == "endEditSession") {
            REQUIRE(has);
            continue;
        }
        REQUIRE(has == c.edits);
    }
}

TEST_CASE("Consent: saveLayout needs no session from programs on this computer", "[automation][consent]") {
    ConsentFixture f;
    AutomationCaller caller;
    for (auto kind : { AutomationCaller::Kind::InProcess, AutomationCaller::Kind::Local }) {
        caller.kind = kind;
        f.host.SetCaller(caller);
        const int saves = f.host.layoutSaves;
        auto r = f.Run("saveLayout");
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        REQUIRE(r.body["msg"] == "Layout and controller tab saved.");
        REQUIRE(f.host.layoutSaves == saves + 1);
    }
    for (auto kind : { AutomationCaller::Kind::Browser, AutomationCaller::Kind::Remote }) {
        caller.kind = kind;
        f.host.SetCaller(caller);
        const int saves = f.host.layoutSaves;
        auto r = f.Run("saveLayout");
        REQUIRE(r.code == 401);
        REQUIRE(f.host.layoutSaves == saves);
    }
}
