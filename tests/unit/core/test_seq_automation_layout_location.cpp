#include "test_seq_automation_common.h"

#include <cmath>
#include <limits>
#include <utility>

#include "models/Model.h"
#include "support/NonFinite.h"

// getLayout and setModelLocation: where models and view objects sit, read and
// changed in world units. The show has one of each location type: boxed (with
// a rotation), two-point, three-point, poly line, and a view object.

using namespace seqauto_test;

namespace {

struct LocShow {
    TempDir dir;
    FixFileReset reset;
    LocShow() {
        dir.Write("xlights_networks.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb version=\"2\"/>\n");
        dir.Write("xlights_rgbeffects.xml",
                  "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb>\n<models>\n"
                  "<model name=\"Wall\" DisplayAs=\"Matrix\" StartChannel=\"1\" NumStrings=\"3\" NodesPerString=\"4\" StrandsPerString=\"1\" "
                  "WorldPosX=\"100\" WorldPosY=\"50\" WorldPosZ=\"10\" ScaleX=\"2\" ScaleY=\"3\" ScaleZ=\"1\" RotateX=\"0\" RotateY=\"30\" RotateZ=\"15\"/>\n"
                  "<model name=\"Frozen\" DisplayAs=\"Matrix\" StartChannel=\"200\" NumStrings=\"2\" NodesPerString=\"2\" StrandsPerString=\"1\" "
                  "WorldPosX=\"20\" WorldPosY=\"20\" WorldPosZ=\"0\" Locked=\"1\"/>\n"
                  "<model name=\"Line\" DisplayAs=\"Single Line\" StartChannel=\"400\" NumStrings=\"1\" NodesPerString=\"4\" "
                  "WorldPosX=\"0\" WorldPosY=\"10\" WorldPosZ=\"5\" X2=\"40\" Y2=\"10\" Z2=\"0\"/>\n"
                  "<model name=\"Arch\" DisplayAs=\"Arches\" StartChannel=\"500\" NumArches=\"1\" NodesPerArch=\"10\" "
                  "WorldPosX=\"10\" WorldPosY=\"0\" WorldPosZ=\"0\" X2=\"60\" Y2=\"0\" Z2=\"0\" Height=\"1.5\" RotateX=\"0\"/>\n"
                  "<model name=\"Poly\" DisplayAs=\"Poly Line\" StartChannel=\"700\" NumStrings=\"1\" NodesPerString=\"6\" NumPoints=\"3\" "
                  "PointData=\"0.0,0.0,0.0,5.0,5.0,0.0,10.0,0.0,0.0\" WorldPosX=\"1\" WorldPosY=\"2\" WorldPosZ=\"3\" ScaleX=\"2\" ScaleY=\"2\" ScaleZ=\"2\"/>\n"
                  "</models>\n<modelGroups>\n"
                  "<modelGroup name=\"All\" models=\"Wall,Line\" layout=\"minimalGrid\" GridSize=\"400\" selected=\"0\"/>\n"
                  "</modelGroups>\n<view_objects>\n"
                  "<view_object name=\"Floor\" DisplayAs=\"Gridlines\" WorldPosX=\"0\" WorldPosY=\"0\" WorldPosZ=\"0\" ScaleX=\"1\" ScaleY=\"1\" ScaleZ=\"1\"/>\n"
                  "</view_objects>\n</xrgb>\n");
    }
};

struct LocFixture {
    LocShow show;
    HeadlessRenderContext ctx;
    SequenceElements& se;
    TestHost host;

