#include <catch2/catch_test_macros.hpp>

#include "XmlSerializer/XmlSerializeFunctions.h"

using Grid = std::vector<std::vector<std::vector<int>>>;

TEST_CASE("ParseCustomModel keeps rows of a taller earlier layer", "[xmlserialize]") {
    Grid g = XmlSerialize::ParseCustomModel("1;2;3|4");
    REQUIRE(g.size() == 2);
    REQUIRE(g[0].size() == 3);
    REQUIRE(g[1].size() == 3);
    CHECK(g[0][0] == std::vector<int>{ 1 });
    CHECK(g[0][1] == std::vector<int>{ 2 });
    CHECK(g[0][2] == std::vector<int>{ 3 });
    CHECK(g[1][0] == std::vector<int>{ 4 });
    CHECK(g[1][1] == std::vector<int>{ -1 });
    CHECK(g[1][2] == std::vector<int>{ -1 });
}

TEST_CASE("ParseCustomModel pads a shorter earlier layer to the tallest", "[xmlserialize]") {
    Grid g = XmlSerialize::ParseCustomModel("1|2;3");
    REQUIRE(g.size() == 2);
    REQUIRE(g[0].size() == 2);
    REQUIRE(g[1].size() == 2);
    CHECK(g[0][0] == std::vector<int>{ 1 });
    CHECK(g[0][1] == std::vector<int>{ -1 });
    CHECK(g[1][0] == std::vector<int>{ 2 });
    CHECK(g[1][1] == std::vector<int>{ 3 });
}

TEST_CASE("ParseCustomModel keeps the tallest middle layer", "[xmlserialize]") {
    Grid g = XmlSerialize::ParseCustomModel("1|2,5;3;6|4");
    REQUIRE(g.size() == 3);
    for (const auto& lyr : g) {
        REQUIRE(lyr.size() == 3);
        for (const auto& rw : lyr) {
            CHECK(rw.size() == 2);
        }
    }
    CHECK(g[1][0] == std::vector<int>{ 2, 5 });
    CHECK(g[1][2] == std::vector<int>{ 6, -1 });
    CHECK(g[2][0] == std::vector<int>{ 4, -1 });
}
