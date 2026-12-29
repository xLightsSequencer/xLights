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

// Sizes of point-style (Square/Smooth) lights in a video export.

// How much larger the video is than the pane whose look it copies, both heights
// in pixels. A pane shorter than MIN_PANE_HEIGHT (in the display's logical
// units) counts as that tall: its lights are out of proportion to begin with,
// and matching them would merge the lights of a large video into blobs.
inline double ExportLightSizeRatio(int exportHeight, int paneHeight, double displayScale) {
    constexpr double MIN_PANE_HEIGHT = 270.0;
    if (exportHeight <= 0) {
        return 1.0;
    }
    return exportHeight / std::max((double)paneHeight, MIN_PANE_HEIGHT * std::max(1.0, displayScale));
}

// The point size to ask a graphics context for, so that a light drawn for
// `points` comes out `scale` times as large. The contexts add a pixel to the
// size they are given, which has to grow with the rest.
inline double ExportPointSize(double points, double scale) {
    if (scale == 1.0) {
        return points;
    }
    return std::max(1.0, (points + 1.0) * scale - 1.0);
}
