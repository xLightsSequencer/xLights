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

// Dimmer, shutter, color and similar rows (channel models with a node on each
// head) carried over to the user's rows of the same kind, each of the user's
// heads taking the node of the source head it follows.

#include <array>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "MovingHeadImport.h"

namespace MovingHeadImport {

// The value on the head's color wheel for the color a value on the source
// head's wheel shows. 0 stays 0; white where the color isn't known.
int TranslateWheel(const Head& source, const Head& head, int value);
// The color a value on the head's wheel shows; white where that isn't known.
std::array<int, 3> WheelColor(const Head& head, int value);

// Adds the rows to the conversion. Returns the (head, channel) of the user's that they drive.
std::set<std::pair<std::string, int>> ConvertLightRows(const ScanResult& scan, const std::vector<int>& mapping, Conversion& conversion);

}
