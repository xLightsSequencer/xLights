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

#include "utils/CloudDownloadStall.h"

namespace {
using ms = std::chrono::milliseconds;
constexpr auto L = CloudFileState::Local;
constexpr auto D = CloudFileState::Downloading;
constexpr auto E = CloudFileState::Error;
constexpr auto W = CloudFileState::Waiting;

CloudDownloadStallCheck MakeCheck() {
    return CloudDownloadStallCheck(ms(10000), ms(60000), ms(1000));
}
}

TEST_CASE("Cloud download that never starts stalls after the start timeout", "[cloud]") {
    auto check = MakeCheck();
    CHECK_FALSE(check.Stalled({ W, W }, ms(0)));
    CHECK_FALSE(check.Stalled({ W, W }, ms(9950)));
    CHECK(check.Stalled({ W, W }, ms(10000)));
}

TEST_CASE("A file queued behind one that is downloading is not stalled", "[cloud]") {
    auto check = MakeCheck();
    for (int t = 0; t <= 30000; t += 50) {
        CHECK_FALSE(check.Stalled({ D, W }, ms(t)));
    }
    // The first file lands; the queued one gets a fresh start timeout from there.
    CHECK_FALSE(check.Stalled({ L, W }, ms(30050)));
    CHECK_FALSE(check.Stalled({ W }, ms(40000)));
    CHECK(check.Stalled({ W }, ms(40050)));
}

TEST_CASE("The queued file starting keeps the wait going", "[cloud]") {
    auto check = MakeCheck();
    CHECK_FALSE(check.Stalled({ D, W }, ms(5000)));
    CHECK_FALSE(check.Stalled({ L, W }, ms(8000)));
    CHECK_FALSE(check.Stalled({ D }, ms(17000)));
    CHECK_FALSE(check.Stalled({ D }, ms(59950)));
}

TEST_CASE("A download that never finishes stops at the max wait", "[cloud]") {
    auto check = MakeCheck();
    CHECK_FALSE(check.Stalled({ D }, ms(59950)));
    CHECK(check.Stalled({ D }, ms(60000)));
}

TEST_CASE("A download error stalls after the error grace", "[cloud]") {
    auto check = MakeCheck();
    CHECK_FALSE(check.Stalled({ E, D }, ms(500)));
    CHECK(check.Stalled({ E, D }, ms(1000)));
}
