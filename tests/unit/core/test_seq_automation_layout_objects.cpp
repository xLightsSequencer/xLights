#include "test_seq_automation_common.h"

#include <catch2/catch_approx.hpp>
#include <fstream>
#include <pugixml.hpp>
#include <set>

#include "models/ModelGroup.h"
#include "models/ModelManager.h"
#include "models/ViewObject.h"
#include "models/GridlinesObject.h"
#include "models/RulerObject.h"
#include "models/TerrainObject.h"
#include "models/ViewObjectManager.h"

// addViewObject / deleteViewObjects / listViewObjectTypes: view objects of the
// 3D layout added and removed as one layout undo step.

using namespace seqauto_test;

namespace {

struct ObjFixture : AutoFixture {
    SeqAutomationSessions table;
    std::string Approve() {
        auto r = Run("requestEditSession", { { "client", "Claude" }, { "purpose", "Set up the layout" }, { "layout", true } });
        REQUIRE(r.code == 200);
        const std::string id = r.body["request"];
        REQUIRE(table.Approve(id, host.now));
        return Run("getEditSession", { { "request", id } }).body["session"];
    }
    void MakeRemote() {
        host.sessions = &table;
        host.requireConsent = true;
        AutomationCaller page;
        page.kind = AutomationCaller::Kind::Remote;
        page.id = "host:192.0.2.5";
        host.SetCaller(page);
    }
    bool Has(const std::string& n) { return ctx.AllObjects.GetViewObject(n) != nullptr; }
    bool UndoMatches(const std::string& before) {
        REQUIRE(host.UndoLayout());
        Collab::LayoutFiles a, b;
        a.rgbEffects = before;
        b.rgbEffects = host.LayoutText();
        a.networks = b.networks = "<xrgb/>";
        return Collab::LayoutDelta::Diff(a, b).is_null();
    }
};

} // namespace

TEST_CASE("listViewObjectTypes lists the types addViewObject accepts", "[automation][layout][objects]") {
    ObjFixture f;
    auto r = f.Run("listViewObjectTypes");
    REQUIRE(r.code == 200);
    std::set<std::string> got;
    for (const auto& t : r.body["types"]) got.insert(t["type"]);
    CHECK(got == std::set<std::string>{ "Mesh", "Image", "Gridlines", "Ruler", "Terrain" });
}

TEST_CASE("addViewObject adds each type to memory with a unique name", "[automation][layout][objects]") {
    ObjFixture f;
    f.show.dir.Write("House.obj", "o house\n");
    f.show.dir.Write("photo.png", "x");
    const std::string before = f.host.LayoutText();
    for (const char* type : { "Mesh", "Image", "Gridlines", "Ruler", "Terrain" }) {
        INFO(type);
        json args = { { "type", type } };
        if (std::string(type) == "Mesh") args["file"] = "House.obj";
        if (std::string(type) == "Image") args["file"] = "photo.png";
        auto r = f.Run("addViewObject", args);
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        CHECK(r.body["name"] == type);
        CHECK(f.Has(type));
    }
    // A second of the same type gets a different name.
    auto r2 = f.Run("addViewObject", { { "type", "mesh" } });
    REQUIRE(r2.code == 200);
    CHECK(r2.body["name"] != "Mesh");
    CHECK(f.Has(r2.body["name"]));
    CHECK(f.host.layoutUndo.size() == 6);

    // Undo steps back through each.
    for (int i = 0; i < 5; ++i) REQUIRE(f.host.UndoLayout());
    CHECK(f.UndoMatches(before));
    CHECK_FALSE(f.Has("Mesh"));
    CHECK(f.ctx.AllObjects.size() == 0);
}

