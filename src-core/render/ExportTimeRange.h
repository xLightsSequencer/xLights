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

// The frames of a sequence an export covers.
struct ExportFrameRange {
    int startFrame = 0;
    int frameCount = 0;
};

// Turns the optional "start" / "end" arguments (milliseconds, as the automation
// request gave them) of an export into whole frames. An empty or "null" value
// means the start / end of the sequence. A fraction of a millisecond rounds the
// start down and the end up. A range reaching past either end of
// the sequence is clamped to it. A value that isn't a number, an end at or
// before the start, or a range entirely outside the sequence is refused with a
// message in `error`. The first frame is the one playing at `start`; the last
// is the one playing just before `end`.
std::optional<ExportFrameRange> ResolveExportFrameRange(const std::string& start, const std::string& end,
                                                        int frameMS, int numFrames, std::string& error);

// An optional true / false argument of an export: "true" or "1", "false" or
// "0"; empty or "null" is false. Anything else is refused with a message in
// `error`, so a mistyped value isn't quietly taken for false.
std::optional<bool> ReadExportFlag(const std::string& value, const char* name, std::string& error);

// An optional number argument of an export, `fallback` when empty or "null".
// Anything that isn't a number from `min` to `max` is refused with a message
// in `error`.
std::optional<double> ReadExportNumber(const std::string& value, const char* name, double min, double max, double fallback, std::string& error);

// The optional "range" argument of a house preview video export: "limited"
// (the default, also for empty or "null") gives true, "full" gives false.
// Anything else is refused with a message in `error`.
std::optional<bool> ReadExportLimitedRange(const std::string& value, std::string& error);
