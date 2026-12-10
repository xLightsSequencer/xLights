// Twinkly splits a frame into 900-channel UDP fragments; the last fragment must carry
// only the channels that are left, not another 900 read past the end of the frame.
#ifndef _WIN32

#include <catch2/catch_test_macros.hpp>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "outputs/TwinklyOutput.h"
#include "support/FakeHttpServer.h"

namespace {

struct UdpListener {
    int fd = -1;
    explicit UdpListener(uint16_t port) {
        fd = ::socket(AF_INET, SOCK_DGRAM, 0);
        int one = 1;
        ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a.sin_port = htons(port);
        if (::bind(fd, (sockaddr*)&a, sizeof(a)) != 0) {
            ::close(fd);
            fd = -1;
        }
    }
    ~UdpListener() {
        if (fd >= 0) ::close(fd);
    }
    std::vector<uint8_t> Receive() {
        pollfd p{ fd, POLLIN, 0 };
        if (::poll(&p, 1, 2000) <= 0) return {};
        std::vector<uint8_t> buf(2048);
        ssize_t n = ::recv(fd, buf.data(), buf.size(), 0);
        buf.resize(n > 0 ? (size_t)n : 0);
        return buf;
    }
};

struct CloseGuard {
    TwinklyOutput& o;
    ~CloseGuard() { o.Close(); }
};

} // namespace

TEST_CASE("Twinkly last fragment carries only the remaining channels", "[outputs]") {
    if (!spdlog::get("curl")) {
        spdlog::register_logger(std::make_shared<spdlog::logger>("curl", std::make_shared<spdlog::sinks::null_sink_mt>()));
    }
    FakeHttpServer http([](const FakeRequest& r) {
        FakeResponse resp;
        if (r.path == "/xled/v1/login") {
            resp.body = R"({"code":1000,"authentication_token":"AQIDBAUGBwg="})";
        } else {
            resp.body = R"({"code":1000})";
        }
        return resp;
    });
    REQUIRE(http.ok());
    UdpListener udp(7777);
    if (udp.fd < 0) SKIP("UDP port 7777 is not available here");

    const int channels = 1200;
    TwinklyOutput o;
    o.SetIP("127.0.0.1", true);
    o.SetHttpPort((uint16_t)std::strtol(http.Address().substr(http.Address().find(':') + 1).c_str(), nullptr, 10));
    o.SetChannels(channels);
    REQUIRE(o.Open());
    CloseGuard guard_{ o };

    std::vector<unsigned char> frame(channels);
    for (int i = 0; i < channels; i++) frame[i] = (unsigned char)(i % 251 + 1);
    o.SetManyChannels(0, frame.data(), frame.size());
    o.StartFrame(0);
    o.EndFrame(0);

    const size_t header = 1 + 8 + 2 + 1;
    auto first = udp.Receive();
    auto second = udp.Receive();
    REQUIRE(first.size() == header + 900);
    REQUIRE(second.size() == header + 300);
    CHECK(first[0] == 3);
    CHECK(first[header - 1] == 0);
    CHECK(second[header - 1] == 1);
    CHECK(std::memcmp(&first[header], &frame[0], 900) == 0);
    CHECK(std::memcmp(&second[header], &frame[900], 300) == 0);
}

#endif
