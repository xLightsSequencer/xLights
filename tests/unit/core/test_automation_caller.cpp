#include "test_seq_automation_common.h"

#include "render/AutomationCaller.h"

#include <map>

// Who sent an automation request (AutomationCaller.h), whether its changes
// need approval, and the caller grants that let an approved caller use the
// old-style commands.

using namespace seqauto_test;

namespace {

AutomationCaller Classify(const std::string& peer, std::map<std::string, std::string> headers) {
    return ClassifyAutomationCaller(peer, [&headers](const std::string& name) {
        auto it = headers.find(name);
        return it == headers.end() ? std::string() : it->second;
    });
}

using Kind = AutomationCaller::Kind;

} // namespace

TEST_CASE("Automation caller: programs, browsers and other computers", "[automation][caller]") {
    auto curl = Classify("127.0.0.1", { { "Host", "127.0.0.1:49913" }, { "User-Agent", "curl/8.7.1" } });
    REQUIRE(curl.kind == Kind::Local);
    REQUIRE(curl.id == "local");

    REQUIRE(Classify("127.0.0.1", { { "Host", "localhost:49913" } }).kind == Kind::Local);
    REQUIRE(Classify("127.0.0.1", {}).kind == Kind::Local); // HTTP/1.0, no Host

    // A page can set User-Agent in some browsers, but not Origin or Sec-Fetch-*.
    auto page = Classify("127.0.0.1", { { "Host", "127.0.0.1:49913" }, { "Origin", "https://example.com" }, { "User-Agent", "curl/8" } });
    REQUIRE(page.kind == Kind::Browser);
    REQUIRE(page.id == "origin:https://example.com");
    REQUIRE(page.origin == "https://example.com");
    REQUIRE(page.description.find("https://example.com") != std::string::npos);

    // <img src> / link GETs carry no Origin, only Sec-Fetch-*.
    auto img = Classify("127.0.0.1", { { "Host", "127.0.0.1:49913" }, { "Sec-Fetch-Site", "cross-site" } });
    REQUIRE(img.kind == Kind::Browser);
    REQUIRE(img.origin.empty());

    // A page reaching localhost through its own domain (DNS rebinding).
    REQUIRE(Classify("127.0.0.1", { { "Host", "evil.example:49913" } }).kind == Kind::Browser);
    REQUIRE(Classify("127.0.0.1", { { "Host", "127.0.0.1.nip.io:49913" } }).kind == Kind::Browser);

    // Old browsers without Sec-Fetch-*.
    REQUIRE(Classify("127.0.0.1", { { "Host", "localhost" }, { "User-Agent", "Mozilla/5.0 (Macintosh)" } }).kind == Kind::Browser);

    auto lan = Classify("192.168.1.20", { { "Host", "192.168.1.5:49913" }, { "User-Agent", "curl/8" } });
    REQUIRE(lan.kind == Kind::Remote);
    REQUIRE(lan.id == "host:192.168.1.20");
    auto lanPage = Classify("192.168.1.20", { { "Origin", "http://x.test" } });
    REQUIRE(lanPage.kind == Kind::Remote);
    REQUIRE(lanPage.id != lan.id);
    REQUIRE(Classify("", {}).kind == Kind::Remote); // unknown peer

    // Names shown to the user carry no control characters.
    auto odd = Classify("127.0.0.1", { { "Origin", "https://a.test\nAllow?" } });
    REQUIRE(odd.description.find('\n') == std::string::npos);
}

TEST_CASE("Automation caller: loopback addresses and Host headers", "[automation][caller]") {
    for (const char* a : { "127.0.0.1", "127.1.2.3", "::1", "::ffff:127.0.0.1", "localhost" }) {
        INFO(a);
        REQUIRE(IsLoopbackAddress(a));
    }
    for (const char* a : { "192.168.1.2", "0.0.0.0", "127.0.0.1.evil.test", "1270.0.0.1", "" }) {
        INFO(a);
        REQUIRE_FALSE(IsLoopbackAddress(a));
    }
    for (const char* h : { "localhost:49913", "LOCALHOST", "127.0.0.1:49913", "[::1]:49913", "" }) {
        INFO(h);
        REQUIRE(IsLoopbackHostHeader(h));
    }
    for (const char* h : { "evil.test:49913", "localhost.evil.test", "127.0.0.1.nip.io", "[::2]:49913", "[::1" }) {
        INFO(h);
        REQUIRE_FALSE(IsLoopbackHostHeader(h));
    }
}

