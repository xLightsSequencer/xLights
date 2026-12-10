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
