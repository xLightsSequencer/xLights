#include <catch2/catch_test_macros.hpp>

#include "utils/ModelDefinitionHelpers.h"

using ModelDefinitions::AddState;
using ModelDefinitions::Definition;
using ModelDefinitions::IsStateName;

TEST_CASE("A new state takes the first number that is free", "[model_definitions]") {
    Definition def = ModelDefinitions::NewNodeRangeDefinition();
    CHECK(AddState(def, "open") == "s001");
    CHECK(AddState(def, "closed") == "s002");
    CHECK(def.at("s001-Name") == "open");
    CHECK(def.at("s002-Name") == "closed");
    CHECK(def.at("s001").empty());

    // a leftover name or colour keeps its number in use
    Definition gaps{ { "Type", "NodeRange" }, { "s1", "1" }, { "s1-Name", "one" }, { "s002-Color", "#FF0000" }, { "s004-Name", "four" }, { "speed", "x" } };
    CHECK(AddState(gaps, "three") == "s003");
    CHECK(AddState(gaps, "five") == "s005");
    CHECK(gaps.at("s1-Name") == "one");
    CHECK(gaps.at("s004-Name") == "four");
}

TEST_CASE("Adding a state gives a definition without a type the node range type", "[model_definitions]") {
    Definition old{ { "s1", "1" }, { "s1-Name", "one" } };
    AddState(old, "two");
    CHECK(old.at("Type") == "NodeRange");

    Definition single{ { "Type", "SingleNode" } };
    AddState(single, "one");
    CHECK(single.at("Type") == "SingleNode");
}

TEST_CASE("State names the State effect would split into words are refused", "[model_definitions]") {
    for (const char* good : { "open", "Open-2", "a_b", "x/y\\z|1#" }) {
        INFO(good);
        CHECK(IsStateName(good));
    }
    for (const char* bad : { "", "eyes open", "a,b", "a;b", "12:30", "*", "<ALL>" }) {
        INFO(bad);
        CHECK_FALSE(IsStateName(bad));
    }
}
