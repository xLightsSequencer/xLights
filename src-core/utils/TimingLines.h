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
#include <cstddef>
#include <vector>

// The times of a timing track that get a line over the effects: each one once, and none much closer
// than minGapMS to the line before it. Always counted from the start of the track, so that the same
// lines are drawn wherever the grid is scrolled to.
inline std::vector<int> TimingLinesToDraw(std::vector<int> times, double minGapMS)
{
    // A mark that was moved past another one keeps its place in the layer
    if (!std::is_sorted(times.begin(), times.end())) {
        std::sort(times.begin(), times.end());
    }
    times.erase(std::unique(times.begin(), times.end()), times.end());
    std::vector<int> drawn;
    size_t last = 0;
    size_t step = 0;
    for (size_t i = 0; i < times.size(); ++i) {
        if (!drawn.empty()) {
            // Marks of a steady beat are rounded to frames; a little slack keeps their lines regular
            const double needed = i - last == step ? 0.8 * minGapMS : minGapMS;
            if (times[i] - drawn.back() < needed) {
                continue;
            }
            step = i - last;
        }
        drawn.push_back(times[i]);
        last = i;
    }
    return drawn;
}
