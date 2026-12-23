#pragma once

// Minimal loopback HTTP server so vendor handlers can be fed canned controller
// responses without touching a real network. POSIX only; tests that use it are
// compiled out on Windows.
#ifndef _WIN32

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <poll.h>

#include <atomic>
#include <cstdlib>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct FakeRequest {
    std::string method;
    std::string path;
    std::string body;
    std::string headers; // raw header lines after the request line, as sent
    int connection = 0;  // which accepted connection it arrived on, counted from 1
    bool answeredEarly = false; // answered by the early handler, body left unread
};

struct FakeResponse {
    int status = 200;
    std::string body;
    std::string contentType = "application/json";
};

// By default every connection carries one request and is then closed. With keepAlive
// a connection serves requests until the client closes it, as a real FPP does. The
// early handler, if set, sees each request before its body is read; a nonzero status
// is sent at once and the body is left unread, so on a kept-alive connection it is
// read as the start of the next request (what a server that answers early and keeps
// the connection does with it). A negative status closes the connection with no
// answer at all, which the client sees as HTTP code 0.
class FakeHttpServer {
public:
    using Handler = std::function<FakeResponse(const FakeRequest&)>;
    using EarlyHandler = std::function<int(const FakeRequest&)>;

    explicit FakeHttpServer(Handler h, bool keepAlive = false, EarlyHandler early = nullptr) :
        _handler(std::move(h)), _early(std::move(early)), _keepAlive(keepAlive) {
        _fd = ::socket(AF_INET, SOCK_STREAM, 0);
        int one = 1;
        ::setsockopt(_fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a.sin_port = 0;
        if (::bind(_fd, (sockaddr*)&a, sizeof(a)) != 0 || ::listen(_fd, 16) != 0) {
            ::close(_fd);
            _fd = -1;
            return;
        }
        socklen_t len = sizeof(a);
        ::getsockname(_fd, (sockaddr*)&a, &len);
        _port = ntohs(a.sin_port);
        _thread = std::thread([this] { Loop(); });
    }
    ~FakeHttpServer() {
        _stop = true;
        if (_thread.joinable()) _thread.join();
        for (auto& t : _workers) if (t.joinable()) t.join();
        if (_fd >= 0) ::close(_fd);
    }
    FakeHttpServer(const FakeHttpServer&) = delete;
    FakeHttpServer& operator=(const FakeHttpServer&) = delete;

    bool ok() const { return _fd >= 0; }
    std::string Address() const { return "127.0.0.1:" + std::to_string(_port); }

    std::vector<FakeRequest> Requests() const {
        std::lock_guard<std::mutex> l(_m);
        return _requests;
    }
    int Count(const std::string& path) const {
        int n = 0;
        for (auto& r : Requests()) if (r.path == path) ++n;
        return n;
    }

private:
    void Loop() {
        while (!_stop) {
            pollfd p{ _fd, POLLIN, 0 };
            if (::poll(&p, 1, 50) <= 0) continue;
            int c = ::accept(_fd, nullptr, nullptr);
            if (c < 0) continue;
            int conn = ++_connections;
            _workers.emplace_back([this, c, conn] { Serve(c, conn); });
        }
    }
    bool ReadSome(int c, std::string& buf) {
        pollfd p{ c, POLLIN, 0 };
        int r = 0;
        for (int waited = 0; waited < 2000 && !_stop && (r = ::poll(&p, 1, 50)) == 0; waited += 50) {
        }
        if (r <= 0) return false;
        char tmp[4096];
        ssize_t n = ::recv(c, tmp, sizeof(tmp), 0);
        if (n <= 0) return false;
        buf.append(tmp, (size_t)n);
        return true;
    }
    void Serve(int c, int conn) {
        std::string buf;
        do {
            if (!ServeOne(c, conn, buf)) break;
        } while (_keepAlive);
        ::shutdown(c, SHUT_RDWR);
        ::close(c);
    }
    void Send(int c, const FakeResponse& r) {
        std::string out = "HTTP/1.1 " + std::to_string(r.status) + " X\r\nContent-Type: " + r.contentType +
                          "\r\nContent-Length: " + std::to_string(r.body.size()) +
                          (_keepAlive ? "\r\nConnection: keep-alive\r\n\r\n" : "\r\nConnection: close\r\n\r\n") + r.body;
        size_t off = 0;
        while (off < out.size()) {
            ssize_t n = ::send(c, out.data() + off, out.size() - off, 0);
            if (n <= 0) break;
            off += (size_t)n;
        }
    }
    // Reads one request from buf (topping it up from c) and answers it; what follows
    // the request stays in buf. False when the connection is done.
    bool ServeOne(int c, int conn, std::string& buf) {
        size_t hdrEnd = std::string::npos;
        while ((hdrEnd = buf.find("\r\n\r\n")) == std::string::npos) {
            if (!ReadSome(c, buf)) return false;
        }
        FakeRequest req;
        req.connection = conn;
        size_t sp1 = buf.find(' ');
        size_t sp2 = buf.find(' ', sp1 + 1);
        req.method = buf.substr(0, sp1);
        req.path = buf.substr(sp1 + 1, sp2 - sp1 - 1);
        size_t clen = 0;
        std::string head = buf.substr(0, hdrEnd);
        size_t firstEol = head.find("\r\n");
        req.headers = firstEol == std::string::npos ? std::string() : head.substr(firstEol + 2);
        for (auto& ch : head) ch = (char)tolower((unsigned char)ch);
        size_t cl = head.find("content-length:");
        if (cl != std::string::npos) clen = (size_t)strtoul(head.c_str() + cl + 15, nullptr, 10);
        std::string body = buf.substr(hdrEnd + 4);
        if (int status = _early ? _early(req) : 0) {
            req.answeredEarly = true;
            {
                std::lock_guard<std::mutex> l(_m);
                _requests.push_back(req);
            }
            if (status < 0) {
                return false;
            }
            FakeResponse r;
            r.status = status;
            Send(c, r);
            buf = body;
            return true;
        }
        while (body.size() < clen) {
            if (!ReadSome(c, body)) break;
        }
        req.body = body.substr(0, clen);
        buf = body.size() > clen ? body.substr(clen) : std::string();
        {
            std::lock_guard<std::mutex> l(_m);
            _requests.push_back(req);
        }
        Send(c, _handler(req));
        return true;
    }

    Handler _handler;
    EarlyHandler _early;
    bool _keepAlive = false;
    std::atomic<int> _connections{ 0 };
    int _fd = -1;
    int _port = 0;
    std::atomic<bool> _stop{ false };
    std::thread _thread;
    std::vector<std::thread> _workers;
    mutable std::mutex _m;
    std::vector<FakeRequest> _requests;
};

#endif
