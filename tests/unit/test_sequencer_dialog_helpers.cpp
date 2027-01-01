#include <catch2/catch_test_macros.hpp>

#include "utils/SequencerDialogHelpers.h"

using SequencerDialogs::CanvasRowsToTick;
using SequencerDialogs::FramesPerSecondText;
using SequencerDialogs::HasOneFrame;
using SequencerDialogs::LatestEffectEndMS;
using SequencerDialogs::WhatWizardDoneMakes;
using SequencerDialogs::WizardCanCreate;
using SequencerDialogs::WizardDefaultFrameRate;
using SequencerDialogs::WizardDone;
using SequencerDialogs::WizardDurationText;
using SequencerDialogs::WizardSecondsText;
using SequencerDialogs::WizardTakesDuration;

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
    CHECK(WhatWizardDoneMakes("Media", "47.350", 50, true, "All Models") == WizardDone::AllModels);
    CHECK(WhatWizardDoneMakes("Animation", "30", 50, false, "Matrix") == WizardDone::View);
    CHECK(WhatWizardDoneMakes("Animation", "30", 50, false, "Empty") == WizardDone::NoModels);
    for (const char* view : { "All Models", "Matrix", "Empty" }) {
        CAPTURE(view);
        CHECK(WhatWizardDoneMakes("Effect", "30", 50, false, view) == WizardDone::NoModels);
    }
}

TEST_CASE("New sequence wizard says why Done is off", "[sequencer_dialogs]") {
    CHECK(WhatWizardDoneMakes("Media", "0.000", 50, true, "All Models") == WizardDone::NoAudio);
    CHECK(WhatWizardDoneMakes("Media", "0.000", 50, false, "All Models") == WizardDone::NoAudioFile);
    // An animation that is made musical keeps its length until there is an audio file.
    CHECK(WhatWizardDoneMakes("Media", "30.000", 50, false, "All Models") == WizardDone::NoAudioFile);
    for (const char* type : { "Animation", "Effect" }) {
        CAPTURE(type);
        // The path of the audio stays in its field when the type is changed.
        CHECK(WhatWizardDoneMakes(type, "0.000", 50, true, "All Models") == WizardDone::WrongDuration);
        CHECK(WhatWizardDoneMakes(type, "45,5", 50, false, "All Models") == WizardDone::WrongDuration);
        CHECK(WhatWizardDoneMakes(type, "0.01", 1000, false, "All Models") == WizardDone::WrongDuration);
    }
}

TEST_CASE("New sequence wizard makes at least one frame", "[sequencer_dialogs]") {
    for (const char* type : { "Animation", "Effect", "Media" }) {
        CAPTURE(type);
        CHECK(WhatWizardDoneMakes(type, "0.5", 1000, true, "Empty") == WizardDone::ShorterThanFrame);
        CHECK(WhatWizardDoneMakes(type, "0.999", 1000, true, "Empty") == WizardDone::ShorterThanFrame);
        CHECK(WhatWizardDoneMakes(type, "1", 1000, true, "Empty") == WizardDone::NoModels);
        CHECK(WhatWizardDoneMakes(type, "0.05", 100, true, "Empty") == WizardDone::ShorterThanFrame);
        CHECK(WhatWizardDoneMakes(type, "0.05", 50, true, "Empty") == WizardDone::NoModels);
        CHECK(WhatWizardDoneMakes(type, "0.05", 25, true, "Empty") == WizardDone::NoModels);
    }
    CHECK_FALSE(HasOneFrame(0, 0));
    CHECK_FALSE(HasOneFrame(49, 50));
    CHECK(HasOneFrame(50, 50));
}

TEST_CASE("New sequence wizard can only create without a problem", "[sequencer_dialogs]") {
    for (WizardDone problem : { WizardDone::NoAudio, WizardDone::NoAudioFile, WizardDone::WrongDuration, WizardDone::ShorterThanFrame }) {
        CAPTURE((int)problem);
        CHECK_FALSE(WizardCanCreate(problem));
    }
    for (WizardDone made : { WizardDone::NoModels, WizardDone::AllModels, WizardDone::View }) {
        CAPTURE((int)made);
        CHECK(WizardCanCreate(made));
    }
}

TEST_CASE("New sequence wizard shows a frame interval in seconds", "[sequencer_dialogs]") {
    CHECK(WizardSecondsText(1000) == "1");
    CHECK(WizardSecondsText(100) == "0.1");
    CHECK(WizardSecondsText(55) == "0.055");
}

TEST_CASE("New sequence wizard shows a duration without needless zeros", "[sequencer_dialogs]") {
    CHECK(WizardDurationText("30.000") == "30");
    CHECK(WizardDurationText("45.500") == "45.5");
    CHECK(WizardDurationText("0.050") == "0.05");
    CHECK(WizardDurationText("0.000") == "0");
    for (const char* same : { "", "100", "3600", "45,500", "abc.0" }) {
        CAPTURE(same);
        CHECK(WizardDurationText(same) == same);
    }
}

TEST_CASE("New sequence wizard takes only a whole number of seconds or one with a point", "[sequencer_dialogs]") {
    for (const char* good : { "30", "45.5", "45.", ".5", "0.05", " 60 ", "3600", "86400" }) {
        CAPTURE(good);
        CHECK(WizardTakesDuration(good));
    }
    for (const char* wrong : { "", " ", ".", "0", "0.000", "0.04", "-30", "abc", "30 s", "45,5", "1,000", "1.2.3", "1e3", "inf", "nan", "0x10" }) {
        CAPTURE(wrong);
        CHECK_FALSE(WizardTakesDuration(wrong));
    }
}
