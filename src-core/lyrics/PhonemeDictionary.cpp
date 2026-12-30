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

#include <algorithm>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string_view>

#include <log.h>

#include "../utils/AppCallbacks.h"
#include "../utils/ExternalHooks.h"
#include "../utils/FileUtils.h"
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

// The word and its phonemes; nothing for a blank line or a comment. One # is a comment in
// the user's own file only, the extended dictionary has words such as #HASH-MARK.
static std::vector<std::string> SplitDictionaryLine(std::string line, bool userFile)
{
    if (userFile && StartsWith(line, "\xEF\xBB\xBF")) {
        line.erase(0, 3);
    }
    StripTrailingCR(line);
    line = Trim(line);
    if (StartsWith(line, userFile ? "#" : "##") || StartsWith(line, ";;")) {
        return {};
    }
    return SplitWhitespace(line);
}

// Nothing when a character is cut off or half of a surrogate pair is missing.
static std::optional<std::string> UTF16ToUTF8(const std::string& bytes, bool bigEndian)
{
    if (bytes.size() % 2 != 0) {
        return std::nullopt;
    }
    auto unitAt = [&](size_t i) -> uint32_t {
        const auto a = static_cast<unsigned char>(bytes[i]);
        const auto b = static_cast<unsigned char>(bytes[i + 1]);
        return bigEndian ? (a << 8 | b) : (b << 8 | a);
    };
    std::string out;
    for (size_t i = 0; i < bytes.size(); i += 2) {
        uint32_t c = unitAt(i);
        if (c >= 0xD800 && c <= 0xDFFF) {
            const uint32_t low = c < 0xDC00 && i + 2 < bytes.size() ? unitAt(i + 2) : 0;
            if (low < 0xDC00 || low > 0xDFFF) {
                return std::nullopt;
            }
            c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
            i += 2;
        }
        if (c < 0x80) {
            out += static_cast<char>(c);
        } else {
            const int more = c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
            static constexpr unsigned char lead[] = { 0, 0xC0, 0xE0, 0xF0 };
            out += static_cast<char>(lead[more] | (c >> (6 * more)));
            for (int k = more - 1; k >= 0; --k) {
                out += static_cast<char>(0x80 | ((c >> (6 * k)) & 0x3F));
            }
        }
    }
    return out;
}

std::optional<std::string> DecodeUserDictionary(const std::string& bytes)
{
    std::optional<std::string> text;
    if (StartsWith(bytes, "\xFF\xFE") || StartsWith(bytes, "\xFE\xFF")) {
        text = UTF16ToUTF8(bytes.substr(2), bytes[0] == '\xFE');
    } else {
        text = FileUtils::ToValidUTF8(bytes);
    }
    // Binary data, UTF-32 or UTF-16 without a mark; the editors would cut words off there.
    if (text && text->find('\0') != std::string::npos) {
        return std::nullopt;
    }
    if (text) {
        // A lone CR is the line end of old Mac files; CRs in front of an LF stay.
        for (size_t i = 0; (i = text->find('\r', i)) != std::string::npos;) {
            const size_t end = std::min(text->find_first_not_of('\r', i), text->size());
            if (end == text->size() || (*text)[end] != '\n') {
                std::fill(text->begin() + i, text->begin() + end, '\n');
            }
            i = end;
        }
    }
    return text;
}

std::vector<UserDictionaryWord> ReadUserDictionary(const std::string& text)
{
    std::vector<UserDictionaryWord> words;
    std::istringstream input(text);
    std::string line;
    while (std::getline(input, line)) {
        const auto parts = SplitDictionaryLine(line, true);
        if (!parts.empty()) {
            words.push_back({ parts[0], { parts.begin() + 1, parts.end() } });
        }
    }
    return words;
}

std::string UserDictionarySpelling(const std::string& typed)
{
    std::string word = Trim(typed);
    while (StartsWith(word, "#") || StartsWith(word, ";;")) {
        word = Trim(word.substr(word[0] == '#' ? 1 : 2));
    }
    return word;
}

