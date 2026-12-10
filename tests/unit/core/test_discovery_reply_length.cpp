// Discovery hands each UDP reply to the protocol callbacks, which read the payload as a
// C string (DDP and Twinkly JSON/names).  Every reply must therefore arrive NUL
// terminated and free of bytes left over from an earlier, longer reply.  The replies are
// sent over loopback to a free port before Discover() runs, so they are all queued and
// read in the same pass.
#ifndef _WIN32

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "discovery/Discovery.h"
#include "outputs/SocketAbstraction.h"

namespace {

struct Reply {
    int len = 0;
    std::string bytes;
    std::string asCString;
};

uint16_t FreeUdpPort() {
    for (uint16_t p = 47000; p < 48000; ++p) {
        sockets::UDPSocket probe;
        if (probe.Open() && probe.Bind("", p)) {
            return p;
        }
    }
    return 0;
}

std::vector<Reply> DiscoverReplies(const std::vector<std::vector<uint8_t>>& datagrams) {
    if (!spdlog::get("curl")) {
        spdlog::register_logger(std::make_shared<spdlog::logger>("curl", std::make_shared<spdlog::sinks::null_sink_mt>()));
    }
    uint16_t port = FreeUdpPort();
    REQUIRE(port != 0);

    std::vector<Reply> replies;
    Discovery d(nullptr);
    d.AddBroadcast(port, [&replies](uint8_t* buffer, int len, const std::string&) {
        Reply r;
        r.len = len;
        r.bytes.assign(reinterpret_cast<char*>(buffer), len);
        r.asCString = std::string(reinterpret_cast<char*>(buffer));
        replies.push_back(r);
    });

    sockets::UDPSocket sender;
    REQUIRE(sender.Open());
    for (const auto& dg : datagrams) {
        REQUIRE(sender.SendTo("127.0.0.1", port, dg.data(), dg.size()));
    }
    d.Discover();
    d.Close(false);
    return replies;
}

std::vector<uint8_t> Bytes(const std::string& s) {
    return std::vector<uint8_t>(s.begin(), s.end());
}

} // namespace

TEST_CASE("Discovery: a short reply after a long one carries none of the long reply's bytes", "[discovery]") {
    const std::string longReply = R"({"status":{"man":"Vendor","mod":"LongModelName","ver":"1.2.3"}})";
    const std::string shortReply = R"({"status":{"man":"V"}})";

    auto replies = DiscoverReplies({ Bytes(longReply), Bytes(shortReply) });

    REQUIRE(replies.size() == 2);
    CHECK(replies[0].len == (int)longReply.size());
    CHECK(replies[0].asCString == longReply);
    CHECK(replies[1].len == (int)shortReply.size());
    CHECK(replies[1].bytes == shortReply);
    CHECK(replies[1].asCString == shortReply);
}

TEST_CASE("Discovery: a full 1500 byte reply without a NUL is still terminated", "[discovery]") {
    std::vector<uint8_t> full(1500, 'A');

    auto replies = DiscoverReplies({ full });

    REQUIRE(replies.size() == 1);
    CHECK(replies[0].len == 1500);
    CHECK(replies[0].asCString == std::string(1500, 'A'));
}

#endif
