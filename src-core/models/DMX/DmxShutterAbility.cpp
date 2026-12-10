/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxShutterAbility.h"
#include "Color.h"

#include <algorithm>
#include <cmath>

DmxShutterAbility::DmxShutterAbility()
{
}

DmxShutterAbility::~DmxShutterAbility()
{
}

const char* DmxShutterAbility::RangeTypeName(RangeType t)
{
    switch (t) {
    case RangeType::Closed:
        return "Closed";
    case RangeType::Open:
        return "Open";
    case RangeType::Strobe:
        return "Strobe";
    case RangeType::Pulse:
        return "Pulse";
    case RangeType::RampUp:
        return "Ramp Up";
    case RangeType::RampDown:
        return "Ramp Down";
    case RangeType::Random:
        return "Random";
    }
    return "Open";
}

int DmxShutterAbility::RangeTypeFromName(const std::string& name)
{
    for (int i = 0; i < RANGE_TYPE_COUNT; ++i) {
        if (name == RangeTypeName((RangeType)i)) {
            return i;
        }
    }
    return -1;
}

bool DmxShutterAbility::RangeTypeHasRate(RangeType t)
{
    return t != RangeType::Closed && t != RangeType::Open;
}

bool DmxShutterAbility::HasStrobe() const
{
    return DmxChannelRange::FindType(ranges, (int)RangeType::Strobe) != nullptr;
}

static int ShutterValue(const std::vector<NodeBaseClassPtr>& Nodes, int channel)
{
    xlColor proxy;
    Nodes[channel - 1]->GetColor(proxy);
    return proxy.red;
}

bool DmxShutterAbility::IsShutterOpen(const std::vector<NodeBaseClassPtr> &Nodes) const {
    if (shutter_channel <= 0 || shutter_channel > (int)Nodes.size()) {
        return true;
    }
    int value = ShutterValue(Nodes, shutter_channel);
    if (!ranges.empty()) {
        const DmxChannelRange* r = DmxChannelRange::Find(ranges, value);
        return r == nullptr || (RangeType)r->type != RangeType::Closed;
    }
    return GetOpennessForValue(value, 0, 0) > 0.0f;
}

float DmxShutterAbility::GetOpenness(const std::vector<NodeBaseClassPtr>& Nodes, uint32_t ms, uint32_t frame_ms) const
{
    if (shutter_channel <= 0 || shutter_channel > (int)Nodes.size()) {
        return 1.0f;
    }
    return GetOpennessForValue(ShutterValue(Nodes, shutter_channel), ms, frame_ms);
}

float DmxShutterAbility::GetOpennessForValue(int dmx, uint32_t ms, uint32_t frame_ms) const
{
    if (ranges.empty()) {
        if (shutter_threshold >= 0) {
            return dmx >= shutter_threshold ? 1.0f : 0.0f;
        }
        return dmx <= -shutter_threshold ? 1.0f : 0.0f;
    }
    const DmxChannelRange* r = DmxChannelRange::Find(ranges, dmx);
    if (r == nullptr) {
        return 1.0f;
    }
    return RangeOpenness((RangeType)r->type, r->PhysicalAt(dmx), ms, frame_ms);
}

// Integer hash so a random strobe flashes the same way every time the preview
// passes the same moment.
static uint32_t HashPeriod(uint32_t v)
{
    v ^= v >> 16;
    v *= 0x7feb352dU;
    v ^= v >> 15;
    v *= 0x846ca68bU;
    v ^= v >> 16;
    return v;
}

float DmxShutterAbility::RangeOpenness(RangeType type, float hz, uint32_t ms, uint32_t frame_ms)
{
    if (type == RangeType::Closed) {
        return 0.0f;
    }
    if (type == RangeType::Open || hz <= 0.0f) {
        return 1.0f;
    }
    if (frame_ms == 0) {
        frame_ms = 50;
    }
    const float period = 1000.0f / hz;
    if (period < 2.0f * frame_ms) {
        // Faster than the preview can show: flash on alternate frames rather
        // than alias down to a steady or slow beam.
        uint32_t frame = ms / frame_ms;
        if (type == RangeType::Random) {
            return (HashPeriod(frame) & 1) ? 1.0f : 0.0f;
        }
        return (frame & 1) == 0 ? 1.0f : 0.0f;
    }
    const uint32_t index = (uint32_t)std::floor(ms / period);
    const float into = (float)ms - index * period;
    const float phase = std::clamp(into / period, 0.0f, 1.0f);
    switch (type) {
    case RangeType::Strobe: {
        // a short flash, but never shorter than a frame so every flash is seen
        return into < std::max(0.3f * period, (float)frame_ms) ? 1.0f : 0.0f;
    }
    case RangeType::Random:
        if ((HashPeriod(index) & 3) == 0) {
            return 0.0f;
        }
        return into < std::max(0.3f * period, (float)frame_ms) ? 1.0f : 0.0f;
    case RangeType::Pulse:
        return 1.0f - std::abs(2.0f * phase - 1.0f);
    case RangeType::RampUp:
        return phase;
    case RangeType::RampDown:
        return 1.0f - phase;
    default:
        return 1.0f;
    }
}

int DmxShutterAbility::GetStrobeValue(float hz) const
{
    const DmxChannelRange* r = DmxChannelRange::FindTypeFor(ranges, (int)RangeType::Strobe, hz);
    if (r == nullptr) {
        return -1;
    }
    return r->DmxFor(hz);
}

int DmxShutterAbility::GetOpenValue() const
{
    if (shutter_on_value != 0 || ranges.empty()) {
        return shutter_on_value;
    }
    const DmxChannelRange* r = DmxChannelRange::FindType(ranges, (int)RangeType::Open);
    return r != nullptr ? r->dmx_min : shutter_on_value;
}
