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

#include "RenderableEffect.h"
#include "UtilFunctions.h"

#define DMX_MIN 0
#define DMX_MAX 255

constexpr int DMX_CHANNELS = 48;

class DMXEffect : public RenderableEffect
{
public:
    DMXEffect(int id);
    virtual ~DMXEffect();
    virtual bool CanBeRandom() override
    {
        return false;
    }
    virtual void Render(Effect* effect, const SettingsMap& settings, RenderBuffer& buffer) override;
    virtual FrameParallelism GetFrameParallelism(const SettingsMap& settings) const override { return FrameParallelism::Pure; }
    virtual bool CanRenderPartialTimeInterval() const override
    {
        return true;
    }
    void RemapSelectedDMXEffectValues(Effect* effect, const std::vector<std::tuple<int, int, float, int, std::string>>& dmxmappings) const;

    // Decode one raw DMX channel (1-based, matches "DMX<n>" settings keys) to its
    // effective 0-255 value at a point in the effect's timeline, directly from the
    // settings map - no RenderBuffer/engine required. Used by Render() (via the
    // private helpers below) and by the DMX->Moving Head converter to sample a donor
    // DMXEffect without rendering it.
    int GetChannelValueAt(const SettingsMap& settings, int channel, float offset, long startMS, long endMS);

    virtual double GetSettingVCMin(const std::string& name) const override
    {
        if (StartsWith(name, "E_VALUECURVE_DMX"))
            return DMX_MIN;
        return RenderableEffect::GetSettingVCMin(name);
    }
    virtual double GetSettingVCMax(const std::string& name) const override
    {
        if (StartsWith(name, "E_VALUECURVE_DMX"))
            return DMX_MAX;
        return RenderableEffect::GetSettingVCMax(name);
    }

private:
    bool SetDMXSinglColorPixel(int chan, int num_channels, const SettingsMap& SettingsMap, double eff_pos, xlColor& color, RenderBuffer& buffer);
    bool SetDMXRGBNode(int node, int num_channels, const SettingsMap& SettingsMap, double eff_pos, xlColor& color, RenderBuffer& buffer, const std::string& string_type);
    void SetColorBasedOnStringType(int value, int slot, xlColor& color, const std::string& string_type);
};

