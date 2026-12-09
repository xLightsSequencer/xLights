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

#include <optional>
#include <string>
#include <utility>
#include <vector>

class Effect;
class NodeLayer;
class DmxMovingHeadComm;
class SettingsMap;

struct DmxMhConversionResult
{
    // Empty when nothing on the donor effect could be decoded at all.
    std::string mhSettings;
    // Human-readable, non-fatal issues: an ability the donor model doesn't have,
    // a shutter channel that changes mid-effect (Moving Head's Shutter is static),
    // a dimmer channel (not decoded in v1) - never a silent guess.
    std::vector<std::string> warnings;
};

// One head's independently-timed per-ability channel, as found in a donor sequence that
// wires DMX automation through small single-purpose "control" models (one pixel per
// physical head, e.g. "MH Pan"/"MH Tilt") that alias into the real head model's own
// channel block, rather than a single DMXEffect placed on the head model itself - a
// common vendor-conversion-tool export pattern. See DmxMovingHeadConverter::ParseChannelAlias.
struct DmxProxyChannelTrack
{
    // Absolute 1-based channel number on the donor head model - matches that model's
    // own DmxPanChannel/DmxTiltChannel/DmxRedChannel/DmxShutterChannel/etc. attribute.
    int dmxChannel = 0;
    // The per-node layer (one physical head's pixel on the control model) carrying this
    // channel's values over time. Not owned.
    NodeLayer* layer = nullptr;
};

struct DmxMhWindowResult
{
    long startMS = 0;
    long endMS = 0;
    DmxMhConversionResult result;
};

namespace DmxMovingHeadConverter
{
    // Decodes a donor "old style" DMXEffect's raw per-channel settings, using the
    // DONOR model's own pan/tilt motor, color and shutter abilities (channel layout
    // is vendor/fixture-specific - only the donor's own model definition records how
    // its channels were wired), into the settings string for a "new style"
    // MovingHeadEffect's single-fixture slot ("E_TEXTCTRL_MHn_Settings" value, minus
    // the key - the caller places it on whichever fixture slot the destination model
    // needs).
    DmxMhConversionResult ConvertDmxEffectToMovingHead(Effect* donorEffect, const DmxMovingHeadComm* donorModel);

    // Same decode, from an already prefix-stripped settings map (see
    // Effect::CopySettingsMap(..., true)) and an explicit time range, rather than a live
    // donor Effect. Used by the overload above and by ConvertProxyChannelsToMovingHead's
    // synthesized per-window settings.
    DmxMhConversionResult ConvertDmxEffectToMovingHead(const SettingsMap& settings, long startMS, long endMS, const DmxMovingHeadComm* donorModel);

    // Parses a model's StringN wiring value for the "@Name:Channel" aliasing convention
    // (see Model::GetNumberFromChannelString) used by vendor-converted shows to rig one
    // small per-ability "control" model (one pixel per physical head) instead of a single
    // multi-channel DMX effect on the real head model. Returns the referenced model name
    // and channel number, or nullopt if `stringAttr` isn't that form. Deliberately doesn't
    // accept "<Name:Channel"/">Name:Channel" - those chain off Name's LAST channel for
    // sequencing whole models' start channels, a different computation that would silently
    // produce the wrong channel number if parsed the same way.
    std::optional<std::pair<std::string, int>> ParseChannelAlias(const std::string& stringAttr);

    // Merges a head's independently-timed per-channel proxy tracks into a sequence of
    // flat windows at the union of every track's own effect boundaries, decoding each one
    // via the SettingsMap overload above. A channel with no active effect at a window
    // holds whatever value it last had - a real DMX fixture holds its last commanded
    // value rather than snapping back when the donor stops animating that channel. Only
    // 0 before a channel's first effect, the same default an untouched slider on a real
    // donor DMXEffect already has. This is a stepped approximation of whatever shape the
    // donor's own channel animation had, not a resample of it.
    std::vector<DmxMhWindowResult> ConvertProxyChannelsToMovingHead(const std::vector<DmxProxyChannelTrack>& tracks, const DmxMovingHeadComm* donorModel);
}
