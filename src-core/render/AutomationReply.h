/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#pragma once

#include <cctype>
#include <string>

#include "nlohmann/json.hpp"

// Header-only so that xlDo, which compiles only a couple of files, can use it.

// Text as a JSON string literal. Messages carry file paths and names, so they
// must be escaped; invalid UTF-8 is replaced instead of throwing.
inline std::string AutomationJsonString(const std::string& text) {
    return nlohmann::json(text).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

// {"<key>":"<text>"}, the reply body a JSON caller gets for a text message.
inline std::string AutomationTextMemberJson(const std::string& key, const std::string& text) {
    return "{\"" + key + "\":" + AutomationJsonString(text) + "}";
}

// Builds the "{"res":<code>, ...}" JSON body ProcessAutomation's sendResponse
// callback describes, shared by every caller of ProcessAutomation (the plain
// REST endpoints, POST /xlDoAutomation, Lua/Python scripts and the MCP
// tools/call bridge) so they all render a command's result identically.
inline std::string BuildAutomationResponseJson(int responseCode, const std::string& jsonKey, const std::string& msg, bool isJson) {
    const std::string res = "{\"res\":" + std::to_string(responseCode);
    if (isJson) {
        if (jsonKey.empty()) {
            const size_t first = msg.find_first_not_of(" \t\r\n", 1);
            if (first == std::string::npos || msg[first] == '}') {
                return res + "}";
            }
            return res + "," + msg.substr(1);
        }
        return res + ",\"" + jsonKey + "\":" + msg + "}";
    }
    return res + ",\"" + jsonKey + "\":" + AutomationJsonString(msg) + "}";
}

// Exit codes are part of xlDo's documented contract: 0 = xLights answered
// res 200, 1 = no usable answer from xLights (not running, timed out,
// unreadable reply, bad xlDo arguments), 2 = xLights answered with an error.
struct XlDoReply {
    std::string text;
    bool isJson = true; // false only for the raw reply of a successful URL-style command
    int exitCode = 0;
};

inline std::string XlDoErrorJson(const std::string& msg) {
    return "{\"res\":-1,\"msg\":" + AutomationJsonString(msg) + "}";
}

// httpCode is 0 when no HTTP answer arrived; transportError is curl's reason.
inline XlDoReply XlDoReplyFor(const std::string& body, int httpCode, bool jsonRequest,
                              const std::string& transportError, const std::string& where) {
    // A transfer can fail after the status line arrived (timeout, dropped
    // connection), so curl's error counts even when there is an HTTP code.
    if (httpCode == 0 || !transportError.empty()) {
        std::string why = transportError.empty() ? std::string("no reply") : transportError;
        std::string msg = std::string(httpCode == 0 ? "No reply" : "No complete reply") + " from xLights at " + where + " (" + why + ").";
        if (httpCode == 0) {
            msg += " Is xLights running, with its automation port (A or B) on?";
        }
        return { XlDoErrorJson(msg), true, 1 };
    }
    if (!jsonRequest && httpCode == 200) {
        return { body, false, 0 };
    }

    nlohmann::ordered_json val;
    bool isObject = false;
    try {
        val = nlohmann::ordered_json::parse(body);
        isObject = val.is_object();
    } catch (const std::exception&) {
    }
    auto unreadable = [&](int res, const std::string& msg, int exitCode) {
        nlohmann::ordered_json err;
        err["res"] = res;
        err["msg"] = msg;
        // Enough to recognise an error page by, not the whole of it.
        err["reply"] = body.size() > 1000 ? body.substr(0, 1000) + "..." : body;
        return XlDoReply{ err.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace), true, exitCode };
    };
    if (!isObject) {
        if (httpCode == 200) {
            return unreadable(-1, "xLights's reply is not a JSON object.", 1);
        }
        // URL-style commands are answered in plain text: that text is the message.
        std::string text = body;
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) {
            text.pop_back();
        }
        if (!jsonRequest && !text.empty() && text[0] != '<') {
            nlohmann::ordered_json err;
            err["res"] = httpCode;
            err["msg"] = text;
            return { err.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace), true, 2 };
        }
        return unreadable(httpCode, "xLights answered HTTP " + std::to_string(httpCode) + " without a JSON reply.", 2);
    }

    std::string text = body;
    if (!val.contains("res")) {
        nlohmann::ordered_json withRes;
        withRes["res"] = httpCode;
        for (auto& [k, v] : val.items()) {
            withRes[k] = v;
        }
        val = std::move(withRes);
        text = val.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    }
    if (!val["res"].is_number()) {
        return unreadable(-1, "xLights's reply has no usable result code.", 1);
    }
    return { text, true, val["res"].get<double>() == 200.0 ? 0 : 2 };
}

// One line of the script file xlDo -s writes, or "" for a member it can't set
// (not a string or integer, or a name the shell can't use). cmd's
// set "name=value" keeps & | < > literal, but a quote in the value would end
// the quoting early (so it becomes ') and a script file still expands %.
// sh needs the value single-quoted.
inline std::string XlDoScriptLine(const std::string& key, const nlohmann::json& value, bool windows) {
    if (key.empty() || !(std::isalpha((unsigned char)key[0]) || key[0] == '_')) {
        return "";
    }
    for (char c : key) {
        if (!(std::isalnum((unsigned char)c) || c == '_')) {
            return "";
        }
    }
    std::string v;
    if (value.is_string()) {
        v = value.get<std::string>();
        for (char& c : v) {
            if (c == '\r' || c == '\n') {
                c = ' ';
            }
        }
    } else if (value.is_number_integer()) {
        v = value.dump();
    } else {
        return "";
    }
    std::string out;
    if (windows) {
        for (char c : v) {
            out += c == '"' ? '\'' : c;
            if (c == '%') {
                out += '%';
            }
        }
        return "@set \"" + key + "=" + out + "\"\n";
    }
    for (char c : v) {
        if (c == '\'') {
            out += "'\\''";
        } else {
            out += c;
        }
    }
    return "export " + key + "='" + out + "'\n";
}
