/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "AutomationHttp.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace {

bool EqualsNoCase(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return false;
    }
    return true;
}

std::string Trim(const std::string& s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

int HexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

} // namespace

std::string AutomationHttpRequest::Header(const std::string& name) const {
    for (const auto& [k, v] : headers) {
        if (EqualsNoCase(k, name)) return v;
    }
    return {};
}

std::string AutomationUrlDecode(const std::string& s, bool plusIsSpace) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c == '%' && i + 2 < s.size()) {
            int hi = HexValue(s[i + 1]);
            int lo = HexValue(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back((char)(hi * 16 + lo));
                i += 2;
                continue;
            }
        }
        out.push_back(plusIsSpace && c == '+' ? ' ' : c);
    }
    return out;
}

AutomationHttpParser::State AutomationHttpParser::Fail(int status, const std::string& why) {
    _state = State::Error;
    _errorStatus = status;
    _error = why;
    return _state;
}

bool AutomationHttpParser::ParseHead(const std::string& head) {
    size_t lineEnd = head.find("\r\n");
    std::string requestLine = head.substr(0, lineEnd);
    size_t sp1 = requestLine.find(' ');
    size_t sp2 = sp1 == std::string::npos ? std::string::npos : requestLine.find(' ', sp1 + 1);
    if (sp1 == std::string::npos || sp2 == std::string::npos) {
        Fail(400, "Malformed request line.");
        return false;
    }
    _req.method = requestLine.substr(0, sp1);
    _req.target = requestLine.substr(sp1 + 1, sp2 - sp1 - 1);
    const std::string version = requestLine.substr(sp2 + 1);
    if (_req.method.empty() || _req.target.empty() || version.rfind("HTTP/1.", 0) != 0) {
        Fail(400, "Malformed request line.");
        return false;
    }
    size_t q = _req.target.find('?');
    _req.path = AutomationUrlDecode(_req.target.substr(0, q), false);
    if (q != std::string::npos) {
        std::string qs = _req.target.substr(q + 1);
        size_t pos = 0;
        while (pos <= qs.size()) {
            size_t amp = qs.find('&', pos);
            std::string pair = qs.substr(pos, amp == std::string::npos ? std::string::npos : amp - pos);
            if (!pair.empty()) {
                size_t eq = pair.find('=');
                std::string k = AutomationUrlDecode(pair.substr(0, eq), true);
                std::string v = eq == std::string::npos ? std::string() : AutomationUrlDecode(pair.substr(eq + 1), true);
                _req.query[k] = v;
            }
            if (amp == std::string::npos) break;
            pos = amp + 1;
        }
    }

    size_t pos = lineEnd == std::string::npos ? head.size() : lineEnd + 2;
    while (pos < head.size()) {
        size_t end = head.find("\r\n", pos);
        if (end == std::string::npos) end = head.size();
        std::string line = head.substr(pos, end - pos);
        pos = end + 2;
        if (line.empty()) continue;
        size_t colon = line.find(':');
        if (colon == std::string::npos || colon == 0) {
            Fail(400, "Malformed header.");
            return false;
        }
        _req.headers.emplace_back(Trim(line.substr(0, colon)), Trim(line.substr(colon + 1)));
    }

    if (!_req.Header("Transfer-Encoding").empty()) {
        Fail(501, "Chunked requests are not supported; send Content-Length.");
        return false;
    }
    const std::string cl = _req.Header("Content-Length");
    if (!cl.empty()) {
        char* endp = nullptr;
        unsigned long long n = std::strtoull(cl.c_str(), &endp, 10);
        if (endp == cl.c_str() || *endp != '\0') {
            Fail(400, "Bad Content-Length.");
            return false;
        }
        if (n > kMaxBodyBytes) {
            Fail(413, "Request body too large.");
            return false;
        }
        _contentLength = (size_t)n;
    }
    return true;
}

AutomationHttpParser::State AutomationHttpParser::Feed(const char* data, size_t size) {
    if (_state != State::NeedMore) return _state;
    _buf.append(data, size);
    if (!_haveHead) {
        size_t end = _buf.find("\r\n\r\n");
        if (end == std::string::npos) {
            if (_buf.size() > kMaxHeaderBytes) return Fail(413, "Request headers too large.");
            return _state;
        }
        if (end > kMaxHeaderBytes) return Fail(413, "Request headers too large.");
        if (!ParseHead(_buf.substr(0, end + 2))) return _state;
        _haveHead = true;
        _bodyStart = end + 4;
    }
    if (_buf.size() - _bodyStart >= _contentLength) {
        _req.body = _buf.substr(_bodyStart, _contentLength);
        // The request is complete; don't hold a second copy of a large body.
        std::string().swap(_buf);
        _state = State::Done;
    }
    return _state;
}

std::string AutomationHttpStatusText(int status) {
    switch (status) {
    case 200: return "OK";
    case 202: return "Accepted";
    case 204: return "No Content";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 409: return "Conflict";
    case 413: return "Payload Too Large";
    case 500: return "Internal Server Error";
    case 501: return "Not Implemented";
    case 503: return "Service Unavailable";
    default: return "Status";
    }
}

namespace {
// A header written from a value a client sent (CORS echoes Origin): any
// control character could end the line or the whole head, so none go out.
std::string HeaderText(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (c >= 0x20 && c != 0x7f) out.push_back((char)c);
    }
    return out;
}
} // namespace

std::string SerializeAutomationHttpResponse(const AutomationHttpResponse& r) {
    std::string out = "HTTP/1.1 " + std::to_string(r.status) + " " + AutomationHttpStatusText(r.status) + "\r\n";
    if (r.status != 204) {
        out += "Content-Type: " + r.contentType + "\r\n";
        out += "Content-Length: " + std::to_string(r.body.size()) + "\r\n";
    }
    out += "Connection: close\r\n";
    for (const auto& [k, v] : r.headers) {
        out += HeaderText(k) + ": " + HeaderText(v) + "\r\n";
    }
    out += "\r\n";
    if (r.status != 204) out += r.body;
    return out;
}
