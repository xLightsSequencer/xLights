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
              "Call an xLights automation command that has no tool of its own (use the tool when there is one). "
              "Commands and their params: "
              "listSequences; getSequenceInfo {filename}; changeShowFolder {folder, force}; importXLightsSequence {filename, mapfile, importmedia}; "
              "exportModel {model, filename, format}; exportModelWithRender {model, filename, format}; exportModelsCSV {filename}; "
              "packageSequence; getViews; makeMaster {view}; "
              "getMediaIssues; convertMedia; embedMedia {file, type}; extractMedia {file, dir, type}; getMedia {type}; "
              "getControllerIPs; getControllerPortMap {name or ip}; uploadController {ip}; uploadFPPConfig {ip, udp, models, displayMap}; "
              "uploadSequence {ip, media, format, seq}; "
              "playJukebox {button}; runScript {filename}; cleanupFileLocations; purgeRenderCache; packageLogFiles. "
              "The reply's msg says what is missing or wrong. Full reference, for people: documentation/xlDo Commands.txt in the xLights source.",
              "",
              Schema(R"({
                "type": "object",
                "properties": {
                    "cmd": { "type": "string", "description": "Automation command name, e.g. 'uploadController'." },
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
            { "openSequence", "Open a sequence file in xLights, closing the one that is open. Refused while the open one has unsaved changes "
              "unless force is true, which DISCARDS them: saveSequence first unless the user wants them gone. When that sequence is already "
              "the open one nothing is reloaded (alreadyOpen: true) unless reload is true. When you will run renderAll next anyway, as after "
              "changing the file, pass fseq false: reading the saved frames of a big show can take minutes, and the render replaces them.", "openSequence",
              Schema(R"({
                "type": "object",
                "properties": {
                    "seq": { "type": "string", "description": "Sequence filename or path to open." },
                    "force": { "type": "boolean", "description": "Discard the open sequence's unsaved changes instead of refusing." },
                    "reload": { "type": "boolean", "description": "Read the file from disk again even if it is the open sequence; with unsaved changes this needs force too, and loses them." },
                    "fseq": { "type": "boolean", "description": "false: do not read the saved frames (the FSEQ file). The lights are dark until renderAll (framesRead: false), exportModel and exportVideoPreview are refused until then, and a save keeps the FSEQ file as it is, unless Render on Save is on. Default true." },
                    "promptIssues": { "type": "boolean", "description": "Prompt for any issues found while opening." }
                },
                "required": ["seq"]
              })") },
            { "closeSequence", "Close the currently open sequence. Refused while it has unsaved changes unless force is true, which DISCARDS them: "
              "ask the user first.", "closeSequence",
              Schema(R"({
                "type": "object",
                "properties": {
                    "quiet": { "type": "boolean", "description": "Return success even if no sequence was open." },
                    "force": { "type": "boolean", "description": "Close even if there are unsaved changes, discarding them." }
                }
              })") },
            { "saveSequence", "Save the currently open sequence. With seq, an existing file of that name is replaced without asking, and a new "
              "name ends the edit session: request another before the next edit. The FSEQ file, the rendered show that players use, can take "
              "minutes to write for a big show: pass fseq false while you try things out, and save without it once the result is final.", "saveSequence",
              Schema(R"({
                "type": "object",
                "properties": {
                    "seq": { "type": "string", "description": "Filename to save as; omit to save using the sequence's current name." },
                    "fseq": { "type": "boolean", "description": "false: save only the sequence. It is not rendered and its FSEQ file is not written (fseqWritten: false); one from an earlier save stays and is out of date. Default true: as the settings say." }
                }
              })") },
            { "newSequence", "Create a new sequence and open it. It needs mediaFile, or durationSecs for one without music. Refused when a sequence "
              "is open unless force is true, which closes it and DISCARDS its unsaved changes. The new sequence has no file until "
              "saveSequence gives it a name (seq).", "newSequence",
              Schema(R"({
                "type": "object",
                "properties": {
                    "mediaFile": { "type": "string", "description": "Audio or video file, a full path or one in the show or media folders. The reply's media says which file was used." },
                    "durationSecs": { "type": "integer", "description": "Length in seconds; needed without a mediaFile." },
                    "frameMS": { "type": "integer", "description": "Frame time in ms, e.g. 25 or 50 (default 50)." },
                    "view": { "type": "string", "description": "View whose models go in the sequence: All Models (default), Empty, or one getViews lists." },
                    "force": { "type": "boolean", "description": "Close the open sequence, discarding its unsaved changes." }
                }
              })") },
            { "checkSequence", "Run the full Check Sequence on a sequence file and write its report as a web page for people; output is the path. "
              "For the open sequence use getSequenceIssues instead, which returns the problems as data. The open sequence is checked as it is "
              "and stays open; any other is opened, checked and closed, which closes the open one, so that is refused while it has unsaved "
              "changes unless force is true, which DISCARDS them.", "checkSequence",
              Schema(R"({
                "type": "object",
                "properties": {
                    "seq": { "type": "string", "description": "Sequence filename or path." },
                    "force": { "type": "boolean", "description": "Discard the open sequence's unsaved changes instead of refusing." }
                },
                "required": ["seq"]
              })") },
            { "batchRender", "Open, render and save the FSEQ of several sequences, one after the other; the reply comes when all are done, which can take "
              "many minutes. It closes the open sequence, so it is refused while that has unsaved changes unless force is true, which "
              "DISCARDS them. incomplete lists sequences saved with something missing: why (problem), and the models left out (skippedRows).", "batchRender",
              Schema(R"({
                "type": "object",
                "properties": {
                    "seqs": { "type": "array", "items": { "type": "string" }, "description": "Sequence filenames or paths." },
                    "highdef": { "type": "boolean", "description": "Render at full definition even when low-definition rendering is on." },
                    "force": { "type": "boolean", "description": "Discard the open sequence's unsaved changes instead of refusing." }
                },
                "required": ["seqs"]
              })") },
            { "exportVideoPreview", "Write an MP4 of the house preview, with sound, for the open sequence or part of it. Render first. To look at the show "
              "yourself use exportFrame or exportClip, which return pictures.", "exportVideoPreview",
              Schema(R"({
                "type": "object",
                "properties": {
                    "filename": { "type": "string", "description": "File to write; default the sequence's name with .mp4 in the show folder." },
                    "width": { "type": "integer", "description": "Video width in pixels; give height too. Default: the house preview's size." },
                    "height": { "type": "integer", "description": "Video height in pixels." },
                    "start": { "type": "integer", "description": "Start of the part to export, in ms (default 0)." },
                    "end": { "type": "integer", "description": "End of the part to export, in ms (default the end of the sequence)." },
                    "wholeLayout": { "type": "boolean", "description": "Ignore the House Preview's current zoom and pan, which stay as they are: in 2D show the whole preview area, in 3D fit all the models from the camera angle that Reset gives, light beams included and props on a moving DMX part at their rest position; 3D objects such as a house mesh are not fitted, and parts moved by a servo and water or flame jets can reach out of the picture (default false)." },
                    "range": { "type": "string", "enum": ["limited", "full"], "description": "YUV colour range: limited (TV range, plays the same in nearly every player; the default, as in the export dialog) or full." },
                    "look": { "type": "string", "enum": ["none", "subtle", "showcase", "vivid"], "description": "Showcase look: a glow around the lights and a colour grade, as a camera sees them (default none). The settings below each replace one of its values, or add to none. To judge a look, export a second or two with start and end first." },
                    "glowStrength": { "type": "number", "minimum": 0, "maximum": 3, "description": "0 is no glow; showcase is 0.9." },
                    "glowSize": { "type": "number", "minimum": 0.2, "maximum": 6, "description": "Radius of the glow in % of the video's height; showcase is 1.8." },
                    "glowThreshold": { "type": "number", "minimum": 0, "maximum": 0.9, "description": "How bright a light must be to glow; showcase is 0.2." },
                    "exposure": { "type": "number", "minimum": -1.5, "maximum": 1.5, "description": "In stops; 0 leaves the brightness alone." },
                    "saturation": { "type": "number", "minimum": 0, "maximum": 2, "description": "1 leaves the colours alone." },
                    "vibrance": { "type": "number", "minimum": 0, "maximum": 1, "description": "Extra saturation for the paler colours." },
                    "softHighlights": { "type": "boolean", "description": "Roll overexposed colours off instead of clipping them." },
                    "lightSize": { "type": "number", "minimum": 0.5, "maximum": 4, "description": "Size of the lights of models with the Square or Smooth pixel style, times their normal size (default 1)." },
                    "backgroundBrightness": { "type": "number", "minimum": 0, "maximum": 100, "description": "Brightness of the background image in %; only with the House Preview in 2D with an image (default the layout's own)." }
                }
              })") },
            { "renderAll", "Render the whole open sequence and wait until it is done. incomplete: true in the reply means models were left out "
              "(skippedRows) or the render was stopped: render again.", "renderAll",
              Schema(R"({
                "type": "object",
                "properties": {
                    "highdef": { "type": "boolean", "description": "Render at high definition." }
                }
              })") },
            { "getModels", "Get the names of the models and/or model groups in the layout. For sizes, positions, a group's members, submodels and buffer "
              "styles use getModelInfo; for a picture of them exportLayoutImage.", "getModels",
              Schema(R"({
                "type": "object",
                "properties": {
                    "models": { "type": "boolean", "description": "Include models (default true)." },
                    "groups": { "type": "boolean", "description": "Include model groups (default true)." }
                }
              })") },
            { "getControllers", "Get the list of configured controllers. uploadStatus (upToDate, needsUpload or unknown) says whether one needs uploading again.", "getControllers",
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
            { "addEffect", "Deprecated (kept for existing scripts; effect ids are positions that change as effects are added): use editEffects instead (several effects in one undo step). Add a new effect to a model. A Faces effect takes its face's stateOutline unless the settings give E_CHECKBOX_Faces_Outline or E_CHOICE_Faces_UseState.", "addEffect",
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
            { "lightsOn", "Turn output to lights on: the real lights of the display show what xLights plays. Only when the user asks.", "lightsOn",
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
