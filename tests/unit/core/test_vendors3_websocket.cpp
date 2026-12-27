// Loopback sockets only; POSIX/Itanium-ABI only like the other vendor tests.
#ifndef _WIN32

#include <catch2/catch_test_macros.hpp>

#include <arpa/inet.h>
#include <csignal>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include <spdlog/spdlog.h>

#include "outputs/SocketAbstraction.h"

// The client's socket and line reader are private; widen access for this header only.
#define private public
#define class struct
#include "controllers/WebSocketClient.h"
#undef class
#undef private

#include "support/ExposeVendors.h"
#include "controllers/ESPixelStick.h"
#include "support/UnexposeVendors.h"
#include "support/VendorShow.h"

namespace {

// A listening loopback TCP socket that hands out one accepted connection.
struct Listener {
    int fd = -1;
    uint16_t port = 0;
    Listener() {
        fd = ::socket(AF_INET, SOCK_STREAM, 0);
        int one = 1;
        ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a.sin_port = 0;
        if (::bind(fd, (sockaddr*)&a, sizeof(a)) != 0 || ::listen(fd, 4) != 0) {
            ::close(fd);
            fd = -1;
            return;
        }
        socklen_t len = sizeof(a);
        ::getsockname(fd, (sockaddr*)&a, &len);
        port = ntohs(a.sin_port);
    }
    ~Listener() {
        if (fd >= 0) ::close(fd);
    }
    int Accept() {
        int c = ::accept(fd, nullptr, nullptr);
        timeval tv{ 2, 0 };
        ::setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        return c;
    }
};

std::vector<uint8_t> ReadN(int fd, size_t n) {
    std::vector<uint8_t> r;
    uint8_t buf[4096];
    while (r.size() < n) {
        ssize_t got = ::recv(fd, buf, std::min(sizeof(buf), n - r.size()), 0);
        if (got <= 0) break;
        r.insert(r.end(), buf, buf + got);
    }
    return r;
}

void WriteAll(int fd, const std::vector<uint8_t>& d) {
    size_t off = 0;
    while (off < d.size()) {
        ssize_t n = ::send(fd, d.data() + off, d.size() - off, 0);
        if (n <= 0) break;
        off += (size_t)n;
    }
}

std::vector<uint8_t> Frame(const std::string& payload, bool fin = true, bool mask = false) {
    std::vector<uint8_t> f;
    f.push_back((fin ? 0x80 : 0x00) | 0x01);
    uint8_t m = mask ? 0x80 : 0;
    if (payload.size() < 126) {
        f.push_back(m | (uint8_t)payload.size());
    } else {
        f.push_back(m | 126);
        f.push_back((payload.size() >> 8) & 0xFF);
        f.push_back(payload.size() & 0xFF);
    }
    const uint8_t key[4] = { 0xA1, 0x02, 0x33, 0x4C };
    if (mask) f.insert(f.end(), key, key + 4);
    for (size_t i = 0; i < payload.size(); ++i) f.push_back((uint8_t)payload[i] ^ (mask ? key[i & 3] : 0));
    return f;
}

std::vector<uint8_t> ControlFrame(uint8_t opcode, const std::string& payload) {
    auto f = Frame(payload);
    f[0] = 0x80 | opcode;
    return f;
}

// A client already connected (without the HTTP upgrade) to a loopback peer.
struct WsPair {
    Listener l;
    WebSocketClient ws;
    int peer = -1;
    WsPair() {
        REQUIRE(l.fd >= 0);
        REQUIRE(ws._socket.Connect("127.0.0.1", l.port, "", false));
        ws._connected = true;
        peer = l.Accept();
        REQUIRE(peer >= 0);
    }
    ~WsPair() {
        if (peer >= 0) ::close(peer);
    }
};

} // namespace

TEST_CASE("WebSocket3 Send frames short, medium and long text messages", "[vendors3][websocket3]") {
    WsPair p;
    REQUIRE(p.ws.Send("hi"));
    auto f = ReadN(p.peer, 4);
    REQUIRE(f.size() == 4);
    CHECK(f[0] == 0x81);
    CHECK(f[1] == 2);
    CHECK(f[2] == 'h');
    CHECK(f[3] == 'i');

    std::string medium(300, 'm');
    REQUIRE(p.ws.Send(medium));
    f = ReadN(p.peer, 4 + 300);
    REQUIRE(f.size() == 304);
    CHECK(f[1] == 126);
    CHECK(((f[2] << 8) | f[3]) == 300);
    CHECK(f[4] == 'm');

    std::string big(70000, 'b');
    big.back() = 'z';
    REQUIRE(p.ws.Send(big));
    f = ReadN(p.peer, 10 + 70000);
    REQUIRE(f.size() == 70010);
    CHECK(f[1] == 127);
    uint64_t len = 0;
    for (int i = 2; i < 10; ++i) len = (len << 8) | f[i];
    CHECK(len == 70000);
    CHECK(f[10] == 'b');
    CHECK(f.back() == 'z');
}

