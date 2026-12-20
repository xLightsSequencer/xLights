/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxColorAbilityWheel.h"
#include "../Model.h"
#include "../Node.h"
#include "Color.h"

#include <algorithm>
#include <cmath>

namespace {
// HSL hue in [0,1], or -1 for grey.  Was xlColor::asHSL().hue, moved here as the
// only caller when HSLValue was removed from Color.h.  HSV hue is NOT a drop-in:
// it returns 0 for grey, which would let a white/grey wheel slot false-match a
// hue-0 (red) colour.  The -1 grey sentinel keeps grey matching only grey.
double hslHue(const xlColor& c) {
    double r = c.red / 255.0, g = c.green / 255.0, b = c.blue / 255.0;
    double mn = std::min(r, std::min(g, b));
    double mx = std::max(r, std::max(g, b));
    double delta = mx - mn;
    if (delta == 0.0) {
        return -1.0;   // grey
    }
    double dr = (((mx - r) / 6.0) + (delta / 2.0)) / delta;
    double dg = (((mx - g) / 6.0) + (delta / 2.0)) / delta;
    double db = (((mx - b) / 6.0) + (delta / 2.0)) / delta;
    double hue;
    if (r == mx)      hue = db - dg;
    else if (g == mx) hue = (1.0 / 3.0) + dr - db;
    else              hue = (2.0 / 3.0) + dg - dr;
    if (hue < 0.0) hue += 1.0;
    if (hue > 1.0) hue -= 1.0;
    return hue;
}
}

DmxColorAbilityWheel::DmxColorAbilityWheel() :
    DmxColorAbility()
{
    _colorType = DMX_COLOR_TYPE::DMX_COLOR_WHEEL;
    InitColor();
};

void DmxColorAbilityWheel::InitColor()
{
    if (colors.empty()) {
        colors.emplace_back(xlWHITE, 10);
        colors.emplace_back(xlRED, 30);
        colors.emplace_back(xlGREEN, 50);
        colors.emplace_back(xlBLUE, 70);
    }
}

bool DmxColorAbilityWheel::IsColorChannel(uint32_t channel) const
{
    return (wheel_channel == channel || dimmer_channel == channel);
}

int DmxColorAbilityWheel::GetNumChannels() const
{
    int num_channels = 0;
    num_channels += wheel_channel > 0 ? 1 : 0;
    num_channels += dimmer_channel > 0 ? 1 : 0;
    return num_channels;
}

void DmxColorAbilityWheel::SetColorPixels(const xlColor& color, xlColorVector& pixelVector) const
{
    if (auto const& colordata = GetDMXWheelValue(color); colordata) {
        if (CheckChannel(wheel_channel, pixelVector.size())) {
            pixelVector[wheel_channel - 1] = *colordata;
        }
        if (CheckChannel(dimmer_channel, pixelVector.size())) {
            HSVValue hsv = color.asHSV();
            int intensity = (hsv.value * 255.0);
            xlColor c(intensity, intensity, intensity);
            pixelVector[dimmer_channel - 1] = c;
        }
    }
}

std::list<std::string> DmxColorAbilityWheel::CheckModelSettings(Model *m) const
{
    std::list<std::string> res;
    auto nodeCount = m->GetNodeCount();

    if (wheel_channel > nodeCount) {
        res.push_back("    ERR: Model " + m->GetName() + " color wheel channel refers to a channel (" + std::to_string(wheel_channel) + ") not present on the model which only has " + std::to_string(nodeCount) + " channels.");
    }
    if (dimmer_channel > nodeCount) {
        res.push_back("    ERR: Model " + m->GetName() + " dimmer channel refers to a channel (" + std::to_string(dimmer_channel) + ") not present on the model which only has " + std::to_string(nodeCount) + " channels.");
    }
    return res;
}

