/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxMovingHeadConverter.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>
#include <spdlog/fmt/fmt.h>

#include "../effects/DMXEffect.h"
#include "../effects/MovingHeadEffect.h"
#include "../models/DMX/DmxColorAbility.h"
#include "../models/DMX/DmxDimmerAbility.h"
#include "../models/DMX/DmxMotor.h"
#include "../models/DMX/DmxMovingHeadComm.h"
#include "../models/DMX/DmxShutterAbility.h"
#include "../render/Effect.h"
#include "../render/EffectLayer.h"
#include "../render/ValueCurve.h"
#include "../utils/Color.h"
#include "../utils/string_utils.h"
#include "../utils/UtilClasses.h"

namespace
{
    // Resolution used to sample the donor effect's decoded real-world value (pan/tilt
    // degrees, HSV color, shutter state) across its timeline. A plain Custom-type
    // ValueCurve/HSV-list built from these samples captures whatever shape the donor's
    // channel(s) actually produced - single slider, ramp, or two independently
    // animated coarse+fine channels combined - without needing to classify the shape.
    constexpr int MH_SAMPLE_COUNT = 50;
    constexpr float MH_DEG_MIN = (float)MOVING_HEAD_MIN / MOVING_HEAD_DIVISOR;
    constexpr float MH_DEG_MAX = (float)MOVING_HEAD_MAX / MOVING_HEAD_DIVISOR;

    float SampleOffset(int i)
    {
        return (MH_SAMPLE_COUNT <= 1) ? 0.0f : (float)i / (float)(MH_SAMPLE_COUNT - 1);
    }

    // Raw 0-65535 channel value exactly as DmxModel::GetChannelValue(coarse, fine)
    // combines it at render time - msb<<8 with lsb=0 when there's no fine channel.
    int CombineChannelValue(DMXEffect& probe, const SettingsMap& settings, int coarseChan, int fineChan, float offset, long startMS, long endMS)
    {
        if (coarseChan <= 0) return 0;
        int const msb = probe.GetChannelValueAt(settings, coarseChan, offset, startMS, endMS);
        int const lsb = (fineChan > 0) ? probe.GetChannelValueAt(settings, fineChan, offset, startMS, endMS) : 0;
        return (msb << 8) | lsb;
    }

    bool AllApproxEqual(const std::vector<float>& values, float eps)
    {
        return std::all_of(values.begin(), values.end(), [&](float v) { return std::fabs(v - values.front()) <= eps; });
    }

    // Static "Name: value" when the decoded samples barely move, else a Custom-type
    // "Name VC: <curve>" built point-by-point from the real-degree samples - the same
    // from-scratch-curve pattern MovingHeadEffect::CalculateDimmer/
    // CalculateColorWheelShutter use, not a scale/offset of the donor's original curve
    // (that would mix the donor's 0-255 domain with the degrees domain incorrectly).
    std::string BuildPanTiltToken(const std::string& name, const std::vector<float>& samplesDeg)
    {
        if (AllApproxEqual(samplesDeg, 0.05f)) {
            return fmt::format("{}: {:.1f}", name, samplesDeg.front());
        }
        ValueCurve vc;
        for (size_t i = 0; i < samplesDeg.size(); ++i) {
            float const offset = SampleOffset((int)i);
            float const normalized = (samplesDeg[i] - MH_DEG_MIN) / (MH_DEG_MAX - MH_DEG_MIN);
            vc.SetValueAt(offset, normalized, true);
        }
        vc.SetType("Custom");
        vc.SetLimits(MOVING_HEAD_MIN, MOVING_HEAD_MAX);
        vc.SetDivisor(MOVING_HEAD_DIVISOR);
        vc.SetActive(true);
        // A Custom curve's Serialise() uses ';' between points, which would collide
        // with the '|'-free but ';'-separated mh_settings token list (matches
        // MovingHeadPanel::AddValueCurve's escaping, undone on read by
        // RenderMovingHead's '@'->';' replace before ValueCurve deserialisation).
        std::string vcText = vc.Serialise();
        std::replace(vcText.begin(), vcText.end(), ';', '@');
        return fmt::format("{} VC: {}", name, vcText);
    }

    bool DecodeMotor(const char* label, DmxMotor* motor, DMXEffect& probe, const SettingsMap& settings,
                      long startMS, long endMS, std::vector<std::string>& tokens)
    {
        if (motor == nullptr || motor->GetChannelCoarse() <= 0) {
            return false;
        }
        std::vector<float> samples;
        samples.reserve(MH_SAMPLE_COUNT);
        for (int i = 0; i < MH_SAMPLE_COUNT; ++i) {
            int const raw = CombineChannelValue(probe, settings, motor->GetChannelCoarse(), motor->GetChannelFine(), SampleOffset(i), startMS, endMS);
            // Matches the encode side's sign convention (RenderMovingHead calls
            // motor->ConvertPostoCmd(-pan_pos)/(-tilt_pos)), so decode must undo it.
            samples.push_back(-1.0f * motor->GetPosition(raw));
        }
        tokens.emplace_back(BuildPanTiltToken(label, samples));
        return true;
    }

