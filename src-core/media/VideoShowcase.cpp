/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "VideoShowcase.h"
#include "render/ExportTimeRange.h"

#include "utils/Parallel.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace
{
    constexpr int SRGB_LUT_SIZE = 16384;
    constexpr int MAX_GLOW_LEVELS = 10;

    // Above this (linear) the soft shoulder starts bending colours down so
    // overexposed lights roll off instead of clipping flat.
    constexpr float HIGHLIGHT_KNEE = 0.8f;

    float SrgbToLinear(float v)
    {
        return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
    }

    float LinearToSrgb(float v)
    {
        return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
    }

    // [1 4 6 4 1]/16 separable blur, edges clamped.
    void Blur5(std::vector<float>& px, std::vector<float>& tmp, int w, int h)
    {
        tmp.resize(px.size());
        static const float k[5] = { 1.0f / 16, 4.0f / 16, 6.0f / 16, 4.0f / 16, 1.0f / 16 };
        parallel_for(0, h, [&](int y) {
            const float* row = &px[(size_t)y * w * 3];
            float* out = &tmp[(size_t)y * w * 3];
            for (int x = 0; x < w; ++x) {
                float r = 0, g = 0, b = 0;
                for (int i = -2; i <= 2; ++i) {
                    int sx = std::clamp(x + i, 0, w - 1);
                    r += row[sx * 3] * k[i + 2];
                    g += row[sx * 3 + 1] * k[i + 2];
                    b += row[sx * 3 + 2] * k[i + 2];
                }
                out[x * 3] = r;
                out[x * 3 + 1] = g;
                out[x * 3 + 2] = b;
            }
        }, 8);
        parallel_for(0, h, [&](int y) {
            float* out = &px[(size_t)y * w * 3];
            const float* rows[5];
            for (int i = -2; i <= 2; ++i) {
                rows[i + 2] = &tmp[(size_t)std::clamp(y + i, 0, h - 1) * w * 3];
            }
            for (int x = 0; x < w * 3; ++x) {
                out[x] = rows[0][x] * k[0] + rows[1][x] * k[1] + rows[2][x] * k[2] + rows[3][x] * k[3] + rows[4][x] * k[4];
            }
        }, 8);
    }

    // Bilinear sample of an RGB float image at pixel-centre coordinates.
    inline void Sample(const std::vector<float>& px, int w, int h, float fx, float fy, float& r, float& g, float& b)
    {
        fx = std::clamp(fx, 0.0f, (float)(w - 1));
        fy = std::clamp(fy, 0.0f, (float)(h - 1));
        int x0 = (int)fx;
        int y0 = (int)fy;
        int x1 = std::min(x0 + 1, w - 1);
        int y1 = std::min(y0 + 1, h - 1);
        float tx = fx - x0;
        float ty = fy - y0;
        const float* p00 = &px[((size_t)y0 * w + x0) * 3];
        const float* p10 = &px[((size_t)y0 * w + x1) * 3];
        const float* p01 = &px[((size_t)y1 * w + x0) * 3];
        const float* p11 = &px[((size_t)y1 * w + x1) * 3];
        float w00 = (1 - tx) * (1 - ty), w10 = tx * (1 - ty), w01 = (1 - tx) * ty, w11 = tx * ty;
        r = p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11;
        g = p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11;
        b = p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11;
    }
}

bool VideoShowcaseSettings::IsNeutral() const
{
    return exposure == 0.0f && glowStrength <= 0.0f && saturation == 1.0f && vibrance == 0.0f && !softHighlights;
}

VideoShowcaseSettings VideoShowcaseSettings::Neutral()
{
    VideoShowcaseSettings s;
    s.enabled = true;
    s.exposure = 0.0f;
    s.glowStrength = 0.0f;
    s.saturation = 1.0f;
    s.vibrance = 0.0f;
    s.softHighlights = false;
    return s;
}

