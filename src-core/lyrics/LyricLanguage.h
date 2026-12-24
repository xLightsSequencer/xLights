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

#include <map>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

class PhonemeDictionary;

// A lyric language besides English, which is the standard and extended
// dictionaries. Each one is a pair of files the user installs in the show folder,
// a media folder or a "dictionaries" folder inside one of them:
//   <language>_dictionary       WORD SOUND SOUND ..., like standard_dictionary
//   <language>_phoneme_mapping  SOUND MOUTH, like phoneme_mapping
// The dictionary can start with these comment lines, all optional:
//   ## name: French
//   ## code: fr
//   ## common: LE LES UNE    everyday words no other language uses
struct LyricLanguage {
    std::string code;
    std::string fileCode; // from the file name: the code while the header isn't read
    std::string name;
    std::string dictionaryPath;
    std::string mappingPath;
    std::string version; // changes when one of the files does
    bool headerRead = false; // false while the dictionary is only in the cloud
    std::set<std::string> commonWords;

    bool SameFiles(const LyricLanguage& other) const;
    bool Is(const std::string& wanted) const { return wanted == code || wanted == fileCode; }
};

inline const std::string LYRIC_LANGUAGE_AUTO = "auto";
inline const std::string LYRIC_LANGUAGE_ENGLISH = "en";

// The languages whose two files are in the folders; the first folder wins.
std::vector<LyricLanguage> FindLyricLanguages(const std::vector<std::string>& searchDirs);

// Reads the header FindLyricLanguages() left out because the dictionary was only
// in the cloud, downloading the file first. False when it still isn't here.
bool FetchLyricLanguageHeader(LyricLanguage& language);

// The "SOUND MOUTH" lines of a mapping file, in order; empty when it can't be read.
std::vector<std::pair<std::string, std::string>> ReadPhonemeMapping(const std::string& path);

// The words of one language, kept as the text they were read from plus an index
// into it: these files can be several times bigger than the English ones.
class LyricWordList {
public:
    LyricWordList() = default;
    LyricWordList(const LyricWordList&) = delete;
    LyricWordList& operator=(const LyricWordList&) = delete;

    // Returns what is wrong with the files, or an empty string.
    std::string Load(const LyricLanguage& language);
    bool Contains(std::string_view key) const { return _index.find(key) != _index.end(); }
    // Mouth shapes of a word. Sounds the mapping doesn't have are left out.
    std::vector<std::string> Mouths(std::string_view key) const;

private:
    std::string _text;
    std::set<std::string, std::less<>> _respelled; // words the file doesn't have in capitals
    std::unordered_map<std::string_view, std::string_view> _index;
    std::map<std::string, std::string, std::less<>> _mouths;
};

// The language of each phrase (a list of words): the one whose dictionary knows
// the most of its words, then the one with the most everyday words. When that
// doesn't settle it, the phrase is in the language of the settled phrases around
// it if they agree, otherwise in English.
std::vector<std::string> DetectLyricLanguages(const PhonemeDictionary& dictionary,
                                              const std::vector<std::vector<std::string>>& phrases);
