#include "test_seq_automation_common.h"

#include <algorithm>
#include "render/AutomationHttp.h"
#include "render/SequenceElementCommands.h"
#include "render/AutomationService.h"

// The automation API over HTTP for hosts without the desktop server (the
// iPad): the request parser, the service (xlDoAutomation, MCP, CORS,
// preflights, approval), and the change each edit reports to the host.

using namespace seqauto_test;

namespace {

AutomationHttpRequest Parse(const std::string& raw) {
    AutomationHttpParser p;
    REQUIRE(p.Feed(raw.data(), raw.size()) == AutomationHttpParser::State::Done);
    return p.Request();
}

AutomationHttpRequest Post(const std::string& path, const json& body, std::vector<std::pair<std::string, std::string>> headers = {}) {
    AutomationHttpRequest r;
    r.method = "POST";
    r.path = path;
    r.target = path;
    r.body = body.dump();
    headers.emplace_back("Host", "127.0.0.1:49913");
    r.headers = headers;
    return r;
}

std::string HeaderOf(const AutomationHttpResponse& r, const std::string& name) {
    for (const auto& [k, v] : r.headers) {
        if (k == name) return v;
    }
    return {};
}

struct ServiceFixture : AutoFixture {
    SeqAutomationSessions table;
    AutomationServiceOptions options;
    ServiceFixture() {
        host.sessions = &table;
        host.requireConsent = true;
        options.appVersion = "9.9";
    }
    AutomationHttpResponse Send(const AutomationHttpRequest& r, const std::string& peer = "127.0.0.1") {
        return HandleAutomationHttp(host, r, peer, options);
    }
    json Body(const AutomationHttpResponse& r) {
        return json::parse(r.body);
    }
    json AddOn(const std::string& row, int start, int end) {
        return { { "op", "add" }, { "row", row }, { "layer", 0 }, { "name", "On" }, { "start", start }, { "end", end } };
    }
};

} // namespace

TEST_CASE("Automation HTTP: requests arrive in pieces", "[automation][http]") {
    const std::string raw = "POST /xlDoAutomation?a=1&b=x%20y+z HTTP/1.1\r\nhost: localhost\r\nContent-LENGTH: 11\r\n\r\n{\"cmd\":\"x\"}";
    AutomationHttpParser p;
    for (size_t i = 0; i + 1 < raw.size(); ++i) {
        REQUIRE(p.Feed(&raw[i], 1) == AutomationHttpParser::State::NeedMore);
    }
    REQUIRE(p.Feed(&raw[raw.size() - 1], 1) == AutomationHttpParser::State::Done);
    const auto& r = p.Request();
    REQUIRE(r.method == "POST");
    REQUIRE(r.path == "/xlDoAutomation");
    REQUIRE(r.query.at("a") == "1");
    REQUIRE(r.query.at("b") == "x y z");
    REQUIRE(r.Header("Host") == "localhost");
    REQUIRE(r.Header("content-length") == "11");
    REQUIRE(r.body == "{\"cmd\":\"x\"}");

    REQUIRE(Parse("GET /getVersion HTTP/1.1\r\n\r\n").body.empty());
    REQUIRE(Parse("GET /a%2Fb HTTP/1.0\r\n\r\n").path == "/a/b");
}

TEST_CASE("Automation HTTP: bad requests are refused", "[automation][http]") {
    auto fails = [](const std::string& raw, int status) {
        AutomationHttpParser p;
        INFO(raw);
        REQUIRE(p.Feed(raw.data(), raw.size()) == AutomationHttpParser::State::Error);
        REQUIRE(p.ErrorStatus() == status);
    };
    fails("GARBAGE\r\n\r\n", 400);
    fails("GET / FTP/1.0\r\n\r\n", 400);
    fails("POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n", 501);
    fails("POST / HTTP/1.1\r\nContent-Length: abc\r\n\r\n", 400);
    fails("POST / HTTP/1.1\r\nContent-Length: 999999999999\r\n\r\n", 413);
    fails("GET / HTTP/1.1\r\nNoColonHere\r\n\r\n", 400);
    AutomationHttpParser big;
    std::string huge(AutomationHttpParser::kMaxHeaderBytes + 10, 'a');
    REQUIRE(big.Feed(huge.data(), huge.size()) == AutomationHttpParser::State::Error);
}

