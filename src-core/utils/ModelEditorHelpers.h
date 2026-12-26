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
#include <string>
#include <utility>

// Decisions of the model editor windows, kept free of any UI so they can be tested.
namespace ModelEditors {
    using Definitions = std::map<std::string, std::map<std::string, std::string>>;

    // Where a point of a width x height area lands when the area is turned by quarter turns.
    // At 90 and 270 degrees the turned area is height x width.
    inline std::pair<float, float> RotateInArea(float x, float y, float width, float height, int degrees) {
        switch (((degrees % 360) + 360) % 360) {
            case 90:
                return { y, width - x };
            case 180:
                return { width - x, height - y };
            case 270:
                return { height - y, x };
            default:
                return { x, y };
        }
    }

    // Faces and states hold the same data when they differ only in settings without a value:
    // showing a definition adds those.
    inline bool SameDefinitions(Definitions a, Definitions b) {
        auto dropEmpty = [](Definitions& definitions) {
            for (auto& it : definitions) {
                std::erase_if(it.second, [](const auto& setting) { return setting.second.empty(); });
            }
        };
        dropEmpty(a);
        dropEmpty(b);
        return a == b;
    }
}
