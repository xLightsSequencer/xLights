/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <catch2/catch_test_macros.hpp>

#include <chrono>

#include "support/TempDir.h"
#include "utils/ExternalHooks.h"

// Files that are not in a cloud-synced folder must never trigger the startup
// "not downloaded" prompt, and must not wait out the timeout.
TEST_CASE("WaitForCloudDownloads treats local and missing files as local", "[cloud]") {
    TempDir dir;
    const std::string networks = dir.Write("xlights_networks.xml", "<Networks/>");
    const std::string missing = dir.File("xlights_rgbeffects.xml");

    auto start = std::chrono::steady_clock::now();
    CHECK(WaitForCloudDownloads({ networks, missing, std::string() }, 5000, 5000));
    auto elapsed = std::chrono::steady_clock::now() - start;
    CHECK(elapsed < std::chrono::seconds(1));
}

TEST_CASE("WaitForCloudDownloads with no paths succeeds", "[cloud]") {
    CHECK(WaitForCloudDownloads({}, 0, 0));
}
