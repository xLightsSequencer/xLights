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
#include <climits>
#include <vector>

// Where a window goes on the screens, kept free of any UI so it can be tested.
namespace WindowPlacement {
    struct Rect {
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;

        bool operator==(const Rect&) const = default;
    };

    inline int OverlapArea(const Rect& a, const Rect& b) {
        const int width = std::min(a.x + a.width, b.x + b.width) - std::max(a.x, b.x);
        const int height = std::min(a.y + a.height, b.y + b.height) - std::max(a.y, b.y);
        return width > 0 && height > 0 ? width * height : 0;
    }

    // All four corners are on a screen. They may be on different ones, as a window can be spread
    // over two. The outer margin of the window, such as an invisible border, may be cut off.
    inline bool CornersVisible(const Rect& window, const std::vector<Rect>& screens, int margin) {
        const int left = window.x + margin;
        const int top = window.y + margin;
        const int right = window.x + window.width - 1 - margin;
        const int bottom = window.y + window.height - 1 - margin;
        auto visible = [&screens](int x, int y) {
            return std::any_of(screens.begin(), screens.end(), [x, y](const Rect& s) {
                return x >= s.x && x < s.x + s.width && y >= s.y && y < s.y + s.height;
            });
        };
        return visible(left, top) && visible(right, top) && visible(left, bottom) && visible(right, bottom);
    }

    // Moves a window with a corner off the screens back onto them. Any other window stays where it is.
    // If moving it up or down is enough, it may stay spread over the same screens. Otherwise it goes onto
    // the screen that shows most of it, and is made smaller if it is larger than that screen, but not
    // below the minimum size. If it still does not fit, its title bar and left side stay visible.
    inline Rect MoveOntoScreen(const Rect& window, const std::vector<Rect>& screens, int margin, int minWidth, int minHeight) {
        if (screens.empty() || CornersVisible(window, screens, margin)) {
            return window;
        }
        Rect moved = window;
        int top = INT_MIN;
        int bottom = INT_MAX;
        for (const Rect& s : screens) {
            if (OverlapArea(window, s) > 0) {
                top = std::max(top, s.y);
                bottom = std::min(bottom, s.y + s.height);
            }
        }
        // INT_MIN: the window is on none of them.
        if (top != INT_MIN && bottom - top >= window.height) {
            moved.y = std::clamp(window.y, top, bottom - window.height);
            if (CornersVisible(moved, screens, margin)) {
                return moved;
            }
        }

        const Rect& screen = *std::max_element(screens.begin(), screens.end(), [&window](const Rect& a, const Rect& b) {
            return OverlapArea(window, a) < OverlapArea(window, b);
        });
        moved.width = std::min(window.width, std::max(screen.width, minWidth));
        moved.height = std::min(window.height, std::max(screen.height, minHeight));
        moved.x = std::max(screen.x, std::min(window.x, screen.x + screen.width - moved.width));
        moved.y = std::max(screen.y, std::min(window.y, screen.y + screen.height - moved.height));
        return moved;
    }
}
