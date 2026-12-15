#include <catch2/catch_test_macros.hpp>

#include "utils/Color.h"

TEST_CASE("xlColor truncated rgb() is treated as an unknown colour", "[color]") {
    for (const char* s : { "rgb(1,2,3", "rgb(1,2", "rgb(1", "rgb(" }) {
        INFO(s);
        xlColor c(9, 9, 9);
        REQUIRE_NOTHROW(c.SetFromString(s));
        CHECK(c == xlColor(0, 0, 0));
    }
}

TEST_CASE("xlColor truncated rgba() is treated as an unknown colour", "[color]") {
    for (const char* s : { "rgba(1,2,3", "rgba(1,2", "rgba(1" }) {
        INFO(s);
        xlColor c(9, 9, 9);
        REQUIRE_NOTHROW(c.SetFromString(s));
        CHECK(c.Red() == 0);
        CHECK(c.Green() == 0);
        CHECK(c.Blue() == 0);
    }
}

TEST_CASE("xlColor well-formed rgb() and rgba() parse as before", "[color]") {
    CHECK(xlColor("rgb(1,2,3)") == xlColor(1, 2, 3));
    xlColor a("rgba(10,20,30,0.5)");
    CHECK(a.Red() == 10);
    CHECK(a.Green() == 20);
    CHECK(a.Blue() == 30);
    CHECK(a.Alpha() == 127);
}