const std::vector<VideoShowcasePreset>& VideoShowcasePresets()
{
    auto look = [](float strength, float size, float threshold, float exposure, float saturation, float vibrance) {
        VideoShowcaseSettings s;
        s.enabled = true;
        s.glowStrength = strength;
        s.glowSize = size;
        s.glowThreshold = threshold;
        s.exposure = exposure;
        s.saturation = saturation;
        s.vibrance = vibrance;
        s.softHighlights = true;
        return s;
    };
    static const std::vector<VideoShowcasePreset> presets = {
        { "Subtle", look(0.5f, 1.0f, 0.30f, 0.0f, 1.05f, 0.15f) },
        { "Showcase", look(0.9f, 1.8f, 0.20f, 0.15f, 1.15f, 0.30f) },
        { "Vivid", look(1.4f, 2.5f, 0.12f, 0.30f, 1.25f, 0.45f) },
    };
    return presets;
}

std::optional<VideoShowcaseSettings> ReadVideoShowcaseLook(const std::map<std::string, std::string>& args, std::string& error)
{
    error.clear();
    auto arg = [&args](const char* name) {
        auto it = args.find(name);
        return it == args.end() || it->second == "null" ? std::string() : it->second;
    };
    auto lower = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        return s;
    };

    VideoShowcaseSettings look = VideoShowcaseSettings::Neutral();
    if (const std::string name = lower(arg("look")); !name.empty() && name != "none") {
        const auto& presets = VideoShowcasePresets();
        auto it = std::find_if(presets.begin(), presets.end(), [&](const VideoShowcasePreset& p) { return lower(p.name) == name; });
        if (it == presets.end()) {
            error = "'look' must be none";
            for (const auto& p : presets) {
                error += ", " + lower(p.name);
            }
            error += ", not \"" + arg("look") + "\".";
            return std::nullopt;
        }
        look = it->look;
    }
    // The limits of the export dialog's sliders.
    struct Number {
        const char* name;
        float VideoShowcaseSettings::*field;
        double min;
        double max;
    };
    static constexpr Number numbers[] = {
        { "glowStrength", &VideoShowcaseSettings::glowStrength, 0.0, 3.0 },
        { "glowSize", &VideoShowcaseSettings::glowSize, 0.2, 6.0 },
        { "glowThreshold", &VideoShowcaseSettings::glowThreshold, 0.0, 0.9 },
        { "exposure", &VideoShowcaseSettings::exposure, -1.5, 1.5 },
        { "saturation", &VideoShowcaseSettings::saturation, 0.0, 2.0 },
        { "vibrance", &VideoShowcaseSettings::vibrance, 0.0, 1.0 },
    };
    for (const auto& n : numbers) {
        const auto v = ReadExportNumber(arg(n.name), n.name, n.min, n.max, look.*n.field, error);
        if (!v) {
            return std::nullopt;
        }
        look.*n.field = (float)*v;
    }
    if (const std::string soft = arg("softHighlights"); !soft.empty()) {
        const auto v = ReadExportFlag(soft, "softHighlights", error);
        if (!v) {
            return std::nullopt;
        }
        look.softHighlights = *v;
    }
    look.enabled = !look.IsNeutral();
    return look;
}

VideoShowcase::VideoShowcase()
{
    for (int i = 0; i < 256; ++i) {
        _toLinear[i] = SrgbToLinear(i / 255.0f);
    }
    _toSrgb.resize(SRGB_LUT_SIZE);
    for (int i = 0; i < SRGB_LUT_SIZE; ++i) {
        float v = LinearToSrgb(i / (float)(SRGB_LUT_SIZE - 1));
        _toSrgb[i] = (uint8_t)std::clamp((int)std::lround(v * 255.0f), 0, 255);
    }
}

std::vector<float> VideoShowcase::GlowWeights(float glowSizePct, int height)
{
    // In octaves above 1.5 pixels, level i covers radii [i, i+1]. Radii below
    // level 0 can't be drawn at this resolution, so they go to level 0; radii
    // past the last level go to it.
    const float radiusPx = std::max(1.5f, glowSizePct / 100.0f * (float)std::max(1, height));
    const float top = std::log2(radiusPx / 1.5f);
    const float bottom = top - GLOW_OCTAVES;
    const int count = std::clamp((int)std::ceil(top), 1, MAX_GLOW_LEVELS);
    std::vector<float> weights(count);
    for (int i = 0; i < count; ++i) {
        const float from = i == 0 ? bottom : std::max((float)i, bottom);
        const float to = i == count - 1 ? top : std::min((float)(i + 1), top);
        weights[i] = std::max(0.0f, to - from);
    }
    return weights;
}