TEST_CASE("WebSocket3 Receive decodes plain, masked, extended and fragmented frames", "[vendors3][websocket3]") {
    WsPair p;
    WriteAll(p.peer, Frame("hello"));
    CHECK(p.ws.Receive() == "hello");

    WriteAll(p.peer, Frame("secret", true, true));
    CHECK(p.ws.Receive() == "secret");

    std::string medium(500, 'x');
    medium[0] = 'A';
    WriteAll(p.peer, Frame(medium));
    CHECK(p.ws.Receive() == medium);

    auto a = Frame("frag", false);
    auto b = Frame("ment");
    a.insert(a.end(), b.begin(), b.end());
    WriteAll(p.peer, a);
    CHECK(p.ws.Receive() == "fragment");
}

TEST_CASE("WebSocket3 Receive refuses a frame that claims a huge length", "[vendors3][websocket3]") {
    // 2^64 - 1, 2^64 - 14 and 2^32 - 14: with a 14 byte header the last two add up to zero in 64 and 32 bits
    for (uint64_t claimed : { UINT64_MAX, UINT64_MAX - 13, (uint64_t)UINT32_MAX - 13 }) {
        INFO("claimed length " << claimed);
        WsPair p;
        std::vector<uint8_t> f{ 0x81, 0xFF };
        for (int shift = 56; shift >= 0; shift -= 8) f.push_back((claimed >> shift) & 0xFF);
        f.insert(f.end(), { 0xA1, 0x02, 0x33, 0x4C });
        f.insert(f.end(), 100, 'x');
        WriteAll(p.peer, f);
        CHECK(p.ws.Receive().empty());
        CHECK_FALSE(p.ws.IsConnected());
        CHECK(p.ws.Receive().empty());
    }
}

TEST_CASE("WebSocket3 Receive limits a message sent in many frames", "[vendors3][websocket3]") {
    WsPair p;
    std::thread sender([&] {
        const auto f = Frame(std::string(60000, 'x'), false);
        for (int i = 0; i < 17; ++i) WriteAll(p.peer, f);
        // the header alone passes the limit of 1 MB; sending more could write to a closed connection
        WriteAll(p.peer, std::vector<uint8_t>(f.begin(), f.begin() + 4));
    });
    CHECK(p.ws.Receive().empty());
    CHECK_FALSE(p.ws.IsConnected());
    sender.join();
}

TEST_CASE("WebSocket3 Receive reads frames as large as the buffer and larger", "[vendors3][websocket3]") {
    WsPair p;
    // 8188 bytes and the 4 byte header are exactly the 8192 byte buffer
    for (size_t size : { 8187, 8188, 8189, 8192, 8193, 40000 }) {
        for (bool mask : { false, true }) {
            INFO("size " << size << " mask " << mask);
            std::string text(size, 'x');
            for (size_t i = 0; i < size; ++i) text[i] = (char)('a' + i % 23);
            std::thread sender([&] { WriteAll(p.peer, Frame(text, true, mask)); });
            const std::string got = p.ws.Receive();
            sender.join();
            CHECK(got.size() == size);
            CHECK((got == text));
        }
    }
}

TEST_CASE("WebSocket3 Receive waits for a frame that arrives in pieces", "[vendors3][websocket3]") {
    WsPair p;
    std::string text(200, 'x');
    text.back() = 'z';
    const auto f = Frame(text, true, true);
    // the header is 8 bytes: stop after each part of it and inside the text
    for (size_t split : { 1, 2, 3, 4, 6, 8, 50 }) {
        INFO("split at " << split);
        std::thread sender([&] {
            WriteAll(p.peer, std::vector<uint8_t>(f.begin(), f.begin() + split));
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            WriteAll(p.peer, std::vector<uint8_t>(f.begin() + split, f.end()));
        });
        const std::string got = p.ws.Receive();
        sender.join();
        CHECK(got == text);
    }
}

TEST_CASE("WebSocket3 Receive leaves the next message for the next call", "[vendors3][websocket3]") {
    WsPair p;
    auto a = Frame("first");
    auto b = Frame("second");
    a.insert(a.end(), b.begin(), b.end());
    WriteAll(p.peer, a);
    CHECK(p.ws.Receive() == "first");
    CHECK(p.ws.Receive() == "second");
}

