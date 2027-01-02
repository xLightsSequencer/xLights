/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "effects/FacesEffect.h"
#include "../xLightsMain.h"
#include <wx/modalhook.h>
#include "xLightsVersion.h"

#include "nlohmann/json.hpp"

#include "render/SequenceEditCapture.h"
#include "render/CommandExecutor.h"
#include "render/SeqAutomation.h"
#include "render/SeqAutomationInternal.h"
#include "render/ExportTimeRange.h"
#include "../app-shell/Collaboration.h"
#include "AutomationConsent.h"
#include "render/SequenceMediaCommands.h"
#include "render/FSEQFile.h"
#include "render/FSEQFileIO.h"
#include "render/SeqMediaMigration.h"
#include "media/MediaCompatibility.h"
#include "outputs/Controller.h"
#include "outputs/ControllerEthernet.h"
#include "collab/CollabLayout.h"
#include "layout/HousePreviewExportOptionsDialog.h"
#include "layout/LayoutPanel.h"
#include "layout/ViewsModelsPanel.h"
#include "controllers/ControllerCaps.h"
#include "controllers/FPP.h"
#include "controllers/Falcon.h"
#include "utils/CurlManager.h"
#include "utils/XsqFileScanner.h"
#include "utils/ip_utils.h"
#include "utils/string_utils.h"
#include "UtilFunctions.h"
#include "utils/ExternalHooks.h"
#include "shared/utils/wxUtilities.h"
#include "../xLightsApp.h"
#include "media/JukeboxPanel.h"
#include "outputs/E131Output.h"
#include "../../dependencies/wxHTTPServer/wxhttpserver.h"
#include "../sequencer/MainSequencer.h"
#include "../sequencer/RenderCommandEvent.h"
#include "../layout/ModelPreview.h"
#include "AutomationJson.h"
#include "AutomationRequestCaller.h"
#include <wx/uri.h>

#include "LuaRunner.h"
#include "PythonRunner.h"
#include "setup/DiscoveryAuthDialog.h"

#include <log.h>

#include <cmath>

std::string xLightsFrame::FindSequence(const std::string& seq)
{
    if (FileExists(seq)) {
        std::error_code ec;
        auto abs = std::filesystem::absolute(seq, ec);
        return (!ec && !abs.empty()) ? abs.string() : seq;
    }

    if (FileExists(CurrentDir + wxFileName::GetPathSeparator() + seq))
        return CurrentDir + wxFileName::GetPathSeparator() + seq;

    return "";
}
namespace {
// Requests are serviced by the event loop of whatever modal dialog is open,
// and a dialog may hold raw pointers into the document (a timing track
// being edited, an effect). Counts the open modal dialogs, wxMessageBox included.
class OpenModalDialogs : public wxModalDialogHook {
public:
    OpenModalDialogs() { Register(); }
    ~OpenModalDialogs() override { Unregister(); }
    int Depth() const { return _depth; }

protected:
    int Enter(wxDialog*) override {
        ++_depth;
        return wxID_NONE;
    }
    void Exit(wxDialog*) override {
        if (_depth > 0) {
            --_depth;
        }
    }

private:
    int _depth = 0;
};

OpenModalDialogs& ModalDialogs() {
    static OpenModalDialogs hook;
    return hook;
}

// Serves the core sequence-editing automation commands (SeqAutomation.h)
// from the desktop frame.
class FrameSeqAutomationHost : public ISeqAutomationHost {
public:
    // requireConsent: edits need an approved session (the request came over
    // the network, not from a script the user runs inside xLights, and the
    // approval preference isn't Off).
    explicit FrameSeqAutomationHost(xLightsFrame& f, AutomationCaller caller = {}, bool requireConsent = false) :
        _f(f), _requireConsent(requireConsent) {
        SetCaller(std::move(caller));
    }
    xLightsShowContext& Show() override { return _f; }
    bool HasOpenSequence() const override { return _f.CurrentSeqXmlFile != nullptr; }
    int SequenceDurationMS() const override {
        return _f.CurrentSeqXmlFile != nullptr ? _f.CurrentSeqXmlFile->GetSequenceDurationMS() : 0;
    }
    std::string SequenceName() const override {
        return _f.CurrentSeqXmlFile != nullptr ? _f.CurrentSeqXmlFile->GetName() : std::string();
    }
    std::string SequenceFile() const override {
        return _f.CurrentSeqXmlFile != nullptr ? _f.CurrentSeqXmlFile->GetFullPath() : std::string();
    }
    std::string SequenceMedia() const override {
        return _f.CurrentSeqXmlFile != nullptr ? _f.CurrentSeqXmlFile->GetMediaFile() : std::string();
    }
    bool SaveSequence(const std::string& path, bool writeFseq, std::string& why) override {
        return _f.AutomationSaveSequence(path, writeFseq, why);
    }
    bool RenderAll(bool highDefinition, bool& finished, std::string& why) override {
        finished = true;
        return _f.AutomationRenderAll(highDefinition, why);
    }
    std::string ControllerUploadStatusToken(const std::string& controllerName) override {
        Controller* c = _f.GetOutputManager()->GetController(controllerName);
        return c != nullptr ? _f.CalculateControllerUploadStatus(c).Token() : std::string();
    }
    bool LastFullRenderIncomplete() const override { return _f.LastFullRenderIncomplete(); }
    bool IsCheckOptionDisabled(const std::string& option) const override { return xLightsFrame::IsCheckSequenceOptionDisabledS(option); }
    std::string RenderCacheMode() const override { return _f.EnableRenderCache().ToStdString(); }
    bool SetOutputToLights(bool on, std::string& why) override {
        (void)why;
        if (on) {
            _f.EnableOutputs(true);
        } else {
            _f.DisableOutputs();
        }
        return true;
    }
    void AfterEdit(bool rowsChanged) override {
        _f.ClearEffectSelectionIfRemoved();
        _f.ReloadSelectedEffectPanels();
        if (_f.GetMainSequencer() == nullptr || _f.GetMainSequencer()->PanelEffectGrid == nullptr) {
            return;
        }
        if (rowsChanged) {
            wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
            wxPostEvent(&_f, eventRowHeaderChanged);
        }
        _f.GetMainSequencer()->PanelEffectGrid->Draw();
        _f.GetMainSequencer()->PanelTimeLine->Refresh(false); // tags and song structure
        _f.GetMainSequencer()->PanelEffectGrid->sendRenderDirtyEvent();
    }
    bool UndoRedo(bool redo) override {
        if (_f.GetMainSequencer() == nullptr) {
            return ISeqAutomationHost::UndoRedo(redo);
        }
        return _f.GetMainSequencer()->UndoOrRedo(redo);
    }
    PhonemeDictionary* Phonemes() override {
        _f.LoadPhonemeDictionaries(false);
        return &_f.dictionary;
    }
    bool IsCollabClient() const override {
        DesktopCollab* c = _f.GetCollab();
        return c != nullptr && c->Controller().GetRole() == Collab::CollabController::Role::Client;
    }
    bool RequiresConsent() const override { return _requireConsent; }
    SeqAutomationSessions* Sessions() override {
        DesktopAutomationConsent* c = _f.GetAutomationConsent();
        return c != nullptr ? &c->Sessions() : nullptr;
    }
    bool PromptForConsent(const EditSessionRequest& request) override {
        DesktopAutomationConsent* c = _f.GetAutomationConsent();
        return c != nullptr && c->Prompt(request);
    }
    int64_t NowMS() const override { return DesktopAutomationConsent::NowMS(); }

    bool SerializeLayout(Collab::LayoutFiles& out) override {
        if (_f.CurrentDir.empty() || LayoutPanel::IsFinalizingModel()) {
            return false;
        }
        _f.SerializeLayoutFiles(&out.rgbEffects, &out.networks);
        return !out.rgbEffects.empty();
    }
    bool SerializeNetworks(std::string& out) override {
        if (_f.CurrentDir.empty() || LayoutPanel::IsFinalizingModel()) {
            return false;
        }
        _f.SerializeLayoutFiles(nullptr, &out);
        return true;
    }
    bool SerializeModelRecord(const std::string& name, pugi::xml_document& out) override {
        if (_f.CurrentDir.empty() || LayoutPanel::IsFinalizingModel()) {
            return false;
        }
        return SerializeModelInMemory(_f.AllModels, name, out);
    }
    bool ApplyLayout(const Collab::LayoutFiles& current, const Collab::LayoutFiles& target, std::string& why) override {
        return _f.ApplyAutomationLayout(current, target, why);
    }
    void PushLayoutUndo(const std::string& label, const Collab::LayoutFiles& before, const Collab::LayoutFiles& after) override {
        _f.PushAutomationLayoutUndo(label, before, after);
    }
    std::string LayoutBusyReason() const override { return _f.AutomationLayoutBusyReason(); }
    bool SaveLayout(std::string& why) override { return _f.SaveLayoutForAutomation(why); }

private:
    xLightsFrame& _f;
    bool _requireConsent;
};

// The arguments of a request as one JSON object: the untouched object the
// JSON transports stored in "_JSON", else the flat string params of a
// path-style request.
nlohmann::json AutomationArgs(const std::map<std::string, std::string>& params) {
    auto it = params.find("_JSON");
    if (it != params.end() && !it->second.empty()) {
        try {
            nlohmann::json j = nlohmann::json::parse(it->second);
            if (j.is_object()) {
                j.erase("cmd");
                return j;
            }
        } catch (const std::exception&) {
        }
    }
    nlohmann::json j = nlohmann::json::object();
    for (const auto& [k, v] : params) {
        if (!k.empty() && k[0] == '_') {
            continue;
        }
        j[k] = v;
    }
    return j;
}
} // namespace

static const char HTTP_ERROR_PAGE[] = "Could not process xLights Automation";
static bool HttpRequestFunction(HttpConnection &connection, HttpRequest &request) {
    xLightsFrame* frame = xLightsApp::__frame;
    // A command can run a nested event loop (opening a sequence) in which the
    // user changes the listener settings; the server and this connection must
    // outlive the request, so a restart waits for it to finish.
    frame->BeginAutomationRequest();
    struct Done {
        xLightsFrame* f;
        ~Done() { f->EndAutomationRequest(); }
    } done{ frame };
    return frame->ProcessHttpRequest(connection, request);
}

static wxString MIME_JSON = "application/json";
static wxString MIME_TEXT = "text/plain";

static std::map<std::string, std::string> ParseParams(const wxString &params) {
    std::map<std::string, std::string> p;
    std::string np = params;
    while (!np.empty()) {
        std::string np2 = np;
        size_t idx = np2.find('&');
        if (idx != std::string::npos) {
            np = np2.substr(idx + 1);
            np2 = np2.substr(0, idx);
        } else {
            np = "";
        }
        idx = np2.find('=');
        std::string value = "";
        if (idx != std::string::npos) {
            value = np2.substr(idx + 1);
            np2 = np2.substr(0, idx);
        }
        if (!np2.empty() && np2[0] == '_') {
            continue; // reserved for xLights' own markers (_METHOD, _DATA, _JSON, _INPROCESS)
        }
        p[np2] = wxURI::Unescape(value);
    }
    return p;
}
inline bool ReadBool(const nlohmann::json& v) {
    if (v.is_boolean()) {
        return v.get<bool>();
    }
    if (v.is_number_integer()) {
        return v.get<int>() != 0;
    }
    return v.get<std::string>() == "true" || v.get<std::string>() == "1";
}
inline bool ReadBool(const std::string &v) {
    return v == "true" || v == "1";
}

static const char* MediaTypeName(MediaType t) {
    switch (t) {
    case MediaType::Image:      return "image";
    case MediaType::SVG:        return "svg";
    case MediaType::Shader:     return "shader";
    case MediaType::TextFile:   return "text";
    case MediaType::BinaryFile: return "binary";
    case MediaType::Video:      return "video";
    case MediaType::Audio:      return "audio";
    }
    return "unknown";
}

static std::optional<MediaType> MediaTypeFromName(const std::string& n) {
    if (n == "image") return MediaType::Image;
    if (n == "svg") return MediaType::SVG;
    if (n == "shader") return MediaType::Shader;
    if (n == "text") return MediaType::TextFile;
    if (n == "binary") return MediaType::BinaryFile;
    if (n == "video") return MediaType::Video;
    if (n == "audio") return MediaType::Audio;
    return std::nullopt;
}

static std::shared_ptr<MediaCacheEntry> LookupMediaEntry(SequenceMedia& media, const std::string& path, MediaType type) {
    switch (type) {
    case MediaType::Image:      return media.GetImage(path);
    case MediaType::SVG:        return media.GetSVG(path);
    case MediaType::Shader:     return media.GetShader(path);
    case MediaType::TextFile:   return media.GetTextFile(path);
    case MediaType::BinaryFile: return media.GetBinaryFile(path);
    case MediaType::Video:      return media.GetVideo(path);
    case MediaType::Audio:      return media.GetAudio(path);
    }
    return nullptr;
}


bool xLightsFrame::IsModalDialogOpen() {
    return ModalDialogs().Depth() > 0;
}

// The desktop side of the core saveSequence command (SeqAutomationApp.cpp).
// `path` is empty (save under the current name) or absolute.
// Render on Save writes the fseq once its render is done, and only then is it known
// whether it was: the answer waits for that.
bool xLightsFrame::AutomationSaveSequence(const std::string& path, bool writeFseq, std::string& why) {
    auto waitForFseq = [this]() {
        while (_savesRendering > 0 && !_renderEngine->IsRenderDone()) {
            wxMilliSleep(10);
            wxYield();
        }
        return _fseqProblem;
    };
    if (!writeFseq) {
        // The end of a Render on Save would count what this save writes as unsaved.
        waitForFseq();
    }
    if (CurrentSeqXmlFile == nullptr) {
        why = "No sequence open.";
        return false;
    }
    if (!path.empty()) {
        // Ask first: SaveAsSequence() would answer a refusal with a modal
        // dialog that blocks this request.
        if (std::string refusal = SequenceSaveRefusal(wxString(path)); !refusal.empty()) {
            std::replace(refusal.begin(), refusal.end(), '\n', ' ');
            spdlog::warn("Automation saveSequence '{}' refused: {}", path, refusal);
            why = refusal;
            return false;
        }
        if (!SaveAsSequence(path, writeFseq)) {
            why = "Sequence not saved, see the log.";
            return false;
        }
        why = waitForFseq();
        return true;
    }
    if (xlightsFilename.IsEmpty()) {
        why = "Saving unnamed sequence needs a name to be sent.";
        return false;
    }
    if (std::string refusal = SequenceSaveRefusal(CurrentSeqXmlFile->GetFullPath()); !refusal.empty()) {
        std::replace(refusal.begin(), refusal.end(), '\n', ' ');
        spdlog::warn("Automation saveSequence refused: {}", refusal);
        why = refusal;
        return false;
    }
    if (!SaveSequence(writeFseq)) {
        why = "Sequence not saved, see the log.";
        return false;
    }
    why = waitForFseq();
    return true;
}

