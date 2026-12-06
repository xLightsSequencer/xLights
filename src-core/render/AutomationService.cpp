/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "AutomationService.h"

#include "SeqAutomation.h"
#include "SeqAutomationConsent.h"

#include <algorithm>

#include "nlohmann/json.hpp"

namespace {

constexpr const char* kMcpProtocolVersion = "2025-11-25";

AutomationHttpResponse Json(int status, const nlohmann::json& body) {
    AutomationHttpResponse r;
    r.status = status;
    r.body = AutomationJsonText(body);
    return r;
}

AutomationHttpResponse Message(int status, const std::string& msg) {
    nlohmann::json b = nlohmann::json::object();
    b["msg"] = msg;
    b["worked"] = status < 400;
    return Json(status, b);
}

// The access-control-allow-origin value for a reply, or "" for none.
std::string CorsOrigin(ISeqAutomationHost& host, const AutomationCaller& caller, const std::string& cmd,
                       const AutomationServiceOptions& options) {
    if (options.approval == AutomationApproval::Off) {
        return "*";
    }
    if (caller.origin.empty()) {
        return {}; // not a browser: CORS doesn't apply
    }
    // Answering these leaks nothing, and a page must read them to ask for approval.
    if (cmd == "OPTIONS" || cmd == "getVersion" || cmd == "requestEditSession" || cmd == "getEditSession") {
        return caller.origin;
    }
    SeqAutomationSessions* sessions = host.Sessions();
    if (sessions != nullptr && sessions->CallerHasAccess(caller.id, host.NowMS())) {
        return caller.origin;
    }
    return {};
}

void AddCors(AutomationHttpResponse& r, const std::string& origin) {
    if (!origin.empty()) {
        r.headers.emplace_back("Access-Control-Allow-Origin", origin);
        r.headers.emplace_back("Vary", "Origin");
    }
}

// One command, as /xlDoAutomation or an MCP tool call runs it.
SeqAutomationResult RunCommand(ISeqAutomationHost& host, const std::string& cmd, const nlohmann::json& args,
                               const AutomationServiceOptions& options) {
    if (cmd == "getVersion") {
        nlohmann::json b = nlohmann::json::object();
        b["version"] = options.appVersion;
        b["worked"] = true;
        return { 200, b };
    }
    auto r = RunSeqAutomation(host, cmd, args);
    if (r) {
        return *r;
    }
    nlohmann::json b = nlohmann::json::object();
    b["msg"] = "'" + cmd + "' is not available here. This app serves the live sequence-editing commands only "
                          "(MCP tools/list, or the xlDo documentation).";
    b["worked"] = false;
    return { 404, b };
}

nlohmann::json RpcError(const nlohmann::json& id, int code, const std::string& message) {
    nlohmann::json err = nlohmann::json::object();
    err["code"] = code;
    err["message"] = message;
    nlohmann::json r = nlohmann::json::object();
    r["jsonrpc"] = "2.0";
    r["id"] = id;
    r["error"] = err;
    return r;
}

nlohmann::json RpcResult(const nlohmann::json& id, const nlohmann::json& result) {
    nlohmann::json r = nlohmann::json::object();
    r["jsonrpc"] = "2.0";
    r["id"] = id;
    r["result"] = result;
    return r;
}

} // namespace

std::string NegotiateMcpProtocolVersion(const std::string& requested) {
    static const char* const kSupported[] = { kMcpProtocolVersion, "2025-06-18", "2025-03-26" };
    for (const char* v : kSupported) {
        if (requested == v) return requested;
    }
    return kMcpProtocolVersion;
}

AutomationMcpTools AutomationCoreMcpTools(ISeqAutomationHost& host, const AutomationServiceOptions& options) {
    AutomationMcpTools t;
    t.tools.push_back({ "getVersion", "Get the running xLights version.", nlohmann::json::parse(R"({"type":"object","properties":{}})") });
    for (const auto& c : SeqAutomationCommands()) {
        t.tools.push_back({ c.name, c.description, c.inputSchema });
    }
    t.run = [&host, &options](const std::string& name, const nlohmann::json& args) {
        SeqAutomationResult r = RunCommand(host, name, args, options);
        return AutomationMcpCallResult{ AutomationJsonText(r.body), r.code >= 400 };
    };
    return t;
}

