/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// FPP Connect against an FPP that doesn't always answer: requests that get no answer
// (HTTP code 0) or a 502-504 while fppd restarts are retried, an FPP that never answers
// is skipped with one message, a read that failed is never taken as a change, and
// Restart / UpdateChannelRanges wait for fppd to come back.
#ifndef _WIN32

#include "test_fpp3_common.h"

#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <limits>

using namespace fpp3;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::StartsWith;

namespace {

// A loopback port nothing listens on: every connect is refused.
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

std::unique_ptr<FPP> MakeFppAt(const std::string& address, uint32_t major = 10, uint32_t minor = 0) {
    InitLoggers();
    auto f = std::make_unique<FPP>(address, "", "");
    f->ipAddress = address;
    f->majorVersion = major;
    f->minorVersion = minor;
    f->sysInfoLoaded = true;
    f->retryDelaysMs = { 1, 1, 1 };
    return f;
}

int CountStarting(const std::list<std::string>& messages, const std::string& prefix) {
    int n = 0;
    for (const auto& m : messages) {
        if (m.rfind(prefix, 0) == 0) {
            ++n;
        }
    }
    return n;
}

std::string Joined(const std::list<std::string>& messages) {
    std::string out;
    for (const auto& m : messages) {
        out += m + "\n";
    }
    return out;
}

} // namespace

TEST_CASE("FPP retries a request that got no answer", "[fpp3][resilience]") {
    FppServer srv;
    srv.Get("/api/configfile/a.json", "hello");
    srv.Drop("GET", "/api/configfile/a.json", 2);
    auto f = MakeFpp(srv, 10);
    std::string val;
    CHECK(f->GetURLAsString("/api/configfile/a.json", val));
    CHECK(val == "hello");
    CHECK(srv.Count("GET", "/api/configfile/a.json") == 3);
    CHECK_FALSE(f->IsUnreachable());
    CHECK(f->messages.empty());
}

TEST_CASE("FPP waits between retries", "[fpp3][resilience]") {
    FppServer srv;
    srv.Get("/api/configfile/a.json", "hello");
    srv.Drop("GET", "/api/configfile/a.json", 1);
    auto f = MakeFpp(srv, 10);
    f->retryDelaysMs = { 300 };
    std::string val;
    auto start = std::chrono::steady_clock::now();
    CHECK(f->GetURLAsString("/api/configfile/a.json", val));
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    CHECK(ms >= 290);
}

TEST_CASE("FPP retries the 503 its web server sends while fppd is down", "[fpp3][resilience]") {
    FppServer srv;
    srv.Get("/api/models", "[]");
    srv.FailEarly("GET", "/api/models", 503, 2);
    auto f = MakeFpp(srv, 10);
    std::string val;
    CHECK(f->GetURLAsString("/api/models", val));
    CHECK(srv.Count("GET", "/api/models") == 3);

    SECTION("but gives up after the retries, without calling the FPP unreachable") {
        srv.Get("/api/models", "", 503);
        auto g = MakeFpp(srv, 10);
        CHECK_FALSE(g->GetURLAsString("/api/models", val));
        CHECK(srv.Count("GET", "/api/models") == 3 + 4);
        CHECK_FALSE(g->IsUnreachable());
        REQUIRE(g->messages.size() == 1);
        CHECK_THAT(g->messages.front(), ContainsSubstring("Response Code: 503"));
    }
    SECTION("other answers are final") {
        auto g = MakeFpp(srv, 10);
        CHECK_FALSE(g->GetURLAsString("/api/missing", val));
        CHECK(srv.Count("GET", "/api/missing") == 1);
    }
}

TEST_CASE("An FPP that never answers is reported once and then skipped", "[fpp3][resilience]") {
    auto f = MakeFppAt("127.0.0.1:" + std::to_string(ClosedPort()));
    std::string val;
    CHECK_FALSE(f->GetURLAsString("/api/configfile/a.json", val));
    CHECK(f->IsUnreachable());
    REQUIRE(f->messages.size() == 1);
    CHECK_THAT(f->messages.front(), StartsWith("ERROR - Not responding"));
    // curl's reason is shown, not just a code 0
    CHECK_THAT(f->messages.front(), ContainsSubstring("onnect"));

    // the rest of the upload fails at once and adds nothing
    CHECK_FALSE(f->GetURLAsString("/api/configfile/b.json", val));
    CHECK(f->PostToURL("/api/configfile/b.json", "x") == 0);
    CHECK(f->Restart());
    f->UpdateChannelRanges();
    CHECK(f->messages.size() == 1);

    f->ResetUnreachable();
    CHECK_FALSE(f->IsUnreachable());
}