// The desktop side of the core renderAll command: renders and waits.
bool xLightsFrame::AutomationRenderAll(bool highDefinition, std::string& why) {
    if (CurrentSeqXmlFile == nullptr) {
        why = "No sequence open.";
        return false;
    }
    if (!_seqData.IsValidData()) {
        // RenderAll returns without rendering.
        why = "The sequence has no data to render into.";
        return false;
    }
    auto ld = _lowDefinitionRender;
    if (highDefinition && _lowDefinitionRender) {
        // override definition
        _lowDefinitionRender = false;
        _outputModelManager.AddImmediateWork(OutputModelManager::WORK_RELOAD_MODEL_FROM_XML, "Automation::renderAll");
        _outputModelManager.AddImmediateWork(OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "Automation::renderAll");
    }
    const bool started = RenderAll(&why);
    while (started && mRendering) {
        wxYield();
    }
    if (ld != _lowDefinitionRender) {
        _lowDefinitionRender = ld;
        _outputModelManager.AddImmediateWork(OutputModelManager::WORK_RELOAD_MODEL_FROM_XML, "Automation::renderAll");
        _outputModelManager.AddImmediateWork(OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "Automation::renderAll");
    }
    return started;
}

bool xLightsFrame::ProcessAutomation(std::vector<std::string> &paths,
                                     std::map<std::string, std::string> &params,
                                     const std::function<bool(const std::string &msg,
                                                              const std::string &jsonKey,
                                                              int responseCode,
                                                              bool msgIsJSON)> &sendResponse) {

    if (paths.size() == 0) {
        return sendResponse("No command", "msg", 503, false);
    }
    // Saves made for a script must not stop on a modal prompt; see IsNonInteractiveSave.
    ++_automationDepth;
    struct AutomationDepth {
        int& depth;
        ~AutomationDepth() { --depth; }
    } automationDepth{ _automationDepth };

    std::string cmd = paths[0];
    // Requests are serviced by whatever event loop is running, including a modal
    // dialog's; none may change the sequence underneath the operation showing it.
    if (IsSequenceBusy() && cmd != "getVersion") {
        return sendResponse("xLights is busy (" + SequenceBusyReason() + "); try again when it has finished.", "msg", 503, false);
    }
    // A batch render services requests while it waits for its sequence to render. These
    // would close that sequence, and the batch would go on with it unfinished.
    static constexpr const char* BATCH_RENDER_RUNNING = "A batch render is running; try again when it has finished.";
    if (_batchRenderStarted && (cmd == "closeSequence" || cmd == "newSequence" || cmd == "checkSequence" || cmd == "changeShowFolder")) {
        return sendResponse(BATCH_RENDER_RUNNING, "msg", 503, false);
    }
    const AutomationCaller caller = AutomationCallerFromParams(params);
    const AutomationApproval approval = AutomationApprovalFromInt(_automationApproval);
    if (ModalDialogs().Depth() > 0 && AutomationNeedsDialogsClosed(cmd, caller.kind)) {
        const std::string why = "A dialog is open in xLights; close it, or try again when it has closed.";
        if (FindSeqAutomationCommand(cmd) != nullptr) {
            return sendResponse("{\"worked\":false,\"msg\":\"" + why + "\"}", "", 503, true);
        }
        return sendResponse(why, "msg", 503, false); // like the old-style commands' other refusals
    }
    if (FindSeqAutomationCommand(cmd) != nullptr) {
        const bool needsSession = approval != AutomationApproval::Off && caller.kind != AutomationCaller::Kind::InProcess;
        FrameSeqAutomationHost host(*this, caller, needsSession);
        auto r = RunSeqAutomation(host, cmd, AutomationArgs(params));
        if (r) {
            return sendResponse(AutomationJsonText(r->body), "", r->code, true);
        }
    }
    // The old-style commands carry no session token, so a caller that isn't
    // trusted needs the user to allow it as a whole before any of them that
    // does more than report state.
    // A page that rebound its own domain to loopback is same-origin with the
    // replies, so reads need the user's allowance too.
    if ((!caller.Trusted(approval) && !IsAutomationReadOnlyCommand(cmd)) ||
        AutomationNeedsGrantForForeignHost(caller, approval != AutomationApproval::Off, cmd)) {
        DesktopAutomationConsent* consent = GetAutomationConsent();
        if (consent == nullptr) {
            return sendResponse("'" + cmd + "' needs the user's approval, and xLights can't ask for it.", "msg", 403, false);
        }
        std::string requestId;
        auto access = consent->Sessions().CheckCaller(caller.id, caller.description, DesktopAutomationConsent::NowMS(), requestId);
        switch (access) {
        case SeqAutomationSessions::CallerAccess::Allowed:
            break;
        case SeqAutomationSessions::CallerAccess::Asked:
            if (const EditSessionRequest* req = consent->Sessions().FindRequest(requestId)) {
                consent->Prompt(*req);
            }
            return sendResponse("'" + cmd + "' needs the user's approval. xLights is asking them to allow changes from this caller (" +
                                    caller.description + "); try again after they allow it.",
                                "msg", 403, false);
        case SeqAutomationSessions::CallerAccess::Waiting:
            return sendResponse("'" + cmd + "' needs the user's approval; xLights is still waiting for them to answer. Try again after they allow it.",
                                "msg", 403, false);
        case SeqAutomationSessions::CallerAccess::Declined:
            return sendResponse("The user declined changes from this caller (" + caller.description + "). xLights won't ask again for 10 minutes.",
                                "msg", 403, false);
        case SeqAutomationSessions::CallerAccess::TooMany:
            return sendResponse("'" + cmd + "' needs the user's approval, and too many requests are already waiting for them.", "msg", 403, false);
        case SeqAutomationSessions::CallerAccess::Shared:
            return sendResponse("'" + cmd + "' needs the user's approval, and this caller (" + caller.description +
                                    ") can't be told apart from other web pages, so xLights won't ask. Serve the page from its own address.",
                                "msg", 403, false);
        }
    }
    if (cmd == "getVersion") {
        return sendResponse(GetDisplayVersionString(), "version", 200, false);
    } else if (cmd == "openSequence" || cmd == "loadSequence") {
        wxString fname = "";
        if (paths.size() > 1) {
            fname = wxURI::Unescape(paths[1]);
        }
        bool force = false;
        bool prompt = false;
        bool reload = ReadBool(params["reload"]);
        std::string fseq = params["fseq"];
        
        if (params["_METHOD"] == "POST" && !params["_DATA"].empty()) {
            wxString data = params["_DATA"];
            try {
                nlohmann::json val = nlohmann::json::parse(data.ToStdString());
                // wxJSONReader reader;
                //  if (reader.Parse(data, &val) == 0)
                {
                    fname = val["seq"].get<std::string>();
                    if (val.contains("promptIssues")) {
                        prompt = ReadBool(val["promptIssues"]);
                    }
                    if (val.contains("force")) {
                        force = ReadBool(val["force"]);
                    }
                    if (val.contains("reload")) {
                        reload = ReadBool(val["reload"]);
                    }
                    if (val.contains("fseq")) {
                        fseq = val["fseq"].is_string() ? val["fseq"].get<std::string>() : val["fseq"].dump();
                    }
                }
            } catch (const std::exception& e) {
                return sendResponse(wxString::Format("Failed to parse JSON data: %s", e.what()), "msg", 503, false);
            }
        } else {
            if (params["seq"] != "") {
                fname = params["seq"];
            }
            prompt = ReadBool(params["promptIssues"]);
            force = ReadBool(params["force"]);
        }
        std::string badFseq;
        const auto readFseq = ReadExportFlag(fseq.empty() || fseq == "null" ? "true" : fseq, "fseq", badFseq);
        if (!readFseq) {
            return sendResponse(badFseq, "msg", 400, false);
        }
        if (fname.empty()) {
            if (CurrentSeqXmlFile != nullptr) {
                nlohmann::json j;
                j["seq"] = CurrentSeqXmlFile->GetName();
                j["fullseq"] = CurrentSeqXmlFile->GetFullPath();
                j["media"] = CurrentSeqXmlFile->GetMediaFile();
                j["len"] = CurrentSeqXmlFile->GetSequenceDurationMS();
                j["framems"] = CurrentSeqXmlFile->GetFrameMS();
                return sendResponse(j.dump(), "", 200, true);
            } else {
                return sendResponse("Sequence not open.", "msg", 503, false);
            }
        } else {
            std::string seq = FindSequence(fname);
            if (seq.empty()) {
                return sendResponse("Sequence not found.", "msg", 503, false);
            }
            const bool alreadyOpen = CurrentSeqXmlFile != nullptr &&
                                     wxFileName(CurrentSeqXmlFile->GetFullPath()).SameAs(wxFileName(seq));
            if (alreadyOpen && !reload) {
                nlohmann::json j;
                j["seq"] = CurrentSeqXmlFile->GetName();
                j["fullseq"] = CurrentSeqXmlFile->GetFullPath();
                j["media"] = CurrentSeqXmlFile->GetMediaFile();
                j["len"] = CurrentSeqXmlFile->GetSequenceDurationMS();
                j["framems"] = CurrentSeqXmlFile->GetFrameMS();
                j["alreadyOpen"] = true;
                return sendResponse(j.dump(), "", 200, true);
            }
            if (_batchRenderStarted) {
                return sendResponse(BATCH_RENDER_RUNNING, "msg", 503, false);
            }
            // Without promptIssues the open runs in render mode, where closing the
            // current sequence doesn't ask about unsaved changes, so refuse to throw
            // them away unless the caller says to.
            if (CurrentSeqXmlFile != nullptr && !force && mSavedChangeCount != _sequenceElements.GetChangeCount()) {
                return sendResponse("The open sequence has unsaved changes. Save or close it first, or pass force=true to discard them.", "msg", 409, false);
            }
            auto oldPrompt = _promptBatchRenderIssues;
            auto oldRenderMode = _renderMode;
            if (!prompt) _renderMode = true;
            _promptBatchRenderIssues = prompt; // off by default
            std::string why;
            // With promptIssues the close would ask about them, holding this request.
            _discardChangesOnClose = force;
            const bool opened = OpenSequence(seq, nullptr, "", !*readFseq, &why);
            _discardChangesOnClose = false; // the open can fail before it closes anything
            if (!opened) {
                CloseHalfOpenedSequence();
            }
            _promptBatchRenderIssues = oldPrompt;
            _renderMode = oldRenderMode;
            if (!opened || CurrentSeqXmlFile == nullptr) {
                return sendResponse("Sequence not opened: " + (why.empty() ? std::string("see the log.") : why), "msg", 503, false);
            }
            nlohmann::json j;
            j["seq"] = CurrentSeqXmlFile->GetName();
            j["fullseq"] = CurrentSeqXmlFile->GetFullPath();
            j["media"] = CurrentSeqXmlFile->GetMediaFile();
            j["len"] = CurrentSeqXmlFile->GetSequenceDurationMS();
            j["framems"] = CurrentSeqXmlFile->GetFrameMS();
            // An fseq with no sequence beside it was read; what is missing then is not up to a render.
            const bool skippedFrames = !*readFseq && _framesIncomplete && FileExists(CurrentSeqXmlFile->GetFullPath());
            if (skippedFrames) {
                // For a save before the next render.
                CurrentSeqXmlFile->SetOutdatedFseqs({ xlightsFilename.utf8_string() });
            }
            if (!_fseqLoadProblem.empty()) {
                j["msg"] = "Opened without its saved render. " + _fseqLoadProblem;
            } else if (skippedFrames && !IsCanvasMode()) {
                j["framesRead"] = false;
                j["msg"] = "Opened without saved frames, so the lights are dark: run renderAll next.";
                SetStatusTextWarning(_("Opened by a script without saved frames. Render All to see the sequence."));
            }
            return sendResponse(j.dump(), "", 200, true);
        }
    } else if (cmd == "closeSequence") {
        if (CurrentSeqXmlFile == nullptr) {
            if (!ReadBool(params["quiet"])) {
                return sendResponse("Sequence not open.", "msg", 503, false);
            }
            return sendResponse("Sequence closed.", "msg", 200, false);
        }

        auto force = ReadBool(params["force"]);
        if (!force && mSavedChangeCount != _sequenceElements.GetChangeCount()) {
            return sendResponse("Sequence has unsaved changes.", "msg", 504, false);
        }

        _discardChangesOnClose = force;
        AskCloseSequence();
        if (CurrentSeqXmlFile != nullptr) {
            return sendResponse("Sequence not closed (see the log).", "msg", 503, false);
        }
        return sendResponse("Sequence closed.", "msg", 200, false);
    } else if (cmd == "newSequence") {
        if (CurrentSeqXmlFile != nullptr && !ReadBool(params["force"])) {
            return sendResponse("Sequence already open.", "msg", 503, false);
        }

        auto media = params["mediaFile"];
        if (media == "null")
            media = "";
        auto duration = wxAtoi(params["durationSecs"]) * 1000;

        uint32_t frameMS = wxAtoi(params["frameMS"]); // this will be 0 if "null" so ok

        std::string view = params["view"];
        if (view == "null")
            view = "";

        if (readOnlyMode) {
            // NewSequence would show a dialog that blocks this request.
            return sendResponse("Sequences cannot be created in read only mode.", "msg", 503, false);
        }
        std::string why;
        // Before the open sequence is closed: its unsaved changes can't be brought back.
        if (!CheckNewSequenceArgs(media, duration, why) || !ResolveNewSequenceMedia(CurrentDir.ToStdString(), media, why)) {
            return sendResponse("Sequence not created: " + why, "msg", 503, false);
        }
        // force discards unsaved changes, as it does for closeSequence: NewSequence would
        // otherwise ask about them in a dialog that holds this request.
        _discardChangesOnClose = true;
        if (!NewSequence(media, duration, frameMS, view, &why) || CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not created: " + (why.empty() ? std::string("see the log.") : why), "msg", 503, false);
        }
        EnableSequenceControls(true);
        nlohmann::json j;
        j["msg"] = "Sequence created.";
        // A mediaFile that isn't where the caller said may have been found elsewhere.
        j["media"] = CurrentSeqXmlFile->GetMediaFile();
        return sendResponse(AutomationJsonText(j), "", 200, true);
    } else if (cmd == "batchRender") {
        if (_batchRenderStarted) {
            return sendResponse("A batch render is already running.", "msg", 503, false);
        }
        // The batch closes the open sequence in render mode, which doesn't ask about
        // unsaved changes, so refuse to throw them away unless the caller says to.
        if (CurrentSeqXmlFile != nullptr && !ReadBool(params["force"]) && mSavedChangeCount != _sequenceElements.GetChangeCount()) {
            return sendResponse("The open sequence has unsaved changes. Save or close it first, or pass force=true to discard them.", "msg", 409, false);
        }
        wxArrayString files;

        auto seqs = params["seqs_0"];
        int snum = 0;
        while (seqs != "") {
            auto seq = FindSequence(seqs);
            if (seq.empty()) {
                return sendResponse("Sequence not found '" + seqs + "'", "msg", 503, false);
            }
            files.push_back(seq);
            snum++;
            seqs = params["seqs_" + std::to_string(snum)];
        }

        auto ld = _lowDefinitionRender;
        auto highdef = params["highdef"];
        if (highdef == "true" && _lowDefinitionRender) {
            // override definition
            _lowDefinitionRender = false;
            _outputModelManager.AddImmediateWork(OutputModelManager::WORK_RELOAD_MODEL_FROM_XML, "Automation::batchRender");
            _outputModelManager.AddImmediateWork(OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "Automation::batchRender");
        }
        auto oldPrompt = _promptBatchRenderIssues;
        _promptBatchRenderIssues = ReadBool(params["promptIssues"]);

        _renderMode = true;
        _saveLowDefinitionRender = _lowDefinitionRender;
        // Cleared here too: a batch that ends before it starts doesn't clear it.
        _batchRenderFailures.clear();
        _batchRenderIncomplete.clear();
        OpenRenderAndSaveSequences(files, false);

        while (_renderMode) {
            wxYield();
        }

        _promptBatchRenderIssues = oldPrompt;
        if (ld != _lowDefinitionRender) {
            _lowDefinitionRender = ld;
            _outputModelManager.AddImmediateWork(OutputModelManager::WORK_RELOAD_MODEL_FROM_XML, "Automation::batchRender");
            _outputModelManager.AddImmediateWork(OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "Automation::batchRender");
        }
        nlohmann::json j;
        nlohmann::json incomplete = nlohmann::json::array();
        for (const auto& [seq, skipped, problem] : _batchRenderIncomplete) {
            incomplete.push_back({ { "seq", seq }, { "skippedRows", skipped }, { "problem", problem } });
        }
        j["incomplete"] = incomplete;
        int code = 200;
        std::string msg = "Sequence batch rendered.";
        if (!_batchRenderFailures.empty()) {
            std::string failed;
            for (const auto& f : _batchRenderFailures) {
                failed += (failed.empty() ? "" : "; ") + f;
            }
            code = 503;
            msg = std::to_string(_batchRenderFailures.size()) + " of " + std::to_string(files.size()) +
                  " sequences not rendered: " + failed;
        }
        if (!_batchRenderIncomplete.empty()) {
            msg += " Something is missing in " + std::to_string(_batchRenderIncomplete.size()) + " of the saved files (see incomplete).";
        }
        j["msg"] = msg;
        return sendResponse(AutomationJsonText(j), "", code, true);
    } else if (cmd == "uploadController") {
        auto ip = params["ip"];
        Controller* c = _outputManager.GetControllerWithIP(ip);
        if (c == nullptr) {
            return sendResponse("Controller not found '" + ip + "'", "msg", 503, false);
        }

        // ensure all start channels etc are up to date
        RecalcModels();

        bool res = true;
        auto caps = GetControllerCaps(c->GetName());
        if (caps != nullptr) {
            wxString message;
            if (caps->SupportsInputOnlyUpload()) {
                res = res && UploadInputToController(c, message);
            }
            res = res && UploadOutputToController(c, message);
        } else {
            res = false;
        }
        if (res) {
            return sendResponse("Uploaded to controller '" + ip + "'", "msg", 200, false);
        }
        return sendResponse("Upload to controller '" + ip + "' failed.", "msg", 503, false);
    } else if (cmd == "uploadFPPConfig") {
        auto ip = params["ip"];
        auto udp = params["udp"];
        auto models = params["models"];
        auto map = params["displayMap"];

        // discover the FPP instances
        wxDiscoveryDelegate delegate(nullptr);
        auto instances = DiscoverFPPInstances(&delegate);

        FPP* fpp = nullptr;
        std::string resolvedIp = ip_utils::ResolveIP(ip);
        for (const auto& it : instances) {
            if (it->fppType == FPP_TYPE::FPP &&
                (it->ipAddress == ip || (!resolvedIp.empty() && it->ipAddress == resolvedIp))) {
                fpp = it;
                break;
            }
        }
        if (fpp == nullptr) {
            return sendResponse("FPP not found '" + ip + "'.", "msg", 503, false);
        }

        if (udp == "all") {
            std::map<int, int> udpRanges;
            auto outputs = fpp->CreateUniverseFile(_outputManager.GetControllers(), false, &udpRanges);
            fpp->UploadUDPOut(outputs);
            fpp->SetRestartFlag();
        } else if (udp == "proxy") {
            fpp->UploadUDPOutputsForProxy(&_outputManager);
            fpp->SetRestartFlag();
        }

        if (models == "true" || models == "all") {
            auto memoryMaps = fpp->CreateModelMemoryMap(&AllModels, 0, std::numeric_limits<int32_t>::max());
            fpp->UploadModels(memoryMaps);
            fpp->UploadSubModelsAndGroups(&AllModels, 0, std::numeric_limits<int32_t>::max());
        } else if (models == "local") {
            auto c = _outputManager.GetControllers(fpp->ipAddress);
            if (c.size() == 1) {
                auto const& memoryMaps = fpp->CreateModelMemoryMap(&AllModels, c.front()->GetStartChannel(), c.front()->GetEndChannel());
                fpp->UploadModels(memoryMaps);
                fpp->UploadSubModelsAndGroups(&AllModels, c.front()->GetStartChannel(), c.front()->GetEndChannel());
            }
        }

        if (map == "true") {
            int pw, ph;
            GetLayoutPreview()->GetVirtualCanvasSize(pw, ph);
            std::map<std::string, std::string> virtualDisplayData;
            FPP::CreateVirtualDisplayMap(AllModels, AllObjects, pw, ph, virtualDisplayData);
            // sets the restart flag if the map changed
            fpp->UploadDisplayMap(virtualDisplayData);
        }

        //if restart flag is now set, restart and recheck range
        fpp->Restart(true);

        return sendResponse("Uploaded to FPP '" + ip + "'.", "msg", 200, false);
    } else if (cmd == "uploadSequence") {
        bool res = true;
        auto ip = params["ip"];
        auto media = ReadBool(params["media"]);
        auto format = params["format"];
        auto xsq = params["seq"];
        xsq = FindSequence(xsq);

        if (xsq.empty()) {
            return sendResponse("Sequence not found.", "msg", 503, false);
        }

        auto fseq = SequenceFile::GetFSEQForXSQ(xsq, GetFseqDirectory());
        auto m2 = SequenceFile::GetMediaForXSQ(xsq, CurrentDir, GetMediaFolders());

        if (!FileExists(fseq)) {
            return sendResponse("Unable to find sequence FSEQ file.", "msg", 503, false);
        }
        if (const auto outdated = ScanXsqFile(xsq).outdatedFseqs; !outdated.empty() && outdated.count(FSEQFileIO::ReadUniqueId(fseq)) != 0) {
            return sendResponse("The FSEQ file is older than the sequence. Render and save the sequence first.", "msg", 503, false);
        }

        // discover the FPP instances
        wxDiscoveryDelegate delegate(nullptr);
        auto instances = DiscoverFPPInstances(&delegate);

        FPP* fpp = nullptr;
        std::string resolvedSequenceIp = ip_utils::ResolveIP(ip);
        for (const auto& it : instances) {
            if (it->ipAddress == ip || (!resolvedSequenceIp.empty() && it->ipAddress == resolvedSequenceIp)) {
                fpp = it;
                break;
            }
        }
        if (fpp == nullptr) {
            return sendResponse("Player " + ip + " not found.", "msg", 503, false);
        }
        if (fpp->fppType == FPP_TYPE::GENIUS || fpp->fppType == FPP_TYPE::POWERDMX) {
            return sendResponse("Failed to upload. Use FPP Connect to send a sequence to this controller.", "msg", 503, false);
        }

        int fseqversion { 1 };
        FSEQFile::CompressionType cType { FSEQFile::CompressionType::none };
        bool sparse { false };
        if (format == "v1") {
            fseqversion = 1;
        } else if (format == "v2std" || format == "v2zstd") {
            fseqversion = 2;
            cType = FSEQFile::CompressionType::zstd;
        } else if (format == "v2zlib") {
            fseqversion = 2;
            cType = FSEQFile::CompressionType::zlib;
        } else if (format == "v2uncompressedsparse") {
            fseqversion = 2;
            sparse = true;
        } else if (format == "v2uncompressed") {
            fseqversion = 2;
        } else if (format == "v2stdsparse" || format == "v2zstdsparse") {
            fseqversion = 2;
            cType = FSEQFile::CompressionType::zstd;
            sparse = true;
        } else if (format == "v2zlibsparse") {
            fseqversion = 2;
            cType = FSEQFile::CompressionType::zlib;
            sparse = true;
        }

        if (!media) {
            m2 = "";
        }

        std::string uploadProblem;
        FSEQFile* seq = FSEQFile::openFSEQFile(fseq);
        if (seq) {
            // every frame is read in order below to build the upload
            seq->setReadPattern(FSEQFile::ReadPattern::Bulk);
            fpp->ResetUnreachable();
            const size_t failuresBefore = fpp->faileduploads.size();
            const size_t messagesBefore = fpp->messages.size();
            if (fpp->PrepareUploadSequence(seq, fseq, m2, fseqversion, cType, sparse)) {
                res = false;
            }
            static const int FRAMES_TO_BUFFER = 50;
            std::vector<std::vector<uint8_t>> frames(FRAMES_TO_BUFFER);
            for (size_t x = 0; x < frames.size(); x++) {
                frames[x].resize(seq->getMaxChannel() + 1);
            }

            bool damaged = false;
            // Not when the player already has this sequence: nothing is sent then.
            const size_t framesToRead = fpp->WillUploadSequence() ? seq->getNumFrames() : 0;
            for (size_t frame = 0; frame < framesToRead; frame++) {
                int lastBuffered = 0;
                size_t startFrame = frame;
                //Read a bunch of frames so each parallel thread has more info to work with before returning out here
                while (lastBuffered < FRAMES_TO_BUFFER && frame < framesToRead) {
                    FSEQFile::FrameData* f = seq->getFrame(frame);
                    if (f != nullptr) {
                        if (!f->readFrame(&frames[lastBuffered][0], frames[lastBuffered].size())) {
                            damaged = true;
                        }
                        delete f;
                    } else {
                        damaged = true;
                    }
                    lastBuffered++;
                    frame++;
                }
                frame--;
                for (int x = 0; x < lastBuffered; x++) {
                    fpp->AddFrameToUpload(startFrame + x, &frames[x][0]);
                }
            }
            if (damaged || seq->readFailed()) {
                fpp->FailUploadSequence(FPP::DAMAGED_SEQUENCE);
                res = false;
            }
            const size_t failuresBeforeFinalize = fpp->faileduploads.size();
            fpp->FinalizeUploadSequence();

            if (fpp->faileduploads.size() > failuresBeforeFinalize) {
                // The sequence file couldn't be read or written, so there is nothing to send.
                res = false;
            } else if (fpp->fppType == FPP_TYPE::FALCONV4V5) {
                // a falcon
                std::string proxy = "";
                auto c = _outputManager.GetControllers(fpp->ipAddress);
                if (c.size() == 1)
                    proxy = c.front()->GetFPPProxy();
                Falcon falcon(fpp->ipAddress, proxy);

                if (falcon.IsConnected()) {
                    if (!falcon.UploadSequence(fpp->GetTempFile(), fseq, fpp->mode == "remote" ? "" : m2, nullptr)) {
                        res = false;
                    }
                } else {
                    res = false;
                }
                fpp->ClearTempFile();
            }
            // The files are only queued so far; one that fails is recorded once it has been sent.
            while (CurlManager::INSTANCE.processCurls(CurlManager::PUMP_WAIT_MS)) {
                CurlManager::INSTANCE.yield();
            }
            if (fpp->faileduploads.size() > failuresBefore) {
                res = false;
            }
            if (fpp->messages.size() > messagesBefore) {
                uploadProblem = " " + fpp->messages.back();
            }
            delete seq;
        } else {
            return sendResponse("Failed to generate FSEQ.", "msg", 503, false);
        }

        if (!res) {
            return sendResponse("Failed to upload." + uploadProblem, "msg", 503, false);
        }
        return sendResponse("Sequence uploaded.", "msg", 200, false);
    } else if (cmd == "checkSequence") {
        auto seq = params["seq"];
        seq = FindSequence(seq);
        if (seq.empty()) {
            return sendResponse("Sequence not found.", "msg", 503, false);
        }

        // The open sequence is checked as it is, unsaved changes included, and stays open.
        const bool alreadyOpen = CurrentSeqXmlFile != nullptr &&
                                 wxFileName(CurrentSeqXmlFile->GetFullPath()).SameAs(wxFileName(seq));
        // Any other sequence replaces the open one in check mode, which doesn't ask about
        // unsaved changes, so refuse to throw them away unless the caller says to.
        if (!alreadyOpen && CurrentSeqXmlFile != nullptr && !ReadBool(params["force"]) &&
            mSavedChangeCount != _sequenceElements.GetChangeCount()) {
            return sendResponse("The open sequence has unsaved changes. Save or close it first, or pass force=true to discard them.", "msg", 409, false);
        }

        if (alreadyOpen) {
            // The check aborts a running render, and this sequence stays open, so let it finish.
            SequenceBusyScope busy(this, "Check Sequence");
            while (!_renderEngine->IsRenderDone()) {
                wxMilliSleep(10);
                wxYield();
            }
        }

        bool prompt = ReadBool(params["promptIssues"]); // off by default
        auto oldPrompt = _promptBatchRenderIssues;
        auto oldRenderMode = _renderMode;
        auto oldCheckSequenceMode = _checkSequenceMode;
        _promptBatchRenderIssues = prompt;
        if (!prompt) _renderMode = true;
        _checkSequenceMode = true;

        // Any changes left in the sequence this replaces are to be discarded.
        _discardChangesOnClose = !alreadyOpen;

        std::string why;
        auto file = alreadyOpen ? CheckSequence(false, true, &why) : OpenAndCheckSequence(seq, &why);

        _discardChangesOnClose = false;
        _promptBatchRenderIssues = oldPrompt;
        _renderMode = oldRenderMode;
        _checkSequenceMode = oldCheckSequenceMode;

        if (!why.empty()) {
            return sendResponse("Sequence not checked: " + why, "msg", 503, false);
        }
        if (file.empty()) {
            return sendResponse("Sequence not checked: no results file was written.", "msg", 503, false);
        }

        std::string response = wxString::Format("{\"msg\":\"Sequence checked.\",\"output\":\"%s\"}", JSONSafe(file));
        return sendResponse(response, "", 200, true);
    } else if (cmd == "changeShowFolder") {
        auto shw = params["folder"];
        if (!wxDir::Exists(shw)) {
            return sendResponse("Folder does not exist.", "msg", 503, false);
        }
        if (readOnlyMode) { // SetDir refuses too, but with a message box
            return sendResponse("Show folder not changed: xLights is in read-only mode.", "msg", 503, false);
        }

        auto force = ReadBool(params["force"]);
        if (!force) {
            if (CurrentSeqXmlFile != nullptr && mSavedChangeCount != _sequenceElements.GetChangeCount()) {
                return sendResponse("Sequence has unsaved changes.", "msg", 503, false);
            }
            if (UnsavedRgbEffectsChanges) {
                return sendResponse("Layout has unsaved changes.", "msg", 503, false);
            }
            if (UnsavedNetworkChanges) {
                return sendResponse("Controller has unsaved changes.", "msg", 503, false);
            }
            if (UnsavedPresetChanges) {
                return sendResponse("Effect presets have unsaved changes.", "msg", 503, false);
            }
        }

        // The steps that can be refused come first: the changes force drops
        // stay marked as unsaved for as long as this show stays open.
        bool canSwitch = ObtainAccessToURL(shw, true);
        if (canSwitch) {
            _discardChangesOnClose = force;
            canSwitch = CloseSequence();
        }
        if (canSwitch && force) {
            UnsavedRgbEffectsChanges = false;
            UnsavedNetworkChanges = false;
            UnsavedPresetChanges = false;
        }
        if (!canSwitch || !SetDir(shw, true)) {
            return sendResponse("Show folder not changed: the open sequence could not be closed, or xLights can't get at the folder.", "msg", 503, false);
        }

        return sendResponse("Show folder changed to " + shw + ".", "msg", 200, false);
    } else if (cmd == "openController") {
        auto ip = params["ip"];
        ::wxLaunchDefaultBrowser(ip);

        return sendResponse("Controller opened", "msg", 200, false);

    } else if (cmd == "openControllerProxy") {
        auto ip = params["ip"];
        auto controller = _outputManager.GetControllerWithIP(ip);

        if (controller == nullptr) {
            return sendResponse("Controller not found.", "msg", 503, false);
        }

        auto proxy = controller->GetFPPProxy();

        if (proxy.empty()) {
            return sendResponse("Controller has no proxy.", "msg", 503, false);
        }

        ::wxLaunchDefaultBrowser(proxy);

        return sendResponse("Proxy opened.", "msg", 200, false);

    } else if (cmd == "exportModelsCSV") {
        auto filename = params["filename"];
        if (filename == "" || filename == "null") {
            wxFileName f;
            f.AssignTempFileName("Models_");
            filename = f.GetFullPath();
        }

        ObtainAccessToURL(filename, true);
        std::string error;
        if (!ExportModels(filename, &error)) {
            return sendResponse(JSONSafe(error), "msg", 503, false);
        }

        std::string response = wxString::Format("{\"msg\":\"Models Exported.\",\"output\":\"%s\"}", JSONSafe(filename));
        return sendResponse(response, "", 200, true);
    } else if (cmd == "exportModel") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }

        auto model = params["model"];
        if (AllModels.GetModel(model) == nullptr) {
            return sendResponse("Unknown model.", "msg", 503, false);
        }

        auto filename = params["filename"];
        auto format = params["format"];

        if (format == "lsp") {
            format = "LSP";
        } else if (format == "lorclipboard") {
            format = "Lcb";
        } else if (format == "lorclipboards5") {
            format = "LcbS5";
        } else if (format == "vixenroutine") {
            format = "Vir";
        } else if (format == "hls") {
            format = "HLS";
        } else if (format == "fseq") {
            format = "xLights";
        } else if (format == "eseq") {
            format = "FPP";
        } else if (format == "eseqcompressed") {
            format = "FPPCompressed";
        } else if (format == "avicompressed" || format == "mp4compressed") {
            format = "Com";
        } else if (format == "mp4highquality") {
            format = "Hig";
        } else if (format == "aviuncompressed" || format == "mp4uncompressed") {
            format = "Unc";
        } else if (format == "losslessrgb") {
            format = "Los";
        } else if (format == "prores4444") {
            format = "Pro";
        } else if (format == "hdprores") {
            format = "HD ";
        } else if (format == "minleon") {
            format = "Min";
        } else if (format == "gif") {
            format = "GIF";
        } else {
            return sendResponse("Unknown format.", "msg", 503, false);
        }

        if (filename.empty() || filename == "null") {
            return sendResponse("No filename given.", "msg", 503, false);
        }
        ObtainAccessToURL(filename, true);
        std::string error;
        if (DoExportModel(0, 0, model, filename, format, false, &error)) {
            return sendResponse("Model exported.", "msg", 200, false);
        } else {
            return sendResponse(JSONSafe("Failed to export: " + error), "msg", 503, false);
        }
    } else if (cmd == "exportModelWithRender") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }

        auto ld = _lowDefinitionRender;
        auto highdef = params["highdef"];
        auto model = params["model"];

        if (AllModels.GetModel(model) == nullptr) {
            return sendResponse("Unknown model.", "msg", 503, false);
        }

        auto filename = params["filename"];
        auto format = params["format"];

        if (format == "lsp") {
            format = "LSP";
        } else if (format == "lorclipboard") {
            format = "Lcb";
        } else if (format == "lorclipboards5") {
            format = "LcbS5";
        } else if (format == "vixenroutine") {
            format = "Vir";
        } else if (format == "hls") {
            format = "HLS";
        } else if (format == "fseq") {
            format = "xLights";
        } else if (format == "eseq") {
            format = "FPP";
        } else if (format == "eseqcompressed") {
            format = "FPPCompressed";
        } else if (format == "avicompressed" || format == "mp4compressed") {
            format = "Com";
        } else if (format == "mp4highquality") {
            format = "Hig";
        } else if (format == "aviuncompressed" || format == "mp4uncompressed") {
            format = "Unc";
        } else if (format == "losslessrgb") {
            format = "Los";
        } else if (format == "prores4444") {
            format = "Pro";
        } else if (format == "hdprores") {
            format = "HD ";
        } else if (format == "minleon") {
            format = "Min";
        } else if (format == "gif") {
            format = "GIF";
        } else {
            return sendResponse("Unknown format.", "msg", 503, false);
        }

        if (filename.empty() || filename == "null") {
            return sendResponse("No filename given.", "msg", 503, false);
        }
        // After every check that can refuse the request, so nothing is left to restore on those.
        if (highdef == "true" && _lowDefinitionRender) {
            // override definition
            _lowDefinitionRender = false;
            _outputModelManager.AddImmediateWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "Automation::exportModelWithRender");
            _outputModelManager.AddImmediateWork(OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "Automation::exportModelWithRender");
        }

        ObtainAccessToURL(filename, true);
        std::string error;
        bool exported = DoExportModel(0, 0, model, filename, format, true, &error);
        if (ld != _lowDefinitionRender) {
            _lowDefinitionRender = ld;
            _outputModelManager.AddImmediateWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "Automation::exportModelWithRender"); // Restore the models back to prior
            _outputModelManager.AddImmediateWork(OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "Automation::exportModelWithRender");
        }
        if (exported) {
            return sendResponse("Model exported.", "msg", 200, false);
        }
        return sendResponse(JSONSafe("Failed to export: " + error), "msg", 503, false);
    } else if (cmd == "closexLights") {
        auto force = ReadBool(params["force"]);
        if (CurrentSeqXmlFile != nullptr && mSavedChangeCount != _sequenceElements.GetChangeCount()) {
            if (force) {
                mSavedChangeCount = _sequenceElements.GetChangeCount();
            } else {
                return sendResponse("Sequence has unsaved changes.", "msg", 503, false);
            }
        }

        if (UnsavedRgbEffectsChanges) {
            if (force) {
                UnsavedRgbEffectsChanges = false;
            } else {
                return sendResponse("Layout has unsaved changes.", "msg", 503, false);
            }
        }

        if (UnsavedNetworkChanges) {
            if (force) {
                UnsavedNetworkChanges = false;
            } else {
                return sendResponse("Controller has unsaved changes.", "msg", 503, false);
            }
        }

        if (UnsavedPresetChanges) {
            if (force) {
                UnsavedPresetChanges = false;
            } else {
                return sendResponse("Effect presets have unsaved changes.", "msg", 503, false);
            }
        }

        // Click on the File quit menu item
        wxCommandEvent evt(wxEVT_COMMAND_MENU_SELECTED, wxID_EXIT);
        wxPostEvent(this, evt);

        return sendResponse("xLights closed.", "msg", 200, false);
    } else if (cmd == "playJukebox") {
        int button = wxAtoi(params["button"]);
        if (CurrentSeqXmlFile != nullptr) {
            jukeboxPanel->PlayItem(button);
            return sendResponse("Played button " + std::to_string(button), "msg", 200, false);
        } else {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
     } else if (cmd == "jukeboxButtonTooltips" || cmd == "getJukeboxButtonTooltips") {
        if (CurrentSeqXmlFile != nullptr) {
            return sendResponse(jukeboxPanel->GetTooltipsJSON(), "tooltips", 200, true);
        } else {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
    } else if (cmd == "jukeboxButtonEffectPresent" || cmd == "getJukeboxButtonEffectPresent") {
        if (CurrentSeqXmlFile != nullptr) {
            return sendResponse(jukeboxPanel->GetEffectPresentJSON(), "effects", 200, true);
        } else {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
    } else if (cmd == "e131Tag" || cmd == "getE131Tag") {
        return sendResponse(E131Output::GetTag(), "tag", 200, false);
    } else if (cmd == "addEthernetController") {
        auto c = new ControllerEthernet(&_outputManager);
        //c->SetProtocol(params["protocol"]);
        c->SetIP(params["ip"]);
        c->SetId(1);
        c->EnsureUniqueId();
        c->SetName(params["name"]);
        auto const vendors = ControllerCaps::GetVendors(c->GetType());
        if (std::find(vendors.begin(), vendors.end(), params["vendor"]) != vendors.end()) {
            c->SetVendor(params["vendor"]);
            auto models = ControllerCaps::GetModels(c->GetType(), params["vendor"]);
            if (std::find(models.begin(), models.end(), params["model"]) != models.end()) {
                c->SetModel(params["model"]);
                auto variants = ControllerCaps::GetVariants(c->GetType(), params["vendor"], params["model"]);
                if (std::find(variants.begin(), variants.end(), params["variant"]) != variants.end()) {
                    c->SetVariant(params["variant"]);
                }
            }
        }
        
        _outputManager.AddController(c);
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_NETWORK_CHANGE, "Automation:ADDETHERNET");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_NETWORK_CHANNELSCHANGE, "Automation:ADDETHERNET");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_UPDATE_NETWORK_LIST, "Automation:ADDETHERNET", nullptr, c);
        _outputModelManager.AddLayoutTabWork(OutputModelManager::WORK_CALCULATE_START_CHANNELS, "Automation:ADDETHERNET");
        return sendResponse("Added Ethernet Controller", "msg", 200, false);
    
    } else if (cmd == "packageSequence") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
        auto const filename = PackageSequence(false);
        std::string response = wxString::Format("{\"msg\":\"Sequence Packaged.\",\"output\":\"%s\"}", JSONSafe(filename));
        return sendResponse(response, "", 200, true);
    } else if (cmd == "packageLogFiles") {
        auto const filename = PackageDebugFiles(false);
        std::string response = wxString::Format("{\"msg\":\"Log Files Packaged.\",\"output\":\"%s\"}", JSONSafe(filename));
        return sendResponse(response, "", 200, true);

    } else if (cmd == "resetHousePreview" || cmd == "resetModelPreview") {
        const bool house = cmd == "resetHousePreview";
        const std::string name = house ? "House Preview" : "Model Preview";
        ModelPreview* preview = house ? GetHousePreviewModelPreview() : _modelPreviewPanel;
        if (preview == nullptr) {
            return sendResponse("The " + name + " is not available.", "msg", 503, false);
        }
        preview->Reset();
        preview->Refresh();
        preview->Update();
        return sendResponse(name + " reset.", "msg", 200, false);
    } else if (cmd == "exportVideoPreview") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }

        auto filename = params["filename"];
        if (filename == "" || filename == "null") {
            filename = CurrentDir + wxFileName::GetPathSeparator() + CurrentSeqXmlFile->GetName() + ".mp4";
        }
        ObtainAccessToURL(filename, true);
        // A path need not be valid UTF-8; dump() would throw on it.
        auto reply = [&sendResponse](const nlohmann::json& j, int code) {
            return sendResponse(j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace), "", code, true);
        };
        // -1 = not given (the House Preview's current size); 0 = out of the export dialog's range.
        // A JSON or Lua number can arrive as "1920.000000".
        auto readSize = [](const std::string& v, long maxSize) {
            if (v.empty() || v == "null") {
                return -1;
            }
            char* endp = nullptr;
            const long n = std::strtol(v.c_str(), &endp, 10);
            const char* rest = endp;
            if (endp != v.c_str() && *rest == '.') {
                for (++rest; *rest == '0'; ++rest) {}
            }
            return (endp != v.c_str() && *rest == '\0' && n >= 16 && n <= maxSize) ? (int)n : 0;
        };
        const int width = readSize(params["width"], 7680);
        const int height = readSize(params["height"], 4320);
        if (width == 0 || height == 0 || (width < 0) != (height < 0)) {
            return reply({ { "msg", "Give both 'width' (16 to 7680) and 'height' (16 to 4320) in whole pixels, as in the export dialog, or neither." } }, 400);
        }
        if (_seqData.NumFrames() == 0) {
            return reply({ { "msg", "The sequence has no frames to export." } }, 503);
        }
        std::string error;
        auto const range = ResolveExportFrameRange(params["start"], params["end"], (int)_seqData.FrameTime(), (int)_seqData.NumFrames(), error);
        if (!range) {
            return reply({ { "msg", error } }, 400);
        }
        auto const wholeLayout = ReadExportFlag(params["wholeLayout"], "wholeLayout", error);
        if (!wholeLayout) {
            return reply({ { "msg", error } }, 400);
        }
        auto const limitedRange = ReadExportLimitedRange(params["range"], error);
        if (!limitedRange) {
            return reply({ { "msg", error } }, 400);
        }
        auto const look = ReadVideoShowcaseLook(params, error);
        if (!look) {
            return reply({ { "msg", error } }, 400);
        }
        auto const lightSize = ReadExportNumber(params["lightSize"], "lightSize", 0.5, 4.0, 1.0, error);
        if (!lightSize) {
            return reply({ { "msg", error } }, 400);
        }
        auto const brightness = ReadExportNumber(params["backgroundBrightness"], "backgroundBrightness", 0, 100, -1, error);
        if (!brightness) {
            return reply({ { "msg", error } }, 400);
        }
        if (ModelPreview* preview = GetHousePreviewModelPreview(); *brightness >= 0 && preview != nullptr && (preview->Is3D() || !preview->HasBackgroundImage())) {
            return reply({ { "msg", "'backgroundBrightness' needs the House Preview in 2D with a background image." } }, 400);
        }
        // The same request must give the same video whatever the size of the pane, so the
        // lights aren't matched to it.
        HousePreviewExportOptions options;
        options.width = width;
        options.height = height;
        options.limitedRange = *limitedRange;
        options.look = *look;
        options.lightScale = *lightSize;
        options.backgroundBrightness = (int)std::lround(*brightness);
        options.matchPaneLightSize = false;
        if (ExportVideoPreview(filename, width, height, range->startFrame, range->frameCount, &error, *wholeLayout, &options)) {
            const int frameMS = (int)_seqData.FrameTime();
            nlohmann::json response = { { "msg", "Export Video Preview." },
                                         { "output", filename },
                                         { "start", range->startFrame * frameMS },
                                         { "end", (range->startFrame + range->frameCount) * frameMS },
                                         { "frames", range->frameCount } };
            return reply(response, 200);
        }
        return reply({ { "msg", "Export Video Preview Failed: " + error } }, 503);
    } else if (cmd == "runScript") {
        auto filename = params["filename"];
        if (filename.empty() || filename == "null" || !FileExists(filename)) {
            return sendResponse("Invalid Script Path.", "msg", 503, false);
        }

        bool worked = false;
        if (::Lower(wxFileName(wxString::FromUTF8(filename)).GetExt().utf8_string()) == "py") {
            worked = PythonRunner(this).Run_Script(filename, nullptr);
        } else {
            worked = LuaRunner(this).Run_Script(filename, [](std::string const& m) {});
        }
        if (worked) {
            std::string response = "{\"msg\":\"Script Was Successful.\"}";
            return sendResponse(response, "", 200, true);
        }
        return sendResponse("Script Failed", "msg", 503, false);
    } else if (cmd == "cloneModelEffects") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
        auto target = params["target"];
        auto source = params["source"];
        auto erase = false;

        if (!params["eraseModel"].empty()) {
            erase = ReadBool(params["eraseModel"]);
        }
        bool worked = false;
        {
            SequenceEditCapture capture(_sequenceElements, "Clone Model Effects");
            worked = CloneXLightsEffects(target, source, _sequenceElements, erase);
        }
        mainSequencer->PanelEffectGrid->Refresh();
        std::string response = wxString::Format("{\"msg\":\"Model Effects Cloned.\",\"worked\":\"%s\"}", JSONSafe(toStr(worked)));
        return sendResponse(response, "", 200, true);
    } else if (cmd == "addEffect") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
        auto target = params["target"];
        auto effect = params["effect"];
        auto settings = params["settings"];
        auto palette = params["palette"];
        Element* to = _sequenceElements.GetElement(target);
        int startTime = 0;
        int endTime = CurrentSeqXmlFile->GetSequenceDurationMS();
        int layer = 0;

        if (!params["layer"].empty()) {
            layer = (int)std::strtol(params["layer"].c_str(), nullptr, 10);
        }
        if (!params["startTime"].empty()) {
            startTime = (int)std::strtol(params["startTime"].c_str(), nullptr, 10);
        }
        if (!params["endTime"].empty()) {
            endTime = (int)std::strtol(params["endTime"].c_str(), nullptr, 10);
        }

        if (to == nullptr) {
            return sendResponse("target element doesn't exists.", "msg", 503, false);
        }
        _sequenceElements.get_undo_mgr().CreateUndoStep();
        CommandExecutor& exec = _sequenceElements.GetCommandExecutor();
        while ((int)to->GetEffectLayerCount() < layer + 1) {
            exec.InsertLayer(to, (int)to->GetEffectLayerCount(), false);
        }
        // addEffect has always taken settings/palette in xLights' native
        // settings-map string format ("key=value,key2=value2"), passed straight
        // into AddEffect's constructor - existing scripts rely on that. The MCP
        // bridge and any other JSON-bodied caller instead send them as JSON
        // objects (see FlattenAutomationParams), which that constructor can't
        // parse. Detect which one we were given (JSON objects always start with
        // '{'; the native format never does) so both keep working: JSON goes
        // through the same JSON-aware setters setEffectSettings uses below,
        // the native format is passed through unchanged as before.
        auto isJsonObject = [](const std::string& s) {
            auto i = s.find_first_not_of(" \t\r\n");
            return i != std::string::npos && s[i] == '{';
        };
        bool settingsIsJson = isJsonObject(settings);
        bool paletteIsJson = isJsonObject(palette);
        auto valid = exec.AddEffect(to->GetEffectLayer(layer), effect,
                                    settingsIsJson ? "" : settings,
                                    paletteIsJson ? "" : palette,
                                    startTime, endTime, 0, false, false);
        if (valid != nullptr && ((!settings.empty() && settingsIsJson) || (!palette.empty() && paletteIsJson))) {
            exec.EditEffect(valid, [&](Effect& e) {
                if (!settings.empty() && settingsIsJson) {
                    e.SetSettings(settings, true, true);
                }
                if (!palette.empty() && paletteIsJson) {
                    e.SetColourOnlyPalette(palette, true);
                }
            }, false);
        }
        // As in the sequencer, unless the caller said what outline it wants.
        if (valid != nullptr) {
            const SettingsMap& given = std::as_const(*valid).GetSettings();
            if (given.FindValue("E_CHECKBOX_Faces_Outline") == nullptr && given.FindValue("E_CHOICE_Faces_UseState") == nullptr) {
                FacesEffect::ApplyStateOutline(exec, valid, AllModels[to->GetModelName()]);
            }
        }
        mainSequencer->PanelEffectGrid->Refresh();
        nlohmann::json res;
        res["msg"] = "Added Effects.";
        res["worked"] = toStr(valid != nullptr);
        if (valid != nullptr) {
            res["uid"] = SeqAuto::UidString(valid->GetUid());
            res["row"] = to->GetFullName();
            res["layer"] = layer;
            res["start"] = valid->GetStartTimeMS();
            res["end"] = valid->GetEndTimeMS();
            RenderCommandEvent event(to->GetModelName(), valid->GetStartTimeMS(), valid->GetEndTimeMS(), true, true);
            wxPostEvent(this, event);
        }
        return sendResponse(res.dump(), "", 200, true);
    } else if (cmd == "getModels") {
        std::string models;
        bool includeModels {true};
        bool includeGroups {true};
        auto sModels = params["models"];
        auto sGroups = params["groups"];
        includeModels = sModels != "false";
        includeGroups = sGroups != "false";
        for (auto m = (&AllModels)->begin(); m != (&AllModels)->end(); ++m) {
            if (m->second->GetDisplayAs() == DisplayAsType::ModelGroup && !includeGroups) {
                continue;
            }
            if (m->second->GetDisplayAs() != DisplayAsType::ModelGroup && !includeModels) {
                continue;
            }
            models += "\"" + JSONSafe(m->first) + "\",";
        }
        if (!models.empty()) {
            models.pop_back();//remove last comma
        }
        models = "[" + models + "]";
        return sendResponse(models, "models", 200, true);
        
    } else if (cmd == "deleteAllAliases") {
        std::string models;
        bool deleted = false;
        for (auto m = (&AllModels)->begin(); m != (&AllModels)->end(); ++m) {
            bool ret = m->second->DeleteAllAliases();
            if (ret) {
                models += (deleted ? ", " : "") + JSONSafe(m->first);
                deleted = deleted || ret;
            }
        }
        if (deleted) {
            MarkEffectsFileDirty();
            return sendResponse("\"" + models + "\"", "models", 200, true);
        } else {
        	return sendResponse("No aliases found to delete.", "msg", 503, false);
		}
    } else if (cmd == "getViews") {
        std::string views; 
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("No sequence open.", "msg", 503, false);
        }
        auto AllViews = GetViewsManager()->GetViews();
        for (auto it = AllViews.begin(); it != AllViews.end(); ++it) {
            views += "\"" + JSONSafe((*it)->GetName()) + "\",";            
        }
        if (!views.empty()) {
            views.pop_back(); // remove last comma
        }
        views = "[" + views + "]";
        return sendResponse(views, "views", 200, true);

    } else if (cmd == "makeMaster") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("No sequence open.", "msg", 503, false);
        }
        if (params["view"].empty()) {
            return sendResponse("No template view selected.", "msg", 504, false);
        }
        auto view = params["view"];

        displayElementsPanel->SelectView(view);

        // Click on the Make Master item
        displayElementsPanel->DoMakeMaster();
        std::string response = "{\"msg\":\"Master view updated.\"}";
        return sendResponse(response, "", 200, true);
    } else if (cmd == "getModel") {
        auto model = params["model"];
        auto m = AllModels.GetModel(model);
        if (nullptr == m) {
            return sendResponse("Unknown model.", "msg", 503, false);
        }
        auto json = m->GetAttributesAsJSON();
        return sendResponse(json, "model", 200, true);
        
    } else if (cmd == "getControllerIPs") {
        std::string ipAddresses;
        for (const auto& it : _outputManager.GetControllers()) {
            if (!it->GetIP().empty()) {
                ipAddresses += "\"" + JSONSafe(it->GetIP()) + "\",";
            }
        }
        if (!ipAddresses.empty()) {
            ipAddresses.pop_back();//remove last comma
        }
        ipAddresses = "[" + ipAddresses + "]";
        return sendResponse(ipAddresses, "controllers", 200, true);
    } else if (cmd == "getControllerPortMap") {
        auto ip = params["ip"];
        auto name = params["name"];
        Controller* controller {nullptr};
        if (!name.empty()) {
            controller = _outputManager.GetController(name);
        }
        if (!ip.empty()) {
            controller = _outputManager.GetControllerWithIP(ip);
        }
        if (controller == nullptr) {
            return sendResponse("Controller not found.", "msg", 503, false);
        }
        UDController cud(controller, &_outputManager, &AllModels, false);
        auto json = cud.ExportAsJSON();
        return sendResponse(json, "controllerportmap", 200, true);
    } else if (cmd == "getEffectIDs") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
        auto model = params["model"];
        Element* ele = _sequenceElements.GetElement(model);
        if (ele == nullptr) {
            return sendResponse("target element doesn't exists.", "msg", 503, false);
        }
        // "effects" holds position ids (valid until the layer changes);
        // "uids" the same effects' stable uids.
        nlohmann::json ids = nlohmann::json::array();
        nlohmann::json uids = nlohmann::json::array();
        for (size_t i = 0; i < ele->GetEffectLayerCount(); ++i) {
            nlohmann::json layerIds = nlohmann::json::array();
            nlohmann::json layerUids = nlohmann::json::array();
            for (auto* eff : ele->GetEffectLayer(i)->GetAllEffects()) {
                layerIds.push_back(std::to_string(eff->GetID()));
                layerUids.push_back(SeqAuto::UidString(eff->GetUid()));
            }
            ids.push_back(layerIds);
            uids.push_back(layerUids);
        }
        nlohmann::json res;
        res["effects"] = ids;
        res["uids"] = uids;
        return sendResponse(res.dump(), "", 200, true);
    } else if (cmd == "cleanupFileLocations") {

        bool res = CleanupRGBEffectsFileLocations();

        if (CurrentSeqXmlFile != nullptr) {
            res = res && CleanupSequenceFileLocations();
        }

        if (res) {
            std::string response = "{\"msg\":\"Cleanup file locations.\",\"worked\":\"true\"}";
            return sendResponse(response, "", 200, true);
        }
        else
        {
            return sendResponse("Cleanup file locations failed.", "msg", 503, false);
        }

    } else if (cmd == "getEffectSettings") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
        Element* ele = nullptr;
        Effect* eff = nullptr;
        if (!params["uid"].empty()) {
            // Stable uid (see getEffectIDs "uids"); model/layer/id is a position.
            FrameSeqAutomationHost host(*this);
            auto uid = SeqAuto::ParseUid(nlohmann::json(params["uid"]));
            SeqAuto::EffectRef ref = uid ? SeqAuto::FindEffect(host, *uid) : SeqAuto::EffectRef{};
            if (!ref) {
                return sendResponse("target effect doesn't exists.", "msg", 503, false);
            }
            ele = ref.row;
            eff = ref.effect;
        } else {
            int id = 0;
            int layer = 0;

            if (!params["id"].empty()) {
                id = (int)std::strtol(params["id"].c_str(), nullptr, 10);
            }
            if (!params["layer"].empty()) {
                layer = (int)std::strtol(params["layer"].c_str(), nullptr, 10);
            }
            auto const& model = params["model"];
            ele = _sequenceElements.GetElement(model);
            if (ele == nullptr) {
                return sendResponse("target element doesn't exists.", "msg", 503, false);
            }
            auto* lay = ele->GetEffectLayer(layer);
            if (lay == nullptr) {
                return sendResponse("target layer doesn't exists.", "msg", 503, false);
            }
            eff = lay->GetEffectFromID(id);
        }
        if (eff != nullptr) {

            std::string json = "{\"name\":\"" + eff->GetEffectName() + "\"" +
                                ",\"settings\":" + eff->GetSettingsAsJSON() +
                               ",\"palette\":" + eff->GetPaletteAsJSON() +
                               ",\"startTime\":" + std::to_string(eff->GetStartTimeMS()) +
                               ",\"endTime\":" + std::to_string(eff->GetEndTimeMS()) +
                                ",\"selected\":" + std::to_string(eff->GetSelected()) +
                               ",\"uid\":\"" + SeqAuto::UidString(eff->GetUid()) + "\"}";
            return sendResponse(json, "", 200, true);
        }
        return sendResponse("target effect doesn't exists.", "msg", 503, false);
    } else if (cmd == "setEffectSettings") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
        Element* ele = nullptr;
        Effect* eff = nullptr;
        if (!params["uid"].empty()) {
            // Stable uid (see getEffectIDs "uids"); model/layer/id is a position.
            FrameSeqAutomationHost host(*this);
            auto uid = SeqAuto::ParseUid(nlohmann::json(params["uid"]));
            SeqAuto::EffectRef ref = uid ? SeqAuto::FindEffect(host, *uid) : SeqAuto::EffectRef{};
            if (!ref) {
                return sendResponse("target effect doesn't exists.", "msg", 503, false);
            }
            ele = ref.row;
            eff = ref.effect;
        } else {
            int id = 0;
            int layer = 0;

            if (!params["id"].empty()) {
                id = (int)std::strtol(params["id"].c_str(), nullptr, 10);
            }
            if (!params["layer"].empty()) {
                layer = (int)std::strtol(params["layer"].c_str(), nullptr, 10);
            }
            auto const& model = params["model"];
            ele = _sequenceElements.GetElement(model);
            if (ele == nullptr) {
                return sendResponse("target element doesn't exists.", "msg", 503, false);
            }
            auto* lay = ele->GetEffectLayer(layer);
            if (lay == nullptr) {
                return sendResponse("target layer doesn't exists.", "msg", 503, false);
            }
            eff = lay->GetEffectFromID(id);
        }
        if (eff != nullptr) {

            int origStart = eff->GetStartTimeMS();
            int origEnd = eff->GetEndTimeMS();

            _sequenceElements.GetCommandExecutor().EditEffect(eff, [&](Effect& e) {
                if (!params["name"].empty()) {
                    e.SetEffectName(params["name"]);
                }
                if (!params["startTime"].empty()) {
                    e.SetStartTimeMS((int)std::strtol(params["startTime"].c_str(), nullptr, 10));
                }
                if (!params["endTime"].empty()) {
                    e.SetEndTimeMS((int)std::strtol(params["endTime"].c_str(), nullptr, 10));
                }
                if (!params["settings"].empty()) {
                    e.SetSettings(params["settings"], true , true);
                }
                if (!params["palette"].empty()) {
                    e.SetColourOnlyPalette(params["palette"], true);
                }
            }, false);
            RenderCommandEvent event(ele->GetModelName(), std::min(origStart, eff->GetStartTimeMS()),
                                      std::max(origEnd, eff->GetEndTimeMS()), true, true);
            wxPostEvent(this, event);
            mainSequencer->PanelEffectGrid->Refresh();
            mainSequencer->SelectEffect(eff);
            std::string response = wxString::Format("{\"msg\":\"Set Effect Settings.\",\"worked\":\"%s\"}", JSONSafe(toStr(eff != nullptr)));
            return sendResponse(response, "", 200, true);
        }
        return sendResponse("target effect doesn't exists.", "msg", 503, false);
    } else if (cmd == "deleteEffect") {
        // Mirrors setEffectSettings' lookup pattern (model/layer/id).
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
        Element* ele = nullptr;
        Effect* eff = nullptr;
        if (!params["uid"].empty()) {
            // Stable uid (see getEffectIDs "uids"); model/layer/id is a position.
            FrameSeqAutomationHost host(*this);
            auto uid = SeqAuto::ParseUid(nlohmann::json(params["uid"]));
            SeqAuto::EffectRef ref = uid ? SeqAuto::FindEffect(host, *uid) : SeqAuto::EffectRef{};
            if (!ref) {
                return sendResponse("target effect doesn't exists.", "msg", 503, false);
            }
            ele = ref.row;
            eff = ref.effect;
        } else {
            int id = 0;
            int layer = 0;

            if (!params["id"].empty()) {
                id = (int)std::strtol(params["id"].c_str(), nullptr, 10);
            }
            if (!params["layer"].empty()) {
                layer = (int)std::strtol(params["layer"].c_str(), nullptr, 10);
            }
            auto const& model = params["model"];
            ele = _sequenceElements.GetElement(model);
            if (ele == nullptr) {
                return sendResponse("target element doesn't exists.", "msg", 503, false);
            }
            auto* lay = ele->GetEffectLayer(layer);
            if (lay == nullptr) {
                return sendResponse("target layer doesn't exists.", "msg", 503, false);
            }
            eff = lay->GetEffectFromID(id);
        }
        if (eff == nullptr) {
            return sendResponse("target effect doesn't exists.", "msg", 503, false);
        }
        if (eff->IsLocked()) {
            return sendResponse("target effect is locked.", "msg", 503, false);
        }
        std::string modelName = ele->GetModelName();
        int start = eff->GetStartTimeMS();
        int end = eff->GetEndTimeMS();
        _sequenceElements.GetCommandExecutor().DeleteEffect(eff);
        if (mainSequencer != nullptr && mainSequencer->PanelEffectGrid != nullptr) {
            mainSequencer->PanelEffectGrid->UnselectEffect();
        }
        RenderCommandEvent event(modelName, start, end, true, true);
        wxPostEvent(this, event);
        mainSequencer->PanelEffectGrid->Refresh();
        std::string response = "{\"msg\":\"Deleted Effect.\",\"worked\":\"true\"}";
        return sendResponse(response, "", 200, true);
    } else if (cmd == "importXLightsSequence") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
        auto filename = params["filename"];
        if (filename == "" || filename == "null"|| !wxFile::Exists(filename)) {
            return sendResponse("Import file not valid.", "msg", 503, false);
        }
        auto mapmethod = params["mapmethod"];
        if (mapmethod.empty()) mapmethod = "file";
        bool autoMap = (mapmethod == "auto") || (mapmethod == "both");
        auto importMediaParam = params["importmedia"];
        bool importMedia = importMediaParam.empty() ? true : ReadBool(importMediaParam);
        auto mapname = params["mapfile"];
        if (mapmethod != "auto") {
            if (mapname == "" || mapname == "null" || !wxFile::Exists(mapname)) {
                return sendResponse("Mapping File not valid.", "msg", 503, false);
            }
        }
        // Never prompt from automation: a modal here runs a nested event loop
        // that services further automation requests mid-import.
        seqmedia::VideoConversionResult conv;
        ImportXLightsAutomation report;
        report.videos = &conv;
        {
            SequenceEditCapture capture(_sequenceElements, "Import Effects");
            if (!ImportXLights(wxFileName(filename), mapname, autoMap, importMedia, &report)) {
                return sendResponse(report.error.empty() ? "Import failed." : report.error, "msg", 503, false);
            }
            SequenceFile::LoadEffectFiles(GetSequenceElements(), this);
        }

        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(this, eventRowHeaderChanged);
        mainSequencer->PanelEffectGrid->Refresh();

        nlohmann::json res;
        res["msg"] = "Imported XLights Sequence.";
        res["worked"] = "true";
        if (!report.warnings.empty()) {
            res["warnings"] = report.warnings;
        }
        if (conv.attempted > 0 || conv.gifEffectsConverted > 0) {
            res["videosattempted"] = conv.attempted;
            res["videosconverted"] = conv.converted;
            res["videoeffectsupdated"] = conv.effectsUpdated;
            res["gifeffectsconverted"] = conv.gifEffectsConverted;
            if (!conv.failures.empty()) res["videofailures"] = conv.failures;
        }
        return sendResponse(res.dump(), "", 200, true);
    } else if (cmd == "importS5Sequence") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
        auto filename = params["filename"];
        if (filename == "" || filename == "null") {
            return sendResponse("Import file not valid.", "msg", 503, false);
        }
        ObtainAccessToURL(filename);
        if (!wxFile::Exists(filename)) {
            return sendResponse("Import file not valid.", "msg", 503, false);
        }
        auto mapmethod = params["mapmethod"];
        if (mapmethod.empty()) mapmethod = "file";
        bool autoMap = (mapmethod == "auto") || (mapmethod == "both");
        auto mapname = params["mapfile"];
        if (mapmethod != "auto") {
            if (mapname == "" || mapname == "null") {
                return sendResponse("Mapping File not valid.", "msg", 503, false);
            }
            ObtainAccessToURL(mapname);
            if (!wxFile::Exists(mapname)) {
                return sendResponse("Mapping File not valid.", "msg", 503, false);
            }
        } else {
            mapname = "";
        }
        std::optional<int> timeAdjust;
        auto adjust = params["timeadjust"];
        if (!adjust.empty() && adjust != "null") {
            timeAdjust = (int)std::strtol(adjust.c_str(), nullptr, 10);
        }
        pugi::xml_document doc;
        if (!doc.load_file(filename.c_str())) {
            return sendResponse("Could not read the LOR sequence.", "msg", 503, false);
        }
        {
            SequenceEditCapture capture(_sequenceElements, "Import Effects");
            if (!ImportS5(doc, wxFileName(filename), mapname, autoMap, timeAdjust)) {
                return sendResponse("Import failed.", "msg", 503, false);
            }
        }

        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(this, eventRowHeaderChanged);
        mainSequencer->PanelEffectGrid->Refresh();

        std::string response = "{\"msg\":\"Imported LOR Sequence.\",\"worked\":\"true\"}";
        return sendResponse(response, "", 200, true);
    } else if (cmd == "importSuperStar") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
        auto filename = params["filename"];
        if (filename == "" || filename == "null") {
            return sendResponse("Import file not valid.", "msg", 503, false);
        }
        ObtainAccessToURL(filename);
        if (!wxFile::Exists(filename)) {
            return sendResponse("Import file not valid.", "msg", 503, false);
        }
        auto const& modelName = params["model"];
        Element* target = FindModelOrSubModelElement(modelName);
        if (target == nullptr) {
            return sendResponse("Target model not found.", "msg", 503, false);
        }

        SuperStar::Options opt;
        auto readInt = [&params](const std::string& key, int& out) {
            auto const& v = params[key];
            if (!v.empty() && v != "null") out = (int)std::strtol(v.c_str(), nullptr, 10);
        };
        readInt("xsize", opt.xSize);
        readInt("ysize", opt.ySize);
        readInt("xoffset", opt.xOffset);
        readInt("yoffset", opt.yOffset);
        readInt("timeadjust", opt.timingOffsetMs);
        auto resize = ::Lower(params["imageresize"]);
        if (resize.empty()) {
        } else if (resize == "none") {
            opt.imageResize = SuperStar::ImageResize::None;
        } else if (resize == "exactwidth") {
            opt.imageResize = SuperStar::ImageResize::ExactWidth;
        } else if (resize == "exactheight") {
            opt.imageResize = SuperStar::ImageResize::ExactHeight;
        } else if (resize == "exactwidthorheight") {
            opt.imageResize = SuperStar::ImageResize::ExactWidthOrHeight;
        } else if (resize == "all") {
            opt.imageResize = SuperStar::ImageResize::All;
        } else {
            return sendResponse("Unknown imageresize.", "msg", 503, false);
        }
        auto const& blend = params["layerblend"];
        if (!blend.empty()) {
            if (blend != "2 reveals 1" && blend != "Normal" && blend != "Average") {
                return sendResponse("Unknown layerblend.", "msg", 503, false);
            }
            opt.layerBlend = blend;
        }
        opt.imageGroupPrefix = params["imageprefix"];

        int cleared = 0;
        int mediaRemoved = 0;
        {
            SequenceEditCapture capture(_sequenceElements, "Import Effects");
            if (ReadBool(params["replace"])) {
                cleared = ClearElementEffects(target, false);
                mediaRemoved = _sequenceElements.RemoveUnreferencedMedia();
            }

            std::string err;
            if (!ImportSuperStar(wxFileName(filename), modelName, opt, nullptr, err)) {
                return sendResponse(err.empty() ? std::string("Import failed.") : err, "msg", 503, false);
            }
            SequenceFile::LoadEffectFiles(GetSequenceElements(), this);
        }
        _sequenceElements.IncrementChangeCount(nullptr);

        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(this, eventRowHeaderChanged);
        mainSequencer->PanelEffectGrid->Refresh();

        std::string response = "{\"msg\":\"Imported SuperStar Sequence.\",\"worked\":\"true\",\"effectsCleared\":" +
                               std::to_string(cleared) + ",\"mediaRemoved\":" + std::to_string(mediaRemoved) +
                               ",\"layers\":" + std::to_string(target->GetEffectLayerCount()) + "}";
        return sendResponse(response, "", 200, true);
    } else if (cmd == "clearModelEffects") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
        Element* target = FindModelOrSubModelElement(params["model"]);
        if (target == nullptr) {
            return sendResponse("Target model not found.", "msg", 503, false);
        }
        int cleared = ClearElementEffects(target, ReadBool(params["submodels"]));
        int mediaRemoved = 0;
        if (params["removemedia"].empty() || ReadBool(params["removemedia"])) {
            mediaRemoved = _sequenceElements.RemoveUnreferencedMedia();
        }
        _sequenceElements.IncrementChangeCount(nullptr);

        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(this, eventRowHeaderChanged);
        mainSequencer->PanelEffectGrid->Refresh();

        std::string response = "{\"msg\":\"Cleared Effects.\",\"worked\":\"true\",\"effectsCleared\":" +
                               std::to_string(cleared) + ",\"mediaRemoved\":" + std::to_string(mediaRemoved) + "}";
        return sendResponse(response, "", 200, true);
    } else if (cmd == "removeUnusedMedia") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
        int removed = _sequenceElements.RemoveUnreferencedMedia();
        if (removed > 0) {
            _sequenceElements.IncrementChangeCount(nullptr);
        }
        std::string response = "{\"msg\":\"Removed Unused Media.\",\"worked\":\"true\",\"removed\":" + std::to_string(removed) + "}";
        return sendResponse(response, "", 200, true);
    } else if (cmd == "listSequences") {
        auto folder = params["folder"];
        if (folder.empty() || !wxDir::Exists(folder)) {
            return sendResponse("Folder does not exist.", "msg", 503, false);
        }
        // Single pass with explicit extension check avoids Windows 8.3 short-name
        // wildcard ambiguity where "*.xsq" also matches "*.xsqz" files.
        // std::map gives deduplication (by full path) and alphabetical order for free.
        static const std::set<std::string> validExts = {"xsq", "xsqz", "zip", "piz"};
        std::map<std::string, wxFileName> sortedFiles;
        wxDir dir(folder);
        if (dir.IsOpened()) {
            wxString filename;
            bool cont = dir.GetFirst(&filename, wxEmptyString, wxDIR_FILES);
            while (cont) {
                wxFileName fn(folder, filename);
                std::string ext = ToStdString(fn.GetExt().Lower());
                if (validExts.count(ext)) {
                    sortedFiles[ToStdString(fn.GetFullPath())] = fn;
                }
                cont = dir.GetNext(&filename);
            }
        }
        nlohmann::json arr = nlohmann::json::array();
        for (auto const& [path, fn] : sortedFiles) {
            nlohmann::json entry;
            entry["name"] = ToStdString(fn.GetName());
            entry["path"] = path;
            entry["type"] = (fn.GetExt().Lower() == "xsq") ? "sequence" : "package";
            arr.push_back(entry);
        }
        nlohmann::json resp;
        resp["sequences"] = arr;
        return sendResponse(resp.dump(), "", 200, true);
    } else if (cmd == "getSequenceInfo") {
        auto filename = params["filename"];
        if (filename.empty() || !wxFile::Exists(filename)) {
            return sendResponse("File not found.", "msg", 503, false);
        }
        SequencePackage xsqPkg(std::filesystem::path(ToStdString(wxString(filename))),
                               GetShowDirectory(), "", &AllModels);
        if (xsqPkg.IsPkg()) {
            xsqPkg.Extract();
        } else {
            xsqPkg.FindRGBEffectsFile();
        }
        if (!xsqPkg.IsValid()) {
            return sendResponse("Not a valid sequence or package.", "msg", 503, false);
        }
        SequenceFile xlf(xsqPkg.GetXsqFile().string());
        auto importDoc = xlf.Open(GetShowDirectory(), false, xsqPkg.GetXsqFile().string());
        if (!importDoc) {
            return sendResponse("Failed to open sequence file.", "msg", 503, false);
        }
        wxFileName fn(filename);
        nlohmann::json info;
        info["name"] = ToStdString(fn.GetName());
        info["duration"] = xlf.GetSequenceDurationMS();
        info["frameRate"] = xlf.GetFrequency();
        info["mediaFile"] = xlf.GetMediaFile();
        return sendResponse(info.dump(), "", 200, true);
    } else if (cmd == "setModelProperty") {
        auto model = params["model"];
        auto m = AllModels.GetModel(model);
        if (nullptr == m) {
            return sendResponse("Unknown model.", "msg", 503, false);
        }
        auto propKey = params["key"];
        auto propData = params["data"];
        if (propKey.empty() || propData.empty()) {
            return sendResponse("Key or Data was empty.", "msg", 503, false);
        }
        layoutPanel->SelectModel(model);
        wxPropertyGridEvent event2;
        auto* grid = layoutPanel->GetPropertyEditor();
        event2.SetPropertyGrid(grid);

        // Choice-backed properties (e.g. "Controller", a wxEnumProperty) have
        // their change handlers read event.GetValue().GetInteger() - the
        // selected choice's index, not its label text. A synthetic
        // wxStringProperty carrying the label as a plain string variant
        // silently resolves to index 0 there (GetInteger() is just GetLong(),
        // which parses "3" fine but a non-numeric label like "Ethernet_" as
        // 0), clearing the property instead of setting it. Look up the live
        // property so choice-backed ones can be resolved to their index.
        // GetLong()'s numeric-string leniency means an old script passing the
        // index directly (e.g. "3") already worked before this fix, so accept
        // both a label and a numeric index here, not just the label.
        wxPGProperty* liveProp = grid != nullptr ? grid->GetPropertyByName(propKey) : nullptr;
        wxStringProperty wsp("Model", propKey, propData);
        wxVariant value;
        if (liveProp != nullptr && liveProp->GetChoices().GetCount() > 0) {
            int idx = liveProp->GetChoices().Index(propData);
            if (idx == wxNOT_FOUND) {
                char* end = nullptr;
                long asIndex = std::strtol(propData.c_str(), &end, 10);
                if (end != propData.c_str() && *end == '\0' && asIndex >= 0 &&
                    (unsigned long)asIndex < liveProp->GetChoices().GetCount()) {
                    idx = (int)asIndex;
                } else {
                    return sendResponse("Unknown choice '" + propData + "' for property '" + propKey + "'.", "msg", 503, false);
                }
            }
            event2.SetProperty(liveProp);
            value = wxVariant((long)idx);
        } else {
            event2.SetProperty(&wsp);
            value = wxVariant(propData);
        }
        event2.SetPropertyValue(value);
        layoutPanel->OnPropertyGridChange(event2);
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "Automation:setModelProperty");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "Automation:setModelProperty");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID, "Automation:setModelProperty");
        std::string response = wxString::Format("{\"msg\":\"Set Model Property.\",\"worked\":\"%s\"}", JSONSafe(toStr(m != nullptr)));
        return sendResponse(response, "", 200, true);
    } else if (cmd == "getFseqDirectory") {
        return sendResponse(GetFseqDirectory(), "folder", 200, false);
    } else if (cmd == "getMedia") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
        auto& media = _sequenceElements.GetSequenceMedia();
        std::optional<MediaType> onlyType;
        if (!params["type"].empty() && params["type"] != "null") {
            onlyType = MediaTypeFromName(params["type"]);
            if (!onlyType) {
                return sendResponse("Unknown media type '" + params["type"] + "'.", "msg", 503, false);
            }
        }
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& [path, type] : media.GetAllMediaPaths()) {
            if (onlyType && type != *onlyType) continue;
            auto entry = LookupMediaEntry(media, path, type);
            if (!entry) continue;
            nlohmann::json j;
            j["path"] = path;
            j["type"] = MediaTypeName(type);
            j["embedded"] = entry->IsEmbedded();
            j["embeddable"] = entry->IsEmbeddable();
            j["used"] = entry->IsUsed() || entry->IsUsedByMetadata();
            if (type == MediaType::Image) {
                auto img = std::static_pointer_cast<ImageCacheEntry>(entry);
                j["width"] = img->GetImageWidth();
                j["height"] = img->GetImageHeight();
                j["frames"] = img->GetImageCount();
            }
            arr.push_back(j);
        }
        nlohmann::json res;
        res["media"] = arr;
        return sendResponse(res.dump(), "", 200, true);
    } else if (cmd == "getMediaIssues" || cmd == "convertMedia") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
        // Same inputs the open-sequence compatibility warning uses.
        auto issues = MediaCompatibility::CheckSequenceMedia(
            CurrentSeqXmlFile->GetMediaFile(),
            _sequenceElements.GetSequenceMedia().GetVideoFilePaths());

        if (cmd == "getMediaIssues") {
            nlohmann::json arr = nlohmann::json::array();
            for (const auto& i : issues) {
                nlohmann::json j;
                j["path"] = i.filePath;
                j["reason"] = i.reason;
                j["type"] = i.isVideo ? "video" : "audio";
                j["canconvert"] = i.isVideo && i.canConvert();
                j["animatedgif"] = i.isAnimatedGif();
                arr.push_back(j);
            }
            nlohmann::json res;
            res["issues"] = arr;
            return sendResponse(res.dump(), "", 200, true);
        }

        auto result = seqmedia::ConvertIncompatibleVideos(_sequenceElements, issues);
        if (result.effectsUpdated > 0 || result.gifEffectsConverted > 0) {
            _sequenceElements.IncrementChangeCount(nullptr);
            if (mainSequencer != nullptr && mainSequencer->PanelEffectGrid != nullptr) {
                mainSequencer->PanelEffectGrid->ForceRefresh();
            }
        }
        nlohmann::json res;
        res["msg"] = wxString::Format("Converted %d of %d file(s). %d video effect(s) updated.",
                                      result.converted, result.attempted, result.effectsUpdated).ToStdString();
        res["attempted"] = result.attempted;
        res["converted"] = result.converted;
        res["effectsupdated"] = result.effectsUpdated;
        res["gifeffectsconverted"] = result.gifEffectsConverted;
        if (!result.failures.empty()) res["failed"] = result.failures;
        return sendResponse(res.dump(), "", result.failures.empty() ? 200 : 503, true);
    } else if (cmd == "embedMedia" || cmd == "extractMedia") {
        if (CurrentSeqXmlFile == nullptr) {
            return sendResponse("Sequence not open.", "msg", 503, false);
        }
        const bool embed = (cmd == "embedMedia");
        auto& media = _sequenceElements.GetSequenceMedia();

        std::optional<MediaType> onlyType;
        if (!params["type"].empty() && params["type"] != "null") {
            onlyType = MediaTypeFromName(params["type"]);
            if (!onlyType) {
                return sendResponse("Unknown media type '" + params["type"] + "'.", "msg", 503, false);
            }
        }
        const std::string file = (params["file"] == "null") ? "" : params["file"];
        if (!file.empty() && !media.HasMedia(file)) {
            return sendResponse("Media '" + file + "' is not referenced by this sequence.", "msg", 503, false);
        }

        // Extract needs somewhere to write the bytes back to. Default to
        // wherever the stored path resolves today so the effect keeps working
        // without a reference rewrite.
        std::string destDir = (params["dir"] == "null") ? "" : params["dir"];
        if (!embed && !destDir.empty()) {
            if (!IsInShowOrMediaFolder(destDir)) {
                return sendResponse("Extract directory must be inside the show or a media folder.", "msg", 503, false);
            }
            ObtainAccessToURL(destDir, true);
        }

        int changed = 0;
        int relativized = 0;
        std::vector<std::string> failures;
        ScopedCommandBatch undoStep(_sequenceElements, embed ? "Embed Media" : "Extract Media");
        for (const auto& [path, type] : media.GetAllMediaPaths()) {
            if (!file.empty() && path != file) continue;
            if (onlyType && type != *onlyType) continue;
            auto entry = LookupMediaEntry(media, path, type);
            if (!entry) continue;

            if (embed) {
                const bool already = entry->IsEmbedded();
                if (!already) {
                    // Embed only flips a flag - the base64 payload comes from
                    // the load. An entry the render never touched is still
                    // undecoded here, and embedding it would write an <Image>
                    // with no data.
                    if (!entry->isLoaded()) entry->Load();
                    if (!entry->IsEmbeddable()) {
                        if (!file.empty()) failures.push_back(path);
                        continue;
                    }
                }
                // Embedded bytes live in the document, so an absolute path only
                // pins the sequence to one machine - store it show/media
                // relative. Done for already-embedded entries too: a -1.png
                // frame series arrives from AddAnimatedImage pre-embedded under
                // whatever path the effect held, and would otherwise keep it.
                const std::string key = _sequenceElements.MakeMediaPathRelative(path);
                if (already) {
                    if (key != path) ++relativized;
                    continue;
                }
                if (!SeqMediaEdits::Embed(_sequenceElements, key)) {
                    if (!file.empty()) failures.push_back(path);
                    continue;
                }
                if (key != path) ++relativized;
                ++changed;
            } else {
                if (!entry->IsEmbedded()) continue;
                std::string dest;
                if (!destDir.empty()) {
                    dest = (std::filesystem::path(destDir) / std::filesystem::path(path).filename()).string();
                } else {
                    dest = FileUtils::FixFile("", path);
                    if (dest.empty()) dest = entry->GetFilePath();
                }
                if (dest.empty()) { failures.push_back(path); continue; }
                std::string finalPath;
                if (dest != path) {
                    const std::string rel = MakeRelativePath(dest);
                    finalPath = rel.empty() ? dest : rel;
                }
                if (!SeqMediaEdits::Extract(_sequenceElements, path, dest, finalPath)) {
                    failures.push_back(path);
                    continue;
                }
                ++changed;
            }
        }

        if (changed > 0 || relativized > 0) {
            _sequenceElements.IncrementChangeCount(nullptr);
            if (mainSequencer != nullptr && mainSequencer->PanelEffectGrid != nullptr) {
                mainSequencer->PanelEffectGrid->Refresh();
            }
        }
        nlohmann::json res;
        res["msg"] = (embed ? "Embedded " : "Extracted ") + std::to_string(changed) + " media file(s).";
        res["count"] = changed;
        if (embed) res["maderelative"] = relativized;
        if (!failures.empty()) res["failed"] = failures;
        return sendResponse(res.dump(), "", failures.empty() ? 200 : 503, true);
    }
    return false;
}


