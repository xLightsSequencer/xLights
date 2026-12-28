/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// getSequenceIssues: Check Sequence as data (SeqAutomationCheck.cpp).

#include "test_seq_automation_common.h"

#include <map>
#include <string>

#include "render/SequenceFile.h"

using namespace seqauto_test;

namespace {

struct CheckFixture : AutoFixture {
    Effect* bad = nullptr;
    CheckFixture() {
        ctx._sequenceFile = std::make_unique<SequenceFile>("check.xsq");
        ctx._sequenceFile->SetSequenceDurationMS(host.durationMS);
        Seed("Line", 0, "On", 1000, 2000, "E_TEXTCTRL_Eff_On_Start=100");
        bad = Seed("Line", 1, "On", 3000, 4000, "E_TEXTCTRL_Eff_On_Start=100,T_TEXTCTRL_Fadein=oops");
    }
    json Issues(const json& args = json::object()) {
        auto r = Run("getSequenceIssues", args);
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        return r.body;
    }
};

const json* Find(const json& body, const std::string& category) {
    for (const auto& i : body["issues"]) {
        if (i["category"] == category) return &i;
    }
    return nullptr;
}

} // namespace

TEST_CASE("getSequenceIssues says what is wrong and where", "[automation][check]") {
    CheckFixture f;
    const std::string before = f.Describe();
    const json body = f.Issues();
    INFO(body.dump(1));
    const json* bad = Find(body, "corruptsettings");
    REQUIRE(bad != nullptr);
    CHECK((*bad)["severity"] == "error");
    CHECK((*bad)["section"] == "sequence");
    CHECK((*bad)["model"] == "Line");
    CHECK((*bad)["effect"] == "On");
    CHECK((*bad)["start"] == 3000);
    CHECK((*bad)["uid"] == Uid(f.bad));
    CHECK((*bad)["row"] == "Line");
    CHECK((*bad)["layer"] == 1); // from 0, as the other commands count
    const std::string msg = (*bad)["message"];
    CHECK(msg.rfind("Effect has invalid numeric value 'oops'", 0) == 0); // no "    ERR: "
    CHECK(body["errors"].get<int>() >= 1);
    CHECK(body["truncated"] == false);
    CHECK(body.contains("rendered"));
    CHECK(f.Describe() == before);
}

TEST_CASE("getSequenceIssues names the submodel row an effect is on", "[automation][check]") {
    CheckFixture f;
    const std::string sub = "Grid/Top";
    Element* row = SeqAuto::FindRow(f.host, sub);
    REQUIRE(row != nullptr);
    Effect* e = nullptr;
    {
        SeqMutationGuard::Scope setup;
        if (row->GetEffectLayerCount() == 0) row->AddEffectLayer();
        e = row->GetEffectLayer(0)->AddEffect(0, "On", "T_TEXTCTRL_Fadein=oops", "", 500, 900, 0, false);
    }
    const json body = f.Issues({ { "models", json::array({ "Grid" }) } });
    const json* bad = Find(body, "corruptsettings");
    INFO(body.dump(1));
    REQUIRE(bad != nullptr);
    CHECK((*bad)["model"] == "Grid");
    CHECK((*bad)["row"] == sub);
    CHECK((*bad)["uid"] == Uid(e));
}

TEST_CASE("getSequenceIssues names no other effect for one on a node", "[automation][check]") {
    CheckFixture f;
    f.Seed("Grid", 0, "On", 500, 900, "");
    auto* grid = dynamic_cast<ModelElement*>(SeqAuto::FindRow(f.host, "Grid"));
    REQUIRE(grid != nullptr);
    REQUIRE(grid->GetStrandCount() > 0);
    NodeLayer* node = grid->GetStrand(0)->GetNodeLayer(1);
    REQUIRE(node != nullptr);
    {
        SeqMutationGuard::Scope setup;
        REQUIRE(node->AddEffect(0, "On", "T_TEXTCTRL_Fadein=oops", "", 500, 900, 0, false) != nullptr);
    }
    const json body = f.Issues({ { "models", json::array({ "Grid" }) } });
    const json* bad = Find(body, "corruptsettings");
    INFO(body.dump(1));
    REQUIRE(bad != nullptr);
    CHECK((*bad)["model"] == "Grid");
    CHECK((*bad)["start"] == 500);
    CHECK_FALSE(bad->contains("uid"));
}

