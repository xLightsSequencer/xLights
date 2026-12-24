/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// FakeHttpServer is POSIX only.
#ifndef _WIN32

#include <catch2/catch_test_macros.hpp>

#include "support/FakeHttpServer.h"
#include "utils/CurlManager.h"

#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <chrono>
#include <thread>

namespace {
void EnsureCurlLogger() {
    if (!spdlog::get("curl")) {
        spdlog::register_logger(std::make_shared<spdlog::logger>("curl", std::make_shared<spdlog::sinks::null_sink_mt>()));
    }
}

// A loopback port nothing listens on.
int ClosedPort() {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    REQUIRE(fd >= 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = 0;
    REQUIRE(::bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof(a)) == 0);
    socklen_t len = sizeof(a);
    REQUIRE(::getsockname(fd, reinterpret_cast<sockaddr*>(&a), &len) == 0);
    ::close(fd);
    return ntohs(a.sin_port);
}
}

TEST_CASE("CurlManager says why a request got no reply", "[curl]") {
    EnsureCurlLogger();
    const std::string url = "http://127.0.0.1:" + std::to_string(ClosedPort()) + "/xlDoAutomation";

    int code = -5;
    std::string error = "stale";
    std::string body = CurlManager::HTTPSPost(url, "{\"cmd\":\"getVersion\"}", "", "", "application/json", 5, {}, &code, &error);
    CHECK(body.empty());
    CHECK(code == 0);
    CHECK_FALSE(error.empty());
    CHECK(error != "stale");

    code = -5;
    error.clear();
    body = CurlManager::HTTPSGet(url, "", "", 5, {}, &code, true, &error);
    CHECK(body.empty());
    CHECK(code == 0);
    CHECK_FALSE(error.empty());
}

TEST_CASE("CurlManager returns an error reply's body and leaves the error text empty", "[curl]") {
    EnsureCurlLogger();
    FakeHttpServer srv([](const FakeRequest&) {
        FakeResponse r;
        r.status = 409;
        r.body = "{\"res\":409,\"msg\":\"Unsaved changes.\"}";
        return r;
    });
    REQUIRE(srv.ok());

    int code = 0;
    std::string error = "stale";
    std::string body = CurlManager::HTTPSPost("http://" + srv.Address() + "/xlDoAutomation", "{\"cmd\":\"closeSequence\"}", "", "",
                                              "application/json", 5, {}, &code, &error);
    CHECK(code == 409);
    CHECK(body == "{\"res\":409,\"msg\":\"Unsaved changes.\"}");
    CHECK(error.empty());
}

TEST_CASE("CurlManager tells a server that is slow to answer from one that is not there", "[curl]") {
    EnsureCurlLogger();

    CurlManager::SyncRequestOptions options;
    options.timeoutSeconds = 1;
    bool connected = true;
    std::string error;
    options.connected = &connected;
    options.error = &error;

    std::string body = CurlManager::INSTANCE.doRequest("http://127.0.0.1:" + std::to_string(ClosedPort()) + "/getVersion", options);
    CHECK(body.empty());
    CHECK_FALSE(error.empty());
    CHECK_FALSE(connected);

    {
        FakeHttpServer slow([](const FakeRequest&) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2000));
            return FakeResponse{};
        });
        REQUIRE(slow.ok());
        body = CurlManager::INSTANCE.doRequest("http://" + slow.Address() + "/getVersion", options);
        CHECK(body.empty());
        CHECK_FALSE(error.empty());
        CHECK(connected);
    }

    FakeHttpServer quick([](const FakeRequest&) {
        FakeResponse r;
        r.body = "{\"version\":\"x\"}";
        return r;
    });
    REQUIRE(quick.ok());
    connected = false;
    body = CurlManager::INSTANCE.doRequest("http://" + quick.Address() + "/getVersion", options);
    CHECK(body == "{\"version\":\"x\"}");
    CHECK(connected);
}

#endif
