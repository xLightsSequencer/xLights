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

// Automation commands that read and edit the open sequence (timing tracks,
// batched effect edits, layers, queries). They are wx-free so every host that
// owns an xLightsShowContext can serve them: the desktop's REST / xlDo / MCP /
// Lua automation, the headless context and the unit tests.
//
// Every edit goes through the sequence's CommandExecutor as one undo step, so
// it shows in the grid, is undoable and reaches a live collaboration session
// like any other local edit. Commands are all-or-nothing: a command that fails
// leaves the sequence and the undo stack as they were. The command reference
// for users is documentation/xlDo Commands.txt.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "nlohmann/json.hpp"

#include "AutomationCaller.h"

class xLightsShowContext;
class ModelManager;
class PhonemeDictionary;
class SeqAutomationSessions;
class SequenceElements;
struct EditSessionRequest;
namespace Collab {
struct SequenceChange;
struct LayoutFiles;
}
namespace pugi {
class xml_document;
}

class ISeqAutomationHost {
public:
    virtual ~ISeqAutomationHost() = default;

    virtual xLightsShowContext& Show() = 0;
    virtual bool HasOpenSequence() const = 0;
    virtual int SequenceDurationMS() const = 0;
    virtual std::string SequenceName() const { return {}; }
    virtual std::string SequenceFile() const { return {}; }
    virtual std::string SequenceMedia() const { return {}; }

    // Called after a command changed the sequence: redraw, render the dirty
    // range, and refresh the row list when rowsChanged.
    virtual void AfterEdit(bool rowsChanged) { (void)rowsChanged; }
    // Undo (or redo) one step the way the app's Undo menu does. The default
    // replays the sequence's UndoManager directly.
    virtual bool UndoRedo(bool redo);
    virtual PhonemeDictionary* Phonemes() { return nullptr; }
    // Joined to a collaboration session as a client: commands that add or
    // remove effects, layers or rows are refused (the host would re-issue the
    // ids).
    virtual bool IsCollabClient() const { return false; }

    // Consent (SeqAutomationConsent.h). When RequiresConsent(), every command
    // that edits needs "session": a token from an approved edit session.
    // Sessions() is the app's session table (nullptr: the host can't ask).
    virtual bool RequiresConsent() const { return false; }
    virtual SeqAutomationSessions* Sessions() { return nullptr; }
    // Show the user the request (without blocking; the client polls). False
    // when the host has no way to ask.
    virtual bool PromptForConsent(const EditSessionRequest& request) {
        (void)request;
        return false;
    }
    virtual int64_t NowMS() const;
    // Who sent the request (AutomationCaller): recorded on session requests so
    // the prompt can name it and its replies can be shared with it (CORS).
    void SetCaller(AutomationCaller caller) { _caller = std::move(caller); }
    const AutomationCaller& Caller() const { return _caller; }
    virtual std::string CallerId() const { return _caller.id; }
    virtual std::string CallerDescription() const { return _caller.description; }
    // The rows the request's edit session is limited to (empty: not limited),
    // set by RunSeqAutomation while the handler runs. For a command that
    // changes rows without a recorded command, which the session's watcher
    // can't see.
    const std::vector<std::string>& SessionRows() const { return _sessionRows; }
    void SetSessionRows(std::vector<std::string> rows) { _sessionRows = std::move(rows); }

    // After a command changed the sequence: the rows and time span it touched,
    // merged over the command, for a host that re-renders them itself.
    virtual void EditsApplied(const Collab::SequenceChange& change) { (void)change; }
    // Why the app can't take commands now (an operation in progress), or "".
    virtual std::string BusyReason() const { return {}; }
    // importSequence brought in these video files (inside its undo step).
    virtual void ImportedVideos(const std::vector<std::string>& files) { (void)files; }