TEST_CASE("Automation HTTP: responses", "[automation][http]") {
    AutomationHttpResponse r;
    r.body = "{}";
    r.headers.emplace_back("Vary", "Origin");
    const std::string out = SerializeAutomationHttpResponse(r);
    REQUIRE(out.rfind("HTTP/1.1 200 OK\r\n", 0) == 0);
    REQUIRE(out.find("Content-Length: 2\r\n") != std::string::npos);
    REQUIRE(out.find("Connection: close\r\n") != std::string::npos);
    REQUIRE(out.find("Vary: Origin\r\n") != std::string::npos);
    REQUIRE(out.substr(out.size() - 6) == "\r\n\r\n{}");
    AutomationHttpResponse none;
    none.status = 204;
    const std::string empty = SerializeAutomationHttpResponse(none);
    REQUIRE(empty.find("Content-Length") == std::string::npos);
    REQUIRE(empty.substr(empty.size() - 4) == "\r\n\r\n");
}

TEST_CASE("Automation service: commands, version, unknown commands, busy", "[automation][service]") {
    ServiceFixture f;
    auto v = f.Send(Post("/xlDoAutomation", { { "cmd", "getVersion" } }));
    REQUIRE(v.status == 200);
    REQUIRE(f.Body(v)["version"] == "9.9");

    auto summary = f.Send(Post("/xlDoAutomation", { { "cmd", "getSequenceSummary" } }));
    INFO(summary.body);
    REQUIRE(summary.status == 200);
    REQUIRE(f.Body(summary)["worked"] == true);

    REQUIRE(f.Send(Post("/xlDoAutomation", { { "cmd", "addEffect" } })).status == 404); // desktop-only command
    REQUIRE(f.Send(Post("/xlDoAutomation", json::array({ 1 }))).status == 400);
    auto noCmd = f.Send(Post("/xlDoAutomation", { { "x", 1 } }));
    REQUIRE(noCmd.status == 400);

    AutomationHttpRequest path;
    path.method = "GET";
    path.path = "/getRows";
    REQUIRE(f.Send(path).status == 200);

    f.host.busy = "saving";
    auto busy = f.Send(Post("/xlDoAutomation", { { "cmd", "getRows" } }));
    REQUIRE(busy.status == 503);
    REQUIRE(f.Body(busy)["msg"].get<std::string>().find("saving") != std::string::npos);
}

TEST_CASE("Automation service: edits need a session, and report what they changed", "[automation][service]") {
    ServiceFixture f;
    const std::string before = f.Describe();
    auto refused = f.Send(Post("/xlDoAutomation", { { "cmd", "editEffects" }, { "ops", json::array({ f.AddOn("Grid", 0, 1000) }) } }));
    REQUIRE(refused.status == 401);
    REQUIRE(f.Describe() == before);
    REQUIRE(f.host.applied.empty());

    auto pending = f.Send(Post("/xlDoAutomation", { { "cmd", "requestEditSession" }, { "client", "Claude" } }));
    REQUIRE(pending.status == 200);
    const std::string id = f.Body(pending)["request"];
    const EditSessionRequest* req = f.table.FindRequest(id);
    REQUIRE(req != nullptr);
    REQUIRE(req->callerDescription == "A program on this computer");
    REQUIRE(f.table.Approve(id, f.host.now));
    const std::string token = f.Body(f.Send(Post("/xlDoAutomation", { { "cmd", "getEditSession" }, { "request", id } })))["session"];

    auto ok = f.Send(Post("/xlDoAutomation", { { "cmd", "editEffects" }, { "session", token }, { "ops", json::array({ f.AddOn("Grid", 0, 1000) }) } }));
    INFO(ok.body);
    REQUIRE(ok.status == 200);
    REQUIRE(f.host.applied.size() == 1);
    const Collab::SequenceChange& c = f.host.applied.front();
    REQUIRE(c.rows.size() == 1);
    REQUIRE(c.rows.front() == f.se.GetElement("Grid")->GetUid());
    REQUIRE(c.startMS == 0);
    REQUIRE(c.endMS == 1000);
    REQUIRE(c.effects.size() == 1);

    // Reads report nothing.
    REQUIRE(f.Send(Post("/xlDoAutomation", { { "cmd", "getRows" } })).status == 200);
    REQUIRE(f.host.applied.size() == 1);
}

