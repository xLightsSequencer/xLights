/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxChannelRange.h"

#include <algorithm>
#include <cmath>

#include "../../utils/Color.h"

float DmxChannelRange::PhysicalAt(int dmx) const
{
    if (dmx_max <= dmx_min) {
        return phys_from;
    }
    float f = std::clamp((float)(dmx - dmx_min) / (float)(dmx_max - dmx_min), 0.0f, 1.0f);
    return phys_from + f * (phys_to - phys_from);
}

int DmxChannelRange::DmxFor(float phys) const
{
    if (dmx_max <= dmx_min || phys_to == phys_from) {
        return dmx_min;
    }
    float f = std::clamp((phys - phys_from) / (phys_to - phys_from), 0.0f, 1.0f);
    return std::clamp((int)std::lround(dmx_min + f * (dmx_max - dmx_min)), dmx_min, dmx_max);
}

const DmxChannelRange* DmxChannelRange::Find(const std::vector<DmxChannelRange>& ranges, int dmx)
{
    for (const auto& r : ranges) {
        if (r.Contains(dmx)) {
            return &r;
        }
    }
    return nullptr;
}

const DmxChannelRange* DmxChannelRange::FindType(const std::vector<DmxChannelRange>& ranges, int type)
{
    for (const auto& r : ranges) {
        if (r.type == type) {
            return &r;
        }
    }
    return nullptr;
}

const DmxChannelRange* DmxChannelRange::FindTypeFor(const std::vector<DmxChannelRange>& ranges, int type, float phys)
{
    const DmxChannelRange* best = nullptr;
    float best_miss = 0.0f;
    for (const auto& r : ranges) {
        if (r.type != type) {
            continue;
        }
        const float lo = std::min(r.phys_from, r.phys_to);
        const float hi = std::max(r.phys_from, r.phys_to);
        const float miss = phys < lo ? lo - phys : (phys > hi ? phys - hi : 0.0f);
        if (best == nullptr || miss < best_miss) {
            best = &r;
            best_miss = miss;
        }
    }
    return best;
}

namespace {
// A range's 16 bit span: from dmx_min.0 to dmx_max.255.
int Span16(const DmxChannelRange& r)
{
    return std::max(1, (r.dmx_max + 1 - r.dmx_min) * 256 - 1);
}
}

DmxRotationState DmxRotationStateFor(const std::vector<DmxChannelRange>& rotations, int value, int fine)
{
    DmxRotationState st;
    if (const DmxChannelRange* r = DmxChannelRange::Find(rotations, value); r != nullptr) {
        float phys = r->PhysicalAt(value);
        if (fine >= 0) {
            float f = std::clamp((float)(value * 256 + fine - r->dmx_min * 256) / (float)Span16(*r), 0.0f, 1.0f);
            phys = r->phys_from + f * (r->phys_to - r->phys_from);
        }
        switch ((DmxRotationType)r->type) {
        case DmxRotationType::Index:
            st.index_deg = phys;
            break;
        case DmxRotationType::Spin:
            st.spin_rpm = phys;
            st.spinning = st.spin_rpm != 0.0f;
            break;
        case DmxRotationType::Stop:
            break;
        }
    }
    return st;
}

void DmxAdvanceRotation(float& angle, const DmxRotationState& state, uint32_t delta_ms)
{
    if (state.spinning) {
        if (delta_ms > 0 && delta_ms <= 200) {
            angle += state.spin_rpm * 360.0f / 60000.0f * (float)delta_ms;
            angle = std::fmod(angle, 360.0f);
        }
    } else {
        angle = state.index_deg;
    }
}