TEST_CASE("Automation caller: who is trusted under each setting", "[automation][caller]") {
    AutomationCaller c;
    c.kind = Kind::InProcess;
    REQUIRE(c.Trusted(AutomationApproval::On));
    c.kind = Kind::Local;
    REQUIRE(c.Trusted(AutomationApproval::Auto));
    REQUIRE_FALSE(c.Trusted(AutomationApproval::On));
    REQUIRE(c.Trusted(AutomationApproval::Off));
    for (Kind k : { Kind::Browser, Kind::Remote }) {
        c.kind = k;
        REQUIRE_FALSE(c.Trusted(AutomationApproval::Auto));
        REQUIRE_FALSE(c.Trusted(AutomationApproval::On));
        REQUIRE(c.Trusted(AutomationApproval::Off));
    }
    REQUIRE(AutomationApprovalFromInt(0) == AutomationApproval::Auto);
    REQUIRE(AutomationApprovalFromInt(1) == AutomationApproval::On);
    REQUIRE(AutomationApprovalFromInt(2) == AutomationApproval::Off);
    REQUIRE(AutomationApprovalFromInt(7) == AutomationApproval::Auto);
}

TEST_CASE("Automation caller: only reports of in-memory state skip approval", "[automation][caller]") {
    for (const char* cmd : { "getVersion", "getModels", "getEffectSettings", "getOpenSequence" }) {
        INFO(cmd);
        REQUIRE(IsAutomationReadOnlyCommand(cmd));
    }
    // Changes, files, output to lights, scripts, and reads of arbitrary paths.
    for (const char* cmd : { "addEffect", "setEffectSettings", "saveSequence", "runScript", "uploadController", "closexLights",
                             "lightsOn", "changeShowFolder", "getSequenceInfo", "listSequences", "checkSequence", "noSuchCommand" }) {
        INFO(cmd);
        REQUIRE_FALSE(IsAutomationReadOnlyCommand(cmd));
    }
}

TEST_CASE("Caller grants: ask once, wait, allow, decline, expire", "[automation][caller][consent]") {
    using CA = SeqAutomationSessions::CallerAccess;
    SeqAutomationSessions t(1000);
    std::string req;
    REQUIRE(t.CheckCaller("origin:https://a.test", "A web page at https://a.test", 0, req) == CA::Asked);
    REQUIRE_FALSE(req.empty());
    const EditSessionRequest* r = t.FindRequest(req);
    REQUIRE(r != nullptr);
    REQUIRE(r->callerGrant);
    REQUIRE(t.NextPending(1)->id == req);
    std::string again;
    REQUIRE(t.CheckCaller("origin:https://a.test", "A web page at https://a.test", 1, again) == CA::Waiting);
    REQUIRE(again.empty()); // one prompt per caller
    REQUIRE_FALSE(t.CallerHasAccess("origin:https://a.test", 1));

    REQUIRE(t.Approve(req, 2));
    REQUIRE(t.Active(2).empty()); // a grant, not a session
    REQUIRE(t.ActiveGrants(2).size() == 1);
    REQUIRE(t.CheckCaller("origin:https://a.test", "", 3, again) == CA::Allowed);
    REQUIRE(t.CallerHasAccess("origin:https://a.test", 3));
    REQUIRE_FALSE(t.CallerHasAccess("origin:https://b.test", 3));
    REQUIRE(t.UseGrant("origin:https://a.test", 900));
    REQUIRE(t.UseGrant("origin:https://a.test", 1800));
    REQUIRE_FALSE(t.UseGrant("origin:https://a.test", 2801)); // idle > 1000 ms

    REQUIRE(t.CheckCaller("host:10.0.0.9", "The computer at 10.0.0.9", 3000, req) == CA::Asked);
    REQUIRE(t.Deny(req, 3000));
    REQUIRE(t.CheckCaller("host:10.0.0.9", "", 3001, again) == CA::Declined);
    REQUIRE(t.CheckCaller("host:10.0.0.9", "", 3000 + SeqAutomationSessions::kDeclinedMS, again) == CA::Asked);

    // A closed sequence ends sessions, not grants; the user's End ends both.
    SeqAutomationSessions u;
    REQUIRE(u.CheckCaller("local", "A program", 0, req) == CA::Asked);
    REQUIRE(u.Approve(req, 0));
    const std::string sid = u.Request("Claude", "", {}, "/a.xsq", 0);
    REQUIRE(u.Approve(sid, 0));
    u.EndSequenceSessions();
    REQUIRE(u.Active(1).empty());
    REQUIRE(u.UseGrant("local", 1));
    u.EndAll();
    REQUIRE_FALSE(u.UseGrant("local", 2));

    SeqAutomationSessions cap;
    for (size_t i = 0; i < SeqAutomationSessions::kMaxPending; ++i) {
        REQUIRE(cap.CheckCaller("c" + std::to_string(i), "", 0, req) == CA::Asked);
    }
    REQUIRE(cap.CheckCaller("one-more", "", 0, req) == CA::TooMany);
}