static void AddAutomationCors(HttpResponse& resp, const std::string& origin) {
    if (!origin.empty()) {
        resp.AddHeader("access-control-allow-origin", origin);
        resp.AddHeader("vary", "Origin");
    }
}

std::string xLightsFrame::AutomationCorsOrigin(const std::map<std::string, std::string>& params, const std::string& cmd) {
    if (AutomationApprovalFromInt(_automationApproval) == AutomationApproval::Off) {
        return "*";
    }
    const AutomationCaller caller = AutomationCallerFromParams(params);
    if (caller.origin.empty()) {
        return {}; // not a browser: CORS doesn't apply
    }
    // Answering these leaks nothing, and a page must read them to ask for approval.
    if (cmd == "OPTIONS" || cmd == "getVersion" || cmd == "requestEditSession" || cmd == "getEditSession") {
        return caller.origin;
    }
    DesktopAutomationConsent* consent = GetAutomationConsent();
    if (consent != nullptr && consent->Sessions().CallerHasAccess(caller.id, DesktopAutomationConsent::NowMS())) {
        return caller.origin;
    }
    return {};
}

bool xLightsFrame::ProcessHttpRequest(HttpConnection& connection, HttpRequest& request)
{
    wxString uri = request.URI();
    wxString params = "";

    if (uri.find('?') != std::string::npos) {
        params = uri.substr(uri.find('?') + 1);
        uri = uri.substr(0, uri.find('?'));
    }
    std::vector<std::string> paths;
    std::map<std::string, std::string> paramMap = ParseParams(params);

    if (uri[0] == '/') {
        uri = uri.substr(1);
    }
    while (uri.find('/') != std::string::npos) {
        wxString p = uri.substr(0, uri.find('/'));
        paths.push_back(wxURI::Unescape(p));
        uri = uri.substr(uri.find('/') + 1);
    }
    paths.push_back(wxURI::Unescape(uri));

    MarkAutomationCaller(paramMap, AutomationCallerOf(connection, request));

    if (request.Method() == "OPTIONS") {
        // A CORS preflight: it only asks whether the browser may send the
        // request, which is then judged on its own. Never run it as a command.
        HttpResponse resp(connection, request, HttpStatus::NoContent);
        const std::string origin = AutomationCorsOrigin(paramMap, "OPTIONS");
        if (!origin.empty()) {
            resp.AddHeader("access-control-allow-origin", origin);
        }
        resp.AddHeader("access-control-allow-methods", "GET, POST, OPTIONS");
        resp.AddHeader("access-control-allow-headers", "Content-Type, MCP-Protocol-Version, Mcp-Method, Mcp-Name");
        resp.AddHeader("vary", "Origin");
        resp.MakeFromText("", MIME_TEXT);
        connection.SendResponse(resp);
        return true;
    }
    if (paths[0] == "mcp") {
        return ProcessMCPRequest(connection, request);
    }

    wxString accept = request["Accept"];
    const bool xlDoRequest = paths[0] == "xlDoAutomation";
    if (xlDoRequest) {
        paths.clear();
        params.clear();
        accept = MIME_JSON;

        try {
            nlohmann::json val = nlohmann::json::parse(std::string(request.Data().utf8_str()));
            if (!val.contains("cmd")) {
                HttpResponse resp(connection, request, (HttpStatus::HttpStatusCode)503);
                AddAutomationCors(resp, AutomationCorsOrigin(paramMap, ""));
                resp.MakeFromText("{\"res\":503,\"msg\":\"Missing cmd.\"}", MIME_JSON);
                connection.SendResponse(resp);
                return true;
            } else {
                paths.push_back(val["cmd"].get<std::string>());
                FlattenAutomationParams(val, paramMap);

                if (paramMap.empty()) {
                    paramMap["_METHOD"] = "GET";
                } else {
                    paramMap["_METHOD"] = "POST";
                }
                paramMap["_JSON"] = val.dump();
            }
        } catch (const std::exception& ex) {
            // Answer here: falling through with no command made this look like
            // "No command". The usual parse failure is a Windows path written
            // with single backslashes, which JSON does not allow.
            spdlog::warn("xlDoAutomation: invalid request: {}", ex.what());
            nlohmann::json err;
            err["res"] = 503;
            std::string msg = std::string("Invalid JSON request: ") + ex.what();
            if (dynamic_cast<const nlohmann::json::parse_error*>(&ex) != nullptr) {
                msg += ". Backslashes in strings must be doubled (\"C:\\\\show\\\\file.xsq\") or replaced by /.";
            }
            err["msg"] = msg;
            HttpResponse resp(connection, request, (HttpStatus::HttpStatusCode)503);
            AddAutomationCors(resp, AutomationCorsOrigin(paramMap, ""));
            resp.MakeFromText(err.dump(), MIME_JSON);
            connection.SendResponse(resp);
            return true;
        }
    } else {
        paramMap["_METHOD"] = request.Method();
        if (request.Method() == "POST" || request.Method() == "PUT") {
            paramMap["_DATA"] = request.Data();
        }
    }

    bool answered = false;
    try {
        bool processed = ProcessAutomation(paths, paramMap, [&](const std::string& msg, const std::string& jsonKey, int responseCode, bool isJson) {
            
            HttpResponse resp(connection, request, (HttpStatus::HttpStatusCode)responseCode);
            AddAutomationCors(resp, AutomationCorsOrigin(paramMap, paths.empty() ? std::string() : paths[0]));
    
            if (accept == MIME_JSON) {
                if (isJson) {
                    if (jsonKey == "") {
                        resp.MakeFromText(msg, MIME_JSON);
                    } else {
                        wxString json = "{\"" + jsonKey + "\":" + msg + "}";
                        resp.MakeFromText(json, MIME_JSON);
                    }
                } else {
                    resp.MakeFromText(AutomationTextMemberJson(jsonKey, msg), MIME_JSON);
                }
            } else if (isJson) {
                resp.MakeFromText(msg, MIME_JSON);
            } else {
                resp.MakeFromText(msg, MIME_TEXT);
            }
            // The problem here is the connection may no longer be valid ... but i am not sure how to safely detect this
            // This means if the client suddenly disconnects then xLights crashes on the SendResponse call as connection and request objects have all been destroyed from under us with no way to know it has happened
            // adding this check helps but it still has a race condition
            answered = true;
            if (_automationServer != nullptr && _automationServer->IsConnectionValid(&connection)) {
                connection.SendResponse(resp);
                return true;
            } else {
                spdlog::warn("Automation did not send result because connection lost.");
            }
            return false;
        });
        // A POST nobody answers leaves the caller waiting out its whole timeout.
        if (!answered && xlDoRequest && _automationServer != nullptr && _automationServer->IsConnectionValid(&connection)) {
            const std::string cmd = paths.empty() ? std::string() : paths[0];
            const int code = processed ? 500 : 404;
            HttpResponse resp(connection, request, (HttpStatus::HttpStatusCode)code);
            AddAutomationCors(resp, AutomationCorsOrigin(paramMap, cmd));
            resp.MakeFromText(BuildAutomationResponseJson(code, "msg", processed ? "'" + cmd + "' finished without a reply." : "Unknown command: '" + cmd + "'.", false), MIME_JSON);
            connection.SendResponse(resp);
            return true;
        }
        return processed;
    } catch (const std::exception& ex) {
        // A request must never take the app down; a throw escaping this
        // handler would.
        spdlog::error("Automation request '{}' threw: {}", paths.empty() ? std::string() : paths[0], ex.what());
        if (answered || _automationServer == nullptr || !_automationServer->IsConnectionValid(&connection)) return true;
        nlohmann::json err;
        err["res"] = 500;
        err["msg"] = std::string("The request failed: ") + ex.what();
        HttpResponse resp(connection, request, HttpStatus::InternalServerError);
        AddAutomationCors(resp, AutomationCorsOrigin(paramMap, paths.empty() ? std::string() : paths[0]));
        resp.MakeFromText(AutomationJsonText(err), MIME_JSON);
        connection.SendResponse(resp);
        return true;
    }
}

