/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "LyricLanguage.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <log.h>

#include "PhonemeDictionary.h"
#include "../utils/ExternalHooks.h"
#include "../utils/string_utils.h"

namespace {

const std::string DICTIONARY_SUFFIX = "_dictionary";
const std::string MAPPING_SUFFIX = "_phoneme_mapping";
const std::string UTF8_BOM = "\xEF\xBB\xBF";

const std::set<std::string>& EnglishCommonWords()
{
    static const std::set<std::string> words = {
        "THE", "AND", "OF", "TO", "IS", "IT", "IN", "MY", "YOU", "YOUR", "WE", "ALL", "WITH", "FOR", "THIS", "THAT",
        "ARE", "WAS", "HE", "SHE", "HIS", "HER", "THEY", "BE", "I"
    };
    return words;
}

void ReadHeader(LyricLanguage& language)
{
    language.headerRead = true;
    std::ifstream input(language.dictionaryPath);
    std::string line;
    bool first = true;
    while (std::getline(input, line)) {
        if (first && StartsWith(line, UTF8_BOM)) {
            line.erase(0, UTF8_BOM.size());
        }
        first = false;
        while (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        line = Trim(line);
        if (line.empty() || StartsWith(line, ";;")) {
            continue;
        }
        if (!StartsWith(line, "##")) {
            return;
        }
        const size_t colon = line.find(':');
        if (colon == std::string::npos) {
            continue;
        }
        const std::string field = Lower(Trim(line.substr(2, colon - 2)));
        const std::string value = Trim(line.substr(colon + 1));
        if (value.empty()) {
            continue;
        }
        if (field == "name") {
            language.name = value;
        } else if (field == "code") {
            language.code = Lower(value);
        } else if (field == "common") {
            std::istringstream words(value);
            std::string word;
            while (words >> word) {
                language.commonWords.insert(PhonemeDictionary::Key(word));
            }
        }
    }
}

template <typename F>
void ForEachSound(std::string_view sounds, F&& f)
{
    size_t pos = 0;
    while ((pos = sounds.find_first_not_of(" \t", pos)) != std::string_view::npos) {
        const size_t end = std::min(sounds.find_first_of(" \t", pos), sounds.size());
        f(sounds.substr(pos, end - pos));
        pos = end;
    }
}

std::string FileVersion(const std::filesystem::path& path)
{
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    const auto time = std::filesystem::last_write_time(path, ec);
    // libc++ counts in 128 bits, which to_string() doesn't take.
    return ec ? std::string() : std::to_string(size) + "/" + std::to_string(static_cast<long long>(time.time_since_epoch().count()));
}

void FindInFolder(const std::filesystem::path& folder, std::vector<LyricLanguage>& out)
{
    std::error_code ec;
    std::vector<std::filesystem::path> dictionaries;
    std::filesystem::directory_iterator it(folder, ec);
    for (; !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
        // A name the ANSI code page can't hold throws on Windows.
        try {
            if (EndsWith(it->path().filename().string(), DICTIONARY_SUFFIX)) {
                dictionaries.push_back(it->path());
            }
        } catch (const std::exception&) {
        }
    }
    std::sort(dictionaries.begin(), dictionaries.end());

    for (const auto& path : dictionaries) {
        const std::string file = path.filename().string();
        const std::string stem = file.substr(0, file.size() - DICTIONARY_SUFFIX.size());
        const std::filesystem::path mapping = folder / (stem + MAPPING_SUFFIX);
        if (stem.empty() || !std::filesystem::exists(mapping, ec)) {
            continue;
        }
        LyricLanguage language;
        language.fileCode = language.code = Lower(stem);
        language.name = stem;
        language.name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(stem[0])));
        language.dictionaryPath = path.string();
        language.mappingPath = mapping.string();
        language.version = FileVersion(path) + " " + FileVersion(mapping);
        // Reading a file that is only in the cloud would wait for its download.
        if (FileIsLocal(language.dictionaryPath)) {
            ReadHeader(language);
        }
        const bool taken = language.code == LYRIC_LANGUAGE_AUTO || language.code == LYRIC_LANGUAGE_ENGLISH ||
                           std::any_of(out.begin(), out.end(), [&](const LyricLanguage& l) { return l.code == language.code; });
        if (!taken) {
            out.push_back(std::move(language));
        }
    }
}

} // namespace

