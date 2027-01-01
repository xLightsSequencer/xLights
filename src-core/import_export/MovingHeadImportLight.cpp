/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "MovingHeadImportLight.h"
#include "MovingHeadImportColor.h"
#include "MovingHeadImportScan.h"

#include "../render/Effect.h"
#include "../render/EffectLayer.h"
#include "../render/Element.h"
#include "../render/SequenceElements.h"
#include "../utils/Color.h"
#include "../utils/string_utils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <optional>
#include <set>

#include <spdlog/fmt/fmt.h>

namespace MovingHeadImport {

namespace {

constexpr double COLORLESS = 0.15; // saturation below which a wheel color is white or grey

struct Hsv {
    double hue = 0.0; // radians
    double saturation = 0.0;
    double value = 0.0;
};

Hsv ToHsv(const std::array<int, 3>& c) {
    const HSVValue v = xlColor((uint8_t)c[0], (uint8_t)c[1], (uint8_t)c[2]).asHSV();
    return { v.hue * 2.0 * std::numbers::pi, v.saturation, v.value };
}

// OKLab: distances and hues as the eye sees them.
std::array<double, 3> ToLab(const std::array<int, 3>& c) {
    std::array<double, 3> l{};
    for (size_t i = 0; i < 3; ++i) {
        const double u = c[i] / 255.0;
        l[i] = u <= 0.04045 ? u / 12.92 : std::pow((u + 0.055) / 1.055, 2.4);
    }
    const double a = std::cbrt(0.4122214708 * l[0] + 0.5363325363 * l[1] + 0.0514459929 * l[2]);
    const double b = std::cbrt(0.2119034982 * l[0] + 0.6806995451 * l[1] + 0.1073969566 * l[2]);
    const double d = std::cbrt(0.0883024619 * l[0] + 0.2817188376 * l[1] + 0.6299787005 * l[2]);
    return { 0.2104542553 * a + 0.7936177850 * b - 0.0040720468 * d, 1.9779984951 * a - 2.4285922050 * b + 0.4505937099 * d,
             0.0259040371 * a + 0.7827717662 * b - 0.8086757660 * d };
}

double LabDistance(const std::array<int, 3>& a, const std::array<int, 3>& b) {
    const auto p = ToLab(a);
    const auto q = ToLab(b);
    return (p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]);
}

double HueApart(const std::array<int, 3>& a, const std::array<int, 3>& b) {
    const auto p = ToLab(a);
    const auto q = ToLab(b);
    const double d = std::abs(std::atan2(p[2], p[1]) - std::atan2(q[2], q[1]));
    return std::min(d, 2.0 * std::numbers::pi - d);
}

// The color a value shows, as the preview reads the wheel (DmxColorAbilityWheel::SlotIndexForValue).
const WheelSlot* SlotAt(const std::vector<WheelSlot>& wheel, int value) {
    const WheelSlot* found = nullptr;
    if (std::any_of(wheel.begin(), wheel.end(), [](const WheelSlot& s) { return s.dmx == 0; })) {
        for (const WheelSlot& s : wheel) {
            if (s.dmx <= value) {
                found = &s;
            }
        }
        return found;
    }
    if (std::any_of(wheel.begin(), wheel.end(), [](const WheelSlot& s) { return s.dmx == 255; })) {
        const auto it = std::find_if(wheel.begin(), wheel.end(), [&](const WheelSlot& s) { return s.dmx >= value; });
        return it != wheel.end() ? &*it : nullptr;
    }
    for (const WheelSlot& s : wheel) {
        if (found == nullptr || std::abs(s.dmx - value) < std::abs(found->dmx - value)) {
            found = &s;
        }
    }
    return found;
}

int WhiteSlot(const std::vector<WheelSlot>& wheel) {
    const auto it = std::min_element(wheel.begin(), wheel.end(), [](const WheelSlot& a, const WheelSlot& b) {
        auto off = [](const WheelSlot& s) { return (255 - s.rgb[0]) * (255 - s.rgb[0]) + (255 - s.rgb[1]) * (255 - s.rgb[1]) + (255 - s.rgb[2]) * (255 - s.rgb[2]); };
        return off(a) < off(b);
    });
    return it->dmx;
}

int NearestSlot(const std::vector<WheelSlot>& wheel, const std::array<int, 3>& rgb) {
    const Hsv want = ToHsv(rgb);
    auto distance = [&](const WheelSlot& s) {
        const Hsv c = ToHsv(s.rgb);
        return want.saturation * want.saturation + c.saturation * c.saturation - 2.0 * want.saturation * c.saturation * std::cos(want.hue - c.hue) +
               (want.value - c.value) * (want.value - c.value);
    };
    auto closest = [&](auto&& accept, auto&& measure) {
        const WheelSlot* best = nullptr;
        for (const WheelSlot& s : wheel) {
            if (accept(s) && (best == nullptr || measure(s) < measure(*best))) {
                best = &s;
            }
        }
        return best;
    };
    // Red-orange on a wheel is meant as orange, even where there is a deeper slot too.
    const double degrees = want.hue * 180.0 / std::numbers::pi;
    if (degrees >= 10.0 && degrees < 30.0 && want.saturation >= 0.5) {
        const WheelSlot* orange = closest([](const WheelSlot& s) {
            const Hsv c = ToHsv(s.rgb);
            const double d = c.hue * 180.0 / std::numbers::pi;
            return d >= 25.0 && d <= 40.0 && c.saturation >= 0.6 && c.value >= 0.6;
        }, distance);
        if (orange != nullptr) {
            return orange->dmx;
        }
    }
    const WheelSlot* pick = closest([](const WheelSlot&) { return true; }, distance);
    if (ToHsv(pick->rgb).saturation < COLORLESS) {
        return pick->dmx;
    }
    // HSV squeezes the blues and stretches the greens, so a slot much closer in
    // the hue the eye sees, and closer as a whole color, wins.
    auto colored = [](const WheelSlot& s) { return ToHsv(s.rgb).saturation >= 0.3; };
    auto hueApart = [&](const WheelSlot& s) { return HueApart(s.rgb, rgb); };
    const WheelSlot* hue = closest(colored, hueApart);
    if (hue == nullptr) {
        return pick->dmx;
    }
    const double closeHue = hueApart(*hue) + std::numbers::pi / 12.0;
    if (hueApart(*pick) <= closeHue) {
        return pick->dmx;
    }
    auto whole = [&](const WheelSlot& s) { return LabDistance(s.rgb, rgb); };
    const WheelSlot* other = closest([&](const WheelSlot& s) { return colored(s) && hueApart(s) <= closeHue; }, whole);
    return whole(*other) < whole(*pick) ? other->dmx : pick->dmx;
}

// Past its last color a wheel spins.
bool PastTheColors(const std::vector<WheelSlot>& wheel, int value) {
    std::vector<int> gaps;
    for (size_t i = 1; i < wheel.size(); ++i) {
        if (wheel[i].dmx > wheel[i - 1].dmx) {
            gaps.push_back(wheel[i].dmx - wheel[i - 1].dmx);
        }
    }
    std::sort(gaps.begin(), gaps.end());
    return !gaps.empty() && value > wheel.back().dmx + gaps[gaps.size() / 2];
}

int ValueFor(const std::vector<WheelSlot>& wheel, const std::array<int, 3>& rgb) {
    return ToHsv(rgb).saturation < COLORLESS ? WhiteSlot(wheel) : NearestSlot(wheel, rgb);
}

const char* RoleName(Role role) {
    switch (role) {
    case Role::Dimmer:
        return "dimmer";
    case Role::Shutter:
        return "shutter";
    case Role::Color:
        return "color";
    case Role::Gobo:
        return "gobo";
    case Role::Prism:
        return "prism";
    case Role::Focus:
        return "focus";
    case Role::Frost:
        return "frost";
    default:
        return "";
    }
}

const std::string DMX_PREFIXES[] = { "E_SLIDER_DMX", "E_CHECKBOX_INVDMX", "E_VALUECURVE_DMX" };

// The channel a setting of a DMX effect belongs to, or 0.
int DmxChannel(const std::string& key) {
    for (const std::string& prefix : DMX_PREFIXES) {
        if (StartsWith(key, prefix)) {
            return (int)std::strtol(key.c_str() + prefix.size(), nullptr, 10);
        }
    }
    return 0;
}

// One node of the user's row, and what it follows.
struct Link {
    const Head* source = nullptr;
    const Head* head = nullptr;
    int sourceNode = 0;
};

struct Copier {
    Role role;
    std::string sourceType;
    std::string type; // the user's String Type

