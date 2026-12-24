#include <catch2/catch_test_macros.hpp>

#include "utils/MCUControlSurface.h"

#include <algorithm>
#include <cstdint>
#include <vector>

using namespace mcu;

using Message = std::vector<uint8_t>;

static std::vector<Action> Send(ControlSurface& surface, const Message& msg) {
    return surface.ProcessMessage(msg.data(), msg.size());
}

static std::vector<Action> Press(ControlSurface& surface, Button b) {
    return Send(surface, { 0x90, (uint8_t)b, 0x7F });
}

static bool Contains(const std::vector<Message>& sent, const Message& msg) {
    return std::find(sent.begin(), sent.end(), msg) != sent.end();
}

TEST_CASE("MCU timecode is ten characters with blank hours when zero", "[mcu]") {
    CHECK(FormatTimecode(0) == "   0000000");
    CHECK(FormatTimecode(-5) == "   0000000");
    CHECK(FormatTimecode(83045) == "   0123045");
    CHECK(FormatTimecode(3600000 + 2 * 60000 + 3004) == "  10203004");
}

TEST_CASE("MCU buttons act on press only", "[mcu]") {
    ControlSurface surface;
    auto actions = Press(surface, Button::Play);
    REQUIRE(actions.size() == 1);
    CHECK(actions[0].command == Command::Play);

    CHECK(Send(surface, { 0x90, (uint8_t)Button::Play, 0x00 }).empty());
    CHECK(Send(surface, { 0x80, (uint8_t)Button::Play, 0x7F }).empty());
    CHECK(Send(surface, { 0x90, 0x00, 0x7F }).empty());

    actions = Press(surface, Button::Marker);
    REQUIRE(actions.size() == 1);
    CHECK(actions[0].command == Command::AddTimingMark);
}

TEST_CASE("MCU ignores short messages", "[mcu]") {
    ControlSurface surface;
    CHECK(surface.ProcessMessage(nullptr, 3).empty());
    CHECK(Send(surface, { 0x90, (uint8_t)Button::Play }).empty());
}

TEST_CASE("MCU jog wheel is sign and magnitude", "[mcu]") {
    ControlSurface surface;
    auto actions = Send(surface, { 0xB0, 0x3C, 0x03 });
    REQUIRE(actions.size() == 1);
    CHECK(actions[0].command == Command::Jog);
    CHECK(actions[0].ticks == 3);
    CHECK_FALSE(actions[0].scrub);

    actions = Send(surface, { 0xB0, 0x3C, 0x42 });
    REQUIRE(actions.size() == 1);
    CHECK(actions[0].ticks == -2);

    CHECK(Send(surface, { 0xB0, 0x3C, 0x40 }).empty());

    CHECK(Press(surface, Button::Scrub).empty());
    actions = Send(surface, { 0xB0, 0x3C, 0x01 });
    REQUIRE(actions.size() == 1);
    CHECK(actions[0].scrub);
}

TEST_CASE("MCU zoom mode redirects the arrows and jog wheel", "[mcu]") {
    ControlSurface surface;
    CHECK(Press(surface, Button::Right).at(0).command == Command::Right);

    CHECK(Press(surface, Button::Zoom).empty());
    CHECK(surface.IsZoomMode());
    CHECK(Press(surface, Button::Right).at(0).command == Command::ZoomIn);
    CHECK(Press(surface, Button::Left).at(0).command == Command::ZoomOut);
    CHECK(Send(surface, { 0xB0, 0x3C, 0x01 }).at(0).command == Command::ZoomIn);
    CHECK(Send(surface, { 0xB0, 0x3C, 0x41 }).at(0).command == Command::ZoomOut);

    Press(surface, Button::Zoom);
    CHECK_FALSE(surface.IsZoomMode());
    CHECK(Press(surface, Button::Left).at(0).command == Command::Left);
}

TEST_CASE("MCU feedback only sends what changed", "[mcu]") {
    ControlSurface surface;
    Status status;
    status.sequenceOpen = true;
    status.transport = TransportState::Playing;
    status.timeMS = 1000;

    surface.Update(status);
    auto sent = surface.TakeOutgoing();
    CHECK(Contains(sent, { 0x90, (uint8_t)Button::Play, 0x7F }));
    CHECK(Contains(sent, { 0x90, (uint8_t)Button::Stop, 0x00 }));
    // The seconds digit is fourth from the right and carries the separator dot.
    CHECK(Contains(sent, { 0xB0, 0x43, '1' | 0x40 }));

    surface.Update(status);
    CHECK(surface.TakeOutgoing().empty());

    status.timeMS = 1001;
    surface.Update(status);
    CHECK(surface.TakeOutgoing() == std::vector<Message>{ { 0xB0, 0x40, '1' } });

    status.transport = TransportState::Paused;
    surface.Update(status);
    CHECK(surface.TakeOutgoing() == std::vector<Message>{ { 0x90, (uint8_t)Button::Play, 0x01 } });

    surface.Reset();
    surface.Update(status);
    CHECK(surface.TakeOutgoing().size() == 16);
}

TEST_CASE("MCU clear turns the lights off and blanks the display", "[mcu]") {
    ControlSurface surface;
    Status status;
    status.sequenceOpen = true;
    surface.Update(status);
    surface.TakeOutgoing();

    surface.Clear();
    auto sent = surface.TakeOutgoing();
    CHECK(Contains(sent, { 0x90, (uint8_t)Button::Stop, 0x00 }));
    CHECK(Contains(sent, { 0xB0, 0x40, ' ' }));
}
