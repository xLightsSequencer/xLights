/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// A user name and password typed as part of a controller's address stay out of the log,
// also in the lines the controller classes, FPP Connect and discovery write themselves.
#ifndef _WIN32

#include "test_fpp3_common.h"

#include <catch2/catch_template_test_macros.hpp>

#include "controllers/AlphaPix.h"
#include "controllers/Experience.h"
#include "controllers/Falcon.h"
#include "controllers/HinksPix.h"
#include "controllers/ILightThat.h"
#include "controllers/J1Sys.h"
#include "controllers/Minleon.h"
#include "controllers/PowerDMX.h"
#include "controllers/SanDevices.h"
#include "controllers/WLED.h"
#include "support/LogCapture.h"
#include "utils/AppCallbacks.h"

using namespace fpp3;

namespace {

// Port 1 of this machine: nothing answers there.
const std::string HOST = "127.0.0.1:1";
const std::string ADDRESS = "me:SECRET@" + HOST;

std::vector<std::shared_ptr<spdlog::logger>> Loggers() {
    InitLoggers();
    return { spdlog::default_logger(), spdlog::get("curl"), spdlog::get("work") };
}

bool Has(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

template <class T>
void CheckController(const std::string& ip, const std::string& proxy) {
    LogCapture log(Loggers());
    if constexpr (std::is_constructible_v<T, std::string, std::string>) {
        T controller(ip, proxy);
    } else {
        T controller(ip, proxy, "");
    }
    CAPTURE(ip, proxy, log.Text());
    CHECK_FALSE(Has(log.Text(), "SECRET"));
    CHECK(Has(log.Text(), "***@" + HOST));
}

} // namespace

TEMPLATE_TEST_CASE("A controller keeps a password in its address out of the log", "[log_passwords]",
                   AlphaPix, Experience, Falcon, HinksPix, ILightThat, J1Sys, Minleon, PowerDMX, SanDevices, WLED) {
    CheckController<TestType>(ADDRESS, "");
    CheckController<TestType>(ADDRESS, HOST);
}

TEST_CASE("FPP Connect keeps a password in the address out of the log", "[log_passwords]") {
    LogCapture log(Loggers());
    FPP fpp(ADDRESS, "", "");
    fpp.ipAddress = ADDRESS;
    fpp.sysInfoLoaded = true;
    fpp.retryDelaysMs = { 1 };

    std::string val;
    CHECK_FALSE(fpp.GetURLAsString("/api/system/info", val));
    CAPTURE(log.Text());
    CHECK(Has(log.Text(), "trying again"));
    CHECK(Has(log.Text(), "is not responding"));
    CHECK(Has(log.Text(), "FPPConnect GET http://***@" + HOST + "/api/system/info"));
    CHECK_FALSE(Has(log.Text(), "SECRET"));
}

TEST_CASE("FPP Connect keeps a password in the address out of the log when the FPP answers", "[log_passwords]") {
    FppServer srv;
    srv.Get("/api/system/info", "{}");
    LogCapture log(Loggers());
    FPP fpp("me:SECRET@" + srv.Address(), "", "");
    fpp.ipAddress = "me:SECRET@" + srv.Address();
    fpp.sysInfoLoaded = true;

    std::string val;
    CHECK(fpp.GetURLAsString("/api/system/info", val));
    CAPTURE(log.Text());
    CHECK(Has(log.Text(), "FPPConnect GET http://***@" + srv.Address() + "/api/system/info"));
    CHECK_FALSE(Has(log.Text(), "SECRET"));
}

TEST_CASE("Discovery keeps a password in an address out of the log", "[log_passwords]") {
    LogCapture log(Loggers());
    OutputManager om;
    Discovery d(&om);
    bool done = false;
    d.AddCurl(ADDRESS, "/json/info", [&done](int, const std::string&, const std::string&) {
        done = true;
        return true;
    });
    while (!done && CurlManager::INSTANCE.processCurls(CurlManager::PUMP_WAIT_MS)) {
    }
    CAPTURE(log.Text());
    CHECK(done);
    CHECK(Has(log.Text(), "Discovery CURL Callback"));
    CHECK_FALSE(Has(log.Text(), "SECRET"));
}

TEST_CASE("A message shown to the user keeps its address, the log line doesn't", "[log_passwords]") {
    LogCapture log(Loggers());
    std::string shown;
    AppCallbacks::SetDisplayMessageCallback([&shown](AppCallbacks::DisplayMessageLevel, const std::string& msg) { shown = msg; });
    AppCallbacks::DisplayError("Could not connect to " + ADDRESS + ".");
    AppCallbacks::SetDisplayMessageCallback(nullptr);
    CAPTURE(log.Text());
    CHECK(shown == "Could not connect to " + ADDRESS + ".");
    CHECK(Has(log.Text(), "DisplayError: Could not connect to ***@" + HOST + "."));
}

#endif
