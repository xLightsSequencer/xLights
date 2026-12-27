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
}