    // links: for each node of the target row (counted from 0), what it follows.
    NewEffect Copy(Effect* effect, const std::map<int, Link>& links) const {
        NewEffect e;
        e.name = effect->GetEffectName();
        e.startMS = effect->GetStartTimeMS();
        e.endMS = effect->GetEndTimeMS();
        SettingsMap settings = effect->GetSettings();
        SettingsMap palette = effect->GetPaletteMap();
        const Link& first = links.begin()->second;
        if (role == Role::Shutter && first.source->shutter == first.source->dimmer && first.head->dimmer > 0 && e.name != "Off") {
            // One channel does both: the dimmer has the light, and the shutter is open for as long.
            e.name = "On";
            settings.clear();
            OpenShutter(e, settings, palette, links);
        } else if (e.name == "DMX") {
            settings = Dmx(settings, links);
        } else if (e.name != "Off") {
            if (role == Role::Shutter && e.name == "On") {
                OpenShutter(e, settings, palette, links);
            } else {
                KeepLevels(settings, palette);
            }
        }
        e.settings = settings.AsString();
        e.palette = palette.AsString();
        return e;
    }

private:
    SettingsMap Dmx(const SettingsMap& from, const std::map<int, Link>& links) const {
        SettingsMap result;
        for (const auto& [key, value] : from) {
            if (DmxChannel(key) == 0) {
                result[key] = value;
            }
        }
        for (const auto& [node, link] : links) {
            const std::string at = std::to_string(link.sourceNode + 1);
            const std::string to = std::to_string(node + 1);
            for (const std::string& prefix : DMX_PREFIXES) {
                std::string value = from.Get(prefix + at, "");
                if (!value.empty()) {
                    Replace(value, "ID_VALUECURVE_DMX" + at + "|", "ID_VALUECURVE_DMX" + to + "|");
                    result[prefix + to] = value;
                }
            }
            const std::string slider = "E_SLIDER_DMX" + to;
            const std::string curve = "E_VALUECURVE_DMX" + to;
            const bool curved = result.Get(curve, "").find("Active=TRUE") != std::string::npos;
            const std::string inverted = "E_CHECKBOX_INVDMX" + to;
            int value = result.GetInt(slider, 0);
            if (!curved && (role == Role::Color || role == Role::Shutter) && result.GetBool(inverted, false)) {
                value = 255 - value;
                result[slider] = std::to_string(value);
                result.erase(inverted);
            }
            if (role == Role::Color && !link.head->wheel.empty()) {
                if (curved && link.source->wheel.empty()) {
                    result.erase(curve);
                    result[slider] = std::to_string(TranslateWheel(*link.source, *link.head, 255));
                } else if (!curved) {
                    result[slider] = std::to_string(TranslateWheel(*link.source, *link.head, value));
                }
            } else if (role == Role::Shutter && !curved && value > 0 && (value == 255 || value == link.source->shutterOpen)) {
                result[slider] = std::to_string(link.head->shutterOpen);
            }
        }
        return result;
    }

