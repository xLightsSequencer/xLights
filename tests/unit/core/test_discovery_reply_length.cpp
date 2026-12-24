// Discovery hands each UDP reply to the protocol callbacks, which read the payload as a
// C string (DDP and Twinkly JSON/names).  Every reply must therefore arrive NUL
// terminated and free of bytes left over from an earlier, longer reply.  The replies are
// sent over loopback to a free port before Discover() runs, so they are all queued and
// read in the same pass.
#ifndef _WIN32

#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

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

// Discovery binds its port with SO_REUSEADDR, so two test processes that pick the same
// port both bind it and one of them gets every datagram.  Let the kernel choose an unused
// port instead of probing a fixed range that every process walks in the same order.
uint16_t FreeUdpPort() {
    int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        return 0;
    }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = 0;
    socklen_t len = sizeof(addr);
    uint16_t port = 0;
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0 &&
        ::getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &len) == 0) {
        port = ntohs(addr.sin_port);
    }
    ::close(fd);
    return port;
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

TEST_CASE("Discovery: a short reply after a long one carries none of the long reply's bytes", "[discovery][loopback_udp]") {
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

TEST_CASE("Discovery: a full 1500 byte reply without a NUL is still terminated", "[discovery][loopback_udp]") {
    std::vector<uint8_t> full(1500, 'A');

    auto replies = DiscoverReplies({ full });

    REQUIRE(replies.size() == 1);
    CHECK(replies[0].len == 1500);
    CHECK(replies[0].asCString == std::string(1500, 'A'));
}

#endif
