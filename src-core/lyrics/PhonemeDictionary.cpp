/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "PhonemeDictionary.h"

#include <filesystem>
#include <fstream>
#include <string_view>

#include <log.h>

#include "../utils/AppCallbacks.h"
#include "../utils/ExternalHooks.h"
#include "../utils/string_utils.h"

namespace {

std::string FindFile(const std::string& filename, const std::vector<std::string>& searchDirs)
{
    for (const auto& dir : searchDirs) {
        if (dir.empty()) {
            continue;
        }
        std::filesystem::path p = std::filesystem::path(dir) / filename;
        std::string full = p.string();
        if (FileExists(full)) {
            return full;
        }
    }
    return {};
}

void StripTrailingCR(std::string& line)
{
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
        line.pop_back();
    }
}

std::vector<std::string> SplitWhitespace(const std::string& line)
{
    std::vector<std::string> out;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) {
            ++i;
        }
        size_t start = i;
        while (i < line.size() && line[i] != ' ' && line[i] != '\t') {
            ++i;
        }
        if (i > start) {
            out.emplace_back(line.substr(start, i - start));
        }
    }
    return out;
}

} // namespace

std::string LyricSeparatorsToSpaces(const std::string& text)
{
    static const std::string_view separators[] = {
        "\xE2\x80\x9C", "\xE2\x80\x9D", // double quotes
        "\xC2\xAB", "\xC2\xBB",         // guillemets
        "\xE2\x80\xA6",                 // ellipsis
        "\xE2\x80\x93", "\xE2\x80\x94", // dashes
        "\xC2\xA0", "\xE2\x80\xAF",     // no-break spaces
    };
    std::string out = text;
    for (const std::string_view sep : separators) {
        for (size_t pos = 0; (pos = out.find(sep, pos)) != std::string::npos; ++pos) {
            out.replace(pos, sep.size(), " ");
        }
    }
    return out;
}

static const std::string LYRIC_PUNCTUATION = "/#~@$%^*,!&-_+=[]{}()\":;.<>?`";

static std::string PlainApostrophes(std::string text)
{
    for (const std::string_view quote : { "\xE2\x80\x98", "\xE2\x80\x99" }) {
        for (size_t pos = 0; (pos = text.find(quote, pos)) != std::string::npos; ++pos) {
            text.replace(pos, quote.size(), "'");
        }
    }
    return text;
}

static std::string TrimChars(const std::string& text, const std::string& chars)
{
    const size_t first = text.find_first_not_of(chars);
    return first == std::string::npos ? std::string() : text.substr(first, text.find_last_not_of(chars) - first + 1);
}

std::string CleanLyricWord(const std::string& text)
{
    // A typographic separator is dropped, a real space is kept.
    std::string word;
    size_t i = 0;
    while (i < text.size()) {
        const size_t len = UTF8SequenceLength(text, i);
        const std::string letter = text.substr(i, len);
        i += len;
        if (letter == "\t") {
            word += ' ';
        } else if (len > 1 ? LyricSeparatorsToSpaces(letter) != " " : LYRIC_PUNCTUATION.find(letter) == std::string::npos) {
            word += letter;
        }
    }
    return PlainApostrophes(word);
}

static uint32_t UpperCodePoint(uint32_t c)
{
    auto in = [c](uint32_t first, uint32_t last) { return c >= first && c <= last; };
    const bool odd = (c & 1) != 0;

    if (in('a', 'z')) return c - 0x20;
    if (c < 0xE0) return c;
    // Latin
    if (in(0xE0, 0xFE)) return c == 0xF7 ? c : c - 0x20;
    if (c == 0xFF) return 0x178;
    if (c == 0x131) return 'I';
    if (c == 0x17F) return 'S';
    if (in(0x100, 0x12F) || in(0x132, 0x137) || in(0x14A, 0x177) || in(0x1A0, 0x1A5) || in(0x1DE, 0x1EF) ||
        in(0x1F8, 0x21F) || in(0x222, 0x233) || in(0x1E00, 0x1E95) || in(0x1EA0, 0x1EFF)) {
        return odd ? c - 1 : c;
    }
    if (in(0x139, 0x148) || in(0x179, 0x17E) || in(0x1AF, 0x1B0) || in(0x1CD, 0x1DC)) return odd ? c : c - 1;
    // Greek
    if (c == 0x3AC) return 0x386;
    if (in(0x3AD, 0x3AF)) return c - 0x25;
    if (c == 0x3C2) return 0x3A3;
    if (in(0x3B1, 0x3CB)) return c - 0x20;
    if (c == 0x3CC) return 0x38C;
    if (in(0x3CD, 0x3CE)) return c - 0x3F;
    // Cyrillic
    if (in(0x430, 0x44F)) return c - 0x20;
    if (in(0x450, 0x45F)) return c - 0x50;
    if (in(0x460, 0x481) || in(0x48A, 0x4BF) || in(0x4D0, 0x52F)) return odd ? c - 1 : c;
    if (in(0x4C1, 0x4CE)) return odd ? c : c - 1;
    if (c == 0x4CF) return 0x4C0;
    return c;
}