TEST_CASE("getSequenceIssues does not take a model for one whose name starts the same", "[automation][check]") {
    CheckFixture f;
    pugi::xml_document doc;
    REQUIRE(doc.load_string("<model name=\"Line 2\" DisplayAs=\"Single Line\" StartChannel=\"200\" NumStrings=\"1\" NodesPerString=\"4\"/>"));
    REQUIRE(f.ctx.AllModels.createAndAddModel(doc.first_child(), 100, 100) != nullptr);
    f.ctx.AllModels.RecalcStartChannels();
    f.AddModelRow("Line 2");
    // the same effect, layer and time as the one on Line
    Effect* other = f.Seed("Line 2", 1, "On", 3000, 4000, "T_TEXTCTRL_Fadein=oops");
    const json body = f.Issues();
    INFO(body.dump(1));
    std::map<std::string, std::string> uids; // by model
    for (const auto& i : body["issues"]) {
        if (i["category"] == "corruptsettings") {
            const std::string model = i["model"];
            CHECK(i.value("row", "") == model);
            uids[model] = i.value("uid", "");
        }
    }
    CHECK(uids == std::map<std::string, std::string>{ { "Line", Uid(f.bad) }, { "Line 2", Uid(other) } });
}

TEST_CASE("getSequenceIssues names no effect when a model and its submodel both have one that fits", "[automation][check]") {
    CheckFixture f;
    f.Seed("Grid", 0, "On", 500, 900, "T_TEXTCTRL_Fadein=oops");
    Element* row = SeqAuto::FindRow(f.host, "Grid/Top");
    REQUIRE(row != nullptr);
    {
        SeqMutationGuard::Scope setup;
        if (row->GetEffectLayerCount() == 0) row->AddEffectLayer();
        REQUIRE(row->GetEffectLayer(0)->AddEffect(0, "On", "", "", 500, 900, 0, false) != nullptr);
    }
    const json body = f.Issues({ { "models", json::array({ "Grid" }) } });
    const json* bad = Find(body, "corruptsettings");
    INFO(body.dump(1));
    REQUIRE(bad != nullptr);
    CHECK((*bad)["start"] == 500);
    CHECK_FALSE(bad->contains("uid"));
    CHECK_FALSE(bad->contains("row"));
}

TEST_CASE("getSequenceIssues filters", "[automation][check]") {
    CheckFixture f;
    const json all = f.Issues({ { "severity", "info" } });
    CHECK(all["issues"].size() == (size_t)(all["errors"].get<int>() + all["warnings"].get<int>() + all["infos"].get<int>()));
    // Errors come first
    int rank = 2;
    for (const auto& i : all["issues"]) {
        const int r = i["severity"] == "error" ? 2 : i["severity"] == "warning" ? 1 : 0;
        CHECK(r <= rank);
        rank = r;
    }
    const json errors = f.Issues({ { "severity", "error" } });
    CHECK(errors["issues"].size() == errors["errors"].get<size_t>());
    CHECK(errors["warnings"] == all["warnings"]);

    CHECK(Find(f.Issues({ { "models", json::array({ "Line" }) } }), "corruptsettings") != nullptr);
    CHECK(f.Issues({ { "models", json::array({ "Nope" }) } })["issues"].empty());
    CHECK(Find(f.Issues({ { "sections", json::array({ "models" }) } }), "corruptsettings") == nullptr);

    REQUIRE(all["issues"].size() > 1);
    const json one = f.Issues({ { "severity", "info" }, { "maxIssues", 1 } });
    CHECK(one["issues"].size() == 1);
    CHECK(one["truncated"] == true);

    CHECK(f.Run("getSequenceIssues", { { "severity", "bad" } }).code == 400);
    CHECK(f.Run("getSequenceIssues", { { "sections", json::array({ "bad" }) } }).code == 400);
    CHECK(f.Run("getSequenceIssues", { { "maxIssues", 0 } }).code == 400);
    f.host.open = false;
    CHECK(f.Run("getSequenceIssues").code == 503);
}

TEST_CASE("getSequenceIssues doesn't say rendered after a layout edit", "[automation][check][layout]") {
    CheckFixture f;
    f.ctx.GetSeqData().init(512, 40, 25);
    int changes = 0, start = 0, end = 0;
    SeqAuto::FindRow(f.host, "Line")->GetAndResetDirtyRange(changes, start, end); // as if its effects were rendered
    CHECK(f.Issues()["rendered"] == true);
    REQUIRE(f.Run("setGroup", { { "name", "All" }, { "removeMembers", json::array({ "Line" }) } }).code == 200);
    CHECK(f.Issues()["rendered"] == false);
}