std::string UpdateUserDictionary(const std::string& text, const std::vector<UserDictionaryWord>& wanted)
{
    std::vector<UserDictionaryWord> words;
    for (const auto& word : wanted) {
        const std::string spelling = UserDictionarySpelling(word.word);
        if (!spelling.empty()) {
            words.push_back({ spelling, word.phonemes });
        }
    }
    const std::string eol = text.find("\r\n") == std::string::npos ? "\n" : "\r\n";
    auto lineOf = [&eol](const UserDictionaryWord& word) {
        std::string line = word.word;
        for (size_t i = 0; i < word.phonemes.size(); ++i) {
            line += (i == 0 ? "  " : " ") + word.phonemes[i];
        }
        return line + eol;
    };
    std::map<std::string, std::deque<const UserDictionaryWord*>> left;
    for (const auto& word : words) {
        left[PhonemeDictionary::Key(word.word)].push_back(&word);
    }

    std::string out;
    std::istringstream input(text);
    std::string line;
    while (std::getline(input, line)) {
        const std::string asIs = line + (input.eof() ? "" : "\n");
        const auto parts = SplitDictionaryLine(line, true);
        if (parts.empty()) {
            out += asIs;
            continue;
        }
        auto it = left.find(PhonemeDictionary::Key(parts[0]));
        if (it == left.end() || it->second.empty()) {
            continue;
        }
        const UserDictionaryWord& word = *it->second.front();
        it->second.pop_front();
        const bool same = std::equal(parts.begin() + 1, parts.end(), word.phonemes.begin(), word.phonemes.end());
        out += same ? asIs : lineOf(word);
    }
    for (const auto& word : words) {
        auto& same = left[PhonemeDictionary::Key(word.word)];
        if (!same.empty() && same.front() == &word) {
            same.pop_front();
            if (!out.empty() && out.back() != '\n') {
                out += eol;
            }
            out += lineOf(word);
        }
    }
    return out;
}

void PhonemeDictionary::LoadDictionaries(const std::vector<std::string>& searchDirs,
                                         const ProgressCallback& progress, bool showErrors)
{
    if (IsEmpty() || searchDirs != loaded_dirs) {
        phoneme_dict.clear();
        user_dict.clear();
        languages.clear();
        phoneme_map.clear();
        mouth_sounds.clear();
        phonemes.clear();
        loaded_dirs = searchDirs;
        load_errors.clear();
        load_errors_shown = false;
        ReadFiles(searchDirs, progress);
    }
    // Files can be added or removed while xLights runs.
    FindLanguages(searchDirs);
    if (showErrors) {
        ShowErrors();
    }
}

void PhonemeDictionary::ShowErrors()
{
    if (!load_errors_shown) {
        load_errors_shown = true;
        for (const auto& err : load_errors) {
            DisplayError(err);
        }
    }
    for (auto& language : languages) {
        if (!language.error.empty() && !language.error_shown) {
            language.error_shown = true;
            DisplayError(language.error);
        }
    }
}

std::vector<std::string> PhonemeDictionary::LoadErrors() const
{
    std::vector<std::string> out = load_errors;
    for (const auto& language : languages) {
        if (!language.error.empty()) {
            out.push_back(language.error);
        }
    }
    return out;
}

void PhonemeDictionary::FindLanguages(const std::vector<std::string>& searchDirs)
{
    std::vector<InstalledLanguage> found;
    for (auto& files : FindLyricLanguages(searchDirs)) {
        InstalledLanguage language;
        for (const auto& known : languages) {
            if (known.files.SameFiles(files)) {
                language = known;
            }
        }
        // A file that is evicted to the cloud again keeps the header it had.
        if (files.headerRead || !language.files.headerRead) {
            language.files = std::move(files);
        }
        found.push_back(std::move(language));
    }
    languages = std::move(found);
    languages_dirs = searchDirs;
    languages_checked = true;
}

std::vector<LyricLanguage> PhonemeDictionary::AvailableLanguages(const std::vector<std::string>& searchDirs)
{
    if (!languages_checked || languages_dirs != searchDirs) {
        FindLanguages(searchDirs);
    }
    std::vector<LyricLanguage> out;
    for (const auto& language : languages) {
        if (language.error.empty()) {
            out.push_back(language.files);
        }
    }
    return out;
}

// The code of a dictionary that is only in the cloud isn't known before it is
// downloaded, which is only worth it when no other one has the wanted code.
void PhonemeDictionary::FetchHeaders(const std::string& code)
{
    const bool known = std::any_of(languages.begin(), languages.end(), [&](const InstalledLanguage& l) { return l.files.headerRead && l.files.Is(code); });
    if (known || code == LYRIC_LANGUAGE_ENGLISH) {
        return;
    }
    std::vector<InstalledLanguage> kept;
    for (auto& language : languages) {
        FetchLyricLanguageHeader(language.files);
        const std::string& found = language.files.code;
        const bool taken = found == LYRIC_LANGUAGE_AUTO || found == LYRIC_LANGUAGE_ENGLISH ||
                           std::any_of(kept.begin(), kept.end(), [&](const InstalledLanguage& l) { return l.files.code == found; });
        if (!taken) {
            kept.push_back(std::move(language));
        }
    }
    languages = std::move(kept);
}

