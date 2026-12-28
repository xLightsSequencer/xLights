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
#include <vector>

// What an editor writes into a new face, state or dimming curve definition of a model, and
// the setting names it offers.
namespace ModelDefinitions {
    using Definition = std::map<std::string, std::string>;

    inline Definition NewNodeRangeDefinition() {
        return {};
    }

    inline std::vector<std::string> FaceNodeKeys() {
        return { "AI", "E", "FV", "L", "MBP", "O", "U", "WQ", "etc", "Eyes-Open", "Eyes-Closed" };
    }

    inline std::vector<std::string> DimmingKeys() {
        return { "gamma", "offset", "subtract", "scale", "file" };
    }

    inline bool IsStateName(const std::string& name) {
        return !name.empty();
    }

    // Adds a state without nodes and returns the setting that takes its nodes.
    inline std::string AddState(Definition& definition, const std::string& name) {
        definition[name] = "";
        return name;
    }
}
