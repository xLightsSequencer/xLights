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

// "Showcase" grade for exported house-preview video: a glow (bloom) around
// bright lights, exposure, saturation/vibrance and a soft highlight shoulder,
// applied to each RGB24 frame before it is encoded. Lights in the preview are
// small hard-edged dots on black; after a phone downscales the video and
// YouTube's 4:2:0 encode halves the colour resolution, they read dim and
// washed out. A camera sees the same lights with a glow around them, which is
// what this adds back.
//
// All maths is done in linear light (sRGB decoded through a LUT), so the glow
// adds light the way overlapping bulbs do rather than greying the colours.

#include <cstdint>
#include <vector>

struct VideoShowcaseSettings {
    bool enabled = false;
    float exposure = 0.0f;       // stops; applied to the frame before the glow
    float glowStrength = 0.8f;   // 0 = no glow
    float glowSize = 1.5f;       // radius of the widest glow, % of frame height
    float glowThreshold = 0.20f; // 0..1, brightest channel (linear) where glow starts
    float saturation = 1.10f;    // 1 = unchanged
    float vibrance = 0.25f;      // extra saturation for the less saturated colours
    bool softHighlights = true;  // roll overexposed colours off instead of clipping

    // True when every control is at its neutral value, so Process would leave
    // the frame byte-identical.
    bool IsNeutral() const;
};

class VideoShowcase {
public:
    VideoShowcase();

    void SetSettings(const VideoShowcaseSettings& s) { _settings = s; }
    const VideoShowcaseSettings& GetSettings() const { return _settings; }

    // rgb holds width*height*3 sRGB bytes, top row first; processed in place.
    // Scratch buffers are kept between calls, so call it on one object per
    // export and it only allocates on the first frame.
    void Process(uint8_t* rgb, int width, int height);

    // How many blur levels the glow uses at this frame height (exposed for tests).
    static int GlowLevels(float glowSizePct, int height);

private:
    struct Level {
        int w = 0;
        int h = 0;
        std::vector<float> px; // RGB, w*h*3
        std::vector<float> tmp;
    };

    void BuildGlow(const uint8_t* rgb, int width, int height, float gain);

    VideoShowcaseSettings _settings;
    std::vector<Level> _levels;
    float _toLinear[256];
    std::vector<uint8_t> _toSrgb; // SRGB_LUT_SIZE entries over linear [0,1]
};
