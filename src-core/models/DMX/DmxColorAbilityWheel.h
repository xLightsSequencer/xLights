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

#include "DmxChannelRange.h"
#include "DmxColorAbility.h"
#include "Color.h"
#include <optional>
#include <vector>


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
        [[nodiscard]] bool DimsBeamFrom(uint32_t channel) const override {
            return channel > 0 && channel == dimmer_channel && wheel_channel > 0 && !colors.empty();
        }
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

        // Split colours: the wheel moves smoothly with the channel, so a value
        // between two slots' values shows both colours in the beam. Scroll
        // ranges spin the wheel continuously (type Spin; phys = wheel turns per
        // minute, negative = backwards).
        static constexpr int MAX_SCROLLS = 8;
        [[nodiscard]] bool IsSplit() const { return split; }
        void SetSplit(bool s) { split = s; }
        [[nodiscard]] std::vector<DmxChannelRange>& GetScrolls() { return scrolls; }
        [[nodiscard]] const std::vector<DmxChannelRange>& GetScrolls() const { return scrolls; }

        // The beam's colours: `color`, and when the wheel sits between two slots
        // `split_color` filling the `split` share (0..1) of the beam.
        struct Look {
            xlColor color = xlWHITE;
            xlColor split_color = xlWHITE;
            float split = 0.0f;
        };
        // Indexes of the colours in order round the wheel (by DMX value).
        [[nodiscard]] std::vector<int> WheelOrder() const;
        // The colour (index into the colour list) a channel value selects, -1 if none.
        [[nodiscard]] int SlotIndexForValue(int value) const;
        // Where the wheel sits, in slots along WheelOrder, for a value outside the
        // scroll ranges: whole numbers unless split colours are on.
        [[nodiscard]] float PositionForValue(int value) const;
        [[nodiscard]] Look LookAt(float position) const;
        // The colours the channels put in the beam (dimmer applied); scrolling
        // advances `position`, which is kept between frames.
        [[nodiscard]] Look GetLook(const std::vector<NodeBaseClassPtr>& Nodes, float& position, uint32_t delta_ms) const;
        // Wheel channel value scrolling at `rpm`, -1 if no scroll range can.
        [[nodiscard]] int ScrollValue(float rpm) const;

    private:
        uint32_t wheel_channel = 0;
        uint32_t dimmer_channel = 0;
        uint32_t wheel_delay = 0;
        std::vector<WheelColor> colors;
        bool split = false;
        std::vector<DmxChannelRange> scrolls;

        float DimmerLevel(const std::vector<NodeBaseClassPtr>& Nodes) const;

        std::optional<xlColor> GetDMXWheelValue(xlColor const & color) const;
        std::optional<xlColor> GetWheelColorFromDMXValue(xlColor const& dmx) const;
};
