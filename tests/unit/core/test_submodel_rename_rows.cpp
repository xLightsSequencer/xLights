#include "test_seq_automation_common.h"

#include "models/Model.h"
#include "models/ModelManager.h"
#include "render/Element.h"

#include <pugixml.hpp>

// A sequence row is found by its name, so a renamed submodel's row has to be
// renamed with it or its effects stay behind on a row no submodel has.

using namespace seqauto_test;

namespace {

struct RenameFixture : AutoFixture {
    Model* Grid() { return ctx.AllModels.GetModel("Grid"); }
    Model* Sub(const std::string& n) { return Grid() ? Grid()->GetSubModel(n) : nullptr; }
    SubModelElement* SubRow(const std::string& name) {
        auto* me = dynamic_cast<ModelElement*>(se.GetElement("Grid"));
        REQUIRE(me != nullptr);
        for (int i = 0; i < me->GetSubModelCount(); ++i) {
            if (me->GetSubModel(i)->GetName() == name) return me->GetSubModel(i);
        }
        return nullptr;
    }
    void SeedSub(const std::string& sub, int start, int end) {
        SeqMutationGuard::Scope setup;
        auto* me = dynamic_cast<ModelElement*>(se.GetElement("Grid"));
        REQUIRE(me != nullptr);
        SubModelElement* s = me->GetSubModel(sub, true);
        if (s->GetEffectLayerCount() == 0) s->AddEffectLayer();
        REQUIRE(s->GetEffectLayer(0)->AddEffect(0, "On", "", "", start, end, 0, false) != nullptr);
    }
    std::string GroupMembers(const std::string& g) {
        auto r = Run("getLayoutRecord", { { "name", g } });
        REQUIRE(r.code == 200);
        return r.body["attributes"]["models"];
    }
};

} // namespace

TEST_CASE("the editors' submodel rename keeps the sequence row and its effects", "[submodels][layout]") {
    // ModelManager::RenameSubModel ("Model/Old" -> "Model/New") is the iPad
    // bridge's rename; the desktop's submodels window uses RenameSubModels.
    RenameFixture f;
    f.SeedSub("Top", 0, 1000);
    REQUIRE(f.Run("setGroup", { { "name", "Parts" }, { "create", true }, { "members", json::array({ "Grid/Top", "Line" }) } }).code == 200);
    REQUIRE(f.Grid()->RenameSubModel("Top", "Upper"));
    CHECK(f.Sub("Upper") != nullptr);
    CHECK(f.Sub("Top") == nullptr);
    CHECK_FALSE(f.Grid()->RenameSubModel("Nope", "X"));
    CHECK_FALSE(f.Grid()->RenameSubModel("Upper", "Upper"));
    f.ctx.AllModels.RenameSubModel("Grid/Top", "Grid/Upper");
    REQUIRE(f.SubRow("Upper") != nullptr);
    CHECK(f.SubRow("Upper")->GetEffectLayer(0)->GetEffectCount() == 1);
    CHECK(f.SubRow("Top") == nullptr);
    CHECK(f.GroupMembers("Parts") == "Grid/Upper,Line");
}

TEST_CASE("a submodel renamed by a layout apply takes its sequence row along", "[submodels][layout]") {
    // Collaborators' layout commits and layout undo arrive this way.
    RenameFixture f;
    f.SeedSub("Top", 0, 1000);
    const std::string before = f.host.LayoutText();
    pugi::xml_document doc;
    REQUIRE(doc.load_string(before.c_str()));
    pugi::xml_node sub = doc.select_node("//model[@name='Grid']/subModel[@name='Top']").node();
    REQUIRE(sub);
    sub.attribute("name").set_value("Upper");
    std::ostringstream os;
    doc.save(os, "", pugi::format_raw);
    Collab::LayoutFiles a, b;
    a.rgbEffects = before;
    b.rgbEffects = os.str();
    a.networks = b.networks = "<xrgb/>";
    std::string why;
    REQUIRE(f.host.ApplyLayout(a, b, why));
    CHECK(f.Sub("Upper") != nullptr);
    REQUIRE(f.SubRow("Upper") != nullptr);
    CHECK(f.SubRow("Upper")->GetEffectLayer(0)->GetEffectCount() == 1);
    CHECK(f.SubRow("Top") == nullptr);
}