void PhonemeDictionary::LoadLanguage(const std::string& code, bool showErrors)
{
    FetchHeaders(code);
    for (auto& language : languages) {
        if (language.words || (code != LYRIC_LANGUAGE_AUTO && !language.files.Is(code))) {
            continue;
        }
        auto words = std::make_shared<LyricWordList>();
        language.error = words->Load(language.files);
        if (language.error.empty()) {
            language.words = std::move(words);
        } else {
            spdlog::warn("{}", language.error);
        }
    }
    if (showErrors) {
        ShowErrors();
    }
}

void PhonemeDictionary::ReadFiles(const std::vector<std::string>& searchDirs, const ProgressCallback& progress)
{
    LoadDictionary("standard_dictionary", searchDirs, progress);
    LoadDictionary("extended_dictionary", searchDirs, progress);
    LoadDictionary("user_dictionary", searchDirs, progress);

    std::string mappingPath = FindFile("phoneme_mapping", searchDirs);
    if (mappingPath.empty()) {
        spdlog::warn("Failed to open phoneme mapping file.");
        load_errors.push_back("Failed to open Phoneme Mapping file!");
        return;
    }

    for (const auto& [sound, mouth] : ReadPhonemeMapping(mappingPath)) {
        if (sound == ".") {
            phonemes.push_back(mouth);
        } else {
            phoneme_map.emplace(sound, mouth);
            mouth_sounds.emplace(mouth, sound);
        }
    }
    if (phoneme_map.empty()) {
        spdlog::warn("Nothing in the phoneme mapping file. '{}'", mappingPath);
        load_errors.push_back("Phoneme Mapping file '" + mappingPath + "' is empty or can't be read!");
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

    const bool userFile = filename == "user_dictionary";
    WordMap& words = userFile ? user_dict : phoneme_dict;
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        spdlog::warn("Failed to read phoneme dictionary. '{}'", path);
        load_errors.push_back("Failed to read Phoneme dictionary '" + path + "'!");
        return;
    }
    std::istringstream userText;
    if (userFile) {
        const std::string bytes{ std::istreambuf_iterator<char>(file), {} };
        userText.str(DecodeUserDictionary(bytes).value_or(bytes));
    }
    std::istream& input = userFile ? static_cast<std::istream&>(userText) : file;
    std::string line;
    long linenum = 0;
    while (std::getline(input, line)) {
        auto strList = SplitDictionaryLine(line, userFile);
        if (strList.empty()) {
            continue;
        }
        if (strList.size() > 1) {
            words[Key(strList[0])] = strList;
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

// The spellings a word can be stored under, best first.
static std::vector<std::string> LookupKeys(const std::string& text)
{
    // T-SHIRT is spelled with its hyphen, so punctuation inside the word is
    // only dropped when that spelling is unknown. Outer apostrophes go last:
    // 'CAUSE is a word, 'hello' is a quoted one.
    const std::string whole = PhonemeDictionary::Key(TrimChars(LyricSeparatorsToSpaces(text), LYRIC_PUNCTUATION + " \t"));
    const std::string clean = PhonemeDictionary::Key(CleanLyricWord(text));
    return { whole, clean, TrimChars(whole, "'"), TrimChars(clean, "'") };
}

// peut-être as PEUT and ÊTRE; empty when there is no hyphen inside the word.
static std::vector<std::string> HyphenatedParts(const std::string& text)
{
    std::vector<std::string> parts;
    const std::string whole = LookupKeys(text)[0];
    size_t start = 0;
    while (start <= whole.size()) {
        const size_t end = std::min(whole.find('-', start), whole.size());
        if (end > start) {
            parts.push_back(whole.substr(start, end - start));
        }
        start = end + 1;
    }
    if (parts.size() < 2) {
        parts.clear();
    }
    return parts;
}

const LyricWordList* PhonemeDictionary::FindWordList(const std::string& language) const
{
    for (const auto& installed : languages) {
        if (installed.files.Is(language)) {
            return installed.words.get();
        }
    }
    return nullptr;
}

const std::set<std::string>* PhonemeDictionary::CommonWords(const std::string& language) const
{
    for (const auto& installed : languages) {
        if (installed.files.Is(language)) {
            return &installed.files.commonWords;
        }
    }
    return nullptr;
}

std::vector<std::string> PhonemeDictionary::GetLanguages() const
{
    std::vector<std::string> out{ LYRIC_LANGUAGE_ENGLISH };
    for (const auto& language : languages) {
        if (language.words) {
            out.push_back(language.files.code);
        }
    }
    return out;
}

bool PhonemeDictionary::KnowsWord(const std::string& text, const std::string& language) const
{
    const LyricWordList* words = FindWordList(language);
    for (const auto& key : LookupKeys(text)) {
        if (user_dict.count(key) > 0 || (language == LYRIC_LANGUAGE_ENGLISH && phoneme_dict.count(key) > 0) ||
            (words != nullptr && words->Contains(key))) {
            return true;
        }
    }
    const auto parts = HyphenatedParts(text);
    return !parts.empty() && std::all_of(parts.begin(), parts.end(), [&](const std::string& part) { return KnowsWord(part, language); });
}

std::vector<std::string> PhonemeDictionary::MouthsOf(const WordMap::const_iterator& word) const
{
    std::vector<std::string> mouths;
    for (size_t i = 1; i < word->second.size(); ++i) {
        const std::string& sound = word->second[i];
        if (!sound.empty()) {
            // A sound without a mapping gives an empty mark.
            const auto mouth = phoneme_map.find(sound);
            mouths.push_back(mouth == phoneme_map.end() ? std::string() : mouth->second);
        }
    }
    return mouths;
}

bool PhonemeDictionary::FindMouths(const std::string& text, const std::string& language, std::vector<std::string>& mouths) const
{
    const auto keys = LookupKeys(text);
    const LyricWordList* words = FindWordList(language);
    for (const auto& key : keys) {
        if (const auto user = user_dict.find(key); user != user_dict.end()) {
            mouths = MouthsOf(user);
            return true;
        }
        if (words != nullptr) {
            if (words->Contains(key)) {
                mouths = words->Mouths(key);
                return true;
            }
        } else if (const auto english = phoneme_dict.find(key); english != phoneme_dict.end()) {
            mouths = MouthsOf(english);
            return true;
        }
    }
    if (words != nullptr) {
        for (const auto& key : keys) {
            if (const auto english = phoneme_dict.find(key); english != phoneme_dict.end()) {
                mouths = MouthsOf(english);
                return true;
            }
        }
    }

    std::vector<std::string> joined;
    const auto parts = HyphenatedParts(text);
    for (const auto& part : parts) {
        std::vector<std::string> partMouths;
        if (!FindMouths(part, language, partMouths)) {
            return false;
        }
        joined.insert(joined.end(), partMouths.begin(), partMouths.end());
    }
    mouths = std::move(joined);
    return !parts.empty();
}

void PhonemeDictionary::BreakdownWord(const std::string& text, std::vector<std::string>& phonemes,
                                      const std::string& language) const
{
    phonemes.clear();
    std::vector<std::string> mouths;
    FindMouths(text, language, mouths);
    for (auto& mouth : mouths) {
        // Preserve legacy behavior: "etc" absorbs the next "etc" or unmapped sound.
        if (!phonemes.empty() && phonemes.back() == "etc" && (mouth == "etc" || mouth.empty())) {
            continue;
        }
        phonemes.push_back(std::move(mouth));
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
    user_dict[Key(phonemes[0])] = phonemes;
}

void PhonemeDictionary::RemovePhoneme(const std::string& text)
{
    user_dict.erase(Key(text));
}

std::vector<std::string> PhonemeDictionary::GetPhonemeList() const
{
    std::set<std::string> keys;
    for (const auto* words : { &phoneme_dict, &user_dict }) {
        for (const auto& kv : *words) {
            keys.insert(keys.end(), kv.first);
        }
    }
    return { keys.begin(), keys.end() };
}

std::vector<std::string> PhonemeDictionary::GetPhoneme(const std::string& word) const
{
    const std::string key = Key(word);
    for (const auto* words : { &user_dict, &phoneme_dict }) {
        if (const auto it = words->find(key); it != words->end()) {
            return it->second;
        }
    }
    for (const auto& language : languages) {
        if (!language.words || !language.words->Contains(key)) {
            continue;
        }
        std::vector<std::string> out{ word };
        for (const auto& mouth : language.words->Mouths(key)) {
            if (const auto sound = mouth_sounds.find(mouth); sound != mouth_sounds.end()) {
                out.push_back(sound->second);
            }
        }
        return out;
    }
    return {};
}
