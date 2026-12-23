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

#include <cstdint>
#include <string>
#include <vector>

#include "../Node.h"

// One slice of a DMX channel (8 bit scale) that does one thing - "strobe from
// 1 Hz to 20 Hz", "closed" - with the physical value at each end of the slice.
// `type` is owned by whoever keeps the list (e.g. a shutter range type).
struct DmxChannelRange {
    int type = 0;
    int dmx_min = 0;
    int dmx_max = 255;
    float phys_from = 0.0f;
    float phys_to = 0.0f;
    // what the slice applies to, when the list's owner needs it (e.g. the
    // gobo slot a shake range shakes)
    int index = 0;

    [[nodiscard]] bool Contains(int dmx) const { return dmx >= dmx_min && dmx <= dmx_max; }
    // Linear between phys_from at dmx_min and phys_to at dmx_max.
    [[nodiscard]] float PhysicalAt(int dmx) const;
    // The DMX value inside the slice whose physical value is closest to `phys`.
    [[nodiscard]] int DmxFor(float phys) const;

    // First range holding `dmx`, or nullptr.
    [[nodiscard]] static const DmxChannelRange* Find(const std::vector<DmxChannelRange>& ranges, int dmx);
    // First range of the given type, or nullptr.
    [[nodiscard]] static const DmxChannelRange* FindType(const std::vector<DmxChannelRange>& ranges, int type);
    // The range of the given type whose physical span holds `phys`, else the
    // one whose span comes closest; nullptr when there is none of that type.
    [[nodiscard]] static const DmxChannelRange* FindTypeFor(const std::vector<DmxChannelRange>& ranges, int type, float phys);
};

// The 8 bit value of a 1-based channel of a DMX model's nodes (0 when out of range).
[[nodiscard]] int DmxChannelByte(const std::vector<NodeBaseClassPtr>& nodes, int channel);

// A rotation channel (gobo, prism) is a list of ranges of these types: Index
// turns to an angle (phys = degrees), Spin turns continuously (phys = rpm,
// negative = counter-clockwise), Stop holds still.
enum class DmxRotationType { Index = 0, Spin, Stop };
constexpr int DMX_ROTATION_TYPE_COUNT = 3;

struct DmxRotationState {
    bool spinning = false;
    float spin_rpm = 0.0f;
    float index_deg = 0.0f;
};

// What a rotation channel holding `value` is doing. With a fine channel
// (`fine` >= 0) the position within the range is read to 16 bits.
[[nodiscard]] DmxRotationState DmxRotationStateFor(const std::vector<DmxChannelRange>& rotations, int value, int fine = -1);
// Advances `angle` (degrees, kept between frames) by `delta_ms` of spin, or sets
// it to the index angle. Long gaps (a seek, the first draw) don't jump it.
void DmxAdvanceRotation(float& angle, const DmxRotationState& state, uint32_t delta_ms);
// Channel value for `rpm` (0 = stopped / indexed to 0 degrees): the spin range
// holding it, else the closest one turning the same way; -1 if none can.
[[nodiscard]] int DmxRotationValue(const std::vector<DmxChannelRange>& rotations, float rpm);
// The same as a 16 bit coarse << 8 | fine value, -1 if none can.
[[nodiscard]] int DmxRotationValue16(const std::vector<DmxChannelRange>& rotations, float rpm);
[[nodiscard]] const char* DmxRotationTypeName(DmxRotationType t);
[[nodiscard]] int DmxRotationTypeFromName(const std::string& name);

// A continuous fixture function (zoom, iris, focus, frost) on a coarse and an
// optional fine channel. Its useful travel is DMX dmx_min..dmx_max (8 bit
// scale; a fine channel extends dmx_max to its .255 step), mapped linearly to
// phys_from..phys_to.
struct DmxLinearChannel {
    int coarse = 0;
    int fine = 0;
    int dmx_min = 0;
    int dmx_max = 255;
    float phys_from = 0.0f;
    float phys_to = 100.0f;

    [[nodiscard]] bool IsSet() const { return coarse > 0; }
    [[nodiscard]] bool Is16Bit() const { return fine > 0; }
    [[nodiscard]] int HighestChannel() const { return coarse > fine ? coarse : fine; }

    // 0..1 position within the useful travel, read from the model's nodes.
    [[nodiscard]] float FractionAt(const std::vector<NodeBaseClassPtr>& nodes) const;
    [[nodiscard]] float PhysicalAt(const std::vector<NodeBaseClassPtr>& nodes) const;
    // Position in the travel that gives `phys`, clamped to 0..1.
    [[nodiscard]] float FractionFor(float phys) const;
    // Raw channel value for a 0..1 position: 16 bit (coarse << 8 | fine) when a
    // fine channel is set, otherwise the 8 bit coarse value.
    [[nodiscard]] int ValueForFraction(float fraction) const;
};
