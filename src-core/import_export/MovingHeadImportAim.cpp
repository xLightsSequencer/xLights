/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "MovingHeadImportAim.h"

#include "../render/Effect.h"
#include "../render/EffectLayer.h"
#include "../render/ValueCurve.h"
#include "../utils/string_utils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

#include <spdlog/fmt/fmt.h>

namespace MovingHeadImport {

namespace {

constexpr double CURVE_TOLERANCE = 0.75; // degrees a curve that keeps its type may be off
constexpr double POINT_TOLERANCE = 0.2;  // degrees dropping a point of a custom curve may cost
constexpr double POSITION_MIN = -1800.0; // Moving Head curves are in tenths of a degree
constexpr double POSITION_MAX = 1800.0;

double SampleX(size_t i) {
    return (double)i / (SAMPLES - 1);
}

struct RawChannel {
    double value = 0.0;
    std::shared_ptr<ValueCurve> curve;
    std::vector<double> levels; // of effects other than DMX, evenly spread over the effect
    double cycles = 1.0;        // how often the levels are run through
    int frames = 1;
    bool adjusts = false;       // an Adjust effect: changes what is underneath
    bool inverted = false;
    bool readable = true;

    [[nodiscard]] bool IsFixed() const { return curve == nullptr && levels.empty() && !adjusts; }
    [[nodiscard]] double At(double x, Effect* effect) const {
        if (!levels.empty()) {
            const double at = RunPosition(x, frames, cycles) * (double)(levels.size() - 1);
            const size_t i = std::min((size_t)at, levels.size() - 1);
            const size_t next = std::min(i + 1, levels.size() - 1);
            return levels[i] + (levels[next] - levels[i]) * (at - (double)i);
        }
        const double v = curve != nullptr ? curve->GetOutputValueAt((float)x, effect->GetStartTimeMS(), effect->GetEndTimeMS()) : value;
        return inverted ? 255.0 - v : v;
    }
};

RawChannel ReadRaw(Effect* effect, int channel) {
    const SettingsMap& settings = effect->GetSettings();
    const std::string name = "DMX" + std::to_string(channel);
    RawChannel raw;
    raw.value = settings.GetFloat("E_SLIDER_" + name, 0.0f);
    raw.inverted = settings.GetBool("E_CHECKBOX_INV" + name, false);
    const std::string& text = settings.Get("E_VALUECURVE_" + name, "");
    if (text.find("Active=TRUE") != std::string::npos) {
        auto curve = std::make_shared<ValueCurve>(text);
        if (curve->IsActive()) {
            curve->SetLimits(0.0f, 255.0f);
            raw.readable = !StartsWith(curve->GetType(), "Music") && !StartsWith(curve->GetType(), "Timing Track") && !StartsWith(curve->GetType(), "Inverted Music");
            raw.curve = std::move(curve);
        }
    }
    return raw;
}

// What an Adjust effect makes of a value (AdjustEffect::AdjustChannels).
double Adjusted(const SettingsMap& settings, double value) {
    const std::string& action = settings.Get("E_CHOICE_Action", "None");
    const double v1 = settings.GetInt("E_SPINCTRL_Value1", 0);
    const double v2 = settings.GetInt("E_SPINCTRL_Value2", 0);
    if (action == "Adjust By Value") {
        value += v1;
    } else if (action == "Adjust By Percentage") {
        value += value * v1 / 100.0;
    } else if (action == "Set Minimum") {
        value = std::max(value, v1);
    } else if (action == "Set Maximum") {
        value = std::min(value, v1);
    } else if (action == "Set Range") {
        value = std::clamp(value, std::min(v1, v2), std::max(v1, v2));
    } else if (action == "Reverse") {
        value = 255.0 - value;
    }
    return std::clamp(value, 0.0, 255.0);
}

bool CanAdjust(const SettingsMap& settings) {
    const std::string& action = settings.Get("E_CHOICE_Action", "None");
    return settings.GetBool("T_CHECKBOX_Canvas", false) && settings.GetInt("E_SPINCTRL_NthChannel", 1) == 1 && settings.GetInt("E_SPINCTRL_StartingAt", 1) == 1 &&
           settings.GetInt("E_SPINCTRL_Count", 0) == 0 && action != "Shift With Wrap By Value" && action != "Prevent Range";
}

RawChannel ReadRaw(Effect* effect, const ChannelLayer& row, int frameMS) {
    const std::string& type = effect->GetEffectName();
    if (type == "DMX") {
        return ReadRaw(effect, row.channel);
    }
    RawChannel raw;
    raw.readable = false;
    if (row.stringType.empty()) {
        return raw;
    }
    if (type == "Off") {
        raw.readable = true;
        return raw;
    }
    const SettingsMap& settings = effect->GetSettings();
    if (type == "Adjust") {
        raw.adjusts = true;
        raw.readable = CanAdjust(settings);
        return raw;
    }
    const SettingsMap& palette = effect->GetPaletteMap();
    std::vector<double> colors;
    for (int i = 1; i <= 8; ++i) {
        if (!palette.GetBool("C_CHECKBOX_Palette" + std::to_string(i), false)) {
            continue;
        }
        const std::string& color = palette.Get("C_BUTTON_Palette" + std::to_string(i), "");
        if (color.size() != 7 || color[0] != '#') {
            return raw; // a color curve
        }
        colors.push_back(NodeLevel(xlColor(color), row.stringType));
    }
    if (colors.empty()) {
        colors.push_back(255.0);
    }
    if (type == "On") {
        raw.cycles = settings.GetFloat("E_TEXTCTRL_On_Cycles", 1.0f);
        raw.frames = std::max(0, (effect->GetEndTimeMS() - 1) / frameMS - effect->GetStartTimeMS() / frameMS) + 1;
        raw.readable = !settings.GetBool("E_CHECKBOX_On_Shimmer", false) && raw.cycles > 0.0 && raw.cycles <= 50.0 &&
                       settings.GetInt("E_SLIDER_On_Transparency", 0) == 0 && settings.Get("E_VALUECURVE_On_Transparency", "").find("Active=TRUE") == std::string::npos;
        const double from = colors[0] * settings.GetInt("E_TEXTCTRL_Eff_On_Start", 100) / 100.0;
        const double to = colors[0] * settings.GetInt("E_TEXTCTRL_Eff_On_End", 100) / 100.0;
        raw.value = from;
        if (from != to) {
            raw.levels = { from, to };
        }
    } else if (type == "Color Wash") {
        const bool still = std::all_of(colors.begin(), colors.end(), [&](double c) { return c == colors[0]; });
        const double cycles = settings.GetFloat("E_TEXTCTRL_ColorWash_Cycles", 1.0f);
        const bool circular = settings.GetBool("E_CHECKBOX_ColorWash_CircularPalette", false);
        raw.readable = !settings.GetBool("E_CHECKBOX_ColorWash_Shimmer", false) && !settings.GetBool("E_CHECKBOX_ColorWash_HFade", false) &&
                       !settings.GetBool("E_CHECKBOX_ColorWash_VFade", false) &&
                       (still || (settings.Get("E_VALUECURVE_ColorWash_Cycles", "").find("Active=TRUE") == std::string::npos &&
                                  (cycles == 1.0 || (circular && cycles == std::floor(cycles) && cycles > 0.0 && cycles <= 20.0))));
        if (raw.readable && !still && circular) {
            const std::vector<double> once = colors;
            for (int i = 1; i < (int)cycles; ++i) {
                colors.insert(colors.end(), once.begin(), once.end());
            }
            colors.push_back(once.front());
        }
        raw.value = colors[0];
        if (!still) {
            raw.levels = colors;
        }
    }
    return raw;
}

struct Mixing {
    int brightness = 100;
    std::shared_ptr<ValueCurve> brightnessCurve;
    int firstFrame = 0;
    int lastFrame = 0;
    int fadeIn = 0; // frames
    int fadeOut = 0;
    bool additive = false;