    void DecodeColor(const DmxMovingHeadComm* donorModel, DMXEffect& probe, const SettingsMap& settings,
                      long startMS, long endMS, std::vector<std::string>& tokens)
    {
        if (!donorModel->HasColorAbility()) return;
        DmxColorAbility* colorAbility = donorModel->GetColorAbility();

        std::vector<HSVValue> samples;
        samples.reserve(MH_SAMPLE_COUNT);
        for (int i = 0; i < MH_SAMPLE_COUNT; ++i) {
            float const offset = SampleOffset(i);
            xlColorVector pixelVector(DMX_CHANNELS);
            for (int c = 0; c < DMX_CHANNELS; ++c) {
                pixelVector[c].red = (uint8_t)probe.GetChannelValueAt(settings, c + 1, offset, startMS, endMS);
            }
            samples.emplace_back(colorAbility->GetColorPixels(pixelVector).asHSV());
        }

        bool const constant = std::all_of(samples.begin(), samples.end(), [&](HSVValue const& v) {
            return std::fabs(v.hue - samples.front().hue) <= 0.01f &&
                   std::fabs(v.saturation - samples.front().saturation) <= 0.01f &&
                   std::fabs(v.value - samples.front().value) <= 0.01f;
        });

        std::vector<std::string> flat;
        auto pushTriple = [&flat](HSVValue const& v) {
            flat.push_back(fmt::format("{:.4f}", v.hue));
            flat.push_back(fmt::format("{:.4f}", v.saturation));
            flat.push_back(fmt::format("{:.4f}", v.value));
        };
        if (constant) {
            pushTriple(samples.front());
        } else {
            for (auto const& s : samples) pushTriple(s);
        }

        std::string const tokenName = (colorAbility->GetColorType() == DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_WHEEL) ? "Wheel" : "Color";
        tokens.emplace_back(tokenName + ": " + Join(flat, ","));
    }

    void DecodeShutter(const DmxMovingHeadComm* donorModel, DMXEffect& probe, const SettingsMap& settings,
                        long startMS, long endMS, std::vector<std::string>& tokens, std::vector<std::string>& warnings)
    {
        if (!donorModel->HasShutterAbility()) return;
        DmxShutterAbility* shutter = donorModel->GetShutterAbility();
        int const chan = shutter->GetShutterChannel();
        if (chan <= 0) return;

        bool anyOpen = false;
        bool anyClosed = false;
        for (int i = 0; i < MH_SAMPLE_COUNT; ++i) {
            int const raw = probe.GetChannelValueAt(settings, chan, SampleOffset(i), startMS, endMS);
            if (raw >= shutter->GetShutterThreshold()) anyOpen = true;
            else anyClosed = true;
        }
        if (anyOpen && anyClosed) {
            warnings.push_back("The donor's shutter channel changes during the effect; Moving Head's Shutter "
                                "setting can't vary over time, so it was approximated as open for the whole effect.");
        }
        if (anyOpen) {
            tokens.emplace_back("Shutter: 1");
        }
    }
}

namespace DmxMovingHeadConverter
{
    DmxMhConversionResult ConvertDmxEffectToMovingHead(Effect* donorEffect, const DmxMovingHeadComm* donorModel)
    {
        DmxMhConversionResult result;
        if (donorEffect == nullptr || donorModel == nullptr) {
            result.warnings.push_back("No donor effect or donor model was supplied.");
            return result;
        }

        // DMXEffect::GetChannelValueAt (like DMXEffect::Render itself) looks up
        // unprefixed "SLIDER_"/"VALUECURVE_"/"TEXTCTRL_"/"CHECKBOX_INV" keys - the
        // render engine only ever hands it a prefix-stripped copy of the effect's
        // settings (Effect::CopySettingsMap(..., true), see RenderEngine.cpp's
        // loadSettingsMap). GetSettings() itself still has the real "E_..." keys,
        // so strip here the same way or every lookup below silently misses.
        SettingsMap settings;
        donorEffect->CopySettingsMap(settings, true);
        return ConvertDmxEffectToMovingHead(settings, donorEffect->GetStartTimeMS(), donorEffect->GetEndTimeMS(), donorModel);
    }

