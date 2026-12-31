#include <catch2/catch_test_macros.hpp>

#include "utils/SequencerMouse.h"

using SequencerMouse::CmdWheelZoom;
using SequencerMouse::Scroll;
using SequencerMouse::ShiftWheelScroll;
using SequencerMouse::Zoom;

namespace {
    constexpr bool MACOS = true;
    constexpr bool OTHERS = false;
    constexpr bool SIDEWAYS = true;
}

TEST_CASE("Shift and the wheel scroll the timeline right when the wheel turns down", "[sequencer_mouse]") {
    CHECK(ShiftWheelScroll(-120, !SIDEWAYS, OTHERS) == Scroll::Right);
    CHECK(ShiftWheelScroll(120, !SIDEWAYS, OTHERS) == Scroll::Left);
    // With Shift held macOS sends -10 down as a sideways turn, and wxWidgets makes 10 of it.
    CHECK(ShiftWheelScroll(10, SIDEWAYS, MACOS) == Scroll::Right);
    CHECK(ShiftWheelScroll(-10, SIDEWAYS, MACOS) == Scroll::Left);
}

TEST_CASE("Shift and an up or down turn on macOS go the same way as elsewhere", "[sequencer_mouse]") {
    CHECK(ShiftWheelScroll(-10, !SIDEWAYS, MACOS) == Scroll::Right);
    CHECK(ShiftWheelScroll(10, !SIDEWAYS, MACOS) == Scroll::Left);
}

TEST_CASE("The end of a swipe on macOS does not scroll the timeline", "[sequencer_mouse]") {
    CHECK(ShiftWheelScroll(0, SIDEWAYS, MACOS) == Scroll::None);
    CHECK(ShiftWheelScroll(0, !SIDEWAYS, MACOS) == Scroll::None);
}

TEST_CASE("Shift and the wheel are unchanged on Windows and Linux", "[sequencer_mouse]") {
    for (const bool sideways : { false, true }) {
        for (int rotation = -240; rotation <= 240; ++rotation) {
            CHECK(ShiftWheelScroll(rotation, sideways, OTHERS) == (rotation < 0 ? Scroll::Right : Scroll::Left));
        }
    }
}

TEST_CASE("Ctrl or Cmd and the wheel zoom out when the wheel turns down", "[sequencer_mouse]") {
    for (const bool macOS : { MACOS, OTHERS }) {
        for (int rotation = 1; rotation <= 240; ++rotation) {
            CHECK(CmdWheelZoom(-rotation, macOS) == Zoom::Out);
            CHECK(CmdWheelZoom(rotation, macOS) == Zoom::In);
        }
    }
    CHECK(CmdWheelZoom(0, OTHERS) == Zoom::In); // as it always was
}

TEST_CASE("The end of a swipe with Cmd on macOS does not zoom", "[sequencer_mouse]") {
    CHECK(CmdWheelZoom(0, MACOS) == Zoom::None);
}