namespace {
// The range DmxRotationValue uses for `rpm`, and the physical value to aim for in it.
const DmxChannelRange* RotationRangeFor(const std::vector<DmxChannelRange>& rotations, float rpm, float& phys)
{
    phys = rpm;
    if (rpm == 0.0f) {
        if (const auto* r = DmxChannelRange::FindType(rotations, (int)DmxRotationType::Index); r != nullptr) {
            phys = 0.0f;
            return r;
        }
        if (const auto* r = DmxChannelRange::FindType(rotations, (int)DmxRotationType::Stop); r != nullptr) {
            return r;
        }
    }
    const DmxChannelRange* best = nullptr;
    float best_miss = 0.0f;
    for (const auto& r : rotations) {
        if (r.type != (int)DmxRotationType::Spin) {
            continue;
        }
        float lo = std::min(r.phys_from, r.phys_to);
        float hi = std::max(r.phys_from, r.phys_to);
        if (rpm >= lo && rpm <= hi) {
            return &r;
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
    return best;
}
}

int DmxRotationValue(const std::vector<DmxChannelRange>& rotations, float rpm)
{
    float phys = 0.0f;
    const DmxChannelRange* r = RotationRangeFor(rotations, rpm, phys);
    if (r == nullptr) {
        return -1;
    }
    return r->type == (int)DmxRotationType::Stop ? r->dmx_min : r->DmxFor(phys);
}

int DmxRotationValue16(const std::vector<DmxChannelRange>& rotations, float rpm)
{
    float phys = 0.0f;
    const DmxChannelRange* r = RotationRangeFor(rotations, rpm, phys);
    if (r == nullptr) {
        return -1;
    }
    if (r->type == (int)DmxRotationType::Stop || r->phys_to == r->phys_from) {
        return r->dmx_min * 256;
    }
    float f = std::clamp((phys - r->phys_from) / (r->phys_to - r->phys_from), 0.0f, 1.0f);
    return r->dmx_min * 256 + (int)std::lround(f * (float)Span16(*r));
}

const char* DmxRotationTypeName(DmxRotationType t)
{
    switch (t) {
    case DmxRotationType::Index:
        return "Index";
    case DmxRotationType::Spin:
        return "Spin";
    case DmxRotationType::Stop:
        return "Stop";
    }
    return "Stop";
}

int DmxRotationTypeFromName(const std::string& name)
{
    for (int t = 0; t < DMX_ROTATION_TYPE_COUNT; ++t) {
        if (name == DmxRotationTypeName((DmxRotationType)t)) {
            return t;
        }
    }
    return -1;
}

int DmxChannelByte(const std::vector<NodeBaseClassPtr>& nodes, int channel)
{
    if (channel <= 0 || channel > (int)nodes.size()) {
        return 0;
    }
    xlColor c;
    nodes[channel - 1]->GetColor(c);
    return c.red;
}

float DmxLinearChannel::FractionAt(const std::vector<NodeBaseClassPtr>& nodes) const
{
    if (!IsSet()) {
        return 0.0f;
    }
    float lo;
    float hi;
    float v;
    if (Is16Bit()) {
        lo = (float)(dmx_min << 8);
        hi = (float)((dmx_max << 8) | 0xFF);
        v = (float)((DmxChannelByte(nodes, coarse) << 8) | DmxChannelByte(nodes, fine));
    } else {
        lo = (float)dmx_min;
        hi = (float)dmx_max;
        v = (float)DmxChannelByte(nodes, coarse);
    }
    if (hi <= lo) {
        return 0.0f;
    }
    return std::clamp((v - lo) / (hi - lo), 0.0f, 1.0f);
}

float DmxLinearChannel::PhysicalAt(const std::vector<NodeBaseClassPtr>& nodes) const
{
    return phys_from + FractionAt(nodes) * (phys_to - phys_from);
}

float DmxLinearChannel::FractionFor(float phys) const
{
    if (phys_to == phys_from) {
        return 0.0f;
    }
    return std::clamp((phys - phys_from) / (phys_to - phys_from), 0.0f, 1.0f);
}

int DmxLinearChannel::ValueForFraction(float fraction) const
{
    fraction = std::clamp(fraction, 0.0f, 1.0f);
    if (Is16Bit()) {
        int lo = dmx_min << 8;
        int hi = (dmx_max << 8) | 0xFF;
        return std::clamp((int)std::lround(lo + fraction * (hi - lo)), 0, 0xFFFF);
    }
    return std::clamp((int)std::lround(dmx_min + fraction * (dmx_max - dmx_min)), 0, 255);
}