bool LyricLanguage::SameFiles(const LyricLanguage& other) const
{
    return dictionaryPath == other.dictionaryPath && mappingPath == other.mappingPath && version == other.version;
}

std::vector<LyricLanguage> FindLyricLanguages(const std::vector<std::string>& searchDirs)
{
    std::vector<LyricLanguage> out;
    for (const auto& dir : searchDirs) {
        if (dir.empty()) {
            continue;
        }
        for (const char* sub : { "", "dictionaries" }) {
            try {
                FindInFolder(*sub ? std::filesystem::path(dir) / sub : std::filesystem::path(dir), out);
            } catch (const std::exception&) {
            }
        }
    }
    return out;
}

bool FetchLyricLanguageHeader(LyricLanguage& language)
{
    if (!language.headerRead && FileExists(language.dictionaryPath) && FileIsLocal(language.dictionaryPath)) {
        ReadHeader(language);
    }
    return language.headerRead;
}

std::vector<std::pair<std::string, std::string>> ReadPhonemeMapping(const std::string& path)
{
    std::vector<std::pair<std::string, std::string>> out;
    std::ifstream input(path);
    std::string line;
    while (std::getline(input, line)) {
        if (StartsWith(line, UTF8_BOM)) {
            line.erase(0, UTF8_BOM.size());
        }
        line = Trim(line);
        if (line.empty() || StartsWith(line, "#") || StartsWith(line, ";;")) {
            continue;
        }
        std::istringstream words(line);
        std::string sound;
        std::string mouth;
        if (words >> sound >> mouth) {
            out.emplace_back(std::move(sound), std::move(mouth));
        }
    }
    return out;
}

std::string LyricWordList::Load(const LyricLanguage& language)
{
    // FileExists() also fetches a file that is only in the cloud.
    if (!FileExists(language.mappingPath) || !FileExists(language.dictionaryPath)) {
        return "Failed to open the " + language.name + " phoneme dictionary!";
    }
    // FileExists() gives up on a stalled download, and reading the file then blocks.
    if (!FileIsLocal(language.mappingPath) || !FileIsLocal(language.dictionaryPath)) {
        return "The " + language.name + " phoneme dictionary hasn't been downloaded from the cloud yet!";
    }
    for (auto& [sound, mouth] : ReadPhonemeMapping(language.mappingPath)) {
        if (sound != ".") {
            _mouths.emplace(std::move(sound), std::move(mouth));
        }
    }
    if (_mouths.empty()) {
        return "Phoneme mapping file '" + language.mappingPath + "' is empty or can't be read!";
    }

    const std::string unreadable = "Phoneme dictionary '" + language.dictionaryPath + "' is empty or can't be read!";
    std::ifstream input(language.dictionaryPath, std::ios::binary | std::ios::ate);
    const std::streamoff size = input ? static_cast<std::streamoff>(input.tellg()) : 0;
    if (size <= 0) {
        return unreadable;
    }
    _text.resize(static_cast<size_t>(size));
    input.seekg(0);
    if (!input.read(_text.data(), size)) {
        return unreadable;
    }

    _index.reserve(_text.size() / 40);
    const std::string_view all(_text);
    size_t pos = StartsWith(_text, UTF8_BOM) ? UTF8_BOM.size() : 0;
    while (pos < all.size()) {
        const size_t eol = std::min(all.find('\n', pos), all.size());
        const std::string_view line = all.substr(pos, eol - pos);
        pos = eol + 1;
        if (line.substr(0, 2) == "##" || line.substr(0, 2) == ";;") {
            continue;
        }
        const size_t wordEnd = line.find_first_of(" \t\r");
        if (wordEnd == 0 || wordEnd == std::string_view::npos) {
            continue;
        }
        const size_t first = line.find_first_not_of(" \t\r", wordEnd);
        if (first == std::string_view::npos) {
            continue;
        }
        const size_t last = line.find_last_not_of(" \t\r");
        std::string_view word = line.substr(0, wordEnd);
        const bool capitals = std::all_of(word.begin(), word.end(), [](unsigned char c) { return c < 0x80 && !(c >= 'a' && c <= 'z'); });
        if (!capitals) {
            std::string key = PhonemeDictionary::Key(std::string(word));
            if (key != word) {
                word = *_respelled.insert(std::move(key)).first;
            }
        }
        _index[word] = line.substr(first, last - first + 1);
    }
    if (_index.empty()) {
        return unreadable;
    }

    std::set<std::string, std::less<>> unmapped;
    for (const auto& [word, sounds] : _index) {
        ForEachSound(sounds, [&](std::string_view sound) {
            if (_mouths.find(sound) == _mouths.end() && unmapped.find(sound) == unmapped.end()) {
                unmapped.emplace(sound);
            }
        });
    }
    if (!unmapped.empty()) {
        std::string list;
        for (const auto& sound : unmapped) {
            list += " " + sound;
        }
        spdlog::warn("Sounds of '{}' that have no mouth shape in '{}':{}", language.dictionaryPath, language.mappingPath, list.substr(0, 500));
    }
    return {};
}