AutomationHttpResponse HandleAutomationMcp(const std::string& httpMethod, const std::string& body,
                                           const AutomationServiceOptions& options, const AutomationMcpTools& tools) {
    if (httpMethod != "POST") {
        // A stateless server with no SSE stream: the transport spec wants 405
        // for the GET a client opens after initialize.
        AutomationHttpResponse r = Message(405, "xLights MCP server. POST JSON-RPC 2.0 requests here (Streamable HTTP transport, stateless).");
        r.headers.emplace_back("Allow", "POST, OPTIONS");
        return r;
    }
    nlohmann::json req = nlohmann::json::parse(body, nullptr, false);
    if (req.is_discarded()) {
        return Json(200, RpcError(nullptr, -32700, "Parse error."));
    }
    if (!req.is_object() || !req.contains("method") || !req["method"].is_string()) {
        return Json(200, RpcError(nullptr, -32600, "Invalid request."));
    }
    if (!req.contains("id")) {
        AutomationHttpResponse r; // a notification: nothing to answer
        r.status = 202;
        r.contentType = "text/plain";
        return r;
    }
    const nlohmann::json id = req["id"];
    const std::string method = req["method"].get<std::string>();
    const nlohmann::json params = req.contains("params") && req["params"].is_object() ? req["params"] : nlohmann::json::object();

    if (method == "initialize") {
        nlohmann::json caps = nlohmann::json::object();
        caps["tools"] = nlohmann::json::object();
        nlohmann::json info = nlohmann::json::object();
        info["name"] = options.serverName;
        info["version"] = options.appVersion;
        nlohmann::json result = nlohmann::json::object();
        const nlohmann::json requested = params.contains("protocolVersion") ? params["protocolVersion"] : nlohmann::json();
        result["protocolVersion"] = NegotiateMcpProtocolVersion(requested.is_string() ? requested.get<std::string>() : std::string());
        result["capabilities"] = caps;
        result["serverInfo"] = info;
        return Json(200, RpcResult(id, result));
    }
    if (method == "ping") {
        return Json(200, RpcResult(id, nlohmann::json::object()));
    }
    if (method == "tools/list") {
        nlohmann::json list = nlohmann::json::array();
        for (const auto& t : tools.tools) {
            nlohmann::json tj = nlohmann::json::object();
            tj["name"] = t.name;
            tj["description"] = t.description;
            tj["inputSchema"] = t.inputSchema;
            list.push_back(tj);
        }
        nlohmann::json result = nlohmann::json::object();
        result["tools"] = list;
        return Json(200, RpcResult(id, result));
    }
    if (method == "tools/call") {
        if (!params.contains("name") || !params["name"].is_string()) {
            return Json(200, RpcError(id, -32602, "Missing tool name."));
        }
        const std::string name = params["name"].get<std::string>();
        const bool known = std::any_of(tools.tools.begin(), tools.tools.end(), [&name](const AutomationMcpTool& t) { return t.name == name; });
        if (!known || !tools.run) {
            return Json(200, RpcError(id, -32602, "Unknown tool: '" + name + "'."));
        }
        const nlohmann::json args = params.contains("arguments") && params["arguments"].is_object() ? params["arguments"]
                                                                                                   : nlohmann::json::object();
        AutomationMcpCallResult r;
        try {
            r = tools.run(name, args);
        } catch (const std::exception& ex) {
            // Bad arguments are a tool error the model can read and fix, not a
            // protocol error (MCP 2025-11-25).
            nlohmann::json b = nlohmann::json::object();
            b["res"] = 400;
            b["msg"] = std::string("Invalid arguments: ") + ex.what();
            r = { AutomationJsonText(b), true };
        }
        return Json(200, RpcResult(id, AutomationMcpToolResult(r.text, r.isError)));
    }
    return Json(200, RpcError(id, -32601, "Method not found: '" + method + "'."));
}

