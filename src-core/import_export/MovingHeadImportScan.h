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

// Reading the source sequence's rows, shared by the scan and the conversion.

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "MovingHeadImportAim.h"

namespace MovingHeadImport {

// Every layer that reaches a source head, from its own row and its groups', top first.
LayerStack SourceStack(const ScanResult& scan, const std::string& head);

// What a stack of rows sends on one channel over the song.
class Timeline {
public:
    Timeline(const ChannelStack& rows, int frameMS);
    // nullopt where there is no effect. Full where there is one that can't be read.
    [[nodiscard]] std::optional<double> At(int ms) const;
    int unreadable = 0;
    int endMS = 0;

private:
    struct Span {
        int start;
        int end;
        std::optional<Signal> signal;
    };
    std::vector<std::vector<Span>> _layers;
    int _frameMS;
};

struct AxisMove {
    int startMS = 0;
    int endMS = 0;
    Move move;
};

struct AxisMoves {
    std::vector<AxisMove> moves; // in time order, none overlapping
    int unreadable = 0;
};

// The moves of a head whose pan or tilt has a row of its own: one for each
// stretch in which no effect starts or ends. An axis without an effect of its
// own there keeps what the head's row sends. Empty for other heads.
AxisMoves ReadAxisRows(const ScanResult& scan, const Head& head, int frameMS);

// Where a Moving Head effect of the source points a head over a part of the
// effect. False when it doesn't aim this head; no move when it follows the
// music or a timing track.
bool ReadPosition(Effect* effect, const Head& head, int startMS, int endMS, int frameMS, std::optional<Move>& move);

// The colors Moving Head effects give a source head that mixes its color, over
// its DMX effects or under them.
class EffectColors {
public:
    EffectColors(const LayerStack& stack, const Head& head, int frameMS);
    // Red, green and blue, 0..255. Only the first `layers` of the stack count.
    // nullopt where a DMX effect, or nothing, sets the color there.
    [[nodiscard]] std::optional<std::array<double, 3>> At(int ms, size_t layers) const;
    [[nodiscard]] bool Any() const { return !_layers.empty(); }
    int endMS = 0;

private:
    struct Span {
        int start;
        int end;
        double cycles;
        std::vector<std::array<double, 3>> colors; // empty for a DMX effect
    };
    std::vector<std::vector<Span>> _layers;
    int _frameMS;
};

// How bright the head is over the effect, 0..1: one value, or SAMPLES of them.
// nullopt when it can't be read (see ReadSignal). colors: of the same stack.
std::optional<std::vector<double>> ReadLight(const LayerStack& stack, size_t layer, Effect* effect, const Head& head, bool useShutter, const EffectColors& colors,
                                             int frameMS);

// The layers with effects on one node of a source row, and on all of the row;
// what is drawn on top comes first.
std::vector<EffectLayer*> NodeLayers(SequenceElements& source, const SourceRow& row, size_t node);
std::vector<EffectLayer*> WholeRowLayers(SequenceElements& source, const SourceRow& row);

}
