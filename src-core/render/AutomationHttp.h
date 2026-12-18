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

// A minimal HTTP/1.1 server side for the automation API on hosts without the
// desktop's wx HTTP server (the iPad): an incremental request parser and a
// response writer. One request per connection (Connection: close); bodies
// need Content-Length (no chunked encoding).

#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

struct AutomationHttpRequest {
    std::string method;                                       // "GET", "POST", ...
    std::string target;                                       // as sent: "/path?query"
    std::string path;                                         // decoded, without the query
    std::map<std::string, std::string> query;                 // decoded
    std::vector<std::pair<std::string, std::string>> headers; // as sent
    std::string body;

    // The first header with this name, ignoring case; "" when absent.
    std::string Header(const std::string& name) const;
};

struct AutomationHttpResponse {
    int status = 200;
    std::string contentType = "application/json";
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
};

class AutomationHttpParser {
public:
    enum class State { NeedMore, Done, Error };

    static constexpr size_t kMaxHeaderBytes = 32 * 1024;
    static constexpr size_t kMaxBodyBytes = 48 * 1024 * 1024; // 32 MB of media as base64, plus the JSON around it

    // Adds received bytes; Done once a whole request has arrived.
    State Feed(const char* data, size_t size);
    State GetState() const { return _state; }
    const AutomationHttpRequest& Request() const { return _req; }
    // Once the headers are in (before the body): the request's headers and the
    // body size it announced, so a host can refuse a large body unread.
    bool HeadReceived() const { return _haveHead; }
    size_t ContentLength() const { return _contentLength; }
    // Why it failed, and the status to answer with (400, 413, 501).
    const std::string& Error() const { return _error; }
    int ErrorStatus() const { return _errorStatus; }

private:
    State Fail(int status, const std::string& why);
    bool ParseHead(const std::string& head);

    State _state = State::NeedMore;
    std::string _buf;
    bool _haveHead = false;
    size_t _bodyStart = 0;
    size_t _contentLength = 0;
    AutomationHttpRequest _req;
    std::string _error;
    int _errorStatus = 400;
};

std::string AutomationHttpStatusText(int status);
// The bytes to send: status line, Content-Type, Content-Length,
// Connection: close, the extra headers, the body.
std::string SerializeAutomationHttpResponse(const AutomationHttpResponse& response);
// Percent-decoding ("+" is a space only when `plusIsSpace`).
std::string AutomationUrlDecode(const std::string& s, bool plusIsSpace);
