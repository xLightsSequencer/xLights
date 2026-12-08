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

// Who sent an automation request over HTTP (render/AutomationCaller.h), and
// carrying that through the automation parameters to the dispatcher.

#include <map>
#include <string>

#include "../../dependencies/wxHTTPServer/wxhttpserver.h"
#include "render/AutomationCaller.h"

// A request header by name, ignoring case (the server's own lookup doesn't).
inline std::string AutomationRequestHeader(const HttpRequest& request, const std::string& name) {
    const HttpHeaders& headers = request.Headers();
    for (size_t i = 0; i < headers.Count(); ++i) {
        wxString line = headers[(int)i]; // "Key: Value\r\n"
        int colon = line.Find(':');
        if (colon == wxNOT_FOUND || line.Left(colon).CmpNoCase(wxString(name)) != 0) {
            continue;
        }
        wxString value = line.Mid(colon + 1);
        value.Trim(true).Trim(false);
        return value.ToStdString();
    }
    return {};
}

inline AutomationCaller AutomationCallerOf(HttpConnection& connection, const HttpRequest& request) {
    return ClassifyAutomationCaller(connection.Address().IPAddress().ToStdString(),
                                    [&request](const std::string& name) { return AutomationRequestHeader(request, name); });
}

// Callers can't supply "_" parameters (they are stripped when parsed), so
// these can only come from here.
inline void MarkAutomationCaller(std::map<std::string, std::string>& params, const AutomationCaller& caller) {
    const char* kind = "remote";
    switch (caller.kind) {
    case AutomationCaller::Kind::InProcess: kind = "inprocess"; break;
    case AutomationCaller::Kind::Local: kind = "local"; break;
    case AutomationCaller::Kind::Browser: kind = "browser"; break;
    case AutomationCaller::Kind::Remote: kind = "remote"; break;
    }
    params["_CALLER_KIND"] = kind;
    params["_CALLER_ID"] = caller.id;
    params["_CALLER_DESC"] = caller.description;
    params["_ORIGIN"] = caller.origin;
    params["_CALLER_FOREIGN_HOST"] = caller.foreignHost ? "1" : "0";
}

// The caller marked in `params`. Scripts run inside xLights mark themselves
// _INPROCESS; anything unmarked is treated as an unknown remote caller.
inline AutomationCaller AutomationCallerFromParams(const std::map<std::string, std::string>& params) {
    auto get = [&params](const char* key) {
        auto it = params.find(key);
        return it == params.end() ? std::string() : it->second;
    };
    AutomationCaller c;
    if (get("_INPROCESS") == "1") {
        c.kind = AutomationCaller::Kind::InProcess;
        c.id = "script";
        c.description = "A script running in xLights";
        return c;
    }
    const std::string kind = get("_CALLER_KIND");
    c.kind = kind == "local" ? AutomationCaller::Kind::Local
           : kind == "browser" ? AutomationCaller::Kind::Browser
                               : AutomationCaller::Kind::Remote;
    c.id = get("_CALLER_ID");
    c.description = get("_CALLER_DESC");
    c.origin = get("_ORIGIN");
    c.foreignHost = get("_CALLER_FOREIGN_HOST") == "1";
    if (c.id.empty()) {
        c.kind = AutomationCaller::Kind::Remote;
        c.id = "unknown";
        c.description = "An unknown caller";
    }
    return c;
}
