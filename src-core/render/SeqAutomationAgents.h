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

// What automation clients with an edit session ("agents", such as an AI
// assistant) have done to the open sequence, so the user can see them like a
// collaborator and take back only their changes.
//
// - Every step an agent's command records is kept with its inverse.
// - Undo and redo from the menu still work through the one shared history,
//   in order; the record follows them (a step undone there shows as undone).
// - UndoAgentSteps (SeqAutomation.h) takes back an agent's newest steps
//   wherever they are in the history. It refuses, as a live session's
//   per-user undo does, when someone else has changed the same thing since:
//   every change to the sequence (the user's edits, undo/redo, other
//   participants' commits) is recorded per item with who made it.
// - The apps show one row per client name (Clients), however many edit
//   sessions it used: an assistant may ask for a new one for each task.
//   UndoClientSteps (SeqAutomation.h) undoes across all of them, newest
//   first. Close takes a finished client off the list.
// - Presence: the rows and time span an agent's latest step touched, or what
//   it said it is working on (setAgentFocus).

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "CommandExecutor.h"
#include "UndoManager.h"
#include "../utils/Color.h"

class SequenceElements;
class SequenceCommand;

class SeqAutomationAgents : private ICommandObserver, private IUndoReplayListener {
public:
    struct Step {
        uint64_t id = 0;
        std::string label;
        int64_t timeMS = 0;
        bool undone = false;
        std::vector<std::string> rows; // top-level rows it touched
        int startMS = -1;              // time span it touched, -1 / -1: unknown
        int endMS = -1;
    };
    struct Agent {
        std::string token;
        std::string client;
        std::string purpose;
        xlColor colour;
        std::string message; // what it says it is doing (setAgentFocus)
        std::vector<std::string> focusRows;
        int focusStartMS = -1;
        int focusEndMS = -1;
        int64_t lastActivityMS = 0;
        bool closed = false;     // taken off the list (Close)
        std::vector<Step> steps; // oldest first
    };
    // One client name's sessions that aren't closed, as the agent bars show them.
    struct ClientRow {
        std::string client;
        xlColor colour;
        bool live = false;       // one of its sessions is still active
        std::string message;     // what its newest session says it is doing, or is for
        std::vector<Step> steps; // all of its sessions' steps, oldest first
    };
    // Who else changed what an undo would revert.
    struct Conflict {
        bool any = false;
        std::string by; // another agent's client name; empty: the user or a collaborator
    };

    SeqAutomationAgents() = default;
    ~SeqAutomationAgents() override;
    SeqAutomationAgents(const SeqAutomationAgents&) = delete;
    SeqAutomationAgents& operator=(const SeqAutomationAgents&) = delete;

    // Starts watching `seq` (idempotent). A different sequence file than the
    // one watched forgets everything first.
    void Attach(SequenceElements& seq, const std::string& sequenceFile);
    void Detach();
    // The sequence closed: forget every agent and step.
    void Reset();
    bool Attached() const { return _seq != nullptr; }

    // While alive, what the executor records is the agent's (`token`; an
    // empty token makes the scope a no-op). Steps are kept only if Finish(true)
    // runs; a failed command's steps (rolled back) are dropped.
    class Scope {
    public:
        Scope(SeqAutomationAgents& agents, const std::string& token, const std::string& client, const std::string& purpose, int64_t nowMS);
        ~Scope();
        void Finish(bool keep);
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;

    private:
        SeqAutomationAgents& _agents;
        bool _active = false;
        bool _finished = false;
    };

    void SetFocus(const std::string& token, const std::vector<std::string>& rows, int startMS, int endMS, const std::string& message, int64_t nowMS);

    const std::vector<Agent>& All() const { return _agents; }
    const Agent* Find(const std::string& token) const;

    // Clients with a live session or a step, in the order they first appeared.
    // `isLive(token)`: whether that edit session is still active.
    std::vector<ClientRow> Clients(const std::function<bool(const std::string&)>& isLive) const;
    // Takes the client's sessions off the list (SeqAutomationSessions::CloseAgentClient
    // checks none is live). Their steps stay in the undo history; the client-wide
    // undo no longer reaches them. A new session from the client starts a new row.
    void Close(const std::string& client);

    // ---- for UndoAgentSteps ----
    // The agent's newest step not undone, or 0.
    uint64_t NewestUndoable(const std::string& token) const;
    // The newest step not undone of the client's sessions that aren't closed, or 0.
    uint64_t NewestUndoableOfClient(const std::string& client) const;
    const Step* FindStep(uint64_t stepId) const;
    const Agent* OwnerOf(uint64_t stepId) const;
    // Whether undoing the step would overwrite or bring back something
    // another agent, the user or a collaborator changed after it. With
    // `clientWide`, the same client's other sessions that aren't closed count
    // as its own: undoing client-wide, newest first, has already taken back
    // their later steps.
    Conflict ConflictFor(uint64_t stepId, bool clientWide = false) const;
    // The step is the next one Undo would replay from the local history.
    bool IsTopOfHistory(uint64_t stepId) const;
    // A copy of what undoes the step.
    std::unique_ptr<SequenceCommand> InverseOf(uint64_t stepId) const;
    // Brackets applying InverseOf(stepId) through the executor: what it
    // records counts as the agent's, is tagged so menu undo / redo of it keeps
    // the record right, and marks the step undone when it succeeds.
    void BeginRevert(uint64_t stepId);
    void EndRevert(bool applied);

    // Any change to agents, steps or presence (the app updates its UI).
    std::function<void()> onChanged;

private:
    struct Touch {
        uint64_t stamp = 0;
        std::string author; // agent token; empty: the user or another participant
    };
    struct StepRecord {
        uint64_t id = 0;
        std::string token;
        uint64_t stamp = 0;
        std::unique_ptr<SequenceCommand> applied;
        std::unique_ptr<SequenceCommand> inverse;
    };
    struct TagInfo {
        uint64_t stepId = 0;
        bool revert = false; // the tagged history step is a revert of stepId
    };

    void OnCommandApplied(const SequenceCommand& applied, const SequenceCommand& inverse) override;
    void OnReplayApplied(const SequenceCommand& applied, const SequenceCommand& inverse, uint64_t stepTag) override;
    void OnStepReplayed(uint64_t stepTag, bool redo) override;

    // An external change (another participant's commit).
    class ExternalListener : public ICommandObserver {
    public:
        explicit ExternalListener(SeqAutomationAgents& a) : _a(a) {}
        void OnCommandApplied(const SequenceCommand& applied, const SequenceCommand& inverse) override;

    private:
        SeqAutomationAgents& _a;
    };

    void RecordTouches(const SequenceCommand& applied, const SequenceCommand& inverse, const std::string& author);
    Agent* FindMutable(const std::string& token);
    Step* FindStepMutable(uint64_t stepId);
    void SetUndone(uint64_t stepId, bool undone);
    void Changed() const {
        if (onChanged) onChanged();
    }

    SequenceElements* _seq = nullptr;
    std::string _sequenceFile;
    ExternalListener _external{ *this };
    std::vector<Agent> _agents;
    std::map<uint64_t, StepRecord> _records; // by step id
    std::map<std::string, Touch> _touch;     // by Collab item
    std::map<uint64_t, TagInfo> _tags;       // by history tag
    uint64_t _stamp = 0;
    uint64_t _nextId = 0;
    int _nextColour = 0;

    // The agent whose command is running, and the steps it has recorded.
    std::string _current;
    int64_t _currentNowMS = 0;
    std::vector<uint64_t> _pending;
    uint64_t _reverting = 0;
    bool _revertRecorded = false;
};