    // An On effect on a shutter row means open, whatever its color or level.
    void OpenShutter(NewEffect& e, SettingsMap& settings, SettingsMap& palette, const std::map<int, Link>& links) const {
        const bool shimmer = settings.GetBool("E_CHECKBOX_On_Shimmer", false);
        const bool full = std::all_of(links.begin(), links.end(), [](const auto& l) { return l.second.head->shutterOpen == 255; });
        if (!shimmer && !full && type != "Node Single Color") {
            e.name = "DMX";
            SettingsMap dmx;
            for (const auto& [key, value] : settings) {
                if (!StartsWith(key, "E_")) {
                    dmx[key] = value;
                }
            }
            for (const auto& [node, link] : links) {
                dmx["E_SLIDER_DMX" + std::to_string(node + 1)] = std::to_string(link.head->shutterOpen);
            }
            settings = dmx;
        } else {
            for (const char* key : { "E_TEXTCTRL_Eff_On_Start", "E_TEXTCTRL_Eff_On_End", "E_SLIDER_On_Transparency", "E_VALUECURVE_On_Transparency" }) {
                settings.erase(key);
            }
        }
        for (const char* key : { "T_TEXTCTRL_Fadein", "T_TEXTCTRL_Fadeout" }) {
            settings.erase(key); // half open is shut on many heads
        }
        for (const char* key : { "C_SLIDER_Brightness", "C_VALUECURVE_Brightness" }) {
            palette.erase(key);
        }
        ChangeColors(palette, [](const xlColor& c) { return c.red == 0 && c.green == 0 && c.blue == 0 ? 0 : 255; });
    }

