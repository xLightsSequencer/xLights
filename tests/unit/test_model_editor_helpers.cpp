#include <catch2/catch_test_macros.hpp>

#include <map>
#include <string>
#include <unordered_set>
#include <vector>

#include "utils/ModelEditorHelpers.h"
#include "utils/NodeUtils.h"

using ModelEditors::CloseGaps;
using ModelEditors::Definitions;
using ModelEditors::EncodeNodes;
using ModelEditors::NodeCell;
using ModelEditors::RotateInArea;
using ModelEditors::SameDefinitions;
using ModelEditors::SelectedRows;
using ModelEditors::UniqueName;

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

TEST_CASE("A free name is kept", "[model_editors]") {
    CHECK(UniqueName("Arm 1", {}) == "Arm 1");
    CHECK(UniqueName("Arm 1", { "arm 1", "Arm 2" }) == "Arm 1");
}

TEST_CASE("The first number of a taken name counts up", "[model_editors]") {
    CHECK(UniqueName("Arm 1", { "Arm 1" }) == "Arm 2");
    CHECK(UniqueName("Arm 1", { "Arm 1", "Arm 2", "Arm 3" }) == "Arm 4");
    CHECK(UniqueName("Ring 9 Arm 2", { "Ring 9 Arm 2" }) == "Ring 10 Arm 2");
    CHECK(UniqueName("Arm 09", { "Arm 09" }) == "Arm 10");
    CHECK(UniqueName("7", { "7" }) == "8");
}

TEST_CASE("A taken name without a number gets one", "[model_editors]") {
    CHECK(UniqueName("Slice", { "Slice" }) == "Slice-1");
    CHECK(UniqueName("Slice", { "Slice", "Slice-1" }) == "Slice-2");
}

// It used to wrap around: the next name was "Slice 0" or had a negative number.
TEST_CASE("A number too long to count up is kept", "[model_editors]") {
    const std::string huge = "Slice 99999999999999999999";
    CHECK(UniqueName(huge, { huge }) == huge + "-1");
}

TEST_CASE("Several new names from one base stay different", "[model_editors]") {
    std::unordered_set<std::string> taken{ "Slice-2" };
    std::vector<std::string> names;
    for (int i = 0; i < 4; ++i) {
        names.push_back(UniqueName("Slice", taken));
        taken.insert(names.back());
    }
    CHECK(names == std::vector<std::string>{ "Slice", "Slice-1", "Slice-3", "Slice-4" });
}

TEST_CASE("Node numbers close up in their order", "[model_editors]") {
    CHECK(CloseGaps({}).empty());
    CHECK(CloseGaps({ 1, 2, 3 }) == std::map<long, long>{ { 1, 1 }, { 2, 2 }, { 3, 3 } });
    CHECK(CloseGaps({ 3, 10, 11 }) == std::map<long, long>{ { 3, 1 }, { 10, 2 }, { 11, 3 } });
}

TEST_CASE("Selected nodes become text with dashes", "[model_editors]") {
    CHECK(EncodeNodes({}, false) == "");
    CHECK(EncodeNodes({ 5 }, false) == "5");
    CHECK(EncodeNodes({ 4, 5 }, false) == "4-5");
    CHECK(EncodeNodes({ 1, 3 }, false) == "1,3");
    CHECK(EncodeNodes({ 5, 6, 8, 10, 11, 12 }, false) == "5-6,8,10-12");
    // a run may go down, and next to it one may go up
    CHECK(EncodeNodes({ 3, 2, 1, 8 }, false) == "3-1,8");
    CHECK(EncodeNodes({ 1, 2, 4, 3 }, false) == "1-2,4-3");
    // a node that is in the selection twice is written once
    CHECK(EncodeNodes({ 7, 2, 1, 2, 7 }, true) == "1-2,7");
}

TEST_CASE("The text of selected nodes has the same nodes in the same order", "[model_editors]") {
    const std::vector<std::vector<int>> selections{ { 1, 2, 3, 7, 6, 5, 20 }, { 12, 1, 11, 2, 10, 3 }, { 9, 8, 7, 1, 2, 3 }, { 2, 4, 3, 5 } };
    for (const auto& selection : selections) {
        std::string all;
        for (int node : selection) {
            all += (all.empty() ? "" : ",") + std::to_string(node);
        }
        INFO(all);
        CHECK(NodeUtils::ExpandNodes(EncodeNodes(selection, false)) == all);
    }
}

TEST_CASE("Selected cells become the lines of a submodel from the bottom up", "[model_editors]") {
    // column by column, as the grid is read; the nodes that are not selected leave gaps or are cut off
    const std::vector<NodeCell> cells{ { 0, 0, 1, false }, { 1, 2, 5, true }, { 3, 2, 9, true }, { 1, 3, 6, true }, { 2, 3, 7, false }, { 4, 6, 12, false } };
    CHECK(SelectedRows(cells) == std::vector<std::string>{ "9,", ",", "5,6" });
    // one column with a gap
    CHECK(SelectedRows({ { 2, 4, 30, true }, { 4, 4, 10, true } }) == std::vector<std::string>{ "10", "", "30" });
    CHECK(SelectedRows({ { 0, 0, 3, true } }) == std::vector<std::string>{ "3" });
}

