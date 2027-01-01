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

#include <cstdint>
#include <string>
#include <vector>

#include "string_utils.h"

// The built-in bitmap fonts only hold ASCII, so an accented Latin letter is
// drawn as its ASCII base plus a mark.
struct LatinGlyph {
    char base = 0; // 0 = a character these fonts cannot show
    char mark = 0; // ` ' ^ " (diaeresis) ~ o (ring) , (cedilla), 0 = none
};

// Mark of a combining diacritic (U+0300...), 0 when it is not one we draw.
inline char LatinCombiningMark(uint32_t cp) {
    switch (cp) {
    case 0x300: return '`';
    case 0x301: return '\'';
    case 0x302: return '^';
    case 0x303: return '~';
    case 0x308: return '"';
    case 0x30A: return 'o';
    case 0x327: return ',';
    default: return 0;
    }
}

// Calls fn(LatinGlyph) for each glyph of a UTF-8 string, without allocating.
template<typename Fn>
void ForEachLatinGlyph(const std::string& text, Fn&& fn) {
    // U+00C0 to U+00FF; '?' = handled below or not available
    static const char BASES[] = "AAAAAA?CEEEEIIIIDNOOOOOxOUUUUY??"
                                "aaaaaa?ceeeeiiiidnooooo?ouuuuy?y";
    static const char MARKS[] = "`'^~\"o ,`'^\"`'^\" ~`'^~\"  `'^\"'  "
                                "`'^~\"o ,`'^\"`'^\" ~`'^~\"  `'^\"' \"";

    static_assert(sizeof(BASES) == 65 && sizeof(MARKS) == 65);

    for (size_t i = 0; i < text.size();) {
        const size_t len = UTF8SequenceLength(text, i);
        const uint32_t cp = UTF8CodePointAt(text, i);
        i += len;
        if (cp < 0x80) {
            LatinGlyph g{ (char)cp, 0 };
            if (i < text.size() && (unsigned char)text[i] >= 0x80) {
                g.mark = LatinCombiningMark(UTF8CodePointAt(text, i));
                if (g.mark != 0) {
                    i += UTF8SequenceLength(text, i);
                }
            }
            fn(g);
            continue;
        }
        if (len == 1) {
            if (cp >= 0xC2 && cp <= 0xF4 && text.size() - i < 3) {
                return; // a letter cut off by a caller trimming bytes to fit
            }
            fn(LatinGlyph{});
            continue;
        }
        if (cp >= 0xC0 && cp <= 0xFF && BASES[cp - 0xC0] != '?') {
            const char mark = MARKS[cp - 0xC0];
            fn(LatinGlyph{ BASES[cp - 0xC0], mark == ' ' ? (char)0 : mark });
            continue;
        }
        const char* plain = nullptr;
        switch (cp) {
        case 0xA0: case 0x2009: case 0x202F: plain = " "; break;
        case 0xA1: plain = "!"; break;
        case 0xAB: plain = "<<"; break;
        case 0xBB: plain = ">>"; break;
        case 0xBF: plain = "?"; break;
        case 0xC6: plain = "AE"; break;
        case 0xDF: plain = "ss"; break;
        case 0xE6: plain = "ae"; break;
        case 0x152: plain = "OE"; break;
        case 0x153: plain = "oe"; break;
        case 0x178: fn(LatinGlyph{ 'Y', '"' }); continue;
        case 0x2013: case 0x2014: plain = "-"; break;
        case 0x2018: case 0x2019: plain = "'"; break;
        case 0x201C: case 0x201D: plain = "\""; break;
        case 0x2026: plain = "..."; break;
        default: break;
        }
        if (plain == nullptr) {
            fn(LatinGlyph{});
            continue;
        }
        for (; *plain != 0; ++plain) {
            fn(LatinGlyph{ *plain, 0 });
        }
    }
}
