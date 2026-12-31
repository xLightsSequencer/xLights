/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "AutomationCaller.h"
#include "SeqAutomationConsent.h"
#include "SeqAutomationInternal.h"
#include "xLightsShowContext.h"

namespace SeqAuto {

namespace {

SeqAutomationResult CmdRequestEditSession(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    // Both are shown in the approval prompt as sent; a line break there could
    // fake a line of the prompt's own (another "Request from:").
    auto plain = [](const std::string& s) { return PlainPromptText(s); };
    const std::string client = plain(StringOr(args, "client", "", err));
    const std::string purpose = plain(StringOr(args, "purpose", "", err));
    auto rows = GetStringList(args, "rows", err);
    const bool layout = BoolOr(args, "layout", false, err);
    if (!err.empty()) return BadArgs(err);
    if (!layout && !host.HasOpenSequence()) {
        return Error(503, "No sequence is open. To change only the layout, ask with \"layout\": true.");
    }
    if (client.empty()) return BadArgs("'client' is required: the name the user will see (e.g. \"Claude\").");
    if (client.size() > 64) return BadArgs("'client' must be at most 64 characters.");
    if (purpose.size() > 500) return BadArgs("'purpose' must be at most 500 characters.");
    std::vector<std::string> rowList = rows ? *rows : std::vector<std::string>{};
    std::vector<std::string> missing;
    for (const auto& r : rowList) {
        if (FindRow(host, r) != nullptr) continue;
        if (FindNodeRow(host, r)) {
            return BadArgs("'" + r + "' is a node row. A session is limited by model, submodel or strand rows; name the strand (\"" +
                           r.substr(0, r.rfind('/')) + "\") to allow its nodes.");
        }
        missing.push_back(r);
    }
    if (!missing.empty()) {
        std::string list;
        for (const auto& m : missing) list += (list.empty() ? "" : ", ") + m;
        return NotFound("No such rows: " + list + ".");
    }

    if (!host.RequiresConsent()) {
        nlohmann::json body;
        body["status"] = "notRequired";
        body["msg"] = "Edits from this caller don't need an edit session.";
        return Ok(body);
    }
    if (IsSharedAutomationCallerId(host.CallerId())) {
        return Error(403, "This caller (" + host.CallerDescription() +
                              ") can't be told apart from other web pages, so xLights won't ask the user about it. Serve the page from its own address.");
    }
    SeqAutomationSessions* sessions = host.Sessions();
    if (sessions == nullptr) {
        return Error(503, "This app can't ask the user for approval.");
    }
    SeqAutomationSessions::RequestRefusal why = SeqAutomationSessions::RequestRefusal::None;
    const std::string id = sessions->Request(client, purpose, rowList, host.HasOpenSequence() ? host.SequenceFile() : std::string(),
                                             host.NowMS(), host.CallerId(), host.CallerDescription(), &why, layout, host.Show().GetShowDirectory());
    if (id.empty()) {
        if (why == SeqAutomationSessions::RequestRefusal::Declined) {
            return Error(403, "The user declined an edit request from you recently; try again in a few minutes.");
        }
        return Refused("Too many edit-session requests are waiting for the user; try again later.");
    }
    const EditSessionRequest* req = sessions->FindRequest(id);
    if (req == nullptr || !host.PromptForConsent(*req)) {
        sessions->Deny(id);
        return Error(503, "This app can't ask the user for approval.");
    }
    nlohmann::json body;
    body["request"] = id;
    body["status"] = "pending";
    body["msg"] = "Waiting for the user to approve this in xLights. Poll getEditSession with this request id every few seconds.";
    return Ok(body);
}

SeqAutomationResult CmdGetEditSession(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    const std::string id = StringOr(args, "request", "", err);
    if (!err.empty()) return BadArgs(err);
    if (id.empty()) return BadArgs("'request' is required (the id requestEditSession returned).");
    SeqAutomationSessions* sessions = host.Sessions();
    if (sessions == nullptr) return NotFound("No such edit-session request.");
    SeqAutomationSessions::Status st = sessions->Poll(id, host.NowMS());
    if (st.state == SeqAutomationSessions::State::Unknown) return NotFound("No such edit-session request.");
    nlohmann::json body;
    body["status"] = SessionStateName(st.state);
    switch (st.state) {
    case SeqAutomationSessions::State::Approved:
        body["session"] = st.token;
        body["msg"] = "Approved. Pass \"session\" with every edit command. The session ends when the user ends it, the "
                      "sequence closes or is saved under a new name, you call endEditSession, or it is idle for 30 minutes.";
        body["rows"] = st.rows;
        body["layout"] = st.layout;
        break;
    case SeqAutomationSessions::State::Pending:
        body["msg"] = "Still waiting for the user.";
        break;
    case SeqAutomationSessions::State::Denied:
        body["msg"] = "The user declined.";
        break;
    case SeqAutomationSessions::State::Expired:
        body["msg"] = "The request or its session has ended; request a new one if needed.";
        break;
    case SeqAutomationSessions::State::Unknown:
        break;
    }
    return Ok(body);
}

SeqAutomationResult CmdEndEditSession(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    const std::string token = StringOr(args, "session", "", err);
    if (!err.empty()) return BadArgs(err);
    if (token.empty()) return BadArgs("'session' is required.");
    SeqAutomationSessions* sessions = host.Sessions();
    nlohmann::json body;
    body["ended"] = sessions != nullptr && sessions->End(token);
    return Ok(body);
}

} // namespace

void RegisterConsentCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "requestEditSession",
                    "Ask the user for permission to edit the open sequence. Call this before any command that changes the "
                    "sequence. Status \"notRequired\" means you can edit without a session; otherwise xLights shows the request to "
                    "the user: poll getEditSession until it is approved and pass the returned \"session\" token with every edit. Optionally limit the request to some rows. Commands that change "
                    "the layout (models, groups, view objects) need a session asked for with \"layout\": true, which also "
                    "works with no sequence open.",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "client":{"type":"string","description":"Your name as the user should see it, e.g. \"Claude\"."},
                        "purpose":{"type":"string","description":"One sentence on what you are going to do."},
                        "rows":{"type":"array","items":{"type":"string"},"description":"Only these rows (full names) may be changed. Omit for the whole sequence."},
                        "layout":{"type":"boolean","description":"Also change the layout: models, groups and view objects (positions, sizes, properties). Default false."}},
                        "required":["client"]})"),
                    &CmdRequestEditSession, false, false, false });
    out.push_back({ "getEditSession",
                    "Check an edit-session request: pending, approved (with the \"session\" token), denied or expired.",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "request":{"type":"string","description":"The id requestEditSession returned."}},
                        "required":["request"]})"),
                    &CmdGetEditSession, false, false, false });
    out.push_back({ "endEditSession",
                    "End your edit session when you are done editing.",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "session":{"type":"string","description":"The session token."}},
                        "required":["session"]})"),
                    &CmdEndEditSession, false, false, false });
}

} // namespace SeqAuto
