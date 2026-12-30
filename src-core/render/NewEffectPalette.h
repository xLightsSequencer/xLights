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

// The palette for an effect that a key binding, the effect wheel or the Touch Bar adds:
// what the Colors panel shows. Selecting the new effect resets the panels and loads the
// effect's own values back, so an effect added without a palette would lose the colours
// the user ticked.
// effectSettings is the binding's own text. A binding that sets Colors panel values
// (C_ keys) owns them all: mixing in the panel's would tick colours it did not ask for.
[[nodiscard]] inline std::string PaletteForNewEffect(const std::string& effectSettings, const std::string& colorPanelText) {
    if (effectSettings.starts_with("C_") || effectSettings.find(",C_") != std::string::npos) {
        return {};
    }
    return colorPanelText;
}
