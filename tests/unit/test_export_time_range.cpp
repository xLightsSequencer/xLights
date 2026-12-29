#include <catch2/catch_test_macros.hpp>

#include "render/ExportTimeRange.h"

// The "start" / "end" arguments of exportVideoPreview, as frames of a 50 ms,
// 200-frame (10 s) sequence.

namespace {

std::optional<ExportFrameRange> Range(const std::string& start, const std::string& end, std::string& error) {
    return ResolveExportFrameRange(start, end, 50, 200, error);
}

} // namespace

TEST_CASE("Export range: no start or end is the whole sequence", "[export][range]") {
    std::string error;
    auto r = Range("", "", error);
    REQUIRE(r);
    CHECK(error.empty());
    CHECK(r->startFrame == 0);
    CHECK(r->frameCount == 200);

    r = Range("null", "null", error);
    REQUIRE(r);
    CHECK(r->startFrame == 0);
    CHECK(r->frameCount == 200);
}

TEST_CASE("Export range: a section of the sequence", "[export][range]") {
    std::string error;
    auto r = Range("2000", "5000", error);
    REQUIRE(r);
    CHECK(r->startFrame == 40);
    CHECK(r->frameCount == 60);

    // Only a start: to the end of the sequence.
    r = Range("9000", "", error);
    REQUIRE(r);
    CHECK(r->startFrame == 180);
    CHECK(r->frameCount == 20);

    // Only an end: from the start.
    r = Range("", "1000", error);
    REQUIRE(r);
    CHECK(r->startFrame == 0);
    CHECK(r->frameCount == 20);

    // Times between frames take the frame playing at the start and every
    // frame that starts before the end.
    r = Range(" 2010 ", "2060.5", error);
    REQUIRE(r);
    CHECK(r->startFrame == 40);
    CHECK(r->frameCount == 2);

    // A fraction rounds the start down and the end up, so an end just past a
    // frame's start includes that frame, and a sub-millisecond range is kept.
    r = Range("2000", "2050.5", error);
    REQUIRE(r);
    CHECK(r->startFrame == 40);
    CHECK(r->frameCount == 2);
    r = Range("2049.9", "2050.0", error);
    REQUIRE(r);
    CHECK(r->startFrame == 40);
    CHECK(r->frameCount == 1);
    r = Range("2000.2", "2000.7", error);
    REQUIRE(r);
    CHECK(r->startFrame == 40);
    CHECK(r->frameCount == 1);

    // A range shorter than a frame still exports the frame playing then.
    r = Range("2010", "2020", error);
    REQUIRE(r);
    CHECK(r->startFrame == 40);
    CHECK(r->frameCount == 1);
}

TEST_CASE("Export range: clamped to the sequence", "[export][range]") {
    std::string error;
    auto r = Range("-500", "999999", error);
    REQUIRE(r);
    CHECK(error.empty());
    CHECK(r->startFrame == 0);
    CHECK(r->frameCount == 200);

    // Far past the end; does not overflow.
    r = Range("+0", "99999999999999999999999", error);
    REQUIRE(r);
    CHECK(r->startFrame == 0);
    CHECK(r->frameCount == 200);

    r = Range("9990", "20000", error);
    REQUIRE(r);
    CHECK(r->startFrame == 199);
    CHECK(r->frameCount == 1);
}