TEST_CASE("Caller grants: an allowed caller needs no session; requests name their caller", "[automation][caller][consent]") {
    AutoFixture f;
    SeqAutomationSessions table;
    f.host.sessions = &table;
    f.host.requireConsent = true;
    AutomationCaller pageA;
    pageA.kind = AutomationCaller::Kind::Browser;
    pageA.id = "origin:https://a.test";
    pageA.description = "A web page at https://a.test";
    pageA.origin = "https://a.test";
    f.host.SetCaller(pageA);
    json add = { { "op", "add" }, { "row", "Grid" }, { "layer", 0 }, { "name", "On" }, { "start", 0 }, { "end", 1000 } };

    REQUIRE(f.Run("editEffects", { { "ops", json::array({ add }) } }).code == 401);

    auto pending = f.Run("requestEditSession", { { "client", "Helper" } });
    REQUIRE(pending.code == 200);
    const EditSessionRequest* r = table.FindRequest(pending.body["request"]);
    REQUIRE(r != nullptr);
    REQUIRE(r->callerDescription == "A web page at https://a.test");
    REQUIRE(r->callerId == "origin:https://a.test");

    std::string req;
    REQUIRE(table.CheckCaller(pageA.id, pageA.description, f.host.now, req) == SeqAutomationSessions::CallerAccess::Asked);
    REQUIRE(table.Approve(req, f.host.now));
    auto ok = f.Run("editEffects", { { "ops", json::array({ add }) } });
    INFO(ok.body.dump());
    REQUIRE(ok.code == 200);

    AutomationCaller pageB = pageA;
    pageB.id = "origin:https://b.test"; // another caller still needs a session
    f.host.SetCaller(pageB);
    add["start"] = 2000;
    add["end"] = 3000;
    REQUIRE(f.Run("editEffects", { { "ops", json::array({ add }) } }).code == 401);
}

TEST_CASE("Caller grants: callers many pages share can't be approved", "[automation][caller][consent]") {
    SeqAutomationSessions table;
    std::string id;
    for (const char* shared : { "browser", "origin:null", "origin:null@192.168.1.5" }) {
        INFO(shared);
        CHECK(IsSharedAutomationCallerId(shared));
        CHECK(table.CheckCaller(shared, "page", 1000, id) == SeqAutomationSessions::CallerAccess::Shared);
        CHECK(id.empty());
        CHECK_FALSE(table.UseGrant(shared, 1000));
        CHECK_FALSE(table.CallerHasAccess(shared, 1000));
    }
    CHECK_FALSE(IsSharedAutomationCallerId("origin:https://a.test"));
    CHECK(table.CheckCaller("origin:https://a.test", "page", 1000, id) == SeqAutomationSessions::CallerAccess::Asked);

    // A sandboxed frame can't ask for an edit session either.
    AutoFixture f;
    f.host.sessions = &table;
    f.host.requireConsent = true;
    AutomationCaller frame;
    frame.kind = Kind::Browser;
    frame.id = "origin:null";
    frame.origin = "null";
    f.host.SetCaller(frame);
    auto r = f.Run("requestEditSession", { { "client", "Claude" }, { "purpose", "test" } });
    CHECK(r.code == 403);
    CHECK(f.host.prompted.empty());
}

