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

namespace {
using Names = std::vector<std::string>;
using Renames = std::vector<std::pair<std::string, std::string>>;

ModelEditors::SubModelEntry Entry(const std::string& name, const std::string& openedAs) {
    return { name, { openedAs, {}, {} } };
}
ModelEditors::SubModelEntry Imported(const std::string& name, const std::string& addedAs) {
    return { name, { {}, addedAs, {} } };
}
} // namespace

TEST_CASE("Submodels keep their identity when names change places or are taken over", "[model_editors][submodels]") {
    // Leg is deleted, Arm is called Leg, Tail is called Arm, and Hand is new.
    const std::vector<ModelEditors::SubModelEntry> entries{ Entry("Leg", "Arm"), Entry("Arm", "Tail"), Entry("Hand", "") };
    const Names names{ "Arm", "Leg", "Tail" };
    const auto save = ModelEditors::PlanSubModelSave("M", entries, names, names);
    CHECK(save.standsFor == Names{ "Arm", "Tail", "" });
    CHECK(save.changes.renamed == Renames{ { "Arm", "Leg" }, { "Tail", "Arm" } });
    CHECK(save.changes.removed == Names{ "Leg" });
    CHECK(save.changes.FullNames("M") == std::map<std::string, std::string>{ { "M/Arm", "M/Leg" }, { "M/Tail", "M/Arm" }, { "M/Leg", "" } });
}

TEST_CASE("Each model remembers the submodel names of its last save", "[model_editors][submodels]") {
    std::vector<ModelEditors::SubModelEntry> entries{ Entry("Leg", "Arm"), Entry("Arm", "Leg") };
    const Names names{ "Arm", "Leg" };
    for (auto& e : entries) e.identity.savedAs["M"] = e.name;
    CHECK(ModelEditors::PlanSubModelSave("M", entries, names, names).changes.renamed.empty());
    CHECK(ModelEditors::PlanSubModelSave("Other", entries, names, names).changes.renamed == Renames{ { "Arm", "Leg" }, { "Leg", "Arm" } });
}

TEST_CASE("Submodels put into a model with other submodels", "[model_editors][submodels]") {
    const std::vector<ModelEditors::SubModelEntry> entries{ Entry("Hand", "Arm") };
    // Without the old name it is the one with the same name.
    auto save = ModelEditors::PlanSubModelSave("Other", entries, { "Hand" }, { "Arm" });
    CHECK(save.standsFor == Names{ "Hand" });
    CHECK(save.changes.renamed.empty());
    // With both, nobody has deleted the one with the new name.
    save = ModelEditors::PlanSubModelSave("Other", entries, { "Arm", "Hand" }, { "Arm" });
    CHECK(save.standsFor == Names{ "Arm" });
    CHECK(save.changes.renamed == Renames{ { "Arm", "Hand" } });
    CHECK(save.changes.removed.empty());
}

TEST_CASE("The name of a deleted submodel is left alone when nothing takes it", "[model_editors][submodels]") {
    const auto save = ModelEditors::PlanSubModelSave("M", { Entry("Hand", "Arm") }, { "Arm", "Leg" }, { "Arm", "Leg" });
    CHECK(save.changes.removed == Names{ "Leg" });
    CHECK(save.changes.FullNames("M") == std::map<std::string, std::string>{ { "M/Arm", "M/Hand" } });
}

TEST_CASE("An imported submodel stands for the one with the name it came with", "[model_editors][submodels]") {
    const Names names{ "Arm", "Leg" };
    auto plan = [&](const std::vector<ModelEditors::SubModelEntry>& entries) { return ModelEditors::PlanSubModelSave("M", entries, names, names); };

    // Leg is deleted, imported again and called Foot.
    auto save = plan({ Entry("Arm", "Arm"), Imported("Foot", "Leg") });
    CHECK(save.standsFor == Names{ "Arm", "Leg" });
    CHECK(save.changes.renamed == Renames{ { "Leg", "Foot" } });
    CHECK(save.changes.removed.empty());
    // Both, and they change names.
    save = plan({ Imported("Leg", "Arm"), Imported("Arm", "Leg") });
    CHECK(save.standsFor == Names{ "Arm", "Leg" });
    // The one that was there counts first.
    save = plan({ Imported("Foot", "Leg"), Entry("Leg", "Arm"), Entry("Hand", "Leg") });
    CHECK(save.standsFor == Names{ "", "Arm", "Leg" });
    // Imported twice: it is the first one, wherever it is in the list.
    save = plan({ Imported("Leg", "Leg"), Imported("Foot", "Leg") });
    CHECK(save.standsFor == Names{ "", "Leg" });
    // Nothing to stand for: its first name is not looked for among the rows and groups either.
    save = plan({ Imported("Foot", "Hand") });
    CHECK(save.standsFor == Names{ "" });
    CHECK(save.changes.renamed.empty());
    // Once saved to a model it is what it was saved as.
    auto saved = Imported("Hand", "Leg");
    saved.identity.savedAs["M"] = "Foot";
    save = plan({ saved });
    CHECK(save.standsFor == Names{ "" });
}
