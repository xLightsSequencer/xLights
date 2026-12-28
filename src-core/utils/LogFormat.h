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

// Header only: xlDo and xSchedule build CurlManager.cpp without the rest of src-core.

#include <cctype>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <spdlog/pattern_formatter.h>

// Where the user name of an address starts in a word whose last @ is at the given place,
// npos when there is no user name.
inline size_t FindLogin(std::string_view word, size_t at)
{
    constexpr size_t npos = std::string_view::npos;

    size_t start = word.find_first_not_of("'(<{#");
    const std::string_view path = word.substr(start + (word[start] == '[' ? 1 : 0));
    if (path.size() > 2 && std::isalpha(static_cast<unsigned char>(path[0])) && path[1] == ':' && (path[2] == '\\' || path[2] == '/')) {
        return npos; // C:\ or C:/
    }

    // http:// or http:/, a later :/ belongs to a password or a path
    const size_t scheme = word.find(':', start);
    if (scheme + 1 < at && scheme > start && word[scheme + 1] == '/' && word.find_first_of("/?#", start) > scheme) {
        start = word.find_first_not_of('/', scheme + 1);
    }

    while (start <= at) {
        const size_t end = word.find_first_of("/?#", start);
        const std::string_view host = word.substr(start, end - start);
        if (host.find('@') != npos) {
            return start;
        }
        const size_t ipv6 = word[start] == '[' ? host.find(']') : npos;
        const size_t colon = host.find(':', ipv6 == npos ? 0 : ipv6);
        if (colon != npos) {
            // Only a port can follow the host, anything else is a password
            // (the last @ is not in the host, so there is an end)
            const std::string_view port = host.substr(colon + 1);
            if (port.empty() || port.size() > 5 || port.find_first_not_of("0123456789") != npos || word[end] != '/') {
                return start;
            }
        }
        // An FPP has the address of a controller behind it in the path
        size_t next = npos;
        for (std::string_view proxy : { "/proxy/", "/api/proxies/" }) {
            if (word.substr(end, proxy.size()) == proxy) {
                next = end + proxy.size();
            }
        }
        start = next;
    }
    return npos;
}

// The text with the user:password@ of the addresses in it replaced by ***@. A / ? # or @ that
// isn't escaped in a password hides where it ends, so everything up to the last @ of the word goes.
inline std::string HidePasswords(std::string_view text)
{
    constexpr size_t npos = std::string_view::npos;

    std::string res;
    res.reserve(text.size());
    while (!text.empty()) {
        const size_t end = text.find_first_of(" \t\r\n\"");
        std::string_view word = text.substr(0, end);
        const size_t at = word.rfind('@');
        if (at != npos && word.find(':') < at) {
            const size_t login = FindLogin(word, at);
            if (login != npos) {
                res.append(word.substr(0, login)).append("***");
                word.remove_prefix(at);
            }
        }
        res.append(word);
        if (end == npos) {
            break;
        }
        res += text[end];
        text.remove_prefix(end + 1);
    }
    return res;
}

// The message of a log line, without passwords.
class LogMessageFlag final : public spdlog::custom_flag_formatter
{
public:
    void format(const spdlog::details::log_msg& msg, const std::tm&, spdlog::memory_buf_t& dest) override
    {
        const std::string_view text(msg.payload.data(), msg.payload.size());
        if (text.find('@') == std::string_view::npos) {
            dest.append(text.data(), text.data() + text.size());
            return;
        }
        const std::string masked = HidePasswords(text);
        dest.append(masked.data(), masked.data() + masked.size());
    }
    std::unique_ptr<spdlog::custom_flag_formatter> clone() const override
    {
        return std::make_unique<LogMessageFlag>();
    }
};

// Every sink the program logs to needs this one. A sink keeps its formatter when another logger
// shares it, but a new sink starts with spdlog's own. The default pattern gives the same text.
inline std::unique_ptr<spdlog::formatter> MakeLogFormatter(std::string pattern = "[%Y-%m-%d %H:%M:%S.%e] [%n] [%^%l%$] %v")
{
    auto formatter = std::make_unique<spdlog::pattern_formatter>();
    formatter->add_flag<LogMessageFlag>('v').set_pattern(std::move(pattern));
    return formatter;
}
