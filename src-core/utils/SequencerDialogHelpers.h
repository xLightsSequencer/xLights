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

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

// Decisions of the sequencer's small dialogs, kept free of any UI so they can be tested.
namespace SequencerDialogs {
    // The latest time Effect Timing accepts: the end of the sequence, or of an effect that
    // already ends after it, on the next multiple of the step.
    inline int LatestEffectEndMS(int sequenceEndMS, int effectEndMS, int stepMS) {
        const int end = std::max({ sequenceEndMS, effectEndMS, stepMS });
        return (end + stepMS - 1) / stepMS * stepMS;
    }

    // The rows to tick for a saved canvas selection such as "0|2|Blend". Model Blending is the
    // last row, when there is one. Anything that has no row is left out.
    inline std::vector<int> CanvasRowsToTick(const std::string& layersSelected, int rowCount, bool hasBlendRow) {
        std::vector<int> rows;
        size_t start = 0;
        while (start <= layersSelected.size()) {
            const size_t end = std::min(layersSelected.find('|', start), layersSelected.size());
            const std::string item = layersSelected.substr(start, end - start);
            start = end + 1;
            if (item == "Blend") {
                if (hasBlendRow && rowCount > 0) {
                    rows.push_back(rowCount - 1);
                }
                continue;
            }
            char* rest = nullptr;
            const long row = std::strtol(item.c_str(), &rest, 10);
            if (rest != item.c_str() && *rest == '\0' && row >= 0 && row < rowCount) {
                rows.push_back((int)row);
            }
        }
        return rows;
    }

    // The new sequence wizard offers 25 ms, 50 ms and Custom. This is the one marked as the default for a saved
    // frame interval; 0 means Custom. Without a saved one new sequences use 50 ms.
    inline int WizardDefaultFrameRate(int savedMS) {
        if (savedMS <= 0) {
            return 50;
        }
        return savedMS == 25 || savedMS == 50 ? savedMS : 0;
    }

    // "40" for 25 ms, "33.3" for 30 ms.
    inline std::string FramesPerSecondText(int ms) {
        if (ms <= 0) {
            return "0";
        }
        const long long tenths = (10000LL + ms / 2) / ms;
        const std::string whole = std::to_string(tenths / 10);
        return tenths % 10 == 0 ? whole : whole + "." + std::to_string(tenths % 10);
    }

    // The new sequence wizard shows "30.000" as "30" and "45.500" as "45.5".
    inline std::string WizardDurationText(std::string seconds) {
        if (seconds.find('.') != std::string::npos && seconds.find_first_not_of("0123456789.") == std::string::npos) {
            seconds.erase(seconds.find_last_not_of('0') + 1);
            if (seconds.back() == '.') {
                seconds.pop_back();
            }
        }
        return seconds;
    }

    // "0.1" for 100 ms.
    inline std::string WizardSecondsText(int ms) {
        return WizardDurationText(std::to_string(ms / 1000) + "." + std::to_string(1000 + ms % 1000).substr(1));
    }

    // A sequence with less than one whole frame has no frames and can't be saved.
    inline bool HasOneFrame(long durationMS, int frameMS) {
        return durationMS > 0 && durationMS >= frameMS;
    }

    // Digits with at most one point, and at least 0.05 seconds. Reading as far as it goes would make "45,5" 45 seconds;
    // the wizard says that it is wrong instead.
    inline bool WizardTakesDuration(const std::string& text) {
        const size_t first = text.find_first_not_of(' ');
        if (first == std::string::npos) {
            return false;
        }
        const std::string seconds = text.substr(first, text.find_last_not_of(' ') - first + 1);
        return seconds.find_first_not_of("0123456789.") == std::string::npos &&
               std::count(seconds.begin(), seconds.end(), '.') <= 1 && std::strtod(seconds.c_str(), nullptr) >= 0.05;
    }

    // What Done makes in the new sequence wizard, or why it can't.
    enum class WizardDone { NoAudio, NoAudioFile, WrongDuration, ShorterThanFrame, NoModels, AllModels, View };

    inline WizardDone WhatWizardDoneMakes(const std::string& type, const std::string& duration, int frameMS, bool hasAudioFile, const std::string& view) {
        const double seconds = std::strtod(duration.c_str(), nullptr);
        if (type == "Media") {
            // Not typed: the length of the audio. Without a file it is still that of the type before.
            if (!hasAudioFile) {
                return WizardDone::NoAudioFile;
            }
            if (seconds <= 0) {
                return WizardDone::NoAudio;
            }
        } else if (!WizardTakesDuration(duration)) {
            return WizardDone::WrongDuration;
        }
        if (!HasOneFrame(std::lround(seconds * 1000), frameMS)) {
            return WizardDone::ShorterThanFrame;
        }
        // An effect sequence starts without models, whatever the view.
        if (type == "Effect" || view == "Empty") {
            return WizardDone::NoModels;
        }
        return view == "All Models" ? WizardDone::AllModels : WizardDone::View;
    }

    inline bool WizardCanCreate(WizardDone done) {
        return done == WizardDone::NoModels || done == WizardDone::AllModels || done == WizardDone::View;
    }
}
