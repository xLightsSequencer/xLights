/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ExportTimeRange.h"

#include <algorithm>
#include <cctype>
#include <locale>
#include <sstream>
#include <utility>

namespace {

std::string Trim(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && std::isspace((unsigned char)s[b])) ++b;
    while (e > b && std::isspace((unsigned char)s[e - 1])) --e;
    return s.substr(b, e - b);
}

struct ReadTime {
    std::string text;                      // as given, for messages
    long long rounded = 0;                 // whole milliseconds
    std::pair<long long, long long> exact; // signed (whole, fraction in units of 1e-9 ms), for comparing
};

// nullopt with an empty `error` = not given. Milliseconds with an optional sign
// and fraction, rounded to whole milliseconds (down, or up with `roundUp`);
// parsed by hand because strtod follows the locale's decimal separator.
std::optional<ReadTime> ReadMS(const std::string& raw, const char* name, bool roundUp, std::string& error) {
    const std::string s = Trim(raw);
    if (s.empty() || s == "null") return std::nullopt;
    size_t i = 0;
    const bool negative = s[i] == '-';
    if (s[i] == '-' || s[i] == '+') ++i;
    long long v = 0;
    size_t digits = 0;
    for (; i < s.size() && std::isdigit((unsigned char)s[i]); ++i, ++digits) {
        if (v < 1000000000000LL) v = v * 10 + (s[i] - '0'); // past about 31 years it no longer matters
    }
    bool fraction = false;
    long long frac = 0;
    if (i < s.size() && s[i] == '.') {
        long long scale = 100000000;
        bool beyond = false; // a nonzero digit finer than 1e-9 ms
        for (++i; i < s.size() && std::isdigit((unsigned char)s[i]); ++i, ++digits) {
            fraction = fraction || s[i] != '0';
            if (scale > 0) {
                frac += (s[i] - '0') * scale;
                scale /= 10;
            } else {
                beyond = beyond || s[i] != '0';
            }
        }
        if (beyond) {
            ++frac; // keeps it ordered after the same value cut off at 1e-9 ms
        }
    }
    if (digits == 0 || i != s.size()) {
        error = std::string("'") + name + "' must be a time in milliseconds, not \"" + s + "\".";
        return std::nullopt;
    }
    ReadTime t;
    t.text = s;
    t.exact = negative ? std::make_pair(-v, -frac) : std::make_pair(v, frac);
    if (fraction && roundUp != negative) {
        ++v;
    }
    t.rounded = negative ? -v : v;
    return t;
}

} // namespace

std::optional<ExportFrameRange> ResolveExportFrameRange(const std::string& start, const std::string& end,
                                                        int frameMS, int numFrames, std::string& error) {
    error.clear();
    if (frameMS <= 0 || numFrames <= 0) {
        error = "The sequence has no frames to export.";
        return std::nullopt;
    }
    const long long durationMS = (long long)frameMS * numFrames;
    auto s = ReadMS(start, "start", false, error);
    if (!error.empty()) return std::nullopt;
    auto e = ReadMS(end, "end", true, error);
    if (!error.empty()) return std::nullopt;

    if (s && e && e->exact <= s->exact) {
        error = "'end' (" + e->text + " ms) must be after 'start' (" + s->text + " ms).";
        return std::nullopt;
    }
    const long long from = std::max(0LL, s ? s->rounded : 0);
    const long long to = std::min(durationMS, e ? e->rounded : durationMS);
    if (from >= durationMS) {
        error = "'start' (" + s->text + " ms) is past the end of the sequence (" + std::to_string(durationMS) + " ms).";
        return std::nullopt;
    }
    if (to <= 0) {
        error = "'end' (" + e->text + " ms) is before the start of the sequence.";
        return std::nullopt;
    }
    ExportFrameRange r;
    r.startFrame = (int)(from / frameMS);
    const int endFrame = (int)std::min<long long>(numFrames, (to + frameMS - 1) / frameMS);
    r.frameCount = std::max(1, endFrame - r.startFrame);
    return r;
}

std::optional<bool> ReadExportFlag(const std::string& value, const char* name, std::string& error) {
    error.clear();
    const std::string s = Trim(value);
    // A JSON 1.0 arrives as "1.000000".
    const std::string n = s.size() > 2 && s[1] == '.' && s.find_first_not_of('0', 2) == std::string::npos ? s.substr(0, 1) : s;
    if (s.empty() || s == "null" || s == "false" || n == "0") return false;
    if (s == "true" || n == "1") return true;
    error = std::string("'") + name + "' must be true or false, not \"" + s + "\".";
    return std::nullopt;
}

std::optional<double> ReadExportNumber(const std::string& value, const char* name, double min, double max, double fallback, std::string& error) {
    error.clear();
    const std::string s = Trim(value);
    if (s.empty() || s == "null") return fallback;
    // Not strtod, which follows the locale's decimal separator.
    std::istringstream in(s);
    in.imbue(std::locale::classic());
    double v = 0;
    if ((in >> v) && in.peek() == std::istringstream::traits_type::eof() && v >= min && v <= max) return v;
    std::ostringstream msg;
    msg.imbue(std::locale::classic());
    msg << "'" << name << "' must be a number from " << min << " to " << max << ", not \"" << s << "\".";
    error = msg.str();
    return std::nullopt;
}

std::optional<bool> ReadExportLimitedRange(const std::string& value, std::string& error) {
    error.clear();
    const std::string s = Trim(value);
    if (s.empty() || s == "null" || s == "limited") return true;
    if (s == "full") return false;
    error = "'range' must be \"limited\" or \"full\", not \"" + s + "\".";
    return std::nullopt;
}
