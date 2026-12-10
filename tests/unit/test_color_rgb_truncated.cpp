#include <catch2/catch_test_macros.hpp>

#include "utils/Color.h"

TEST_CASE("xlColor rgb() with a missing closing parenthesis keeps its components", "[color]") {
    xlColor c;
    REQUIRE_NOTHROW(c = xlColor("rgb(1,2,3"));
    CHECK(c == xlColor(1, 2, 3));
}

TEST_CASE("xlColor truncated rgb() leaves missing components at zero", "[color]") {
    xlColor c;
    REQUIRE_NOTHROW(c = xlColor("rgb(1,2"));
    CHECK(c == xlColor(1, 2, 0));

    REQUIRE_NOTHROW(c = xlColor("rgb(1)"));
    CHECK(c == xlColor(1, 0, 0));
}

TEST_CASE("xlColor truncated rgba() does not throw", "[color]") {
    xlColor c;
    REQUIRE_NOTHROW(c = xlColor("rgba(1"));
    CHECK(c.Red() == 1);
    CHECK(c.Green() == 0);
    CHECK(c.Blue() == 0);

    REQUIRE_NOTHROW(c = xlColor("rgba(1,2,3"));
    CHECK(c.Red() == 1);
    CHECK(c.Green() == 2);
    CHECK(c.Blue() == 3);
}
