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
// ends when the user ends it, the sequence closes, the client ends it, or it
// sits idle.
//
// This is a consent step, not a security boundary: the automation port is
// local and the legacy edit commands are not gated.

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

struct EditSessionRequest {
    std::string id;
    std::string client;
    std::string purpose;
    std::vector<std::string> rows; // empty = the whole sequence
    std::string sequenceFile;
    int64_t createdMS = 0;
};

struct EditSession {
    std::string token;
    std::string client;
    std::string purpose;
    std::vector<std::string> rows;
    std::string sequenceFile;
    int64_t createdMS = 0;
    int64_t lastUsedMS = 0;
    int edits = 0;
};

class SeqAutomationSessions {
public:
    enum class State { Pending, Approved, Denied, Expired, Unknown };

    struct Status {
        State state = State::Unknown;
        std::string token; // while approved and the session is live
        std::vector<std::string> rows;
    };

    static constexpr int64_t kDefaultIdleMS = 30LL * 60 * 1000;
    static constexpr int64_t kPendingMS = 10LL * 60 * 1000;
    static constexpr size_t kMaxPending = 8;

    explicit SeqAutomationSessions(int64_t idleMS = kDefaultIdleMS) : _idleMS(idleMS) {}

    enum class RequestRefusal { None, TooMany, Declined };
    // A new request; its id, or "" when too many are already waiting (in all,
    // or from this caller) or the user declined this caller recently (`why`).
    std::string Request(const std::string& client, const std::string& purpose, const std::vector<std::string>& rows,
                        const std::string& sequenceFile, int64_t nowMS);
    const EditSessionRequest* FindRequest(const std::string& id) const;
    // The oldest request still waiting for the user, if any.
    std::optional<EditSessionRequest> NextPending(int64_t nowMS);
    // Whether the request is still waiting for the user (false once answered,
    // expired or ended), so a prompt for it can be withdrawn.
    bool IsPending(const std::string& id, int64_t nowMS);

    // The user's answer. Approve may narrow the rows (empty = as requested).
    bool Approve(const std::string& id, int64_t nowMS, const std::vector<std::string>* rows = nullptr);
    bool Deny(const std::string& id);

    Status Poll(const std::string& id, int64_t nowMS);

    // The live session for `token` on `sequenceFile`, refreshing its idle
    // timer; nullptr with `why` set otherwise.
    EditSession* Use(const std::string& token, const std::string& sequenceFile, int64_t nowMS, std::string& why);
    // The live session for `token`, or nullptr; doesn't refresh it.
    EditSession* Find(const std::string& token);
    bool End(const std::string& token);
    void EndAll();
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
};

std::string NewSessionSecret(); // 128 random bits as 32 hex digits
const char* SessionStateName(SeqAutomationSessions::State s);