TEST_CASE("Export range: refused ranges", "[export][range]") {
    std::string error;
    CHECK_FALSE(Range("5000", "2000", error));
    CHECK(error.find("must be after 'start'") != std::string::npos);

    CHECK_FALSE(Range("3000", "3000", error));
    CHECK(error.find("must be after 'start'") != std::string::npos);

    // Compared before rounding: equal fractional times are an empty range.
    CHECK_FALSE(Range("2000.5", "2000.50", error));
    CHECK(error == "'end' (2000.50 ms) must be after 'start' (2000.5 ms).");
    CHECK_FALSE(Range("2000.7", "2000.2", error));
    // Finer than the parser's 1e-9 ms is still after.
    CHECK(Range("2000", "2000.0000000001", error));
    CHECK_FALSE(Range("2000.0000000001", "2000", error));
    CHECK_FALSE(Range("-0.5", "-0.25", error));
    CHECK(error.find("before the start of the sequence") != std::string::npos);
    auto r = Range("-0.5", "0.25", error); // clamped to the first frame
    REQUIRE(r);
    CHECK(r->startFrame == 0);
    CHECK(r->frameCount == 1);

    CHECK_FALSE(Range("10000", "", error));
    CHECK(error.find("past the end of the sequence (10000 ms)") != std::string::npos);

    CHECK_FALSE(Range("", "-10", error));
    CHECK(error.find("before the start of the sequence") != std::string::npos);

    CHECK_FALSE(Range("1:30", "", error));
    CHECK(error == "'start' must be a time in milliseconds, not \"1:30\".");

    CHECK_FALSE(Range("", "abc", error));
    CHECK(error.find("'end' must be a time") != std::string::npos);

    // Only plain decimal milliseconds; a decimal comma is not a separator.
    CHECK_FALSE(Range("inf", "", error));
    CHECK_FALSE(Range("nan", "", error));
    CHECK_FALSE(Range("1e3", "", error));
    CHECK_FALSE(Range("0x10", "", error));
    CHECK_FALSE(Range("2000,5", "", error));
    CHECK_FALSE(Range(".", "", error));
    CHECK_FALSE(Range("-", "", error));

    CHECK_FALSE(ResolveExportFrameRange("", "", 50, 0, error));
    CHECK(error == "The sequence has no frames to export.");
    CHECK_FALSE(ResolveExportFrameRange("", "", 0, 200, error));

    // A good call after a refused one clears the old message.
    CHECK(Range("0", "100", error));
    CHECK(error.empty());
}

TEST_CASE("Export flag: true, false or not given", "[export][flag]") {
    std::string error;
    for (const char* v : { "true", "1", " true ", "1.0", "1.000000" }) {
        CAPTURE(v);
        auto f = ReadExportFlag(v, "wholeLayout", error);
        REQUIRE(f);
        CHECK(*f);
        CHECK(error.empty());
    }
    for (const char* v : { "", "null", "false", "0", "0.0", "0.000000" }) {
        CAPTURE(v);
        auto f = ReadExportFlag(v, "wholeLayout", error);
        REQUIRE(f);
        CHECK_FALSE(*f);
        CHECK(error.empty());
    }
}

TEST_CASE("Export flag: anything else is refused, not taken for false", "[export][flag]") {
    std::string error;
    for (const char* v : { "yes", "True", "2", "truee", "{}", "1.5", "2.0", "1.", "1.0x", "0.000001" }) {
        CAPTURE(v);
        CHECK_FALSE(ReadExportFlag(v, "wholeLayout", error));
        CHECK(error == std::string("'wholeLayout' must be true or false, not \"") + v + "\".");
    }

    // A good call after a refused one clears the old message.
    CHECK(ReadExportFlag("false", "wholeLayout", error));
    CHECK(error.empty());
}

TEST_CASE("Export colour range: limited by default, or full", "[export][flag]") {
    std::string error;
    for (const char* v : { "", "null", "limited", " limited " }) {
        CAPTURE(v);
        auto r = ReadExportLimitedRange(v, error);
        REQUIRE(r);
        CHECK(*r);
        CHECK(error.empty());
    }
    auto full = ReadExportLimitedRange("full", error);
    REQUIRE(full);
    CHECK_FALSE(*full);
    CHECK(error.empty());

    for (const char* v : { "Full", "tv", "pc", "1", "true", "limitedx" }) {
        CAPTURE(v);
        CHECK_FALSE(ReadExportLimitedRange(v, error));
        CHECK(error == std::string("'range' must be \"limited\" or \"full\", not \"") + v + "\".");
    }
    // A good call after a refused one clears the old message.
    CHECK(ReadExportLimitedRange("full", error));
    CHECK(error.empty());
}

TEST_CASE("Export number: a value within its limits", "[export]") {
    std::string error;
    CHECK(ReadExportNumber("", "size", 0.5, 4.0, 1.0, error) == 1.0);
    CHECK(ReadExportNumber("null", "size", 0.5, 4.0, 1.0, error) == 1.0);
    CHECK(ReadExportNumber(" 2.500000 ", "size", 0.5, 4.0, 1.0, error) == 2.5);
    CHECK(error.empty());
    for (const char* bad : { "0.4", "5", "big", "2x", "1,5", "nan", "inf" }) {
        CAPTURE(bad);
        CHECK_FALSE(ReadExportNumber(bad, "size", 0.5, 4.0, 1.0, error));
        CHECK_FALSE(error.empty());
    }
}
