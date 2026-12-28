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

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <numeric>
#include <string>
#include <vector>
#include <regex>

extern const std::string xlEMPTY_STRING;

// RFC 4122 v4 UUID, lower-case, dash-separated. Random only -- carries no
// machine, user or time component.
std::string GenerateGuid();

//namespace string_utils
//{
    inline bool isHexChar(char c)
    {
        return ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'));
    }

    inline char HexToChar(char c)
    {
        if (c >= '0' && c <= '9')
        {
            return (int)c - 0x30;
        }
        if (c >= 'A' && c <= 'F')
        {
            return (int)c - 65 + 10;
        }
        return (int)c - 97 + 10;
    }

    // Bytes in the UTF-8 sequence starting at s[i], from its lead byte; a stray
    // continuation byte, an invalid lead byte or a sequence cut off by the end of
    // the string counts as one byte. Text drawing splits strings into code points
    // with this, so the Text effect and every text backend must agree on it.
    inline size_t UTF8SequenceLength(const std::string& s, size_t i) {
        unsigned char b = (unsigned char)s[i];
        size_t len = b < 0x80 ? 1 : (b & 0xE0) == 0xC0 ? 2 : (b & 0xF0) == 0xE0 ? 3 : (b & 0xF8) == 0xF0 ? 4 : 1;
        return i + len <= s.size() ? len : 1;
    }

    // The code point in the UTF8SequenceLength(s, i) bytes at s[i]; a one-byte
    // invalid sequence gives that byte's value.
    inline uint32_t UTF8CodePointAt(const std::string& s, size_t i) {
        size_t len = UTF8SequenceLength(s, i);
        uint32_t cp = (unsigned char)s[i];
        if (len == 1) return cp;
        cp &= 0x7Fu >> len;
        for (size_t k = 1; k < len; ++k) {
            cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
        }
        return cp;
    }

    // Bytes in the letter a reader sees (a grapheme cluster) starting at s[i],
    // with the number of code points it holds in *codePoints. A letter keeps the
    // marks that attach to it: combining diacritics, variation selectors, emoji
    // skin tones and tag characters, ZWJ and the pictograph a ZWJ joins, and the
    // second half of a regional-indicator flag. This is the part of Unicode's
    // UAX #29 that Latin text and emoji need; spacing vowel signs (Devanagari,
    // Thai...) still split one code point per letter.
    inline size_t UTF8LetterLength(const std::string& s, size_t i, size_t* codePoints = nullptr) {
        auto isRegional = [](uint32_t c) { return c >= 0x1F1E6 && c <= 0x1F1FF; };
        auto isExtend = [](uint32_t c) {
            return (c >= 0x0300 && c <= 0x036F) || (c >= 0x1AB0 && c <= 0x1AFF) || (c >= 0x1DC0 && c <= 0x1DFF) ||
                   (c >= 0x20D0 && c <= 0x20FF) || (c >= 0xFE00 && c <= 0xFE0F) || (c >= 0xFE20 && c <= 0xFE2F) ||
                   (c >= 0x1F3FB && c <= 0x1F3FF) || (c >= 0xE0020 && c <= 0xE007F) || (c >= 0xE0100 && c <= 0xE01EF) ||
                   c == 0x200C || c == 0x200D;
        };
        auto isPictographic = [](uint32_t c) {
            return (c >= 0x2190 && c <= 0x2BFF) || (c >= 0x1F000 && c <= 0x1FFFF) || c == 0x00A9 || c == 0x00AE ||
                   c == 0x203C || c == 0x2049 || c == 0x2122 || c == 0x2139 || c == 0x3030 || c == 0x303D ||
                   c == 0x3297 || c == 0x3299;
        };
        size_t p = i + UTF8SequenceLength(s, i);
        size_t n = 1;
        bool pairFlag = isRegional(UTF8CodePointAt(s, i));
        while (p < s.size()) {
            uint32_t c = UTF8CodePointAt(s, p);
            if (pairFlag && isRegional(c)) {
                pairFlag = false;
            } else if (isExtend(c)) {
                pairFlag = false;
                if (c == 0x200D) {
                    size_t next = p + UTF8SequenceLength(s, p);
                    if (next < s.size() && isPictographic(UTF8CodePointAt(s, next))) {
                        p = next;
                        ++n;
                    }
                }
            } else {
                break;
            }
            p += UTF8SequenceLength(s, p);
            ++n;
        }
        if (codePoints) *codePoints = n;
        return p - i;
    }

    inline int CountChar(const std::string& s, char c) {
        return static_cast<int>(std::count(begin(s), end(s), c));
    }

    inline size_t CountStrings(const std::string& what, const std::string& in)
    {
        size_t count = 0;
        size_t pos = 0;
        while ((pos = in.find(what, pos)) != std::string::npos) {
            count++;
            pos += what.size();
        }
        return count;
    }

    inline char HexToChar(char c1, char c2) {
        return (HexToChar(c1) << 4) + HexToChar(c2);
    }

    inline std::string PadLeft(const std::string& str, char with, size_t sz)
    {
        auto res = str;
        while (res.size() < sz) res = with + res;
        return res;
    }

    inline bool Contains(const std::string& in, const std::string& contains) noexcept {
        return in.find(contains) != std::string::npos;
    }

    inline bool ContainsBetweenCommas(const std::string& in, const std::string& contains) noexcept
    {
        size_t idx = 0;
        while (idx < in.length()) {
            size_t nidx = in.find(',', idx);
            if (nidx == std::string::npos) {
                nidx = in.length();
            }
            if (nidx - idx == contains.length() &&
                in.substr(idx, nidx - idx) == contains)
            {
                return true;
            }
            idx = nidx + 1;
        }
        return false;
    }

    inline bool Contains(const std::wstring& in, const std::wstring& contains) noexcept
    {
        return in.find(contains) != std::wstring::npos;
    }

    inline bool hasAlpha(const std::string& s) {
        for (auto c : s) {
            if (std::isalpha(c)) {
                return true;
            }
        }
        return false;
    }

    inline std::string StripAllBut(const std::string& in, const std::string& but)
    {
        std::string res;

        for (const auto c : in) {
            if (but.find(c) != std::string::npos) {
                res += c;
            }
        }

        return res;
    }

    inline bool StartsWith(const std::string& in, const std::string& startswith) noexcept
    {
        return in.size() >= startswith.size() && in.substr(0, startswith.size()) == startswith;
    }

    inline std::string AfterFirst(const std::string& in, char c)
    {
        auto pos = in.find(c);
        if (pos == std::string::npos) return "";
        return in.substr(pos+1);
    }

    inline std::string BeforeFirst(const std::string& in, char c)
    {
        auto pos = in.find(c);
        if (pos == std::string::npos) return in;
        return in.substr(0, pos);
    }

    inline bool EndsWith(const std::string& in, const std::string& endswith) noexcept
    {
        return in.size() >= endswith.size() && in.substr(in.size() - endswith.size()) == endswith;
    }

    inline std::string AfterLast(const std::string& in, char c)
    {
        auto pos = in.find_last_of(c);
        if (pos == std::string::npos) return "";
        return in.substr(pos+1);
    }

    inline std::string BeforeLast(const std::string& in, char c)
    {
        auto pos = in.find_last_of(c);
        if (pos == std::string::npos) return "";
        return in.substr(0, pos);
    }

    inline void Replace(std::string& in, const std::string& what, const std::string& with)
    {
        auto pos = in.find(what);

        // Repeat till end is reached
        while (pos != std::string::npos)
        {
            // Replace this occurrence of Sub String
            in.replace(pos, what.size(), with);
            // Get the next occurrence from the current position
            pos = in.find(what, pos + with.size());
        }
    }

    inline void Replace(std::wstring& in, const std::wstring& what, const std::wstring& with)
    {
        auto pos = in.find(what);

        // Repeat till end is reached
        while (pos != std::wstring::npos)
        {
            // Replace this occurrence of Sub String
            in.replace(pos, what.size(), with);
            // Get the next occurrence from the current position
            pos = in.find(what, pos + with.size());
        }
    }

    // An address for the log: a user:password@ in it is replaced by ***@, and with
    // hideQuery the query too, for a caller that has a password in there. The address
    // can be a bare host. A password typed with an unescaped / ? or # hides where it
    // ends, so when in doubt everything up to the last @ goes.
    inline std::string UrlForLog(const std::string& url, bool hideQuery = false)
    {
        const auto npos = std::string::npos;
        size_t start = 0;
        size_t end = url.find_first_of("/?#");
        if (end != npos && end > 0 && url[end] == '/' && url[end - 1] == ':') {
            start = url.find_first_not_of('/', end);
            if (start == npos) {
                return url;
            }
            end = url.find_first_of("/?#", start);
        }

        const std::string host = url.substr(start, end == npos ? npos : end - start);
        const size_t bracket = StartsWith(host, "[") ? host.find(']') : npos;
        const size_t colon = host.find(':', bracket == npos ? 0 : bracket);
        bool plain = host.find('@') == npos;
        if (plain && colon != npos) {
            const std::string port = host.substr(colon + 1);
            plain = !port.empty() && port.size() <= 5 && port.find_first_not_of("0123456789") == npos &&
                    std::strtol(port.c_str(), nullptr, 10) <= 65535 && (end == npos || url[end] == '/');
        }

        const std::string proxy = "/proxy/";
        if (plain && end != npos && url.compare(end, proxy.size(), proxy) == 0) {
            const size_t target = end + proxy.size();
            return url.substr(0, target) + UrlForLog(url.substr(target), hideQuery);
        }

        const size_t query = hideQuery ? url.find('?', start) : npos;
        std::string res = url.substr(0, query);
        const size_t at = url.rfind('@');
        if (!plain && at != npos && at >= start) {
            res.replace(start, at < res.size() ? at - start : npos, "***");
        }
        return query == npos ? res : res + "?***";
    }

    // A text for the log that can have addresses in it, see UrlForLog.
    inline std::string TextForLog(const std::string& text)
    {
        std::string res;
        for (size_t pos = 0; pos < text.size();) {
            size_t end = text.find_first_of(" \t\r\n", pos);
            if (end == std::string::npos) {
                end = text.size();
            }
            const std::string word = text.substr(pos, end - pos);
            res += word.find(':') < word.find('@') ? UrlForLog(word) : word;
            if (end < text.size()) {
                res += text[end];
            }
            pos = end + 1;
        }
        return res;
    }

    inline std::string Capitalise(const std::string& input) noexcept
    {
        std::string res;
        char last = ' ';
        for (const auto c : input)
        {
            if (last == ' ' || last == '\t' || last == '\n' || last == '\r')
            {
                res += ::toupper(c);
            }
            else
            {
                res += ::tolower(c);
            }

            last = c;
        }
        return res;
    }

    inline std::string Lower(const std::string& input) noexcept
    {
        std::string res;
        for (const auto c : input)
        {
            res += ::tolower(c);
        }
        return res;
    }

    inline std::string Upper(const std::string& input) noexcept {
        std::string res;
        for (const auto c : input) {
            res += ::toupper(c);
        }
        return res;
    }

    inline std::string Trim(const std::string& input)
    {
        if (input.empty()) return "";

        size_t firstnonblank = 0;
        size_t lastnonblank = input.size();

        while (firstnonblank < input.size() && (input[firstnonblank] == ' ' || input[firstnonblank] == '\t')) { firstnonblank++; }
        if (firstnonblank == input.size()) return "";
        lastnonblank = input.size() - 1;
        while (lastnonblank > 0 && (input[lastnonblank] == ' ' || input[lastnonblank] == '\t')) { --lastnonblank; }
        return input.substr(firstnonblank, lastnonblank - firstnonblank + 1);
    }
    inline void Split(const std::string &frag, char splitBy, std::vector<std::string>& tokens, bool trim = false)
    {
        if (frag.empty()) {
            tokens.push_back(std::string());
            return;
        }
        // Loop infinitely - break is internal.
        size_t lastIdx = 0;
        while (true) {
            size_t splitAt = frag.find_first_of(splitBy, lastIdx);
            // If we didn't find a new split point...
            if (splitAt == std::string::npos) {
                std::string f = frag.substr(lastIdx);
                tokens.push_back(trim ? Trim(f) : f);
                break;
            }
            std::string newf = frag.substr(lastIdx, splitAt - lastIdx);
            if (trim) {
                newf = Trim(newf);
            }
            tokens.push_back(newf);
            lastIdx = splitAt + 1;
        }
    }
    inline std::vector<std::string> Split(const std::string &frag, char splitBy, bool trim = false) {
        std::vector<std::string> r;
        Split(frag, splitBy, r, trim);
        return r;
    }

    template <class T>
    inline std::string Join(T const &strings, std::string delim)
    {
        if (strings.empty()) {
            return std::string();
        }
        auto begin = strings.begin();
        ++begin;
        return std::accumulate(begin, strings.end(), strings.front(),
            [&delim](std::string x, std::string y) {
                return x + delim + y;
            }
        );
    }

    inline bool char_equals_ignore_case(char a, char b)
    {
        return std::tolower(static_cast<unsigned char>(a)) ==
               std::tolower(static_cast<unsigned char>(b));
    }

    inline bool EqualsIgnoreCase(std::string_view lhs, std::string_view rhs)
    {
        return std::ranges::equal(lhs, rhs, char_equals_ignore_case);
    }

    inline const char* const toStr(bool b) {
        return b ? "true" : "false";
    }
    //};