TEST_CASE("Automation service: a refused or rolled-back edit reports no change", "[automation][service]") {
    ServiceFixture f;
    auto pending = f.Send(Post("/xlDoAutomation", { { "cmd", "requestEditSession" }, { "client", "Claude" }, { "rows", json::array({ "Line" }) } }));
    const std::string id = f.Body(pending)["request"];
    REQUIRE(f.table.Approve(id, f.host.now));
    const std::string token = f.Body(f.Send(Post("/xlDoAutomation", { { "cmd", "getEditSession" }, { "request", id } })))["session"];
    auto outside = f.Send(Post("/xlDoAutomation", { { "cmd", "editEffects" }, { "session", token },
                                                    { "ops", json::array({ f.AddOn("Line", 0, 1000), f.AddOn("Grid", 0, 1000) }) } }));
    REQUIRE(outside.status == 409);
    REQUIRE(f.host.applied.empty());
    auto inside = f.Send(Post("/xlDoAutomation", { { "cmd", "editEffects" }, { "session", token }, { "ops", json::array({ f.AddOn("Line", 0, 1000) }) } }));
    REQUIRE(inside.status == 200);
    REQUIRE(f.host.applied.size() == 1);
}

TEST_CASE("Automation service: CORS and preflights", "[automation][service]") {
    ServiceFixture f;
    const std::vector<std::pair<std::string, std::string>> page = { { "Origin", "https://a.test" } };

    AutomationHttpRequest pre;
    pre.method = "OPTIONS";
    pre.path = "/xlDoAutomation";
    pre.headers = page;
    auto preflight = f.Send(pre);
    REQUIRE(preflight.status == 204);
    REQUIRE(HeaderOf(preflight, "Access-Control-Allow-Origin") == "https://a.test");
    // A browser MCP client sends the 2026-07-28 headers, so the preflight must allow them.
    for (const char* h : { "MCP-Protocol-Version", "Mcp-Method", "Mcp-Name" }) {
        CHECK(HeaderOf(preflight, "Access-Control-Allow-Headers").find(h) != std::string::npos);
    }

    REQUIRE(HeaderOf(f.Send(Post("/xlDoAutomation", { { "cmd", "getRows" } }, page)), "Access-Control-Allow-Origin").empty());
    REQUIRE(HeaderOf(f.Send(Post("/xlDoAutomation", { { "cmd", "getVersion" } }, page)), "Access-Control-Allow-Origin") == "https://a.test");
    REQUIRE(HeaderOf(f.Send(Post("/xlDoAutomation", { { "cmd", "getRows" } })), "Access-Control-Allow-Origin").empty()); // not a browser

    // Once the page has a session it may read replies.
    auto pending = f.Send(Post("/xlDoAutomation", { { "cmd", "requestEditSession" }, { "client", "Helper" } }, page));
    REQUIRE(HeaderOf(pending, "Access-Control-Allow-Origin") == "https://a.test");
    const std::string id = f.Body(pending)["request"];
    REQUIRE(f.table.FindRequest(id)->callerDescription == "A web page at https://a.test");
    REQUIRE(f.table.Approve(id, f.host.now));
    REQUIRE(HeaderOf(f.Send(Post("/xlDoAutomation", { { "cmd", "getRows" } }, page)), "Access-Control-Allow-Origin") == "https://a.test");
    const std::vector<std::pair<std::string, std::string>> other = { { "Origin", "https://b.test" } };
    REQUIRE(HeaderOf(f.Send(Post("/xlDoAutomation", { { "cmd", "getRows" } }, other)), "Access-Control-Allow-Origin").empty());

    f.options.approval = AutomationApproval::Off;
    REQUIRE(HeaderOf(f.Send(Post("/xlDoAutomation", { { "cmd", "getRows" } }, other)), "Access-Control-Allow-Origin") == "*");
}