    // A color only says how bright a channel is, and that depends on the String
    // Type of its row. Where the user's row would send something else, grey does.
    void KeepLevels(const SettingsMap& settings, SettingsMap& palette) const {
        if (!StartsWith(sourceType, "Single Color") && sourceType != "Node Single Color") {
            return;
        }
        const std::string& method = settings.Get("T_CHOICE_LayerMethod", "");
        const bool masks = Contains(method, "Mask") || Contains(method, "Unmask");
        const std::string& from = masks ? std::string("Single Color Intensity") : sourceType;
        bool same = true;
        auto level = [&](const xlColor& c) { return (int)NodeLevel(c, from); };
        SettingsMap changed = palette;
        ChangeColors(changed, [&](const xlColor& c) {
            const bool grey = c.red == c.green && c.green == c.blue;
            const bool anyHue = type == "Single Color Custom" || type == "Node Single Color";
            same = same && (grey || (!anyHue && (int)NodeLevel(c, type) == level(c)));
            return level(c);
        });
        if (!same) {
            palette = changed;
        }
    }

    // Replaces every palette color with the grey of the level it is given.
    template<typename Level>
    static void ChangeColors(SettingsMap& palette, Level&& level) {
        for (int i = 1; i <= 8; ++i) {
            const std::string key = "C_BUTTON_Palette" + std::to_string(i);
            std::string value = palette.Get(key, "");
            // Also inside a color curve, which lists its colors the same way.
            for (size_t at = value.find('#'); at != std::string::npos && at + 7 <= value.size(); at = value.find('#', at + 7)) {
                const std::string color = value.substr(at, 7);
                if (color.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string::npos) {
                    const int v = std::clamp((int)level(xlColor(color)), 0, 255);
                    value.replace(at, 7, fmt::format("#{:02X}{:02X}{:02X}", v, v, v));
                }
            }
            if (!value.empty()) {
                palette[key] = value;
            }
        }
    }
};

// A node's row has one layer: what is on top in the source is added first, and
// an effect whose place is taken is left out.
bool AddToNode(Row& row, NewEffect&& effect) {
    row.layers.resize(1);
    auto& layer = row.layers[0];
    if (std::any_of(layer.begin(), layer.end(), [&](const NewEffect& o) { return effect.startMS < o.endMS && o.startMS < effect.endMS; })) {
        return false;
    }
    layer.push_back(std::move(effect));
    return true;
}

}

