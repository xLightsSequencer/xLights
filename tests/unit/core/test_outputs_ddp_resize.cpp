// A DDP controller can be resized while output is on (auto size, after a model is added to it).
// Its channel buffer has to follow, or AllOff and EndFrame run past the end of it.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <vector>

#include "../support/ProtocolAccess.h"

using namespace protocols_test;

TEST_CASE("DDP output buffer follows a channel count change while open", "[outputs]") {
    DDPOutput o;
    o.SetIP("127.0.0.1", true);
    o.SetChannels(210);
    o.Open();
    REQUIRE(PT(o, ddp_full) != nullptr);

    std::vector<unsigned char> on(300000, 0xFF);
    o.SetManyChannels(0, on.data(), on.size());

    // Large enough that using the old 210 byte buffer cannot go unnoticed.
    o.SetChannels(300000);
    REQUIRE(PT(o, ddp_full) != nullptr);
    const uint8_t* full = PT(o, ddp_full);
    CHECK(std::all_of(full, full + 300000, [](uint8_t v) { return v == 0; }));

    o.SetManyChannels(0, on.data(), on.size());
    CHECK(PT(o, ddp_full)[299999] == 0xFF);
    o.AllOff();
    CHECK(PT(o, ddp_full)[299999] == 0);

    o.SetChannels(3);
    o.SetManyChannels(0, on.data(), on.size());
    CHECK(PT(o, ddp_full)[2] == 0xFF);
    o.EndFrame(0);
    o.Close();
    CHECK(PT(o, ddp_full) == nullptr);

    // Closed outputs allocate in Open, not here.
    o.SetChannels(600);
    CHECK(PT(o, ddp_full) == nullptr);
}