TEST_CASE("Automation service: MCP", "[automation][service]") {
    ServiceFixture f;
    auto rpc = [&f](const json& req) { return f.Body(f.Send(Post("/mcp", req))); };
    auto init = rpc({ { "jsonrpc", "2.0" }, { "id", 1 }, { "method", "initialize" } });
    REQUIRE(init["result"]["serverInfo"]["version"] == "9.9");
    REQUIRE(init["result"]["protocolVersion"] == "2025-11-25");
    auto list = rpc({ { "jsonrpc", "2.0" }, { "id", 2 }, { "method", "tools/list" } });
    bool hasEdit = false;
    for (const auto& t : list["result"]["tools"]) {
        if (t["name"] == "editEffects") hasEdit = true;
    }
    REQUIRE(hasEdit);
    auto call = rpc({ { "jsonrpc", "2.0" }, { "id", 3 }, { "method", "tools/call" }, { "params", { { "name", "getRows" }, { "arguments", json::object() } } } });
    REQUIRE(call["result"]["isError"] == false);
    REQUIRE(json::parse(call["result"]["content"][0]["text"].get<std::string>())["rows"].is_array());
    auto edit = rpc({ { "jsonrpc", "2.0" }, { "id", 4 }, { "method", "tools/call" },
                      { "params", { { "name", "editEffects" }, { "arguments", { { "ops", json::array({ f.AddOn("Grid", 0, 1000) }) } } } } } });
    REQUIRE(edit["result"]["isError"] == true); // no session
    REQUIRE(rpc({ { "jsonrpc", "2.0" }, { "id", 5 }, { "method", "tools/call" }, { "params", { { "name", "nope" } } } })["error"]["code"] == -32602);
    REQUIRE(rpc({ { "jsonrpc", "2.0" }, { "id", 6 }, { "method", "nope" } })["error"]["code"] == -32601);
    REQUIRE(f.Send(Post("/mcp", { { "jsonrpc", "2.0" }, { "method", "notifications/initialized" } })).status == 202);
    AutomationHttpRequest bad = Post("/mcp", json::object());
    bad.body = "{not json";
    REQUIRE(f.Body(f.Send(bad))["error"]["code"] == -32700);
}

TEST_CASE("Automation HTTP: echoed header values carry no control characters", "[automation][service]") {
    AutomationHttpResponse r;
    r.body = "{}";
    r.headers.emplace_back("Access-Control-Allow-Origin", std::string("https://a.test\nX-Injected: 1\r\n\r\n\x01\x0b\x0c\x7f") + std::string(1, '\0') + "z");
    const std::string out = SerializeAutomationHttpResponse(r);
    const size_t headEnd = out.find("\r\n\r\n");
    REQUIRE(headEnd != std::string::npos);
    const std::string head = out.substr(0, headEnd);
    CHECK(head.find("Access-Control-Allow-Origin: https://a.testX-Injected: 1z") != std::string::npos);
    for (unsigned char c : head) {
        if (c == '\r' || c == '\n') continue;
        CHECK(c >= 0x20);
        CHECK(c != 0x7f);
    }
    // Only the head's own line breaks: status, 3 fixed headers, the echoed one.
    CHECK(std::count(head.begin(), head.end(), '\n') == 4);
    CHECK(out.substr(headEnd + 4) == "{}");
}

TEST_CASE("Automation HTTP: the parser reports the announced body size once the headers are in", "[automation][service]") {
    AutomationHttpParser p;
    const std::string head = "POST /xlDoAutomation HTTP/1.1\r\nHost: localhost\r\nContent-Length: 5000\r\n\r\n";
    CHECK(p.Feed(head.data(), head.size()) == AutomationHttpParser::State::NeedMore);
    CHECK(p.HeadReceived());
    CHECK(p.ContentLength() == 5000);
    CHECK(p.Request().Header("Host") == "localhost");

    AutomationHttpParser partial;
    const std::string half = "POST /x HTTP/1.1\r\nContent-Len";
    partial.Feed(half.data(), half.size());
    CHECK_FALSE(partial.HeadReceived());
}

TEST_CASE("Undo step count tells a kept step from one that was rolled back", "[automation][service]") {
    using namespace seqauto_test;
    AutoFixture f;
    UndoManager& undo = f.Undo();
    const size_t base = undo.GetUndoStepCount();
    int n = 0;
    auto addTrack = [&f, &n]() {
        ElementSnapshot snap;
        snap.timing = true;
        snap.name = "Track" + std::to_string(++n);
        LayerSnapshot l;
        l.name = "Layer";
        snap.layers.push_back(l);
        return f.se.GetCommandExecutor().Execute(std::make_unique<AddElementCommand>(snap, f.se.GetElement("Line")->GetUid())).Ok();
    };

    auto kept = SeqAuto::RunEdit(f.host, "Add Track", true, [&]() -> SeqAutomationResult {
        REQUIRE(addTrack());
        return SeqAutomationResult{ 200, nlohmann::json::object() };
    });
    REQUIRE(kept.code == 200);
    CHECK(undo.GetUndoStepCount() == base + 1);

    const uint64_t serial = undo.GetHistorySerial();
    auto rolledBack = SeqAuto::RunEdit(f.host, "Add Track", true, [&]() -> SeqAutomationResult {
        REQUIRE(addTrack());
        return SeqAuto::Refused("vetoed");
    });
    CHECK(rolledBack.code == 409);
    CHECK(undo.GetHistorySerial() != serial);
    CHECK(undo.GetUndoStepCount() == base + 1);

    f.ctx.abortSucceeds = false;
    auto failedRollback = SeqAuto::RunEdit(f.host, "Add Track", true, [&]() -> SeqAutomationResult {
        REQUIRE(addTrack());
        return SeqAuto::Refused("vetoed");
    });
    CHECK(failedRollback.body["rollbackFailed"] == true);
    CHECK(undo.GetUndoStepCount() == base + 2);
}

