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
#include <functional>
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

    // Split a comma-joined list of names where a name may itself contain a
    // comma, such as the selected-sequence lists the Batch Render and FPP
    // Connect dialogs save ("Song One, Part Two.xsq").
    //
    // The list stays in the plain comma-joined format every xLights version has
    // written, so lists saved by older versions read correctly and lists saved
    // here still read in older versions. The comma ambiguity is resolved with
    // `isKnown`, which says whether a candidate is a real name: starting at each
    // piece, the shortest run of consecutive pieces whose comma-joined text is
    // known becomes one entry. A piece that starts no known run (a sequence
    // deleted since the list was saved) is skipped, so it cannot swallow the
    // entries after it.
    std::vector<std::string> SplitKnownCommaList(const std::string& list,
                                                 const std::function<bool(const std::string&)>& isKnown);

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