bool DmxColorAbilityWheel::IsValidModelSettings(Model* m) const
{
    auto nodeCount = m->GetNodeCount();

    return (wheel_channel < nodeCount + 1 &&
            dimmer_channel < nodeCount + 1);
}

xlColor DmxColorAbilityWheel::GetBeamColor( const std::vector<NodeBaseClassPtr>& Nodes) const
{
    auto NodeCount = Nodes.size();
    xlColor beam_color(xlWHITE);
    if (CheckChannel(wheel_channel, NodeCount) && !colors.empty()) {
        xlColor proxy = xlBLACK;
        Nodes[wheel_channel - 1]->GetColor(proxy);

        if (auto const& colordata = GetWheelColorFromDMXValue(proxy); colordata) {
            beam_color = *colordata;
        }else {
             beam_color = xlBLACK;
        }

        if (CheckChannel(dimmer_channel, NodeCount)) {
            xlColor proxy;
            Nodes[dimmer_channel - 1]->GetColor(proxy);
            HSVValue hsv = proxy.asHSV();
            beam_color.red = (beam_color.red * hsv.value);
            beam_color.blue = (beam_color.blue * hsv.value);
            beam_color.green = (beam_color.green * hsv.value);
        }
    }
    return beam_color;
}

bool DmxColorAbilityWheel::ApplyChannelTransparency(xlColor& color, int transparency, uint32_t channel) const
{
    if (channel == wheel_channel) {
        color = xlWHITE;
        Model::ApplyTransparency(color, transparency, transparency);
        return true;
    } else if (channel == dimmer_channel) {
        color = xlWHITE;
        Model::ApplyTransparency(color, transparency, transparency);
        return true;
    }
    return false;
}

void DmxColorAbilityWheel::GetColor(xlColor &color, int transparency, int blackTransparency, bool allowSelected,
                               const xlColor *c, const std::vector<NodeBaseClassPtr> &Nodes) const {
    xlColor beam_color(xlBLACK);
    if (c != nullptr) {
        beam_color = *c;
    } else if (!allowSelected) {
        if (CheckChannel(wheel_channel, Nodes.size())) {
            xlColor proxy;
            Nodes[wheel_channel - 1]->GetColor(proxy);
            if (auto const& colordata = GetWheelColorFromDMXValue(proxy); colordata) {
                beam_color = *colordata;
                if (CheckChannel(dimmer_channel, Nodes.size())) {
                    xlColor proxy;
                    Nodes[dimmer_channel - 1]->GetColor(proxy);

                    HSVValue hsv = proxy.asHSV();
                    beam_color.red = (beam_color.red * hsv.value);
                    beam_color.blue = (beam_color.blue * hsv.value);
                    beam_color.green = (beam_color.green * hsv.value);
                }
            }
        }
    }
    int trans = beam_color == xlBLACK ? blackTransparency : transparency;
    Model::ApplyTransparency(beam_color, trans, trans);
    color = beam_color;
}

[[nodiscard]] xlColor DmxColorAbilityWheel::GetColorPixels(xlColorVector const& pixelVector) const
{
    xlColor beam_color(xlBLACK);
    if (CheckChannel(wheel_channel, pixelVector.size())) {
        xlColor const& proxy = pixelVector[wheel_channel - 1];
        if (auto const& colordata = GetWheelColorFromDMXValue(proxy); colordata) {
            beam_color = *colordata;
            if (CheckChannel(dimmer_channel, pixelVector.size())) {
                xlColor const& proxy = pixelVector[dimmer_channel - 1];
                HSVValue hsv = proxy.asHSV();
                beam_color.red = (beam_color.red * hsv.value);
                beam_color.blue = (beam_color.blue * hsv.value);
                beam_color.green = (beam_color.green * hsv.value);
            }
        }
    }
    return beam_color;
}