    LocFixture() : se(ctx.GetSequenceElements()), host(ctx) {
        REQUIRE(ctx.LoadShowFolder(show.dir.path.string()));
        se.SetViewsManager(&ctx._sequenceViewManager);
        se.SetFrequency(40);
    }
    SeqAutomationResult Run(const std::string& cmd, const json& args = json::object()) {
        auto r = RunSeqAutomation(host, cmd, args);
        REQUIRE(r.has_value());
        return *r;
    }
    json Item(const std::string& name) {
        auto r = Run("getLayout", { { "names", json::array({ name }) } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        REQUIRE(r.body["items"].size() == 1);
        return r.body["items"][0];
    }
    json Loc(const std::string& name) { return Item(name)["location"]; }
    SeqAutomationResult Set(const json& change) { return Run("setModelLocation", { { "changes", json::array({ change }) } }); }
    SeqAutomationResult SetLoc(const std::string& name, json fields) {
        fields["name"] = name;
        return Set(fields);
    }
    bool SameLayout(const std::string& before) {
        Collab::LayoutFiles a, b;
        a.rgbEffects = before;
        b.rgbEffects = host.LayoutText();
        a.networks = b.networks = "<xrgb/>";
        return Collab::LayoutDelta::Diff(a, b).is_null();
    }
};

double Num(const json& v) { return v.get<double>(); }
bool Near(double a, double b, double eps = 1e-3) { return std::fabs(a - b) <= eps; }
bool NearV(const json& v, double x, double y, double z, double eps = 1e-3) {
    return Near(Num(v["x"]), x, eps) && Near(Num(v["y"]), y, eps) && Near(Num(v["z"]), z, eps);
}

} // namespace

TEST_CASE("getLayout reports every model, group and view object with its location", "[automation][layout][location]") {
    LocFixture f;
    auto r = f.Run("getLayout");
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body.contains("previewWidth"));
    CHECK(r.body.contains("previewHeight"));
    CHECK(r.body["layoutGroups"].is_array());

    json wall = f.Item("Wall");
    CHECK(wall["kind"] == "model");
    CHECK(wall["locked"] == false);
    CHECK(wall["location"]["locationType"] == "boxed");
    CHECK(NearV(wall["location"]["center"], 100, 50, 10));
    CHECK(NearV(wall["location"]["rotation"], 0, 30, 15));
    CHECK(NearV(wall["location"]["scale"], 2, 3, 1));
    CHECK(wall["location"].contains("size"));
    CHECK(wall["location"].contains("bounds"));

    CHECK(f.Item("Frozen")["locked"] == true);

    json line = f.Loc("Line");
    CHECK(line["locationType"] == "twoPoint");
    CHECK(NearV(line["start"], 0, 10, 5));
    CHECK(NearV(line["end"], 40, 20, 5));
    CHECK(NearV(line["center"], 20, 15, 5));
    CHECK(Near(Num(line["length"]), std::sqrt(40 * 40 + 10 * 10)));

    json arch = f.Loc("Arch");
    CHECK(arch["locationType"] == "threePoint");
    CHECK(NearV(arch["start"], 10, 0, 0));
    CHECK(NearV(arch["end"], 70, 0, 0));
    CHECK(Near(Num(arch["height"]), 1.5));
    CHECK(Near(Num(arch["rotation"]["x"]), 0));

    json poly = f.Loc("Poly");
    CHECK(poly["locationType"] == "polyPoint");
    REQUIRE(poly["points"].size() == 3);
    CHECK(NearV(poly["points"][0], 1, 2, 3));
    CHECK(NearV(poly["points"][1], 11, 12, 3));
    CHECK(NearV(poly["points"][2], 21, 2, 3));
    CHECK(NearV(poly["center"], 11, 7, 3));

    json all = f.Item("All");
    CHECK(all["kind"] == "group");
    CHECK(all["members"].size() == 2);
    CHECK_FALSE(all.contains("location"));

    json floor = f.Item("Floor");
    CHECK(floor["kind"] == "object");
    CHECK(floor["location"].contains("center"));

