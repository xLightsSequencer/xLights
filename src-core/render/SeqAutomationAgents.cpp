/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SeqAutomationAgents.h"

#include <algorithm>

#include "SequenceCommands.h"
#include "SequenceElements.h"
#include "collab/CollabCommandInfo.h"
#include "collab/CollabController.h"

namespace {
// Agents get colours from the end of the participants' palette, so the first
// one doesn't share the host's blue.
constexpr Collab::ParticipantId kAgentColourBase = 7;
} // namespace

SeqAutomationAgents::~SeqAutomationAgents() {
    Detach();
}

void SeqAutomationAgents::Attach(SequenceElements& seq, const std::string& sequenceFile) {
    if (_seq == &seq && _sequenceFile == sequenceFile) {
        return;
    }
    if (_sequenceFile != sequenceFile) {
        Reset();
    }
    Detach();
    _seq = &seq;
    _sequenceFile = sequenceFile;
    seq.GetCommandExecutor().AddObserver(this);
    seq.GetCommandExecutor().AddExternalListener(&_external);
    seq.get_undo_mgr().SetReplayListener(this);
}

void SeqAutomationAgents::Detach() {
    if (_seq == nullptr) {
        return;
    }
    _seq->GetCommandExecutor().RemoveObserver(this);
    _seq->GetCommandExecutor().RemoveExternalListener(&_external);
    if (_seq->get_undo_mgr().GetReplayListener() == this) {
        _seq->get_undo_mgr().SetReplayListener(nullptr);
    }
    _seq = nullptr;
}

void SeqAutomationAgents::Reset() {
    const bool any = !_agents.empty();
    Detach();
    _sequenceFile.clear();
    _agents.clear();
    _records.clear();
    _touch.clear();
    _tags.clear();
    _pending.clear();
    _current.clear();
    _reverting = 0;
    _nextColour = 0;
    if (any) {
        Changed();
    }
}

// ---- Scope ----------------------------------------------------------------

SeqAutomationAgents::Scope::Scope(SeqAutomationAgents& agents, const std::string& token, const std::string& client, const std::string& purpose,
                                  int64_t nowMS) :
    _agents(agents) {
    if (token.empty() || _agents._seq == nullptr || !_agents._current.empty()) {
        return;
    }
    _active = true;
    _agents._current = token;
    _agents._currentNowMS = nowMS;
    _agents._pending.clear();
    if (Agent* a = _agents.FindMutable(token)) {
        a->client = client;
        a->purpose = purpose;
        a->lastActivityMS = nowMS;
    } else {
        Agent n;
        n.token = token;
        n.client = client;
        n.purpose = purpose;
        n.colour = Collab::ParticipantColour(kAgentColourBase + _agents._nextColour++);
        n.lastActivityMS = nowMS;
        _agents._agents.push_back(std::move(n));
        _agents.Changed();
    }
}

SeqAutomationAgents::Scope::~Scope() {
    if (!_finished) {
        Finish(false);
    }
}

void SeqAutomationAgents::Scope::Finish(bool keep) {
    if (_finished) {
        return;
    }
    _finished = true;
    if (!_active) {
        return;
    }
    std::vector<uint64_t> pending = std::move(_agents._pending);
    _agents._pending.clear();
    _agents._current.clear();
    if (pending.empty()) {
        return;
    }
    if (!keep) {
        // Rolled back: the history steps are gone, and so is the record.
        for (uint64_t id : pending) {
            _agents._records.erase(id);
            for (auto it = _agents._tags.begin(); it != _agents._tags.end();) {
                it = it->second.stepId == id ? _agents._tags.erase(it) : std::next(it);
            }
            for (Agent& a : _agents._agents) {
                a.steps.erase(std::remove_if(a.steps.begin(), a.steps.end(), [id](const Step& s) { return s.id == id; }), a.steps.end());
            }
        }
    }
    _agents.Changed();
}

// ---- recording ------------------------------------------------------------

void SeqAutomationAgents::RecordTouches(const SequenceCommand& applied, const SequenceCommand& inverse, const std::string& author) {
    if (_seq == nullptr) {
        return;
    }
    ++_stamp;
    for (const std::string& item : Collab::TouchedItems(*_seq, applied, inverse)) {
        _touch[item] = Touch{ _stamp, author };
    }
}

void SeqAutomationAgents::OnCommandApplied(const SequenceCommand& applied, const SequenceCommand& inverse) {
    if (_seq == nullptr) {
        return;
    }
    if (_reverting != 0) {
        const StepRecord* rec = nullptr;
        if (auto it = _records.find(_reverting); it != _records.end()) {
            rec = &it->second;
        }
        RecordTouches(applied, inverse, rec != nullptr ? rec->token : std::string());
        _revertRecorded = true;
        return;
    }
    RecordTouches(applied, inverse, _current);
    if (_current.empty()) {
        return;
    }
    Agent* agent = FindMutable(_current);
    if (agent == nullptr) {
        return;
    }
    const uint64_t id = ++_nextId;
    StepRecord rec;
    rec.id = id;
    rec.token = _current;
    rec.stamp = _stamp;
    rec.applied = applied.Clone();
    rec.inverse = inverse.Clone();
    _records.emplace(id, std::move(rec));

    Collab::SequenceChange change = Collab::SummarizeChange(*_seq, applied, inverse);
    Step s;
    s.id = id;
    if (applied.Type() == CommandType::Batch) {
        s.label = static_cast<const BatchCommand&>(applied).GetLabel();
    }
    if (s.label.empty()) {
        s.label = change.label;
    }
    if (s.label.empty()) {
        s.label = std::string(CommandTypeName(applied.Type()));
    }
    s.timeMS = _currentNowMS;
    for (const std::string& r : change.rowNames) {
        if (!r.empty()) {
            s.rows.push_back(r);
        }
    }
    s.startMS = change.startMS;
    s.endMS = change.endMS;
    agent->focusRows = s.rows;
    agent->focusStartMS = s.startMS;
    agent->focusEndMS = s.endMS;
    agent->lastActivityMS = _currentNowMS;
    agent->steps.push_back(std::move(s));
    _pending.push_back(id);

    // The executor has made the history step this notification is for.
    const uint64_t tag = id << 1;
    _tags[tag] = TagInfo{ id, false };
    _seq->get_undo_mgr().TagCurrentStep(tag);
}

