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

// Decisions about the mouse in the sequencer, kept free of any UI so they can be tested.
namespace SequencerMouse {
    enum class Scroll { None, Left, Right };
    enum class Zoom { None, In, Out };

#ifdef __APPLE__
    inline constexpr bool IS_MACOS = true;
#else
    inline constexpr bool IS_MACOS = false;
#endif

    // Which way the timeline goes when the wheel turns with Shift held. macOS makes a sideways
    // turn of it, where wxWidgets counts right as positive, while down is negative. A swipe there
    // also ends with an event that has no rotation, and a slow one has some on the way.
    inline Scroll ShiftWheelScroll(int rotation, bool sideways, bool macOS = IS_MACOS) {
        if (macOS && rotation == 0) {
            return Scroll::None;
        }
        const bool right = macOS && sideways ? rotation > 0 : rotation < 0;
        return right ? Scroll::Right : Scroll::Left;
    }

    // Which way the timeline zooms when the wheel turns with Ctrl (Cmd on macOS) held.
    inline Zoom CmdWheelZoom(int rotation, bool macOS = IS_MACOS) {
        if (macOS && rotation == 0) {
            return Zoom::None;
        }
        return rotation < 0 ? Zoom::Out : Zoom::In;
    }
}