namespace {

// Colors held in the source heads' own DMX effects, on the color row's node of
// each head that has one: the value on top at each moment, in as few effects as it takes.
void AddOwnColors(const ScanResult& scan, const std::vector<int>& mapping, std::map<std::pair<std::string, int>, Row>& rows, Conversion& conversion,
                  std::set<std::pair<std::string, int>>& driven) {
    const int frameMS = std::max(1, scan.source->GetFrameMS());
    for (size_t h = 0; h < scan.heads.size() && h < mapping.size(); ++h) {
        const Head& head = scan.heads[h];
        const auto model = scan.channelModels.find({ head.name, head.colorWheel });
        if (mapping[h] < 0 || mapping[h] >= (int)scan.sourceHeads.size() || head.wheel.empty() || model == scan.channelModels.end()) {
            continue;
        }
        const Head& source = scan.sourceHeads[mapping[h]];
        const int channel = source.ChannelOf(Role::Color);
        if (channel == 0 && !source.MixesColor()) {
            continue;
        }
        std::vector<int> values; // for each frame, 0 for none
        if (channel > 0) {
            ChannelStack own;
            for (EffectLayer* layer : SourceStack(scan, source.name)) {
                own.push_back({ layer, channel, "" });
            }
            const Timeline timeline(own, frameMS);
            for (int ms = 0; ms < timeline.endMS; ms += frameMS) {
                values.push_back(TranslateWheel(source, head, (int)std::lround(timeline.At(ms).value_or(0.0))));
            }
        } else {
            const HeadColor mixed(scan, source, false, frameMS);
            for (int ms = 0; ms < mixed.EndMS(); ms += frameMS) {
                const HeadColor::Shown shown = mixed.At(ms);
                const double brightest = std::max({ shown.rgb[0], shown.rgb[1], shown.rgb[2] });
                std::array<int, 3> rgb{};
                for (size_t c = 0; c < 3 && brightest > 0.0; ++c) {
                    rgb[c] = (int)std::lround(shown.rgb[c] * 255.0 / brightest);
                }
                values.push_back(shown.Lit() ? ValueFor(head.wheel, rgb) : 0);
            }
            // In the dark the wheel turns to the next color to be seen.
            int next = 0;
            for (auto v = values.rbegin(); v != values.rend(); ++v) {
                next = *v > 0 ? *v : next;
                *v = next;
            }
        }
        const int endMS = (int)values.size() * frameMS;
        std::vector<std::pair<int, int>> taken; // by effects of the color row itself
        for (int node : { model->second.node, -1 }) {
            if (const auto row = rows.find({ model->second.name, node }); row != rows.end()) {
                for (const auto& layer : row->second.layers) {
                    for (const NewEffect& e : layer) {
                        taken.emplace_back(e.startMS, e.endMS);
                    }
                }
            }
        }
        auto valueAt = [&](int ms) {
            if (std::any_of(taken.begin(), taken.end(), [&](const auto& t) { return ms >= t.first && ms < t.second; })) {
                return 0;
            }
            return values[ms / frameMS];
        };
        int value = 0;
        int from = 0;
        for (int ms = 0; ms <= endMS; ms += frameMS) {
            const int now = ms < endMS ? valueAt(ms) : 0;
            if (now == value) {
                continue;
            }
            if (value > 0) {
                Row& row = rows[{ model->second.name, model->second.node }];
                row.model = model->second.name;
                row.node = model->second.node;
                NewEffect e;
                e.name = "DMX";
                e.settings = "E_SLIDER_DMX1=" + std::to_string(value);
                e.palette = "C_BUTTON_Palette1=#FFFFFF,C_CHECKBOX_Palette1=1";
                e.startMS = from;
                e.endMS = ms;
                AddToNode(row, std::move(e));
                conversion.lightTargets.insert(row.model);
                driven.insert({ head.name, head.colorWheel });
            }
            value = now;
            from = ms;
        }
    }
}

// Whether a wheel nobody drives shows white. Its colors start at a value, but
// the first one is there from 0 on.
bool RestsOnWhite(const Head& head) {
    return !head.wheel.empty() && ToHsv(head.wheel.front().rgb).saturation < COLORLESS && WhiteSlot(head.wheel) == head.wheel.front().dmx;
}

// Takes out the effects of the color rows that only ask for the white the heads
// show anyway, unless they cover another color.
void DropWhite(const ScanResult& scan, std::map<std::pair<std::string, int>, Row>& rows) {
    std::map<std::pair<std::string, int>, int> whites; // for each node of a color row, or -1
    std::set<std::string> models;
    for (const Head& head : scan.heads) {
        if (const auto model = scan.channelModels.find({ head.name, head.colorWheel }); model != scan.channelModels.end() && !head.wheel.empty()) {
            whites[{ model->second.name, model->second.node }] = RestsOnWhite(head) ? head.wheel.front().dmx : -1;
            models.insert(model->second.name);
        }
    }
    auto isWhite = [&](const Row& row, const NewEffect& effect) {
        if (effect.name != "DMX") {
            return false;
        }
        SettingsMap settings;
        settings.Parse(nullptr, effect.settings, "DMX");
        for (const auto& [key, value] : settings) {
            const int channel = DmxChannel(key);
            if (channel == 0) {
                continue;
            }
            if (StartsWith(key, "E_SLIDER_DMX")) {
                const int v = (int)std::strtol(value.c_str(), nullptr, 10);
                const auto white = whites.find({ row.model, row.node >= 0 ? row.node : channel - 1 });
                if (v != 0 && (white == whites.end() || v != white->second)) {
                    return false;
                }
            } else if (value == "1" || value.find("Active=TRUE") != std::string::npos) {
                return false;
            }
        }
        return true;
    };
    for (const std::string& model : models) {
        std::vector<std::pair<int, int>> colored;
        auto each = [&](auto&& use) {
            for (auto& [key, row] : rows) {
                if (key.first == model) {
                    use(row);
                }
            }
        };
        each([&](const Row& row) {
            for (const auto& layer : row.layers) {
                for (const NewEffect& e : layer) {
                    if (!isWhite(row, e)) {
                        colored.emplace_back(e.startMS, e.endMS);
                    }
                }
            }
        });
        // A row that ends up empty stays: erasing what the user has there goes by it.
        each([&](Row& row) {
            for (auto& layer : row.layers) {
                std::erase_if(layer, [&](const NewEffect& e) {
                    return isWhite(row, e) && std::none_of(colored.begin(), colored.end(), [&](const auto& c) { return e.startMS < c.second && c.first < e.endMS; });
                });
            }
            std::erase_if(row.layers, [](const auto& layer) { return layer.empty(); });
        });
    }
}

}