std::string UpperLyricWord(const std::string& word)
{
    std::string out;
    out.reserve(word.size());
    size_t i = 0;
    while (i < word.size()) {
        size_t len = UTF8SequenceLength(word, i);
        for (size_t k = 1; k < len; ++k) {
            if ((static_cast<unsigned char>(word[i + k]) & 0xC0) != 0x80) {
                len = 1;
            }
        }
        const uint32_t c = len == 1 ? static_cast<unsigned char>(word[i]) : UTF8CodePointAt(word, i);
        // A stray byte above 0x7F is not a letter.
        const uint32_t upper = len == 1 && c >= 0x80 ? c : UpperCodePoint(c);
        if (len > 1 && (c == 0xDF || c == 0x1E9E)) { // sharp s; some editors capitalise it as SS
            out += "SS";
        } else if (upper == c) {
            out.append(word, i, len);
        } else if (upper < 0x80) {
            out += static_cast<char>(upper);
        } else if (upper < 0x800) {
            out += static_cast<char>(0xC0 | (upper >> 6));
            out += static_cast<char>(0x80 | (upper & 0x3F));
        } else {
            out += static_cast<char>(0xE0 | (upper >> 12));
            out += static_cast<char>(0x80 | ((upper >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (upper & 0x3F));
        }
        i += len;
    }
    return out;
}

std::string PhonemeDictionary::Key(const std::string& word)
{
    return UpperLyricWord(PlainApostrophes(word));
}

void PhonemeDictionary::LoadDictionaries(const std::vector<std::string>& searchDirs,
                                         const ProgressCallback& progress, bool showErrors)
{
    if (phoneme_dict.empty() || searchDirs != loaded_dirs) {
        phoneme_dict.clear();
        phoneme_map.clear();
        phonemes.clear();
        loaded_dirs = searchDirs;
        load_errors.clear();
        load_errors_shown = false;
        ReadFiles(searchDirs, progress);
    }
    if (showErrors && !load_errors_shown) {
        load_errors_shown = true;
        for (const auto& err : load_errors) {
            DisplayError(err);
        }
    }
}

void PhonemeDictionary::ReadFiles(const std::vector<std::string>& searchDirs, const ProgressCallback& progress)
{
    LoadDictionary("standard_dictionary", searchDirs, progress);
    LoadDictionary("extended_dictionary", searchDirs, progress);
    LoadDictionary("user_dictionary", searchDirs, progress); // load user last so it overrides the other dictionaries

    std::string mappingPath = FindFile("phoneme_mapping", searchDirs);
    if (mappingPath.empty()) {
        spdlog::warn("Failed to open phoneme mapping file.");
        load_errors.push_back("Failed to open Phoneme Mapping file!");
        return;
    }

    std::ifstream input(mappingPath);
    std::string line;
    while (std::getline(input, line)) {
        StripTrailingCR(line);
        line = Trim(line);
        if (line.empty() || StartsWith(line, "#") || StartsWith(line, ";;")) {
            continue;
        }
        auto strList = SplitWhitespace(line);
        if (strList.size() > 1) {
            if (strList[0] == ".") {
                phonemes.push_back(strList[1]);
            } else {
                phoneme_map.emplace(strList[0], strList[1]);
            }
        }
    }
}

void PhonemeDictionary::LoadDictionary(const std::string& filename,
                                       const std::vector<std::string>& searchDirs,
                                       const ProgressCallback& progress)
{
    std::string path = FindFile(filename, searchDirs);
    if (path.empty()) {
        spdlog::warn("Failed to open phoneme dictionary. '{}'", filename);
        load_errors.push_back("Failed to open Phoneme dictionary '" + filename + "'!");
        return;
    }

    spdlog::debug("Loading phoneme dictionary. '{}'", path);

    std::error_code ec;
    auto totalSize = std::filesystem::file_size(path, ec);
    if (ec) {
        totalSize = 0;
    }

    std::ifstream input(path);
    std::string line;
    long linenum = 0;
    while (std::getline(input, line)) {
        StripTrailingCR(line);
        line = Trim(line);
        if (line.empty() || StartsWith(line, "##") || StartsWith(line, ";;")) {
            continue;
        }
        auto strList = SplitWhitespace(line);
        if (strList.size() > 1) {
            phoneme_dict[Key(strList[0])] = strList;
        }
        ++linenum;
        if (progress && totalSize > 0 && (linenum % 1000) == 0) {
            auto pos = input.tellg();
            if (pos != std::streampos(-1)) {
                int pct = static_cast<int>(static_cast<uint64_t>(pos) * 100 / totalSize);
                if (pct < 0) pct = 0;
                if (pct > 100) pct = 100;
                progress(pct);
            }
        }
    }
    if (progress) {
        progress(100);
    }
}

PhonemeDictionary::DictEntry PhonemeDictionary::FindWord(const std::string& text) const
{
    // T-SHIRT is spelled with its hyphen, so punctuation inside the word is
    // only dropped when that spelling is unknown. Outer apostrophes go last:
    // 'CAUSE is a word, 'hello' is a quoted one.
    const std::string whole = Key(TrimChars(LyricSeparatorsToSpaces(text), LYRIC_PUNCTUATION + " \t"));
    const std::string clean = Key(CleanLyricWord(text));
    for (const auto& key : { whole, clean, TrimChars(whole, "'"), TrimChars(clean, "'") }) {
        if (auto it = phoneme_dict.find(key); it != phoneme_dict.end()) {
            return it;
        }
    }
    return phoneme_dict.end();
}

void PhonemeDictionary::BreakdownWord(const std::string& text, std::vector<std::string>& phonemes) const
{
    phonemes.clear();

    const auto it = FindWord(text);
    if (it == phoneme_dict.end()) {
        return;
    }

    const auto& pronunciation = it->second;
    if (pronunciation.size() <= 1) {
        return;
    }

    for (size_t i = 1; i < pronunciation.size(); ++i) {
        const std::string& p = pronunciation[i];
        if (p.empty()) {
            continue;
        }

        auto mapIt = phoneme_map.find(p);
        if (mapIt != phoneme_map.end()) {
            if (mapIt->second == "etc" && !phonemes.empty() && phonemes.back() == "etc") {
                continue;
            }
            phonemes.push_back(mapIt->second);
        } else {
            // Preserve legacy behavior: if the phoneme has no mapping, push
            // an empty string (phoneme_map[p] on a missing key) — unless the
            // previous emitted phoneme was "etc", in which case skip it.
            if (!phonemes.empty() && phonemes.back() == "etc") {
                continue;
            }
            phonemes.emplace_back();
        }
    }
}

void PhonemeDictionary::InsertSpacesAfterPunctuation(std::string& text)
{
    static const std::string punctuation = ".,!?;";
    bool repeat = true;
    while (repeat) {
        repeat = false;
        size_t n = text.size();
        for (size_t i = 0; i + 1 < n; ++i) {
            if (punctuation.find(text[i]) != std::string::npos && text[i + 1] != ' ') {
                text.insert(i + 1, 1, ' ');
                repeat = true;
                break;
            }
        }
    }
}

void PhonemeDictionary::InsertPhoneme(const std::vector<std::string>& phonemes)
{
    if (phonemes.empty()) {
        return;
    }
    phoneme_dict[Key(phonemes[0])] = phonemes;
}

void PhonemeDictionary::RemovePhoneme(const std::string& text)
{
    phoneme_dict.erase(Key(text));
}

std::vector<std::string> PhonemeDictionary::GetPhonemeList() const
{
    std::vector<std::string> keys;
    keys.reserve(phoneme_dict.size());
    for (const auto& kv : phoneme_dict) {
        keys.push_back(kv.first);
    }
    return keys;
}

std::vector<std::string> PhonemeDictionary::GetPhoneme(const std::string& word) const
{
    auto it = phoneme_dict.find(Key(word));
    if (it == phoneme_dict.end()) {
        return {};
    }
    return it->second;
}
