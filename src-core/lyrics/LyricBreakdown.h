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

#include <string>
#include <utility>
#include <vector>

#include "LyricLanguage.h"

class EffectLayer;
class TimingElement;
class UndoManager;
class PhonemeDictionary;

void BreakdownPhrase(EffectLayer* word_layer, int start_time, int end_time,
                     const std::string& phrase, double frequency, UndoManager& undo_mgr);

void BreakdownWord(EffectLayer* phoneme_layer, int start_time, int end_time,
                   const std::string& word, double frequency,
                   PhonemeDictionary& dictionary, UndoManager& undo_mgr,
                   const std::string& language = LYRIC_LANGUAGE_ENGLISH);

struct LyricMark {
    std::string text;
    int startMS = 0;
    int endMS = 0;
};

// Transcribed words as timing marks: trimmed, on frame boundaries, at least a frame
// long and not overlapping. Blank words, and words with no room left, are dropped.
std::vector<LyricMark> PlaceLyricMarks(const std::vector<LyricMark>& words, double frequency);

// Which language to break down each word of a lyric track in: the given one, or
// with LYRIC_LANGUAGE_AUTO the one detected for the phrase the word is in, or
// another one that knows the word when that one doesn't. The caller loads the
// language first (PhonemeDictionary::LoadLanguage).
class LyricTrackLanguage {
public:
    LyricTrackLanguage(const PhonemeDictionary& dictionary, TimingElement* track, const std::string& language);
    std::string At(int startMS) const;

private:
    std::string _fixed = LYRIC_LANGUAGE_ENGLISH;
    std::vector<std::pair<int, std::string>> _starts;
};
