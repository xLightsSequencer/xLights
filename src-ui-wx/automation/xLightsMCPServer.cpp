/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Exposes the same command dispatcher behind the xLights REST Automation API
// (see documentation/xlDo Commands.txt) as a Model Context Protocol server, on
// the same xFade automation port, at POST /mcp. This is the stateless flavor of
// MCP's "Streamable HTTP" transport: one JSON-RPC request in, one JSON-RPC
// response out, no Mcp-Session-Id and no server-initiated SSE stream, which is
// all HttpServer (dependencies/wxHTTPServer) can do without a much larger
// rework to support a held-open connection.

#include "../xLightsMain.h"
#include "xLightsVersion.h"

#include "nlohmann/json.hpp"

#include "AutomationJson.h"
#include "render/AutomationService.h"
#include "render/SeqAutomation.h"
#include "../../dependencies/wxHTTPServer/wxhttpserver.h"
#include "AutomationRequestCaller.h"

#include <log.h>
#include <map>
#include <string>
#include <vector>

namespace {

    struct MCPToolDef {
        std::string name;
        std::string description;
        std::string automationCmd; // empty => generic passthrough (xlights_command)
        nlohmann::json inputSchema;
    };

    nlohmann::json Schema(const char* json) {
        return nlohmann::json::parse(json);
    }

