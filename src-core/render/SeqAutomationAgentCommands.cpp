/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Agents as participants: what each edit session's client has done
// (getAgentActivity), what it says it is working on (setAgentFocus), and
// taking back only its own steps (undoAgentSteps; the apps' panel calls
// UndoAgentSteps directly).

#include "SeqAutomationInternal.h"
#include "SeqAutomationAgents.h"
#include "SeqAutomationConsent.h"
#include "SequenceCommands.h"
#include "SequenceElements.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>

namespace {

std::string Hex(const xlColor& c) {
    char buf[8];
    std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", c.red, c.green, c.blue);
    return buf;
}

} // namespace

nlohmann::json AgentActivityJson(ISeqAutomationHost& host) {
    nlohmann::json list = nlohmann::json::array();
    SeqAutomationSessions* sessions = host.Sessions();
    if (sessions == nullptr) {
        nlohmann::json b = nlohmann::json::object();
        b["agents"] = list;
        return b;
    }
    const std::string& me = SeqAuto::CurrentAgentToken();
    for (const SeqAutomationAgents::Agent& a : sessions->Agents().All()) {
        nlohmann::json j = nlohmann::json::object();
        // Tokens are secrets: never in a reply, even to their own client.
        j["client"] = a.client;
        j["purpose"] = a.purpose;
        j["colour"] = Hex(a.colour);
        j["active"] = sessions->Find(a.token) != nullptr;
        if (!me.empty() && a.token == me) {
            j["you"] = true;
        }
        if (!a.message.empty()) {
            j["message"] = a.message;
        }
        nlohmann::json focus = nlohmann::json::object();
        focus["rows"] = a.focusRows;
        focus["start"] = a.focusStartMS;
        focus["end"] = a.focusEndMS;
        j["focus"] = focus;
        nlohmann::json steps = nlohmann::json::array();
        for (const SeqAutomationAgents::Step& s : a.steps) {
            nlohmann::json sj = nlohmann::json::object();
            sj["label"] = s.label;
            sj["undone"] = s.undone;
            sj["rows"] = s.rows;
            sj["start"] = s.startMS;
            sj["end"] = s.endMS;
            steps.push_back(std::move(sj));
        }
        j["steps"] = std::move(steps);
        list.push_back(std::move(j));
    }
    nlohmann::json b = nlohmann::json::object();
    b["agents"] = std::move(list);
    return b;
}

