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

#include "AutomationGuide.h"
#include "SeqAutomation.h"
#include "SeqAutomationConsent.h"

#include <algorithm>
#include <cstdint>
#include <map>

#include "nlohmann/json.hpp"

namespace {

constexpr const char* kMcpProtocolVersion = "2025-11-25";
constexpr const char* kMcpModernVersion = "2026-07-28";
constexpr const char* kMetaVersionKey = "io.modelcontextprotocol/protocolVersion";
constexpr const char* kMetaCapsKey = "io.modelcontextprotocol/clientCapabilities";
constexpr const char* kMetaServerInfoKey = "io.modelcontextprotocol/serverInfo";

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

nlohmann::json RpcErrorData(const nlohmann::json& id, int code, const std::string& message, const nlohmann::json& data) {
    nlohmann::json r = RpcError(id, code, message);
    r["error"]["data"] = data;
    return r;
}

// Bad arguments are a tool error the model can read and fix, not a protocol
// error (MCP 2025-11-25).
AutomationMcpCallResult CallMcpTool(const AutomationMcpTools& tools, const std::string& name, const nlohmann::json& params) {
    const nlohmann::json args = params.contains("arguments") && params["arguments"].is_object() ? params["arguments"]
                                                                                               : nlohmann::json::object();
    try {
        return tools.run(name, args);
    } catch (const std::exception& ex) {
        nlohmann::json b = nlohmann::json::object();
        b["res"] = 400;
        b["msg"] = std::string("Invalid arguments: ") + ex.what();
        return { AutomationJsonText(b), true };
    }
}

bool HasMcpTool(const AutomationMcpTools& tools, const std::string& name) {
    return std::any_of(tools.tools.begin(), tools.tools.end(), [&name](const AutomationMcpTool& t) { return t.name == name; });
}

AutomationGuide::HasTool HasToolIn(const AutomationMcpTools& tools) {
    return [&tools](const std::string& name) { return HasMcpTool(tools, name); };
}

nlohmann::json McpCapabilities() {
    nlohmann::json caps = nlohmann::json::object();
    caps["tools"] = nlohmann::json::object();
    caps["prompts"] = nlohmann::json::object();
    return caps;
}

nlohmann::json McpPromptList() {
    nlohmann::json list = nlohmann::json::array();
    for (const auto& p : AutomationGuide::Prompts()) {
        nlohmann::json args = nlohmann::json::array();
        for (const auto& a : p.arguments) {
            nlohmann::json aj = nlohmann::json::object();
            aj["name"] = a.name;
            aj["description"] = a.description;
            aj["required"] = false;
            args.push_back(aj);
        }
        nlohmann::json pj = nlohmann::json::object();
        pj["name"] = p.name;
        pj["title"] = p.title;
        pj["description"] = p.description;
        pj["arguments"] = args;
        list.push_back(pj);
    }
    nlohmann::json result = nlohmann::json::object();
    result["prompts"] = list;
    return result;
}

// The prompts/get result, or null with `why` when the params are wrong.
nlohmann::json McpPrompt(const nlohmann::json& params, const AutomationMcpTools& tools, std::string& why) {
    if (!params.contains("name") || !params["name"].is_string()) {
        why = "Missing prompt name.";
        return nullptr;
    }
    const std::string name = params["name"].get<std::string>();
    const AutomationGuide::Prompt* prompt = AutomationGuide::FindPrompt(name);
    if (prompt == nullptr) {
        why = "Unknown prompt: '" + name + "'.";
        return nullptr;
    }
    std::map<std::string, std::string> args;
    if (params.contains("arguments") && !params["arguments"].is_null()) {
        if (!params["arguments"].is_object()) {
            why = "Prompt arguments must be an object.";
            return nullptr;
        }
        for (const auto& [k, v] : params["arguments"].items()) {
            if (!v.is_string()) {
                why = "Prompt argument '" + k + "' must be a string.";
                return nullptr;
            }
            args[k] = v.get<std::string>();
        }
    }
    nlohmann::json content = nlohmann::json::object();
    content["type"] = "text";
    content["text"] = AutomationGuide::PromptText(*prompt, args, HasToolIn(tools));
    nlohmann::json message = nlohmann::json::object();
    message["role"] = "user";
    message["content"] = content;
    nlohmann::json result = nlohmann::json::object();
    result["description"] = prompt->description;
    result["messages"] = nlohmann::json::array({ message });
    return result;
}

// Mcp-Name may carry "=?base64?<utf-8 bytes>?=" when the name isn't plain
// ASCII header text. False when it isn't well-formed base64.
bool DecodeMcpNameHeader(const std::string& v, std::string& out) {
    static const std::string kPre = "=?base64?";
    static const std::string kPost = "?=";
    out = v;
    if (v.size() < kPre.size() + kPost.size() || v.compare(0, kPre.size(), kPre) != 0 ||
        v.compare(v.size() - kPost.size(), kPost.size(), kPost) != 0) {
        return true;
    }
    const std::string enc = v.substr(kPre.size(), v.size() - kPre.size() - kPost.size());
    out.clear();
    uint32_t acc = 0;
    int bits = 0;
    size_t i = 0;
    for (; i < enc.size() && enc[i] != '='; ++i) {
        const char c = enc[i];
        int d;
        if (c >= 'A' && c <= 'Z') d = c - 'A';
        else if (c >= 'a' && c <= 'z') d = c - 'a' + 26;
        else if (c >= '0' && c <= '9') d = c - '0' + 52;
        else if (c == '+') d = 62;
        else if (c == '/') d = 63;
        else return false;
        acc = (acc << 6) | static_cast<uint32_t>(d);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<char>((acc >> bits) & 0xFF));
        }
    }
    for (; i < enc.size(); ++i) {
        if (enc[i] != '=') return false;
    }
    return true;
}

