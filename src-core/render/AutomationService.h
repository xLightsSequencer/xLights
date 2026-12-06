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

#include <string>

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

AutomationHttpResponse HandleAutomationHttp(ISeqAutomationHost& host, const AutomationHttpRequest& request,
                                            const std::string& peerAddress, const AutomationServiceOptions& options);