    // ---- Layout (SeqAutomationLayout.cpp) ----
    // The layout files as memory holds them now (the text a save would
    // write). False: this app can't change its layout from automation.
    virtual bool SerializeLayout(Collab::LayoutFiles& out) { (void)out; return false; }
    // Only its networks file.
    virtual bool SerializeNetworks(std::string& out);
    // Only the record of the model or group `name`, under any root element,
    // exactly as SerializeLayout would write it. False when there is none, or
    // this app has no quicker way than writing out the whole layout: callers
    // use SerializeLayout then.
    virtual bool SerializeModelRecord(const std::string& name, pugi::xml_document& out) { (void)name; (void)out; return false; }
    // Brings memory from `current` (SerializeLayout now) to `target` like a
    // local layout edit: rebuilds only the records that differ, keeps the
    // open sequence (a renamed model's row is renamed), marks the layout
    // changed (unsaved), refreshes the layout UI and queues the re-render, so
    // a live-layout collaboration session proposes it like any local edit.
    // False with `why` when it can't now (rendering did not stop).
    virtual bool ApplyLayout(const Collab::LayoutFiles& current, const Collab::LayoutFiles& target, std::string& why) {
        (void)current; (void)target;
        why = "This app can't change its layout from automation.";
        return false;
    }
    // One step on the app's layout undo stack, shown to the user as `label`,
    // that takes back the change from `before` to `after` (LayoutUndoTarget,
    // then the same apply).
    virtual void PushLayoutUndo(const std::string& label, const Collab::LayoutFiles& before, const Collab::LayoutFiles& after) {
        (void)label; (void)before; (void)after;
    }
    // Why the layout can't be changed now ("" when it can): a collaboration
    // session without live layout locks it, or the user is in the middle of a
    // layout edit (a drag, an open layout editor).
    virtual std::string LayoutBusyReason() const { return {}; }
    // Writes the layout files the way the app's own Save Layout does. False
    // with `why` when it didn't (or the app can't).
    virtual bool SaveLayout(std::string& why) {
        why = "This app can't save its layout from automation.";
        return false;
    }
    // saveSequence, renderAll and lightsOn/lightsOff, done the way the app's
    // own UI does them. False with `why` when the app didn't (or can't).
    // `path` empty saves under the current name.
    // `writeFseq` false saves only the sequence file, whatever the app's settings say.
    // `why` after a save that worked is what it left out.
    virtual bool SaveSequence(const std::string& path, bool writeFseq, std::string& why) {
        (void)path;
        (void)writeFseq;
        why = "This app can't save the sequence from automation.";
        return false;
    }
    // `finished` false: the render goes on in the background.
    virtual bool RenderAll(bool highDefinition, bool& finished, std::string& why) {
        (void)highDefinition;
        finished = false;
        why = "This app can't render from automation.";
        return false;
    }
    // Whether the controller needs uploading again: ControllerUploadStatus::Token(),
    // "" when it can't be uploaded to or this app keeps no record of uploads.
    virtual std::string ControllerUploadStatusToken(const std::string& controllerName) { (void)controllerName; return {}; }
    // The last whole-sequence render was stopped or left something out, so the
    // rendered data has dark or stale parts.
    virtual bool LastFullRenderIncomplete() const { return false; }
    // Check Sequence as the app is set up: checks the user turned off, and the
    // render cache preference ("Disabled" / "Locked Only" / "Enabled").
    virtual bool IsCheckOptionDisabled(const std::string& option) const {
        (void)option;
        return false;
    }
    virtual std::string RenderCacheMode() const { return "Enabled"; }
    virtual bool SetOutputToLights(bool on, std::string& why) {
        (void)on;
        why = "This app can't control output to the lights from automation.";
        return false;
    }

protected:
    AutomationCaller _caller;
    std::vector<std::string> _sessionRows;
};

struct SeqAutomationResult {
    int code = 200;
    // A JSON object. RunSeqAutomation adds "worked" (code < 400) when missing.
    nlohmann::json body = nlohmann::json::object();
};

using SeqAutomationHandler = SeqAutomationResult (*)(ISeqAutomationHost& host, const nlohmann::json& args);