TEST_CASE("Automation service: MCP returns pictures as image blocks", "[automation][service]") {
    json withImage = { { "image", "iVBORw0KGgo=" }, { "mimeType", "image/png" }, { "width", 4 }, { "worked", true } };
    json r = AutomationMcpToolResult(withImage.dump(), false);
    REQUIRE(r["content"].size() == 2);
    REQUIRE(r["content"][0]["type"] == "image");
    REQUIRE(r["content"][0]["data"] == "iVBORw0KGgo=");
    REQUIRE(r["content"][0]["mimeType"] == "image/png");
    json rest = json::parse(r["content"][1]["text"].get<std::string>());
    REQUIRE_FALSE(rest.contains("image"));
    REQUIRE(rest["width"] == 4);
    json plain = AutomationMcpToolResult("{\"rows\":[]}", false);
    REQUIRE(plain["content"].size() == 1);
    REQUIRE(plain["content"][0]["type"] == "text");
    REQUIRE(AutomationMcpToolResult("not json", true)["isError"] == true);
}

TEST_CASE("Automation service: MCP returns videos as embedded resources", "[automation][service]") {
    json withVideo = { { "video", "AAAAGGZ0eXA=" }, { "mimeType", "video/mp4" }, { "frames", 10 }, { "worked", true } };
    json r = AutomationMcpToolResult(withVideo.dump(), false);
    REQUIRE(r["content"].size() == 2);
    REQUIRE(r["content"][0]["type"] == "resource");
    REQUIRE(r["content"][0]["resource"]["blob"] == "AAAAGGZ0eXA=");
    REQUIRE(r["content"][0]["resource"]["mimeType"] == "video/mp4");
    json rest = json::parse(r["content"][1]["text"].get<std::string>());
    REQUIRE_FALSE(rest.contains("video"));
    REQUIRE(rest["frames"] == 10);
}

TEST_CASE("Automation service: MCP version negotiation and the GET stream", "[automation][service]") {
    ServiceFixture f;
    auto init = [&f](const std::string& v) {
        return f.Body(f.Send(Post("/mcp", { { "jsonrpc", "2.0" }, { "id", 1 }, { "method", "initialize" }, { "params", { { "protocolVersion", v } } } })))["result"]["protocolVersion"].get<std::string>();
    };
    // A version this server speaks is echoed; anything else gets the newest.
    REQUIRE(init("2025-03-26") == "2025-03-26");
    REQUIRE(init("2025-06-18") == "2025-06-18");
    REQUIRE(init("2025-11-25") == "2025-11-25");
    REQUIRE(init("2099-01-01") == "2025-11-25");
    REQUIRE(NegotiateMcpProtocolVersion("") == "2025-11-25");

    // Bad arguments are a tool error the model can read, not a protocol error.
    json bad = f.Body(f.Send(Post("/mcp", { { "jsonrpc", "2.0" }, { "id", 2 }, { "method", "tools/call" },
                                           { "params", { { "name", "getTimingMarks" }, { "arguments", { { "track", 42 } } } } } })));
    REQUIRE_FALSE(bad.contains("error"));
    REQUIRE(bad["result"]["isError"] == true);

    // No SSE stream: the GET a Streamable HTTP client opens after initialize
    // (and a DELETE ending a session) must get 405, not a 200 text reply.
    for (const char* m : { "GET", "DELETE" }) {
        AutomationHttpRequest r = Post("/mcp", json::object());
        r.method = m;
        r.body.clear();
        r.headers.emplace_back("Accept", "text/event-stream");
        AutomationHttpResponse resp = f.Send(r);
        REQUIRE(resp.status == 405);
        REQUIRE(HeaderOf(resp, "Allow") == "POST, OPTIONS");
    }
}

