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

#include "DmxColorAbility.h"
#include "Color.h"
#include <optional>


struct WheelColor
{
    WheelColor(xlColor col, uint8_t value) :
        color(std::move(col)), dmxValue(value)
    { }
    xlColor color;
    uint8_t dmxValue;
};

class DmxColorAbilityWheel : public DmxColorAbility
{
    public:
        DmxColorAbilityWheel();

        static constexpr int MAX_COLORS{25};

        void InitColor() override;
        bool IsColorChannel(uint32_t channel)const override;
        void SetColorPixels(const xlColor& color, xlColorVector & pixelVector ) const override;
        std::list<std::string> CheckModelSettings(Model *m) const override;
        bool IsValidModelSettings(Model* m) const override;
        xlColor GetBeamColor(const std::vector<NodeBaseClassPtr>& Nodes) const override;
        void GetColor(xlColor &color, int transparency, int blackTransparency,
                      bool allowSelected, const xlColor *c, const std::vector<NodeBaseClassPtr> &Nodes) const override;
        [[nodiscard]] xlColor GetColorPixels(xlColorVector const& pixelVector ) const override;
        bool ApplyChannelTransparency(xlColor& color,int transparency, uint32_t channel) const override;

        std::string GetTypeName() const override{ return "ColorWheel"; }
        void SetNodeNames(std::vector<std::string> & names, const std::string &pfx = "") const override;
        int GetNumChannels() const override;
        [[nodiscard]] uint32_t GetWheelChannel() const { return wheel_channel; }
        [[nodiscard]] uint32_t GetDimmerChannel() const { return dimmer_channel; }
        [[nodiscard]] uint32_t GetWheelDelay() const { return wheel_delay; }
        [[nodiscard]] xlColorVector GetColors() const override;
        [[nodiscard]] std::vector<WheelColor> const& GetWheelColorSettings() const { return colors; };
        [[nodiscard]] size_t GetColorWheelColorSize() const { return colors.size(); };
        [[nodiscard]] int GetDMXWheelIndex(xlColor const& color) const;
        // Nearest configured wheel color for a raw DMX wheel-position byte - the
        // decode direction, used by the DMX->Moving Head converter to interpret a
        // donor fixture's raw wheel channel without duplicating this search.
        [[nodiscard]] std::optional<xlColor> GetWheelColorFromDMXValue(xlColor const& dmx) const;
        void SetWheelChannel(uint32_t chan) { wheel_channel = chan; }
        void SetDimmerChannel(uint32_t chan) { dimmer_channel = chan; }
        void SetWheelDelay(uint32_t delay) { wheel_delay = delay; }
        void AddColor(const std::string& dmxcolor, uint8_t dmxVal);
        void AddWheelColor(xlColor col, uint8_t dmxVal) { colors.emplace_back(std::move(col), dmxVal); }
        void ClearColors() { colors.clear(); }
        void PopColor() { if (!colors.empty()) colors.pop_back(); }
        void SetWheelColorDMX(size_t idx, uint8_t val) { colors[idx].dmxValue = val; }
        void SetWheelColor(size_t idx, xlColor col) { colors[idx].color = std::move(col); }
        uint8_t GetLastColorDMX() const { return colors.empty() ? 0 : colors.back().dmxValue; }

        virtual void GetPWMOutputs(std::map<uint32_t, PWMOutput> &map) const override;

    private:
        uint32_t wheel_channel = 0;
        uint32_t dimmer_channel = 0;
        uint32_t wheel_delay = 0;
        std::vector<WheelColor> colors;

        std::optional<xlColor> GetDMXWheelValue(xlColor const & color) const;
};
