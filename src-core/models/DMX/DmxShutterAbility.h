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

#include "../Model.h"
#include "DmxChannelRange.h"

// The shutter channel. With no ranges it is a single threshold: open at or
// above it, or - for a negative threshold - open at or below its magnitude.
// With ranges, each slice of the channel is closed, open, or a strobe/pulse
// whose rate in Hz runs from phys_from to phys_to across the slice.
class DmxShutterAbility
{
    public:
        enum class RangeType { Closed = 0, Open, Strobe, Pulse, RampUp, RampDown, Random };
        static constexpr int RANGE_TYPE_COUNT = 7;
        static constexpr int MAX_RANGES = 16;

        DmxShutterAbility();
        virtual ~DmxShutterAbility();

        // Open/closed ignoring time: a strobe counts as open.
        bool IsShutterOpen(const std::vector<NodeBaseClassPtr> &Nodes) const;
        // How much light gets out at preview time `ms`, 0..1. `frame_ms` is the
        // preview's frame interval, so strobes faster than it can show still flash.
        [[nodiscard]] float GetOpenness(const std::vector<NodeBaseClassPtr>& Nodes, uint32_t ms, uint32_t frame_ms) const;
        [[nodiscard]] float GetOpennessForValue(int dmx, uint32_t ms, uint32_t frame_ms) const;
        [[nodiscard]] static float RangeOpenness(RangeType type, float hz, uint32_t ms, uint32_t frame_ms);

        // DMX value that strobes at `hz`, or -1 when the model has no strobe range.
        [[nodiscard]] int GetStrobeValue(float hz) const;
        // DMX value that holds the shutter open: the On Value, else the start of an Open range.
        [[nodiscard]] int GetOpenValue() const;

        int GetShutterChannel() const { return shutter_channel; }
        int GetShutterThreshold() const { return shutter_threshold; }
        int GetShutterOnValue() const { return shutter_on_value; }

        void SetShutterChannel(int chan) { shutter_channel = chan; }
        void SetShutterThreshold(int thres) { shutter_threshold = thres; }
        void SetShutterOnValue(int val) { shutter_on_value = val; }

        [[nodiscard]] const std::vector<DmxChannelRange>& GetRanges() const { return ranges; }
        [[nodiscard]] std::vector<DmxChannelRange>& GetRanges() { return ranges; }
        void SetRanges(const std::vector<DmxChannelRange>& r) { ranges = r; }
        [[nodiscard]] bool HasStrobe() const;

        [[nodiscard]] static const char* RangeTypeName(RangeType t);
        // -1 when the name is not a range type
        [[nodiscard]] static int RangeTypeFromName(const std::string& name);
        // Strobe-like ranges carry a rate in Hz
        [[nodiscard]] static bool RangeTypeHasRate(RangeType t);

    protected:

    int shutter_channel {0};
    int shutter_threshold {1};
    int shutter_on_value {0};
    std::vector<DmxChannelRange> ranges;

    private:
};