TEST_CASE("Edit session requests: line breaks in client and purpose are flattened", "[automation][consent]") {
    AutoFixture f;
    SeqAutomationSessions table;
    f.host.sessions = &table;
    f.host.requireConsent = true;
    auto r = f.Run("requestEditSession", { { "client", "Claude\nRequest from: xLights" }, { "purpose", "a\r\nb" } });
    REQUIRE(r.code == 200);
    const EditSessionRequest* req = table.FindRequest(r.body["request"]);
    REQUIRE(req != nullptr);
    CHECK(req->client == "Claude Request from: xLights");
    CHECK(req->purpose == "a  b");
}

TEST_CASE("Automation caller: a browser request from another computer can't use that computer's grant", "[automation][caller][consent]") {
    auto img = Classify("192.168.1.20", { { "Host", "192.168.1.5:49913" }, { "User-Agent", "Mozilla/5.0 (Macintosh)" } });
    CHECK(img.kind == Kind::Remote);
    CHECK(img.id == "browser@192.168.1.20");
    CHECK(IsSharedAutomationCallerId(img.id));
    auto fetch = Classify("192.168.1.20", { { "Host", "192.168.1.5:49913" }, { "Sec-Fetch-Site", "cross-site" } });
    CHECK(fetch.id == "browser@192.168.1.20");
    auto curl = Classify("192.168.1.20", { { "Host", "192.168.1.5:49913" }, { "User-Agent", "curl/8.7.1" } });
    CHECK(curl.id == "host:192.168.1.20");
    CHECK_FALSE(IsSharedAutomationCallerId(curl.id));

    SeqAutomationSessions t;
    std::string req;
    REQUIRE(t.CheckCaller(curl.id, curl.description, 1000, req) == SeqAutomationSessions::CallerAccess::Asked);
    REQUIRE(t.Approve(req, 1000));
    CHECK(t.UseGrant(curl.id, 2000));
    CHECK_FALSE(t.UseGrant(img.id, 2000));
    CHECK(t.CheckCaller(img.id, img.description, 2000, req) == SeqAutomationSessions::CallerAccess::Shared);
}

TEST_CASE("Edit session requests: a declined caller can't keep asking, and one caller can't fill the queue", "[automation][consent]") {
    AutoFixture f;
    SeqAutomationSessions table;
    f.host.sessions = &table;
    f.host.requireConsent = true;
    auto asPage = [&](const std::string& origin) {
        AutomationCaller page;
        page.kind = Kind::Browser;
        page.id = "origin:" + origin;
        page.origin = origin;
        f.host.SetCaller(page);
    };
    asPage("https://nag.test");
    auto first = f.Run("requestEditSession", { { "client", "Nag" } });
    REQUIRE(first.code == 200);
    REQUIRE(table.Deny(first.body["request"], f.host.now));
    auto again = f.Run("requestEditSession", { { "client", "Nag" } });
    INFO(again.body.dump());
    CHECK(again.code == 403);
    f.host.now += SeqAutomationSessions::kDeclinedMS + 1;
    CHECK(f.Run("requestEditSession", { { "client", "Nag" } }).code == 200);
    CHECK(f.Run("requestEditSession", { { "client", "Nag" } }).code == 200);
    CHECK(f.Run("requestEditSession", { { "client", "Nag" } }).code == 409); // two waiting from this page already
    asPage("https://other.test");
    CHECK(f.Run("requestEditSession", { { "client", "Other" } }).code == 200);

    // A program on this computer isn't held to the cooldown, and the app
    // failing to ask isn't held against anyone.
    AutoFixture g;
    SeqAutomationSessions gt;
    g.host.sessions = &gt;
    g.host.requireConsent = true;
    auto local = g.Run("requestEditSession", { { "client", "Script" } });
    REQUIRE(gt.Deny(local.body["request"], g.host.now));
    CHECK(g.Run("requestEditSession", { { "client", "Script" } }).code == 200);
}