TEST_CASE("Automation MCP: a host's own tool set", "[automation][service]") {
    AutomationServiceOptions options;
    options.appVersion = "1.0";
    std::vector<std::string> ran;
    AutomationMcpTools tools;
    tools.tools.push_back({ "hostTool", "A host-only tool.", json{ { "type", "object" } } });
    tools.tools.push_back({ "throws", "Reads a badly typed argument.", json{ { "type", "object" } } });
    tools.run = [&ran](const std::string& name, const json& args) {
        ran.push_back(name);
        if (name == "throws") (void)args.at("n").get<int>();
        return AutomationMcpCallResult{ R"({"res":200,"msg":"ok"})", false };
    };
    auto rpc = [&](const json& req) { return json::parse(HandleAutomationMcp("POST", req.dump(), options, tools).body); };

    auto list = rpc({ { "jsonrpc", "2.0" }, { "id", 1 }, { "method", "tools/list" } });
    REQUIRE(list["result"]["tools"].size() == 2);
    REQUIRE(list["result"]["tools"][0]["name"] == "hostTool");

    auto ok = rpc({ { "jsonrpc", "2.0" }, { "id", 2 }, { "method", "tools/call" }, { "params", { { "name", "hostTool" } } } });
    REQUIRE(ok["result"]["isError"] == false);
    REQUIRE(ran == std::vector<std::string>{ "hostTool" });

    // A tool the host didn't list is never run.
    auto unknown = rpc({ { "jsonrpc", "2.0" }, { "id", 3 }, { "method", "tools/call" }, { "params", { { "name", "getRows" } } } });
    REQUIRE(unknown["error"]["code"] == -32602);
    REQUIRE(ran.size() == 1);

    // A throw while reading arguments is a tool error, not a protocol error or a crash.
    auto bad = rpc({ { "jsonrpc", "2.0" }, { "id", 4 }, { "method", "tools/call" }, { "params", { { "name", "throws" }, { "arguments", { { "n", "x" } } } } } });
    REQUIRE_FALSE(bad.contains("error"));
    REQUIRE(bad["result"]["isError"] == true);

    // A non-string protocolVersion is ignored rather than thrown on.
    auto init = rpc({ { "jsonrpc", "2.0" }, { "id", 5 }, { "method", "initialize" }, { "params", { { "protocolVersion", 7 } } } });
    REQUIRE(init["result"]["protocolVersion"] == "2025-11-25");
    REQUIRE(init["result"]["serverInfo"]["version"] == "1.0");

    REQUIRE(HandleAutomationMcp("GET", "", options, tools).status == 405);
}

namespace {

const char* const kMeta = "io.modelcontextprotocol/protocolVersion";
const char* const kMetaCaps = "io.modelcontextprotocol/clientCapabilities";

json ModernMeta(const std::string& version = "2026-07-28") {
    return { { kMeta, version },
             { "io.modelcontextprotocol/clientInfo", { { "name", "claude-code" }, { "version", "2.1.337" } } },
             { kMetaCaps, { { "roots", { { "listChanged", true } } }, { "extensions", { { "io.modelcontextprotocol/tasks", json::object() } } } } } };
}

json ModernReq(const std::string& method, json params = json::object(), const std::string& version = "2026-07-28") {
    params["_meta"] = ModernMeta(version);
    return { { "jsonrpc", "2.0" }, { "id", 0 }, { "method", method }, { "params", params } };
}

struct ModernFixture {
    AutomationServiceOptions options;
    AutomationMcpTools tools;
    std::vector<std::string> ran;
    ModernFixture() {
        options.serverName = "xLights";
        options.appVersion = "9.9";
        tools.tools.push_back({ "hostTool", "A host-only tool.", json{ { "type", "object" } } });
        tools.run = [this](const std::string& name, const json&) {
            ran.push_back(name);
            return AutomationMcpCallResult{ R"({"res":200,"msg":"ok"})", false };
        };
    }
    AutomationHttpResponse Send(const json& req, std::map<std::string, std::string> headers) {
        return HandleAutomationMcp("POST", req.dump(), options, tools, [headers](const std::string& n) {
            for (const auto& [k, v] : headers) {
                if (k.size() == n.size() && std::equal(k.begin(), k.end(), n.begin(), [](char a, char b) { return std::tolower(a) == std::tolower(b); })) return v;
            }
            return std::string();
        });
    }
    // The headers a conforming client sends for `req`.
    static std::map<std::string, std::string> Headers(const json& req) {
        std::map<std::string, std::string> h;
        h["mcp-protocol-version"] = "2026-07-28";
        h["mcp-method"] = req["method"].get<std::string>();
        if (req["method"] == "tools/call") h["mcp-name"] = req["params"]["name"].get<std::string>();
        return h;
    }
};

} // namespace

