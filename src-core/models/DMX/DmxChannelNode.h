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

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <string>

#include "../Node.h"

// Render-buffer node for one DMX channel of a model whose buffer pixels stand
// for heads or cells rather than channels. A buffer pixel's colour becomes
// this channel's single value according to the channel's job, so one pixel
// per head (or cell) drives its height, lights, valve or dimmer together. A
// grey pixel (what the DMX effect writes) passes through every level kind
// unchanged.
class DmxChannelNode : public NodeBaseClass {
public:
    // Level: the brightest of red, green and blue. Red/Green/Blue: that
    // component. White: the part common to all three. RedLessWhite (and
    // green, blue): the component with that common part taken out, for
    // RGBW cells that mix white in. Gate: `value` when the pixel is lit, else
    // 0. Center: 128 (a pan or tilt at the middle of its range).
    // Height: brightness through the model's height calibration (`heights`,
    // indexed by brightness); HeightCoarse/HeightFine: the high and low byte
    // of a 16 bit height. Zero: always 0 (a channel pixel effects may not
    // drive). Constant: always `value` (a held arm, a master dimmer).
    enum class Kind { Level, Red, Green, Blue, White, Gate, Center, Height, HeightCoarse, HeightFine, Zero, Constant,
                      RedLessWhite, GreenLessWhite, BlueLessWhite };
    using HeightTable = std::array<uint16_t, 256>;

    DmxChannelNode(const NodeBaseClass& src, Kind kind, uint8_t value = 255,
                   std::shared_ptr<const HeightTable> heights = nullptr) :
        NodeBaseClass(src), _kind(kind), _value(value), _heights(std::move(heights)) {
        chanCnt = NODE_SINGLE_COLOR_CHAN_CNT;
    }

    [[nodiscard]] Kind GetKind() const { return _kind; }
    // Goes through the model's height calibration.
    [[nodiscard]] static bool IsHeightKind(Kind k) { return k == Kind::Height || k == Kind::HeightCoarse || k == Kind::HeightFine; }
    // A light (colour) channel, as opposed to the output, valve, aim or
    // anything else the head does.
    [[nodiscard]] bool IsLight() const {
        switch (_kind) {
        case Kind::Red:
        case Kind::Green:
        case Kind::Blue:
        case Kind::White:
        case Kind::RedLessWhite:
        case Kind::GreenLessWhite:
        case Kind::BlueLessWhite:
            return true;
        default:
            return false;
        }
    }

    void SetColor(const xlColor& color) override {
        const uint8_t v = ToChannel(color);
        c[0] = c[1] = c[2] = v;
    }
    // The channel value a pixel effect's colour gives this channel.
    [[nodiscard]] uint8_t ToChannel(const xlColor& color) const {
        uint8_t v = 0;
        switch (_kind) {
        case Kind::Level:
            v = std::max(color.red, std::max(color.green, color.blue));
            break;
        case Kind::Red:
            v = color.red;
            break;
        case Kind::Green:
            v = color.green;
            break;
        case Kind::Blue:
            v = color.blue;
            break;
        case Kind::White:
            v = std::min(color.red, std::min(color.green, color.blue));
            break;
        case Kind::RedLessWhite:
            v = color.red - std::min(color.red, std::min(color.green, color.blue));
            break;
        case Kind::GreenLessWhite:
            v = color.green - std::min(color.red, std::min(color.green, color.blue));
            break;
        case Kind::BlueLessWhite:
            v = color.blue - std::min(color.red, std::min(color.green, color.blue));
            break;
        case Kind::Gate:
            v = (color.red | color.green | color.blue) ? _value : 0;
            break;
        case Kind::Center:
            v = 128;
            break;
        case Kind::Zero:
            v = 0;
            break;
        case Kind::Constant:
            v = _value;
            break;
        case Kind::Height:
        case Kind::HeightCoarse:
        case Kind::HeightFine: {
            const uint16_t h = (*_heights)[std::max(color.red, std::max(color.green, color.blue))];
            v = _kind == Kind::HeightCoarse ? (uint8_t)(h >> 8) : (uint8_t)(h & 0xFF);
            break;
        }
        }
        return v;
    }
    void SetFromChannels(const unsigned char* buf) override {
        c[0] = c[1] = c[2] = buf[0];
    }
    void GetForChannels(unsigned char* buf) const override {
        buf[0] = c[0];
    }
    void GetColor(xlColor& color) const override {
        color.Set(c[0], c[0], c[0]);
    }
    const std::string& GetNodeType() const override {
        return WHITE;
    }
    NodeBaseClass* clone() const override {
        return new DmxChannelNode(*this);
    }

private:
    Kind _kind;
    uint8_t _value;
    std::shared_ptr<const HeightTable> _heights;
};
