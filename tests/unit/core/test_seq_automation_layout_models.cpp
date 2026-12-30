#include "test_seq_automation_common.h"
#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/ModelManager.h"
#include "models/SubModel.h"
#include "render/Element.h"
#include "render/SequenceViewManager.h"
#include "utils/LayoutRenameHints.h"

#include <cstdlib>
#include <map>
#include <set>
#include <sstream>
#include <pugixml.hpp>

// Layout commands that add, rename and delete models and edit groups: each is
// one layout undo step through the shared layout edit path, and the
// references other records hold to a model follow a rename or delete.

using namespace seqauto_test;

namespace {

struct ModelsFixture : AutoFixture {
    bool Has(const std::string& n) { return ctx.AllModels.GetModel(n) != nullptr; }
    json Attrs(const std::string& name) {
        auto r = Run("getLayoutRecord", { { "name", name } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        return r.body["attributes"];
    }
    std::string Attr(const std::string& name, const std::string& key) {
        json a = Attrs(name);
        return a.contains(key) ? a[key].get<std::string>() : std::string("<none>");
    }
    bool SameLayout(const std::string& before) {
        Collab::LayoutFiles a, b;
        a.rgbEffects = before;
        b.rgbEffects = host.LayoutText();
        a.networks = b.networks = "<xrgb/>";
        return Collab::LayoutDelta::Diff(a, b).is_null();
    }
    SeqAutomationResult SetAttr(const std::string& name, const std::string& key, const std::string& value) {
        return Run("setLayoutAttributes", { { "changes", json::array({ { { "name", name }, { "attributes", { { key, value } } } } }) } });
    }
    // Pops the layout undo steps taken so far back to `n`.
    void UndoTo(size_t n) {
        while (host.layoutUndo.size() > n) REQUIRE(host.UndoLayout());
    }
};

} // namespace

TEST_CASE("listModelTypes lists every type addModel accepts with its defaults", "[automation][layout][models]") {
    ModelsFixture f;
    auto r = f.Run("listModelTypes");
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    std::set<std::string> types;
    for (const auto& t : r.body["types"]) {
        types.insert(t["type"].get<std::string>());
        INFO(t.dump());
        CHECK(t.contains("defaults"));
        CHECK_FALSE(t["defaults"].empty());
    }
    CHECK(types.count("Arches"));
    CHECK(types.count("Matrix"));
    CHECK(types.count("Single Line"));
    // Every listed type is accepted.
    for (const auto& t : types) {
        INFO(t);
        CHECK(f.Run("addModel", { { "type", t } }).code == 200);
        f.UndoTo(0);
    }
}

TEST_CASE("addModel adds a default model as one undoable layout step", "[automation][layout][models]") {
    ModelsFixture f;
    const std::string before = f.host.LayoutText();
    auto r = f.Run("addModel", { { "type", "Arches" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["name"] == "Arches");
    CHECK(f.Has("Arches"));
    REQUIRE(f.host.layoutUndo.size() == 1);
    CHECK_FALSE(f.Undo().CanUndo());

    r = f.Run("addModel", { { "type", "Arches" } });
    REQUIRE(r.code == 200);
    CHECK(r.body["name"] == "Arches-2");
    CHECK(f.Has("Arches-2"));

    f.UndoTo(0);
    CHECK_FALSE(f.Has("Arches"));
    CHECK_FALSE(f.Has("Arches-2"));
    CHECK(f.SameLayout(before));
}

TEST_CASE("addModel takes a name, attributes, layout group and center", "[automation][layout][models]") {
    ModelsFixture f;
    json args = { { "type", "Single Line" },
                  { "name", "Roof" },
                  { "layoutGroup", "Default" },
                  { "attributes", { { "NodesPerString", 25 } } },
                  { "center", { { "x", 10 }, { "y", 20 }, { "z", 30 } } } };
    auto r = f.Run("addModel", args);
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["name"] == "Roof");
    CHECK(f.Attr("Roof", "NodesPerString") == "25");
    CHECK(f.ctx.AllModels["Roof"]->GetNodeCount() == 25);
    // The same center getLayout reports and setModelLocation takes (for a
    // line, the middle between its ends).
    auto l = f.Run("getLayout", { { "names", json::array({ "Roof" }) } });
    REQUIRE(l.code == 200);
    const json c = l.body["items"][0]["location"]["center"];
    CHECK(c["x"].get<double>() == Catch::Approx(10).margin(1e-3));
    CHECK(c["y"].get<double>() == Catch::Approx(20).margin(1e-3));
    CHECK(c["z"].get<double>() == Catch::Approx(30).margin(1e-3));
    CHECK(f.Attr("Roof", "LayoutGroup") == "Default");
}

TEST_CASE("addModel puts a new model in the Default preview unless another is given", "[automation][layout][models]") {
    ModelsFixture f;
    REQUIRE(f.Run("addModel", { { "type", "Arches" }, { "name", "Plain" } }).code == 200);
    CHECK(f.Attr("Plain", "LayoutGroup") == "Default");
    CHECK(f.ctx.AllModels["Plain"]->GetLayoutGroup() == "Default");

    REQUIRE(f.Run("addModel", { { "models", json::array({ { { "type", "Star" }, { "name", "S1" } },
                                                          { { "type", "Star" }, { "name", "S2" }, { "layoutGroup", "Garage" } } }) } })
                .code == 200);
    CHECK(f.Attr("S1", "LayoutGroup") == "Default");
    CHECK(f.Attr("S2", "LayoutGroup") == "Garage");

    REQUIRE(f.Run("addModel", { { "type", "Star" }, { "name", "S3" }, { "attributes", { { "LayoutGroup", "Unassigned" } } } }).code == 200);
    CHECK(f.Attr("S3", "LayoutGroup") == "Unassigned");
}

TEST_CASE("listModelTypes and describeModelType report the preview addModel puts a model in", "[automation][layout][models]") {
    ModelsFixture f;
    auto list = f.Run("listModelTypes", json::object());
    REQUIRE(list.code == 200);
    for (const auto& t : list.body["types"]) {
        const std::string type = t["type"];
        INFO(type);
        REQUIRE(f.Run("addModel", { { "type", type }, { "name", "New " + type } }).code == 200);
        const std::string made = f.Attr("New " + type, "LayoutGroup");
        CHECK(t["defaults"].value("LayoutGroup", "missing") == made);

        auto d = f.Run("describeModelType", { { "type", type } });
        REQUIRE(d.code == 200);
        std::string described = "missing";
        for (const auto& a : d.body["common"]) {
            if (a["key"] == "LayoutGroup") described = a.value("default", "missing");
        }
        CHECK(described == made);
    }
}

TEST_CASE("addModel makes the light bar fixtures the Add menus offer", "[automation][layout][models]") {
    ModelsFixture f;
    struct Preset {
        const char* type;
        const char* columns;
        const char* rows;
        const char* cell;
        const char* before;
    };
    for (const Preset& p : { Preset{ "DmxLightBar", "8", "1", "RGB", "DS" }, Preset{ "DmxBlinder", "2", "2", "W", "DS" },
                             Preset{ "DmxStrobeBar", "8", "1", "W", "DS" }, Preset{ "DmxMovingBar", "8", "1", "RGBW", "TFDS" } }) {
        INFO(p.type);
        auto r = f.Run("addModel", { { "type", p.type }, { "name", p.type } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        CHECK(f.ctx.AllModels[p.type]->GetDisplayAs() == DisplayAsType::DmxLightBar);
        CHECK(f.Attr(p.type, "LightBarColumns") == p.columns);
        CHECK(f.Attr(p.type, "LightBarRows") == p.rows);
        CHECK(f.Attr(p.type, "LightBarCellChannels") == p.cell);
        CHECK(f.Attr(p.type, "LightBarChannelsBefore") == p.before);
        CHECK(f.Run("describeModelType", { { "type", p.type } }).code == 200);
    }
}

TEST_CASE("addModel adds several models as one undo step, all or nothing", "[automation][layout][models]") {
    ModelsFixture f;
    const std::string before = f.host.LayoutText();
    json models = json::array({ { { "type", "Arches" }, { "name", "A1" } }, { { "type", "Arches" }, { "name", "A2" } }, { { "type", "Star" } } });
    auto r = f.Run("addModel", { { "models", models } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["models"].size() == 3);
    CHECK(f.host.layoutUndo.size() == 1);
    CHECK(f.Has("A1"));
    CHECK(f.Has("A2"));
    CHECK(f.Has("Star"));
    f.UndoTo(0);
    CHECK(f.SameLayout(before));

    models = json::array({ { { "type", "Arches" }, { "name", "B1" } }, { { "type", "Nope" } } });
    r = f.Run("addModel", { { "models", models } });
    CHECK(r.code == 400);
    CHECK_FALSE(f.Has("B1"));
    CHECK(f.host.layoutApplies == 2); // the add and its undo only
}

TEST_CASE("addModel refuses taken names, unknown types and protected attributes", "[automation][layout][models]") {
    ModelsFixture f;
    CHECK(f.Run("addModel", { { "type", "Arches" }, { "name", "Grid" } }).code == 409);
    CHECK(f.Run("addModel", { { "type", "Arches" }, { "name", "All" } }).code == 409);
    CHECK(f.Run("addModel", { { "type", "Bogus" } }).code == 400);
    CHECK(f.Run("addModel", { { "name", "X" } }).code == 400);
    CHECK(f.Run("addModel", { { "type", "Arches" }, { "name", "a/b" } }).code == 400);
    CHECK(f.Run("addModel", { { "type", "Arches" }, { "name", "a,b" } }).code == 400);
    CHECK(f.Run("addModel", { { "type", "Arches" }, { "name", "a\x01" "b" } }).code == 400);
    for (const char* key : { "name", "DisplayAs", "xlId" }) {
        INFO(key);
        CHECK(f.Run("addModel", { { "type", "Arches" }, { "attributes", { { key, "x" } } } }).code == 400);
    }
    CHECK(f.Run("addModel", { { "type", "Arches" }, { "center", { { "x", "a" } } } }).code == 400);
    CHECK(f.host.layoutApplies == 0);
    CHECK(f.host.layoutUndo.empty());
}

TEST_CASE("renameModel renames the model, its sequence row and every reference", "[automation][layout][models]") {
    ModelsFixture f;
    Effect* e = f.Seed("Line", 0, "On", 0, 1000);
    REQUIRE(e != nullptr);
    // A model starting after Line, and a group listing a submodel.
    REQUIRE(f.SetAttr("Grid", "StartChannel", ">Line:1").code == 200);
    REQUIRE(f.Run("setGroup", { { "name", "Parts" }, { "create", true }, { "members", json::array({ "Grid/Top", "Line" }) } }).code == 200);
    const std::string before = f.host.LayoutText();
    const size_t steps = f.host.layoutUndo.size();

    auto r = f.Run("renameModel", { { "from", "Line" }, { "to", "Rope" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.Has("Rope"));
    CHECK_FALSE(f.Has("Line"));
    CHECK(f.host.layoutUndo.size() == steps + 1);
    CHECK(f.Attr("All", "models") == "Grid,Rope");
    CHECK(f.Attr("Parts", "models") == "Grid/Top,Rope");
    CHECK(f.Attr("Grid", "StartChannel") == ">Rope:1");
    // The row follows with its effect.
    Element* row = SeqAuto::FindRow(f.host, "Rope");
    REQUIRE(row != nullptr);
    CHECK(SeqAuto::FindRow(f.host, "Line") == nullptr);
    CHECK(row->GetEffectCount() == 1);
    CHECK_FALSE(f.Undo().CanUndo());

    f.UndoTo(steps);
    CHECK(f.Has("Line"));
    CHECK(f.SameLayout(before));
    CHECK(SeqAuto::FindRow(f.host, "Line") != nullptr);
}

TEST_CASE("renameModel renames submodel entries in groups and renames groups", "[automation][layout][models]") {
    ModelsFixture f;
    REQUIRE(f.Run("setGroup", { { "name", "Parts" }, { "create", true }, { "members", json::array({ "Grid/Top", "Grid" }) } }).code == 200);
    REQUIRE(f.Run("renameModel", { { "from", "Grid" }, { "to", "Panel" } }).code == 200);
    CHECK(f.Attr("Parts", "models") == "Panel/Top,Panel");
    CHECK(f.Attr("All", "models") == "Panel,Line");
    REQUIRE(f.Run("renameModel", { { "from", "All" }, { "to", "Everything" } }).code == 200);
    CHECK(f.Has("Everything"));
    CHECK_FALSE(f.Has("All"));
    CHECK(f.Attr("Everything", "models") == "Panel,Line");
}

TEST_CASE("renameModel refuses taken, invalid and unknown names", "[automation][layout][models]") {
    ModelsFixture f;
    CHECK(f.Run("renameModel", { { "from", "Line" }, { "to", "Grid" } }).code == 409);
    CHECK(f.Run("renameModel", { { "from", "Line" }, { "to", "All" } }).code == 409);
    CHECK(f.Run("renameModel", { { "from", "Line" }, { "to", "a/b" } }).code == 400);
    CHECK(f.Run("renameModel", { { "from", "Line" }, { "to", "a,b" } }).code == 400);
    CHECK(f.Run("renameModel", { { "from", "Line" }, { "to", "a\x01" "b" } }).code == 400);
    CHECK(f.Run("renameModel", { { "from", "Line" }, { "to", " x" } }).code == 400);
    CHECK(f.Run("renameModel", { { "from", "Line" }, { "to", "Line" } }).code == 400);
    CHECK(f.Run("renameModel", { { "from", "Nope" }, { "to", "X" } }).code == 404);
    CHECK(f.Has("Line"));
    CHECK(f.host.layoutApplies == 0);
    CHECK(f.host.layoutUndo.empty());
}

TEST_CASE("deleteModels removes models, takes them out of groups and sets, one undo step", "[automation][layout][models]") {
    ModelsFixture f;
    REQUIRE(f.SetAttr("Grid", "StartChannel", ">Line:1").code == 200);
    const std::string before = f.host.LayoutText();
    const size_t steps = f.host.layoutUndo.size();

    auto r = f.Run("deleteModels", { { "names", json::array({ "Line" }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK_FALSE(f.Has("Line"));
    CHECK(f.host.layoutUndo.size() == steps + 1);
    CHECK(f.Attr("All", "models") == "Grid");
    // A model chained to it starts where it started.
    CHECK(f.Attr("Grid", "StartChannel") == "100");
    CHECK(SeqAuto::FindRow(f.host, "Line") == nullptr);

    f.UndoTo(steps);
    CHECK(f.Has("Line"));
    CHECK(f.SameLayout(before));
}

TEST_CASE("deleteModels refuses models with effects unless told to delete them", "[automation][layout][models]") {
    ModelsFixture f;
    // An effect on a submodel row counts too.
    {
        SeqMutationGuard::Scope setup;
        auto* me = dynamic_cast<ModelElement*>(f.se.GetElement("Grid"));
        REQUIRE(me != nullptr);
        SubModelElement* sub = me->GetSubModel("Top", true);
        REQUIRE(sub != nullptr);
        if (sub->GetEffectLayerCount() == 0) sub->AddEffectLayer();
        REQUIRE(sub->GetEffectLayer(0)->AddEffect(0, "On", "", "", 0, 1000, 0, false) != nullptr);
    }
    const std::string before = f.host.LayoutText();
    auto r = f.Run("deleteModels", { { "names", json::array({ "Grid" }) } });
    INFO(r.body.dump());
    CHECK(r.code == 409);
    CHECK(r.body["withEffects"][0]["name"] == "Grid");
    CHECK(f.Has("Grid"));
    CHECK(f.host.layoutApplies == 0);
    CHECK(f.host.layoutUndo.empty());
    CHECK_FALSE(f.Undo().CanUndo());

    r = f.Run("deleteModels", { { "names", json::array({ "Grid" }) }, { "deleteEffects", true } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK_FALSE(f.Has("Grid"));
    CHECK(SeqAuto::FindRow(f.host, "Grid") == nullptr);
    // The row removal is its own sequence undo step; the layout step is separate.
    CHECK(f.Undo().CanUndo());
    CHECK(f.host.layoutUndo.size() == 1);
    REQUIRE(f.host.UndoLayout());
    CHECK(f.SameLayout(before));
}

TEST_CASE("deleteModels is all or nothing", "[automation][layout][models]") {
    ModelsFixture f;
    auto r = f.Run("deleteModels", { { "names", json::array({ "Line", "Nope" }) } });
    CHECK(r.code == 404);
    CHECK(f.Has("Line"));
    CHECK(f.host.layoutApplies == 0);
    CHECK(f.Run("deleteModels", { { "names", json::array() } }).code == 400);
}

TEST_CASE("deleteModels deletes groups too", "[automation][layout][models]") {
    ModelsFixture f;
    auto r = f.Run("deleteModels", { { "names", json::array({ "All" }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK_FALSE(f.Has("All"));
    CHECK(f.Has("Grid"));
    f.UndoTo(0);
    CHECK(f.Has("All"));
}

TEST_CASE("setGroup creates and edits groups as one undo step", "[automation][layout][models]") {
    ModelsFixture f;
    const std::string before = f.host.LayoutText();
    auto r = f.Run("setGroup", { { "name", "Pair" }, { "create", true }, { "members", json::array({ "Grid", "Line" }) }, { "layoutGroup", "Default" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.Has("Pair"));
    CHECK(f.Attr("Pair", "models") == "Grid,Line");
    CHECK(f.host.layoutUndo.size() == 1);

    REQUIRE(f.Run("setGroup", { { "name", "Pair" }, { "removeMembers", json::array({ "Grid" }) }, { "addMembers", json::array({ "Grid/Top", "All" }) } }).code == 200);
    CHECK(f.Attr("Pair", "models") == "Line,Grid/Top,All");
    REQUIRE(f.Run("setGroup", { { "name", "Pair" }, { "members", json::array({ "Line" }) }, { "attributes", { { "GridSize", 200 } } } }).code == 200);
    CHECK(f.Attr("Pair", "models") == "Line");
    CHECK(f.Attr("Pair", "GridSize") == "200");

    f.UndoTo(0);
    CHECK_FALSE(f.Has("Pair"));
    CHECK(f.SameLayout(before));
}

TEST_CASE("setGroup refuses missing members, cycles and bad creates", "[automation][layout][models]") {
    ModelsFixture f;
    CHECK(f.Run("setGroup", { { "name", "G" }, { "create", true }, { "members", json::array({ "Nope" }) } }).code == 404);
    CHECK(f.Run("setGroup", { { "name", "G" }, { "create", true }, { "members", json::array({ "Grid/Nope" }) } }).code == 404);
    CHECK(f.Run("setGroup", { { "name", "G" }, { "create", true }, { "members", json::array({ "G" }) } }).code == 400);
    CHECK(f.Run("setGroup", { { "name", "G" } }).code == 404);
    CHECK(f.Run("setGroup", { { "name", "All" }, { "create", true } }).code == 409);
    CHECK(f.Run("setGroup", { { "name", "Grid" }, { "members", json::array({ "Line" }) } }).code == 409);
    CHECK(f.Run("setGroup", { { "name", "a/b" }, { "create", true } }).code == 400);
    CHECK(f.Run("setGroup", { { "name", "All" }, { "attributes", { { "models", "Grid" } } } }).code == 400);
    CHECK(f.Run("setGroup", { { "name", "All" }, { "members", json::array({ "Grid" }) }, { "addMembers", json::array({ "Line" }) } }).code == 400);
    // A group holding All can't be put into All.
    REQUIRE(f.Run("setGroup", { { "name", "Outer" }, { "create", true }, { "members", json::array({ "All" }) } }).code == 200);
    CHECK(f.Run("setGroup", { { "name", "All" }, { "addMembers", json::array({ "Outer" }) } }).code == 400);
    CHECK(f.Attr("All", "models") == "Grid,Line");
    CHECK(f.host.layoutUndo.size() == 1);
}

TEST_CASE("addModel and setLayoutAttributes refuse sizes the editors don't allow, before building the model", "[automation][layout][models]") {
    ModelsFixture f;
    const std::string before = f.host.LayoutText();
    auto r = f.Run("addModel", { { "type", "Matrix" }, { "name", "Huge" }, { "attributes", { { "NumStrings", 30000 }, { "NodesPerString", 30000 } } } });
    INFO(r.body.dump());
    CHECK(r.code == 400);
    // Each within its own limit but too many nodes together.
    r = f.Run("addModel", { { "type", "Matrix" }, { "name", "Huge" }, { "attributes", { { "NumStrings", 5000 }, { "NodesPerString", 5000 } } } });
    CHECK(r.code == 400);
    r = f.Run("addModel", { { "type", "Matrix" }, { "name", "Neg" }, { "attributes", { { "NumStrings", -2 } } } });
    CHECK(r.code == 400);
    CHECK(f.SetAttr("Grid", "NodesPerString", "30000").code == 400);
    CHECK(f.SameLayout(before));
    CHECK(f.host.layoutApplies == 0);
    // A normal size still works.
    CHECK(f.Run("addModel", { { "type", "Matrix" }, { "name", "Fine" }, { "attributes", { { "NumStrings", 16 }, { "NodesPerString", 50 } } } }).code == 200);
}

TEST_CASE("setGroup refuses a grid size outside what the editor allows", "[automation][layout][models]") {
    ModelsFixture f;
    CHECK(f.Run("setGroup", { { "name", "All" }, { "attributes", { { "GridSize", 0 } } } }).code == 400);
    CHECK(f.Run("setGroup", { { "name", "All" }, { "attributes", { { "GridSize", 900000 } } } }).code == 400);
    CHECK(f.SetAttr("All", "GridSize", "-4").code == 400);
    CHECK(f.Run("setGroup", { { "name", "All" }, { "attributes", { { "GridSize", 800 } } } }).code == 200);
}

TEST_CASE("renameModel follows the rename into views, rename hints and refuses a timing track's name", "[automation][layout][models]") {
    ModelsFixture f;
    SequenceView* view = f.se.GetViewsManager()->AddView("Front");
    view->AddModel("Line");
    view->AddModel("Grid");
    f.AddTimingRow("Beats");

    CHECK(f.Run("renameModel", { { "from", "Line" }, { "to", "Beats" } }).code == 409);
    CHECK(f.Has("Line"));

    REQUIRE(f.Run("renameModel", { { "from", "Line" }, { "to", "Rope" } }).code == 200);
    SequenceView* now = f.se.GetViewsManager()->GetView("Front");
    REQUIRE(now != nullptr);
    CHECK(now->GetModelsString() == "Rope,Grid");
    bool hinted = false;
    for (const auto& e : f.ctx._renameHints.Entries()) {
        hinted |= e.type == LayoutRenameHints::TYPE_MODEL && e.from == "Line" && e.to == "Rope";
    }
    CHECK(hinted);
    // The hint is in the layout the app saves, so other sequences can follow.
    CHECK(f.host.LayoutText().find("from=\"Line\"") != std::string::npos);
}

TEST_CASE("model size limits hold when the counts come from the legacy parm attributes or LightsPerNode", "[automation][layout][models]") {
    ModelsFixture f;
    const std::string before = f.host.LayoutText();
    // Removing the named counts makes the deserializer read parm1/parm2.
    auto r = f.Run("addModel", { { "type", "Matrix" }, { "name", "Sneaky" },
                                 { "attributes", { { "NumStrings", nullptr }, { "NodesPerString", nullptr }, { "parm1", "5000" }, { "parm2", "5000" } } } });
    INFO(r.body.dump());
    CHECK(r.code == 400);
    r = f.Run("addModel", { { "type", "Matrix" }, { "name", "Sneaky" }, { "attributes", { { "parm1", "100000" } } } });
    CHECK(r.code == 400);
    // Lights per node multiply the node count.
    r = f.Run("addModel", { { "type", "Arches" }, { "name", "Bright" }, { "attributes", { { "NumArches", 100 }, { "NodesPerArch", 100 }, { "LightsPerNode", 1000 } } } });
    INFO(r.body.dump());
    CHECK(r.code == 400);
    r = f.Run("setLayoutAttributes", { { "changes", json::array({ { { "name", "Grid" }, { "attributes", { { "NumStrings", nullptr }, { "NodesPerString", nullptr }, { "parm1", "5000" }, { "parm2", "5000" } } } } }) } });
    INFO(r.body.dump());
    CHECK(r.code == 400);
    CHECK(f.SameLayout(before));
    CHECK(f.host.layoutApplies == 0);
    CHECK(f.Run("addModel", { { "type", "Arches" }, { "name", "Fine" }, { "attributes", { { "NumArches", 4 }, { "NodesPerArch", 50 }, { "LightsPerNode", 3 } } } }).code == 200);
}

TEST_CASE("undoing an added model that has effects is refused, and allowed once it has none", "[automation][layout][models]") {
    ModelsFixture f;
    REQUIRE(f.Run("addModel", { { "type", "Single Line" }, { "name", "Extra" } }).code == 200);
    f.AddModelRow("Extra");
    f.Seed("Extra", 0, "On", 0, 1000);
    REQUIRE(f.host.layoutUndo.size() == 1);

    Collab::LayoutFiles now, target;
    f.host.SerializeLayout(now);
    std::string why;
    REQUIRE(LayoutUndoTarget(f.host.layoutUndo.back().before, f.host.layoutUndo.back().after, now, target, why));
    CHECK(LayoutUndoModelsWithEffects(now, target, f.se) == std::vector<std::string>{ "Extra" });
    CHECK(LayoutUndoModelsWithEffects(now, now, f.se).empty());

    CHECK_FALSE(f.host.UndoLayout());
    CHECK(f.Has("Extra"));
    CHECK(f.se.GetElement("Extra")->GetEffectCount() == 1);

    {
        SeqMutationGuard::Scope setup;
        f.se.GetElement("Extra")->GetEffectLayer(0)->RemoveAllEffects(nullptr);
    }
    CHECK(LayoutUndoModelsWithEffects(now, target, f.se).empty());
    CHECK(f.host.UndoLayout());
    CHECK_FALSE(f.Has("Extra"));
}

TEST_CASE("renameModel in a row-limited session is refused before anything changes", "[automation][layout][models]") {
    ModelsFixture f;
    SeqAutomationSessions table;
    f.host.sessions = &table;
    f.host.requireConsent = true;
    auto asked = f.Run("requestEditSession", { { "client", "Claude" }, { "purpose", "test" }, { "rows", json::array({ "Line" }) }, { "layout", true } });
    REQUIRE(asked.code == 200);
    const std::string id = asked.body["request"];
    REQUIRE(table.Approve(id, f.host.now));
    const std::string token = f.Run("getEditSession", { { "request", id } }).body["session"];

    const std::string before = f.host.LayoutText();
    auto r = f.Run("renameModel", { { "session", token }, { "from", "Grid" }, { "to", "Renamed" } });
    INFO(r.body.dump());
    CHECK(r.code == 409);
    CHECK(f.Has("Grid"));
    CHECK(f.SameLayout(before));
    CHECK(f.host.layoutApplies == 0);
    CHECK(f.host.layoutUndo.empty());
    CHECK(f.se.GetElement("Grid") != nullptr);
    // A row inside the session still renames.
    r = f.Run("renameModel", { { "session", token }, { "from", "Line" }, { "to", "Renamed" } });
    INFO(r.body.dump());
    CHECK(r.code == 200);
}

TEST_CASE("setLayoutAttributes refuses a group list that would close a loop", "[automation][layout][models]") {
    ModelsFixture f;
    REQUIRE(f.Run("setGroup", { { "name", "Outer" }, { "create", true }, { "members", json::array({ "All" }) } }).code == 200);
    const std::string before = f.host.LayoutText();
    const size_t steps = f.host.layoutUndo.size();
    const int applies = f.host.layoutApplies;
    auto r = f.SetAttr("All", "models", "Grid,Outer");
    INFO(r.body.dump());
    CHECK(r.code == 400);
    CHECK(f.SameLayout(before));
    CHECK(f.host.layoutUndo.size() == steps);
    CHECK(f.host.layoutApplies == applies);
    r = f.SetAttr("Outer", "models", "Outer");
    CHECK(r.code == 400);
    CHECK(f.SetAttr("Outer", "models", "Grid").code == 200);
}

TEST_CASE("a layout undo that would close a group loop is refused", "[automation][layout][models]") {
    ModelsFixture f;
    REQUIRE(f.Run("setGroup", { { "name", "Outer" }, { "create", true }, { "members", json::array({ "All" }) } }).code == 200);
    REQUIRE(f.SetAttr("Outer", "models", "Grid").code == 200);
    REQUIRE(f.host.layoutUndo.size() == 2);

    Collab::LayoutFiles now, target;
    REQUIRE(f.host.SerializeLayout(now));
    pugi::xml_document doc;
    REQUIRE(doc.load_string(now.rgbEffects.c_str()));
    bool edited = false;
    for (pugi::xml_node g : doc.document_element().child("modelGroups").children("modelGroup")) {
        if (std::string(g.attribute("name").value()) == "All") {
            g.attribute("models").set_value("Grid,Line,Outer");
            edited = true;
        }
    }
    REQUIRE(edited);
    std::ostringstream out;
    doc.save(out, "  ");
    now.rgbEffects = out.str();

    std::string why;
    CHECK_FALSE(LayoutUndoTarget(f.host.layoutUndo.back().before, f.host.layoutUndo.back().after, now, target, why));
    CHECK_FALSE(why.empty());
}

TEST_CASE("layout size limits cover point and poly string counts and the group grid size", "[automation][layout][models]") {
    ModelsFixture f;
    const std::string before = f.host.LayoutText();
    CHECK(f.Run("addModel", { { "type", "Poly Line" }, { "name", "P1" }, { "attributes", { { "NumPoints", 100000 } } } }).code == 400);
    CHECK(f.Run("addModel", { { "type", "Poly Line" }, { "name", "P2" }, { "attributes", { { "PolyStrings", 100000 } } } }).code == 400);
    CHECK(f.Run("addModel", { { "type", "MultiPoint" }, { "name", "P3" }, { "attributes", { { "NumPoints", 100000 } } } }).code == 400);
    CHECK(f.Run("setGroup", { { "name", "All" }, { "attributes", { { "GridSize", 4001 } } } }).code == 400);
    CHECK(f.Run("setGroup", { { "name", "All" }, { "attributes", { { "GridSize", 4000 } } } }).code == 200);
    CHECK(f.SetAttr("Line", "NumPoints", "100000").code == 400);
    CHECK(f.Run("addModel", { { "type", "Poly Line" }, { "name", "P4" }, { "attributes", { { "NumPoints", 20 }, { "PolyStrings", 2 } } } }).code == 200);
    CHECK(f.Has("P4"));
    (void)before;
}

TEST_CASE("deleteModels that removes sequence rows is refused on a collaboration client", "[automation][layout][models]") {
    ModelsFixture f;
    f.host.collabClient = true;
    const std::string before = f.host.LayoutText();
    auto r = f.Run("deleteModels", { { "names", json::array({ "Line" }) } });
    INFO(r.body.dump());
    CHECK(r.code == 409);
    CHECK(f.SameLayout(before));
    CHECK(SeqAuto::FindRow(f.host, "Line") != nullptr);
}

namespace {
// Name -> its lines, for the model's submodels.
std::map<std::string, std::vector<std::string>> SubModelLines(Model* m) {
    std::map<std::string, std::vector<std::string>> r;
    for (const auto& d : m->GetDefaultSubModels()) {
        auto* sm = dynamic_cast<SubModel*>(m->GetSubModel(d.name));
        if (sm == nullptr) continue;
        for (int i = 0; i < sm->GetNumRanges(); ++i) r[d.name].push_back(sm->GetRange(i));
    }
    return r;
}
std::map<std::string, std::vector<std::string>> DefaultLines(Model* m) {
    std::map<std::string, std::vector<std::string>> r;
    for (const auto& d : m->GetDefaultSubModels()) r[d.name] = d.lines;
    return r;
}
}

TEST_CASE("addModel makes the default submodels for the attributes it was given", "[automation][layout][models][submodel]") {
    ModelsFixture f;
    auto r = f.Run("addModel", { { "type", "DmxFountain" }, { "name", "Jets" }, { "attributes", { { "EmitterHeads", "8" }, { "EmitterArrangement", "2" } } } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    Model* m = f.ctx.AllModels.GetModel("Jets");
    REQUIRE(m != nullptr);
    REQUIRE(DefaultLines(m).count("Perimeter Pumps") == 1);
    CHECK(SubModelLines(m) == DefaultLines(m));

    // Ones only the attributes bring.
    r = f.Run("addModel", { { "type", "DmxLightBar" }, { "name", "Bar" }, { "attributes", { { "LightBarCellChannels", "RGBA" } } } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    m = f.ctx.AllModels.GetModel("Bar");
    REQUIRE(m->GetSubModel("Amber") != nullptr);
    CHECK(SubModelLines(m) == DefaultLines(m));

    // Attributes that take a part away leave its submodel out.
    r = f.Run("addModel", { { "type", "DmxSkull" }, { "name", "Bones" }, { "attributes", { { "HasJaw", "0" } } } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    m = f.ctx.AllModels.GetModel("Bones");
    CHECK(m->GetSubModel("Jaw") == nullptr);
    CHECK(m->GetNumSubModels() == (int)m->GetDefaultSubModels().size());

    // Without attributes, as the app makes one.
    r = f.Run("addModel", { { "type", "DmxFountain" }, { "name", "Plain" } });
    REQUIRE(r.code == 200);
    m = f.ctx.AllModels.GetModel("Plain");
    CHECK(m->GetNumSubModels() == 2);
    CHECK(SubModelLines(m) == DefaultLines(m));
}

TEST_CASE("setLayoutAttributes moves default submodels nobody edited", "[automation][layout][models][submodel]") {
    ModelsFixture f;
    REQUIRE(f.Run("addModel", { { "type", "DmxFountain" }, { "name", "Jets" } }).code == 200);
    REQUIRE(f.Run("setSubModel", { { "model", "Jets" }, { "name", "Pumps" }, { "strands", json::array({ "1,5" }) } }).code == 200);
    const size_t steps = f.host.layoutUndo.size();
    const std::string before = f.host.LayoutText();

    auto r = f.SetAttr("Jets", "EmitterHeads", "9");
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    Model* m = f.ctx.AllModels.GetModel("Jets");
    const auto want = DefaultLines(m);
    auto have = SubModelLines(m);
    CHECK(have["Lights"] == want.at("Lights"));
    CHECK(have["Pumps"] == std::vector<std::string>{ "1,5" }); // the user's own
    CHECK(r.body["records"][0]["subModels"] == json::array({ "Lights" }));

    // A part the change brings gets its submodel.
    r = f.SetAttr("Jets", "EmitterArrangement", "2");
    REQUIRE(r.code == 200);
    m = f.ctx.AllModels.GetModel("Jets");
    CHECK(SubModelLines(m)["Center Pumps"] == DefaultLines(m).at("Center Pumps"));

    // The submodels are part of the same undo step.
    f.UndoTo(steps);
    CHECK(f.SameLayout(before));

    // A model with no default submodels keeps the ones it has.
    REQUIRE(f.SetAttr("Grid", "NumStrings", "5").code == 200);
    CHECK(f.ctx.AllModels.GetModel("Grid")->GetNumSubModels() == 1);
}

TEST_CASE("describeModelType tells of default submodels", "[automation][layout][models][submodel]") {
    ModelsFixture f;
    auto r = f.Run("describeModelType", { { "type", "DmxFountain" } });
    REQUIRE(r.code == 200);
    REQUIRE(r.body.contains("defaultSubModels"));
    CHECK(r.body["defaultSubModels"][0]["name"] == "Pumps");
    CHECK_FALSE(f.Run("describeModelType", { { "type", "Matrix" } }).body.contains("defaultSubModels"));
}

namespace {

// The channels of a group's nodes, which must all belong to models that still exist.
std::multiset<int> GroupChannels(ModelsFixture& f, const std::string& name) {
    INFO(name);
    auto* g = dynamic_cast<ModelGroup*>(f.ctx.AllModels.GetModel(name));
    REQUIRE(g != nullptr);
    g->CheckForChanges();
    for (Model* m : g->Models()) CHECK(f.ctx.AllModels.IsModelValid(m));
    std::multiset<int> out;
    for (uint32_t i = 0; i < g->GetNodeCount(); ++i) {
        CHECK(f.ctx.AllModels.IsModelValid(g->GetNode(i)->model));
        out.insert((int)g->GetNode(i)->ActChan);
    }
    return out;
}

// The first channels of `n` RGB nodes from start channel `start`.
std::multiset<int> Channels(int start, int n) {
    std::multiset<int> out;
    for (int i = 0; i < n; ++i) out.insert(start - 1 + i * 3);
    return out;
}

std::multiset<int> Both(std::multiset<int> a, const std::multiset<int>& b) {
    a.insert(b.begin(), b.end());
    return a;
}

} // namespace

TEST_CASE("One edit of several models reaches every group they are in, and undo takes it back", "[automation][layout][models]") {
    ModelsFixture f;
    // "Above" sorts before the group inside it, so it can't rely on that one being done first.
    for (const auto& [name, members] : { std::pair{ "Inner", json::array({ "Grid" }) }, std::pair{ "Above", json::array({ "Inner", "Line" }) },
                                         std::pair{ "Parts", json::array({ "Grid/Top", "Line" }) } }) {
        REQUIRE(f.Run("setGroup", { { "name", name }, { "create", true }, { "members", members } }).code == 200);
    }
    const size_t steps = f.host.layoutUndo.size();
    const std::string before = f.host.LayoutText();
    auto check = [&](int gridNodes, int lineNodes) {
        INFO(gridNodes << " and " << lineNodes << " nodes");
        const auto grid = Channels(1, gridNodes);
        const auto line = Channels(100, lineNodes);
        CHECK(GroupChannels(f, "Inner") == grid);
        CHECK(GroupChannels(f, "Above") == Both(grid, line));
        CHECK(GroupChannels(f, "All") == Both(grid, line));
        CHECK(GroupChannels(f, "Parts") == Both(Channels(1, 2), line));
    };
    check(12, 4);

    json grid = { { "name", "Grid" }, { "attributes", { { "NodesPerString", 5 } } } };
    json line = { { "name", "Line" }, { "attributes", { { "NodesPerString", 7 } } } };
    auto r = f.Run("setLayoutAttributes", { { "changes", json::array({ grid, line }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    check(15, 7);
    f.UndoTo(steps);
    check(12, 4);

    // The groups replaced in the same step as the models in them.
    json changes = json::array({ grid });
    for (const char* g : { "Above", "Inner", "All" }) changes.push_back({ { "name", g }, { "attributes", { { "GridSize", 300 } } } });
    REQUIRE(f.Run("setLayoutAttributes", { { "changes", changes } }).code == 200);
    CHECK(f.host.layoutUndo.size() == steps + 1);
    CHECK(f.Attr("Above", "GridSize") == "300");
    check(15, 4);
    f.UndoTo(steps);
    check(12, 4);
    CHECK(f.SameLayout(before));
}

TEST_CASE("A layout edit that goes through, and its undo, still queue their work in the app", "[automation][layout][models]") {
    ModelsFixture f;
    OutputModelManager& work = *f.ctx.GetOutputModelManager();
    work.DisableASAPWork(false);
    const bool refusedFirst = GENERATE(false, true);
    if (refusedFirst) REQUIRE(f.SetAttr("Nope", "NodesPerString", "7").code == 404);
    work.GetASAPWork();
    REQUIRE(f.SetAttr("Line", "NodesPerString", "7").code == 200);
    CHECK(work.PeekASAPWork() != 0);
    CHECK_FALSE(work.IsASAPWorkDisabled());
    work.GetASAPWork();
    REQUIRE(f.host.UndoLayout());
    CHECK(work.PeekASAPWork() != 0);
}

TEST_CASE("setGroup sets several groups as one undo step", "[automation][layout][models]") {
    ModelsFixture f;
    auto r = f.Run("setGroup", { { "groups", json::array({ { { "name", "Inner" }, { "create", true }, { "members", json::array({ "Grid" }) } },
                                                           { { "name", "Outer" }, { "create", true }, { "members", json::array({ "Inner", "Line" }) } },
                                                           { { "name", "All" }, { "removeMembers", json::array({ "Line" }) } } }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["groups"].size() == 3);
    CHECK(r.body["groups"][1]["members"] == json::array({ "Inner", "Line" }));
    CHECK(f.Attr("Outer", "models") == "Inner,Line");
    CHECK(f.Attr("All", "models") == "Grid");
    CHECK(f.host.layoutUndo.size() == 1);
    CHECK(f.host.layoutApplies == 1);

    // A loop only the second one closes.
    r = f.Run("setGroup", { { "groups", json::array({ { { "name", "New" }, { "create", true }, { "members", json::array({ "Outer" }) } },
                                                      { { "name", "Inner" }, { "addMembers", json::array({ "New" }) } } }) } });
    CHECK(r.code == 400);
    CHECK(r.body["msg"].get<std::string>().rfind("groups[1]: ", 0) == 0);
    CHECK_FALSE(f.Has("New"));
    f.UndoTo(0);
    CHECK_FALSE(f.Has("Outer"));
    CHECK(f.Attr("All", "models") == "Grid,Line");
}

TEST_CASE("Describing model types and refused edits queue no work in the app", "[automation][layout][models]") {
    ModelsFixture f;
    OutputModelManager& work = *f.ctx.GetOutputModelManager();
    work.DisableASAPWork(false);
    work.GetASAPWork();
    REQUIRE(f.Run("listModelTypes").code == 200);
    REQUIRE(f.Run("describeModelType", { { "type", "Tree" } }).code == 200);
    REQUIRE(f.Run("setLayoutAttributes", { { "changes", json::array({ { { "name", "Grid" }, { "attributes", { { "parm1", 3 } } } }, { { "name", "Nope" }, { "attributes", { { "parm1", 3 } } } } }) } }).code == 404);
    CHECK(work.PeekASAPWork() == 0);
    CHECK_FALSE(work.IsASAPWorkDisabled());
}

TEST_CASE("A layout edit says which undo takes it back", "[automation][layout][models]") {
    ModelsFixture f;
    auto r = f.Run("setGroup", { { "name", "All" }, { "removeMembers", json::array({ "Line" }) } });
    REQUIRE(r.code == 200);
    CHECK(r.body["undo"] == "Edit group All");
    CHECK(r.body["undoHow"].get<std::string>().find("layout editor") != std::string::npos);
}

TEST_CASE("setGroup and addModel refuse fields beside their array and a name given twice", "[automation][layout][models]") {
    ModelsFixture f;
    auto refused = [&](const char* cmd, const json& args, const char* word) {
        auto r = f.Run(cmd, args);
        INFO(r.body.dump());
        CHECK(r.code == 400);
        CHECK(r.body["msg"].get<std::string>().find(word) != std::string::npos);
    };
    const json line = { { "name", "All" }, { "removeMembers", json::array({ "Line" }) } };
    refused("setGroup", { { "name", "All" }, { "addMembers", json::array({ "Line" }) }, { "groups", json::array({ line }) } }, "'addMembers'");
    refused("setGroup", { { "create", true }, { "groups", json::array({ line }) } }, "'create'");
    refused("setGroup", { { "model", "Line" }, { "groups", json::array({ line }) } }, "'model'");
    refused("setGroup", { { "groups", json::array({ line, { { "name", "All" }, { "addMembers", json::array({ "Line" }) } } }) } }, "twice");
    refused("addModel", { { "type", "Arches" }, { "models", json::array({ { { "type", "Star" } } }) } }, "'type'");
    CHECK(f.host.layoutUndo.empty());

    auto r = f.Run("setGroup", { { "label", "Smaller" }, { "name", nullptr }, { "groups", json::array({ line }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.host.layoutUndo.back().label == "Smaller");
}
