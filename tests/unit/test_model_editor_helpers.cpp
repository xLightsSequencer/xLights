#include <catch2/catch_test_macros.hpp>

#include "utils/ModelEditorHelpers.h"

using ModelEditors::Definitions;
using ModelEditors::RotateInArea;
using ModelEditors::SameDefinitions;

using Point = std::pair<float, float>;

TEST_CASE("Rotated wiring stays inside the turned area", "[model_editors]") {
    const float width = 100;
    const float height = 10;
    for (int degrees : { 0, 90, 180, 270 }) {
        const bool swapped = degrees % 180 != 0;
        for (const Point& p : { Point{ 0, 0 }, Point{ 99, 0 }, Point{ 0, 9 }, Point{ 99, 9 }, Point{ 50, 5 } }) {
            const auto [x, y] = RotateInArea(p.first, p.second, width, height, degrees);
            INFO(degrees << " degrees, from " << p.first << "," << p.second << " to " << x << "," << y);
            CHECK(x >= 0);
            CHECK(y >= 0);
            CHECK(x <= (swapped ? height : width));
            CHECK(y <= (swapped ? width : height));
        }
    }
}

TEST_CASE("Quarter turns of the wiring add up", "[model_editors]") {
    CHECK(RotateInArea(30, 4, 100, 10, 90) == Point{ 4, 70 });
    const auto once = RotateInArea(30, 4, 100, 10, 90);
    const auto twice = RotateInArea(once.first, once.second, 10, 100, 90);
    CHECK(twice == RotateInArea(30, 4, 100, 10, 180));
    const auto thrice = RotateInArea(twice.first, twice.second, 100, 10, 90);
    CHECK(thrice == RotateInArea(30, 4, 100, 10, 270));
    CHECK(RotateInArea(thrice.first, thrice.second, 10, 100, 90) == Point{ 30, 4 });
    CHECK(RotateInArea(30, 4, 100, 10, 360) == Point{ 30, 4 });
}

TEST_CASE("Definitions that were only shown count as unchanged", "[model_editors]") {
    const Definitions original{ { "Face", { { "Type", "Matrix" }, { "Mouth-AI-EyesOpen", "a.png" } } } };
    Definitions shown = original;
    shown["Face"]["Mouth-E-EyesOpen"] = "";
    CHECK(SameDefinitions(original, shown));
}

TEST_CASE("Edited definitions count as changed", "[model_editors]") {
    const Definitions original{ { "Face", { { "Type", "NodeRange" }, { "Mouth-AI", "1-5" } } } };
    Definitions edited = original;
    edited["Face"]["Mouth-AI"] = "1-6";
    CHECK_FALSE(SameDefinitions(original, edited));
    edited = original;
    edited["Face"]["Mouth-AI"] = "";
    CHECK_FALSE(SameDefinitions(original, edited));
    edited = original;
    edited["Face"]["Mouth-E"] = "7";
    CHECK_FALSE(SameDefinitions(original, edited));
    edited = original;
    edited["Other"]["Type"] = "NodeRange";
    CHECK_FALSE(SameDefinitions(original, edited));
    CHECK_FALSE(SameDefinitions(original, {}));
}

TEST_CASE("Definitions that were added, renamed or taken out count as changed", "[model_editors]") {
    const Definitions original{ { "Face", { { "Type", "NodeRange" }, { "Mouth-AI", "1-5" } } } };
    // a new one has no settings yet
    Definitions edited = original;
    edited["New"] = {};
    CHECK_FALSE(SameDefinitions(original, edited));
    edited["New"]["Type"] = "";
    CHECK_FALSE(SameDefinitions(original, edited));
    CHECK_FALSE(SameDefinitions(edited, original));
    CHECK_FALSE(SameDefinitions(original, { { "Renamed", original.at("Face") } }));
    // the names swapped, with the same settings in the file
    const Definitions two{ { "A", { { "Mouth-AI", "1" } } }, { "B", { { "Mouth-AI", "2" } } } };
    CHECK_FALSE(SameDefinitions(two, { { "A", two.at("B") }, { "B", two.at("A") } }));
}
