/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxPrismAbility.h"

#include <algorithm>
#include <cstdlib>

#include <spdlog/fmt/fmt.h>

#include "../Model.h"
#include "../../utils/string_utils.h"

int DmxPrismAbility::SlotForValue(int value) const
{
    for (size_t i = 0; i < prism.slots.size(); ++i) {
        if (value >= prism.slots[i].dmx_min && value <= prism.slots[i].dmx_max) {
            return (int)i;
        }
    }
    return -1;
}

DmxPrismState DmxPrismAbility::GetState(const std::vector<NodeBaseClassPtr>& nodes, float& angle, uint32_t delta_ms) const
{
    DmxPrismState st;
    if (!prism.IsSet()) {
        return st;
    }
    int slot = SlotForValue(DmxChannelByte(nodes, prism.channel));
    if (slot >= 0) {
        st.facets = std::clamp(prism.slots[slot].facets, 0, MAX_FACETS);
        st.linear = prism.slots[slot].linear;
    }
    if (prism.rotation_channel > 0) {
        int fine = prism.rotation_fine > 0 ? DmxChannelByte(nodes, prism.rotation_fine) : -1;
        DmxAdvanceRotation(angle, DmxRotationStateFor(prism.rotations, DmxChannelByte(nodes, prism.rotation_channel), fine), delta_ms);
    } else {
        angle = 0.0f;
    }
    st.angle = angle;
    return st;
}

int DmxPrismAbility::FindSlot(const std::string& name) const
{
    if (name.empty()) {
        return -1;
    }
    std::string lc = Lower(name);
    for (size_t i = 0; i < prism.slots.size(); ++i) {
        if (Lower(prism.slots[i].name) == lc) {
            return (int)i;
        }
    }
    if (lc == "off" || lc == "open" || lc == "none") {
        for (size_t i = 0; i < prism.slots.size(); ++i) {
            if (prism.slots[i].facets < 2) {
                return (int)i;
            }
        }
        return -1;
    }
    char* end = nullptr;
    long n = std::strtol(name.c_str(), &end, 10);
    if (end != name.c_str() && *end == '\0' && n >= 1 && n <= (long)prism.slots.size()) {
        return (int)n - 1;
    }
    return -1;
}

int DmxPrismAbility::SlotValue(int slot) const
{
    if (slot < 0 || slot >= (int)prism.slots.size()) {
        return -1;
    }
    const auto& s = prism.slots[slot];
    return (s.dmx_min + s.dmx_max) / 2;
}

int DmxPrismAbility::RotationValue(float rpm) const
{
    if (prism.rotation_channel <= 0) {
        return -1;
    }
    return DmxRotationValue(prism.rotations, rpm);
}

int DmxPrismAbility::RotationValue16(float rpm) const
{
    if (prism.rotation_channel <= 0) {
        return -1;
    }
    return DmxRotationValue16(prism.rotations, rpm);
}

void DmxPrismAbility::SetNodeNames(std::vector<std::string>& names) const
{
    if (!prism.IsSet()) {
        return;
    }
    auto set = [&](int ch, const std::string& n) {
        if (ch > 0 && ch <= (int)names.size()) {
            names[ch - 1] = n;
        }
    };
    set(prism.channel, "Prism");
    set(prism.rotation_channel, "Prism Rotation");
    set(prism.rotation_fine, "Prism Rotation Fine");
}

std::list<std::string> DmxPrismAbility::CheckModelSettings(const Model* m, int node_count) const
{
    std::list<std::string> res;
    if (!prism.IsSet()) {
        return res;
    }
    for (int ch : { prism.channel, prism.rotation_channel, prism.rotation_fine }) {
        if (ch > node_count) {
            res.push_back(fmt::format("    ERR: Model {} prism uses channel {} but the model only has {} channels.", m->GetName(), ch, node_count));
        }
    }
    if (prism.slots.empty()) {
        res.push_back(fmt::format("    WARN: Model {} prism has a channel but no slots, so the effect can't select it.", m->GetName()));
    }
    for (size_t i = 0; i < prism.slots.size(); ++i) {
        const auto& s = prism.slots[i];
        if (s.dmx_max < s.dmx_min) {
            res.push_back(fmt::format("    WARN: Model {} prism slot '{}' has DMX Max {} below DMX Min {}.", m->GetName(), s.name, s.dmx_max, s.dmx_min));
        }
        if (s.facets == 1 || s.facets > MAX_FACETS) {
            res.push_back(fmt::format("    WARN: Model {} prism slot '{}' has {} facets; use 0 for no prism or 2 to {}.", m->GetName(), s.name, s.facets, MAX_FACETS));
        }
        for (size_t j = i + 1; j < prism.slots.size(); ++j) {
            const auto& o = prism.slots[j];
            if (s.dmx_min <= o.dmx_max && o.dmx_min <= s.dmx_max) {
                res.push_back(fmt::format("    WARN: Model {} prism slots '{}' and '{}' overlap, so the preview shows the first.", m->GetName(), s.name, o.name));
            }
        }
    }
    if (!prism.rotations.empty() && prism.rotation_channel <= 0) {
        res.push_back(fmt::format("    WARN: Model {} prism has rotation ranges but no rotation channel.", m->GetName()));
    }
    return res;
}

bool DmxPrismAbility::IsValidModelSettings(int node_count) const
{
    return prism.channel <= node_count && prism.rotation_channel <= node_count && prism.rotation_fine <= node_count;
}