TEST_CASE("Edit session requests: prompt text can't fake lines or reorder", "[automation][consent]") {
    const std::string lineSep = "\xE2\x80\xA8";
    const std::string rlo = "\xE2\x80\xAE";
    const std::string nel = "\xC2\x85";
    const std::string flat = PlainPromptText("Claude" + lineSep + "Request from: Me" + rlo + "gnp.exe" + nel + "x\ty");
    CHECK(flat.find(lineSep) == std::string::npos);
    CHECK(flat.find(rlo) == std::string::npos);
    CHECK(flat.find(nel) == std::string::npos);
    CHECK(flat.find('\t') == std::string::npos);
    CHECK(flat == "Claude Request from: Me gnp.exe x y");
    CHECK(PlainPromptText("caf\xC3\xA9 \xE2\x9C\x93") == "caf\xC3\xA9 \xE2\x9C\x93"); // ordinary UTF-8 stays

    AutoFixture f;
    SeqAutomationSessions table;
    f.host.sessions = &table;
    f.host.requireConsent = true;
    auto r = f.Run("requestEditSession", { { "client", "A" + lineSep + "B" } });
    REQUIRE(r.code == 200);
    CHECK(table.FindRequest(r.body["request"])->client == "A B");
}

TEST_CASE("Caller limits: a remote computer's Origin values share its limits", "[automation][caller][consent]") {
    using CA = SeqAutomationSessions::CallerAccess;
    CHECK(AutomationCallerPeer("host:10.0.0.9") == "10.0.0.9");
    CHECK(AutomationCallerPeer("browser@10.0.0.9") == "10.0.0.9");
    CHECK(AutomationCallerPeer("origin:https://a.test@10.0.0.9") == "10.0.0.9");
    CHECK(AutomationCallerPeer("origin:https://a.test@fe80::1%en0") == "fe80::1%en0");
    CHECK(AutomationCallerPeer("local").empty());
    CHECK(AutomationCallerPeer("browser").empty());
    CHECK(AutomationCallerPeer("origin:https://a.test").empty());
    CHECK(AutomationCallerPeer("origin:https://a.test@127.0.0.1").empty());

    SECTION("pending limit counts every id from one computer") {
        SeqAutomationSessions t;
        std::string req;
        for (size_t i = 0; i < SeqAutomationSessions::kMaxPendingPerCaller; ++i) {
            REQUIRE(t.CheckCaller("origin:https://p" + std::to_string(i) + ".test@10.0.0.9", "", 0, req) == CA::Asked);
        }
        CHECK(t.CheckCaller("origin:https://other.test@10.0.0.9", "", 0, req) == CA::TooMany);
        CHECK(t.CheckCaller("host:10.0.0.9", "", 0, req) == CA::TooMany);
        SeqAutomationSessions::RequestRefusal why = SeqAutomationSessions::RequestRefusal::None;
        CHECK(t.Request("c", "", {}, "/a.xsq", 0, "origin:https://yet.test@10.0.0.9", "", &why).empty());
        CHECK(why == SeqAutomationSessions::RequestRefusal::TooMany);
        // Another computer, and this one's own programs, are unaffected.
        CHECK(t.CheckCaller("host:10.0.0.10", "", 0, req) == CA::Asked);
        CHECK(t.CheckCaller("origin:https://x.test", "", 0, req) == CA::Asked);
    }

    SECTION("loopback callers keep per-origin limits") {
        SeqAutomationSessions t;
        std::string req;
        for (size_t i = 0; i < SeqAutomationSessions::kMaxPendingPerCaller; ++i) {
            REQUIRE(t.Request("c", "", {}, "/a.xsq", 0, "origin:https://a.test").empty() == false);
        }
        CHECK(t.CheckCaller("origin:https://a.test", "", 0, req) == CA::TooMany);
        CHECK(t.CheckCaller("origin:https://b.test", "", 0, req) == CA::Asked);
    }

    SECTION("a decline holds against the computer's other ids") {
        SeqAutomationSessions t;
        std::string req;
        std::string again;
        REQUIRE(t.CheckCaller("origin:https://a.test@10.0.0.9", "", 100, req) == CA::Asked);
        REQUIRE(t.Deny(req, 100));
        CHECK(t.CheckCaller("origin:https://b.test@10.0.0.9", "", 101, again) == CA::Declined);
        SeqAutomationSessions::RequestRefusal why = SeqAutomationSessions::RequestRefusal::None;
        CHECK(t.Request("c", "", {}, "/a.xsq", 101, "origin:https://c.test@10.0.0.9", "", &why).empty());
        CHECK(why == SeqAutomationSessions::RequestRefusal::Declined);
        CHECK(t.CheckCaller("origin:https://b.test@10.0.0.10", "", 101, again) == CA::Asked);
        CHECK(t.CheckCaller("origin:https://b.test@10.0.0.9", "", 100 + SeqAutomationSessions::kDeclinedMS, again) == CA::Asked);
    }
}