namespace {

// Takes back steps newest first, as `next` picks them (0: none left).
SeqAutomationResult UndoSteps(ISeqAutomationHost& host, SeqAutomationAgents& agents, const std::string& client, int count,
                              const std::function<uint64_t()>& next, bool clientWide) {
    using namespace SeqAuto;
    CommandExecutor& exec = Exec(host);
    UndoManager& undo = Seq(host).get_undo_mgr();
    if (exec.InBatch() || exec.InPreview() || exec.IsApplying() || exec.IsCapturing() || undo.IsReplaying()) {
        return Error(503, "xLights is busy (an edit is in progress); try again in a moment.");
    }
    nlohmann::json done = nlohmann::json::array();
    SeqAutomationResult stop;
    bool stopped = false;
    while (count <= 0 || static_cast<int>(done.size()) < count) {
        const uint64_t id = next();
        if (id == 0) {
            break;
        }
        const SeqAutomationAgents::Step* step = agents.FindStep(id);
        const std::string label = step != nullptr ? step->label : std::string();
        if (SeqAutomationAgents::Conflict c = agents.ConflictFor(id, clientWide); c.any) {
            stop = Refused("'" + label + "' was not undone: " + (c.by.empty() ? std::string("it has been changed since (by the user or a collaborator)") : c.by + " has changed it since") +
                           ". Undo stops there, so nothing they did is lost.");
            stop.body["changedSince"] = c.by.empty() ? std::string("user") : c.by;
            stop.body["step"] = label;
            stopped = true;
            break;
        }
        // On top: a plain undo, which Redo can bring back. A host that won't
        // replay it (the iPad's own undo stack may be ahead) gets a revert.
        bool viaHistory = false;
        if (agents.IsTopOfHistory(id)) {
            viaHistory = host.UndoRedo(false);
            if (viaHistory) {
                const SeqAutomationAgents::Step* after = agents.FindStep(id);
                if (after == nullptr || !after->undone) {
                    // Something else was undone: stop rather than revert as well.
                    stop = Error(500, "'" + label + "' could not be undone: Undo took back a different step.");
                    stopped = true;
                    break;
                }
            }
        }
        if (!viaHistory) {
            std::unique_ptr<SequenceCommand> inverse = agents.InverseOf(id);
            if (inverse == nullptr) {
                break;
            }
            agents.BeginRevert(id);
            SeqAutomationResult rr = RunEdit(host, "Undo " + client + ": " + label, true, [&]() {
                CommandResult res = exec.Execute(std::move(inverse));
                if (!res.Ok()) {
                    return Refused("'" + label + "' could not be undone: " + res.message);
                }
                return Ok();
            });
            agents.EndRevert(rr.code < 400);
            if (rr.code >= 400) {
                stop = rr;
                stopped = true;
                break;
            }
        }
        step = agents.FindStep(id);
        if (step == nullptr || !step->undone) {
            stop = Error(500, "'" + label + "' could not be undone.");
            stopped = true;
            break;
        }
        done.push_back(label);
    }
    if (stopped && done.empty()) {
        return stop;
    }
    if (done.empty()) {
        return Refused(client + " has no steps left to undo.");
    }
    nlohmann::json body = nlohmann::json::object();
    body["undone"] = std::move(done);
    if (stopped) {
        body["stoppedAt"] = stop.body.contains("msg") ? stop.body["msg"] : nlohmann::json(std::string());
        if (stop.body.contains("changedSince")) {
            body["changedSince"] = stop.body["changedSince"];
        }
    }
    return Ok(body);
}

} // namespace

SeqAutomationResult UndoAgentSteps(ISeqAutomationHost& host, const std::string& token, int count) {
    using namespace SeqAuto;
    if (!host.HasOpenSequence()) {
        return Error(503, "No sequence is open.");
    }
    SeqAutomationSessions* sessions = host.Sessions();
    if (sessions == nullptr || token.empty()) {
        return Error(404, "There are no automation steps to undo.");
    }
    SeqAutomationAgents& agents = sessions->Agents();
    const SeqAutomationAgents::Agent* agent = agents.Find(token);
    if (agent == nullptr || !agents.Attached()) {
        return Error(404, "There are no automation steps to undo.");
    }
    return UndoSteps(host, agents, agent->client, count, [&]() { return agents.NewestUndoable(token); }, false);
}

SeqAutomationResult UndoClientSteps(ISeqAutomationHost& host, const std::string& client, int count) {
    using namespace SeqAuto;
    if (!host.HasOpenSequence()) {
        return Error(503, "No sequence is open.");
    }
    SeqAutomationSessions* sessions = host.Sessions();
    if (sessions == nullptr || client.empty() || !sessions->Agents().Attached()) {
        return Error(404, "There are no automation steps to undo.");
    }
    SeqAutomationAgents& agents = sessions->Agents();
    const bool known = std::any_of(agents.All().begin(), agents.All().end(), [&](const SeqAutomationAgents::Agent& a) { return a.client == client && !a.closed; });
    if (!known) {
        return Error(404, "There are no automation steps to undo.");
    }
    return UndoSteps(host, agents, client, count, [&]() { return agents.NewestUndoableOfClient(client); }, true);
}

