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

// The user's consent for automation edits. A client (an AI assistant, a
// script) asks with requestEditSession; the app asks the user; the client
// polls getEditSession and, once approved, receives a session token that
// every edit command must carry ("session"). A session may be limited to
// some rows, belongs to the sequence that was open when it was approved, and
// ends when the user ends it, the sequence closes or is saved under a new name,
// the client ends it, or it sits idle.
//
// A caller that isn't trusted (a web page, another computer; see
// AutomationCaller.h) can also be allowed as a whole, so it can use the
// old-style commands, which carry no token: a "caller grant". It lasts until
// the user ends it or it sits idle, not just for one sequence, because those
// commands open, close and create sequences.

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "SeqAutomationAgents.h"

struct EditSessionRequest {
    std::string id;
    std::string client;
    std::string purpose;
    std::vector<std::string> rows; // empty = the whole sequence
    bool layout = false;           // may also change the layout (models, groups, view objects)
    std::string sequenceFile;
    std::string showDirectory;     // the show folder it was asked in
    int64_t createdMS = 0;
    std::string callerId;          // who sent it (AutomationCaller::id)
    std::string callerDescription; // for the user: "A web page at https://x"
    bool callerGrant = false;      // asks to allow the caller as a whole, not a session
};

struct EditSession {
    std::string token;
    std::string client;
    std::string purpose;
    std::vector<std::string> rows;
    bool layout = false;
    std::string sequenceFile;
    std::string showDirectory;
    std::string callerId;
    int64_t createdMS = 0;
    int64_t lastUsedMS = 0;
    int edits = 0;
};

struct CallerGrant {
    std::string callerId;
    std::string description;
    int64_t lastUsedMS = 0;
};

class SeqAutomationSessions {
public:
    enum class State { Pending, Approved, Denied, Expired, Unknown };

    struct Status {
        State state = State::Unknown;
        std::string token; // while approved and the session is live
        std::vector<std::string> rows;
        bool layout = false;
    };

    static constexpr int64_t kDefaultIdleMS = 30LL * 60 * 1000;
    static constexpr int64_t kPendingMS = 10LL * 60 * 1000;
    static constexpr size_t kMaxPending = 8;
    // Per caller, so one caller can't fill the queue for everyone. A remote
    // computer gets this for all its caller ids together (AutomationCallerPeer),
    // and a decline holds against all of them.
    static constexpr size_t kMaxPendingPerCaller = 2;
    // After the user declines a caller, it isn't asked about again for this long.
    static constexpr int64_t kDeclinedMS = 10LL * 60 * 1000;

    enum class CallerAccess {
        Allowed,  // the caller has a grant
        Asked,    // a new request was made: show it to the user (requestId)
        Waiting,  // the user hasn't answered the earlier request yet
        Declined, // the user declined recently
        TooMany,  // too many requests are waiting
        Shared    // the caller can't be told apart from other pages (IsSharedAutomationCallerId)
    };

    explicit SeqAutomationSessions(int64_t idleMS = kDefaultIdleMS);
    ~SeqAutomationSessions();
    SeqAutomationSessions(const SeqAutomationSessions&) = delete;
    SeqAutomationSessions& operator=(const SeqAutomationSessions&) = delete;

    // What the sessions' clients have done to the open sequence (presence,
    // their steps, undoing only theirs). Forgotten when the sequence closes.
    SeqAutomationAgents& Agents() { return *_agents; }

    enum class RequestRefusal { None, TooMany, Declined };
    // A new request; its id, or "" when too many are already waiting (in all,
    // or from this caller) or the user declined this caller recently (`why`).
    std::string Request(const std::string& client, const std::string& purpose, const std::vector<std::string>& rows,
                        const std::string& sequenceFile, int64_t nowMS, const std::string& callerId = {},
                        const std::string& callerDescription = {}, RequestRefusal* why = nullptr, bool layout = false,
                        const std::string& showDirectory = {});
    const EditSessionRequest* FindRequest(const std::string& id) const;
    // The oldest request still waiting for the user, if any.
    std::optional<EditSessionRequest> NextPending(int64_t nowMS);
    // Whether the request is still waiting for the user (false once answered,
    // expired or ended), so a prompt for it can be withdrawn.
    bool IsPending(const std::string& id, int64_t nowMS);

    // The user's answer. Approve may narrow the rows (empty = as requested).
    bool Approve(const std::string& id, int64_t nowMS, const std::vector<std::string>* rows = nullptr);
    // With nowMS (the user's answer), a web page or another computer isn't
    // asked about again for kDeclinedMS; without it (the app couldn't ask)
    // nothing is held against the caller.
    bool Deny(const std::string& id, int64_t nowMS = -1);

    // Whether an untrusted caller may use the old-style commands now. With no
    // grant, makes one request for it (Asked, with `requestId` set) and then
    // answers Waiting or Declined until the user decides or the request lapses.
    CallerAccess CheckCaller(const std::string& callerId, const std::string& description, int64_t nowMS, std::string& requestId);
    // A grant, or a live session the caller requested: may read replies (CORS).
    bool CallerHasAccess(const std::string& callerId, int64_t nowMS);
    // Whether the caller has a grant (refreshing its idle timer); never asks.
    bool UseGrant(const std::string& callerId, int64_t nowMS);
    std::vector<CallerGrant> ActiveGrants(int64_t nowMS);

    Status Poll(const std::string& id, int64_t nowMS);

    // The live session for `token` on `sequenceFile`, refreshing its idle
    // timer; nullptr with `why` set otherwise. A session also belongs to the
    // show folder it was approved in: a layout-only one has no sequence to tell
    // shows apart.
    EditSession* Use(const std::string& token, const std::string& sequenceFile, int64_t nowMS, std::string& why,
                     const std::string& showDirectory = {});
    // The live session for `token`, or nullptr; doesn't refresh it.
    EditSession* Find(const std::string& token);
    bool End(const std::string& token);
    // The agent bars' rows, Stop and Close, by client name: an assistant may
    // ask for a new session for each task. End ends every live session of the
    // client; Close takes it off the list and refuses (false) while one is live.
    std::vector<SeqAutomationAgents::ClientRow> AgentClients();
    bool EndAgentClient(const std::string& client);
    bool CloseAgentClient(const std::string& client);
    void EndAll(); // sessions, grants and waiting requests
    // The sequence closed: its sessions and the requests for them end; caller grants stay.
    void EndSequenceSessions();
    std::vector<EditSession> Active(int64_t nowMS);
    bool HasActive(int64_t nowMS) { return !Active(nowMS).empty(); }

    // Called after any change to requests or sessions (the app updates its UI).
    std::function<void()> onChanged;

private:
    struct RequestEntry {
        EditSessionRequest req;
        State state = State::Pending;
        std::string token;
        std::vector<std::string> approvedRows;
    };
    void Expire(int64_t nowMS);
    static std::string PeerKey(const std::string& peer);
    void Changed() const {
        if (onChanged) onChanged();
    }

    int64_t _idleMS;
    std::map<std::string, RequestEntry> _requests;
    std::map<std::string, EditSession> _sessions;
    std::map<std::string, CallerGrant> _grants;            // by caller id
    std::map<std::string, int64_t> _declinedUntil;         // by caller id
    std::unique_ptr<SeqAutomationAgents> _agents;
};

std::string NewSessionSecret(); // 128 random bits as 32 hex digits
const char* SessionStateName(SeqAutomationSessions::State s);