TEST_CASE("WebSocket3 Receive gives up on a message that never completes", "[vendors3][websocket3]") {
    const auto whole = Frame(std::string(200, 'x'), true, true);
    const auto fragment = Frame("frag", false);
    const std::vector<std::vector<uint8_t>> starts{
        { whole.begin(), whole.begin() + 1 }, // half of the first two bytes
        { whole.begin(), whole.begin() + 3 }, // half of the length
        { whole.begin(), whole.begin() + 6 }, // half of the masking key
        { whole.begin(), whole.end() - 1 },   // all but one byte of the text
        fragment,                             // the frames after this one are missing
    };
    for (size_t i = 0; i < starts.size(); ++i) {
        for (bool closed : { false, true }) {
            INFO("start " << i << " closed " << closed);
            WsPair p;
            p.ws._messageTimeoutMs = 100;
            WriteAll(p.peer, starts[i]);
            if (closed) ::shutdown(p.peer, SHUT_WR);
            CHECK(p.ws.Receive().empty());
            CHECK_FALSE(p.ws.IsConnected());
        }
    }
}

TEST_CASE("WebSocket3 Receive keeps waiting when a signal interrupts it", "[vendors3][websocket3]") {
    WsPair p;
    struct sigaction ignore{};
    struct sigaction previous{};
    ignore.sa_handler = [](int) {};
    REQUIRE(::sigaction(SIGUSR1, &ignore, &previous) == 0);
    const auto f = Frame("hello");
    const pthread_t receiver = ::pthread_self();
    std::thread sender([&] {
        WriteAll(p.peer, std::vector<uint8_t>(f.begin(), f.begin() + 1));
        for (int i = 0; i < 5; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            ::pthread_kill(receiver, SIGUSR1);
        }
        WriteAll(p.peer, std::vector<uint8_t>(f.begin() + 1, f.end()));
    });
    const std::string got = p.ws.Receive();
    sender.join();
    ::sigaction(SIGUSR1, &previous, nullptr);
    CHECK(got == "hello");
    CHECK(p.ws.IsConnected());
}

TEST_CASE("WebSocket3 Receive returns nothing when no frame arrives", "[vendors3][websocket3]") {
    WsPair p;
    p.ws._socket.SetReadTimeoutMs(50);
    CHECK(p.ws.Receive().empty());
}

TEST_CASE("WebSocket3 ReadSocket reads one line and stops on a closed peer", "[vendors3][websocket3]") {
    WsPair p;
    std::string line = "HTTP/1.1 101 Switching\r\nUpgrade: websocket\r\n";
    WriteAll(p.peer, std::vector<uint8_t>(line.begin(), line.end()));
    CHECK(p.ws.ReadSocket() == "HTTP/1.1 101 Switching\r\n");
    ::close(p.peer);
    p.peer = -1;
    p.ws.ClearIncomingData();
    CHECK(p.ws.ReadSocket().empty());
}

TEST_CASE("WebSocket3 Connect fails when nothing listens", "[vendors3][websocket3]") {
    WebSocketClient ws;
    CHECK_FALSE(ws.Connect("not an address", "/ws"));
    CHECK_FALSE(ws.IsConnected());
}

TEST_CASE("WebSocket3 Receive answers a ping and keeps it out of the message", "[vendors3][websocket3]") {
    WsPair p;
    auto f = ControlFrame(0x9, "alive");
    const auto answer = Frame("answer");
    f.insert(f.end(), answer.begin(), answer.end());
    WriteAll(p.peer, f);
    CHECK(p.ws.Receive().empty());
    CHECK(p.ws.Receive() == "answer");
    auto pong = ReadN(p.peer, 7);
    CHECK((pong == ControlFrame(0xA, "alive")));

    f = Frame("frag", false);
    for (const auto& part : { ControlFrame(0x9, "again"), ControlFrame(0xA, "pong"), Frame("ment") }) {
        f.insert(f.end(), part.begin(), part.end());
    }
    WriteAll(p.peer, f);
    CHECK(p.ws.Receive() == "fragment");
    pong = ReadN(p.peer, 7);
    CHECK((pong == ControlFrame(0xA, "again")));
}

TEST_CASE("WebSocket3 Receive drops the connection when the controller closes it", "[vendors3][websocket3]") {
    WsPair p;
    WriteAll(p.peer, ControlFrame(0x8, "\x03\xe8 bye"));
    CHECK(p.ws.Receive().empty());
    CHECK_FALSE(p.ws.IsConnected());
}

