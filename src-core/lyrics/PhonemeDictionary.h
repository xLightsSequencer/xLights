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
#include <string>
#include <vector>

// Typographic dashes, double quotes, ellipses and no-break spaces, as found in
// lyrics copied from a web page, turned into plain spaces.
std::string LyricSeparatorsToSpaces(const std::string& text);
// The word as the dictionaries spell it: no punctuation, plain apostrophes.
std::string CleanLyricWord(const std::string& text);
// Capitals including accented Latin, Greek and Cyrillic; Upper() only handles ASCII.
std::string UpperLyricWord(const std::string& word);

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

    void BreakdownWord(const std::string& text, std::vector<std::string>& phonemes) const;
    static void InsertSpacesAfterPunctuation(std::string& text);

    void InsertPhoneme(const std::vector<std::string>& phonemes);
    void RemovePhoneme(const std::string& text);

    bool ContainsPhoneme(const std::string& text) const { return phoneme_dict.count(Key(text)) > 0; }
    bool ContainsPhonemeMap(const std::string& text) const { return phoneme_map.count(text) > 0; }

    bool IsEmpty() const { return phoneme_dict.empty(); }
    const std::vector<std::string>& LoadErrors() const { return load_errors; }

    std::vector<std::string> GetPhonemeList() const;
    std::vector<std::string> GetPhoneme(const std::string& word) const;

private:
    using DictEntry = std::map<std::string, std::vector<std::string>>::const_iterator;
    // Every key of phoneme_dict goes through this, stored or looked up.
    static std::string Key(const std::string& word);
    void ReadFiles(const std::vector<std::string>& searchDirs, const ProgressCallback& progress);
    DictEntry FindWord(const std::string& text) const;

    std::vector<std::string> loaded_dirs;
    std::vector<std::string> load_errors;
    bool load_errors_shown = false;
    std::vector<std::string> phonemes;
    std::map<std::string, std::string> phoneme_map;
    std::map<std::string, std::vector<std::string>> phoneme_dict;
};