void VideoShowcase::BuildGlow(const uint8_t* rgb, int width, int height, float gain)
{
    std::vector<float> weights = GlowWeights(_settings.glowSize, height);
    const int wanted = (int)weights.size();
    _levels.resize(wanted);

    // Level 0: half resolution, only the light above the threshold. The
    // threshold is on the brightest channel, not luminance, so saturated red
    // and blue lights glow as readily as white ones.
    const float t = std::clamp(_settings.glowThreshold, 0.0f, 0.99f);
    const float knee = std::max(t * 0.5f, 1e-4f);
    Level& l0 = _levels[0];
    l0.w = (width + 1) / 2;
    l0.h = (height + 1) / 2;
    l0.px.resize((size_t)l0.w * l0.h * 3);
    parallel_for(0, l0.h, [&](int y) {
        int sy0 = std::min(y * 2, height - 1);
        int sy1 = std::min(y * 2 + 1, height - 1);
        float* out = &l0.px[(size_t)y * l0.w * 3];
        for (int x = 0; x < l0.w; ++x) {
            int sx0 = std::min(x * 2, width - 1);
            int sx1 = std::min(x * 2 + 1, width - 1);
            float c[3];
            for (int ch = 0; ch < 3; ++ch) {
                c[ch] = 0.25f * gain *
                        (_toLinear[rgb[((size_t)sy0 * width + sx0) * 3 + ch]] + _toLinear[rgb[((size_t)sy0 * width + sx1) * 3 + ch]] +
                         _toLinear[rgb[((size_t)sy1 * width + sx0) * 3 + ch]] + _toLinear[rgb[((size_t)sy1 * width + sx1) * 3 + ch]]);
            }
            float m = std::max(c[0], std::max(c[1], c[2]));
            float soft = std::clamp(m - t + knee, 0.0f, 2.0f * knee);
            soft = soft * soft / (4.0f * knee);
            float contrib = std::max(soft, m - t) / std::max(m, 1e-4f);
            out[x * 3] = c[0] * contrib;
            out[x * 3 + 1] = c[1] * contrib;
            out[x * 3 + 2] = c[2] * contrib;
        }
    }, 8);
    Blur5(l0.px, l0.tmp, l0.w, l0.h);

    int count = 1;
    for (int i = 1; i < wanted; ++i) {
        const Level& prev = _levels[i - 1];
        if (prev.w < 4 || prev.h < 4) {
            break;
        }
        Level& l = _levels[i];
        l.w = (prev.w + 1) / 2;
        l.h = (prev.h + 1) / 2;
        l.px.resize((size_t)l.w * l.h * 3);
        parallel_for(0, l.h, [&](int y) {
            int sy0 = std::min(y * 2, prev.h - 1);
            int sy1 = std::min(y * 2 + 1, prev.h - 1);
            float* out = &l.px[(size_t)y * l.w * 3];
            for (int x = 0; x < l.w; ++x) {
                int sx0 = std::min(x * 2, prev.w - 1);
                int sx1 = std::min(x * 2 + 1, prev.w - 1);
                for (int ch = 0; ch < 3; ++ch) {
                    out[x * 3 + ch] = 0.25f * (prev.px[((size_t)sy0 * prev.w + sx0) * 3 + ch] + prev.px[((size_t)sy0 * prev.w + sx1) * 3 + ch] +
                                               prev.px[((size_t)sy1 * prev.w + sx0) * 3 + ch] + prev.px[((size_t)sy1 * prev.w + sx1) * 3 + ch]);
                }
            }
        }, 8);
        Blur5(l.px, l.tmp, l.w, l.h);
        ++count;
    }
    _levels.resize(count);
    // A small frame runs out of levels; the wider part goes to the widest one.
    for (int i = count; i < wanted; ++i) {
        weights[count - 1] += weights[i];
    }
    for (int i = 0; i < count; ++i) {
        if (weights[i] != 1.0f) {
            const float k = weights[i];
            for (float& v : _levels[i].px) {
                v *= k;
            }
        }
    }

    // Fold the levels back up: each level gets everything wider added to it,
    // so level 0 ends up holding the weighted sum of every level.
    for (int i = count - 2; i >= 0; --i) {
        Level& big = _levels[i];
        const Level& small = _levels[i + 1];
        const float sx = (float)small.w / big.w;
        const float sy = (float)small.h / big.h;
        parallel_for(0, big.h, [&](int y) {
            float* out = &big.px[(size_t)y * big.w * 3];
            float fy = (y + 0.5f) * sy - 0.5f;
            for (int x = 0; x < big.w; ++x) {
                float r, g, b;
                Sample(small.px, small.w, small.h, (x + 0.5f) * sx - 0.5f, fy, r, g, b);
                out[x * 3] += r;
                out[x * 3 + 1] += g;
                out[x * 3 + 2] += b;
            }
        }, 8);
    }
}

