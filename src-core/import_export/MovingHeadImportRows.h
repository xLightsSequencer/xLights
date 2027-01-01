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

// Writing the converted moves to rows: one row for a group of the user's heads,
// or one for each head.

#include <array>
#include <string>
#include <vector>

#include "MovingHeadImportAim.h"
#include "MovingHeadImportColor.h"

namespace MovingHeadImport {

// One move of one head, still with the values of the source.
struct Piece {
    int startMS = 0;
    int endMS = 0;
    std::string mixing; // the T_ settings of the source effect
    Move move;
    Aim aim;
    bool clamp = false;
    std::vector<double> dimmer; // empty when the move doesn't set it
    std::string color;          // a Wheel command, or empty
    bool shutter = false;
};

struct HeadMoves {
    const Head* head = nullptr;
    std::vector<std::vector<Piece>> layers; // top first
    std::vector<ColorEffect> colors;        // of a head that mixes its color
};

// group: the row for all of them; empty for a row each. waits: between moves a
// head goes to where its next one starts, and after the last one it faces the front.
std::vector<Row> BuildRows(std::vector<HeadMoves>& heads, const std::string& group, bool waits, int endMS, int frameMS);

// The group with all of these heads and as few others as possible, or "" when
// none will do; why says what is wrong with the closest one.
std::string PickGroup(const ScanResult& scan, const std::vector<const Head*>& heads, std::string& why);

}