    [[nodiscard]] bool Plain() const { return brightness == 100 && brightnessCurve == nullptr && fadeIn == 0 && fadeOut == 0 && !additive; }

    [[nodiscard]] double Position(double frame) const {
        return lastFrame > firstFrame ? (frame - firstFrame) / (lastFrame - firstFrame) : 0.0;
    }
    [[nodiscard]] double Fade(double frame) const {
        double in = 1.0;
        double out = 1.0;
        if (fadeIn > 0 && frame < firstFrame + fadeIn) {
            in = (frame - firstFrame + 1) / fadeIn;
        }
        if (fadeOut > 0 && frame > lastFrame - fadeOut) {
            out = 1.0 - (frame - (lastFrame - fadeOut)) / fadeOut;
        }
        if (out < 1.0) {
            return in < 1.0 ? (in + out) / 2.0 : out;
        }
        return in;
    }
};

Mixing ReadMixing(Effect* effect, int frameMS) {
    const SettingsMap& settings = effect->GetSettings();
    const SettingsMap& palette = effect->GetPaletteMap();
    Mixing m;
    m.brightness = palette.GetInt("C_SLIDER_Brightness", 100);
    const std::string& curve = palette.Get("C_VALUECURVE_Brightness", "");
    if (curve.find("Active=TRUE") != std::string::npos) {
        m.brightnessCurve = std::make_shared<ValueCurve>(curve);
        m.brightnessCurve->SetLimits(0.0f, 400.0f);
    }
    m.firstFrame = effect->GetStartTimeMS() / frameMS;
    m.lastFrame = std::max(m.firstFrame, (effect->GetEndTimeMS() - 1) / frameMS);
    // A transition other than a fade wipes across the channels, which nobody aims a head with.
    if (settings.Get("T_CHOICE_In_Transition_Type", "Fade") == "Fade") {
        m.fadeIn = std::max(0, (int)(settings.GetFloat("T_TEXTCTRL_Fadein", 0.0f) * 1000.0f) / frameMS);
    }
    if (settings.Get("T_CHOICE_Out_Transition_Type", "Fade") == "Fade") {
        m.fadeOut = std::max(0, (int)(settings.GetFloat("T_TEXTCTRL_Fadeout", 0.0f) * 1000.0f) / frameMS);
    }
    m.additive = settings.Get("T_CHOICE_LayerMethod", "Normal") == "Additive";
    return m;
}

// The effect a layer sends from at a frame, or null.
Effect* EffectAtFrame(const ChannelLayer& row, double frame, int frameMS) {
    const int ms = (int)frame * frameMS;
    for (Effect* e : row.layer->GetEffects()) {
        if (e->GetStartTimeMS() <= ms && ms < e->GetEndTimeMS()) {
            return e->GetEffectName() == "DMX" || !row.stringType.empty() ? e : nullptr;
        }
    }
    return nullptr;
}

double SentAt(const ChannelStack& stack, size_t layer, Effect* effect, const RawChannel& raw, const Mixing& mix, double frame, int frameMS, bool& readable) {
    const double x = mix.Position(frame);
    double level = mix.brightness;
    if (mix.brightnessCurve != nullptr) {
        level = mix.brightnessCurve->GetOutputValueAt((float)x, effect->GetStartTimeMS(), effect->GetEndTimeMS());
    }
    const double value = raw.At(x, effect);
    const double fade = mix.Fade(frame);
    double under = 0.0;
    auto send = [&](double v) {
        if (raw.adjusts) {
            v = Adjusted(effect->GetSettings(), under);
        }
        if (level != 100.0) {
            v = std::min(255.0, v * level / 100.0);
        }
        return mix.additive ? std::min(255.0, under + v * fade) : v * fade + under * (1.0 - fade);
    };
    if (fade >= 1.0 && !mix.additive && !raw.adjusts) {
        return send(value);
    }
    for (size_t l = layer + 1; l < stack.size(); ++l) {
        if (Effect* lower = EffectAtFrame(stack[l], frame, frameMS); lower != nullptr) {
            const RawChannel lowerRaw = ReadRaw(lower, stack[l], frameMS);
            readable = readable && lowerRaw.readable;
            under = SentAt(stack, l, lower, lowerRaw, ReadMixing(lower, frameMS), frame, frameMS, readable);
            break;
        }
    }
    return send(value);
}

// The samples worth keeping so that straight lines between them stay within
// `tolerance` of the rest (Douglas-Peucker, measured in value).
std::vector<size_t> KeyPoints(const std::vector<double>& v, double tolerance) {
    std::vector<bool> keep(v.size(), false);
    keep.front() = keep.back() = true;
    std::vector<std::pair<size_t, size_t>> spans{ { 0, v.size() - 1 } };
    while (!spans.empty()) {
        const auto [a, b] = spans.back();
        spans.pop_back();
        double worst = tolerance;
        size_t at = 0;
        for (size_t i = a + 1; i < b; ++i) {
            const double line = v[a] + (v[b] - v[a]) * (double)(i - a) / (double)(b - a);
            if (std::abs(v[i] - line) > worst) {
                worst = std::abs(v[i] - line);
                at = i;
            }
        }
        if (at != 0) {
            keep[at] = true;
            spans.emplace_back(a, at);
            spans.emplace_back(at, b);
        }
    }
    std::vector<size_t> points;
    for (size_t i = 0; i < v.size(); ++i) {
        if (keep[i]) {
            points.push_back(i);
        }
    }
    return points;
}

// The same type of curve in degrees, or empty for a type whose shape doesn't
// survive being scaled and moved.
std::string SameTypeCurve(ValueCurve& c, double scale, double offset) {
    const std::string type = c.GetType();
    std::array<double, 4> p{ c.GetParameter1(), c.GetParameter2(), c.GetParameter3(), c.GetParameter4() };
    int levels = 0; // how many of the first parameters are values rather than counts
    if (type == "Flat") {
        levels = 1;
    } else if (type == "Ramp" || type == "Saw Tooth" || type == "Square" || type == "Ramp Up/Down Hold") {
        levels = 2;
    } else if (type == "Ramp Up/Down") {
        levels = 3;
    } else if (type != "Sine") {
        return {};
    }
    if (c.GetWrap()) {
        return {};
    }
    if (type == "Sine") {
        // y = (P4 - 50) / 50 + sin(...) * P2 / 200 + 0.5, with P2 and P4 as percentages of the range
        const double k = scale * 255.0 * 10.0 / (POSITION_MAX - POSITION_MIN);
        const double shift = (10.0 * offset - POSITION_MIN) / (POSITION_MAX - POSITION_MIN);
        const double size = std::max(1.0, p[1] / 255.0 * 100.0);
        const double center = p[3] / 255.0 * 100.0;
        const double newCenter = 50.0 * (k * ((center - 50.0) / 50.0 + 0.5) + shift - 0.5) + 50.0;
        if (k < 0.0) {
            p[0] = std::fmod(p[0] + 50.0, 100.0);
        }
        p[1] = std::abs(k) * size * 36.0 + POSITION_MIN;
        p[3] = newCenter * 36.0 + POSITION_MIN;
    } else {
        for (int i = 0; i < levels; ++i) {
            p[i] = 10.0 * (scale * p[i] + offset);
        }
    }
    std::string text = "Type=" + type + "|Min=-1800.00|Max=1800.00|";
    for (int i = 0; i < 4; ++i) {
        if (std::abs(p[i]) >= 0.005) {
            text += fmt::format("P{}={:.2f}|", i + 1, p[i]);
        }
    }
    if (c.GetTimeOffset() != 0) {
        text += fmt::format("TO={}|", c.GetTimeOffset());
    }
    return text + "RV=TRUE|";
}

bool Matches(const std::string& curveText, const std::vector<double>& degrees) {
    ValueCurve vc(curveText);
    vc.SetLimits((float)POSITION_MIN, (float)POSITION_MAX);
    vc.SetDivisor(10.0f);
    for (size_t i = 0; i < degrees.size(); ++i) {
        if (std::abs(vc.GetOutputValueAtDivided((float)SampleX(i), 0, 1000) - degrees[i]) > CURVE_TOLERANCE) {
            return false;
        }
    }
    return true;
}

// The positions the axis can reach without a break. Past the end of its DMX
// range a head is sent a full turn over when that is inside the range
// (DmxMotor::ConvertPostoCmd). Those positions are a stretch of their own:
// moving from one stretch into another swings the head a full turn.
struct Stretch {
    double low = 0.0;
    double high = 0.0;
    [[nodiscard]] double Miss(double degrees) const { return std::max({ 0.0, low - degrees, degrees - high }); }
};

Stretch FindStretch(const Axis& axis, const std::vector<double>& degrees) {
    const double turn = 360.0 / axis.range;
    std::vector<Stretch> stretches;
    auto add = [&](double from, double to, double margin) {
        const double a = axis.DegreesAt(from);
        const double b = axis.DegreesAt(to);
        Stretch s{ std::max(axis.minDegrees, std::min(a, b) + margin), std::min(axis.maxDegrees, std::max(a, b) - margin) };
        if (margin == 0.0 || s.high - s.low > 1.0) {
            stretches.push_back(s);
        }
    };
    add(0.0, 1.0, 0.0);
    add(-turn, std::min(0.0, 1.0 - turn), 0.1);
    add(std::max(1.0, turn), 1.0 + turn, 0.1);
    auto miss = [&](const Stretch& s) {
        double worst = 0.0;
        for (double d : degrees) {
            worst = std::max(worst, s.Miss(d));
        }
        return worst;
    };
    return *std::min_element(stretches.begin(), stretches.end(), [&](const Stretch& a, const Stretch& b) { return miss(a) < miss(b); });
}

std::vector<double> Degrees(const Signal& signal, double scale, double offset) {
    std::vector<double> degrees;
    degrees.reserve(signal.values.size());
    for (double v : signal.values) {
        degrees.push_back(scale * v + offset);
    }
    return degrees;
}

std::vector<double> SentDegrees(const Signal& signal, double scale, double offset, const Axis& axis, bool clamp) {
    std::vector<double> degrees = Degrees(signal, scale, offset);
    if (clamp) {
        const Stretch s = FindStretch(axis, degrees);
        for (double& d : degrees) {
            d = std::clamp(d, s.low, s.high);
        }
    }
    return degrees;
}

} // namespace

bool IsMixed(Effect* effect, int frameMS) {
    return !ReadMixing(effect, frameMS).Plain();
}

// What a node of this string type sends for a color.
double NodeLevel(const xlColor& c, const std::string& stringType) {
    if (stringType == "Single Color Red") {
        return c.red;
    }
    if (stringType == "Single Color Green") {
        return c.green;
    }
    if (stringType == "Single Color Blue") {
        return c.blue;
    }
    if (stringType == "Single Color White") {
        return std::min({ c.red, c.green, c.blue });
    }
    return std::max({ c.red, c.green, c.blue });
}

double RunPosition(double x, int frames, double cycles) {
    const double through = std::clamp(x, 0.0, 1.0);
    if (cycles == 1.0) {
        return through;
    }
    // As RenderBuffer::GetEffectTimeIntervalPosition counts them.
    const double each = frames / cycles;
    return each > 1.0 ? std::min(1.0, std::fmod(through * (frames - 1) + 1e-6, each) / (each - 1.0)) : 0.0;
}

std::optional<Signal> ReadSignal(const LayerStack& stack, size_t layer, Effect* effect, int channel, int frameMS) {
    if (channel <= 0) {
        return Signal();
    }
    ChannelStack rows;
    for (EffectLayer* l : stack) {
        rows.push_back({ l, channel, {} });
    }
    return ReadSpan(rows, layer, effect, effect->GetStartTimeMS(), effect->GetEndTimeMS(), frameMS);
}

std::optional<Signal> ReadSpan(const ChannelStack& stack, size_t layer, Effect* effect, int startMS, int endMS, int frameMS) {
    const RawChannel raw = ReadRaw(effect, stack[layer], frameMS);
    if (!raw.readable) {
        return std::nullopt;
    }
    Signal signal;
    const Mixing mix = ReadMixing(effect, frameMS);
    const bool whole = startMS == effect->GetStartTimeMS() && endMS == effect->GetEndTimeMS();
    if (mix.Plain() && raw.IsFixed()) {
        signal.values = { raw.At(0.0, effect) };
        return signal;
    }
    signal.values.resize(SAMPLES);
    const bool smooth = mix.Plain() && !raw.adjusts && raw.cycles == 1.0;
    if (smooth && whole) {
        signal.curve = raw.curve;
        signal.inverted = raw.inverted;
        for (size_t i = 0; i < SAMPLES; ++i) {
            signal.values[i] = raw.At(SampleX(i), effect);
        }
        return signal;
    }
    bool readable = true;
    const int first = startMS / frameMS;
    const int last = std::max(first, (endMS - 1) / frameMS);
    for (size_t i = 0; i < SAMPLES; ++i) {
        const double frame = first + SampleX(i) * (last - first);
        signal.values[i] = SentAt(stack, layer, effect, raw, mix, smooth ? frame : std::round(frame), frameMS, readable);
    }
    if (!readable) {
        return std::nullopt;
    }
    const auto [low, high] = std::minmax_element(signal.values.begin(), signal.values.end());
    if (*high - *low < 1e-6) {
        signal.values.resize(1);
    }
    return signal;
}

std::vector<Aim> FindAims(const Head& source, const Head& head) {
    // A source tilt that runs the other way is the same beam from the far side.
    const double panZero = source.panLine.zero + ((source.tiltLine.slope > 0) != (head.tiltLine.slope > 0) ? 180.0 : 0.0);
    // Start from the full turn that puts the middle of the source's pan nearest the middle of the head's.
    const double middle = panZero + source.panLine.slope * 0.5 - head.panLine.At(0.5);
    const AxisLine pan{ panZero - 360.0 * std::floor(middle / 360.0 + 0.5), source.panLine.slope };
    const double tiltSlope = std::copysign(std::abs(source.tiltLine.slope), head.tiltLine.slope);
    const AxisLine tilt{ head.tiltLine.At(0.5) - tiltSlope * 0.5, tiltSlope };

    std::vector<Aim> aims;
    for (int solution : { 1, 2 }) {
        for (int panTurn : { 0, -1, 1, -2, 2 }) {
            for (int tiltTurn : { 0, -1, 1 }) {
                auto panAt = [&](double dmx) {
                    const double angle = pan.At(dmx / 255.0) + (solution == 2 ? 180.0 : 0.0) + 360.0 * panTurn;
                    return head.pan.DegreesAt((angle - head.panLine.zero) / head.panLine.slope);
                };
                auto tiltAt = [&](double dmx) {
                    const double angle = tilt.At(dmx / 255.0);
                    return head.tilt.DegreesAt(((solution == 2 ? 180.0 - angle : angle) + 360.0 * tiltTurn - head.tiltLine.zero) / head.tiltLine.slope);
                };
                aims.push_back({ solution, (panAt(255.0) - panAt(0.0)) / 255.0, panAt(0.0), (tiltAt(255.0) - tiltAt(0.0)) / 255.0, tiltAt(0.0) });
            }
        }
    }
    return aims;
}

bool Fits(const Move& move, const Aim& aim, const Head& head) {
    auto axisFits = [](const Signal& signal, double scale, double offset, const Axis& axis) {
        const double turn = 360.0 / axis.range;
        std::optional<int> stretch;
        for (double v : signal.values) {
            const double degrees = scale * v + offset;
            if (degrees < axis.minDegrees - 1e-6 || degrees > axis.maxDegrees + 1e-6) {
                return false;
            }
            const double f = axis.FractionAt(degrees);
            int s = 0;
            if (f < -1e-6) {
                if (f + turn >= 1.0) {
                    return false;
                }
                s = 1;
            } else if (f > 1.0 + 1e-6) {
                if (f - turn < 0.0) {
                    return false;
                }
                s = -1;
            }
            if (stretch.value_or(s) != s) {
                return false;
            }
            stretch = s;
        }
        return true;
    };
    return axisFits(move.pan, aim.panScale, aim.panOffset, head.pan) && axisFits(move.tilt, aim.tiltScale, aim.tiltOffset, head.tilt);
}

double Overshoot(const Move& move, const Aim& aim, const Head& head) {
    double worst = 0.0;
    auto axis = [&worst](const Signal& signal, double scale, double offset, const Axis& a) {
        const std::vector<double> degrees = Degrees(signal, scale, offset);
        const Stretch s = FindStretch(a, degrees);
        for (double d : degrees) {
            worst = std::max(worst, s.Miss(d));
        }
    };
    axis(move.pan, aim.panScale, aim.panOffset, head.pan);
    axis(move.tilt, aim.tiltScale, aim.tiltOffset, head.tilt);
    return worst;
}

std::string AxisCommand(const char* name, const Signal& signal, double scale, double offset, const Axis& axis, bool clamp) {
    const std::vector<double> degrees = SentDegrees(signal, scale, offset, axis, clamp);
    const auto [low, high] = std::minmax_element(degrees.begin(), degrees.end());
    if (*high - *low < 0.05) {
        return fmt::format("{}: {:.1f}", name, degrees.front() + 0.0);
    }
    const std::string start = fmt::format("Active=TRUE|Id=ID_VALUECURVE_MH{}|", name);
    if (!clamp && signal.curve != nullptr) {
        const std::string same = signal.inverted ? SameTypeCurve(*signal.curve, -scale, offset + 255.0 * scale) : SameTypeCurve(*signal.curve, scale, offset);
        if (!same.empty() && Matches(start + same, degrees)) {
            return fmt::format("{} VC: {}{}", name, start, same);
        }
    }
    std::string points;
    for (size_t i : KeyPoints(degrees, POINT_TOLERANCE)) {
        // '@' because ';' ends a Moving Head command
        points += fmt::format("{}{:.3f}:{:.4f}", points.empty() ? "" : "@", SampleX(i), (10.0 * degrees[i] - POSITION_MIN) / (POSITION_MAX - POSITION_MIN));
    }
    return fmt::format("{} VC: {}Type=Custom|Min=-1800.00|Max=1800.00|RV=TRUE|Values={}|", name, start, points);
}

double StartDegrees(const Signal& signal, double scale, double offset, const Axis& axis, bool clamp) {
    return SentDegrees(signal, scale, offset, axis, clamp).front();
}

std::string PointList(const std::vector<double>& values) {
    if (values.size() == 1) {
        return fmt::format("0.0,{0:.4f},1.0,{0:.4f}", values[0]);
    }
    std::string text;
    for (size_t i : KeyPoints(values, 0.4 / 255.0)) {
        text += fmt::format("{}{:.3f},{:.4f}", text.empty() ? "" : ",", SampleX(i), values[i]);
    }
    return text;
}

Direction BeamDirection(double panDegrees, double tiltDegrees) {
    const double p = panDegrees * std::numbers::pi / 180.0;
    const double t = tiltDegrees * std::numbers::pi / 180.0;
    return { std::cos(t) * std::cos(p), std::sin(t), -std::cos(t) * std::sin(p) };
}

Position Facing(const Head& head, double angle, double up) {
    Position best;
    double least = std::numeric_limits<double>::max();
    for (int turn = -2; turn <= 2; ++turn) {
        for (bool over : { false, true }) {
            const double pan = head.pan.DegreesAt((angle + (over ? 180.0 : 0.0) + 360.0 * turn - head.panLine.zero) / head.panLine.slope);
            const double tilt = head.tilt.DegreesAt(((over ? 180.0 - up : up) - head.tiltLine.zero) / head.tiltLine.slope);
            auto beyond = [](double d, const Axis& a) {
                const double f = a.FractionAt(d);
                return std::max({ 0.0, a.minDegrees - d, d - a.maxDegrees, -f * a.range, (f - 1.0) * a.range });
            };
            const double cost = (beyond(pan, head.pan) + beyond(tilt, head.tilt)) * 1000.0 + std::abs(pan) + (over ? 0.5 : 0.0);
            if (cost < least) {
                least = cost;
                best.pan = std::clamp(pan, head.pan.minDegrees, head.pan.maxDegrees);
                best.tilt = std::clamp(tilt, head.tilt.minDegrees, head.tilt.maxDegrees);
            }
        }
    }
    return best;
}

}