void DmxColorAbilityWheel::SetNodeNames(std::vector<std::string>& names, const std::string &pfx) const
{
    if (CheckChannel(wheel_channel, names.size())) {
        names[wheel_channel - 1] = pfx + "Color Wheel";
    }
    if (CheckChannel(dimmer_channel, names.size())) {
        names[dimmer_channel - 1] = pfx + "Dimmer";
    }
}

void DmxColorAbilityWheel::AddColor(const std::string& dmxcolor, uint8_t dmxVal)
{
    colors.emplace_back(xlColor(dmxcolor), dmxVal);
}

std::optional<xlColor> DmxColorAbilityWheel::GetDMXWheelValue(xlColor const& color) const
{
    if (auto const found{ std::find_if(colors.begin(), colors.end(),
                                       [&color](auto const& col)
        {
            //return color == col.color;
            return (std::abs(hslHue(color) - hslHue(col.color)) < 0.01);
        }) };
        found != colors.end()) {
        uint8_t dmxV{ (*found).dmxValue };
        xlColor c(dmxV, dmxV, dmxV);
        return c;
    }
    return std::nullopt;
}

std::optional<xlColor> DmxColorAbilityWheel::GetWheelColorFromDMXValue(xlColor const& dmx) const
{
    int idx = SlotIndexForValue(dmx.Red());
    if (idx < 0) {
        return std::nullopt;
    }
    return colors[idx].color;
}

std::vector<int> DmxColorAbilityWheel::WheelOrder() const
{
    std::vector<int> order(colors.size());
    for (size_t i = 0; i < colors.size(); ++i) {
        order[i] = (int)i;
    }
    std::stable_sort(order.begin(), order.end(), [this](int a, int b) { return colors[a].dmxValue < colors[b].dmxValue; });
    return order;
}

int DmxColorAbilityWheel::SlotIndexForValue(int value) const
{
    // A colour at DMX 0 means each colour runs up from its value; one at 255
    // means each runs down to its value; otherwise the closest colour wins.
    if (colors.empty()) {
        return -1;
    }
    const bool fromZero = std::any_of(colors.begin(), colors.end(), [](const auto& c) { return c.dmxValue == 0; });
    const bool to255 = std::any_of(colors.begin(), colors.end(), [](const auto& c) { return c.dmxValue == 255; });
    int found = -1;
    if (fromZero) {
        int best = -1;
        for (size_t i = 0; i < colors.size(); ++i) {
            if (colors[i].dmxValue <= value && colors[i].dmxValue > best) {
                found = (int)i;
                best = colors[i].dmxValue;
            }
        }
    } else if (to255) {
        int best = 256;
        for (size_t i = 0; i < colors.size(); ++i) {
            if (colors[i].dmxValue >= value && colors[i].dmxValue < best) {
                found = (int)i;
                best = colors[i].dmxValue;
            }
        }
    } else {
        auto order = WheelOrder();
        for (size_t k = 0; k < order.size(); ++k) {
            int v = colors[order[k]].dmxValue;
            if (k == 0 && value <= v) {
                found = order[k];
                break;
            }
            if (k == order.size() - 1) {
                found = order[k];
                break;
            }
            int next = colors[order[k + 1]].dmxValue;
            if (value >= v && value <= next) {
                found = value <= v + (next - v) / 2 ? order[k] : order[k + 1];
                break;
            }
        }
    }
    return found;
}

float DmxColorAbilityWheel::PositionForValue(int value) const
{
    auto order = WheelOrder();
    if (order.empty()) {
        return 0.0f;
    }
    if (split) {
        // the wheel is centred on a colour at that colour's value and moves
        // evenly between neighbouring colours
        if (value <= colors[order.front()].dmxValue) {
            return 0.0f;
        }
        for (size_t k = 0; k + 1 < order.size(); ++k) {
            int v = colors[order[k]].dmxValue;
            int next = colors[order[k + 1]].dmxValue;
            if (value < next) {
                return next > v ? (float)k + (float)(value - v) / (float)(next - v) : (float)k + 1.0f;
            }
        }
        return (float)(order.size() - 1);
    }
    int idx = SlotIndexForValue(value);
    auto it = std::find(order.begin(), order.end(), idx);
    return it == order.end() ? 0.0f : (float)(it - order.begin());
}

