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
#include <string>
#include <string_view>

// wxAuiManager::SavePerspective() writes sizes in pixels, which are wrong when the
// string is loaded at another display scaling. These keep the scaling (in percent)
// with the string and convert the sizes of what is docked. Pure string work, so it can be tested.
namespace AuiPerspective
{
    // Follows the trailing '|' of the perspective and so starts with an empty part, which
    // is where wxAUI stops reading: xLights versions that do not know it load the rest.
    inline constexpr std::string_view SCALE_MARK = "|@@XLSCALE@@";

    inline std::string WithScale(const std::string& perspective, int percent)
    {
        return perspective.empty() ? perspective : perspective + std::string(SCALE_MARK) + std::to_string(percent);
    }

    // One "name=value" part. Only sizes above 0 are scaled: -1 means not set. The
    // place and size of a floating pane stay: they are pixels on its own screen, whose
    // scaling can differ from that of the main window. The floating size that a docked or
    // hidden pane remembers stays too. wxAUI does not scale it when the main window moves,
    // so one converted at startup, on the primary screen, would be wrong on another.
    inline std::string ScalePart(const std::string& part, long from, long to, bool toolbars)
    {
        const size_t equals = part.find('=');
        if (equals == std::string::npos) {
            return part;
        }
        const std::string name = part.substr(0, equals);
        bool scale = name.rfind("dock_size(", 0) == 0 || (toolbars && name == "pos");
        for (const char* size : { "bestw", "besth", "minw", "minh", "maxw", "maxh" }) {
            scale = scale || name == size;
        }
        char* end = nullptr;
        const long value = std::strtol(part.c_str() + equals + 1, &end, 10);
        if (!scale || value <= 0 || *end != '\0') {
            return part;
        }
        return name + "=" + std::to_string(((long long)value * to + from / 2) / from);
    }

    // The perspective of one manager for a display scaling of `percent`. Without a known
    // scaling it is returned as it is. toolbars: "pos" is in pixels in a dock that holds
    // only toolbars, and the index of the pane in all others.
    inline std::string ToScale(const std::string& perspective, int percent, bool toolbars = false)
    {
        const size_t mark = perspective.rfind(SCALE_MARK);
        if (mark == std::string::npos) {
            return perspective;
        }
        const long saved = std::strtol(perspective.c_str() + mark + SCALE_MARK.size(), nullptr, 10);
        if (saved <= 0 || percent <= 0 || saved == percent) {
            return perspective;
        }
        std::string scaled;
        size_t start = 0;
        for (size_t i = 0; i <= mark; ++i) {
            const char c = perspective[i];
            // wxAUI writes a ';' or '|' inside a name as "\;" and "\|"
            if (i < mark && ((c != ';' && c != '|') || (i > 0 && perspective[i - 1] == '\\'))) {
                continue;
            }
            scaled += ScalePart(perspective.substr(start, i - start), saved, percent, toolbars);
            if (i < mark) {
                scaled += c;
            }
            start = i + 1;
        }
        return WithScale(scaled, percent);
    }
}
