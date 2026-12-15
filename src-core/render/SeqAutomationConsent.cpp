/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SeqAutomationConsent.h"
#include "SeqAutomationAgents.h"
#include "AutomationCaller.h"

#include <random>

std::string NewSessionSecret() {
    // Straight from the OS source each time (libc++: arc4random / getrandom;
    // MSVC: rand_s), not a seeded generator whose state its outputs reveal.
    std::random_device rd;
    static const char* hex = "0123456789abcdef";
    std::string out;
    for (int w = 0; w < 4; ++w) {
        uint32_t v = rd();
        for (int i = 0; i < 8; ++i) {
            out.push_back(hex[v & 0xF]);
            v >>= 4;
        }
    }
    return out;
}

const char* SessionStateName(SeqAutomationSessions::State s) {
    switch (s) {
    case SeqAutomationSessions::State::Pending: return "pending";
    case SeqAutomationSessions::State::Approved: return "approved";
    case SeqAutomationSessions::State::Denied: return "denied";
    case SeqAutomationSessions::State::Expired: return "expired";
    case SeqAutomationSessions::State::Unknown: return "unknown";
    }
    return "unknown";
}

// A computer's decline cooldown shares the table with per-caller ones; a caller
// id never starts with this prefix.
std::string SeqAutomationSessions::PeerKey(const std::string& peer) {
    return "peer-address:" + peer;
}

SeqAutomationSessions::SeqAutomationSessions(int64_t idleMS) :
    _idleMS(idleMS), _agents(std::make_unique<SeqAutomationAgents>()) {
}

SeqAutomationSessions::~SeqAutomationSessions() = default;

