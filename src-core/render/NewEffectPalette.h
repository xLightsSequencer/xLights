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

#include "CommandExecutor.h"
#include "Effect.h"

#include <functional>
#include <string>

// A just-added effect with no palette (a key binding, Find Command, the effect wheel or
// the Touch Bar makes one) takes the colours ticked in the Colors panel. One that arrives
// with a palette, such as a drop from the toolbar or most pastes, keeps it.
[[nodiscard]] inline bool NewEffectNeedsPanelPalette(bool isNew, const Effect& effect) {
    return isNew && effect.GetPaletteMap().empty();
}

// The Colors panel's text without the values the effect's own settings name: a key
// binding can carry colours, and those are loaded after the palette is given.
[[nodiscard]] inline std::string PanelPaletteForNewEffect(const Effect& effect, const std::string& panelPalette) {
    const SettingsMap& settings = effect.GetSettings();
    std::string kept;
    size_t start = 0;
    while (start < panelPalette.size()) {
        size_t end = panelPalette.find(',', start);
        if (end == std::string::npos) {
            end = panelPalette.size();
        }
        const std::string entry = panelPalette.substr(start, end - start);
        start = end + 1;
        const std::string key = entry.substr(0, entry.find('='));
        if (key.empty() || settings.Contains(key)) {
            continue;
        }
        if (!kept.empty()) {
            kept += ',';
        }
        kept += entry;
    }
    return kept;
}

// Loads a selected effect into the panels. resetPanelsAndLoad always resets them first,
// which unticks every colour, so a new effect that takes its colours from the Colors
// panel is given them before that and they are loaded back with the rest.
inline void LoadEffectIntoPanels(Effect& effect, bool isNew, CommandExecutor& executor,
                                 const std::function<std::string()>& readColorPanel,
                                 const std::function<void()>& resetPanelsAndLoad) {
    if (NewEffectNeedsPanelPalette(isNew, effect)) {
        const std::string palette = PanelPaletteForNewEffect(effect, readColorPanel());
        executor.EditEffect(&effect, [&palette](Effect& e) { e.SetPalette(palette); }, false);
    }
    resetPanelsAndLoad();
}
