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

#include <list>
#include <string>
#include <vector>

#include "DmxChannelRange.h"

class Model;

// One position of the prism channel: no prism (facets < 2), or a prism that
// splits the beam into `facets` copies, in a ring or (linear) in a row.
struct DmxPrismSlot {
    std::string name;
    int facets = 0;
    bool linear = false;
    int dmx_min = 0;
    int dmx_max = 255;
};

struct DmxPrism {
    int channel = 0;
    std::vector<DmxPrismSlot> slots;
    int rotation_channel = 0;
    int rotation_fine = 0;
    std::vector<DmxChannelRange> rotations;

    [[nodiscard]] bool IsSet() const { return channel > 0; }
};

// The prism in the beam right now.
struct DmxPrismState {
    int facets = 0; // < 2 = no prism
    bool linear = false;
    float angle = 0.0f; // degrees

    [[nodiscard]] bool Active() const { return facets >= 2; }
};

class DmxPrismAbility
{
public:
    static constexpr int MAX_SLOTS = 16;
    static constexpr int MAX_RANGES = 16;
    static constexpr int MAX_FACETS = 16;

    [[nodiscard]] DmxPrism& Get() { return prism; }
    [[nodiscard]] const DmxPrism& Get() const { return prism; }
    [[nodiscard]] bool IsSet() const { return prism.IsSet(); }

    // Slot holding `value`, or -1.
    [[nodiscard]] int SlotForValue(int value) const;
    // The prism the channels select. `angle` keeps the rotation between frames.
    [[nodiscard]] DmxPrismState GetState(const std::vector<NodeBaseClassPtr>& nodes, float& angle, uint32_t delta_ms) const;

    // Slot by name (case-insensitive) or 1-based number; "Off", "Open" or "None"
    // also find the first slot without a prism. -1 if none.
    [[nodiscard]] int FindSlot(const std::string& name) const;
    // Channel value selecting `slot` (the middle of its range), -1 if no such slot.
    [[nodiscard]] int SlotValue(int slot) const;
    // Rotation channel value for `rpm`, -1 if the prism can't do it.
    [[nodiscard]] int RotationValue(float rpm) const;
    // The same as 16 bits (coarse << 8 | fine), for a prism with a fine rotation channel.
    [[nodiscard]] int RotationValue16(float rpm) const;

    void SetNodeNames(std::vector<std::string>& names) const;
    [[nodiscard]] std::list<std::string> CheckModelSettings(const Model* m, int node_count) const;
    [[nodiscard]] bool IsValidModelSettings(int node_count) const;

private:
    DmxPrism prism;
};
