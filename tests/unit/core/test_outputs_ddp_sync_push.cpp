// DDP data packets leave the PUSH flag off only while sync is enabled (the sync
// broadcast does the push). Once sync has been used and then turned off again,
// the last data packet of each frame must carry PUSH again.
#include <catch2/catch_test_macros.hpp>

#include "../support/ProtocolAccess.h"

PT_STEAL(ddp_sync_ready, DDPOutput, bool*, __syncReady)

using namespace protocols_test;

namespace {

struct SyncReset {
    OutputManager& om;
    ~SyncReset() {
        om.SetSyncEnabled(false);
        *PT_FN(ddp_sync_ready) = false;
    }
};

struct DdpClose {
    DDPOutput& o;
    ~DdpClose() { o.Close(); }
};

uint8_t SendFrame(DDPOutput& o, unsigned char value) {
    o.SetOneChannel(0, value);
    o.EndFrame(0);
    return PT(o, ddp_data)[0];
}

} // namespace

TEST_CASE("DDP PUSH flag follows whether sync is currently enabled", "[outputs]") {
    OutputManager om;
    SyncReset reset_{ om };

    DDPOutput o;
    DdpClose close_{ o };
    o.SetIP("127.0.0.1", true);
    o.SetUniverse(64001);
    o.SetChannels(10);
    o.Open();
    if (PT(o, ddp_dg) == nullptr) SKIP("UDP sockets are not available here");

    CHECK(SendFrame(o, 1) == (DDP_FLAGS1_VER1 | DDP_FLAGS1_PUSH));

    om.SetSyncEnabled(true);
    // sync enabled but the sync socket could not be opened: no broadcast push follows
    *PT_FN(ddp_sync_ready) = false;
    CHECK(SendFrame(o, 2) == (DDP_FLAGS1_VER1 | DDP_FLAGS1_PUSH));

    // what DDPOutput::SendSync leaves behind once its socket is open
    *PT_FN(ddp_sync_ready) = true;
    CHECK(SendFrame(o, 4) == DDP_FLAGS1_VER1);

    om.SetSyncEnabled(false);
    CHECK(SendFrame(o, 3) == (DDP_FLAGS1_VER1 | DDP_FLAGS1_PUSH));
}
