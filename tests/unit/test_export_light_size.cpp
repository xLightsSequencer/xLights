#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "render/ExportLightSize.h"

using Catch::Approx;

TEST_CASE("Export light size: follows the video's size over the pane's", "[export]") {
    CHECK(ExportLightSizeRatio(2160, 540, 1.0) == Approx(4.0));
    CHECK(ExportLightSizeRatio(720, 1440, 1.0) == Approx(0.5));
    CHECK(ExportLightSizeRatio(1080, 1080, 2.0) == Approx(1.0));
}

TEST_CASE("Export light size: a very short pane doesn't blow the lights up", "[export]") {
    CHECK(ExportLightSizeRatio(2160, 60, 1.0) == Approx(8.0));
    CHECK(ExportLightSizeRatio(2160, 0, 1.0) == Approx(8.0));
    // The limit is in logical units: 60 of them are 120 pixels here.
    CHECK(ExportLightSizeRatio(2160, 120, 2.0) == Approx(4.0));
    CHECK(ExportLightSizeRatio(0, 540, 1.0) == 1.0);
}

TEST_CASE("Export light size: the pixel the contexts add is scaled too", "[export]") {
    // Drawn as points + 1: 3 pixels on screen, 12 at four times the size.
    CHECK(ExportPointSize(2.0, 4.0) + 1.0 == Approx(12.0));
    CHECK(ExportPointSize(2.0, 1.0) == 2.0);
    CHECK(ExportPointSize(1.0, 0.1) == 1.0);
}
