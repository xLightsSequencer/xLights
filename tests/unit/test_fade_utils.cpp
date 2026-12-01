#include <catch2/catch_test_macros.hpp>

#include "utils/FadeUtils.h"

TEST_CASE("fade value parsing", "[fade]") {
    auto v = fade::Parse("");
    CHECK(v.valid);
    CHECK_FALSE(v.dynamic);
    CHECK(v.value == 0.0);

    v = fade::Parse("0.50");
    CHECK(v.valid);
    CHECK_FALSE(v.dynamic);
    CHECK(v.value == 0.5);

    v = fade::Parse(" 1.25 ");
    CHECK(v.valid);
    CHECK(v.value == 1.25);

    v = fade::Parse("-0.10");
    CHECK(v.valid);
    CHECK(v.value == -0.1);

    v = fade::Parse("*");
    CHECK(v.valid);
    CHECK(v.dynamic);
    CHECK(v.value == 1.0);

    v = fade::Parse("*/2");
    CHECK(v.valid);
    CHECK(v.dynamic);
    CHECK(v.value == 0.5);

    v = fade::Parse("*/3");
    CHECK(v.valid);
    CHECK(v.dynamic);
    CHECK(v.value > 0.333);
    CHECK(v.value < 0.334);

    v = fade::Parse("*/1.5");
    CHECK(v.valid);
    CHECK(v.dynamic);
    CHECK(v.value > 0.666);
    CHECK(v.value < 0.667);

    CHECK_FALSE(fade::Parse("abc").valid);
    CHECK_FALSE(fade::Parse("1.0x").valid);
    CHECK_FALSE(fade::Parse("*/0").valid);
    CHECK_FALSE(fade::Parse("*abc").valid);
}

TEST_CASE("fixed fade times are unchanged", "[fade]") {
    auto r = fade::Resolve("0.50", "0.75", 2.0);
    CHECK(r.inSeconds == 0.5);
    CHECK(r.outSeconds == 0.75);

    // Preserve the old behavior (and the Check Sequence warning) when a
    // fixed fade is longer than the effect.
    r = fade::Resolve("3.0", "0.0", 2.0);
    CHECK(r.inSeconds == 3.0);
    CHECK(r.outSeconds == 0.0);
}

TEST_CASE("dynamic fade times scale with the effect", "[fade]") {
    auto r = fade::Resolve("*", "0", 10.0);
    CHECK(r.inSeconds == 10.0);
    CHECK(r.outSeconds == 0.0);

    r = fade::Resolve("0", "*", 4.0);
    CHECK(r.inSeconds == 0.0);
    CHECK(r.outSeconds == 4.0);

    r = fade::Resolve("*", "*", 10.0);
    CHECK(r.inSeconds == 5.0);
    CHECK(r.outSeconds == 5.0);

    r = fade::Resolve("*/2", "*/2", 10.0);
    CHECK(r.inSeconds == 5.0);
    CHECK(r.outSeconds == 5.0);

    r = fade::Resolve("*/4", "*/4", 10.0);
    CHECK(r.inSeconds == 2.5);
    CHECK(r.outSeconds == 2.5);

    // A fixed fade reserves its part of the duration; the dynamic side takes
    // what is left.
    r = fade::Resolve("*", "2.0", 10.0);
    CHECK(r.inSeconds == 8.0);
    CHECK(r.outSeconds == 2.0);

    // Different dynamic fractions share proportionally when they would
    // otherwise overlap.
    r = fade::Resolve("*", "*/2", 9.0);
    CHECK(r.inSeconds == 6.0);
    CHECK(r.outSeconds == 3.0);
}

TEST_CASE("dynamic fade edge cases", "[fade]") {
    auto r = fade::Resolve("*", "*", 0.0);
    CHECK(r.inSeconds == 0.0);
    CHECK(r.outSeconds == 0.0);

    r = fade::Resolve("*abc", "0", 10.0);
    CHECK(r.inSeconds == 0.0);
    CHECK(r.outSeconds == 0.0);

    r = fade::Resolve("*abc", "*", 10.0);
    CHECK(r.inSeconds == 0.0);
    CHECK(r.outSeconds == 10.0);
}

TEST_CASE("fade seconds convert to frame steps", "[fade]") {
    CHECK(fade::SecondsToSteps(10.0, 50) == 200);
    CHECK(fade::SecondsToSteps(0.5, 50) == 10);
    CHECK(fade::SecondsToSteps(0.0, 50) == 0);
    CHECK(fade::SecondsToSteps(1.0, 0) == 0);
}