void SeqAutomationSessions::Expire(int64_t nowMS) {
    bool changed = false;
    for (auto& [id, r] : _requests) {
        if (r.state == State::Pending && nowMS - r.req.createdMS > kPendingMS) {
            r.state = State::Expired;
            changed = true;
        }
    }
    for (auto it = _sessions.begin(); it != _sessions.end();) {
        if (nowMS - it->second.lastUsedMS > _idleMS) {
            it = _sessions.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }
    for (auto it = _grants.begin(); it != _grants.end();) {
        if (nowMS - it->second.lastUsedMS > _idleMS) {
            it = _grants.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }
    for (auto it = _declinedUntil.begin(); it != _declinedUntil.end();) {
        it = nowMS >= it->second ? _declinedUntil.erase(it) : std::next(it);
    }
    // Answered requests are kept for an hour so a late poll still gets an answer.
    for (auto it = _requests.begin(); it != _requests.end();) {
        if (it->second.state != State::Pending && nowMS - it->second.req.createdMS > 60LL * 60 * 1000) {
            it = _requests.erase(it);
        } else {
            ++it;
        }
    }
    if (changed) Changed();
}

std::string SeqAutomationSessions::Request(const std::string& client, const std::string& purpose, const std::vector<std::string>& rows,
                                           const std::string& sequenceFile, int64_t nowMS, const std::string& callerId,
                                           const std::string& callerDescription, RequestRefusal* why, bool layout,
                                           const std::string& showDirectory) {
    Expire(nowMS);
    if (why != nullptr) *why = RequestRefusal::None;
    const std::string peer = AutomationCallerPeer(callerId);
    if (!callerId.empty() && (_declinedUntil.count(callerId) != 0 || (!peer.empty() && _declinedUntil.count(PeerKey(peer)) != 0))) {
        if (why != nullptr) *why = RequestRefusal::Declined;
        return {};
    }
    size_t pending = 0;
    size_t mine = 0;
    for (const auto& [id, r] : _requests) {
        if (r.state != State::Pending) continue;
        ++pending;
        if (callerId.empty()) continue;
        if (r.req.callerId == callerId || (!peer.empty() && AutomationCallerPeer(r.req.callerId) == peer)) ++mine;
    }
    if (pending >= kMaxPending || mine >= kMaxPendingPerCaller) {
        if (why != nullptr) *why = RequestRefusal::TooMany;
        return {};
    }
    RequestEntry e;
    e.req.id = NewSessionSecret();
    e.req.client = client;
    e.req.purpose = purpose;
    e.req.rows = rows;
    e.req.layout = layout;
    e.req.sequenceFile = sequenceFile;
    e.req.showDirectory = showDirectory;
    e.req.createdMS = nowMS;
    e.req.callerId = callerId;
    e.req.callerDescription = callerDescription;
    const std::string id = e.req.id;
    _requests[id] = std::move(e);
    Changed();
    return id;
}

const EditSessionRequest* SeqAutomationSessions::FindRequest(const std::string& id) const {
    auto it = _requests.find(id);
    return it == _requests.end() ? nullptr : &it->second.req;
}

std::optional<EditSessionRequest> SeqAutomationSessions::NextPending(int64_t nowMS) {
    Expire(nowMS);
    const RequestEntry* oldest = nullptr;
    for (const auto& [id, r] : _requests) {
        if (r.state == State::Pending && (oldest == nullptr || r.req.createdMS < oldest->req.createdMS)) {
            oldest = &r;
        }
    }
    if (oldest == nullptr) return std::nullopt;
    return oldest->req;
}

bool SeqAutomationSessions::IsPending(const std::string& id, int64_t nowMS) {
    Expire(nowMS);
    auto it = _requests.find(id);
    return it != _requests.end() && it->second.state == State::Pending;
}

bool SeqAutomationSessions::Approve(const std::string& id, int64_t nowMS, const std::vector<std::string>* rows) {
    Expire(nowMS);
    auto it = _requests.find(id);
    if (it == _requests.end() || it->second.state != State::Pending) return false;
    RequestEntry& r = it->second;
    r.state = State::Approved;
    if (r.req.callerGrant) {
        CallerGrant g;
        g.callerId = r.req.callerId;
        g.description = r.req.callerDescription;
        g.lastUsedMS = nowMS;
        _grants[g.callerId] = g;
        _declinedUntil.erase(g.callerId);
        Changed();
        return true;
    }
    r.token = NewSessionSecret();
    r.approvedRows = (rows != nullptr && !rows->empty()) ? *rows : r.req.rows;
    EditSession s;
    s.token = r.token;
    s.client = r.req.client;
    s.purpose = r.req.purpose;
    s.rows = r.approvedRows;
    s.layout = r.req.layout;
    s.sequenceFile = r.req.sequenceFile;
    s.showDirectory = r.req.showDirectory;
    s.callerId = r.req.callerId;
    s.createdMS = nowMS;
    s.lastUsedMS = nowMS;
    _sessions[s.token] = s;
    Changed();
    return true;
}

bool SeqAutomationSessions::Deny(const std::string& id, int64_t nowMS) {
    auto it = _requests.find(id);
    if (it == _requests.end() || it->second.state != State::Pending) return false;
    it->second.state = State::Denied;
    const std::string& caller = it->second.req.callerId;
    const std::string peer = AutomationCallerPeer(caller);
    int64_t until = -1;
    if (it->second.req.callerGrant) {
        const int64_t when = nowMS >= 0 ? nowMS : it->second.req.createdMS;
        until = when + kDeclinedMS;
    } else if (nowMS >= 0 && !caller.empty() && caller != "local") {
        // Otherwise a page could keep putting the prompt back up until
        // someone clicks Allow.
        until = nowMS + kDeclinedMS;
    }
    if (until >= 0) {
        _declinedUntil[caller] = until;
        if (!peer.empty()) _declinedUntil[PeerKey(peer)] = until;
    }
    Changed();
    return true;
}

SeqAutomationSessions::CallerAccess SeqAutomationSessions::CheckCaller(const std::string& callerId, const std::string& description,
                                                                       int64_t nowMS, std::string& requestId) {
    requestId.clear();
    if (IsSharedAutomationCallerId(callerId)) return CallerAccess::Shared;
    Expire(nowMS);
    auto g = _grants.find(callerId);
    if (g != _grants.end()) {
        g->second.lastUsedMS = nowMS;
        return CallerAccess::Allowed;
    }
    const std::string peer = AutomationCallerPeer(callerId);
    if (_declinedUntil.count(callerId) != 0 || (!peer.empty() && _declinedUntil.count(PeerKey(peer)) != 0)) return CallerAccess::Declined;
    size_t pending = 0;
    size_t mine = 0;
    for (const auto& [id, r] : _requests) {
        if (r.state != State::Pending) continue;
        if (r.req.callerGrant && r.req.callerId == callerId) return CallerAccess::Waiting;
        ++pending;
        if (r.req.callerId == callerId || (!peer.empty() && AutomationCallerPeer(r.req.callerId) == peer)) ++mine;
    }
    if (pending >= kMaxPending || mine >= kMaxPendingPerCaller) return CallerAccess::TooMany;
    RequestEntry e;
    e.req.id = NewSessionSecret();
    e.req.client = description;
    e.req.callerId = callerId;
    e.req.callerDescription = description;
    e.req.callerGrant = true;
    e.req.createdMS = nowMS;
    requestId = e.req.id;
    _requests[requestId] = std::move(e);
    Changed();
    return CallerAccess::Asked;
}

bool SeqAutomationSessions::UseGrant(const std::string& callerId, int64_t nowMS) {
    Expire(nowMS);
    auto g = _grants.find(callerId);
    if (callerId.empty() || IsSharedAutomationCallerId(callerId) || g == _grants.end()) return false;
    g->second.lastUsedMS = nowMS;
    return true;
}

bool SeqAutomationSessions::CallerHasAccess(const std::string& callerId, int64_t nowMS) {
    Expire(nowMS);
    if (callerId.empty() || IsSharedAutomationCallerId(callerId)) return false;
    if (_grants.count(callerId) != 0) return true;
    for (const auto& [t, s] : _sessions) {
        if (s.callerId == callerId) return true;
    }
    return false;
}

std::vector<CallerGrant> SeqAutomationSessions::ActiveGrants(int64_t nowMS) {
    Expire(nowMS);
    std::vector<CallerGrant> out;
    for (const auto& [id, g] : _grants) {
        out.push_back(g);
    }
    return out;
}

SeqAutomationSessions::Status SeqAutomationSessions::Poll(const std::string& id, int64_t nowMS) {
    Expire(nowMS);
    Status st;
    auto it = _requests.find(id);
    if (it == _requests.end()) return st;
    RequestEntry& r = it->second;
    st.state = r.state;
    if (r.state == State::Approved) {
        st.rows = r.approvedRows;
        st.layout = r.req.layout;
        // Returned on every poll: a poll whose connection dropped must not lose it,
        // and the request id is itself a secret only the requester has.
        if (_sessions.find(r.token) == _sessions.end()) {
            st.state = State::Expired;
        } else {
            st.token = r.token;
        }
    }
    return st;
}

EditSession* SeqAutomationSessions::Use(const std::string& token, const std::string& sequenceFile, int64_t nowMS, std::string& why,
                                        const std::string& showDirectory) {
    Expire(nowMS);
    if (token.empty()) {
        why = "This command changes the sequence and needs an approved edit session: call requestEditSession, wait for the user "
              "to approve it (getEditSession), then pass \"session\":\"<token>\" with each edit.";
        return nullptr;
    }
    auto it = _sessions.find(token);
    if (it == _sessions.end()) {
        why = "The edit session is not valid (ended by the user, expired after being idle, or never approved). Request a new one "
              "with requestEditSession.";
        return nullptr;
    }
    if (it->second.sequenceFile != sequenceFile) {
        why = "The edit session was approved for another sequence. Request a new one with requestEditSession.";
        return nullptr;
    }
    if (it->second.showDirectory != showDirectory) {
        why = "The edit session was approved for another show folder. Request a new one with requestEditSession.";
        return nullptr;
    }
    it->second.lastUsedMS = nowMS;
    return &it->second;
}

EditSession* SeqAutomationSessions::Find(const std::string& token) {
    auto it = _sessions.find(token);
    return it == _sessions.end() ? nullptr : &it->second;
}

bool SeqAutomationSessions::End(const std::string& token) {
    if (_sessions.erase(token) == 0) return false;
    Changed();
    return true;
}

std::vector<SeqAutomationAgents::ClientRow> SeqAutomationSessions::AgentClients() {
    return _agents->Clients([this](const std::string& token) { return _sessions.count(token) != 0; });
}

bool SeqAutomationSessions::EndAgentClient(const std::string& client) {
    bool any = false;
    for (auto it = _sessions.begin(); it != _sessions.end();) {
        if (it->second.client == client) {
            it = _sessions.erase(it);
            any = true;
        } else {
            ++it;
        }
    }
    if (any) Changed();
    return any;
}

bool SeqAutomationSessions::CloseAgentClient(const std::string& client) {
    for (const auto& a : _agents->All()) {
        if (a.client == client && !a.closed && _sessions.count(a.token) != 0) {
            return false;
        }
    }
    _agents->Close(client);
    return true;
}

void SeqAutomationSessions::EndAll() {
    bool changed = !_sessions.empty() || !_grants.empty();
    _sessions.clear();
    _grants.clear();
    for (auto& [id, r] : _requests) {
        if (r.state == State::Pending) {
            r.state = State::Expired;
            changed = true;
        }
    }
    if (changed) Changed();
}

void SeqAutomationSessions::EndSequenceSessions() {
    _agents->Reset();
    bool changed = !_sessions.empty();
    _sessions.clear();
    for (auto& [id, r] : _requests) {
        if (r.state == State::Pending && !r.req.callerGrant) {
            r.state = State::Expired;
            changed = true;
        }
    }
    if (changed) Changed();
}

std::vector<EditSession> SeqAutomationSessions::Active(int64_t nowMS) {
    Expire(nowMS);
    std::vector<EditSession> out;
    for (const auto& [t, s] : _sessions) {
        out.push_back(s);
    }
    return out;
}
