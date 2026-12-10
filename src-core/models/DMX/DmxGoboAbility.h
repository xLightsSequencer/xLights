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
#include <memory>
#include <string>
#include <vector>

#include "DmxChannelRange.h"

class Model;
class xlImage;

// One slot of a gobo wheel: the DMX values that select it and its image
// (a DmxGoboImages key: "builtin:<Name>" or an image file path).
struct DmxGoboSlot {
    std::string name;
    std::string image;
    int dmx_min = 0;
    int dmx_max = 255;
};

// A gobo wheel. `channel` selects the slot; `shakes` are slices of that
// channel that shake a slot (DmxChannelRange::index = slot, phys = Hz). The
// optional rotation channel indexes the gobo to an angle, spins it (rpm,
// negative = counter-clockwise) or stops it.
struct DmxGoboWheel {
    using RotationType = DmxRotationType;
    static constexpr int ROTATION_TYPE_COUNT = DMX_ROTATION_TYPE_COUNT;

    int channel = 0;
    std::vector<DmxGoboSlot> slots;
    std::vector<DmxChannelRange> shakes;
    int rotation_channel = 0;
    int rotation_fine = 0;
    std::vector<DmxChannelRange> rotations;

    [[nodiscard]] bool IsSet() const { return channel > 0; }
};

// What the channels say a wheel is doing.
struct DmxGoboWheelState {
    int slot = -1;         // -1 = no slot matches: treated as open
    float shake_hz = 0.0f; // 0 = not shaking
    bool spinning = false;
    float spin_rpm = 0.0f;
    float index_deg = 0.0f;
};

// The gobos in the beam right now: each wheel's image (null = open) at its
// angle. Light passes both wheels, so their masks multiply.
struct DmxGoboProjection {
    std::shared_ptr<const xlImage> images[2];
    float angles[2] = { 0.0f, 0.0f };

    [[nodiscard]] bool Any() const { return images[0] != nullptr || images[1] != nullptr; }
    // Light passed at x, y in -1..1 of the beam cross-section (0 outside the disc).
    [[nodiscard]] float Sample(float x, float y) const;
};

// Up to two gobo wheels (most fixtures have a rotating and a fixed wheel).
class DmxGoboAbility
{
public:
    static constexpr int WHEEL_COUNT = 2;
    static constexpr int MAX_SLOTS = 32;
    static constexpr int MAX_RANGES = 16;
    // how far a shaking gobo swings either way
    static constexpr float SHAKE_DEGREES = 12.0f;

    [[nodiscard]] DmxGoboWheel& GetWheel(int w) { return wheels[w]; }
    [[nodiscard]] const DmxGoboWheel& GetWheel(int w) const { return wheels[w]; }
    [[nodiscard]] bool HasAny() const;

    [[nodiscard]] DmxGoboWheelState GetWheelState(const std::vector<NodeBaseClassPtr>& nodes, int w) const;
    // `rotation_fine` < 0 when the wheel has no fine rotation channel.
    [[nodiscard]] static DmxGoboWheelState StateForValues(const DmxGoboWheel& wheel, int slot_value, int rotation_value, int rotation_fine = -1);

    // The wheel's gobo angle after `delta_ms`: spinning wheels advance from
    // `angle`, indexed wheels jump to their index, and a shake swings around
    // that over absolute time `ms`. `angle` keeps the spin between frames.
    [[nodiscard]] static float AdvanceAngle(float& angle, const DmxGoboWheelState& state, uint32_t delta_ms, uint32_t ms);

    // The gobos to draw. `angles` carries each wheel's spin between frames.
    [[nodiscard]] DmxGoboProjection GetProjection(const std::vector<NodeBaseClassPtr>& nodes, float angles[WHEEL_COUNT], uint32_t delta_ms, uint32_t ms) const;

    // Slot by name (case-insensitive) or 1-based number; -1 if none.
    [[nodiscard]] int FindSlot(int w, const std::string& name) const;
    // Channel value that selects `slot`, shaking at `shake_hz` if > 0 and the
    // wheel has a shake range for it. -1 if the slot doesn't exist.
    [[nodiscard]] int SlotValue(int w, int slot, float shake_hz) const;
    // Rotation channel value for `rpm` (0 = stopped / indexed to 0 deg), -1 if
    // the wheel has no range that can do it.
    [[nodiscard]] int RotationValue(int w, float rpm) const;
    // The same as 16 bits (coarse << 8 | fine), for a wheel with a fine rotation channel.
    [[nodiscard]] int RotationValue16(int w, float rpm) const;

    void SetNodeNames(std::vector<std::string>& names) const;
    [[nodiscard]] std::list<std::string> CheckModelSettings(const Model* m, int node_count) const;
    [[nodiscard]] bool IsValidModelSettings(int node_count) const;

    [[nodiscard]] static const char* RotationTypeName(DmxGoboWheel::RotationType t);
    [[nodiscard]] static int RotationTypeFromName(const std::string& name);
    // "DmxGobo1", "DmxGobo2": the attribute prefix of a wheel.
    [[nodiscard]] static std::string AttrPrefix(int w);

private:
    DmxGoboWheel wheels[WHEEL_COUNT];
};
