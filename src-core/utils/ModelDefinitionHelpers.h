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

#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

// What an editor writes into a new face, state or dimming curve definition of a model, and
// the setting names it offers.
namespace ModelDefinitions {
    using Definition = std::map<std::string, std::string>;

    // Without a type the Faces effect takes the settings for pictures and State finds no nodes.
    inline Definition NewNodeRangeDefinition() {
        return { { "Type", "NodeRange" } };
    }

    inline std::vector<std::string> FaceNodeKeys() {
        return { "Mouth-AI", "Mouth-E", "Mouth-etc", "Mouth-FV", "Mouth-L", "Mouth-MBP", "Mouth-O",
                 "Mouth-rest", "Mouth-U", "Mouth-WQ", "Eyes-Open", "Eyes-Closed", "FaceOutline" };
    }

    // Neutral values. Both are written out, as a layout file without a brightness is read as 100.
    inline Definition NewDimmingDefinition() {
        return { { "brightness", "0" }, { "gamma", "1.0" } };
    }

    // Fills in what an editor left out of a dimming curve. A file name takes the place of
    // brightness and gamma, so an empty one must not stay.
    inline void CompleteDimmingDefinition(Definition& definition) {
        const auto file = definition.find("filename");
        if (file != definition.end()) {
            if (!file->second.empty()) {
                return;
            }
            definition.erase(file);
        }
        for (const auto& [key, value] : NewDimmingDefinition()) {
            std::string& current = definition[key];
            if (current.empty()) {
                current = value;
            }
        }
    }

    inline std::vector<std::string> DimmingKeys() {
        return { "gamma", "brightness", "filename" };
    }

    // The characters the desktop states grid takes. The State effect splits its text at spaces and
    // punctuation, so any other name could not be chosen.
    inline bool IsStateName(const std::string& name) {
        return !name.empty() &&
               name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_/\\|#") == std::string::npos;
    }

    // Adds a state without nodes and returns the setting that takes its nodes: s001 with the name
    // in s001-Name. The desktop states grid shows only numbers written with three digits. Sets the
    // type if there is none, as in definitions of older iPad versions.
    inline std::string AddState(Definition& definition, const std::string& name) {
        definition.try_emplace("Type", "NodeRange");
        std::set<long> used;
        for (const auto& [key, value] : definition) {
            if (key.size() > 1 && key[0] == 's') {
                used.insert(std::strtol(key.c_str() + 1, nullptr, 10));
            }
        }
        long number = 1;
        while (used.contains(number)) {
            ++number;
        }
        const std::string digits = std::to_string(number);
        const std::string key = "s" + std::string(digits.size() < 3 ? 3 - digits.size() : 0, '0') + digits;
        definition[key] = "";
        definition[key + "-Name"] = name;
        return key;
    }
}
