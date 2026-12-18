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

// Who sent an automation request, and whether its changes need the user's
// approval. The automation port listens on every interface, so a request can
// come from a program on this computer, a web page in a local browser (which
// can send requests to localhost but not read the replies without CORS), or
// another computer on the network.
//
// Browsers are recognised by headers a page's script can neither set nor
// remove (Origin, Sec-Fetch-*) and by a Host header that isn't a loopback name
// (a page reaching localhost through its own domain, i.e. DNS rebinding).
// User-Agent is only a fallback: some browsers let a page set it.

#include <functional>
#include <string>

// The "Require approval for automation edits" preference.
enum class AutomationApproval {
    Auto = 0, // web pages and other computers need approval; programs on this computer don't
    On = 1,   // every caller outside xLights needs approval
    Off = 2   // nobody needs approval
};

struct AutomationCaller {
    enum class Kind {
        InProcess, // a script run inside xLights (Lua, Python)
        Local,     // a program on this computer
        Browser,   // a web page in a browser on this computer
        Remote     // anything on another computer
    };
    Kind kind = Kind::InProcess;
    std::string id;          // key for the user's approval: "local", "origin:https://x", "host:192.168.1.5", ...
    std::string description; // for the user: "A web page at https://x"
    std::string origin;      // the browser's Origin header, if it sent one
    // The request reached this computer's loopback address under a Host name
    // that isn't one: a page that rebound its own domain to 127.0.0.1. Such a
    // page is same-origin with the reply, so CORS can't keep it from reading.
    bool foreignHost = false;

    // Whether this caller's changes run without asking the user under `mode`.
    bool Trusted(AutomationApproval mode) const;
};

// `header(name)` returns the request's header value ("" when absent),
// matching the name without regard to case.
AutomationCaller ClassifyAutomationCaller(const std::string& peerAddress,
                                          const std::function<std::string(const std::string&)>& header);

// An id many unrelated pages share (every sandboxed frame sends Origin "null";
// a browser request with no Origin can come from any page), so approving one
// would approve them all: such callers get no caller grant and no CORS access.
bool IsSharedAutomationCallerId(const std::string& id);

// `s` with every character that could break or reorder a line in an
// approval prompt (ASCII and C1 controls, Unicode line/paragraph separators,
// bidi marks, embeddings, overrides and isolates) replaced by a space.
std::string PlainPromptText(const std::string& s);

// The remote computer behind a caller id ClassifyAutomationCaller made for a
// non-loopback peer ("host:P", "browser@P", "origin:X@P"), or "" for a caller
// on this computer. Lets limits apply to a computer as a whole, since it can
// send any Origin header it likes and so mint any number of caller ids.
std::string AutomationCallerPeer(const std::string& id);

// Whether `caller` must hold a grant (or a live edit session) from the user
// before `cmd` is answered at all, reads included, because it reached the
// loopback address under another host name (see AutomationCaller::foreignHost).
// `consentRequired` is whether the user's approval setting asks about
// callers; with it off nobody is held back. The commands a page uses to ask
// for approval, and the version, are always answered.
bool AutomationNeedsGrantForForeignHost(const AutomationCaller& caller, bool consentRequired, const std::string& cmd);

bool IsLoopbackAddress(const std::string& address);
// A Host header naming this computer by a loopback name or address (port optional).
bool IsLoopbackHostHeader(const std::string& host);

// Old-style commands that only report state already in memory, and so are
// answered for any caller. Every other old-style command needs approval from
// a caller that isn't trusted.
bool IsAutomationReadOnlyCommand(const std::string& cmd);

AutomationApproval AutomationApprovalFromInt(int v);