TEST_CASE("WebSocket3 Send fails once the peer is gone", "[vendors3][websocket3]") {
    WsPair p;
    ::close(p.peer);
    p.peer = -1;
    // the first writes can still succeed; a SIGPIPE from a later one would end the test program
    bool sent = true;
    for (int i = 0; i < 100 && sent; ++i) {
        sent = p.ws.Send("hello");
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK_FALSE(sent);
}

TEST_CASE("WebSocket3 a controller that never answers does not block", "[vendors3][websocket3]") {
    for (bool upgrades : { false, true }) {
        INFO("upgrades " << upgrades);
        Listener l;
        REQUIRE(l.fd >= 0);
        std::atomic<bool> done{ false };
        std::thread server([&] {
            int c = l.Accept();
            if (upgrades) {
                const std::string reply = "HTTP/1.1 101 Switching Protocols\r\n\r\n";
                WriteAll(c, std::vector<uint8_t>(reply.begin(), reply.end()));
            }
            // closing ends a client that waits without a limit, so that the test fails instead of hanging
            for (int i = 0; i < 600 && !done; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
            ::close(c);
        });
        WebSocketClient ws;
        ws._port = l.port;
        ws._messageTimeoutMs = 100;
        const auto start = std::chrono::steady_clock::now();
        const bool connected = ws.Connect("127.0.0.1", "/ws");
        const std::string answer = ws.Receive();
        const auto took = std::chrono::steady_clock::now() - start;
        done = true;
        server.join();
        CHECK(connected == upgrades);
        CHECK(answer.empty());
        CHECK(took < std::chrono::seconds(5));
    }
}

TEST_CASE("WebSocket3 ESPixelStick v3 upload succeeds only when the configuration was read and sent", "[vendors3][websocket3]") {
    VendorsTestInit();
    struct Case {
        std::string answer;
        bool pixels;
        bool ok;
    };
    for (const auto& c : { Case{ "G1{\"device\":{},\"mqtt\":{},\"e131\":{},\"pixel\":{}}", true, true },
                           Case{ "G1{\"device\":", true, false },
                           Case{ "G", true, false },
                           Case{ "", false, false } }) {
        INFO("answer '" << c.answer << "' pixels " << c.pixels);
        Listener l;
        REQUIRE(l.fd >= 0);
        ESPixelStick e("127.0.0.1:1", ""); // nothing answers there
        REQUIRE(e._wsClient._socket.Connect("127.0.0.1", l.port, "", false));
        e._wsClient._connected = true;
        e._wsClient._socket.SetReadTimeoutMs(2000);
        const int peer = l.Accept();
        REQUIRE(peer >= 0);

        std::string uploaded;
        std::thread server([&] {
            if (!c.pixels) return;
            ReadN(peer, 4); // G1
            WriteAll(peer, Frame(c.answer));
            if (!c.ok) return;
            const auto header = ReadN(peer, 4);
            if (header.size() < 4) return;
            const auto text = ReadN(peer, (header[2] << 8) | header[3]);
            uploaded.assign(text.begin(), text.end());
            WriteAll(peer, Frame("S2"));
        });
        VendorShow s("Falcon", "F16V3", "No Expansion Boards", 1);
        if (c.pixels) s.Pixels("Arch", 1, 50, 1);
        const bool ok = e.SetOutputsV3(&s.mm, &s.om, s.ctl, &s.ui);
        server.join();
        ::close(peer);
        INFO("ui: " << s.ui.All());
        CHECK(ok == c.ok);
        CHECK((ok || !s.ui.All().empty()));
        CHECK((uploaded.rfind("S2{", 0) == 0) == c.ok);
    }
}

TEST_CASE("WebSocket3 Connect upgrades the connection and rejects other answers", "[vendors3][websocket3]") {
    Listener l;
    REQUIRE(l.fd >= 0);
    for (bool accept : { true, false }) {
        INFO("accept " << accept);
        std::string request;
        std::thread server([&] {
            int c = l.Accept();
            auto got = ReadN(c, 60);
            request.assign(got.begin(), got.end());
            std::string reply = accept ? "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n\r\n" : "HTTP/1.1 404 Not Found\r\n\r\n";
            WriteAll(c, std::vector<uint8_t>(reply.begin(), reply.end()));
            std::this_thread::sleep_for(std::chrono::milliseconds(1200));
            ::close(c);
        });
        WebSocketClient ws;
        ws._port = l.port;
        bool ok = ws.Connect("127.0.0.1", "");
        server.join();
        CHECK(ok == accept);
        CHECK(ws.IsConnected() == accept);
        CHECK(request.rfind("GET / HTTP/1.1\r\nHost: 127.0.0.1\r\n", 0) == 0);
    }
}

#endif