    const std::vector<MCPToolDef>& GetMCPTools() {
        static const std::vector<MCPToolDef> tools = {
            { "xlights_command",
              "Call any xLights automation command by name. Use this for anything not covered by a "
              "dedicated tool -- the full command list and their parameters are documented in "
              "xLights' 'documentation/xlDo Commands.txt'.",
              "",
              Schema(R"({
                "type": "object",
                "properties": {
                    "cmd": { "type": "string", "description": "Automation command name, e.g. 'renderAll', 'uploadController', 'batchRender'." },
                    "params": { "type": "object", "description": "Command-specific parameters as key/value pairs. An array value is flattened to name_0, name_1, ... automatically, matching the xlDoAutomation JSON protocol." }
                },
                "required": ["cmd"]
              })") },
            { "getVersion", "Get the running xLights version.", "getVersion",
              Schema(R"({"type":"object","properties":{}})") },
            { "getShowFolder", "Get the current xLights show folder.", "getShowFolder",
              Schema(R"({"type":"object","properties":{}})") },
            { "getOpenSequence", "Get details of the currently open sequence, if any.", "getOpenSequence",
              Schema(R"({"type":"object","properties":{}})") },
            { "openSequence", "Open a sequence file in xLights.", "openSequence",
              Schema(R"({
                "type": "object",
                "properties": {
                    "seq": { "type": "string", "description": "Sequence filename or path to open." },
                    "force": { "type": "boolean", "description": "Force opening even if a sequence is already open." },
                    "promptIssues": { "type": "boolean", "description": "Prompt for any issues found while opening." }
                },
                "required": ["seq"]
              })") },
            { "closeSequence", "Close the currently open sequence.", "closeSequence",
              Schema(R"({
                "type": "object",
                "properties": {
                    "quiet": { "type": "boolean", "description": "Return success even if no sequence was open." },
                    "force": { "type": "boolean", "description": "Close even if there are unsaved changes." }
                }
              })") },
            { "saveSequence", "Save the currently open sequence.", "saveSequence",
              Schema(R"({
                "type": "object",
                "properties": {
                    "seq": { "type": "string", "description": "Filename to save as; omit to save using the sequence's current name." }
                }
              })") },
            { "renderAll", "Render the currently open sequence.", "renderAll",
              Schema(R"({
                "type": "object",
                "properties": {
                    "highdef": { "type": "boolean", "description": "Render at high definition." }
                }
              })") },
            { "getModels", "Get the list of models and/or model groups defined in the layout.", "getModels",
              Schema(R"({
                "type": "object",
                "properties": {
                    "models": { "type": "boolean", "description": "Include models (default true)." },
                    "groups": { "type": "boolean", "description": "Include model groups (default true)." }
                }
              })") },
            { "getControllers", "Get the list of configured controllers.", "getControllers",
              Schema(R"({"type":"object","properties":{}})") },
            { "getEffectSettings", "Deprecated (kept for existing scripts; effect ids are positions that change as effects are added): use getEffect / findEffects instead. Get the settings, palette, and timing of one effect on a model.", "getEffectSettings",
              Schema(R"({
                "type": "object",
                "properties": {
                    "model": { "type": "string", "description": "Model name." },
                    "layer": { "type": "string", "description": "Effect layer index, as a string." },
                    "id": { "type": "string", "description": "Effect id within the layer, as a string." }
                },
                "required": ["model", "layer", "id"]
              })") },
            { "setEffectSettings", "Deprecated (kept for existing scripts; effect ids are positions that change as effects are added): use editEffects instead. Set the settings, palette, and/or timing of one effect on a model.", "setEffectSettings",
              Schema(R"({
                "type": "object",
                "properties": {
                    "model": { "type": "string", "description": "Model name." },
                    "layer": { "type": "string", "description": "Effect layer index, as a string." },
                    "id": { "type": "string", "description": "Effect id within the layer, as a string." },
                    "name": { "type": "string", "description": "Effect type name, if changing it." },
                    "settings": { "type": "object", "description": "Effect settings map, e.g. {\"E_TEXTCTRL_Eff_On_Start\":\"10\"}." },
                    "palette": { "type": "object", "description": "Color palette settings map, e.g. {\"C_BUTTON_Palette1\":\"#0000FF\"}." },
                    "startTime": { "type": "string", "description": "Start time in ms, as a string." },
                    "endTime": { "type": "string", "description": "End time in ms, as a string." }
                },
                "required": ["model", "layer", "id"]
              })") },
            { "addEffect", "Deprecated (kept for existing scripts; effect ids are positions that change as effects are added): use editEffects instead (several effects in one undo step). Add a new effect to a model.", "addEffect",
              Schema(R"({
                "type": "object",
                "properties": {
                    "target": { "type": "string", "description": "Model to add the effect to." },
                    "effect": { "type": "string", "description": "Effect type name, e.g. 'On', 'Bars', 'Butterfly'." },
                    "settings": { "type": "object", "description": "Effect settings map." },
                    "palette": { "type": "object", "description": "Color palette settings map." },
                    "layer": { "type": "string", "description": "Effect layer to add to (default 0)." },
                    "startTime": { "type": "string", "description": "Start time in ms." },
                    "endTime": { "type": "string", "description": "End time in ms." }
                },
                "required": ["target", "effect", "startTime", "endTime"]
              })") },
            { "deleteEffect", "Deprecated (kept for existing scripts; effect ids are positions that change as effects are added): use editEffects instead. Delete one effect from a model.", "deleteEffect",
              Schema(R"({
                "type": "object",
                "properties": {
                    "model": { "type": "string", "description": "Model name." },
                    "layer": { "type": "string", "description": "Effect layer index, as a string." },
                    "id": { "type": "string", "description": "Effect id within the layer, as a string." }
                },
                "required": ["model", "layer", "id"]
              })") },
            { "resetHousePreview", "Reset the House Preview's zoom and pan (and its camera angle in 3D), like Reset in its right-click menu. To export a video that ignores the current zoom and pan, without changing the user's view, use exportVideoPreview with wholeLayout instead.", "resetHousePreview",
              Schema(R"({"type":"object","properties":{}})") },
            { "resetModelPreview", "Reset the Model Preview's zoom and pan (and its camera angle in 3D), like Reset in its right-click menu.", "resetModelPreview",
              Schema(R"({"type":"object","properties":{}})") },
            { "exportVideoPreview", "Export the House Preview of the open sequence, with its audio, to a video file. Answers when the export has finished, which can take minutes for a whole song. Render the sequence first.", "exportVideoPreview",
              Schema(R"({
                "type": "object",
                "properties": {
                    "filename": { "type": "string", "description": "Full path of the .mp4 file to write; omit for the sequence's name in the show folder." },
                    "width": { "type": "integer", "minimum": 16, "maximum": 7680, "description": "Video width in pixels. Give both width and height, or neither for the House Preview's current size." },
                    "height": { "type": "integer", "minimum": 16, "maximum": 4320, "description": "Video height in pixels." },
                    "start": { "type": "integer", "description": "Start time in ms (default: the start of the sequence)." },
                    "end": { "type": "integer", "description": "End time in ms (default: the end of the sequence)." },
                    "wholeLayout": { "type": "boolean", "description": "Ignore the House Preview's current zoom and pan, which stay as they are: in 2D show the whole preview area, in 3D fit all the models from the camera angle that Reset gives, light beams included and props on a moving DMX part at their rest position; 3D objects such as a house mesh are not fitted, and parts moved by a servo and water or flame jets can reach out of the picture (default false)." }
                }
              })") },
            { "lightsOn", "Turn output to lights on.", "lightsOn",
              Schema(R"({"type":"object","properties":{}})") },
            { "lightsOff", "Turn output to lights off.", "lightsOff",
              Schema(R"({"type":"object","properties":{}})") },
        };
        return tools;
    }

