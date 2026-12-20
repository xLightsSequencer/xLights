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

#include <algorithm>
#include <cctype>
#include <set>

namespace {

std::string Lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

std::string Trim(const std::string& s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

// Shown in a prompt: no control characters, bounded length.
std::string ForDisplay(const std::string& s) {
    std::string flat = PlainPromptText(s);
    std::string out;
    for (unsigned char c : flat) {
        if (c != ' ' || (!out.empty() && out.back() != ' ')) out.push_back((char)c);
        if (out.size() >= 120) {
            // Don't stop inside a UTF-8 sequence.
            while (!out.empty() && ((unsigned char)out.back() & 0xC0) == 0x80) out.pop_back();
            if (!out.empty() && ((unsigned char)out.back() & 0x80) != 0) out.pop_back();
            out += "...";
            break;
        }
    }
    return out;
}

} // namespace

std::string PlainPromptText(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    const size_t n = s.size();
    for (size_t i = 0; i < n;) {
        const unsigned char c = (unsigned char)s[i];
        if (c < 0x20 || c == 0x7f) {
            out.push_back(' ');
            ++i;
            continue;
        }
        // C1 controls (U+0080-U+009F, NEL among them) and the Arabic letter mark.
        if (c == 0xC2 && i + 1 < n && (unsigned char)s[i + 1] >= 0x80 && (unsigned char)s[i + 1] <= 0x9F) {
            out.push_back(' ');
            i += 2;
            continue;
        }
        if (c == 0xD8 && i + 1 < n && (unsigned char)s[i + 1] == 0x9C) {
            out.push_back(' ');
            i += 2;
            continue;
        }
        if (c == 0xE2 && i + 2 < n) {
            const unsigned char b = (unsigned char)s[i + 1];
            const unsigned char d = (unsigned char)s[i + 2];
            // U+200E/F marks, U+2028/9 line and paragraph separators,
            // U+202A-E embeddings/overrides, U+2066-9 isolates.
            const bool hit = (b == 0x80 && (d == 0x8E || d == 0x8F || (d >= 0xA8 && d <= 0xAE))) || (b == 0x81 && d >= 0xA6 && d <= 0xA9);
            if (hit) {
                out.push_back(' ');
                i += 3;
                continue;
            }
        }
        out.push_back((char)c);
        ++i;
    }
    return out;
}

bool AutomationCaller::Trusted(AutomationApproval mode) const {
    if (kind == Kind::InProcess) return true;
    switch (mode) {
    case AutomationApproval::Off: return true;
    case AutomationApproval::Auto: return kind == Kind::Local;
    case AutomationApproval::On: return false;
    }
    return false;
}

AutomationApproval AutomationApprovalFromInt(int v) {
    switch (v) {
    case 1: return AutomationApproval::On;
    case 2: return AutomationApproval::Off;
    default: return AutomationApproval::Auto;
    }
}

bool IsLoopbackAddress(const std::string& address) {
    std::string a = Lower(Trim(address));
    if (a.rfind("::ffff:", 0) == 0) a = a.substr(7);
    if (a == "::1" || a == "[::1]" || a == "localhost") return true;
    // 127.0.0.0/8
    if (a.rfind("127.", 0) == 0) {
        int dots = 0;
        for (char c : a) {
            if (c == '.') ++dots;
            else if (!std::isdigit((unsigned char)c)) return false;
        }
        return dots == 3;
    }
    return false;
}

bool IsLoopbackHostHeader(const std::string& host) {
    std::string h = Lower(Trim(host));
    if (h.empty()) return true; // HTTP/1.0 clients send none; browsers always do
    if (h[0] == '[') {
        size_t close = h.find(']');
        if (close == std::string::npos) return false;
        return h.substr(1, close - 1) == "::1";
    }
    size_t colon = h.find(':');
    if (colon != std::string::npos) h = h.substr(0, colon);
    if (h == "localhost" || h == "localhost.") return true;
    return IsLoopbackAddress(h);
}

AutomationCaller ClassifyAutomationCaller(const std::string& peerAddress,
                                          const std::function<std::string(const std::string&)>& header) {
    AutomationCaller c;
    const std::string origin = Trim(header("Origin"));
    const bool fetchMeta = !Trim(header("Sec-Fetch-Site")).empty() || !Trim(header("Sec-Fetch-Mode")).empty();
    const std::string host = Trim(header("Host"));
    const std::string agent = Trim(header("User-Agent"));
    std::string peer = Trim(peerAddress);
    if (Lower(peer).rfind("::ffff:", 0) == 0) peer = peer.substr(7);

    c.origin = origin;
    if (!IsLoopbackAddress(peer)) {
        c.kind = AutomationCaller::Kind::Remote;
        const std::string where = peer.empty() ? std::string("an unknown address") : ForDisplay(peer);
        if (!origin.empty()) {
            c.id = "origin:" + origin + "@" + peer;
            c.description = "A web page at " + ForDisplay(origin) + " on the computer at " + where;
        } else if (fetchMeta || agent.rfind("Mozilla/", 0) == 0) {
            // A link or <img> from any page open on that computer: it must
            // not ride on a grant for the computer's programs.
            c.id = "browser@" + peer;
            c.description = "A web page on the computer at " + where + " (the browser didn't say which)";
        } else {
            c.id = "host:" + peer;
            c.description = "The computer at " + where;
        }
        return c;
    }
    c.foreignHost = !IsLoopbackHostHeader(host);
    if (!origin.empty()) {
        c.kind = AutomationCaller::Kind::Browser;
        c.id = "origin:" + origin;
        c.description = origin == "null" ? std::string("A web page with no address (a local file or sandboxed frame)")
                                         : "A web page at " + ForDisplay(origin);
        return c;
    }
    if (c.foreignHost) {
        c.kind = AutomationCaller::Kind::Browser;
        c.id = "hostname:" + Lower(host);
        c.description = "A web page using the address " + ForDisplay(host);
        return c;
    }
    if (fetchMeta || agent.rfind("Mozilla/", 0) == 0) {
        // A plain link or <img> request: the browser names no origin.
        c.kind = AutomationCaller::Kind::Browser;
        c.id = "browser";
        c.description = "A web page (the browser didn't say which)";
        return c;
    }
    c.kind = AutomationCaller::Kind::Local;
    c.id = "local";
    c.description = "A program on this computer";
    return c;
}

bool AutomationNeedsGrantForForeignHost(const AutomationCaller& caller, bool consentRequired, const std::string& cmd) {
    if (!caller.foreignHost || !consentRequired || caller.kind == AutomationCaller::Kind::InProcess) return false;
    return cmd != "getVersion" && cmd != "requestEditSession" && cmd != "getEditSession" && cmd != "OPTIONS";
}

bool IsSharedAutomationCallerId(const std::string& id) {
    return id == "browser" || id.rfind("browser@", 0) == 0 || id == "origin:null" || id.rfind("origin:null@", 0) == 0;
}

std::string AutomationCallerPeer(const std::string& id) {
    std::string peer;
    if (id.rfind("host:", 0) == 0) {
        peer = id.substr(5);
    } else {
        const size_t at = id.rfind('@');
        if (at == std::string::npos || (id.rfind("origin:", 0) != 0 && id.rfind("browser@", 0) != 0)) return {};
        peer = id.substr(at + 1);
    }
    if (peer.empty() || IsLoopbackAddress(peer)) return {};
    for (unsigned char c : peer) {
        if (!std::isalnum(c) && c != ':' && c != '.' && c != '%' && c != '-') return {};
    }
    return peer;
}

bool IsAutomationReadOnlyCommand(const std::string& cmd) {
    static const std::set<std::string> reads = {
        "getVersion",
        "getOpenSequence",
        "getModels",
        "getModel",
        "getViews",
        "getControllers",
        "getControllerIPs",
        "getControllerPortMap",
        "getEffectIDs",
        "getEffectSettings",
        "getShowFolder",
        "getFseqDirectory",
        "getMedia",
        "getMediaIssues",
        "e131Tag",
        "getE131Tag",
        "jukeboxButtonTooltips",
        "getJukeboxButtonTooltips",
        "jukeboxButtonEffectPresent",
        "getJukeboxButtonEffectPresent",
    };
    return reads.count(cmd) != 0;
}
