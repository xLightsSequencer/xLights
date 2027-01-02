/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// App-level automation commands both apps answer: where the show is, what is
// open, the controllers, and saving, rendering and turning output to the
// lights on or off (through the host, which does it the way its own UI does).
// They keep the names and reply fields of the desktop's original commands.

#include "SeqAutomationInternal.h"
#include "xLightsShowContext.h"
#include "../outputs/Controller.h"
#include "../outputs/OutputManager.h"
#include "../utils/ExternalHooks.h"
#include "../utils/FileUtils.h"

#include <filesystem>

namespace SeqAuto {

namespace {

SeqAutomationResult CmdGetShowFolder(ISeqAutomationHost& host, const nlohmann::json&) {
    nlohmann::json b = nlohmann::json::object();
    b["folder"] = host.Show().GetShowDirectory();
    return Ok(b);
}

SeqAutomationResult CmdGetOpenSequence(ISeqAutomationHost& host, const nlohmann::json&) {
    if (!host.HasOpenSequence()) {
        return Error(503, "Sequence not open.");
    }
    nlohmann::json b = nlohmann::json::object();
    b["seq"] = host.SequenceName();
    b["fullseq"] = host.SequenceFile();
    b["media"] = host.SequenceMedia();
    b["len"] = host.SequenceDurationMS();
    b["framems"] = FrameMS(host);
    return Ok(b);
}

SeqAutomationResult CmdGetControllers(ISeqAutomationHost& host, const nlohmann::json&) {
    nlohmann::json list = nlohmann::json::array();
    if (OutputManager* om = host.Show().GetOutputManager(); om != nullptr) {
        for (const Controller* c : om->GetControllers()) {
            nlohmann::json j = nlohmann::json::parse(c->GetJSONData(), nullptr, false);
            if (j.is_discarded()) continue;
            if (std::string status = host.ControllerUploadStatusToken(c->GetName()); !status.empty()) j["uploadStatus"] = status;
            list.push_back(std::move(j));
        }
    }
    nlohmann::json b = nlohmann::json::object();
    b["controllers"] = list;
    return Ok(b);
}

SeqAutomationResult CmdSaveSequence(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    std::string seq = StringOr(args, "seq", "", err);
    // Empty or null is the default, as for seq and for openSequence.
    const bool fseqUnset = args.contains("fseq") && (args["fseq"] == "" || args["fseq"] == "null");
    const bool writeFseq = fseqUnset || BoolOr(args, "fseq", true, err);
    if (!err.empty()) return BadArgs(err);
    if (seq == "null") seq.clear();
    if (!seq.empty()) {
        if (!CallerMayUseFiles(host) && !PathStaysInShow(seq)) {
            return Error(403, "Web pages and other computers can only save the sequence under a name inside the show folder.");
        }
        // A bare name lands in the show folder, as opening one finds it there.
        if (!std::filesystem::path(seq).is_absolute()) {
            seq = (std::filesystem::path(host.Show().GetShowDirectory()) / seq).string();
        }
    }
    std::string why;
    if (!host.SaveSequence(seq, writeFseq, why)) {
        return Error(503, why.empty() ? "Sequence not saved, see the log." : why);
    }
    nlohmann::json b = nlohmann::json::object();
    b["msg"] = why.empty() ? "Sequence Saved." : "Sequence Saved. " + why;
    if (!writeFseq) b["fseqWritten"] = false;
    b["fullseq"] = host.SequenceFile();
    return Ok(b);
}

SeqAutomationResult CmdRenderAll(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    const bool highdef = BoolOr(args, "highdef", false, err);
    if (!err.empty()) return BadArgs(err);
    bool finished = false;
    std::string why;
    if (!host.RenderAll(highdef, finished, why)) {
        return Error(503, why.empty() ? "The sequence was not rendered." : why);
    }
    nlohmann::json b = nlohmann::json::object();
    b["finished"] = finished;
    if (!finished) {
        b["msg"] = "Rendering started; poll getRenderStatus until it reports the render is done.";
    } else if (AddRenderCompleteness(host, b)) {
        b["msg"] = "The render is incomplete: some models may be dark or out of date (skippedRows, when known). Render again.";
    } else {
        b["msg"] = "Rendered.";
    }
    return Ok(b);
}

SeqAutomationResult Lights(ISeqAutomationHost& host, bool on) {
    std::string why;
    if (!host.SetOutputToLights(on, why)) {
        return Error(503, why.empty() ? std::string("Output to the lights could not be turned ") + (on ? "on." : "off.") : why);
    }
    nlohmann::json b = nlohmann::json::object();
    b["msg"] = on ? "Lights on." : "Lights off.";
    return Ok(b);
}

SeqAutomationResult CmdLightsOn(ISeqAutomationHost& host, const nlohmann::json&) { return Lights(host, true); }
SeqAutomationResult CmdLightsOff(ISeqAutomationHost& host, const nlohmann::json&) { return Lights(host, false); }

} // namespace

void RegisterAppCommands(std::vector<SeqAutomationCommand>& out) {
    const nlohmann::json none = nlohmann::json::parse(R"({"type":"object","properties":{}})");
    out.push_back({ "getShowFolder", "Get the current show folder.", none, &CmdGetShowFolder, false, false, false });
    out.push_back({ "getOpenSequence", "Get the open sequence: name (seq), full path (fullseq), audio (media), length in ms (len) and frame time in ms (framems).",
                    none, &CmdGetOpenSequence, false, false, false });
    out.push_back({ "getControllers", "Get the configured controllers (name, type, addresses, protocol and more). uploadStatus, when reported, is upToDate, needsUpload (the configuration changed since the last upload from this computer) or unknown (no upload recorded).", none, &CmdGetControllers, false, false, false });

    // These act for the user, so web pages and other computers need an
    // approved session, as for an edit; scripts and programs on this
    // computer don't, as before.
    SeqAutomationCommand save{ "saveSequence",
                               "Save the open sequence, the way the app's own Save does. Pass seq to save under a new name (a bare "
                               "name lands in the show folder); an existing file of that name is replaced without asking. "
                               "A new name ends the edit session: request another before the next edit. "
                               "The FSEQ file, the rendered show that players use, can take minutes to write for a big show: "
                               "pass fseq false while you try things out, and save without it once the result is final.",
                               nlohmann::json::parse(R"({"type":"object","properties":{
                        "seq":{"type":"string","description":"Save under this file name or path instead (Save As)."},
                        "fseq":{"type":"boolean","description":"false: save only the sequence. It is not rendered and its FSEQ file is not written (fseqWritten: false); one from an earlier save stays and is out of date. Default true: as the app's settings say."}}})"),
                               &CmdSaveSequence, true, false, true };
    save.trustLocal = true;
    out.push_back(std::move(save));
    SeqAutomationCommand render{ "renderAll",
                                 "Render the whole open sequence. Where the app renders in the background, the reply says so "
                                 "(finished: false): poll getRenderStatus until it reports done. incomplete: true means the render was stopped or "
                                 "had to leave models out (skippedRows); render again.",
                                 nlohmann::json::parse(R"({"type":"object","properties":{
                        "highdef":{"type":"boolean","description":"Render at full definition even when low-definition rendering is on (desktop)."}}})"),
                                 &CmdRenderAll, true, false, true };
    render.trustLocal = true;
    out.push_back(std::move(render));
    SeqAutomationCommand on{ "lightsOn", "Turn output to the lights on: the real lights of the display show what xLights plays. Only when the user asks.", none, &CmdLightsOn, true, false, false };
    on.trustLocal = true;
    out.push_back(std::move(on));
    SeqAutomationCommand off{ "lightsOff", "Turn output to the lights off.", none, &CmdLightsOff, true, false, false };
    off.trustLocal = true;
    out.push_back(std::move(off));
}

} // namespace SeqAuto

bool CheckNewSequenceArgs(const std::string& mediaFile, int durationMS, std::string& why) {
    if (mediaFile.empty() && durationMS <= 0) {
        why = "mediaFile, or a durationSecs of more than 0, is needed.";
        return false;
    }
    return true;
}

bool ResolveNewSequenceMedia(const std::string& showDir, std::string& mediaFile, std::string& why) {
    if (mediaFile.empty()) {
        return true;
    }
    ObtainAccessToURL(mediaFile);
    // The file may have been put there since something last looked for it.
    FileUtils::ClearNonExistentFiles();
    const std::string found = FileUtils::FixFile(showDir, mediaFile);
    std::error_code ec;
    if (!FileExists(found) || std::filesystem::is_directory(found, ec)) {
        why = "the media file '" + mediaFile + "' was not found.";
        return false;
    }
    mediaFile = found;
    return true;
}