struct SeqAutomationCommand {
    std::string name;
    std::string description;  // one or two sentences, shown to MCP clients
    nlohmann::json inputSchema; // JSON Schema of the args object
    SeqAutomationHandler handler = nullptr;
    bool edits = false;           // changes the sequence
    bool structural = false;      // adds / removes effects, layers or rows (refused on a collab client)
    bool needsSequence = true;    // 503 when no sequence is open
    bool layout = false;          // changes the layout (needs a session that allows it)
    bool trustLocal = false;      // needs no session from a script or program on this computer (it only persists what memory holds)
};

const std::vector<SeqAutomationCommand>& SeqAutomationCommands();
const SeqAutomationCommand* FindSeqAutomationCommand(const std::string& name);

// Whether `cmd` (one of these, or an old-style command) has to be refused while
// a dialog is open in the app. The dialog's event loop serves requests, and the
// dialog can hold pointers into what the command replaces: the model it edits,
// a timing track, an effect.
bool AutomationNeedsDialogsClosed(const std::string& cmd, AutomationCaller::Kind caller);

// Runs `name` if it is one of SeqAutomationCommands(); std::nullopt otherwise.
// `args` must be a JSON object (anything else is a 400).
std::optional<SeqAutomationResult> RunSeqAutomation(ISeqAutomationHost& host, const std::string& name, const nlohmann::json& args);

// Takes back the newest `count` steps (0 or less: all of them) of the agent
// whose session token is `token`, newest first, wherever they are in the
// history: the step on top of the history is undone (so Redo brings it
// back), an older one is reverted as a new step. Stops, with 409 and
// "changedSince", at a step someone else has changed the same thing after.
// For the apps' "Claude is editing" panel, and undoAgentSteps.
SeqAutomationResult UndoAgentSteps(ISeqAutomationHost& host, const std::string& token, int count);
// The same for every session of `client` not taken off the list (the apps'
// agent bars show one row per client, however many sessions it used). Its
// own sessions' later changes don't count as someone else's.
SeqAutomationResult UndoClientSteps(ISeqAutomationHost& host, const std::string& client, int count);
// The agents and their steps, as getAgentActivity answers.
nlohmann::json AgentActivityJson(ISeqAutomationHost& host);

// ISeqAutomationHost::SerializeModelRecord for an app whose SerializeLayout
// writes out its models from memory.
bool SerializeModelInMemory(const ModelManager& models, const std::string& name, pugi::xml_document& out);

// What undoing an automation layout step should bring the layout to: `current`
// with the step (`before` -> `after`) taken back, keeping whatever changed
// since. False, with `why`, when it can't be taken back (a record the step
// removed has been added again).
bool LayoutUndoTarget(const Collab::LayoutFiles& before, const Collab::LayoutFiles& after, const Collab::LayoutFiles& current,
                      Collab::LayoutFiles& target, std::string& why);

// The models `current` has that `target` doesn't (applying `target` removes
// their sequence rows with no prompt and no sequence undo) and that carry
// effects in `seq` on the model, submodel or strand rows. Empty when taking
// the step back loses no effects.
std::vector<std::string> LayoutUndoModelsWithEffects(const Collab::LayoutFiles& current, const Collab::LayoutFiles& target, SequenceElements& seq);

// Whether the newSequence command's arguments can make a sequence, asked before
// the host closes the open one. False, with `why`, when they can't: with no
// audio there must be a length, or the app would have to ask for one.
bool CheckNewSequenceArgs(const std::string& mediaFile, int durationMS, std::string& why);
// Finds newSequence's audio, also asked before the open sequence is closed: the
// path as given or, as when a sequence is opened, a file of that name in the show
// and media folders. False, with `why`, when there is no such file.
bool ResolveNewSequenceMedia(const std::string& showDir, std::string& mediaFile, std::string& why);

// JSON text for a reply. Names from the show can hold bytes that aren't UTF-8
// (an older file's labels); they become U+FFFD instead of throwing.
std::string AutomationJsonText(const nlohmann::json& j);
