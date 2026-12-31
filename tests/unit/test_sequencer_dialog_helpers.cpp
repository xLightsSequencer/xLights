#include <catch2/catch_test_macros.hpp>

#include "utils/SequencerDialogHelpers.h"

using SequencerDialogs::CanvasRowsToTick;
using SequencerDialogs::FramesPerSecondText;
using SequencerDialogs::LatestEffectEndMS;
using SequencerDialogs::WhatWizardDoneMakes;
using SequencerDialogs::WizardDefaultFrameRate;
using SequencerDialogs::WizardDone;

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

TEST_CASE("New sequence wizard marks one frame rate as the default", "[sequencer_dialogs]") {
    CHECK(WizardDefaultFrameRate(25) == 25);
    CHECK(WizardDefaultFrameRate(50) == 50);
    for (int none : { 0, -5 }) {
        CAPTURE(none);
        CHECK(WizardDefaultFrameRate(none) == 50);
    }
    for (int other : { 1, 24, 26, 40, 100, 1000 }) {
        CAPTURE(other);
        CHECK(WizardDefaultFrameRate(other) == 0);
    }
}

TEST_CASE("Frames per second are only rounded to a tenth", "[sequencer_dialogs]") {
    CHECK(FramesPerSecondText(25) == "40");
    CHECK(FramesPerSecondText(50) == "20");
    CHECK(FramesPerSecondText(40) == "25");
    CHECK(FramesPerSecondText(30) == "33.3");
    CHECK(FramesPerSecondText(33) == "30.3");
    CHECK(FramesPerSecondText(15) == "66.7");
    CHECK(FramesPerSecondText(999) == "1");
    CHECK(FramesPerSecondText(1000) == "1");
    CHECK(FramesPerSecondText(1) == "1000");
    CHECK(FramesPerSecondText(0) == "0");
}

TEST_CASE("New sequence wizard says what Done makes", "[sequencer_dialogs]") {
    CHECK(WhatWizardDoneMakes(true, "Media", true, "All Models") == WizardDone::AllModels);
    CHECK(WhatWizardDoneMakes(true, "Animation", false, "Matrix") == WizardDone::View);
    CHECK(WhatWizardDoneMakes(true, "Animation", false, "Empty") == WizardDone::NoModels);
    for (const char* view : { "All Models", "Matrix", "Empty" }) {
        CAPTURE(view);
        CHECK(WhatWizardDoneMakes(true, "Effect", false, view) == WizardDone::NoModels);
    }
}

TEST_CASE("New sequence wizard says why Done is off", "[sequencer_dialogs]") {
    CHECK(WhatWizardDoneMakes(false, "Media", true, "All Models") == WizardDone::NoAudio);
    CHECK(WhatWizardDoneMakes(false, "Media", false, "All Models") == WizardDone::NoLength);
    // The path of the audio stays in its field when the type is changed.
    CHECK(WhatWizardDoneMakes(false, "Animation", true, "All Models") == WizardDone::NoLength);
    CHECK(WhatWizardDoneMakes(false, "Effect", true, "All Models") == WizardDone::NoLength);
}
