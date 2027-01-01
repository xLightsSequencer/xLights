/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "MovingHeadImportColor.h"
#include "MovingHeadImportLight.h"

#include "../render/EffectLayer.h"
#include "../utils/Color.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <spdlog/fmt/fmt.h>

namespace MovingHeadImport {

namespace {

using Rgb = std::array<int, 3>;

constexpr double CLOSE_ENOUGH = 1.5; // of 255

std::string ColorPoint(const Rgb& c) {
    const HSVValue v = xlColor((uint8_t)c[0], (uint8_t)c[1], (uint8_t)c[2]).asHSV();
    return fmt::format("{:.6f},{:.6f},{:.6f}", v.hue, v.saturation, v.value);
}

// The last frame a straight change from `first` can reach without leaving the colors in between.
size_t StraightTo(const std::vector<Rgb>& colors, size_t first, size_t end) {
    std::array<double, 3> low;
    std::array<double, 3> high;
    low.fill(std::numeric_limits<double>::lowest());
    high.fill(std::numeric_limits<double>::max());
    size_t reached = first;
    for (size_t i = first + 1; i < end; ++i) {
        const double steps = (double)(i - first);
        bool open = true;
        bool fits = true;
        for (size_t c = 0; c < 3; ++c) {
            const double change = colors[i][c] - colors[first][c];
            fits = fits && change / steps >= low[c] && change / steps <= high[c];
            low[c] = std::max(low[c], (change - CLOSE_ENOUGH) / steps);
            high[c] = std::min(high[c], (change + CLOSE_ENOUGH) / steps);
            open = open && low[c] <= high[c];
        }
        if (fits) {
            reached = i;
        }
        if (!open) {
            break;
        }
    }
    return reached;
}

}

double HeadColor::Channel::At(int ms) const {
    if (row) {
        if (const auto value = row->At(ms); value) {
            return *value;
        }
    }
    return own ? own->At(ms).value_or(0.0) : 0.0;
}

std::optional<HeadColor::Channel> HeadColor::Read(const ScanResult& scan, int channel) {
    if (channel <= 0 || channel == _head.pan.channel || channel == _head.tilt.channel) {
        return std::nullopt;
    }
    Channel result;
    if (const auto it = scan.sourceChannelRows.find({ _head.name, channel }); it != scan.sourceChannelRows.end()) {
        result.row.emplace(it->second, _frameMS);
        _endMS = std::max(_endMS, result.row->endMS);
        _unreadable += result.row->unreadable;
    }
    ChannelStack own;
    for (EffectLayer* layer : SourceStack(scan, _head.name)) {
        own.push_back({ layer, channel, "" });
    }
    result.own.emplace(own, _frameMS);
    _endMS = std::max(_endMS, result.own->endMS);
    return result;
}

HeadColor::HeadColor(const ScanResult& scan, const Head& head, bool useShutter, int frameMS) : _head(head), _frameMS(frameMS) {
    _dimmer = Read(scan, head.dimmer);
    if (head.shutter != head.dimmer && (useShutter || scan.sourceChannelRows.count({ head.name, head.shutter }) != 0)) {
        _shutter = Read(scan, head.shutter);
    }
    if (head.MixesColor()) {
        for (int channel : head.rgbw) {
            _mixed.push_back(Read(scan, channel).value_or(Channel{}));
        }
        if (std::none_of(_mixed.begin(), _mixed.end(), [](const Channel& c) { return c.row.has_value(); })) {
            _effects.emplace(SourceStack(scan, head.name), head, frameMS);
            _endMS = std::max(_endMS, _effects->endMS);
        }
    } else {
        const int unreadable = _unreadable;
        _wheel = Read(scan, head.ChannelOf(Role::Color));
        _unreadable = unreadable;
    }
}

HeadColor::Shown HeadColor::At(int ms) const {
    Shown shown;
    shown.light = _dimmer ? _dimmer->At(ms) / 255.0 : 1.0;
    if (_shutter && !_head.ShutterOpen(_shutter->At(ms))) {
        shown.light = 0.0;
    }
    if (const auto c = _effects ? _effects->At(ms, std::numeric_limits<size_t>::max()) : std::nullopt; c) {
        shown.rgb = *c;
    } else if (!_mixed.empty()) {
        const double white = _mixed[3].At(ms);
        for (size_t c = 0; c < 3; ++c) {
            shown.rgb[c] = std::min(255.0, _mixed[c].At(ms) + white);
        }
    } else {
        const std::array<int, 3> c = WheelColor(_head, _wheel ? (int)std::lround(_wheel->At(ms)) : 0);
        shown.rgb = { (double)c[0], (double)c[1], (double)c[2] };
    }
    return shown;
}

std::string ColorCommand(const ColorEffect& effect) {
    return "Color: " + ColorPoint(effect.from) + (effect.to != effect.from ? "," + ColorPoint(effect.to) : "");
}

std::vector<ColorEffect> MixedColors(const HeadColor& source, const Head& head, bool keepBrightness, int frameMS) {
    const bool dims = head.dimmer > 0;
    std::vector<Rgb> colors;
    for (int ms = 0; ms < source.EndMS(); ms += frameMS) {
        const HeadColor::Shown shown = source.At(ms);
        double scale = shown.light;
        if (dims) {
            const double brightest = std::max({ shown.rgb[0], shown.rgb[1], shown.rgb[2], 1.0 });
            scale = !shown.Lit() ? 0.0 : (keepBrightness ? 1.0 : 255.0 / brightest);
        }
        Rgb c;
        for (size_t i = 0; i < 3; ++i) {
            c[i] = (int)std::clamp(std::lround(shown.rgb[i] * scale), 0L, 255L);
        }
        colors.push_back(c);
    }
    const Rgb dark{};
    if (dims) {
        Rgb next = dark;
        for (auto c = colors.rbegin(); c != colors.rend(); ++c) {
            next = *c != dark ? *c : next;
            *c = next;
        }
    }
    std::vector<ColorEffect> effects;
    for (size_t first = 0; first < colors.size();) {
        if (colors[first] == dark) {
            ++first;
            continue;
        }
        const size_t end = std::find(colors.begin() + first, colors.end(), dark) - colors.begin();
        const size_t last = StraightTo(colors, first, end);
        effects.push_back({ (int)first * frameMS, (int)(last + 1) * frameMS, colors[first], colors[last] });
        first = last + 1;
    }
    return effects;
}

}
