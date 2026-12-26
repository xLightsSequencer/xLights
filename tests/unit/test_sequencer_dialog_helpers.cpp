#include <catch2/catch_test_macros.hpp>

#include "utils/SequencerDialogHelpers.h"

using SequencerDialogs::CanvasRowsToTick;
using SequencerDialogs::LatestEffectEndMS;

using Rows = std::vector<int>;

TEST_CASE("Effect Timing reaches the end of a long sequence", "[sequencer_dialogs]") {
    // 50000 frames, the old limit, are 1250000 ms at 40 fps.
    CHECK(LatestEffectEndMS(1800000, 1501000, 25) == 1800000);
    CHECK(LatestEffectEndMS(60000, 2000, 25) == 60000);
}

TEST_CASE("Effect Timing keeps an effect that ends after the sequence", "[sequencer_dialogs]") {
    CHECK(LatestEffectEndMS(60000, 75000, 25) == 75000);
}

TEST_CASE("Effect Timing limit is on a frame and leaves room for one", "[sequencer_dialogs]") {
    CHECK(LatestEffectEndMS(60010, 2000, 25) == 60025);
    CHECK(LatestEffectEndMS(1000, 990, 33) == 1023);
    CHECK(LatestEffectEndMS(0, 0, 50) == 50);
}

TEST_CASE("Canvas selection ticks the saved layers", "[sequencer_dialogs]") {
    CHECK(CanvasRowsToTick("0|2", 4, false) == Rows{ 0, 2 });
    CHECK(CanvasRowsToTick("", 4, false).empty());
}

TEST_CASE("Canvas selection: Blend is the last row", "[sequencer_dialogs]") {
    CHECK(CanvasRowsToTick("1|Blend", 4, true) == Rows{ 1, 3 });
}

TEST_CASE("Canvas selection: Blend without its row does not tick the first layer", "[sequencer_dialogs]") {
    CHECK(CanvasRowsToTick("2|Blend", 3, false) == Rows{ 2 });
    CHECK(CanvasRowsToTick("Blend", 3, false).empty());
}

TEST_CASE("Canvas selection leaves out what has no row", "[sequencer_dialogs]") {
    CHECK(CanvasRowsToTick("1|7|-1|x|", 3, false) == Rows{ 1 });
}