    const MCPToolDef* FindMCPToolDef(const std::string& name) {
        for (const auto& t : GetMCPTools()) {
            if (t.name == name) return &t;
        }
        return nullptr;
    }
}

bool xLightsFrame::ProcessMCPRequest(HttpConnection& connection, HttpRequest& request) {
    std::map<std::string, std::string> callerParams;
    MarkAutomationCaller(callerParams, AutomationCallerOf(connection, request));

    // The desktop tools first, then the core sequence-editing commands; every
    // call runs through the same dispatcher as the REST API, which applies
    // approval, busy checks and the old-style commands.
    AutomationMcpTools tools;
    for (const auto& t : GetMCPTools()) {
        tools.tools.push_back({ t.name, t.description, t.inputSchema });
    }
    for (const auto& c : SeqAutomationCommands()) {
        if (FindMCPToolDef(c.name) == nullptr) {
            tools.tools.push_back({ c.name, c.description, c.inputSchema });
        }
    }
    tools.run = [this, &callerParams](const std::string& toolName, const nlohmann::json& args) {
        std::vector<std::string> autoPaths;
        std::map<std::string, std::string> autoParams;
        if (toolName == "xlights_command") {
            if (!args.contains("cmd") || !args["cmd"].is_string()) {
                return AutomationMcpCallResult{ "{\"res\":400,\"msg\":\"Missing required 'cmd' argument.\"}", true };
            }
            autoPaths.push_back(args["cmd"].get<std::string>());
            if (args.contains("params") && args["params"].is_object()) {
                FlattenAutomationParams(args["params"], autoParams);
                autoParams["_JSON"] = args["params"].dump();
            }
        } else {
            const MCPToolDef* tool = FindMCPToolDef(toolName);
            autoPaths.push_back(tool != nullptr ? tool->automationCmd : toolName);
            FlattenAutomationParams(args, autoParams);
            autoParams["_JSON"] = args.dump();
        }
        autoParams["_METHOD"] = "POST";
        for (const auto& [k, v] : callerParams) {
            autoParams[k] = v;
        }
        std::string msgOut, jsonKeyOut;
        int codeOut = 200;
        bool isJsonOut = false;
        bool answered = false;
        bool processed = ProcessAutomation(autoPaths, autoParams, [&](const std::string& msg, const std::string& jsonKey, int responseCode, bool isJson) {
            answered = true;
            msgOut = msg;
            jsonKeyOut = jsonKey;
            codeOut = responseCode;
            isJsonOut = isJson;
            return true;
        });
        if (processed && !answered) {
            codeOut = 500;
        }
        std::string text = !processed ? BuildAutomationResponseJson(404, "msg", "Unknown command: '" + autoPaths[0] + "'.", false)
                           : !answered ? BuildAutomationResponseJson(500, "msg", "'" + autoPaths[0] + "' finished without a reply.", false)
                                       : BuildAutomationResponseJson(codeOut, jsonKeyOut, msgOut, isJsonOut);
        return AutomationMcpCallResult{ text, !processed || codeOut >= 400 };
    };

    AutomationServiceOptions options;
    options.appVersion = GetDisplayVersionString();
    AutomationHttpResponse r = HandleAutomationMcp(request.Method().ToStdString(), std::string(request.Data().utf8_str()), options, tools,
                                                    [&request](const std::string& n) { return AutomationRequestHeader(request, n); });

    HttpResponse resp(connection, request, static_cast<HttpStatus::HttpStatusCode>(r.status));
    const std::string cors = AutomationCorsOrigin(callerParams, "mcp");
    if (!cors.empty()) {
        resp.AddHeader("access-control-allow-origin", cors);
        resp.AddHeader("vary", "Origin");
    }
    for (const auto& [k, v] : r.headers) {
        resp.AddHeader(k, v);
    }
    resp.MakeFromText(wxString::FromUTF8(r.body), r.contentType);
    if (_automationServer != nullptr && _automationServer->IsConnectionValid(&connection)) {
        connection.SendResponse(resp);
        return true;
    }
    spdlog::warn("MCP did not send result because connection lost.");
    return false;
}