TEST_CASE("Nothing selected gives no lines", "[model_editors]") {
    CHECK(SelectedRows({}).empty());
    CHECK(SelectedRows({ { 0, 0, 1, false }, { 5, 5, 2, false } }).empty());
}

TEST_CASE("ModelEditors: which submodel keeps its aliases and layout id", "[model_editors]") {
    using Entries = std::vector<ModelEditors::SubModelEntry>;
    using Names = std::vector<std::string>;
    const Names one = { "SubModel-1" };

    SECTION("the model the window was opened for") {
        CHECK(ModelEditors::MatchSubModels(Entries{ { "Arms", "Arm" }, { "Leg", "Leg" } }, { "Leg", "Arm" }, true) == Names{ "Arm", "Leg" });
        // renamed, and a new one got the name that became free
        CHECK(ModelEditors::MatchSubModels(Entries{ { "Ring", "SubModel-1" }, { "SubModel-1", "" } }, one, true) == Names{ "SubModel-1", "" });
        CHECK(ModelEditors::MatchSubModels(Entries{ { "SubModel-1", "" }, { "Ring", "SubModel-1" } }, one, true) == Names{ "", "SubModel-1" });
        // deleted, and a new one with another name
        CHECK(ModelEditors::MatchSubModels(Entries{ { "Ring", "", "Ring" } }, one, true) == Names{ "" });
        // imported over the one that was there
        CHECK(ModelEditors::MatchSubModels(Entries{ { "SubModel-1", "" } }, one, true) == one);
        // imported over the one that was there, or added after it was deleted, and renamed
        CHECK(ModelEditors::MatchSubModels(Entries{ { "Ring", "", "SubModel-1" } }, one, true) == one);
        // the one that was there is still there under another name
        CHECK(ModelEditors::MatchSubModels(Entries{ { "Star", "", "SubModel-1" }, { "Ring", "SubModel-1", "SubModel-1" } }, one, true) == Names{ "", "SubModel-1" });
        // imported, renamed and imported again
        CHECK(ModelEditors::MatchSubModels(Entries{ { "SubModel-1", "", "SubModel-1" }, { "Ring", "", "SubModel-1" } }, one, true) == Names{ "", "SubModel-1" });
        // two that swap their names
        CHECK(ModelEditors::MatchSubModels(Entries{ { "B", "A" }, { "A", "B" } }, { "A", "B" }, true) == Names{ "A", "B" });
    }

    SECTION("another model they are exported to") {
        CHECK(ModelEditors::MatchSubModels(Entries{ { "Arms", "Arm", "Arm" } }, { "Arms" }, false) == Names{ "Arms" });
        CHECK(ModelEditors::MatchSubModels(Entries{ { "Arms", "Arm", "Arm" } }, { "Arm", "Arms" }, false) == Names{ "Arms" });
        CHECK(ModelEditors::MatchSubModels(Entries{ { "Arms", "Arm", "Arm" } }, { "Arm" }, false) == Names{ "Arm" });
        // Aliases has saved the new name to the model the window was opened for
        CHECK(ModelEditors::MatchSubModels(Entries{ { "Arms", "Arms", "Arm" } }, { "Arm" }, false) == Names{ "Arm" });
        CHECK(ModelEditors::MatchSubModels(Entries{ { "Ring", "", "Ring" } }, one, false) == Names{ "" });
        // added and renamed: it takes over the one with its first name, aliases too
        CHECK(ModelEditors::MatchSubModels(Entries{ { "Ring", "", "SubModel-1" } }, one, false) == one);
    }
}

// Rows that no entry has the name of are deleted with their effects after this.
TEST_CASE("ModelEditors: which submodel's sequence row a renamed one takes over", "[model_editors]") {
    using Entry = ModelEditors::SubModelEntry;
    const auto from = [](const Entry& entry, const std::vector<std::string>& names, bool sameModel) {
        return ModelEditors::RenamedFrom(entry, ModelEditors::MatchSubModels({ entry }, names, sameModel).front(), sameModel);
    };

    SECTION("the model the window was opened for") {
        CHECK(from({ "Hand", "Arm", "Arm" }, { "Arm" }, true) == "Arm");
        CHECK(from({ "Arm", "Arm", "Arm" }, { "Arm" }, true) == "");
        CHECK(from({ "Hand", "Hand", "Arm" }, { "Hand" }, true) == ""); // Aliases has saved the new name
        CHECK(from({ "Hand", "", "Hand" }, { "Arm" }, true) == "");     // added since
        // imported over Arm, or added after it was deleted, and renamed
        CHECK(from({ "Hand", "", "Arm" }, { "Arm" }, true) == "Arm");
    }

    SECTION("another model they are exported to") {
        CHECK(from({ "Hand", "Arm", "Arm" }, { "Arm" }, false) == "Arm");
        // Aliases has saved the new name to the model the window was opened for
        CHECK(from({ "Hand", "Hand", "Arm" }, { "Arm" }, false) == "Arm");
        // it has both, and the row of Hand may be empty
        CHECK(from({ "Hand", "Arm", "Arm" }, { "Arm", "Hand" }, false) == "Arm");
        // only a row or a group member can be left
        CHECK(from({ "Hand", "Arm", "Arm" }, {}, false) == "Arm");
        CHECK(from({ "Arm", "Arm", "Arm" }, { "Arm" }, false) == "");
    }
}
