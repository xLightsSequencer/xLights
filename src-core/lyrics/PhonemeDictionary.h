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

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "LyricLanguage.h"

// Typographic dashes, double quotes, ellipses and no-break spaces, as found in
// lyrics copied from a web page, turned into plain spaces.
std::string LyricSeparatorsToSpaces(const std::string& text);
// The word as the dictionaries spell it: no punctuation, plain apostrophes.
std::string CleanLyricWord(const std::string& text);
// Capitals including accented Latin, Greek and Cyrillic; Upper() only handles ASCII.
std::string UpperLyricWord(const std::string& word);

struct UserDictionaryWord {
    std::string word;
    std::vector<std::string> phonemes;
};
// The bytes of a user_dictionary file as UTF-8 text. They can be UTF-8, UTF-16 with a byte
// order mark or an old Windows code page. Nothing when a part can't be converted; saving
// would then lose it.
std::optional<std::string> DecodeUserDictionary(const std::string& bytes);
// The words in the text of a user_dictionary file.
std::vector<UserDictionaryWord> ReadUserDictionary(const std::string& text);
// A typed word without the # or ;; in front that would make its line a comment.
std::string UserDictionarySpelling(const std::string& typed);
// The text with these words instead of the ones it has. Comments, blank lines and
// the lines of words that stay as they are are kept; new words go at the end.
// The same text when no word changed.
std::string UpdateUserDictionary(const std::string& text, const std::vector<UserDictionaryWord>& words);

class PhonemeDictionary
{
public:
    using ProgressCallback = std::function<void(int pct)>;

    // Reads the files once for a set of folders, and again when the folders
    // change (each show folder can have its own user_dictionary). With showErrors false nothing pops up; the caller
    // reports LoadErrors() itself.
    void LoadDictionaries(const std::vector<std::string>& searchDirs,
                          const ProgressCallback& progress = {}, bool showErrors = true);
    void LoadDictionary(const std::string& filename,
                        const std::vector<std::string>& searchDirs,
                        const ProgressCallback& progress = {});

    // Reads the files of an optional language when they haven't been yet: one code,
    // or LYRIC_LANGUAGE_AUTO for all of them. LoadDictionaries() comes first. Files
    // that couldn't be read are tried again on each call, and reported once.
    void LoadLanguage(const std::string& language, bool showErrors = true);

    // The user's own words come first, then those of the language, then the
    // English ones. A hyphenated word nobody knows is looked up part by part.
    void BreakdownWord(const std::string& text, std::vector<std::string>& phonemes,
                       const std::string& language = LYRIC_LANGUAGE_ENGLISH) const;
    static void InsertSpacesAfterPunctuation(std::string& text);

    void InsertPhoneme(const std::vector<std::string>& phonemes);
    // Only the user's own word: the standard one, if any, is back.
    void RemovePhoneme(const std::string& text);

    bool ContainsPhoneme(const std::string& text) const { return user_dict.count(Key(text)) > 0 || phoneme_dict.count(Key(text)) > 0; }
    bool ContainsPhonemeMap(const std::string& text) const { return phoneme_map.count(text) > 0; }

    bool IsEmpty() const { return phoneme_dict.empty() && user_dict.empty(); }
    std::vector<std::string> LoadErrors() const;

    std::vector<std::string> GetPhonemeList() const;
    // The word followed by its sounds. For a word of an optional language these are
    // English sounds with the same mouth shapes, so that they stay valid in a
    // user_dictionary when that language isn't installed.
    std::vector<std::string> GetPhoneme(const std::string& word) const;

    // The optional languages in the folders. The disk is only looked at the first
    // time, for other folders, after RecheckLanguages() and in LoadDictionaries().
    std::vector<LyricLanguage> AvailableLanguages(const std::vector<std::string>& searchDirs);
    void RecheckLanguages() { languages_checked = false; }

    // Codes of the languages that can be looked up: English, then the loaded ones.
    std::vector<std::string> GetLanguages() const;
    // Whether a language knows a word. The user's own words count for every language.
    bool KnowsWord(const std::string& text, const std::string& language) const;
    const std::set<std::string>* CommonWords(const std::string& language) const;

    // Every word is stored and looked up under its key.
    static std::string Key(const std::string& word);

private:
    using WordMap = std::map<std::string, std::vector<std::string>>;
    struct InstalledLanguage {
        LyricLanguage files;
        std::shared_ptr<const LyricWordList> words;
        std::string error;
        bool error_shown = false;
    };
    void ReadFiles(const std::vector<std::string>& searchDirs, const ProgressCallback& progress);
    void FindLanguages(const std::vector<std::string>& searchDirs);
    void FetchHeaders(const std::string& language);
    void ShowErrors();
    const LyricWordList* FindWordList(const std::string& language) const;
    std::vector<std::string> MouthsOf(const WordMap::const_iterator& word) const;
    bool FindMouths(const std::string& text, const std::string& language, std::vector<std::string>& mouths) const;

    std::vector<std::string> loaded_dirs;
    std::vector<std::string> load_errors;
    bool load_errors_shown = false;
    std::vector<std::string> phonemes;
    std::map<std::string, std::string> phoneme_map;
    std::map<std::string, std::string> mouth_sounds; // a sound for each mouth shape
    WordMap phoneme_dict;
    WordMap user_dict;
    std::vector<std::string> languages_dirs;
    bool languages_checked = false;
    std::vector<InstalledLanguage> languages;
};
