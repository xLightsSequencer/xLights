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
#include <utility>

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

std::string CleanLyricWord(const std::string& text)
{
    static const std::string strip = "/#~@$%^*,!&-_+=[]{}\":;.<>?`";
    // UTF-8 for the typographic quotes, guillemets, ellipsis, dashes and
    // no-break spaces that come with lyrics copied from a web page.
    static const std::pair<std::string_view, std::string_view> typographic[] = {
        { "\xE2\x80\x98", "'" }, { "\xE2\x80\x99", "'" },
        { "\xE2\x80\x9C", "" }, { "\xE2\x80\x9D", "" },
        { "\xC2\xAB", "" }, { "\xC2\xBB", "" },
        { "\xE2\x80\xA6", "" }, { "\xE2\x80\x93", "" }, { "\xE2\x80\x94", "" },
        { "\xC2\xA0", "" }, { "\xE2\x80\xAF", "" },
    };

    std::string word;
    word.reserve(text.size());
    const std::string_view in(text);
    for (size_t i = 0; i < in.size();) {
        if (static_cast<unsigned char>(in[i]) >= 0x80) {
            bool replaced = false;
            for (const auto& [from, to] : typographic) {
                if (in.substr(i, from.size()) == from) {
                    word.append(to);
                    i += from.size();
                    replaced = true;
                    break;
                }
            }
            if (replaced) {
                continue;
            }
        }
        const char c = in[i++];
        if (c == '\t') {
            word.push_back(' ');
        } else if (strip.find(c) == std::string::npos) {
            word.push_back(c);
        }
    }
    return word;
}

std::string UpperLyricWord(const std::string& word)
{
    std::string out = word;
    for (size_t i = 0; i < out.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(out[i]);
        if (c >= 'a' && c <= 'z') {
            out[i] = static_cast<char>(c - 0x20);
        } else if (i + 1 < out.size() && (c == 0xC3 || c == 0xC5)) {
            const unsigned char d = static_cast<unsigned char>(out[i + 1]);
            if (c == 0xC3 && d == 0xBF) { // y with diaeresis
                out[i] = '\xC5';
                out[i + 1] = '\xB8';
            } else if (c == 0xC3 && d >= 0xA0 && d != 0xB7) { // U+00E0..U+00FE, not the division sign
                out[i + 1] = static_cast<char>(d - 0x20);
            } else if (c == 0xC5 && d == 0x93) { // oe ligature
                out[i + 1] = '\x92';
            }
            ++i;
        }
    }
    return out;
}

std::string PhonemeDictionary::Key(const std::string& word)
{
    std::string key = word;
    for (const std::string_view quote : { "\xE2\x80\x98", "\xE2\x80\x99" }) {
        for (size_t pos = 0; (pos = key.find(quote, pos)) != std::string::npos; ++pos) {
            key.replace(pos, quote.size(), "'");
        }
    }
    return UpperLyricWord(key);
}

void PhonemeDictionary::LoadDictionaries(const std::vector<std::string>& searchDirs,
                                         const ProgressCallback& progress, bool showErrors)
{
    if (phoneme_dict.empty()) {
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

PhonemeDictionary::DictEntry PhonemeDictionary::FindWord(const std::string& cleanWord) const
{
    const std::string key = Key(cleanWord);
    auto it = phoneme_dict.find(key);
    if (it == phoneme_dict.end()) {
        // 'hello' in single quotes; tried second because 'CAUSE is a word
        const size_t first = key.find_first_not_of('\'');
        if (first != std::string::npos) {
            it = phoneme_dict.find(key.substr(first, key.find_last_not_of('\'') - first + 1));
        }
    }
    return it;
}

void PhonemeDictionary::BreakdownWord(const std::string& text, std::vector<std::string>& phonemes) const
{
    phonemes.clear();

    const auto it = FindWord(CleanLyricWord(text));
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