TEST_CASE("Automation MCP 2026-07-28: server/discover as Claude Code sends it", "[automation][service][mcp2026]") {
    ModernFixture f;
    json req = json::parse(R"({"jsonrpc":"2.0","id":0,"method":"server/discover","params":{"_meta":{
      "io.modelcontextprotocol/protocolVersion":"2026-07-28",
      "io.modelcontextprotocol/clientInfo":{"name":"claude-code","title":"Claude Code","version":"2.1.337","description":"Anthropic's agentic coding tool","websiteUrl":"https://claude.com/claude-code"},
      "io.modelcontextprotocol/clientCapabilities":{"roots":{"listChanged":true},"elicitation":{"form":{},"url":{}},"extensions":{"io.modelcontextprotocol/tasks":{}}}}}})");
    AutomationHttpResponse resp = f.Send(req, { { "mcp-method", "server/discover" }, { "mcp-protocol-version", "2026-07-28" }, { "accept", "application/json, text/event-stream" } });
    REQUIRE(resp.status == 200);
    REQUIRE(resp.contentType == "application/json");
    json j = json::parse(resp.body);
    REQUIRE(j["jsonrpc"] == "2.0");
    REQUIRE(j["id"] == 0);
    const json& r = j["result"];
    REQUIRE(r["resultType"] == "complete");
    REQUIRE(r["supportedVersions"].front() == "2026-07-28");
    REQUIRE(r["supportedVersions"].size() == 4);
    REQUIRE(r["capabilities"]["tools"].is_object());
    REQUIRE(r["ttlMs"].is_number());
    REQUIRE(r["cacheScope"] == "public");
    REQUIRE(r["_meta"]["io.modelcontextprotocol/serverInfo"]["name"] == "xLights");
    REQUIRE(r["_meta"]["io.modelcontextprotocol/serverInfo"]["version"] == "9.9");
}

TEST_CASE("Automation MCP 2026-07-28: tools/list and tools/call", "[automation][service][mcp2026]") {
    ModernFixture f;
    json list = ModernReq("tools/list");
    json lj = json::parse(f.Send(list, ModernFixture::Headers(list)).body);
    REQUIRE(lj["result"]["resultType"] == "complete");
    REQUIRE(lj["result"]["ttlMs"].is_number());
    REQUIRE(lj["result"]["cacheScope"] == "public");
    REQUIRE(lj["result"]["tools"].size() == 1);
    REQUIRE(lj["result"]["_meta"]["io.modelcontextprotocol/serverInfo"]["name"] == "xLights");

    json call = ModernReq("tools/call", { { "name", "hostTool" }, { "arguments", json::object() } });
    AutomationHttpResponse resp = f.Send(call, ModernFixture::Headers(call));
    REQUIRE(resp.status == 200);
    json cj = json::parse(resp.body);
    REQUIRE(cj["result"]["resultType"] == "complete");
    REQUIRE(cj["result"]["isError"] == false);
    REQUIRE(cj["result"]["content"][0]["type"] == "text");
    REQUIRE(cj["result"]["_meta"]["io.modelcontextprotocol/serverInfo"]["version"] == "9.9");
    REQUIRE(f.ran == std::vector<std::string>{ "hostTool" });

    // An unknown tool is -32602 and never runs.
    json bad = ModernReq("tools/call", { { "name", "nope" } });
    REQUIRE(json::parse(f.Send(bad, ModernFixture::Headers(bad)).body)["error"]["code"] == -32602);
    REQUIRE(f.ran.size() == 1);

    // A base64-sentinel Mcp-Name decodes before the comparison ("hostTool").
    auto h = ModernFixture::Headers(call);
    h["mcp-name"] = "=?base64?aG9zdFRvb2w=?=";
    REQUIRE(f.Send(call, h).status == 200);
}

