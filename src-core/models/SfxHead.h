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

#include <cstdint>
#include <functional>

#include "../utils/Color.h"

// What the SFX effect needs from a model: its heads (a fountain's nozzles, a
// flame unit's heads, ...), what each can do and must not be asked to do, and
// how to turn one command into the head's channel values. The effect knows
// nothing else about the model.

// Limits on the runs of something that is on or off. 0 turns a limit off.
struct SfxRunLimits {
    int minOnMs = 0;    // a run is held on at least this long
    int maxOnMs = 0;    // and cut off after this long
    int minCycleMs = 0; // from one start to the next
    int minOffMs = 0;   // from one end to the next start
    int restMs = 0;     // the rest after a run that was cut; 0: as long as it ran
    // On for no more than dutyMaxOnMs in any dutyWindowMs; 0: no limit.
    int dutyWindowMs = 0;
    int dutyMaxOnMs = 0;
};

struct SfxHeadInfo {
    // The output takes a level; otherwise it is only on or off.
    bool variable = true;
    // A machine that fires (flame, sparks, CO2): no idle level, and random
    // patterns only when asked for.
    bool fire = false;
    // A valve that switches the output while the level holds (a fountain's).
    bool hasValve = false;
    bool hasLights = false;
    // The light is the output (a light bar's cell): the colour comes at full
    // brightness and the model dims it to the level.
    bool lightOutput = false;
    // A strobe that takes a rate.
    bool hasStrobe = false;
    // The fastest the strobe may be asked to flash, a second; 0: no limit.
    float strobeMaxHz = 0.0f;
    bool hasPan = false;
    bool hasTilt = false;
    // From a command to the output being there (pump rise, ignition), ms.
    int leadMs = 0;
    // The head's full output, m.
    float maxHeightM = 0.0f;
    // How long water leaving at full output is in the air, ms; 0 for a head
    // whose output does not fly.
    int flightMs = 0;
    // Limits on the output's runs (any level above 0), and on the valve's.
    SfxRunLimits output;
    SfxRunLimits valve;
    // The longest every head of the model may run at once, ms; 0: no limit.
    int allOnMaxMs = 0;
    // Without a valve: the shortest time the output should stay off before
    // it starts again, ms (a pump); the effect idles it instead.
    int minRestartMs = 0;
    // Where the head is in its model, m.
    float mx = 0.0f;
    float mz = 0.0f;
    // Where the head is in the layout (world units).
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct SfxHeadCommand {
    // 0..1 of the head's full output, through the model's calibration.
    float level = 0.0f;
    // The valve is open (models with one).
    bool valve = false;
    // The effect is running: a machine with an arm / safety channel that
    // follows the fire stays armed between shots.
    bool armed = true;
    // Write the lights.
    bool lights = false;
    xlColor color = xlBLACK;
    // 0..1 across the pan / tilt range. Not aimed: the model's own fixed aim.
    bool aimed = false;
    float pan = 0.5f;
    float tilt = 0.5f;
    // Flashes a second; 0 leaves the strobe open.
    float strobeHz = 0.0f;
    // The fastest any head of the model is asked to flash this frame, for a
    // strobe the heads share.
    float sharedStrobeHz = 0.0f;
};

// Sets 0-based channel `ch` of the model to `value`.
using SfxChannelSetter = std::function<void(int ch, uint8_t value)>;