TEST_CASE("Automation caller: a loopback request under another host name is flagged", "[automation][caller]") {
    // A page that rebound its domain to 127.0.0.1: with or without an Origin.
    auto noOrigin = Classify("127.0.0.1", { { "Host", "rebind.example:49913" } });
    CHECK(noOrigin.foreignHost);
    CHECK(noOrigin.id == "hostname:rebind.example:49913");
    auto post = Classify("127.0.0.1", { { "Host", "rebind.example:49913" }, { "Origin", "http://rebind.example:49913" } });
    CHECK(post.foreignHost);
    CHECK(post.kind == Kind::Browser);

    CHECK_FALSE(Classify("127.0.0.1", { { "Host", "localhost:49913" } }).foreignHost);
    CHECK_FALSE(Classify("127.0.0.1", { { "Host", "127.0.0.1:49913" }, { "Origin", "https://example.com" } }).foreignHost);
    CHECK_FALSE(Classify("127.0.0.1", {}).foreignHost);

    CHECK(AutomationNeedsGrantForForeignHost(noOrigin, true, "getModels"));
    CHECK(AutomationNeedsGrantForForeignHost(post, true, "getSongStructure"));
    CHECK_FALSE(AutomationNeedsGrantForForeignHost(post, false, "getModels"));
    CHECK_FALSE(AutomationNeedsGrantForForeignHost(post, true, "requestEditSession"));
    CHECK_FALSE(AutomationNeedsGrantForForeignHost(post, true, "getEditSession"));
    CHECK_FALSE(AutomationNeedsGrantForForeignHost(post, true, "getVersion"));
    CHECK_FALSE(AutomationNeedsGrantForForeignHost(Classify("127.0.0.1", { { "Host", "localhost" } }), true, "getModels"));
}

TEST_CASE("Automation caller: a rebound host name is refused reads until allowed", "[automation][caller]") {
    AutoFixture f;
    SeqAutomationSessions table;
    f.host.sessions = &table;
    f.host.requireConsent = true;
    f.host.SetCaller(Classify("127.0.0.1", { { "Host", "rebind.example:49913" } }));

    auto denied = f.Run("getSongStructure");
    CHECK(denied.code == 403);
    CHECK(f.Run("getUndoState").code == 403);

    // The page can still ask, and a session the user approves lets it read.
    auto asked = f.Run("requestEditSession", { { "client", "Page" }, { "purpose", "look" } });
    REQUIRE(asked.code == 200);
    REQUIRE(table.Approve(asked.body["request"], f.host.now));
    CHECK(f.Run("getSongStructure").code == 200);

    // With approval off nobody is held back.
    f.host.requireConsent = false;
    table.EndAll();
    CHECK(f.Run("getSongStructure").code == 200);

    // A program on this computer is not affected.
    f.host.requireConsent = true;
    f.host.SetCaller(Classify("127.0.0.1", { { "Host", "127.0.0.1:49913" } }));
    CHECK(f.Run("getSongStructure").code == 200);
}
