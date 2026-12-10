/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxGoboAbility.h"

#include <algorithm>
#include <cmath>

#include <spdlog/fmt/fmt.h>

#include "DmxGoboImages.h"
#include "../Model.h"
#include "../../utils/xlImage.h"
#include "../../utils/string_utils.h"

bool DmxGoboAbility::HasAny() const
{
    for (const auto& w : wheels) {
        if (w.IsSet()) {
            return true;
        }
    }
    return false;
}

DmxGoboWheelState DmxGoboAbility::StateForValues(const DmxGoboWheel& wheel, int slot_value, int rotation_value)
{
    DmxGoboWheelState st;
    for (size_t i = 0; i < wheel.slots.size(); ++i) {
        if (slot_value >= wheel.slots[i].dmx_min && slot_value <= wheel.slots[i].dmx_max) {
            st.slot = (int)i;
            break;
        }
    }
    if (st.slot < 0) {
        if (const DmxChannelRange* r = DmxChannelRange::Find(wheel.shakes, slot_value); r != nullptr && r->index >= 0 && r->index < (int)wheel.slots.size()) {
            st.slot = r->index;
            st.shake_hz = std::max(0.0f, r->PhysicalAt(slot_value));
        }
    }
    if (wheel.rotation_channel > 0) {
        if (const DmxChannelRange* r = DmxChannelRange::Find(wheel.rotations, rotation_value); r != nullptr) {
            switch ((DmxGoboWheel::RotationType)r->type) {
            case DmxGoboWheel::RotationType::Index:
                st.index_deg = r->PhysicalAt(rotation_value);
                break;
            case DmxGoboWheel::RotationType::Spin:
                st.spin_rpm = r->PhysicalAt(rotation_value);
                st.spinning = st.spin_rpm != 0.0f;
                break;
            case DmxGoboWheel::RotationType::Stop:
                break;
            }
        }
    }
    return st;
}

DmxGoboWheelState DmxGoboAbility::GetWheelState(const std::vector<NodeBaseClassPtr>& nodes, int w) const
{
    const auto& wheel = wheels[w];
    if (!wheel.IsSet()) {
        return {};
    }
    return StateForValues(wheel, DmxChannelByte(nodes, wheel.channel), DmxChannelByte(nodes, wheel.rotation_channel));
}

float DmxGoboAbility::AdvanceAngle(float& angle, const DmxGoboWheelState& state, uint32_t delta_ms, uint32_t ms)
{
    if (state.spinning) {
        // a long gap (seek, first draw) doesn't jump the gobo around
        if (delta_ms > 0 && delta_ms <= 200) {
            angle += state.spin_rpm * 360.0f / 60000.0f * (float)delta_ms;
            angle = std::fmod(angle, 360.0f);
        }
    } else {
        angle = state.index_deg;
    }
    float shown = angle;
    if (state.shake_hz > 0.0f) {
        float phase = std::fmod((float)ms / 1000.0f * state.shake_hz, 1.0f);
        shown += SHAKE_DEGREES * std::sin(2.0f * 3.14159265358979f * phase);
    }
    return shown;
}

float DmxGoboProjection::Sample(float x, float y) const
{
    if (x * x + y * y > 1.0f) {
        return 0.0f;
    }
    float light = 1.0f;
    for (int w = 0; w < 2; ++w) {
        if (images[w] == nullptr) {
            continue;
        }
        // turn the point back by the gobo's angle to find where it falls on the image
        float a = -angles[w] * 3.14159265358979f / 180.0f;
        float c = std::cos(a);
        float s = std::sin(a);
        float rx = x * c - y * s;
        float ry = x * s + y * c;
        light *= DmxGoboImages::SampleAlpha(*images[w], (rx + 1.0f) * 0.5f, (1.0f - ry) * 0.5f);
        if (light <= 0.0f) {
            break;
        }
    }
    return light;
}

DmxGoboProjection DmxGoboAbility::GetProjection(const std::vector<NodeBaseClassPtr>& nodes, float angles[WHEEL_COUNT], uint32_t delta_ms, uint32_t ms) const
{
    DmxGoboProjection p;
    for (int w = 0; w < WHEEL_COUNT; ++w) {
        const auto& wheel = wheels[w];
        if (!wheel.IsSet()) {
            continue;
        }
        DmxGoboWheelState st = GetWheelState(nodes, w);
        p.angles[w] = AdvanceAngle(angles[w], st, delta_ms, ms);
        if (st.slot >= 0) {
            p.images[w] = DmxGoboImages::Get(wheel.slots[st.slot].image);
        }
    }
    return p;
}

int DmxGoboAbility::FindSlot(int w, const std::string& name) const
{
    const auto& slots = wheels[w].slots;
    if (name.empty()) {
        return -1;
    }
    std::string lc = Lower(name);
    for (size_t i = 0; i < slots.size(); ++i) {
        if (Lower(slots[i].name) == lc) {
            return (int)i;
        }
    }
    char* end = nullptr;
    long n = std::strtol(name.c_str(), &end, 10);
    if (end != name.c_str() && *end == '\0' && n >= 1 && n <= (long)slots.size()) {
        return (int)n - 1;
    }
    return -1;
}

int DmxGoboAbility::SlotValue(int w, int slot, float shake_hz) const
{
    const auto& wheel = wheels[w];
    if (slot < 0 || slot >= (int)wheel.slots.size()) {
        return -1;
    }
    if (shake_hz > 0.0f) {
        for (const auto& r : wheel.shakes) {
            if (r.index == slot) {
                return r.DmxFor(shake_hz);
            }
        }
    }
    const auto& s = wheel.slots[slot];
    // the middle of the slot's range is safest against rounding at either end
    return (s.dmx_min + s.dmx_max) / 2;
}