TEST_CASE("Automation MCP 2026-07-28: header and _meta validation", "[automation][service][mcp2026]") {
    ModernFixture f;
    json call = ModernReq("tools/call", { { "name", "hostTool" } });
    auto expectError = [&](const AutomationHttpResponse& r, int status, int code) {
        REQUIRE(r.status == status);
        json j = json::parse(r.body);
        REQUIRE(j["error"]["code"] == code);
        REQUIRE(j["id"] == 0);
    };
    const auto good = ModernFixture::Headers(call);

    auto h = good;
    h.erase("mcp-protocol-version");
    expectError(f.Send(call, h), 400, -32020);
    h = good;
    h["mcp-protocol-version"] = "2025-11-25";
    expectError(f.Send(call, h), 400, -32020);
    h = good;
    h.erase("mcp-method");
    expectError(f.Send(call, h), 400, -32020);
    h = good;
    h["mcp-method"] = "tools/list";
    expectError(f.Send(call, h), 400, -32020);
    h = good;
    h.erase("mcp-name");
    expectError(f.Send(call, h), 400, -32020);
    h = good;
    h["mcp-name"] = "other";
    expectError(f.Send(call, h), 400, -32020);
    h["mcp-name"] = "=?base64?!!!?=";
    expectError(f.Send(call, h), 400, -32020);
    REQUIRE(f.ran.empty());

    // Missing required _meta: -32602 / 400, whether the header names the version or not.
    json noMeta = { { "jsonrpc", "2.0" }, { "id", 0 }, { "method", "tools/list" }, { "params", json::object() } };
    expectError(f.Send(noMeta, { { "mcp-protocol-version", "2026-07-28" }, { "mcp-method", "tools/list" } }), 400, -32602);
    json noCaps = ModernReq("tools/list");
    noCaps["params"]["_meta"].erase(kMetaCaps);
    expectError(f.Send(noCaps, ModernFixture::Headers(noCaps)), 400, -32602);
    json noVer = ModernReq("tools/list");
    noVer["params"]["_meta"].erase(kMeta);
    expectError(f.Send(noVer, ModernFixture::Headers(noVer)), 400, -32602);

    // Unsupported version: -32022 with data.supported / data.requested.
    json old = ModernReq("tools/list", json::object(), "1900-01-01");
    auto oh = ModernFixture::Headers(old);
    oh["mcp-protocol-version"] = "1900-01-01";
    AutomationHttpResponse ur = f.Send(old, oh);
    expectError(ur, 400, -32022);
    json ud = json::parse(ur.body)["error"]["data"];
    REQUIRE(ud["requested"] == "1900-01-01");
    REQUIRE(ud["supported"].front() == "2026-07-28");

    // ping and initialize no longer exist: 404 / -32601. Unknown methods too.
    for (const char* m : { "ping", "initialize", "resources/list" }) {
        json q = ModernReq(m);
        expectError(f.Send(q, ModernFixture::Headers(q)), 404, -32601);
    }

    // No header lookup at all: a modern request can't pass the header check.
    expectError(HandleAutomationMcp("POST", ModernReq("tools/list").dump(), f.options, f.tools), 400, -32020);
}

TEST_CASE("Automation MCP 2026-07-28: older clients are unchanged", "[automation][service][mcp2026]") {
    ModernFixture f;
    json init = { { "jsonrpc", "2.0" }, { "id", 1 }, { "method", "initialize" }, { "params", { { "protocolVersion", "2025-06-18" } } } };
    for (auto hdrs : { std::map<std::string, std::string>{}, std::map<std::string, std::string>{ { "mcp-protocol-version", "2025-06-18" } } }) {
        AutomationHttpResponse r = f.Send(init, hdrs);
        REQUIRE(r.status == 200);
        json j = json::parse(r.body);
        REQUIRE(j["result"]["protocolVersion"] == "2025-06-18");
        REQUIRE_FALSE(j["result"].contains("resultType"));
    }
    json ping = { { "jsonrpc", "2.0" }, { "id", 2 }, { "method", "ping" } };
    AutomationHttpResponse p = f.Send(ping, { { "mcp-protocol-version", "2025-11-25" } });
    REQUIRE(p.status == 200);
    REQUIRE(json::parse(p.body)["result"].empty());
    json list = { { "jsonrpc", "2.0" }, { "id", 3 }, { "method", "tools/list" } };
    json lj = json::parse(f.Send(list, { { "mcp-protocol-version", "2025-11-25" } }).body);
    REQUIRE_FALSE(lj["result"].contains("ttlMs"));
    REQUIRE_FALSE(lj["result"].contains("resultType"));
    json unk = { { "jsonrpc", "2.0" }, { "id", 4 }, { "method", "server/discover" } };
    AutomationHttpResponse u = f.Send(unk, {});
    REQUIRE(u.status == 200);
    REQUIRE(json::parse(u.body)["error"]["code"] == -32601);
    json call = { { "jsonrpc", "2.0" }, { "id", 5 }, { "method", "tools/call" }, { "params", { { "name", "hostTool" } } } };
    REQUIRE(f.Send(call, {}).status == 200);
    REQUIRE(f.ran.size() == 1);
}