    DmxMhConversionResult ConvertDmxEffectToMovingHead(const SettingsMap& settings, long startMS, long endMS, const DmxMovingHeadComm* donorModel)
    {
        DmxMhConversionResult result;
        if (donorModel == nullptr) {
            result.warnings.push_back("No donor model was supplied.");
            return result;
        }

        // Unregistered, throwaway instance purely to reach the channel-decode logic
        // DMXEffect::Render() already has - its constructor only stores id/name/icons.
        DMXEffect probe(-1);

        std::vector<std::string> tokens;

        bool const havePan = DecodeMotor("Pan", donorModel->GetPanMotor(), probe, settings, startMS, endMS, tokens);
        bool const haveTilt = DecodeMotor("Tilt", donorModel->GetTiltMotor(), probe, settings, startMS, endMS, tokens);
        if (!havePan && !haveTilt) {
            result.warnings.push_back("The donor model has no configured pan/tilt channels; position was not converted.");
        }

        DecodeColor(donorModel, probe, settings, startMS, endMS, tokens);
        DecodeShutter(donorModel, probe, settings, startMS, endMS, tokens, result.warnings);

        if (donorModel->HasDimmerAbility() && donorModel->GetDimmerAbility()->GetDimmerChannel() > 0) {
            result.warnings.push_back("The donor model has a Dimmer channel; dimmer conversion isn't supported yet and was skipped.");
        }

        if (!tokens.empty()) {
            result.mhSettings = Join(tokens, ";");
        } else {
            result.warnings.push_back("Nothing on the donor model could be decoded - no Moving Head effect was produced.");
        }
        return result;
    }

    std::optional<std::pair<std::string, int>> ParseChannelAlias(const std::string& stringAttr)
    {
        if (stringAttr.size() < 2) return std::nullopt;
        // Only "@Name:N" means "channel N of Name's own block" (Model::GetNumberFromChannelString:
        // GetFirstChannel() + N) - the semantics this parse exists to recover. "<Name:N"/">Name:N"
        // chain off Name's LAST channel instead (GetLastChannel() + N + 1), for sequencing whole
        // models' start channels in the patch panel; N there isn't an ability-channel index at all,
        // so treating it the same way would silently compute the wrong channel. Not seen in the
        // field for this wiring pattern, so deliberately unsupported rather than guessed at.
        if (stringAttr[0] != '@') return std::nullopt;

        auto const colon = stringAttr.find(':');
        if (colon == std::string::npos || colon <= 1) return std::nullopt;

        std::string const name = Trim(stringAttr.substr(1, colon - 1));
        std::string const chanStr = Trim(stringAttr.substr(colon + 1));
        if (name.empty() || chanStr.empty()) return std::nullopt;

        char* end = nullptr;
        long const chan = std::strtol(chanStr.c_str(), &end, 10);
        if (end == chanStr.c_str() || chan <= 0) return std::nullopt;

        return std::make_pair(name, (int)chan);
    }

    std::vector<DmxMhWindowResult> ConvertProxyChannelsToMovingHead(const std::vector<DmxProxyChannelTrack>& tracks, const DmxMovingHeadComm* donorModel)
    {
        std::vector<DmxMhWindowResult> out;
        if (donorModel == nullptr) return out;

        // Union of every track's own effect boundaries - the finest time resolution the
        // donor's per-channel layers actually carry.
        std::set<long> breakpoints;
        for (auto const& t : tracks) {
            if (t.layer == nullptr) continue;
            for (Effect* e : t.layer->GetEffects()) {
                breakpoints.insert(e->GetStartTimeMS());
                breakpoints.insert(e->GetEndTimeMS());
            }
        }
        if (breakpoints.size() < 2) return out;

        DMXEffect probe(-1);
        std::vector<long> const bp(breakpoints.begin(), breakpoints.end());
        // Per-track last decoded value, so a track with no active effect at a window
        // holds whatever it was last commanded to rather than resetting to 0 - a real
        // DMX fixture holds its last value, it doesn't snap back the instant the donor
        // stops animating that channel. Only 0 before a track's first effect, same as
        // an untouched slider on a real donor DMXEffect.
        std::vector<int> lastValue(tracks.size(), 0);
        for (size_t i = 0; i + 1 < bp.size(); ++i) {
            long const winStart = bp[i];
            long const winEnd = bp[i + 1];
            if (winEnd <= winStart) continue;

            SettingsMap winSettings;
            bool any = false;
            for (size_t ti = 0; ti < tracks.size(); ++ti) {
                auto const& t = tracks[ti];
                if (t.layer == nullptr || t.dmxChannel <= 0) continue;

                Effect* active = nullptr;
                for (Effect* e : t.layer->GetEffects()) {
                    if (e->GetStartTimeMS() <= winStart && winStart < e->GetEndTimeMS()) {
                        active = e;
                        break;
                    }
                }

                int value = lastValue[ti];
                if (active != nullptr) {
                    SettingsMap effSettings;
                    active->CopySettingsMap(effSettings, true);
                    long const effStart = active->GetStartTimeMS();
                    long const effEnd = active->GetEndTimeMS();
                    float const offset = (effEnd > effStart) ? (float)(winStart - effStart) / (float)(effEnd - effStart) : 0.0f;
                    value = probe.GetChannelValueAt(effSettings, 1, offset, effStart, effEnd);
                    lastValue[ti] = value;
                }
                winSettings["SLIDER_DMX" + std::to_string(t.dmxChannel)] = std::to_string(value);
                any = true;
            }
            if (!any) continue;

            DmxMhWindowResult wr;
            wr.startMS = winStart;
            wr.endMS = winEnd;
            wr.result = ConvertDmxEffectToMovingHead(winSettings, winStart, winEnd, donorModel);
            out.push_back(std::move(wr));
        }
        return out;
    }
}