int DmxGoboAbility::RotationValue(int w, float rpm) const
{
    const auto& wheel = wheels[w];
    if (wheel.rotation_channel <= 0) {
        return -1;
    }
    if (rpm == 0.0f) {
        if (const auto* r = DmxChannelRange::FindType(wheel.rotations, (int)DmxGoboWheel::RotationType::Index); r != nullptr) {
            return r->DmxFor(0.0f);
        }
        if (const auto* r = DmxChannelRange::FindType(wheel.rotations, (int)DmxGoboWheel::RotationType::Stop); r != nullptr) {
            return r->dmx_min;
        }
    }
    // the spin range that holds the rpm, else the closest one turning the same way
    const DmxChannelRange* best = nullptr;
    float best_miss = 0.0f;
    for (const auto& r : wheel.rotations) {
        if (r.type != (int)DmxGoboWheel::RotationType::Spin) {
            continue;
        }
        float lo = std::min(r.phys_from, r.phys_to);
        float hi = std::max(r.phys_from, r.phys_to);
        if (rpm >= lo && rpm <= hi) {
            return r.DmxFor(rpm);
        }
        bool same_way = (rpm > 0.0f && hi > 0.0f) || (rpm < 0.0f && lo < 0.0f) || rpm == 0.0f;
        if (!same_way) {
            continue;
        }
        float miss = rpm < lo ? lo - rpm : rpm - hi;
        if (best == nullptr || miss < best_miss) {
            best = &r;
            best_miss = miss;
        }
    }
    return best != nullptr ? best->DmxFor(rpm) : -1;
}

void DmxGoboAbility::SetNodeNames(std::vector<std::string>& names) const
{
    auto set = [&](int ch, const std::string& n) {
        if (ch > 0 && ch <= (int)names.size()) {
            names[ch - 1] = n;
        }
    };
    for (int w = 0; w < WHEEL_COUNT; ++w) {
        const auto& wheel = wheels[w];
        if (!wheel.IsSet()) {
            continue;
        }
        std::string base = "Gobo " + std::to_string(w + 1);
        set(wheel.channel, base);
        set(wheel.rotation_channel, base + " Rotation");
        set(wheel.rotation_fine, base + " Rotation Fine");
    }
}

std::list<std::string> DmxGoboAbility::CheckModelSettings(const Model* m, int node_count) const
{
    std::list<std::string> res;
    for (int w = 0; w < WHEEL_COUNT; ++w) {
        const auto& wheel = wheels[w];
        if (!wheel.IsSet()) {
            continue;
        }
        for (int ch : { wheel.channel, wheel.rotation_channel, wheel.rotation_fine }) {
            if (ch > node_count) {
                res.push_back(fmt::format("    ERR: Model {} gobo wheel {} uses channel {} but the model only has {} channels.",
                                          m->GetName(), w + 1, ch, node_count));
            }
        }
        if (wheel.slots.empty()) {
            res.push_back(fmt::format("    WARN: Model {} gobo wheel {} has a channel but no slots, so the effect can't select a gobo.",
                                      m->GetName(), w + 1));
        }
        for (size_t i = 0; i < wheel.slots.size(); ++i) {
            const auto& s = wheel.slots[i];
            if (s.dmx_max < s.dmx_min) {
                res.push_back(fmt::format("    WARN: Model {} gobo wheel {} slot '{}' has DMX Max {} below DMX Min {}.",
                                          m->GetName(), w + 1, s.name, s.dmx_max, s.dmx_min));
            }
            for (size_t j = i + 1; j < wheel.slots.size(); ++j) {
                const auto& o = wheel.slots[j];
                if (s.dmx_min <= o.dmx_max && o.dmx_min <= s.dmx_max) {
                    res.push_back(fmt::format("    WARN: Model {} gobo wheel {} slots '{}' and '{}' overlap, so the preview shows the first.",
                                              m->GetName(), w + 1, s.name, o.name));
                }
            }
        }
        for (const auto& r : wheel.shakes) {
            if (r.index < 0 || r.index >= (int)wheel.slots.size()) {
                res.push_back(fmt::format("    WARN: Model {} gobo wheel {} has a shake range {}-{} for slot {} which doesn't exist.",
                                          m->GetName(), w + 1, r.dmx_min, r.dmx_max, r.index + 1));
            }
        }
        if (!wheel.rotations.empty() && wheel.rotation_channel <= 0) {
            res.push_back(fmt::format("    WARN: Model {} gobo wheel {} has rotation ranges but no rotation channel.",
                                      m->GetName(), w + 1));
        }
    }
    return res;
}

bool DmxGoboAbility::IsValidModelSettings(int node_count) const
{
    for (const auto& wheel : wheels) {
        if (wheel.channel > node_count || wheel.rotation_channel > node_count || wheel.rotation_fine > node_count) {
            return false;
        }
    }
    return true;
}

const char* DmxGoboAbility::RotationTypeName(DmxGoboWheel::RotationType t)
{
    switch (t) {
    case DmxGoboWheel::RotationType::Index:
        return "Index";
    case DmxGoboWheel::RotationType::Spin:
        return "Spin";
    case DmxGoboWheel::RotationType::Stop:
        return "Stop";
    }
    return "Stop";
}

int DmxGoboAbility::RotationTypeFromName(const std::string& name)
{
    for (int t = 0; t < DmxGoboWheel::ROTATION_TYPE_COUNT; ++t) {
        if (name == RotationTypeName((DmxGoboWheel::RotationType)t)) {
            return t;
        }
    }
    return -1;
}

std::string DmxGoboAbility::AttrPrefix(int w)
{
    return "DmxGobo" + std::to_string(w + 1);
}
