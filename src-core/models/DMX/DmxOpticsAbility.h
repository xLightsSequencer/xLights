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

// Zoom, iris, focus and frost. Each is an optional linear channel:
//   Zoom  - phys is the beam angle in degrees
//   Iris  - phys is how far open the iris is, in percent
//   Frost - phys is the amount of frost, in percent
//   Focus - phys is unused; the beam is sharp at `focus_sharp` percent of the
//           focus travel and softens either side of it
// The effect drives them in percent ("Zoom 0" is the narrowest beam the
// fixture makes, "Iris 100" fully open) so one effect suits a group of
// different fixtures.
class DmxOpticsAbility
{
public:
    enum class Feature { Zoom, Iris, Focus, Frost };
    static constexpr int FEATURE_COUNT = 4;

    struct BeamShape {
        float angle = 0.0f;    // full beam angle in degrees
        float softness = 0.0f; // 0 = hard edge, 1 = fully diffused
    };

    DmxOpticsAbility();

    [[nodiscard]] DmxLinearChannel& Get(Feature f) { return channels[(int)f]; }
    [[nodiscard]] const DmxLinearChannel& Get(Feature f) const { return channels[(int)f]; }
    [[nodiscard]] bool HasAny() const;

    [[nodiscard]] float GetFocusSharp() const { return focus_sharp; }
    void SetFocusSharp(float pct) { focus_sharp = pct; }

    // `default_angle` is the beam width the model draws when it has no zoom channel.
    [[nodiscard]] BeamShape GetBeamShape(const std::vector<NodeBaseClassPtr>& nodes, float default_angle) const;

    // Raw channel value (8 or 16 bit, see DmxLinearChannel::ValueForFraction)
    // for an effect percentage of the feature.
    [[nodiscard]] int ValueForPercent(Feature f, float pct) const;

    void SetNodeNames(std::vector<std::string>& names) const;
    [[nodiscard]] std::list<std::string> CheckModelSettings(const Model* m, int node_count) const;
    [[nodiscard]] bool IsValidModelSettings(int node_count) const;

    // "Zoom", "Iris", ... - the attribute prefix after "Dmx" and the node name.
    [[nodiscard]] static const char* FeatureName(Feature f);
    // The physical span a newly assigned channel starts with.
    static void DefaultSpan(Feature f, float& from, float& to);

private:
    DmxLinearChannel channels[FEATURE_COUNT];
    float focus_sharp = 50.0f;
};