void xLightsFrame::BeginAutomationRequest()
{
    ++_automationRequestsInFlight;
}

void xLightsFrame::EndAutomationRequest()
{
    if (--_automationRequestsInFlight == 0 && _automationRestartPending) {
        CallAfter([this]() {
            StartAutomationListener();
            ShowAutomationPortProblem();
        });
    }
}

void xLightsFrame::StartAutomationListener()
{
    ModalDialogs(); // counting starts before any request can arrive
    if (_automationRequestsInFlight > 0) {
        _automationRestartPending = true;
        return;
    }
    _automationRestartPending = false;

    if (_automationServer != nullptr) {
        _automationServer->Stop();
        delete _automationServer;
        _automationServer = nullptr;
    }

    _xFadePortInUse = ::OpenxFadePort(_xFadePort, [this](int xfp) { return OpenAutomationListener(xfp); });
}

bool xLightsFrame::OpenAutomationListener(int xfp)
{
    HttpServer *server = new HttpServer();
    HttpContext ctx;
    ctx.Port = ::GetxFadePort(xfp);
    ctx.LocalOnly = !_automationAllowNetwork;

    ctx.RequestHandler = HttpRequestFunction;
    ctx.MessageHandler = nullptr;

    // default error pages content
    ctx.ErrorPage400 = HTTP_ERROR_PAGE;
    ctx.ErrorPage404 = HTTP_ERROR_PAGE;

    if (!server->Start(ctx)) {
        spdlog::debug("xLights Automation could not listen on {}", ::GetxFadePort(xfp));
        delete server;
        return false;
    }
    spdlog::debug("xLights Automation listening on {}", ::GetxFadePort(xfp));
    _automationServer = server;
    return true;
}

