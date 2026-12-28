/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// A user name and password typed as part of a controller's address stay out of the log.
#ifndef _WIN32

#include "test_fpp3_common.h"

#include "outputs/E131Output.h"
#include "support/LogCapture.h"
#include "utils/LogFormat.h"

using namespace fpp3;

namespace {

// ResolveIP doesn't look up a name that starts with a digit, so no DNS request goes out.
const std::string ADDRESS = "1me:SECRET@127.0.0.1:1";

std::vector<std::shared_ptr<spdlog::logger>> Loggers() {
    InitLoggers();
    return { spdlog::default_logger(), spdlog::get("curl"), spdlog::get("work") };
}

bool Has(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

} // namespace

TEST_CASE("Starting output to an address that doesn't open keeps its password out of the log", "[log_passwords]") {
    OutputManager om;
    auto* c = new ControllerEthernet(&om);
    c->SetProtocol(OUTPUT_E131);
    c->SetIP(ADDRESS);
    om.AddController(c);

    LogCapture log(Loggers(), MakeLogFormatter());
    om.StartOutput();
    om.StopOutput();
    CAPTURE(log.Text());
    CHECK(Has(log.Text(), "An error occurred opening output 1 (***@127.0.0.1:1)."));
    CHECK_FALSE(Has(log.Text(), "SECRET"));
}

TEST_CASE("FPP Connect keeps the passwords of the addresses it uses out of the log", "[log_passwords]") {
    LogCapture log(Loggers(), MakeLogFormatter());
    FPP fpp(ADDRESS, "", "");
    fpp.ipAddress = ADDRESS;
    fpp.sysInfoLoaded = true;
    fpp.retryDelaysMs = { 1 };

    std::string val;
    CHECK_FALSE(fpp.GetURLAsString("/api/system/info", val));
    fpp.ResetUnreachable();
    fpp.PostToURL("/api/proxies/me:SECRET@10.0.0.2", "", "text/plain");
    CAPTURE(log.Text());
    CHECK(Has(log.Text(), "FPPConnect GET http://***@127.0.0.1:1/api/system/info"));
    CHECK(Has(log.Text(), "is not responding"));
    CHECK_FALSE(Has(log.Text(), "SECRET"));
    // what the user sees keeps the address as it was typed
    REQUIRE_FALSE(fpp.messages.empty());
    CHECK(Has(fpp.messages.front(), ADDRESS));
}

#endif
