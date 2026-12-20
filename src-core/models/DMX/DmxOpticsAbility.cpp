/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxOpticsAbility.h"

#include <algorithm>
#include <cmath>

#include <spdlog/fmt/fmt.h>

#include "../Model.h"

DmxOpticsAbility::DmxOpticsAbility()
{
    for (int i = 0; i < FEATURE_COUNT; ++i) {
        DefaultSpan((Feature)i, channels[i].phys_from, channels[i].phys_to);
    }
}

const char* DmxOpticsAbility::FeatureName(Feature f)
{
    switch (f) {
    case Feature::Zoom:
        return "Zoom";
    case Feature::Iris:
        return "Iris";
    case Feature::Focus:
        return "Focus";
    case Feature::Frost:
        return "Frost";
    }
    return "";
}

void DmxOpticsAbility::DefaultSpan(Feature f, float& from, float& to)
{
    switch (f) {
    case Feature::Zoom:
        from = 10.0f;
        to = 40.0f;
        break;
    case Feature::Iris:
        from = 100.0f;
        to = 10.0f;
        break;
    case Feature::Focus:
    case Feature::Frost:
        from = 0.0f;
        to = 100.0f;
        break;
    }
}

bool DmxOpticsAbility::HasAny() const
{
    for (const auto& c : channels) {
        if (c.IsSet()) {
            return true;
        }
    }
    return false;
}

DmxOpticsAbility::BeamShape DmxOpticsAbility::GetBeamShape(const std::vector<NodeBaseClassPtr>& nodes, float default_angle) const
{
    BeamShape shape;
    const auto& zoom = Get(Feature::Zoom);
    const auto& iris = Get(Feature::Iris);
    const auto& focus = Get(Feature::Focus);
    const auto& frost = Get(Feature::Frost);

    shape.angle = zoom.IsSet() ? zoom.PhysicalAt(nodes) : default_angle;
    if (iris.IsSet()) {
        // the iris cuts the aperture, and with it the beam angle
        shape.angle *= std::clamp(iris.PhysicalAt(nodes) / 100.0f, 0.05f, 1.0f);
    }
    if (focus.IsSet()) {
        // fully soft half the focus travel away from the sharp point
        float pos = focus.FractionAt(nodes) * 100.0f;
        shape.softness = std::min(1.0f, std::abs(pos - focus_sharp) / 50.0f);
    }
    if (frost.IsSet()) {
        float f = std::clamp(frost.PhysicalAt(nodes) / 100.0f, 0.0f, 1.0f);
        shape.softness = std::max(shape.softness, f);
        shape.angle *= 1.0f + 0.6f * f;
    }
    shape.angle = std::clamp(shape.angle, 0.1f, 170.0f);
    return shape;
}

int DmxOpticsAbility::ValueForPercent(Feature f, float pct) const
{
    const auto& ch = Get(f);
    pct = std::clamp(pct, 0.0f, 100.0f);
    float fraction = pct / 100.0f;
    switch (f) {
    case Feature::Zoom: {
        // percent of the way from the narrowest to the widest angle
        float lo = std::min(ch.phys_from, ch.phys_to);
        float hi = std::max(ch.phys_from, ch.phys_to);
        fraction = ch.FractionFor(lo + fraction * (hi - lo));
        break;
    }
    case Feature::Iris:
    case Feature::Frost:
        fraction = ch.FractionFor(pct);
        break;
    case Feature::Focus:
        break;
    }
    return ch.ValueForFraction(fraction);
}

void DmxOpticsAbility::SetNodeNames(std::vector<std::string>& names) const
{
    for (int i = 0; i < FEATURE_COUNT; ++i) {
        const auto& c = channels[i];
        std::string name = FeatureName((Feature)i);
        if (c.coarse > 0 && c.coarse <= (int)names.size()) {
            names[c.coarse - 1] = name;
        }
        if (c.fine > 0 && c.fine <= (int)names.size()) {
            names[c.fine - 1] = name + " Fine";
        }
    }
}

std::list<std::string> DmxOpticsAbility::CheckModelSettings(const Model* m, int node_count) const
{
    std::list<std::string> res;
    for (int i = 0; i < FEATURE_COUNT; ++i) {
        const auto& c = channels[i];
        if (c.HighestChannel() > node_count) {
            res.push_back(fmt::format("    ERR: Model {} {} is assigned to channel {} but the model only has {} channels.",
                                      m->GetName(), FeatureName((Feature)i), c.HighestChannel(), node_count));
        }
        if (c.IsSet() && c.dmx_max <= c.dmx_min) {
            res.push_back(fmt::format("    WARN: Model {} {} DMX range {}-{} is empty, so the effect can only set it to {}.",
                                      m->GetName(), FeatureName((Feature)i), c.dmx_min, c.dmx_max, c.dmx_min));
        }
    }
    return res;
}

bool DmxOpticsAbility::IsValidModelSettings(int node_count) const
{
    for (const auto& c : channels) {
        if (c.HighestChannel() > node_count) {
            return false;
        }
    }
    return true;
}