TEST_CASE("Requests to an unreachable FPP don't reach it", "[fpp3][resilience]") {
    FppServer srv;
    srv.Drop("GET", "/api/configfile/a.json", 100);
    auto f = MakeFpp(srv, 10);
    std::string val;
    CHECK_FALSE(f->GetURLAsString("/api/configfile/a.json", val));
    CHECK(srv.Count("GET", "/api/configfile/a.json") == 4);
    CHECK(f->IsUnreachable());
    int const before = (int)srv.Requests().size();
    f->PostToURL("/api/models", "{}", "application/json");
    f->GetURLAsString("/api/system/info", val);
    CHECK((int)srv.Requests().size() == before);
}

TEST_CASE("FPP doesn't send a config file whose current copy it couldn't read", "[fpp3][resilience][models]") {
    FppShow s;
    s.OnPort("A", "ws2811", 1, 10, "!Ctl:1");
    s.Recalc();
    FppServer srv;
    srv.Get("/api/configfile/xlights-submodels.json", "", 503);
    srv.Get("/api/configfile/xlights-modelgroups.json", "", 503);
    auto f = MakeFpp(srv, 10);
    f->UploadSubModelsAndGroups(&s.mm, 1, 100);
    CHECK_FALSE(srv.Has("POST", "/api/configfile/xlights-submodels.json"));
    CHECK_FALSE(srv.Has("POST", "/api/configfile/xlights-modelgroups.json"));
    CHECK_FALSE(f->restartNeeded);
    CHECK(CountStarting(f->messages, "ERROR - Could not read") == 2);

    // a file that isn't there yet is sent
    FppServer fresh;
    auto g = MakeFpp(fresh, 10);
    g->UploadSubModelsAndGroups(&s.mm, 1, 100);
    CHECK(fresh.Has("POST", "/api/configfile/xlights-submodels.json"));
    CHECK(g->restartNeeded);
}

TEST_CASE("FPP models upload keeps the models defined on the FPP", "[fpp3][resilience][models]") {
    FppShow s;
    s.OnPort("A", "ws2811", 1, 10, "!Ctl:1");
    s.Recalc();
    FppServer srv;
    auto const mine = nlohmann::json::array({ { { "Name", "Mine" }, { "StartChannel", 9000 }, { "ChannelCount", 3 } } });

    SECTION("when they can be read, they are sent back") {
        srv.GetJson("/api/models", mine);
        auto f = MakeFpp(srv, 10);
        auto maps = f->CreateModelMemoryMap(&s.mm, 0, std::numeric_limits<int32_t>::max());
        f->UploadModels(maps);
        auto sent = srv.LastJson("POST", "/api/models");
        bool hasMine = false;
        for (auto& m : sent["models"]) {
            hasMine |= m["Name"] == "Mine";
        }
        CHECK(hasMine);
        CHECK(f->restartNeeded);
    }
    SECTION("when the FPP is busy the models aren't sent") {
        srv.Get("/api/models", "", 503);
        auto f = MakeFpp(srv, 10);
        auto maps = f->CreateModelMemoryMap(&s.mm, 0, std::numeric_limits<int32_t>::max());
        f->UploadModels(maps);
        INFO(Joined(f->messages));
        CHECK_FALSE(srv.Has("POST", "/api/models"));
        CHECK_FALSE(f->restartNeeded);
        CHECK(CountStarting(f->messages, "ERROR - Could not read the models") == 1);
    }
    SECTION("nor when the answer was cut off") {
        srv.Get("/api/models", R"([{"Name":"Mine","StartCh)");
        auto f = MakeFpp(srv, 10);
        auto maps = f->CreateModelMemoryMap(&s.mm, 0, std::numeric_limits<int32_t>::max());
        f->UploadModels(maps);
        CHECK_FALSE(srv.Has("POST", "/api/models"));
        CHECK_FALSE(f->restartNeeded);
    }
    SECTION("nor when the FPP stops answering") {
        srv.Drop("GET", "/api/models", 100);
        auto f = MakeFpp(srv, 10);
        auto maps = f->CreateModelMemoryMap(&s.mm, 0, std::numeric_limits<int32_t>::max());
        f->UploadModels(maps);
        CHECK_FALSE(srv.Has("POST", "/api/models"));
        CHECK(f->IsUnreachable());
        CHECK(f->messages.size() == 1);
    }
    SECTION("an FPP without the models API has none to keep") {
        auto f = MakeFpp(srv, 10);
        auto maps = f->CreateModelMemoryMap(&s.mm, 0, std::numeric_limits<int32_t>::max());
        f->UploadModels(maps);
        CHECK(srv.Has("POST", "/api/models"));
    }
    SECTION("an overlay file that can't be read isn't replaced") {
        srv.GetJson("/api/models", mine);
        srv.Get("/api/configfile/model-overlays.json", "", 502);
        auto f = MakeFpp(srv, 10);
        auto maps = f->CreateModelMemoryMap(&s.mm, 0, std::numeric_limits<int32_t>::max());
        f->UploadModels(maps);
        CHECK_FALSE(srv.Has("POST", "/api/models"));
        CHECK_FALSE(f->restartNeeded);
    }
}

