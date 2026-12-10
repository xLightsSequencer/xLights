// DDP Frame Sync is a 255.255.255.255 broadcast, which only reaches the network it is sent
// from. A DDP controller on any other network must get the sync packet sent to it directly,
// or it never sees a PUSH while sync is on. These tests go through OutputManager::EndFrame
// with the controller on 127.0.0.1 and the broadcast's source network set by hand, so
// nothing is broadcast on the real network (the sync broadcast socket is never opened).
#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "../support/ProtocolAccess.h"
#include "../support/TempDir.h"
#include "outputs/SocketAbstraction.h"
#include "utils/ip_utils.h"

PT_STEAL(ddp_initialised, DDPOutput, bool*, __initialised)
PT_STEAL(ddp_ready, DDPOutput, bool*, __syncReady)
PT_STEAL(ddp_source_ip, DDPOutput, std::string*, __syncSourceIP)
PT_STEAL(ddp_source_mask, DDPOutput, std::string*, __syncSourceMask)
PT_STEAL(ddp_generation, DDPOutput, uint32_t*, __syncGeneration)

using namespace protocols_test;

namespace {

struct Packet {
    int len = 0;
    uint8_t flags = 0;
};

// Puts the DDP sync statics back the way a fresh process has them.
struct SyncStateReset {
    ~SyncStateReset() {
        *PT_FN(ddp_initialised) = false;
        *PT_FN(ddp_ready) = false;
        PT_FN(ddp_source_ip)->clear();
        PT_FN(ddp_source_mask)->clear();
    }
};

// An odd channel count, so this test's data packets (57 bytes) are told apart from those of
// other DDP tests that ctest runs at the same time against the same loopback port.
constexpr int kChannels = 47;
constexpr int kDataLen = DDP_PACKET_HEADERLEN + kChannels;

std::string Networks(int controllers) {
    std::string xml = R"(<?xml version="1.0" encoding="UTF-8"?><Networks computer="test">)";
    for (int i = 1; i <= controllers; ++i) {
        xml += "<Controller Id=\"" + std::to_string(i) + "\" Name=\"C" + std::to_string(i) +
               R"(" Type="Ethernet" Vendor="" Model="" AutoSize="0" ActiveState="Active" AutoLayout="0" SuppressDuplicates="0" IP="127.0.0.1" Protocol="DDP" Priority="100" Version="1">)"
               R"(<network ChannelsPerPacket="1440" KeepChannelNumbers="1" ComPort="127.0.0.1" BaudRate="1" NetworkType="DDP" MaxChannels=")" + std::to_string(kChannels) + R"(" Enabled="Yes"/></Controller>)";
    }
    return xml + "</Networks>";
}

// StartOutput pings the controllers, and the ping logs through the "curl" logger.
void RegisterCurlLogger() {
    if (!spdlog::get("curl")) {
        spdlog::register_logger(std::make_shared<spdlog::logger>("curl", std::make_shared<spdlog::sinks::null_sink_mt>()));
    }
}

// Runs one frame with sync set as given and returns every packet the controllers received.
std::vector<Packet> OneFrame(sockets::UDPSocket& listener, int controllers, bool sync, const std::string& sourceIP, const std::string& sourceMask) {
    TempDir dir;
    OutputManager om;
    REQUIRE(om.LoadFromText(dir.path.string(), Networks(controllers)));
    om.SetSyncEnabled(sync);

    // what DDPOutput::SendSync leaves behind once its broadcast socket is open
    *PT_FN(ddp_initialised) = true;
    *PT_FN(ddp_ready) = true;
    *PT_FN(ddp_source_ip) = sourceIP;
    *PT_FN(ddp_source_mask) = sourceMask;
    ++*PT_FN(ddp_generation);

    REQUIRE(om.StartOutput());
    om.StartFrame(0);
    om.SetOneChannel(0, 9);
    om.EndFrame();
    om.StopOutput();
    om.SetSyncEnabled(false);

    std::vector<Packet> got;
    uint8_t buf[2048];
    while (listener.WaitForData(200)) {
        int n = listener.ReceiveFrom(buf, sizeof(buf));
        if (n <= 0) break;
        got.push_back({ n, buf[0] });
    }
    return got;
}

int CountSync(const std::vector<Packet>& got) {
    int n = 0;
    for (const auto& p : got) {
        if (p.len == DDP_SYNCPACKET_LEN && p.flags == (DDP_FLAGS1_VER1 | DDP_FLAGS1_PUSH)) ++n;
    }
    return n;
}

int CountData(const std::vector<Packet>& got, uint8_t flags) {
    int n = 0;
    for (const auto& p : got) {
        if (p.len == kDataLen && p.flags == flags) ++n;
    }
    return n;
}

} // namespace

TEST_CASE("DDP sync is sent directly to a controller the broadcast can't reach", "[outputs]") {
    RegisterCurlLogger();
    SyncStateReset reset_;
    sockets::UDPSocket listener;
    if (!listener.Bind("127.0.0.1", DDP_PORT, false)) SKIP("UDP port 4048 is not available here");

    SECTION("controller on another network gets the sync packet") {
        auto got = OneFrame(listener, 1, true, "10.99.0.1", "255.255.0.0");
        CHECK(CountData(got, DDP_FLAGS1_VER1) == 1);
        CHECK(CountSync(got) == 1);
        CHECK(CountData(got, DDP_FLAGS1_VER1 | DDP_FLAGS1_PUSH) == 0);
    }
    SECTION("controller on the broadcast's network relies on the broadcast") {
        auto got = OneFrame(listener, 1, true, "127.0.0.1", "255.0.0.0");
        CHECK(CountData(got, DDP_FLAGS1_VER1) == 1);
        CHECK(CountSync(got) == 0);
        CHECK(CountData(got, DDP_FLAGS1_VER1 | DDP_FLAGS1_PUSH) == 0);
    }
    SECTION("an unknown broadcast network sends it directly") {
        auto got = OneFrame(listener, 1, true, "", "");
        CHECK(CountSync(got) == 1);
    }
    SECTION("two controllers at one address get one sync packet") {
        auto got = OneFrame(listener, 2, true, "10.99.0.1", "255.255.0.0");
        CHECK(CountData(got, DDP_FLAGS1_VER1) == 2);
        CHECK(CountSync(got) == 1);
    }
    SECTION("no sync: PUSH stays on the data and no sync packet is sent") {
        auto got = OneFrame(listener, 1, false, "10.99.0.1", "255.255.0.0");
        CHECK(CountData(got, DDP_FLAGS1_VER1 | DDP_FLAGS1_PUSH) == 1);
        CHECK(CountSync(got) == 0);
        CHECK(CountData(got, DDP_FLAGS1_VER1) == 0);
    }
}

TEST_CASE("ip_utils finds the netmask of a local address", "[outputs][ip]") {
    CHECK(ip_utils::GetLocalIPv4Netmask("") == "");
    CHECK(ip_utils::GetLocalIPv4Netmask("203.0.113.77") == "");
    std::string src = ip_utils::GetBroadcastSourceIP();
    if (src.empty()) SKIP("no interface to send a broadcast from");
    CHECK(ip_utils::IsValidLocalIP(src));
    std::string mask = ip_utils::GetLocalIPv4Netmask(src);
    CHECK(ip_utils::IsIPValid(mask));
    CHECK(ip_utils::IsInSameSubnet(src, src, mask));
}