void VideoShowcase::Process(uint8_t* rgb, int width, int height)
{
    if (!_settings.enabled || _settings.IsNeutral() || rgb == nullptr || width <= 0 || height <= 0) {
        return;
    }
    const float gain = std::exp2(_settings.exposure);
    const bool glow = _settings.glowStrength > 0.0f;
    if (glow) {
        BuildGlow(rgb, width, height, gain);
    }
    const float glowScale = glow ? _settings.glowStrength / GLOW_OCTAVES : 0.0f;
    const bool grade = _settings.saturation != 1.0f || _settings.vibrance != 0.0f;
    const float saturation = std::max(0.0f, _settings.saturation);
    const float vibrance = _settings.vibrance;
    const bool soft = _settings.softHighlights;
    const Level* l0 = glow ? &_levels[0] : nullptr;
    const float gsx = glow ? (float)l0->w / width : 0.0f;
    const float gsy = glow ? (float)l0->h / height : 0.0f;
    const float lutMax = (float)(SRGB_LUT_SIZE - 1);

    parallel_for(0, height, [&](int y) {
        uint8_t* row = rgb + (size_t)y * width * 3;
        const float fy = (y + 0.5f) * gsy - 0.5f;
        for (int x = 0; x < width; ++x) {
            float c[3] = { _toLinear[row[x * 3]] * gain, _toLinear[row[x * 3 + 1]] * gain, _toLinear[row[x * 3 + 2]] * gain };
            if (glow) {
                float r, g, b;
                Sample(l0->px, l0->w, l0->h, (x + 0.5f) * gsx - 0.5f, fy, r, g, b);
                c[0] += r * glowScale;
                c[1] += g * glowScale;
                c[2] += b * glowScale;
            }
            if (grade) {
                float lum = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
                float mx = std::max(c[0], std::max(c[1], c[2]));
                float mn = std::min(c[0], std::min(c[1], c[2]));
                float sat = mx > 1e-6f ? (mx - mn) / mx : 0.0f;
                float s = saturation * (1.0f + vibrance * (1.0f - sat));
                for (float& v : c) {
                    v = std::max(0.0f, lum + (v - lum) * s);
                }
            }
            if (soft) {
                float mx = std::max(c[0], std::max(c[1], c[2]));
                if (mx > HIGHLIGHT_KNEE) {
                    // Scale the colour down as a whole (keeps the hue), then let
                    // very hot lights bleach toward white the way a camera does.
                    float range = 1.0f - HIGHLIGHT_KNEE;
                    float newMax = HIGHLIGHT_KNEE + range * (1.0f - std::exp(-(mx - HIGHLIGHT_KNEE) / range));
                    float scale = newMax / mx;
                    float hot = std::clamp((mx - 1.0f) * 0.5f, 0.0f, 1.0f) * 0.6f;
                    for (float& v : c) {
                        v *= scale;
                        v += (newMax - v) * hot;
                    }
                }
            }
            for (int ch = 0; ch < 3; ++ch) {
                float v = std::clamp(c[ch], 0.0f, 1.0f);
                row[x * 3 + ch] = _toSrgb[(int)(v * lutMax + 0.5f)];
            }
        }
    }, 8);
}
