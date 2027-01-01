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

// Color for the user's heads that mix it from red, green and blue, and for the
// followers of source heads that do.

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "MovingHeadImportScan.h"

namespace MovingHeadImport {

// The color and light of a source head, frame by frame.
class HeadColor {
public:
    HeadColor(const ScanResult& scan, const Head& head, bool useShutter, int frameMS);

    struct Shown {
        std::array<double, 3> rgb{}; // 0..255, as bright as the head makes it itself
        double light = 0.0;          // 0..1, from its dimmer and shutter
        [[nodiscard]] bool Lit() const { return light > 0.0 && (rgb[0] > 0.0 || rgb[1] > 0.0 || rgb[2] > 0.0); }
    };
    [[nodiscard]] Shown At(int ms) const;
    [[nodiscard]] int EndMS() const { return _endMS; }
    [[nodiscard]] int Unreadable() const { return _unreadable; }

private:
    // What reaches one channel: a row of its own, or else the head's row.
    struct Channel {
        std::optional<Timeline> row;
        std::optional<Timeline> own;
        [[nodiscard]] double At(int ms) const;
    };
    [[nodiscard]] std::optional<Channel> Read(const ScanResult& scan, int channel);

    const Head& _head;
    int _frameMS;
    std::vector<Channel> _mixed; // red, green, blue, white
    std::optional<EffectColors> _effects; // of Moving Head effects, where the colors have no rows of their own
    std::optional<Channel> _wheel;
    std::optional<Channel> _dimmer;
    std::optional<Channel> _shutter;
    int _endMS = 0;
    int _unreadable = 0;
};

// Goes evenly from one color to the other.
struct ColorEffect {
    int startMS = 0;
    int endMS = 0;
    std::array<int, 3> from{};
    std::array<int, 3> to{};
};

// "Color: ..." for a Moving Head effect.
std::string ColorCommand(const ColorEffect& effect);

// For one of the user's heads that mix their color. Without a dimmer the color
// carries the light as well. With one, the color stays on in the dark, where it
// is already the next one to be seen.
std::vector<ColorEffect> MixedColors(const HeadColor& source, const Head& head, bool keepBrightness, int frameMS);

}