void SeqAutomationAgents::OnReplayApplied(const SequenceCommand& applied, const SequenceCommand& inverse, uint64_t stepTag) {
    // Undo / redo of an agent's step (or its revert) stays the agent's, so
    // it doesn't stand in the way of undoing that agent's older steps.
    std::string author;
    if (auto t = _tags.find(stepTag); stepTag != 0 && t != _tags.end()) {
        if (auto r = _records.find(t->second.stepId); r != _records.end()) {
            author = r->second.token;
        }
    }
    RecordTouches(applied, inverse, author);
}

void SeqAutomationAgents::OnStepReplayed(uint64_t stepTag, bool redo) {
    if (stepTag == 0) {
        return;
    }
    auto t = _tags.find(stepTag);
    if (t == _tags.end()) {
        return;
    }
    // Undoing a step undoes it; undoing its revert brings it back.
    const bool undone = t->second.revert ? redo : !redo;
    SetUndone(t->second.stepId, undone);
}

void SeqAutomationAgents::ExternalListener::OnCommandApplied(const SequenceCommand& applied, const SequenceCommand& inverse) {
    _a.RecordTouches(applied, inverse, std::string());
}

// ---- presence -------------------------------------------------------------

void SeqAutomationAgents::SetFocus(const std::string& token, const std::vector<std::string>& rows, int startMS, int endMS, const std::string& message,
                                   int64_t nowMS) {
    Agent* a = FindMutable(token);
    if (a == nullptr) {
        return;
    }
    a->focusRows = rows;
    a->focusStartMS = startMS;
    a->focusEndMS = endMS;
    a->message = message;
    a->lastActivityMS = nowMS;
    Changed();
}

// ---- lookup ---------------------------------------------------------------

const SeqAutomationAgents::Agent* SeqAutomationAgents::Find(const std::string& token) const {
    for (const Agent& a : _agents) {
        if (a.token == token) {
            return &a;
        }
    }
    return nullptr;
}

SeqAutomationAgents::Agent* SeqAutomationAgents::FindMutable(const std::string& token) {
    return const_cast<Agent*>(Find(token));
}

const SeqAutomationAgents::Step* SeqAutomationAgents::FindStep(uint64_t stepId) const {
    for (const Agent& a : _agents) {
        for (const Step& s : a.steps) {
            if (s.id == stepId) {
                return &s;
            }
        }
    }
    return nullptr;
}

SeqAutomationAgents::Step* SeqAutomationAgents::FindStepMutable(uint64_t stepId) {
    return const_cast<Step*>(FindStep(stepId));
}

const SeqAutomationAgents::Agent* SeqAutomationAgents::OwnerOf(uint64_t stepId) const {
    auto r = _records.find(stepId);
    return r == _records.end() ? nullptr : Find(r->second.token);
}

void SeqAutomationAgents::SetUndone(uint64_t stepId, bool undone) {
    if (Step* s = FindStepMutable(stepId); s != nullptr && s->undone != undone) {
        s->undone = undone;
        Changed();
    }
}

uint64_t SeqAutomationAgents::NewestUndoable(const std::string& token) const {
    const Agent* a = Find(token);
    if (a == nullptr) {
        return 0;
    }
    for (auto it = a->steps.rbegin(); it != a->steps.rend(); ++it) {
        if (!it->undone) {
            return it->id;
        }
    }
    return 0;
}

SeqAutomationAgents::Conflict SeqAutomationAgents::ConflictFor(uint64_t stepId) const {
    Conflict c;
    auto r = _records.find(stepId);
    if (r == _records.end() || _seq == nullptr) {
        return c;
    }
    for (const std::string& item : Collab::ConflictItems(*_seq, *r->second.inverse)) {
        auto t = _touch.find(item);
        if (t != _touch.end() && t->second.stamp > r->second.stamp && t->second.author != r->second.token) {
            c.any = true;
            if (const Agent* other = Find(t->second.author)) {
                c.by = other->client;
            }
            return c;
        }
    }
    return c;
}

bool SeqAutomationAgents::IsTopOfHistory(uint64_t stepId) const {
    if (_seq == nullptr) {
        return false;
    }
    UndoManager& undo = _seq->get_undo_mgr();
    return undo.GetRedirect() == nullptr && undo.TopStepTag() == (stepId << 1);
}

std::unique_ptr<SequenceCommand> SeqAutomationAgents::InverseOf(uint64_t stepId) const {
    auto r = _records.find(stepId);
    return r == _records.end() ? nullptr : r->second.inverse->Clone();
}

void SeqAutomationAgents::BeginRevert(uint64_t stepId) {
    _reverting = stepId;
    _revertRecorded = false;
}

void SeqAutomationAgents::EndRevert(bool applied) {
    const uint64_t stepId = _reverting;
    _reverting = 0;
    if (!applied || !_revertRecorded || stepId == 0 || _seq == nullptr) {
        return;
    }
    const uint64_t tag = (stepId << 1) | 1;
    _tags[tag] = TagInfo{ stepId, true };
    _seq->get_undo_mgr().TagCurrentStep(tag);
    SetUndone(stepId, true);
}