    CHECK(f.Run("getLayout", { { "names", json::array({ "Nope" }) } }).code == 404);
    auto only = f.Run("getLayout", { { "names", json::array({ "Wall", "Arch" }) }, { "bounds", false } });
    REQUIRE(only.code == 200);
    CHECK(only.body["items"].size() == 2);
    CHECK_FALSE(only.body["items"][0]["location"].contains("bounds"));
}

TEST_CASE("Reading a location and setting the same values changes nothing", "[automation][layout][location]") {
    LocFixture f;
    for (const char* name : { "Wall", "Line", "Arch", "Poly", "Floor" }) {
        INFO(name);
        json change = f.Loc(name);
        change["name"] = name;
        const std::string before = f.host.LayoutText();
        auto r = f.Set(change);
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        CHECK(r.body["changed"].empty());
        CHECK_FALSE(r.body.contains("undo"));
        CHECK(f.host.layoutApplies == 0);
        CHECK(f.host.layoutUndo.empty());
        CHECK(f.SameLayout(before));
    }
}

TEST_CASE("Moving the center moves the bounds by the same amount", "[automation][layout][location]") {
    LocFixture f;
    for (const char* name : { "Wall", "Line", "Arch", "Poly" }) {
        INFO(name);
        json before = f.Loc(name);
        REQUIRE(before.contains("bounds"));
        const double cx = Num(before["center"]["x"]), cy = Num(before["center"]["y"]), cz = Num(before["center"]["z"]);
        auto r = f.SetLoc(name, { { "center", { { "x", cx + 25 }, { "y", cy - 5 }, { "z", cz + 7 } } } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        CHECK(r.body["changed"].size() == 1);
        CHECK(r.body["undo"] == "Move layout items");
        json after = f.Loc(name);
        CHECK(NearV(after["center"], cx + 25, cy - 5, cz + 7));
        CHECK(Near(Num(after["bounds"]["minX"]), Num(before["bounds"]["minX"]) + 25));
        CHECK(Near(Num(after["bounds"]["maxX"]), Num(before["bounds"]["maxX"]) + 25));
        CHECK(Near(Num(after["bounds"]["minY"]), Num(before["bounds"]["minY"]) - 5));
        CHECK(Near(Num(after["bounds"]["maxY"]), Num(before["bounds"]["maxY"]) - 5));
        CHECK(Near(Num(after["bounds"]["minZ"]), Num(before["bounds"]["minZ"]) + 7));
        CHECK(Near(Num(after["bounds"]["maxZ"]), Num(before["bounds"]["maxZ"]) + 7));
    }
    CHECK(f.host.layoutUndo.size() == 4);
}

TEST_CASE("Moving a view object reads back", "[automation][layout][location]") {
    LocFixture f;
    auto r = f.SetLoc("Floor", { { "center", { { "y", -3.5 } } }, { "scale", { { "x", 4 }, { "z", 5 } } } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    json loc = f.Loc("Floor");
    CHECK(NearV(loc["center"], 0, -3.5, 0));
    CHECK(NearV(loc["scale"], 4, 1, 5));
}

TEST_CASE("End points of two- and three-point models read back", "[automation][layout][location]") {
    LocFixture f;
    auto r = f.SetLoc("Line", { { "start", { { "x", 5 }, { "y", 0 }, { "z", 0 } } }, { "end", { { "x", 5 }, { "y", 30 }, { "z", 12 } } } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    json line = f.Loc("Line");
    CHECK(NearV(line["start"], 5, 0, 0));
    CHECK(NearV(line["end"], 5, 30, 12));
    CHECK(NearV(line["center"], 5, 15, 6));

    r = f.SetLoc("Arch", { { "start", { { "x", -20 }, { "y", 1 }, { "z", 4 } } }, { "end", { { "x", 40 }, { "y", 1 }, { "z", 4 } } }, { "height", 2.25 }, { "rotation", { { "x", 20 } } } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    json arch = f.Loc("Arch");
    CHECK(NearV(arch["start"], -20, 1, 4));
    CHECK(NearV(arch["end"], 40, 1, 4));
    CHECK(NearV(arch["center"], 10, 1, 4));
    CHECK(Near(Num(arch["height"]), 2.25));
    CHECK(Near(Num(arch["rotation"]["x"]), 20));

    // One end only: the other stays.
    r = f.SetLoc("Arch", { { "end", { { "x", 100 } } } });
    REQUIRE(r.code == 200);
    arch = f.Loc("Arch");
    CHECK(NearV(arch["start"], -20, 1, 4));
    CHECK(NearV(arch["end"], 100, 1, 4));
}

TEST_CASE("Rotation reads back and is wrapped into -180..180", "[automation][layout][location]") {
    LocFixture f;
    auto r = f.SetLoc("Wall", { { "rotation", { { "x", 45 }, { "y", -90 }, { "z", 270 } } } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(NearV(f.Loc("Wall")["rotation"], 45, -90, -90));
    // The same angle written another way is no change.
    f.host.layoutUndo.clear();
    const int applies = f.host.layoutApplies;
    r = f.SetLoc("Wall", { { "rotation", { { "z", -90 + 360 } } } });
    REQUIRE(r.code == 200);
    CHECK(f.host.layoutApplies == applies);
}

TEST_CASE("A partial change keeps every other field", "[automation][layout][location]") {
    LocFixture f;
    json before = f.Loc("Wall");
    auto r = f.SetLoc("Wall", { { "center", { { "y", 77 } } } });
    REQUIRE(r.code == 200);
    json after = f.Loc("Wall");
    CHECK(NearV(after["center"], 100, 77, 10));
    CHECK(after["rotation"] == before["rotation"]);
    CHECK(after["scale"] == before["scale"]);
    CHECK(after["size"] == before["size"]);
}

TEST_CASE("Size sets the scale from the extent of the lights", "[automation][layout][location]") {
    LocFixture f;
    json before = f.Loc("Wall");
    const double w = Num(before["size"]["width"]);
    const double sx = Num(before["scale"]["x"]);
    auto r = f.SetLoc("Wall", { { "size", { { "width", w * 2 } } } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    json after = f.Loc("Wall");
    CHECK(Near(Num(after["size"]["width"]), w * 2));
    CHECK(Near(Num(after["scale"]["x"]), sx * 2));
    CHECK(Near(Num(after["scale"]["y"]), Num(before["scale"]["y"])));
    CHECK(Near(Num(after["size"]["height"]), Num(before["size"]["height"])));
}

TEST_CASE("Poly line points and scale read back", "[automation][layout][location]") {
    LocFixture f;
    json pts = json::array({ { { "x", 0 }, { "y", 0 }, { "z", 0 } }, { { "x", 30 }, { "y", 0 }, { "z", 0 } }, { { "x", 30 }, { "y", 20 }, { "z", 5 } }, { { "x", 60 }, { "y", 20 }, { "z", 5 } } });
    auto r = f.SetLoc("Poly", { { "points", pts } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    json loc = f.Loc("Poly");
    REQUIRE(loc["points"].size() == 4);
    for (int i = 0; i < 4; ++i) {
        INFO(i);
        CHECK(NearV(loc["points"][i], Num(pts[i]["x"]), Num(pts[i]["y"]), Num(pts[i]["z"])));
    }
    CHECK(NearV(loc["center"], 30, 10, 2.5));

    r = f.SetLoc("Poly", { { "scale", { { "x", 2 }, { "y", 2 }, { "z", 2 } } } });
    REQUIRE(r.code == 200);
    CHECK(NearV(f.Loc("Poly")["scale"], 2, 2, 2));
}

TEST_CASE("setModelLocation is all or nothing", "[automation][layout][location]") {
    LocFixture f;
    const std::string before = f.host.LayoutText();
    auto good = json{ { "name", "Wall" }, { "center", { { "x", 1 } } } };
    for (const json& bad : { json{ { "name", "Nope" }, { "center", { { "x", 1 } } } },
                             json{ { "name", "Line" }, { "rotation", { { "x", 10 } } } },
                             json{ { "name", "Frozen" }, { "center", { { "x", 1 } } } } }) {
        INFO(bad.dump());
        auto r = f.Run("setModelLocation", { { "changes", json::array({ good, bad }) } });
        CHECK(r.code >= 400);
        CHECK(f.host.layoutApplies == 0);
        CHECK(f.host.layoutUndo.empty());
        CHECK(f.SameLayout(before));
        CHECK(NearV(f.Loc("Wall")["center"], 100, 50, 10));
    }
    // The bad change first, too.
    auto r = f.Run("setModelLocation", { { "changes", json::array({ json{ { "name", "Nope" } }, good }) } });
    CHECK(r.code == 404);
    CHECK(f.host.layoutApplies == 0);

    // Both good: one apply, one undo step.
    r = f.Run("setModelLocation", { { "changes", json::array({ good, json{ { "name", "Line" }, { "center", { { "x", 2 } } } } }) }, { "label", "Align" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.host.layoutApplies == 1);
    REQUIRE(f.host.layoutUndo.size() == 1);
    CHECK(f.host.layoutUndo.back().label == "Align");
    CHECK(r.body["changed"].size() == 2);
}

TEST_CASE("setModelLocation refuses locked models, groups and fields that do not apply", "[automation][layout][location]") {
    LocFixture f;
    auto r = f.SetLoc("Frozen", { { "center", { { "x", 1 } } } });
    CHECK(r.code == 409);
    CHECK(r.body["msg"].get<std::string>().find("Locked") != std::string::npos);
    CHECK(f.Loc("Frozen")["center"]["x"] == 20);

    r = f.SetLoc("All", { { "center", { { "x", 1 } } } });
    CHECK(r.code == 400);
    CHECK(r.body["msg"].get<std::string>().find("group") != std::string::npos);

    struct Case {
        const char* model;
        json fields;
        const char* names;
    };
    const std::vector<Case> cases = {
        { "Line", { { "rotation", { { "z", 5 } } } }, "rotation" },
        { "Line", { { "scale", { { "x", 5 } } } }, "scale" },
        { "Line", { { "size", { { "width", 5 } } } }, "size" },
        { "Line", { { "points", json::array() } }, "points" },
        { "Line", { { "height", 1 } }, "height" },
        { "Wall", { { "start", { { "x", 1 } } } }, "start" },
        { "Wall", { { "end", { { "x", 1 } } } }, "end" },
        { "Wall", { { "height", 1 } }, "height" },
        { "Arch", { { "rotation", { { "y", 5 } } } }, "rotation.y" },
        { "Arch", { { "scale", { { "x", 5 } } } }, "scale" },
        { "Poly", { { "rotation", { { "x", 5 } } } }, "rotation" },
        { "Poly", { { "size", { { "width", 5 } } } }, "size" },
        { "Wall", { { "bogus", 1 } }, "bogus" },
        { "Wall", { { "center", { { "w", 1 } } } }, "center.w" },
        { "Wall", { { "scale", { { "x", 0 } } } }, "scale" },
        { "Wall", { { "size", { { "width", -1 } } } }, "size" },
    };
    for (const auto& c : cases) {
        INFO(c.model << " " << c.fields.dump());
        r = f.SetLoc(c.model, c.fields);
        CHECK(r.code == 400);
        CHECK(r.body["msg"].get<std::string>().find(c.names) != std::string::npos);
    }
    CHECK(f.host.layoutApplies == 0);
}

TEST_CASE("setModelLocation refuses non-numbers and non-finite numbers", "[automation][layout][location]") {
    LocFixture f;
    // Labelled rather than dumped: under -ffast-math json can't print a NaN / Inf.
    const std::pair<const char*, json> cases[] = { { "NaN", json(testsupport::NanD()) }, { "Inf", json(testsupport::InfD()) }, { "\"12\"", json("12") }, { "1e12", json(1e12) }, { "null", json(nullptr) } };
    for (const auto& [label, v] : cases) {
        INFO(label);
        auto r = f.SetLoc("Wall", { { "center", { { "x", v } } } });
        CHECK(r.code == 400);
        CHECK(r.body["msg"].get<std::string>().find("center.x") != std::string::npos);
    }
    CHECK(f.host.layoutApplies == 0);
    CHECK(f.Run("setModelLocation", { { "changes", json::array() } }).code == 400);
    CHECK(f.Run("setModelLocation").code == 400);
}

TEST_CASE("setModelLocation refuses two different ways of saying the same thing", "[automation][layout][location]") {
    LocFixture f;
    json wall = f.Loc("Wall");
    auto r = f.SetLoc("Wall", { { "scale", { { "x", 5 } } }, { "size", { { "width", Num(wall["size"]["width"]) * 3 } } } });
    CHECK(r.code == 400);
    r = f.SetLoc("Line", { { "center", { { "x", 100 } } }, { "start", { { "x", 3 } } } });
    CHECK(r.code == 400);
    r = f.SetLoc("Poly", { { "center", { { "x", 100 } } }, { "points", json::array({ { { "x", 0 }, { "y", 0 }, { "z", 0 } }, { { "x", 1 }, { "y", 1 }, { "z", 1 } } }) } });
    CHECK(r.code == 400);
    CHECK(f.host.layoutApplies == 0);
}

TEST_CASE("A location change is one layout undo step that restores the layout exactly", "[automation][layout][location]") {
    LocFixture f;
    const std::string before = f.host.LayoutText();
    json changes = json::array({ { { "name", "Wall" }, { "center", { { "x", 9 }, { "y", 9 }, { "z", 9 } } }, { "rotation", { { "y", 80 } } } },
                                 { { "name", "Arch" }, { "end", { { "x", 90 } } }, { "height", 3 } },
                                 { { "name", "Poly" }, { "center", { { "y", 40 } } } },
                                 { { "name", "Floor" }, { "center", { { "x", 5 } } } } });
    auto r = f.Run("setModelLocation", { { "changes", changes } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(f.host.layoutUndo.size() == 1);
    CHECK_FALSE(f.SameLayout(before));
    CHECK(NearV(f.Loc("Wall")["center"], 9, 9, 9));

    REQUIRE(f.host.UndoLayout());
    CHECK(f.SameLayout(before));
    CHECK(NearV(f.Loc("Wall")["center"], 100, 50, 10));
    CHECK(NearV(f.Loc("Wall")["rotation"], 0, 30, 15));
}

TEST_CASE("setModelLocation needs a session that allows the layout", "[automation][layout][location][consent]") {
    LocFixture f;
    SeqAutomationSessions table;
    f.host.sessions = &table;
    f.host.requireConsent = true;
    json args = { { "changes", json::array({ { { "name", "Wall" }, { "center", { { "x", 1 } } } } }) } };
    CHECK(f.Run("setModelLocation", args).code == 401);
    // Reading needs no approval.
    CHECK(f.Run("getLayout").code == 200);
    CHECK(f.host.layoutApplies == 0);
}

TEST_CASE("A scale or size too small to be written is refused", "[automation][layout][location]") {
    LocFixture f;
    const json before = f.Loc("Floor");
    auto r = f.SetLoc("Floor", { { "scale", { { "x", 4e-7 } } } });
    INFO(r.body.dump());
    CHECK(r.code == 400);
    CHECK(f.Loc("Floor")["scale"] == before["scale"]);
    CHECK(f.SetLoc("Floor", { { "scale", { { "x", 0.01 } } } }).code == 200);
}

TEST_CASE("getLayout can give one kind, or just the names", "[automation][layout][location]") {
    AutoFixture f;
    auto r = f.Run("getLayout", { { "namesOnly", true }, { "kind", "model" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    bool grid = false;
    for (const auto& i : r.body["items"]) {
        CHECK(i.size() == 2);
        CHECK(i["kind"] == "model");
        grid |= i["name"] == "Grid";
    }
    CHECK(grid);
    r = f.Run("getLayout", { { "kind", "group" } });
    REQUIRE(r.code == 200);
    REQUIRE(r.body["items"].size() >= 1);
    CHECK(r.body["items"][0].contains("members"));
    CHECK(f.Run("getLayout", { { "kind", "group" }, { "names", "Grid" } }).code == 404);
    CHECK(f.Run("getLayout", { { "kind", "tree" } }).code == 400);
}
