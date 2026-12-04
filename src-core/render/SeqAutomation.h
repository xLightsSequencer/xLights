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
class PhonemeDictionary;
class SeqAutomationSessions;
struct EditSessionRequest;
namespace Collab {
struct SequenceChange;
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
};

const std::vector<SeqAutomationCommand>& SeqAutomationCommands();
const SeqAutomationCommand* FindSeqAutomationCommand(const std::string& name);

// Runs `name` if it is one of SeqAutomationCommands(); std::nullopt otherwise.
// `args` must be a JSON object (anything else is a 400).
std::optional<SeqAutomationResult> RunSeqAutomation(ISeqAutomationHost& host, const std::string& name, const nlohmann::json& args);

// JSON text for a reply. Names from the show can hold bytes that aren't UTF-8
// (an older file's labels); they become U+FFFD instead of throwing.
std::string AutomationJsonText(const nlohmann::json& j);