std::string xLightsFrame::ProcessxlDoAutomation(const std::string& msg)
{
    std::vector<std::string> paths;
    std::map<std::string, std::string> paramMap;

    try
    {
        nlohmann::json val = nlohmann::json::parse(msg);
        if (!val.contains("cmd")) {
            return "{\"res\":504,\"msg\":\"Missing cmd.\"}";
        } else {
            paths.push_back(val["cmd"].get<std::string>());
            FlattenAutomationParams(val, paramMap);

            if (paramMap.empty()) {
                paramMap["_METHOD"] = "GET";
            } else {
                paramMap["_METHOD"] = "POST";
            }
            paramMap["_JSON"] = val.dump();
            paramMap["_INPROCESS"] = "1";

            std::string result;
            bool processed = ProcessAutomation(paths, paramMap, [&](const std::string &msg,
                                                                    const std::string &jsonKey,
                                                                    int responseCode,
                                                                    bool isJson) {
                result = BuildAutomationResponseJson(responseCode, jsonKey, msg, isJson);
                return true;
            });
            
            if (!processed) {
                auto cmd = val["cmd"].get<std::string>();
                return BuildAutomationResponseJson(404, "msg", "Unknown command: '" + cmd + "'.", false);
            }
            if (result.empty()) {
                return BuildAutomationResponseJson(500, "msg", "'" + paths[0] + "' finished without a reply.", false);
            }
            return result;
        }
    } catch (std::exception &)
    {}
    return "{\"res\":504,\"msg\":\"Error parsing request.\"}";
}
 