nlohmann::json AutomationMcpToolResult(const std::string& replyText, bool isError) {
    nlohmann::json content = nlohmann::json::array();
    std::string text = replyText;
    nlohmann::json reply = nlohmann::json::parse(replyText, nullptr, false);
    if (!reply.is_discarded() && reply.is_object() && reply.contains("image") && reply["image"].is_string() &&
        reply.contains("mimeType") && reply["mimeType"].is_string()) {
        nlohmann::json image = nlohmann::json::object();
        image["type"] = "image";
        image["data"] = reply["image"];
        image["mimeType"] = reply["mimeType"];
        content.push_back(image);
        reply.erase("image");
        text = AutomationJsonText(reply);
    } else if (!reply.is_discarded() && reply.is_object() && reply.contains("video") && reply["video"].is_string() &&
               reply.contains("mimeType") && reply["mimeType"].is_string()) {
        nlohmann::json res = nlohmann::json::object();
        res["uri"] = "xlights://clip.mp4";
        res["mimeType"] = reply["mimeType"];
        res["blob"] = reply["video"];
        nlohmann::json block = nlohmann::json::object();
        block["type"] = "resource";
        block["resource"] = res;
        content.push_back(block);
        reply.erase("video");
        text = AutomationJsonText(reply);
    }
    nlohmann::json t = nlohmann::json::object();
    t["type"] = "text";
    t["text"] = text;
    content.push_back(t);
    nlohmann::json result = nlohmann::json::object();
    result["content"] = content;
    result["isError"] = isError;
    return result;
}

AutomationHttpResponse HandleAutomationHttp(ISeqAutomationHost& host, const AutomationHttpRequest& request,
                                            const std::string& peerAddress, const AutomationServiceOptions& options) {
    const AutomationCaller caller = ClassifyAutomationCaller(peerAddress, [&request](const std::string& name) {
        return request.Header(name);
    });
    host.SetCaller(caller);

    std::string path = request.path;
    if (!path.empty() && path[0] == '/') path = path.substr(1);

    if (request.method == "OPTIONS") {
        // A CORS preflight only asks whether the browser may send the request,
        // which is then judged on its own. Never run it.
        AutomationHttpResponse r;
        r.status = 204;
        AddCors(r, CorsOrigin(host, caller, "OPTIONS", options));
        r.headers.emplace_back("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
        r.headers.emplace_back("Access-Control-Allow-Headers", "Content-Type");
        return r;
    }

    std::string cmd;
    AutomationHttpResponse r;
    try {
        if (path == "mcp") {
            r = HandleAutomationMcp(request.method, request.body, options, AutomationCoreMcpTools(host, options));
            cmd = "mcp";
        } else if (path == "xlDoAutomation") {
            if (request.method != "POST") {
                r = Message(405, "POST a JSON object with \"cmd\" here.");
            } else {
                nlohmann::json body = nlohmann::json::parse(request.body, nullptr, false);
                if (body.is_discarded() || !body.is_object()) {
                    r = Message(400, "Invalid JSON request. Backslashes in strings must be doubled or replaced by /.");
                } else if (!body.contains("cmd") || !body["cmd"].is_string()) {
                    r = Message(400, "Missing cmd.");
                } else {
                    cmd = body["cmd"].get<std::string>();
                    SeqAutomationResult res = RunCommand(host, cmd, body, options);
                    r = Json(res.code, res.body);
                }
            }
        } else if (path == "getVersion") {
            cmd = "getVersion";
            SeqAutomationResult res = RunCommand(host, cmd, nlohmann::json::object(), options);
            r = Json(res.code, res.body);
        } else {
            // Path style: /command?k=v, arguments as strings.
            cmd = path;
            nlohmann::json args = nlohmann::json::object();
            for (const auto& [k, v] : request.query) {
                args[k] = v;
            }
            SeqAutomationResult res = RunCommand(host, cmd, args, options);
            r = Json(res.code, res.body);
        }
    } catch (const std::exception& ex) {
        // Caller-supplied JSON of the wrong type; never let it escape the server.
        r = Message(400, std::string("Invalid request: ") + ex.what());
    }
    AddCors(r, CorsOrigin(host, caller, cmd, options));
    return r;
}
