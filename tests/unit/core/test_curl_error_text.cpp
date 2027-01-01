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
#include <catch2/generators/catch_generators.hpp>

#include "support/FakeHttpServer.h"
#include "support/LogCapture.h"
#include "support/TempDir.h"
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

std::shared_ptr<spdlog::logger> CurlLogger() {
    EnsureCurlLogger();
    return spdlog::get("curl");
}

bool Has(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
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

TEST_CASE("CurlManager keeps the query of a quiet request out of the log", "[curl]") {
    const std::string host = "127.0.0.1:" + std::to_string(ClosedPort());
    LogCapture log({ CurlLogger() });

    std::string error;
    CurlManager::HTTPSGet("http://" + host + "/rest.php?api_username=me&api_password=SECRET&method=getSMS", "", "", 5, {}, nullptr, true, &error);
    CAPTURE(log.Text(), error);
    CHECK_FALSE(Has(log.Text(), "SECRET"));
    CHECK_FALSE(error.empty());
    CHECK_FALSE(Has(error, "SECRET"));
    // the failure itself is still logged, with the address it was for
    CHECK(Has(log.Text(), "Curl request failed"));
    CHECK(Has(log.Text(), host + "/rest.php"));
}

TEST_CASE("CurlManager keeps the query of a quiet request that is answered out of the log", "[curl]") {
    std::string path;
    FakeHttpServer srv([&path](const FakeRequest& r) {
        path = r.path;
        return FakeResponse{};
    });
    REQUIRE(srv.ok());
    LogCapture log({ CurlLogger() });

    CurlManager::HTTPSGet("http://" + srv.Address() + "/rest.php?api_password=SECRET", "", "", 5, {}, nullptr, true);
    CAPTURE(log.Text());
    CHECK_FALSE(Has(log.Text(), "SECRET"));
    CHECK(path == "/rest.php?api_password=SECRET");
}

TEST_CASE("CurlManager logs the whole URL of a request that is not quiet", "[curl]") {
    const std::string url = "http://127.0.0.1:" + std::to_string(ClosedPort()) + "/api/search?q=jingle@bells";
    LogCapture log({ CurlLogger() });

    CurlManager::HTTPSGet(url, "", "", 5);
    CAPTURE(log.Text());
    CHECK(Has(log.Text(), "Adding Synchronous CURL - URL: " + url + " "));
    CHECK(Has(log.Text(), "URL: " + url + "\n"));
}

TEST_CASE("CurlManager keeps a user name and password in the URL out of the log", "[curl]") {
    const std::string host = "127.0.0.1:" + std::to_string(ClosedPort());
    const std::string url = "http://me:SECRET@" + host + "/file?x=1";
    CurlManager& curl = CurlManager::INSTANCE;
    TempDir dir;
    LogCapture log({ CurlLogger() });

    int rc = -1;
    std::string error;
    SECTION("request") {
        CurlManager::HTTPSGet(url, "", "", 5, {}, nullptr, false, &error);
        CHECK_FALSE(error.empty());
    }
    SECTION("quiet request") {
        CurlManager::HTTPSGet(url, "", "", 5, {}, nullptr, true, &error);
        CHECK_FALSE(error.empty());
    }
    SECTION("get") {
        error = curl.doGet(url, rc);
        CHECK(rc == 0);
    }
    SECTION("post") {
        error = curl.doPost(url, "text/plain", std::string("body"), rc);
        CHECK(rc == 0);
    }
    SECTION("put") {
        error = curl.doPut(url, "text/plain", std::string("body"), rc);
        CHECK(rc == 0);
    }
    SECTION("asynchronous get") {
        bool done = false;
        curl.addGet(url, [&done](int, const std::string&) { done = true; });
        while (!done && curl.processCurls(CurlManager::PUMP_WAIT_MS)) {
        }
        CHECK(done);
    }
    SECTION("download") {
        CHECK_FALSE(CurlManager::HTTPSGetFile(url, dir.File("out.bin"), "", "", 5));
    }
    SECTION("upload") {
        CHECK_FALSE(CurlManager::HTTPUploadFile(url, dir.Write("in.bin", "data"), "in.bin"));
    }

    CAPTURE(log.Text(), error);
    CHECK_FALSE(Has(log.Text(), "SECRET"));
    CHECK_FALSE(Has(error, "SECRET"));
    CHECK(Has(log.Text(), host + "/file"));
}

TEST_CASE("CurlManager keeps a password that isn't escaped out of the log", "[curl]") {
    // curl refuses such an address, so the line about the failure has it too
    const std::string host = "127.0.0.1:" + std::to_string(ClosedPort());
    const bool quiet = GENERATE(false, true);
    const std::string password = GENERATE("SEC#RET", "SEC/RET", "SEC?RET", "SEC@RET", "S/E?C#R@ET");
    LogCapture log({ CurlLogger() });

    std::string error;
    CurlManager::HTTPSGet("http://me:" + password + "@" + host + "/file", "", "", 5, {}, nullptr, quiet, &error);
    CAPTURE(password, quiet, log.Text(), error);
    CHECK_FALSE(error.empty());
    CHECK(Has(log.Text(), "Curl request failed"));
    CHECK_FALSE(Has(log.Text(), "SEC"));
    CHECK_FALSE(Has(log.Text(), "S/E"));
    CHECK_FALSE(Has(log.Text(), "RET"));
    CHECK_FALSE(Has(log.Text(), "R@ET"));
}

TEST_CASE("CurlManager keeps a password in the URL out of the log when a download is refused", "[curl]") {
    FakeHttpServer srv([](const FakeRequest&) {
        FakeResponse r;
        r.status = 404;
        return r;
    });
    REQUIRE(srv.ok());
    TempDir dir;
    LogCapture log({ CurlLogger() });

    CHECK_FALSE(CurlManager::HTTPSGetFile("http://me:SECRET@" + srv.Address() + "/file", dir.File("out.bin"), "", "", 5));
    CAPTURE(log.Text());
    CHECK_FALSE(Has(log.Text(), "SECRET"));
    CHECK(Has(log.Text(), srv.Address() + "/file"));
    CHECK(Has(log.Text(), "404"));
}

#endif