std::array<int, 3> WheelColor(const Head& head, int value) {
    const WheelSlot* slot = value > 0 && !PastTheColors(head.wheel, value) ? SlotAt(head.wheel, value) : nullptr;
    return slot != nullptr ? slot->rgb : std::array<int, 3>{ 255, 255, 255 };
}

int TranslateWheel(const Head& source, const Head& head, int value) {
    if (value <= 0 || head.wheel.empty()) {
        return std::max(0, value);
    }
    if (source.wheel.empty() || PastTheColors(source.wheel, value)) {
        return WhiteSlot(head.wheel);
    }
    const WheelSlot* slot = SlotAt(source.wheel, value);
    return slot != nullptr ? ValueFor(head.wheel, slot->rgb) : value;
}

std::set<std::pair<std::string, int>> ConvertLightRows(const ScanResult& scan, const std::vector<int>& mapping, Conversion& conversion) {
    std::set<std::pair<std::string, int>> driven;
    std::map<std::string, size_t> headsOn; // how many of the user's heads each of their rows has
    for (const auto& [key, model] : scan.channelModels) {
        ++headsOn[model.name];
    }
    std::map<std::pair<std::string, int>, Row> rows;
    for (Role role : { Role::Dimmer, Role::Shutter, Role::Color, Role::Gobo, Role::Prism, Role::Focus, Role::Frost }) {
        for (const SourceRow& sourceRow : scan.sourceRows) {
            std::map<std::string, std::map<int, Link>> targets; // the user's rows, and what their nodes follow
            bool onRow = false;
            for (size_t h = 0; h < scan.heads.size() && h < mapping.size(); ++h) {
                if (mapping[h] < 0 || mapping[h] >= (int)scan.sourceHeads.size()) {
                    continue;
                }
                const Head& source = scan.sourceHeads[mapping[h]];
                if (const int c = source.ChannelOf(role); c == 0 || c == source.pan.channel || c == source.tilt.channel) {
                    continue;
                }
                const auto node = std::find(sourceRow.nodes.begin(), sourceRow.nodes.end(), std::pair{ source.name, source.ChannelOf(role) });
                if (node == sourceRow.nodes.end()) {
                    continue;
                }
                onRow = true;
                const auto model = scan.channelModels.find({ scan.heads[h].name, scan.heads[h].ChannelOf(role) });
                if (model != scan.channelModels.end()) {
                    targets[model->second.name][model->second.node] = { &source, &scan.heads[h], (int)(node - sourceRow.nodes.begin()) };
                }
            }
            if (!onRow) {
                continue;
            }
            const std::vector<EffectLayer*> whole = WholeRowLayers(*scan.source, sourceRow);
            bool any = !whole.empty();
            for (size_t n = 0; n < sourceRow.nodes.size(); ++n) {
                any = any || !NodeLayers(*scan.source, sourceRow, n).empty();
            }
            if (!any) {
                continue;
            }
            if (targets.empty()) {
                if (role == Role::Dimmer || role == Role::Shutter || role == Role::Color) {
                    conversion.notes.push_back(fmt::format("The {} effects on '{}' were left out: none of your models is on the {} channel of these heads.",
                                                           RoleName(role), sourceRow.name, RoleName(role)));
                }
                continue;
            }
            if (sourceRow.submodels.empty()) {
                conversion.lightRows.insert(sourceRow.name);
            }
            conversion.lightRows.insert(sourceRow.submodels.begin(), sourceRow.submodels.end());
            bool outOfOrder = false;
            int lost = 0;
            for (const auto& [name, links] : targets) {
                conversion.lightTargets.insert(name);
                for (const auto& [node, link] : links) {
                    if (!whole.empty() || !NodeLayers(*scan.source, sourceRow, link.sourceNode).empty()) {
                        driven.insert({ link.head->name, link.head->ChannelOf(role) });
                    }
                }
                const std::string& type = std::find_if(scan.channelModels.begin(), scan.channelModels.end(), [&](const auto& m) { return m.second.name == name; })->second.stringType;
                const Copier copier{ role, sourceRow.stringType, type };
                auto rowFor = [&](int node) -> Row& {
                    Row& row = rows[{ name, node }];
                    row.model = name;
                    row.node = node;
                    return row;
                };
                for (const auto& [node, link] : links) {
                    for (EffectLayer* layer : NodeLayers(*scan.source, sourceRow, link.sourceNode)) {
                        for (Effect* e : layer->GetEffects()) {
                            lost += !AddToNode(rowFor(node), copier.Copy(e, { { 0, link } }));
                        }
                    }
                }
                const bool all = links.size() == headsOn[name];
                if (all) {
                    for (EffectLayer* layer : whole) {
                        auto& to = rowFor(-1).layers.emplace_back();
                        for (Effect* e : layer->GetEffects()) {
                            to.push_back(copier.Copy(e, links));
                        }
                    }
                } else {
                    // The row has heads that follow something else, so these go on the
                    // nodes, which have one layer: what is on top there comes first.
                    for (const auto& [node, link] : links) {
                        for (EffectLayer* layer : whole) {
                            for (Effect* e : layer->GetEffects()) {
                                lost += !AddToNode(rowFor(node), copier.Copy(e, { { 0, link } }));
                            }
                        }
                    }
                }
                outOfOrder = outOfOrder || !all || links.size() != sourceRow.nodes.size() ||
                             std::any_of(links.begin(), links.end(), [](const auto& l) { return l.first != l.second.sourceNode; });
            }
            if (lost > 0) {
                conversion.notes.push_back(fmt::format("{} {} effect{} on '{}' {} left out, because a head's {} row has one layer and another effect is on top there.",
                                                       lost, RoleName(role), lost == 1 ? "" : "s", sourceRow.name, lost == 1 ? "was" : "were", RoleName(role)));
            }
            // A chase along the row is in step with the moves only where the user's
            // heads sit on their row as the other show's do on theirs.
            const int chases = (int)std::count_if(whole.begin(), whole.end(), [](EffectLayer* l) {
                return std::any_of(l->GetEffects().begin(), l->GetEffects().end(), [](Effect* e) {
                    const std::string& n = e->GetEffectName();
                    return n != "On" && n != "Off" && n != "DMX" && n != "Color Wash";
                });
            });
            if (outOfOrder && chases > 0) {
                const std::string note = fmt::format("Effects that run along the whole of '{}' were copied as they are, so with your heads they may not match the moves exactly.", sourceRow.name);
                if (std::find(conversion.notes.begin(), conversion.notes.end(), note) == conversion.notes.end()) {
                    conversion.notes.push_back(note);
                }
            }
        }
    }
    AddOwnColors(scan, mapping, rows, conversion, driven);
    DropWhite(scan, rows);
    for (auto& [key, row] : rows) {
        for (auto& layer : row.layers) {
            std::sort(layer.begin(), layer.end(), [](const NewEffect& a, const NewEffect& b) { return a.startMS < b.startMS; });
        }
        conversion.rows.push_back(std::move(row));
    }
    return driven;
}

}