TEST_CASE("FPP restart uses POST from FPP 10.3", "[fpp3][resilience][restart]") {
    FppServer srv;
    srv.Get("/api/system/fppd/restart?quick=1", R"({"status":"OK"})");
    auto f = MakeFpp(srv, 10, 3);
    f->SetRestartFlag(true, "test");
    CHECK_FALSE(f->Restart(true));
    CHECK(srv.Has("POST", "/api/system/fppd/restart?quick=1"));
    CHECK_FALSE(srv.Has("GET", "/api/system/fppd/restart?quick=1"));
    CHECK_FALSE(f->restartNeeded);
    CHECK(f->restartPending);

    auto g = MakeFpp(srv, 10, 2);
    g->SetRestartFlag(true);
    CHECK_FALSE(g->Restart(true));
    CHECK(srv.Count("GET", "/api/system/fppd/restart?quick=1") == 1);
}

TEST_CASE("A failed restart leaves FPP's restart flag set", "[fpp3][resilience][restart]") {
    FppServer srv;
    srv.Get("/api/system/fppd/restart?quick=1", "", 500);
    auto f = MakeFpp(srv, 9);
    f->SetRestartFlag(true);
    REQUIRE(srv.Count("PUT", "/api/settings/restartFlag") == 1);
    CHECK(f->Restart(true));
    CHECK(f->restartNeeded);
    CHECK_FALSE(f->restartPending);
    // only the PUT that set it
    CHECK(srv.Count("PUT", "/api/settings/restartFlag") == 1);
    REQUIRE(f->messages.size() == 1);
    CHECK_THAT(f->messages.front(), ContainsSubstring("Could not restart fppd"));
}

TEST_CASE("Channel ranges are read once the restarted fppd is back", "[fpp3][resilience][restart]") {
    FppServer srv;
    srv.Get("/api/system/fppd/restart?quick=1", R"({"status":"OK"})");
    srv.Get("/api/fppd/status", R"({"status":0})");
    srv.Get("/api/system/info", R"({"channelRanges":"0-99"})");

    SECTION("fppd down for a while") {
        srv.FailEarly("GET", "/api/fppd/status", 503, 3);
        auto f = MakeFpp(srv, 10);
        f->SetRestartFlag(true);
        REQUIRE_FALSE(f->Restart(true));
        f->UpdateChannelRanges();
        INFO(srv.All());
        CHECK(srv.Count("GET", "/api/fppd/status") == 4);
        CHECK_FALSE(f->restartPending);
        CHECK_THAT(f->ranges, ContainsSubstring("0-99"));
        CHECK(f->messages.empty());
    }
    SECTION("fppd never comes back") {
        srv.FailEarly("GET", "/api/fppd/status", 503, 1000);
        auto f = MakeFpp(srv, 10);
        f->restartWaitMs = 800;
        f->SetRestartFlag(true);
        REQUIRE_FALSE(f->Restart(true));
        f->UpdateChannelRanges();
        CHECK(CountStarting(f->messages, "WARNING - fppd had not finished restarting") == 1);
        // the status polls don't call the FPP unreachable or add their own errors
        CHECK_FALSE(f->IsUnreachable());
    }
    SECTION("no restart, no wait") {
        auto f = MakeFpp(srv, 10);
        f->UpdateChannelRanges();
        CHECK_FALSE(srv.Has("GET", "/api/fppd/status"));
        CHECK_THAT(f->ranges, ContainsSubstring("0-99"));
    }
}

TEST_CASE("CurlManager holds a delayed transfer back", "[fpp3][resilience][curl]") {
    FppServer srv;
    srv.Get("/x", "ok");
    InitLoggers();
    bool done = false;
    long rc = 0;
    CURL* c = CurlManager::INSTANCE.createCurl("http://" + srv.Address() + "/x");
    auto start = std::chrono::steady_clock::now();
    CurlManager::INSTANCE.addCURL("http://" + srv.Address() + "/x", c, [&](CURL* e) {
        done = true;
        curl_easy_getinfo(e, CURLINFO_RESPONSE_CODE, &rc);
    }, true, 250);
    CHECK(CurlManager::INSTANCE.processCurls(0));
    CHECK_FALSE(srv.Has("GET", "/x"));
    DrainCurls();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    CHECK(done);
    CHECK(rc == 200);
    CHECK(ms >= 240);
}

#endif