std::vector<std::string> LyricWordList::Mouths(std::string_view key) const
{
    std::vector<std::string> out;
    const auto it = _index.find(key);
    if (it == _index.end()) {
        return out;
    }
    ForEachSound(it->second, [&](std::string_view sound) {
        if (const auto mouth = _mouths.find(sound); mouth != _mouths.end()) {
            out.push_back(mouth->second);
        }
    });
    return out;
}

std::vector<std::string> DetectLyricLanguages(const PhonemeDictionary& dictionary,
                                              const std::vector<std::vector<std::string>>& phrases)
{
    const std::vector<std::string> languages = dictionary.GetLanguages();

    // The best languages of each phrase; a phrase is settled when there is one.
    std::vector<std::vector<std::string>> best(phrases.size());
    for (size_t i = 0; i < phrases.size(); ++i) {
        std::pair<int, int> bestScore{ -1, -1 };
        for (const auto& language : languages) {
            const std::set<std::string>* common = language == LYRIC_LANGUAGE_ENGLISH ? &EnglishCommonWords() : dictionary.CommonWords(language);
            std::pair<int, int> score{ 0, 0 };
            for (const auto& word : phrases[i]) {
                score.first += dictionary.KnowsWord(word, language) ? 1 : 0;
                score.second += common != nullptr && common->count(PhonemeDictionary::Key(CleanLyricWord(word))) > 0 ? 1 : 0;
            }
            if (score > bestScore) {
                bestScore = score;
                best[i].clear();
            }
            if (score == bestScore) {
                best[i].push_back(language);
            }
        }
    }

    std::vector<std::string> next(phrases.size());
    std::string settled;
    for (size_t i = phrases.size(); i-- > 0;) {
        next[i] = settled;
        if (best[i].size() == 1) {
            settled = best[i][0];
        }
    }

    std::vector<std::string> out(phrases.size());
    settled.clear();
    for (size_t i = 0; i < phrases.size(); ++i) {
        if (best[i].size() == 1) {
            settled = out[i] = best[i][0];
            continue;
        }
        const std::string& around = settled.empty() ? next[i] : settled;
        const bool agree = next[i].empty() || next[i] == around;
        const auto possible = [&](const std::string& language) {
            return std::find(best[i].begin(), best[i].end(), language) != best[i].end();
        };
        if (agree && possible(around)) {
            out[i] = around;
        } else {
            out[i] = possible(LYRIC_LANGUAGE_ENGLISH) || best[i].empty() ? LYRIC_LANGUAGE_ENGLISH : best[i][0];
        }
    }
    return out;
}