TEST_CASE("addViewObject: name, layout group, center, attributes and several at once", "[automation][layout][objects]") {
    ObjFixture f;
    const std::string before = f.host.LayoutText();
    auto r = f.Run("addViewObject", { { "objects", json::array({ { { "type", "Gridlines" }, { "name", "Ground" }, { "center", { { "x", 10 }, { "y", 0 }, { "z", -5 } } }, { "attributes", { { "GridLineSpacing", 24 } } } },
                                                                 { { "type", "Ruler" }, { "layoutGroup", "Default" } } }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["names"].size() == 2);
    CHECK(f.host.layoutUndo.size() == 1);
    ViewObject* g = f.ctx.AllObjects.GetViewObject("Ground");
    REQUIRE(g != nullptr);
    CHECK(g->GetObjectScreenLocation().GetHcenterPos() == Catch::Approx(10));
    CHECK(g->GetObjectScreenLocation().GetDcenterPos() == Catch::Approx(-5));
    CHECK(f.Has("Ruler"));
    CHECK(f.UndoMatches(before));
    CHECK_FALSE(f.Has("Ground"));
}

TEST_CASE("addViewObject refuses a taken name, an unknown type and bad input, changing nothing", "[automation][layout][objects]") {
    ObjFixture f;
    REQUIRE(f.Run("addViewObject", { { "type", "Ruler" }, { "name", "R1" } }).code == 200);
    const size_t undo = f.host.layoutUndo.size();
    CHECK(f.Run("addViewObject", { { "type", "Ruler" }, { "name", "R1" } }).code == 409);
    CHECK(f.Run("addViewObject", { { "type", "Gridlines" }, { "name", "Line" } }).code == 409); // a model's name
    CHECK(f.Run("addViewObject", { { "type", "Banana" } }).code == 400);
    CHECK(f.Run("addViewObject", { { "type", "Ruler" }, { "file", "x.obj" } }).code == 400);
    CHECK(f.Run("addViewObject", { { "type", "Ruler" }, { "center", { 1, 2 } } }).code == 400);
    CHECK(f.Run("addViewObject", { { "type", "Ruler" }, { "attributes", { { "DisplayAs", "Mesh" } } } }).code == 400);
    // All or nothing across a batch.
    auto r = f.Run("addViewObject", { { "objects", json::array({ { { "type", "Gridlines" }, { "name", "G9" } }, { { "type", "Ruler" }, { "name", "R1" } } }) } });
    CHECK(r.code == 409);
    CHECK_FALSE(f.Has("G9"));
    CHECK(f.host.layoutUndo.size() == undo);
}

TEST_CASE("addViewObject refuses a name the layout editor would change, as addModel does", "[automation][layout][objects]") {
    ObjFixture f;
    const size_t objects = f.ctx.AllObjects.size();
    for (const char* bad : { "Yard/Tree", "a,b", "x@y", " padded ", "a:b", "a|b", "a;b", "a~b", "a!b", "a\\b", "a\tb", "a\x01" "b", "a\x7f" "b" }) {
        INFO(bad);
        auto r = f.Run("addViewObject", { { "type", "Gridlines" }, { "name", bad } });
        INFO(r.body.dump());
        CHECK(r.code == 400);
        CHECK(r.body.value("msg", std::string()).find("Nothing was changed.") != std::string::npos);
        CHECK_FALSE(f.Has(bad));
    }
    // In a batch, one bad name adds none of them.
    auto r = f.Run("addViewObject", { { "objects", json::array({ { { "type", "Gridlines" }, { "name", "Ground" } }, { { "type", "Ruler" }, { "name", "Yard/Ruler" } } }) } });
    CHECK(r.code == 400);
    CHECK_FALSE(f.Has("Ground"));
    CHECK(f.ctx.AllObjects.size() == objects);
    CHECK(f.host.layoutUndo.empty());

    // A clean name, and no name at all, still work.
    auto ok = f.Run("addViewObject", { { "type", "Gridlines" }, { "name", "Yard Grid" } });
    INFO(ok.body.dump());
    REQUIRE(ok.code == 200);
    CHECK(f.Has("Yard Grid"));
    auto dflt = f.Run("addViewObject", { { "type", "Ruler" } });
    REQUIRE(dflt.code == 200);
    CHECK(dflt.body["name"] == "Ruler");
    CHECK(f.Has("Ruler"));
}

TEST_CASE("addViewObject: a file must exist, and callers that can't use files stay in the show", "[automation][layout][objects]") {
    ObjFixture f;
    f.show.dir.Write("House.obj", "o house\n");
    // A local caller: a missing file is 404, a file anywhere on this computer is fine.
    CHECK(f.Run("addViewObject", { { "type", "Mesh" }, { "file", "Nope.obj" } }).code == 404);
    const std::string outside = (f.show.dir.path.parent_path() / "outside_house.obj").string();
    { std::ofstream(outside) << "o x\n"; }
    CHECK(f.Run("addViewObject", { { "type", "Mesh" }, { "name", "Local", }, { "file", outside } }).code == 200);
    std::filesystem::remove(outside);

    f.MakeRemote();
    const std::string token = f.Approve();
    auto run = [&](const std::string& file, const std::string& name) {
        return f.Run("addViewObject", { { "session", token }, { "type", "Mesh" }, { "name", name }, { "file", file } });
    };
    CHECK(run("/etc/passwd", "A").code == 403);
    CHECK(run("../outside.obj", "B").code == 403);
    CHECK(run("C:\\Users\\x\\h.obj", "C").code == 403);
    CHECK(run("Missing.obj", "D").code == 403);
    CHECK_FALSE(f.Has("A"));
    CHECK_FALSE(f.Has("B"));
    CHECK(run("House.obj", "E").code == 200);
    CHECK(f.Has("E"));
}

TEST_CASE("deleteViewObjects removes them as one undo step, all or nothing", "[automation][layout][objects]") {
    ObjFixture f;
    REQUIRE(f.Run("addViewObject", { { "objects", json::array({ { { "type", "Ruler" }, { "name", "R1" } }, { { "type", "Gridlines" }, { "name", "G1" } } }) } }).code == 200);
    const std::string before = f.host.LayoutText();
    auto bad = f.Run("deleteViewObjects", { { "names", json::array({ "R1", "Missing" }) } });
    CHECK(bad.code == 404);
    CHECK(f.Has("R1"));
    auto r = f.Run("deleteViewObjects", { { "names", json::array({ "R1", "G1" }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK_FALSE(f.Has("R1"));
    CHECK_FALSE(f.Has("G1"));
    CHECK(f.UndoMatches(before));
    CHECK(f.Has("R1"));
    CHECK(f.Has("G1"));
}

TEST_CASE("addViewObject and deleteViewObjects need a layout session", "[automation][layout][objects][consent]") {
    ObjFixture f;
    f.MakeRemote();
    CHECK(f.Run("addViewObject", { { "type", "Ruler" } }).code == 401);
    CHECK(f.ctx.AllObjects.size() == 0);
    CHECK(f.Run("deleteViewObjects", { { "names", json::array({ "x" }) } }).code == 401);
}

TEST_CASE("addViewObject and setLayoutAttributes refuse a spacing below 1", "[automation][layout][objects]") {
    ObjFixture f;
    const std::string before = f.host.LayoutText();
    CHECK(f.Run("addViewObject", { { "type", "Gridlines" }, { "attributes", { { "GridLineSpacing", 0 } } } }).code == 400);
    CHECK(f.Run("addViewObject", { { "type", "Gridlines" }, { "attributes", { { "GridLineSpacing", -5 } } } }).code == 400);
    CHECK(f.Run("addViewObject", { { "type", "Terrain" }, { "attributes", { { "TerrianLineSpacing", 0 } } } }).code == 400);
    CHECK(f.host.layoutUndo.size() == 0);
    REQUIRE(f.Run("addViewObject", { { "type", "Gridlines" }, { "name", "G" } }).code == 200);
    auto r = f.Run("setLayoutAttributes", { { "changes", json::array({ { { "name", "G" }, { "attributes", { { "GridLineSpacing", 0 } } } } }) } });
    CHECK(r.code == 400);
}

TEST_CASE("Gridlines and terrain objects clamp a spacing from a file to at least 1", "[automation][layout][objects]") {
    ObjFixture f;
    ViewObjectManager& vm = f.ctx.AllObjects;
    GridlinesObject g(vm);
    g.SetGridLineSpacing(0);
    CHECK(g.GetGridLineSpacing() == 1);
    g.SetGridLineSpacing(-9);
    CHECK(g.GetGridLineSpacing() == 1);
    TerrainObject t(vm);
    t.SetSpacing(0);
    CHECK(t.GetSpacing() == 1);
}

TEST_CASE("Attributes that name files are held to the show folder for callers that can't use files", "[automation][layout][objects]") {
    ObjFixture f;
    f.show.dir.Write("House.obj", "o house\n");
    f.MakeRemote();
    const std::string token = f.Approve();
    auto add = [&](const json& attrs, const std::string& name, const std::string& type = "Mesh") {
        return f.Run("addViewObject", { { "session", token }, { "type", type }, { "name", name }, { "attributes", attrs } });
    };
    CHECK(add({ { "ObjFile", "/etc/passwd" } }, "A").code == 403);
    CHECK(add({ { "ObjFile", "../x.obj" } }, "B").code == 403);
    CHECK(add({ { "Image", "/etc/hosts" } }, "C", "Image").code == 403);
    CHECK_FALSE(f.Has("A"));
    CHECK(add({ { "ObjFile", "House.obj" } }, "D").code == 200);
    auto r = f.Run("setLayoutAttributes", { { "session", token }, { "changes", json::array({ { { "name", "D" }, { "attributes", { { "ObjFile", "/etc/passwd" } } } } }) } });
    CHECK(r.code == 403);
    auto m = f.Run("addModel", { { "session", token }, { "type", "Image" }, { "attributes", { { "Image", "/etc/hosts" } } } });
    CHECK(m.code == 403);
}

TEST_CASE("view object sizes stay within what the property grid allows", "[automation][layout][objects]") {
    ObjFixture f;
    const std::string before = f.host.LayoutText();
    for (const char* key : { "GridWidth", "GridHeight" }) {
        INFO(key);
        CHECK(f.Run("addViewObject", { { "type", "Gridlines" }, { "attributes", { { key, 2000000000 } } } }).code == 400);
        CHECK(f.Run("addViewObject", { { "type", "Gridlines" }, { "attributes", { { key, 100001 } } } }).code == 400);
        CHECK(f.Run("addViewObject", { { "type", "Gridlines" }, { "attributes", { { key, 0 } } } }).code == 400);
    }
    CHECK(f.Run("addViewObject", { { "type", "Terrain" }, { "attributes", { { "TerrianWidth", 2000000000 } } } }).code == 400);
    CHECK(f.Run("addViewObject", { { "type", "Terrain" }, { "attributes", { { "TerrianDepth", 100001 } } } }).code == 400);
    // In range each, but too many points together.
    CHECK(f.Run("addViewObject", { { "type", "Terrain" }, { "attributes", { { "TerrianWidth", 100000 }, { "TerrianDepth", 100000 }, { "TerrianLineSpacing", 1 } } } }).code == 400);
    CHECK(f.host.LayoutText() == before);
    CHECK(f.host.layoutUndo.empty());

    REQUIRE(f.Run("addViewObject", { { "type", "Gridlines" }, { "name", "G" } }).code == 200);
    auto r = f.Run("setLayoutAttributes", { { "changes", json::array({ { { "name", "G" }, { "attributes", { { "GridWidth", 2000000000 } } } } }) } });
    CHECK(r.code == 400);
    REQUIRE(f.Run("addViewObject", { { "type", "Terrain" }, { "name", "T" } }).code == 200);
    r = f.Run("setLayoutAttributes", { { "changes", json::array({ { { "name", "T" }, { "attributes", { { "TerrianWidth", 100000 }, { "TerrianDepth", 100000 }, { "TerrianLineSpacing", 1 } } } } }) } });
    CHECK(r.code == 400);
    CHECK(f.Run("addViewObject", { { "type", "Gridlines" }, { "attributes", { { "GridWidth", 100000 }, { "GridHeight", 100000 } } } }).code == 200);
}

TEST_CASE("gridlines and terrain objects clamp extents read from a file", "[automation][layout][objects]") {
    ObjFixture f;
    ViewObjectManager& vm = f.ctx.AllObjects;
    GridlinesObject g(vm);
    g.SetGridWidth(2000000000);
    g.SetGridHeight(-4);
    CHECK(g.GetGridWidth() == 100000);
    CHECK(g.GetGridHeight() == 1);
    TerrainObject t(vm);
    t.SetWidth(2000000000);
    t.SetDepth(0);
    CHECK(t.GetWidth() == 100000);
    CHECK(t.GetDepth() == 1);
}

TEST_CASE("addViewObject keeps one ruler, and building a record never disturbs the show's ruler", "[automation][layout][objects]") {
    ObjFixture f;
    REQUIRE(f.Run("addViewObject", { { "type", "Ruler" } }).code == 200);
    RulerObject* real = RulerObject::GetRuler();
    REQUIRE(real != nullptr);
    const size_t undo = f.host.layoutUndo.size();

    CHECK(f.Run("addViewObject", { { "type", "Ruler" }, { "name", "Second" } }).code == 409);
    CHECK(f.Run("addViewObject", { { "objects", json::array({ { { "type", "Gridlines" } }, { { "type", "Ruler" }, { "name", "Third" } } }) } }).code == 409);
    CHECK_FALSE(f.Has("Second"));
    CHECK_FALSE(f.Has("Gridlines"));
    CHECK(f.host.layoutUndo.size() == undo);
    CHECK(RulerObject::GetRuler() == real);

    // Temporaries built from the record neither replace nor clear the ruler.
    {
        pugi::xml_document d;
        pugi::xml_node rec = d.append_child("view_object");
        rec.append_attribute("DisplayAs") = "Ruler";
        rec.append_attribute("name") = "Temp";
        std::unique_ptr<ViewObject> temp(f.ctx.AllObjects.CreateObject(rec));
        REQUIRE(temp != nullptr);
        CHECK(RulerObject::GetRuler() == real);
    }
    CHECK(RulerObject::GetRuler() == real);

    // Two rulers in one batch.
    ObjFixture g;
    CHECK(g.Run("addViewObject", { { "objects", json::array({ { { "type", "Ruler" }, { "name", "A" } }, { { "type", "Ruler" }, { "name", "B" } } }) } }).code == 409);
    CHECK(g.ctx.AllObjects.size() == 0);
}

TEST_CASE("Editing a view object leaves the models as they are, and undo restores it", "[automation][layout][objects]") {
    ObjFixture f;
    REQUIRE(f.Run("addViewObject", { { "type", "Gridlines" }, { "name", "Ground" }, { "attributes", { { "GridLineSpacing", 24 } } } }).code == 200);
    auto spacing = [&]() {
        auto* g = dynamic_cast<GridlinesObject*>(f.ctx.AllObjects.GetViewObject("Ground"));
        REQUIRE(g != nullptr);
        return g->GetGridLineSpacing();
    };
    json ground = { { "name", "Ground" }, { "attributes", { { "GridLineSpacing", 30 } } } };
    const std::string before = f.host.LayoutText();
    const Model* grid = f.ctx.AllModels.GetModel("Grid");
    auto* all = dynamic_cast<ModelGroup*>(f.ctx.AllModels.GetModel("All"));
    REQUIRE(all != nullptr);
    f.ctx.AllModels.RecalcStartChannels(); // the first one after loading can still change something
    all->CheckForChanges();
    const uint32_t rebuilds = all->GetRebuildCount();
    REQUIRE(f.Run("setLayoutAttributes", { { "changes", json::array({ ground }) } }).code == 200);
    CHECK(spacing() == 30);
    // Not made again: the rows and previews hold on to them.
    CHECK(f.ctx.AllModels.GetModel("Grid") == grid);
    CHECK(f.ctx.AllModels.GetModel("All") == all);
    all->CheckForChanges();
    CHECK(all->GetRebuildCount() == rebuilds);
    CHECK(f.UndoMatches(before));
    CHECK(spacing() == 24);

    // An object and a model in one step.
    const size_t steps = f.host.layoutUndo.size();
    json line = { { "name", "Line" }, { "attributes", { { "NodesPerString", 7 } } } };
    REQUIRE(f.Run("setLayoutAttributes", { { "changes", json::array({ line, ground }) } }).code == 200);
    CHECK(f.host.layoutUndo.size() == steps + 1);
    CHECK(spacing() == 30);
    CHECK(f.ctx.AllModels.GetModel("Line")->GetNodeCount() == 7);
    CHECK(f.UndoMatches(before));
    CHECK(spacing() == 24);
    CHECK(f.ctx.AllModels.GetModel("Line")->GetNodeCount() == 4);
}

TEST_CASE("A view object with a model's name is read and changed by its kind", "[automation][layout][objects]") {
    // Automation doesn't make one, but a show file can have it.
    ObjFixture f;
    pugi::xml_document doc;
    REQUIRE(doc.load_string("<view_object name=\"Grid\" DisplayAs=\"Gridlines\" GridLineSpacing=\"24\"/>"));
    ViewObject* obj = f.ctx.AllObjects.CreateObject(doc.document_element());
    REQUIRE(obj != nullptr);
    f.ctx.AllObjects.AddViewObject(obj);

    auto r = f.Run("getLayoutRecord", { { "name", "Grid" } });
    REQUIRE(r.code == 200);
    CHECK(r.body["kind"] == "model");
    CHECK(r.body["attributes"]["DisplayAs"] == "Matrix");
    r = f.Run("getLayoutRecord", { { "name", "Grid" }, { "kind", "object" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["kind"] == "object");
    CHECK(r.body["attributes"]["DisplayAs"] == "Gridlines");

    const Model* grid = f.ctx.AllModels.GetModel("Grid");
    REQUIRE(f.Run("setLayoutAttributes", { { "changes", json::array({ { { "name", "Grid" }, { "kind", "object" }, { "attributes", { { "GridLineSpacing", 30 } } } } }) } }).code == 200);
    CHECK(f.Run("getLayoutRecord", { { "name", "Grid" }, { "kind", "object" } }).body["attributes"]["GridLineSpacing"] == "30");
    CHECK(f.ctx.AllModels.GetModel("Grid") == grid);
}

TEST_CASE("addViewObject refuses fields beside 'objects'", "[automation][layout][objects]") {
    ObjFixture f;
    auto r = f.Run("addViewObject", { { "name", "Ground" }, { "objects", json::array({ { { "type", "Gridlines" } } }) } });
    INFO(r.body.dump());
    CHECK(r.code == 400);
    CHECK(r.body["msg"].get<std::string>().find("'name'") != std::string::npos);
    CHECK(f.host.layoutUndo.empty());
}