namespace SeqAuto {

namespace {

SeqAutomationResult CmdGetAgentActivity(ISeqAutomationHost& host, const nlohmann::json&) {
    return Ok(AgentActivityJson(host));
}

SeqAutomationResult NeedsAgent() {
    return Refused("This needs an approved edit session: pass \"session\":\"<token>\" (requestEditSession).");
}

SeqAutomationResult CmdSetAgentFocus(ISeqAutomationHost& host, const nlohmann::json& args) {
    const std::string& token = CurrentAgentToken();
    if (token.empty() || host.Sessions() == nullptr) {
        return NeedsAgent();
    }
    std::string err;
    const std::string message = StringOr(args, "message", "", err);
    if (!err.empty()) return BadArgs(err);
    const long long start = IntOr(args, "start", -1, err);
    if (!err.empty()) return BadArgs(err);
    const long long end = IntOr(args, "end", -1, err);
    if (!err.empty()) return BadArgs(err);
    if (start < -1 || end < -1 || start > INT32_MAX || end > INT32_MAX || (start >= 0 && end >= 0 && end < start)) {
        return BadArgs("'start' and 'end' must be times in ms with end >= start (or -1 / left out).");
    }
    if (message.size() > 200) {
        return BadArgs("'message' is limited to 200 characters.");
    }
    std::vector<std::string> rows;
    if (args.contains("rows")) {
        if (!args["rows"].is_array()) return BadArgs("'rows' must be an array of row names.");
        for (const auto& r : args["rows"]) {
            if (!r.is_string()) return BadArgs("'rows' must be an array of row names.");
            if (Seq(host).GetElement(r.get<std::string>()) == nullptr) {
                return Error(404, "No row named '" + r.get<std::string>() + "'.");
            }
            rows.push_back(r.get<std::string>());
        }
        if (rows.size() > 500) return BadArgs("'rows' is limited to 500 names.");
    }
    host.Sessions()->Agents().SetFocus(token, rows, static_cast<int>(start), static_cast<int>(end), message, host.NowMS());
    return Ok();
}

SeqAutomationResult CmdUndoAgentSteps(ISeqAutomationHost& host, const nlohmann::json& args) {
    const std::string& token = CurrentAgentToken();
    if (token.empty()) {
        return NeedsAgent();
    }
    std::string err;
    const long long steps = IntOr(args, "steps", 1, err);
    if (!err.empty()) return BadArgs(err);
    bool all = false;
    if (args.contains("all")) {
        if (!args["all"].is_boolean()) return BadArgs("'all' must be true or false.");
        all = args["all"].get<bool>();
    }
    if (!all && (steps < 1 || steps > 1000)) {
        return BadArgs("'steps' must be between 1 and 1000.");
    }
    return UndoAgentSteps(host, token, all ? 0 : static_cast<int>(steps));
}

} // namespace

void RegisterAgentCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "getAgentActivity",
                    "List the automation clients with edit sessions on the open sequence: name, colour, whether the session is still live, "
                    "what each says it is working on, its focus (rows and time span) and its steps (label, undone). Yours is marked you:true.",
                    nlohmann::json::parse(R"({"type":"object","properties":{}})"), &CmdGetAgentActivity, false, false, true });
    out.push_back({ "setAgentFocus",
                    "Tell the user what you are working on: the app shows your rows and time span highlighted in your colour, with the message, "
                    "as it shows a collaborator. Your focus also follows your edits on its own. Needs your edit session.",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "rows":{"type":"array","items":{"type":"string"},"description":"Row names you are working on (models, timing tracks)."},
                        "start":{"type":"integer","description":"Start of the time span in ms (-1: none)."},
                        "end":{"type":"integer","description":"End of the time span in ms (-1: none)."},
                        "message":{"type":"string","description":"A short note shown to the user, e.g. 'Lining up the arches'. Empty clears it."}}})"),
                    &CmdSetAgentFocus, true, false, true });
    out.push_back({ "undoAgentSteps",
                    "Undo your own most recent steps, newest first, even if the user has made other changes since (undo would take theirs "
                    "first). Stops, with changedSince, at a step whose effects someone else has changed since, so their work is never lost. "
                    "Only sequence edits: a layout change is taken back with Undo in the layout editor. Needs your edit session.",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "steps":{"type":"integer","description":"How many of your steps to undo (default 1)."},
                        "all":{"type":"boolean","description":"Undo all your steps not yet undone."}}})"),
                    &CmdUndoAgentSteps, true, false, true });
}

} // namespace SeqAuto
