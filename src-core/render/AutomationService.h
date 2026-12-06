#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// The automation API over HTTP for a host that has only the core commands
// (SeqAutomation.h), such as the iPad: POST /xlDoAutomation ({"cmd":...}),
// POST /mcp (MCP over JSON-RPC, stateless), GET /getVersion, and CORS
// preflights. Who sent each request decides whether its edits need the
// user's approval (AutomationCaller.h) and whether a web page may read the
// reply; edits go through edit sessions (SeqAutomationConsent.h).
//
// Call on the thread that owns the sequence (the main thread).

#include <functional>
#include <string>
#include <vector>

#include "AutomationCaller.h"
#include "AutomationHttp.h"

#include "nlohmann/json.hpp"

class ISeqAutomationHost;

struct AutomationServiceOptions {
    AutomationApproval approval = AutomationApproval::Auto;
    std::string appVersion;  // getVersion, MCP serverInfo
    std::string serverName = "xlights-automation";
};

// An MCP tools/call result for a command's reply. A reply carrying a PNG
// ("image" base64 + "mimeType") becomes an image block the model can look at,
// plus the rest of the reply as text.
nlohmann::json AutomationMcpToolResult(const std::string& replyText, bool isError);

// The MCP protocol version to answer initialize with: the client's own when
// this server speaks it, else the newest one it does.
std::string NegotiateMcpProtocolVersion(const std::string& requested);

// The tools an MCP server offers and how it runs them. The iPad offers the
// core commands (AutomationCoreMcpTools); the desktop adds its own tools in
// front of them and runs every call through its automation dispatcher.
struct AutomationMcpTool {
    std::string name;
    std::string description;
    nlohmann::json inputSchema;
};
struct AutomationMcpCallResult {
    std::string text;    // the command's JSON reply
    bool isError = false;
};
struct AutomationMcpTools {
    std::vector<AutomationMcpTool> tools;
    // Runs one of `tools`. May throw on badly typed arguments: that becomes a
    // tool error, not a protocol error.
    std::function<AutomationMcpCallResult(const std::string& name, const nlohmann::json& arguments)> run;
};
AutomationMcpTools AutomationCoreMcpTools(ISeqAutomationHost& host, const AutomationServiceOptions& options);

// MCP over the Streamable HTTP transport, stateless: one JSON-RPC request in,
// one reply out (JSON-RPC errors inside a 200, 202 for a notification, 405
// for anything but POST since there is no SSE stream).
// `header` looks a request header up by name, ignoring case ("" when absent).
// With it, requests carrying the 2026-07-28 per-request _meta (or that
// version in MCP-Protocol-Version) get that revision's reply shapes, header
// checks and 400/404 statuses; without it such requests fail the header check.
AutomationHttpResponse HandleAutomationMcp(const std::string& httpMethod, const std::string& body,
                                           const AutomationServiceOptions& options, const AutomationMcpTools& tools,
                                           const std::function<std::string(const std::string&)>& header = nullptr);

AutomationHttpResponse HandleAutomationHttp(ISeqAutomationHost& host, const AutomationHttpRequest& request,
                                            const std::string& peerAddress, const AutomationServiceOptions& options);
