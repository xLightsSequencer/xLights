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

// Parsing / resolution helpers for the fade-in and fade-out transition times
// stored in T_TEXTCTRL_Fadein / T_TEXTCTRL_Fadeout.
//
// A fade time is normally a number of seconds.  A value beginning with '*'
// makes the time relative to the effect duration instead:
//
//   *      100% of the effect duration
//   */2    50% of the effect duration (one half)
//   */3    33.3% of the effect duration (one third)
//   */N    any positive divisor
//
// When both fades are dynamic they share the duration: with "*" on both sides
// each gets 50%.  A dynamic fade next to a fixed fade takes the remainder, so
// "*" plus a fixed 2s fade on a 10s effect resolves to 8s + 2s.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <string>
#include <string_view>

namespace fade {

    struct FadeValue {
        bool valid = false;
        bool dynamic = false;
        // Seconds for a fixed fade, fraction of the effect duration for a dynamic one.
        double value = 0.0;
    };

    struct ResolvedFadeTimes {
        double inSeconds = 0.0;
        double outSeconds = 0.0;
    };

    static inline std::string Trim(const std::string& text) {
        size_t begin = 0;
        size_t end = text.size();
        while (begin < end && std::isspace(static_cast<unsigned char>(text[begin]))) {
            ++begin;
        }
        while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
            --end;
        }
        return text.substr(begin, end - begin);
    }

    // Locale-independent decimal parser.  Settings are always written with '.'
    // while the C runtime's strtod() honours the process locale, which can expect
    // ',' on some Windows installs.
    static inline bool ParseNumber(std::string_view text, double& value) {
        size_t i = 0;
        bool negative = false;
        if (i < text.size() && (text[i] == '+' || text[i] == '-')) {
            negative = text[i] == '-';
            ++i;
        }

        bool hasDigit = false;
        double mantissa = 0.0;
        int exponent = 0;

        while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
            mantissa = mantissa * 10.0 + (text[i] - '0');
            hasDigit = true;
            ++i;
        }
        if (i < text.size() && text[i] == '.') {
            ++i;
            while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
                mantissa = mantissa * 10.0 + (text[i] - '0');
                --exponent;
                hasDigit = true;
                ++i;
            }
        }
        if (!hasDigit) {
            return false;
        }

        if (i < text.size() && (text[i] == 'e' || text[i] == 'E')) {
            ++i;
            bool exponentNegative = false;
            if (i < text.size() && (text[i] == '+' || text[i] == '-')) {
                exponentNegative = text[i] == '-';
                ++i;
            }
            if (i >= text.size() || text[i] < '0' || text[i] > '9') {
                return false;
            }
            int parsedExponent = 0;
            while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
                if (parsedExponent < 10000) {
                    parsedExponent = parsedExponent * 10 + (text[i] - '0');
                }
                ++i;
            }
            exponent += exponentNegative ? -parsedExponent : parsedExponent;
        }

        if (i != text.size()) {
            return false;
        }

        value = mantissa * std::pow(10.0, exponent);
        if (negative) {
            value = -value;
        }
        return true;
    }

    static inline FadeValue Parse(const std::string& text) {
        FadeValue result;
        const std::string trimmed = Trim(text);
        if (trimmed.empty()) {
            result.valid = true;
            return result;
        }

        if (trimmed.front() == '*') {
            result.dynamic = true;
            if (trimmed.size() == 1) {
                result.valid = true;
                result.value = 1.0;
                return result;
            }
            if (trimmed[1] == '/') {
                double divisor = 0.0;
                if (ParseNumber(std::string_view(trimmed).substr(2), divisor) && divisor > 0.0) {
                    result.valid = true;
                    result.value = 1.0 / divisor;
                }
            }
            return result;
        }

        double seconds = 0.0;
        if (ParseNumber(trimmed, seconds)) {
            result.valid = true;
            result.value = seconds;
        }
        return result;
    }

    static inline bool IsDynamic(const std::string& text) {
        return Parse(text).dynamic;
    }

    static inline ResolvedFadeTimes Resolve(const std::string& inText,
                                            const std::string& outText,
                                            double durationSeconds) {
        ResolvedFadeTimes result;

        const FadeValue in = Parse(inText);
        const FadeValue out = Parse(outText);

        // Preserve the historical behavior for fixed-only fades, including values
        // longer than the effect (Check Sequence reports those).
        if (!in.dynamic && !out.dynamic) {
            result.inSeconds = in.valid ? std::max(0.0, in.value) : 0.0;
            result.outSeconds = out.valid ? std::max(0.0, out.value) : 0.0;
            return result;
        }

        if (!(durationSeconds > 0.0)) {
            return result;
        }

        auto fractionOf = [durationSeconds](const FadeValue& v) {
            if (v.dynamic) {
                return v.valid ? std::max(0.0, v.value) : 0.0;
            }
            if (!v.valid) {
                return 0.0;
            }
            return std::min(1.0, std::max(0.0, v.value / durationSeconds));
        };

        double inFraction = fractionOf(in);
        double outFraction = fractionOf(out);

        const double total = inFraction + outFraction;
        if (total > 1.0) {
            if (in.dynamic && out.dynamic) {
                // Both fades scale so they share the effect exactly.  "*" on both
                // sides becomes 50% / 50%.
                inFraction /= total;
                outFraction /= total;
            } else if (in.dynamic) {
                inFraction = std::max(0.0, 1.0 - outFraction);
            } else {
                outFraction = std::max(0.0, 1.0 - inFraction);
            }
        }

        result.inSeconds = inFraction * durationSeconds;
        result.outSeconds = outFraction * durationSeconds;
        return result;
    }

    static inline int SecondsToSteps(double seconds, int frameTimeInMs) {
        if (frameTimeInMs <= 0 || seconds <= 0.0) {
            return 0;
        }
        double milliseconds = seconds * 1000.0;
        if (milliseconds > static_cast<double>(std::numeric_limits<int>::max())) {
            milliseconds = static_cast<double>(std::numeric_limits<int>::max());
        }
        return static_cast<int>(milliseconds) / frameTimeInMs;
    }

} // namespace fade