DmxColorAbilityWheel::Look DmxColorAbilityWheel::LookAt(float position) const
{
    Look look;
    auto order = WheelOrder();
    if (order.empty()) {
        return look;
    }
    const float n = (float)order.size();
    position = std::fmod(position, n);
    if (position < 0.0f) {
        position += n;
    }
    int k = std::min((int)position, (int)order.size() - 1);
    float f = position - (float)k;
    look.color = colors[order[k]].color;
    look.split_color = colors[order[(k + 1) % order.size()]].color;
    // a sliver of a colour too thin to see is left out
    if (f >= 0.999f) {
        look.color = look.split_color;
        f = 0.0f;
    }
    look.split = f < 0.001f ? 0.0f : f;
    return look;
}

float DmxColorAbilityWheel::DimmerLevel(const std::vector<NodeBaseClassPtr>& Nodes) const
{
    if (!CheckChannel(dimmer_channel, Nodes.size())) {
        return 1.0f;
    }
    xlColor proxy;
    Nodes[dimmer_channel - 1]->GetColor(proxy);
    return (float)proxy.asHSV().value;
}

DmxColorAbilityWheel::Look DmxColorAbilityWheel::GetLook(const std::vector<NodeBaseClassPtr>& Nodes, float& position, uint32_t delta_ms) const
{
    if (!CheckChannel(wheel_channel, Nodes.size()) || colors.empty()) {
        return Look();
    }
    int value = DmxChannelByte(Nodes, (int)wheel_channel);
    if (const DmxChannelRange* r = DmxChannelRange::Find(scrolls, value); r != nullptr) {
        float rpm = r->PhysicalAt(value);
        if (delta_ms > 0 && delta_ms <= 200) {
            position += rpm * (float)colors.size() / 60000.0f * (float)delta_ms;
            position = std::fmod(position, (float)colors.size());
            if (position < 0.0f) {
                position += (float)colors.size();
            }
        }
    } else {
        position = PositionForValue(value);
    }
    Look look = LookAt(position);
    float level = DimmerLevel(Nodes);
    for (xlColor* c : { &look.color, &look.split_color }) {
        c->red = (uint8_t)(c->red * level);
        c->green = (uint8_t)(c->green * level);
        c->blue = (uint8_t)(c->blue * level);
    }
    return look;
}

int DmxColorAbilityWheel::ScrollValue(float rpm) const
{
    if (wheel_channel == 0 || rpm == 0.0f) {
        return -1;
    }
    return DmxRotationValue(scrolls, rpm);
}

xlColorVector DmxColorAbilityWheel::GetColors() const
{
    xlColorVector colorset;
    for (auto const& col : colors) {
        colorset.push_back( col.color );
    }
    return colorset;
}

int DmxColorAbilityWheel::GetDMXWheelIndex(xlColor const& color) const {
    if (auto const found{ std::find_if(colors.begin(), colors.end(),
                                       [&color](auto const& col) {
                                           // return color == col.color;
                                           return (std::abs(hslHue(color) - hslHue(col.color)) < 0.01);
                                       }) };
        found != colors.end()) {
        size_t index = std::distance(colors.begin(), found);
        if (index != colors.size()) {
            return index;
        }
    }
    return -1;
}


void DmxColorAbilityWheel::GetPWMOutputs(std::map<uint32_t, PWMOutput> &map) const {
    if (wheel_channel > 0) {
        map[wheel_channel] = PWMOutput(wheel_channel, PWMOutput::Type::LED, 1, "Wheel");
    }
    if (dimmer_channel > 0) {
        map[dimmer_channel] = PWMOutput(dimmer_channel, PWMOutput::Type::LED, 1, "Dimmer");
    }
}
