/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "LyricBreakdown.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "PhonemeDictionary.h"
#include "../render/CommandExecutor.h"
#include "../render/EffectLayer.h"
#include "../render/Element.h"
#include "../render/SequenceElements.h"
#include "../render/RenderUtils.h"
#include "../utils/string_utils.h"

std::vector<LyricMark> PlaceLyricMarks(const std::vector<LyricMark>& words, double frequency)
{
    std::vector<LyricMark> marks;
    int previousEnd = -1;
    for (auto const& word : words) {
        std::string text = Trim(word.text);
        if (std::all_of(text.begin(), text.end(), [](unsigned char ch) { return std::isspace(ch); })) {
            continue;
        }
        int start = RoundToMultipleOfPeriod(word.startMS, frequency);
        int end = RoundToMultipleOfPeriod(word.endMS, frequency);
        if (start == end) {
            end = RoundToMultipleOfPeriod((int)(start + 1000.0 / frequency), frequency);
        }
        start = std::max(start, previousEnd);
        if (end <= start) {
            continue;
        }
        marks.push_back({ std::move(text), start, end });
        previousEnd = end;
    }
    return marks;
}

void BreakdownPhrase(EffectLayer* word_layer, int start_time, int end_time,
                     const std::string& text, double frequency, UndoManager& undo_mgr)
{
    const std::string phrase = LyricSeparatorsToSpaces(text);
    if (phrase.empty()) {
        return;
    }
    static const std::string delims = " \t:;,.-_!?{}[]()<>+=|";
    std::vector<std::string> words;
    size_t start = 0;
    while (start < phrase.size()) {
        auto pos = phrase.find_first_of(delims, start);
        if (pos != start) {
            std::string w = phrase.substr(start, pos - start);
            if (!w.empty()) {
                words.push_back(std::move(w));
            }
        }
        if (pos == std::string::npos) {
            break;
        }
        start = pos + 1;
    }
    int num_words = static_cast<int>(words.size());
    if (num_words == 0) {
        return;
    }
    CommandExecutor& exec = word_layer->GetParentElement()->GetSequenceElements()->GetCommandExecutor();
    double interval_ms = (end_time - start_time) / num_words;
    int word_start_time = start_time;
    for (int i = 0; i < num_words; ++i) {
        int word_end_time = RoundToMultipleOfPeriod(start_time + (interval_ms * (i + 1)), frequency);
        if (i == num_words - 1 || word_end_time > end_time) {
            word_end_time = end_time;
        }
        Effect* ef = exec.AddEffect(word_layer, words[i], "", "", word_start_time, word_end_time, EFFECT_NOT_SELECTED, false);
        if (ef == nullptr) {
            return;
        }
        word_start_time = word_end_time;
    }
}

void BreakdownWord(EffectLayer* phoneme_layer, int start_time, int end_time,
                   const std::string& word, double frequency,
                   PhonemeDictionary& dictionary, UndoManager& undo_mgr,
                   const std::string& language)
{
    std::vector<std::string> phonemes;
    dictionary.BreakdownWord(word, phonemes, language);

    if (phonemes.empty()) {
        return;
    }

    int countShort = 0;
    for (const auto& it : phonemes) {
        if (it == "etc" || it == "MBP") {
            ++countShort;
        }
    }

    int minPeriod = static_cast<int>(1000.0 / frequency);
    double default_interval_ms = (end_time - start_time) / static_cast<double>(phonemes.size());
    double short_interval = 50; // our preferred interval for MBP/etc
    if (default_interval_ms < 50) {
        short_interval = minPeriod;
    }
    double adjusted_interval = default_interval_ms;
    if (phonemes.size() > 1 && phonemes.size() > countShort) {
        adjusted_interval = (end_time - start_time - countShort * short_interval) / (phonemes.size() - countShort);
    } else {
        short_interval = default_interval_ms;
    }

    CommandExecutor& exec = phoneme_layer->GetParentElement()->GetSequenceElements()->GetCommandExecutor();
    int phoneme_start_time = start_time;
    int shorts = 0;
    int longs = 0;
    for (const auto& phoneme : phonemes) {
        if (phoneme == "etc" || phoneme == "MBP") {
            ++shorts;
        } else {
            ++longs;
        }
        int phoneme_end_time = RoundToMultipleOfPeriod(start_time + longs * adjusted_interval + shorts * short_interval, frequency);
        if (phoneme_end_time > end_time) {
            phoneme_end_time = end_time;
        }

        // Phoneme end can land on (or before) the start when the per-phoneme
        // interval rounds to less than one timing-track period — e.g. a short
        // word with 3 phonemes at 50 fps gives ~10 ms each, all rounded to the
        // same 20 ms frame boundary. Skip the effect in that case rather than
        // adding a zero-length one.
        if (phoneme_end_time > phoneme_start_time) {
            exec.AddEffect(phoneme_layer, phoneme, "", "", phoneme_start_time, phoneme_end_time, EFFECT_NOT_SELECTED, false);
        }
        phoneme_start_time = phoneme_end_time;
    }
}

LyricTrackLanguage::LyricTrackLanguage(const PhonemeDictionary& dictionary, TimingElement* track, const std::string& language)
{
    if (language != LYRIC_LANGUAGE_AUTO) {
        _fixed = language;
        return;
    }
    const std::vector<std::string> known = dictionary.GetLanguages();
    if (track == nullptr || track->GetEffectLayerCount() < 2 || known.size() < 2) {
        return;
    }

    EffectLayer* phraseLayer = track->GetEffectLayer(0);
    EffectLayer* wordLayer = track->GetEffectLayer(1);
    std::vector<std::vector<std::string>> groups;
    std::vector<std::pair<int, size_t>> words; // start and group of each word
    int phrase = 0;
    int previousKey = 0;
    for (int i = 0; i < wordLayer->GetEffectCount(); ++i) {
        const Effect* word = wordLayer->GetEffect(i);
        const int start = word->GetStartTimeMS();
        while (phrase < phraseLayer->GetEffectCount() && phraseLayer->GetEffect(phrase)->GetEndTimeMS() <= start) {
            ++phrase;
        }
        const bool inside = phrase < phraseLayer->GetEffectCount() && phraseLayer->GetEffect(phrase)->GetStartTimeMS() <= start;
        // Words between two phrases form a group of their own.
        const int key = phrase * 2 + (inside ? 1 : 0);
        if (groups.empty() || key != previousKey) {
            groups.emplace_back();
            previousKey = key;
        }
        groups.back().push_back(word->GetEffectName());
        words.emplace_back(start, groups.size() - 1);
    }

    const std::vector<std::string> languages = DetectLyricLanguages(dictionary, groups);
    for (size_t i = 0; i < words.size(); ++i) {
        const std::string& text = wordLayer->GetEffect((int)i)->GetEffectName();
        std::string code = languages[words[i].second];
        // A word borrowed from another language: "Noël" in an English phrase.
        if (!dictionary.KnowsWord(text, code) && !dictionary.KnowsWord(text, LYRIC_LANGUAGE_ENGLISH)) {
            for (const auto& other : known) {
                if (dictionary.KnowsWord(text, other)) {
                    code = other;
                    break;
                }
            }
        }
        _starts.emplace_back(words[i].first, std::move(code));
    }
}

std::string LyricTrackLanguage::At(int startMS) const
{
    const auto next = std::upper_bound(_starts.begin(), _starts.end(), startMS,
                                       [](int start, const std::pair<int, std::string>& word) { return start < word.first; });
    return next == _starts.begin() ? _fixed : std::prev(next)->second;
}