nlohmann::json McpServerInfo(const AutomationServiceOptions& options) {
    nlohmann::json info = nlohmann::json::object();
    info["name"] = options.serverName;
    info["version"] = options.appVersion;
    return info;
}

// Every 2026-07-28 result: resultType, and the server's identity in _meta.
nlohmann::json ModernResult(nlohmann::json result, const AutomationServiceOptions& options) {
    result["resultType"] = "complete";
    if (!result.contains("_meta") || !result["_meta"].is_object()) result["_meta"] = nlohmann::json::object();
    result["_meta"][kMetaServerInfoKey] = McpServerInfo(options);
    return result;
}

std::vector<std::string> McpSupportedVersions() {
    return { kMcpModernVersion, kMcpProtocolVersion, "2025-06-18", "2025-03-26" };
}

// MCP 2026-07-28 (stateless, per-request _meta, header mirroring). Error
// statuses follow the Streamable HTTP "Server Validation" rules.
AutomationHttpResponse HandleModernMcp(const nlohmann::json& id, const std::string& method, const nlohmann::json& params,
                                       const AutomationServiceOptions& options, const AutomationMcpTools& tools,
                                       const std::function<std::string(const std::string&)>& header) {
    auto hdr = [&header](const char* name) { return header ? header(name) : std::string(); };
    const nlohmann::json meta = params.contains("_meta") && params["_meta"].is_object() ? params["_meta"] : nlohmann::json::object();
    if (!meta.contains(kMetaVersionKey) || !meta[kMetaVersionKey].is_string() ||
        !meta.contains(kMetaCapsKey) || !meta[kMetaCapsKey].is_object()) {
        return Json(400, RpcError(id, -32602, std::string("Invalid params: _meta must carry '") + kMetaVersionKey + "' and '" + kMetaCapsKey + "'."));
    }
    const std::string requested = meta[kMetaVersionKey].get<std::string>();

    auto mismatch = [&id](const std::string& why) { return Json(400, RpcError(id, -32020, "Header mismatch: " + why)); };
    const std::string hv = hdr("MCP-Protocol-Version");
    if (hv.empty()) return mismatch("MCP-Protocol-Version header is missing");
    if (hv != requested) return mismatch("MCP-Protocol-Version header value '" + hv + "' does not match _meta value '" + requested + "'");

    if (requested != kMcpModernVersion) {
        nlohmann::json data = nlohmann::json::object();
        data["supported"] = McpSupportedVersions();
        data["requested"] = requested;
        return Json(400, RpcErrorData(id, -32022, "Unsupported protocol version", data));
    }

    const std::string hm = hdr("Mcp-Method");
    if (hm.empty()) return mismatch("Mcp-Method header is missing");
    if (hm != method) return mismatch("Mcp-Method header value '" + hm + "' does not match body value '" + method + "'");

    std::string itemName; // the tool or prompt
    if (method == "tools/call" || method == "prompts/get") {
        if (!params.contains("name") || !params["name"].is_string()) {
            return Json(400, RpcError(id, -32602, method == "tools/call" ? "Missing tool name." : "Missing prompt name."));
        }
        itemName = params["name"].get<std::string>();
        const std::string hn = hdr("Mcp-Name");
        if (hn.empty()) return mismatch("Mcp-Name header is missing");
        std::string decoded;
        if (!DecodeMcpNameHeader(hn, decoded) || decoded != itemName) {
            return mismatch("Mcp-Name header value '" + hn + "' does not match body value '" + itemName + "'");
        }
    }

    if (method == "server/discover") {
        nlohmann::json result = nlohmann::json::object();
        result["supportedVersions"] = McpSupportedVersions();
        result["capabilities"] = McpCapabilities();
        result["instructions"] = AutomationGuide::Instructions(HasToolIn(tools));
        result["ttlMs"] = 60000;
        result["cacheScope"] = "public";
        return Json(200, RpcResult(id, ModernResult(result, options)));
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
        result["ttlMs"] = 60000;
        result["cacheScope"] = "public";
        return Json(200, RpcResult(id, ModernResult(result, options)));
    }
    if (method == "prompts/list") {
        nlohmann::json result = McpPromptList();
        result["ttlMs"] = 60000;
        result["cacheScope"] = "public";
        return Json(200, RpcResult(id, ModernResult(result, options)));
    }
    if (method == "prompts/get") {
        std::string why;
        const nlohmann::json result = McpPrompt(params, tools, why);
        return Json(200, result.is_null() ? RpcError(id, -32602, why) : RpcResult(id, ModernResult(result, options)));
    }
    if (method == "tools/call") {
        if (!HasMcpTool(tools, itemName) || !tools.run) {
            return Json(200, RpcError(id, -32602, "Unknown tool: '" + itemName + "'."));
        }
        AutomationMcpCallResult r = CallMcpTool(tools, itemName, params);
        return Json(200, RpcResult(id, ModernResult(AutomationMcpToolResult(r.text, r.isError), options)));
    }
    // initialize, ping and the rest don't exist in this revision.
    return Json(404, RpcError(id, -32601, "Method not found: '" + method + "'."));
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
                                           const AutomationServiceOptions& options, const AutomationMcpTools& tools,
                                           const std::function<std::string(const std::string&)>& header) {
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

    // A request is 2026-07-28 when it carries the per-request protocol version
    // in _meta (or names that version in its header); initialize, ping and
    // requests with no such marker keep the older stateless behavior.
    {
        const bool metaVersion = params.contains("_meta") && params["_meta"].is_object() && params["_meta"].contains(kMetaVersionKey);
        if (metaVersion || (header && header("MCP-Protocol-Version") == kMcpModernVersion)) {
            return HandleModernMcp(id, method, params, options, tools, header);
        }
    }

    if (method == "initialize") {
        nlohmann::json info = nlohmann::json::object();
        info["name"] = options.serverName;
        info["version"] = options.appVersion;
        nlohmann::json result = nlohmann::json::object();
        const nlohmann::json requested = params.contains("protocolVersion") ? params["protocolVersion"] : nlohmann::json();
        result["protocolVersion"] = NegotiateMcpProtocolVersion(requested.is_string() ? requested.get<std::string>() : std::string());
        result["capabilities"] = McpCapabilities();
        result["serverInfo"] = info;
        result["instructions"] = AutomationGuide::Instructions(HasToolIn(tools));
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
        if (!HasMcpTool(tools, name) || !tools.run) {
            return Json(200, RpcError(id, -32602, "Unknown tool: '" + name + "'."));
        }
        AutomationMcpCallResult r = CallMcpTool(tools, name, params);
        return Json(200, RpcResult(id, AutomationMcpToolResult(r.text, r.isError)));
    }
    if (method == "prompts/list") {
        return Json(200, RpcResult(id, McpPromptList()));
    }
    if (method == "prompts/get") {
        std::string why;
        const nlohmann::json result = McpPrompt(params, tools, why);
        return Json(200, result.is_null() ? RpcError(id, -32602, why) : RpcResult(id, result));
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
        r.headers.emplace_back("Access-Control-Allow-Headers", "Content-Type, MCP-Protocol-Version, Mcp-Method, Mcp-Name");
        return r;
    }

    std::string cmd;
    AutomationHttpResponse r;
    try {
        if (path == "mcp") {
            r = HandleAutomationMcp(request.method, request.body, options, AutomationCoreMcpTools(host, options),
                                    [&request](const std::string& n) { return request.Header(n); });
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