/*

            

 } else if (cmd == "runDiscovery") {
     return "{\"res\":504,\"msg\":\"Not implemented.\"}";
     // TODO
 } else if (cmd == "exportModel") {
     return "{\"res\":504,\"msg\":\"Not implemented.\"}";
     // TODO
     // pass in name of the file to write to ... pass back the name of the file written to
 } else if (cmd == "exportModelAsCustom") {
     return "{\"res\":504,\"msg\":\"Not implemented.\"}";
     // TODO
     // pass in name of the file to write to ... pass back the name of the file written to

            } else if (cmd == "shiftAllEffects") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
                // pass in number of MS
            } else if (cmd == "shiftSelectedEffects") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
            } else if (cmd == "unselectEffects") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
            } else if (cmd == "selectEffectsOnModel") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
            } else if (cmd == "selectAllEffectsOnAllModels") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO

            } else if (cmd == "turnOnOutputToLights") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
            } else if (cmd == "turnOffOutputToLights") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
            } else if (cmd == "playSequence") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
            } else if (cmd == "printLayout") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
            } else if (cmd == "printWiring") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
            } else if (cmd == "exportLayoutImage") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
            } else if (cmd == "exportWiringImage") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
            } else if (cmd == "cleanupFileLocations") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
            } else if (cmd == "hinksPixExport") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
            } else if (cmd == "purgeDownloadCache") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // MEDIUM PRIORITY
                // TODO
            } else if (cmd == "purgeRenderCache") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // MEDIUM PRIORITY
                // TODO
            } else if (cmd == "convertSequence") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
            } else if (cmd == "prepareAudio") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
            } else if (cmd == "resetToDefaults") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // MEDIUM PRIORITY
                // TODO
            } else if (cmd == "resetWindowLayout") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // MEDIUM PRIORITY
                // TODO
            } else if (cmd == "setAudioVolume") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
            } else if (cmd == "setAudioSpeed") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
            } else if (cmd == "gotoZoom") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
            } else if (cmd == "importSequence") {
                return "{\"res\":504,\"msg\":\"Not implemented.\"}";
                // TODO
             else {
                return wxString::Format("{\"res\":504,\"msg\":\"Unknown command: '%s'.\"}", cmd);
            }
        }
    } else {
        return "{\"res\":504,\"msg\":\"Error parsing request.\"}";
    }
}
*/

std::string xLightsFrame::AutomationUndoClientSteps(const std::string& client, int count) {
    FrameSeqAutomationHost host(*this);
    SeqAutomationResult r = UndoClientSteps(host, client, count);
    if (r.code == 200) {
        if (r.body.contains("stoppedAt") && r.body["stoppedAt"].is_string()) {
            return r.body["stoppedAt"].get<std::string>();
        }
        return std::string();
    }
    if (r.body.contains("msg") && r.body["msg"].is_string()) {
        return r.body["msg"].get<std::string>();
    }
    return "Those steps can't be undone.";
}
