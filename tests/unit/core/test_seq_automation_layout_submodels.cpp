#include "test_seq_automation_common.h"

#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/ModelManager.h"
#include "models/SubModel.h"
#include "render/Element.h"

#include <catch2/generators/catch_generators.hpp>
#include <pugixml.hpp>
#include <algorithm>
#include <sstream>
#include <vector>

// Layout commands for submodels, faces and states: each is one layout undo
// step through the shared layout edit path; node lists are checked against
// the model, a renamed submodel's sequence row follows it, and renamed faces
// and states carry the effects that use them.

using namespace seqauto_test;

namespace {

struct SubFixture : AutoFixture {
    SeqAutomationSessions table;
    Model* Grid() { return ctx.AllModels.GetModel("Grid"); }
    Model* Sub(const std::string& n) { return Grid() ? Grid()->GetSubModel(n) : nullptr; }
    bool SameLayout(const std::string& before) {
        Collab::LayoutFiles a, b;
        a.rgbEffects = before;
        b.rgbEffects = host.LayoutText();
        a.networks = b.networks = "<xrgb/>";
        return Collab::LayoutDelta::Diff(a, b).is_null();
    }
    void UndoTo(size_t n) {
        while (host.layoutUndo.size() > n) REQUIRE(host.UndoLayout());
    }
    SubModelElement* SubRow(const std::string& name) {
        auto* me = dynamic_cast<ModelElement*>(se.GetElement("Grid"));
        REQUIRE(me != nullptr);
        for (int i = 0; i < me->GetSubModelCount(); ++i) {
            if (me->GetSubModel(i)->GetName() == name) return me->GetSubModel(i);
        }
        return nullptr;
    }
    Effect* SeedSub(const std::string& sub, int start, int end) {
        SeqMutationGuard::Scope setup;
        auto* me = dynamic_cast<ModelElement*>(se.GetElement("Grid"));
        REQUIRE(me != nullptr);
        SubModelElement* s = me->GetSubModel(sub, true);
        if (s->GetEffectLayerCount() == 0) s->AddEffectLayer();
        Effect* e = s->GetEffectLayer(0)->AddEffect(0, "On", "", "", start, end, 0, false);
        REQUIRE(e != nullptr);
        return e;
    }
    std::string RowLimitedSession(const json& rows) {
        host.sessions = &table;
        host.requireConsent = true;
        auto asked = Run("requestEditSession", { { "client", "Claude" }, { "purpose", "test" }, { "rows", rows }, { "layout", true } });
        REQUIRE(asked.code == 200);
        const std::string id = asked.body["request"];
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
    std::string Session() {
        auto r = Run("requestEditSession", { { "client", "Claude" }, { "purpose", "faces" }, { "layout", true } });
        REQUIRE(r.code == 200);
        const std::string id = r.body["request"];
        REQUIRE(table.Approve(id, host.now));
        return Run("getEditSession", { { "request", id } }).body["session"];
    }
    std::string GroupMembers(const std::string& g) {
        auto r = Run("getLayoutRecord", { { "name", g } });
        REQUIRE(r.code == 200);
        return r.body["attributes"]["models"];
    }
};

} // namespace

// ---- submodels -----------------------------------------------------------------

TEST_CASE("getSubModels lists submodels in the shape setSubModel takes, and they round-trip", "[automation][layout][submodels]") {
    SubFixture f;
    auto r = f.Run("getSubModels", { { "model", "Grid" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["nodeCount"] == 12);
    REQUIRE(r.body["subModels"].size() == 1);
    const json top = r.body["subModels"][0];
    CHECK(top["name"] == "Top");
    CHECK(top["type"] == "ranges");
    CHECK(top["layout"] == "horizontal");
    CHECK(top["bufferStyle"] == "Default");
    CHECK(top["strands"] == json::array({ "1-2" }));

    // Setting what get returned changes nothing.
    json args = top;
    args["model"] = "Grid";
    auto s = f.Run("setSubModel", args);
    INFO(s.body.dump());
    REQUIRE(s.code == 200);
    CHECK(s.body["created"] == false);
    CHECK(s.body["changed"].empty());
    CHECK(f.host.layoutUndo.empty());

    CHECK(f.Run("getSubModels", { { "model", "All" } }).code == 400);
    CHECK(f.Run("getSubModels", { { "model", "Nope" } }).code == 404);
}

TEST_CASE("setSubModel creates and replaces submodels as one undoable layout step", "[automation][layout][submodels]") {
    SubFixture f;
    const std::string before = f.host.LayoutText();
    auto r = f.Run("setSubModel", { { "model", "Grid" }, { "name", "Left" }, { "strands", json::array({ "1-4", "", "12-9" }) }, { "layout", "vertical" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["created"] == true);
    CHECK(f.host.layoutUndo.size() == 1);
    REQUIRE(f.Sub("Left") != nullptr);
    CHECK(f.Sub("Left")->GetNodeCount() == 8);
    // The new submodel's row is in the sequence too.
    f.se.PopulateRowInformation();
    CHECK(SeqAuto::FindRow(f.host, "Grid/Left") != nullptr);

    auto g = f.Run("getSubModels", { { "model", "Grid" } });
    REQUIRE(g.code == 200);
    REQUIRE(g.body["subModels"].size() == 2);
    CHECK(g.body["subModels"][1]["strands"] == json::array({ "1-4", "", "12-9" }));
    CHECK(g.body["subModels"][1]["layout"] == "vertical");

    // Replace it with a sub-buffer submodel; it keeps its layout id.
    pugi::xml_document d1;
    REQUIRE(d1.load_string(f.host.LayoutText().c_str()));
    const std::string id = d1.document_element().child("models").find_child_by_attribute("model", "name", "Grid").find_child_by_attribute("subModel", "name", "Left").attribute("xlId").as_string();
    r = f.Run("setSubModel", { { "model", "Grid" }, { "name", "Left" }, { "type", "subbuffer" }, { "subBuffer", "0x0x50x100" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["created"] == false);
    pugi::xml_document d2;
    REQUIRE(d2.load_string(f.host.LayoutText().c_str()));
    pugi::xml_node left = d2.document_element().child("models").find_child_by_attribute("model", "name", "Grid").find_child_by_attribute("subModel", "name", "Left");
    CHECK(std::string(left.attribute("type").as_string()) == "subbuffer");
    CHECK(std::string(left.attribute("subBuffer").as_string()) == "0x0x50x100");
    CHECK_FALSE(left.attribute("line0"));
    CHECK_FALSE(id.empty());
    CHECK(std::string(left.attribute("xlId").as_string()) == id);

    f.UndoTo(0);
    CHECK(f.Sub("Left") == nullptr);
    CHECK(f.SameLayout(before));
}

TEST_CASE("setSubModel refuses nodes outside the model, bad shapes and bad names, changing nothing", "[automation][layout][submodels]") {
    SubFixture f;
    const std::string before = f.host.LayoutText();
    auto set = [&](json strands) { return f.Run("setSubModel", { { "model", "Grid" }, { "name", "X" }, { "strands", strands } }); };
    CHECK(set(json::array({ "1-13" })).code == 400);
    CHECK(set(json::array({ "13" })).code == 400);
    CHECK(set(json::array({ "0-3" })).code == 400);
    CHECK(set(json::array({ "1-a" })).code == 400);
    CHECK(set(json::array({ "-3" })).code == 400);
    CHECK(set(json::array({ "", "" })).code == 400);
    CHECK(set(json::array()).code == 400);
    CHECK(set(json::array({ 5 })).code == 400);
    CHECK(f.Run("setSubModel", { { "model", "Line" }, { "name", "X" }, { "strands", json::array({ "5" }) } }).code == 400);
    CHECK(f.Run("setSubModel", { { "model", "Grid" }, { "name", "X" }, { "type", "subbuffer" }, { "subBuffer", "0x0x150x100" } }).code == 400);
    CHECK(f.Run("setSubModel", { { "model", "Grid" }, { "name", "X" }, { "type", "subbuffer" }, { "subBuffer", "0x0x50" } }).code == 400);
    CHECK(f.Run("setSubModel", { { "model", "Grid" }, { "name", "X" }, { "type", "bogus" }, { "strands", json::array({ "1" }) } }).code == 400);
    CHECK(f.Run("setSubModel", { { "model", "Grid" }, { "name", "X" }, { "bufferStyle", "Wavy" }, { "strands", json::array({ "1" }) } }).code == 400);
    CHECK(f.Run("setSubModel", { { "model", "All" }, { "name", "X" }, { "strands", json::array({ "1" }) } }).code == 400);
    // Names the format can't hold, or that would break "Model/Sub" references.
    for (const char* bad : { "", "a/b", "a,b", "a\"b", "<x>", "a&b", "x'y", " lead", "a\nb", "a:b" }) {
        INFO(bad);
        CHECK(f.Run("setSubModel", { { "model", "Grid" }, { "name", bad }, { "strands", json::array({ "1" }) } }).code == 400);
    }
    CHECK(f.SameLayout(before));
    CHECK(f.host.layoutApplies == 0);
    CHECK(f.host.layoutUndo.empty());
    // An '@' is fine in a submodel name (the editors allow it), and the edge nodes are in range.
    CHECK(f.Run("setSubModel", { { "model", "Grid" }, { "name", "@Edge" }, { "strands", json::array({ "1,12" }) } }).code == 200);
}

TEST_CASE("renameSubModel renames its sequence row with the effects, and group references", "[automation][layout][submodels]") {
    SubFixture f;
    f.SeedSub("Top", 0, 1000);
    REQUIRE(f.Run("setGroup", { { "name", "Parts" }, { "create", true }, { "members", json::array({ "Grid/Top", "Line" }) } }).code == 200);
    const size_t steps = f.host.layoutUndo.size();
    const std::string before = f.host.LayoutText();

    auto r = f.Run("renameSubModel", { { "model", "Grid" }, { "from", "Top" }, { "to", "Upper" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.host.layoutUndo.size() == steps + 1);
    CHECK(f.Sub("Upper") != nullptr);
    CHECK(f.Sub("Top") == nullptr);
    CHECK(f.GroupMembers("Parts") == "Grid/Upper,Line");
    // The row follows with its effect; no row is left under the old name.
    REQUIRE(f.SubRow("Upper") != nullptr);
    CHECK(f.SubRow("Upper")->GetEffectLayer(0)->GetEffectCount() == 1);
    CHECK(f.SubRow("Top") == nullptr);
    CHECK(SeqAuto::FindRow(f.host, "Grid/Upper") == f.SubRow("Upper"));
    // Not a sequence undo step: the layout undo takes it back.
    CHECK_FALSE(f.Undo().CanUndo());

    f.UndoTo(steps);
    CHECK(f.SameLayout(before));
    REQUIRE(f.SubRow("Top") != nullptr);
    CHECK(f.SubRow("Top")->GetEffectLayer(0)->GetEffectCount() == 1);
    CHECK(f.SubRow("Upper") == nullptr);
}

TEST_CASE("renameSubModel refuses clashes, unknown submodels and bad names", "[automation][layout][submodels]") {
    SubFixture f;
    REQUIRE(f.Run("setSubModel", { { "model", "Grid" }, { "name", "Bottom" }, { "strands", json::array({ "11-12" }) } }).code == 200);
    const size_t steps = f.host.layoutUndo.size();
    CHECK(f.Run("renameSubModel", { { "model", "Grid" }, { "from", "Top" }, { "to", "Bottom" } }).code == 409);
    CHECK(f.Run("renameSubModel", { { "model", "Grid" }, { "from", "Nope" }, { "to", "X" } }).code == 404);
    CHECK(f.Run("renameSubModel", { { "model", "Grid" }, { "from", "Top" }, { "to", "a/b" } }).code == 400);
    CHECK(f.Run("renameSubModel", { { "model", "Grid" }, { "from", "Top" }, { "to", "Top" } }).code == 400);
    CHECK(f.Run("renameSubModel", { { "model", "Nope" }, { "from", "Top" }, { "to", "X" } }).code == 404);
    CHECK(f.host.layoutUndo.size() == steps);
}

TEST_CASE("deleteSubModel is refused with effects unless told, then removes them as a sequence step", "[automation][layout][submodels]") {
    SubFixture f;
    f.SeedSub("Top", 0, 1000);
    REQUIRE(f.Run("setGroup", { { "name", "Parts" }, { "create", true }, { "members", json::array({ "Grid/Top", "Line" }) } }).code == 200);
    const size_t steps = f.host.layoutUndo.size();
    const std::string before = f.host.LayoutText();
    const int applies = f.host.layoutApplies;

    auto r = f.Run("deleteSubModel", { { "model", "Grid" }, { "name", "Top" } });
    INFO(r.body.dump());
    CHECK(r.code == 409);
    CHECK(r.body["effects"] == 1);
    CHECK(f.Sub("Top") != nullptr);
    CHECK(f.host.layoutApplies == applies);
    CHECK_FALSE(f.Undo().CanUndo());

    r = f.Run("deleteSubModel", { { "model", "Grid" }, { "name", "Top" }, { "deleteEffects", true } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["effectsDeleted"] == 1);
    CHECK(f.Sub("Top") == nullptr);
    CHECK(f.GroupMembers("Parts") == "Line");
    CHECK(f.host.layoutUndo.size() == steps + 1);
    REQUIRE(f.Undo().CanUndo());
    // Both undo steps bring everything back.
    f.UndoTo(steps);
    CHECK(f.SameLayout(before));
    REQUIRE(f.Undo().UndoLastStep());
    REQUIRE(f.SubRow("Top") != nullptr);
    CHECK(f.SubRow("Top")->GetEffectLayer(0)->GetEffectCount() == 1);
}

TEST_CASE("deleteSubModel without effects is one layout step, and 404s on unknown names", "[automation][layout][submodels]") {
    SubFixture f;
    const std::string before = f.host.LayoutText();
    REQUIRE(f.Run("deleteSubModel", { { "model", "Grid" }, { "name", "Top" } }).code == 200);
    CHECK(f.Sub("Top") == nullptr);
    CHECK_FALSE(f.Undo().CanUndo());
    CHECK(f.Run("deleteSubModel", { { "model", "Grid" }, { "name", "Top" } }).code == 404);
    f.UndoTo(0);
    CHECK(f.Sub("Top") != nullptr);
    CHECK(f.SameLayout(before));
}

TEST_CASE("submodel row edits in a row-limited session are refused before anything changes", "[automation][layout][submodels]") {
    SubFixture f;
    f.SeedSub("Top", 0, 1000);
    const std::string token = f.RowLimitedSession(json::array({ "Line" }));
    const std::string before = f.host.LayoutText();
    auto r = f.Run("renameSubModel", { { "session", token }, { "model", "Grid" }, { "from", "Top" }, { "to", "Upper" } });
    INFO(r.body.dump());
    CHECK(r.code == 409);
    r = f.Run("deleteSubModel", { { "session", token }, { "model", "Grid" }, { "name", "Top" }, { "deleteEffects", true } });
    INFO(r.body.dump());
    CHECK(r.code == 409);
    CHECK(f.SameLayout(before));
    CHECK(f.host.layoutApplies == 0);
    CHECK(f.host.layoutUndo.empty());
    CHECK_FALSE(f.Undo().CanUndo());
    CHECK(f.SubRow("Top")->GetEffectLayer(0)->GetEffectCount() == 1);

    // A session that includes the row may.
    const std::string wide = f.RowLimitedSession(json::array({ "Grid/Top" }));
    r = f.Run("renameSubModel", { { "session", wide }, { "model", "Grid" }, { "from", "Top" }, { "to", "Upper" } });
    INFO(r.body.dump());
    CHECK(r.code == 200);
}

TEST_CASE("undoing a submodel delete brings it back and keeps later edits", "[automation][layout][submodels]") {
    SubFixture f;
    REQUIRE(f.Run("deleteSubModel", { { "model", "Grid" }, { "name", "Top" } }).code == 200);
    REQUIRE(f.host.layoutUndo.size() == 1);
    // Later edits that aren't on the undo stack (made by hand): one to
    // another model and one to the same model record.
    REQUIRE(f.Run("setLayoutAttributes", { { "changes", json::array({ { { "name", "Line" }, { "attributes", { { "NodesPerString", 9 } } } },
                                                                      { { "name", "Grid" }, { "attributes", { { "StartChannel", "50" } } } } }) } })
                .code == 200);
    f.host.layoutUndo.pop_back();
    REQUIRE(f.host.layoutUndo.size() == 1);

    REQUIRE(f.host.UndoLayout());
    REQUIRE(f.Sub("Top") != nullptr);
    CHECK(f.Sub("Top")->GetNodeCount() == 2);
    CHECK(f.ctx.AllModels["Line"]->GetNodeCount() == 9);
    pugi::xml_document d;
    REQUIRE(d.load_string(f.host.LayoutText().c_str()));
    CHECK(std::string(d.document_element().child("models").find_child_by_attribute("model", "name", "Grid").attribute("StartChannel").as_string()) == "50");
}

TEST_CASE("an undo that brings back a renamed submodel's old name renames the row back even after other edits", "[automation][layout][submodels]") {
    SubFixture f;
    f.SeedSub("Top", 0, 1000);
    REQUIRE(f.Run("renameSubModel", { { "model", "Grid" }, { "from", "Top" }, { "to", "Upper" } }).code == 200);
    REQUIRE(f.SubRow("Upper") != nullptr);
    REQUIRE(f.Run("setLayoutAttributes", { { "changes", json::array({ { { "name", "Line" }, { "attributes", { { "NodesPerString", 6 } } } } }) } }).code == 200);
    f.host.layoutUndo.pop_back();
    REQUIRE(f.host.UndoLayout());
    REQUIRE(f.SubRow("Top") != nullptr);
    CHECK(f.SubRow("Top")->GetEffectLayer(0)->GetEffectCount() == 1);
    CHECK(f.ctx.AllModels["Line"]->GetNodeCount() == 6);
}

TEST_CASE("a rename onto the name of a row left by a deleted submodel", "[automation][layout][submodels]") {
    SubFixture f;
    f.SeedSub("Top", 0, 1000);
    REQUIRE(f.Run("deleteSubModel", { { "model", "Grid" }, { "name", "Top" }, { "deleteEffects", true } }).code == 200);
    // The emptied row stays, so the sequence undo step has a row to restore into.
    REQUIRE(f.SubRow("Top") != nullptr);
    CHECK_FALSE(f.SubRow("Top")->HasEffects());
    REQUIRE(f.Run("setSubModel", { { "model", "Grid" }, { "name", "Other" }, { "strands", json::array({ "3-4" }) } }).code == 200);
    f.SeedSub("Other", 0, 500);
    // An empty leftover row gives way.
    auto r = f.Run("renameSubModel", { { "model", "Grid" }, { "from", "Other" }, { "to", "Top" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    auto* me = dynamic_cast<ModelElement*>(f.se.GetElement("Grid"));
    int named = 0;
    for (int i = 0; i < me->GetSubModelCount(); ++i) named += me->GetSubModel(i)->GetName() == "Top";
    CHECK(named == 1);
    REQUIRE(f.SubRow("Top") != nullptr);
    CHECK(f.SubRow("Top")->GetEffectLayer(0)->GetEffectCount() == 1);
    CHECK(f.SubRow("Other") == nullptr);
    // One with effects doesn't: the rename is refused up front.
    f.SeedSub("Ghost", 0, 500);
    const size_t steps = f.host.layoutUndo.size();
    CHECK(f.Run("renameSubModel", { { "model", "Grid" }, { "from", "Top" }, { "to", "Ghost" } }).code == 409);
    CHECK(f.host.layoutUndo.size() == steps);
}

// ---- faces ------------------------------------------------------------------------

TEST_CASE("setFace creates NodeRange faces that round-trip through getFaces", "[automation][layout][faces]") {
    SubFixture f;
    const std::string before = f.host.LayoutText();
    json face = { { "model", "Grid" },
                  { "name", "Singer" },
                  { "type", "NodeRange" },
                  { "nodes", { { "FaceOutline", "1-4" }, { "Mouth-AI", "5-6" }, { "Mouth-rest", "7" }, { "Eyes-Open", "9,12" } } },
                  { "colors", { { "Mouth-AI", "#FF0000" } } } };
    auto r = f.Run("setFace", face);
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["created"] == true);
    REQUIRE(f.Grid()->GetFaceInfo().count("Singer"));
    CHECK(f.Grid()->GetFaceInfo().at("Singer").at("Mouth-AI") == "5-6");
    CHECK(f.Grid()->GetFaceInfo().at("Singer").at("CustomColors") == "1");
    CHECK(f.Grid()->GetFaceInfoNodes().at("Singer").at("Eyes-Open") == std::list<int>{ 8, 11 });

    auto g = f.Run("getFaces", { { "model", "Grid" } });
    INFO(g.body.dump());
    REQUIRE(g.code == 200);
    REQUIRE(g.body["faces"].size() == 1);
    json got = g.body["faces"][0];
    CHECK(got["type"] == "NodeRange");
    CHECK(got["nodes"] == face["nodes"]);
    CHECK(got["colors"] == face["colors"]);
    CHECK(got["customColors"] == true);
    CHECK_FALSE(got.contains("extra"));
    // Setting it back unchanged is no change.
    got["model"] = "Grid";
    auto same = f.Run("setFace", got);
    REQUIRE(same.code == 200);
    CHECK(same.body["changed"].empty());

    // Replace drops what isn't given.
    REQUIRE(f.Run("setFace", { { "model", "Grid" }, { "name", "Singer" }, { "type", "NodeRange" }, { "nodes", { { "Mouth-O", "2" } } } }).code == 200);
    CHECK(f.Grid()->GetFaceInfo().at("Singer").count("Mouth-AI") == 0);
    CHECK(f.Grid()->GetFaceInfo().at("Singer").at("Mouth-O") == "2");
    f.UndoTo(0);
    CHECK(f.Grid()->GetFaceInfo().count("Singer") == 0);
    CHECK(f.SameLayout(before));
}

TEST_CASE("setFace validates parts, node ranges, node names and colors", "[automation][layout][faces]") {
    SubFixture f;
    auto set = [&](const std::string& type, json nodes, json extra = json::object()) {
        json a = { { "model", "Grid" }, { "name", "F" }, { "type", type }, { "nodes", nodes } };
        a.update(extra);
        return f.Run("setFace", a);
    };
    CHECK(set("NodeRange", { { "Mouth-AI", "1-13" } }).code == 400);
    CHECK(set("NodeRange", { { "Mouth-AI", "0" } }).code == 400);
    CHECK(set("NodeRange", { { "Mouth-AI", "1,,2" } }).code == 400);
    CHECK(set("NodeRange", { { "Mouth-XX", "1" } }).code == 400);
    CHECK(set("NodeRange", { { "Mouth-AI", 3 } }).code == 400);
    CHECK(set("SingleNode", { { "Mouth-AI2", "Node 1" } }).code == 400); // NodeRange-only part
    CHECK(set("SingleNode", { { "Mouth-AI", "Node 13" } }).code == 400);
    CHECK(set("SingleNode", { { "Mouth-AI", "1-3" } }).code == 400);
    CHECK(set("NodeRange", { { "Mouth-AI", "1" } }, { { "colors", { { "Mouth-AI", "red" } } } }).code == 400);
    CHECK(set("NodeRange", { { "Mouth-AI", "1" } }, { { "extra", { { "Mouth-Sneaky", "/etc/passwd" } } } }).code == 400);
    CHECK(set("NodeRange", { { "Mouth-AI", "1" } }, { { "images", { { "Mouth-AI-EyesOpen", "a.png" } } } }).code == 400);
    CHECK(set("Bogus", { { "Mouth-AI", "1" } }).code == 400);
    for (const char* bad : { "", "a/b", "a\"b", "<x>", "a,b" }) {
        INFO(bad);
        CHECK(f.Run("setFace", { { "model", "Grid" }, { "name", bad }, { "type", "NodeRange" }, { "nodes", { { "Mouth-AI", "1" } } } }).code == 400);
    }
    CHECK(f.host.layoutApplies == 0);
    // SingleNode faces take node names.
    auto r = set("SingleNode", { { "Mouth-AI", "Node 1,Node 12" }, { "Eyes-Open", "Node 3" } });
    INFO(r.body.dump());
    CHECK(r.code == 200);
}

TEST_CASE("Matrix face pictures follow the layout file rules for remote callers", "[automation][layout][faces]") {
    SubFixture f;
    f.show.dir.Write("ai.png", "png");
    f.MakeRemote();
    const std::string token = f.Session();
    auto set = [&](const std::string& path) {
        return f.Run("setFace", { { "session", token }, { "model", "Grid" }, { "name", "Pic" }, { "type", "Matrix" }, { "images", { { "Mouth-AI-EyesOpen", path } } }, { "imagePlacement", "Scaled" } });
    };
    CHECK(set("/etc/passwd").code == 403);
    CHECK(set("../outside.png").code == 403);
    CHECK(set("C:\\Users\\x\\a.png").code == 403);
    CHECK(set("faces/missing.png").code == 403);
    CHECK(f.host.layoutApplies == 0);
    auto r = set("ai.png");
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    auto g = f.Run("getFaces", { { "model", "Grid" } });
    REQUIRE(g.code == 200);
    CHECK(g.body["faces"][0]["type"] == "Matrix");
    CHECK(g.body["faces"][0]["imagePlacement"] == "Scaled");
    CHECK(g.body["faces"][0]["images"].contains("Mouth-AI-EyesOpen"));
    CHECK(f.Run("setFace", { { "session", token }, { "model", "Grid" }, { "name", "Pic" }, { "type", "Matrix" }, { "images", { { "Mouth-ZZ-EyesOpen", "ai.png" } } } }).code == 400);
    CHECK(f.Run("setFace", { { "session", token }, { "model", "Grid" }, { "name", "Pic" }, { "type", "Matrix" }, { "imagePlacement", "Tiled" } }).code == 400);
}

TEST_CASE("setFace without imagePlacement keeps a Matrix face scaled, as the Faces effect draws it", "[automation][layout][faces]") {
    SubFixture f;
    f.show.dir.Write("ai.png", "png");
    const json images = { { "Mouth-AI-EyesOpen", "ai.png" } };
    auto r = f.Run("setFace", { { "model", "Grid" }, { "name", "Pic" }, { "type", "Matrix" }, { "images", images } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.Run("getFaces", { { "model", "Grid" } }).body["faces"][0]["imagePlacement"] == "Scaled");

    REQUIRE(f.Run("setFace", { { "model", "Grid" }, { "name", "Pic" }, { "type", "Matrix" }, { "images", images }, { "imagePlacement", "Centered" } }).code == 200);
    CHECK(f.Run("getFaces", { { "model", "Grid" } }).body["faces"][0]["imagePlacement"] == "Centered");
}

TEST_CASE("renameFace points the Faces effects at the new name as one sequence step", "[automation][layout][faces]") {
    SubFixture f;
    REQUIRE(f.Run("setFace", { { "model", "Grid" }, { "name", "Singer" }, { "type", "NodeRange" }, { "nodes", { { "Mouth-AI", "1" } } } }).code == 200);
    Effect* used = f.Seed("Grid", 0, "Faces", 0, 1000, "E_CHOICE_Faces_FaceDefinition=Singer");
    Effect* other = f.Seed("Grid", 0, "Faces", 1000, 2000, "E_CHOICE_Faces_FaceDefinition=Default");
    const size_t steps = f.host.layoutUndo.size();

    auto r = f.Run("renameFace", { { "model", "Grid" }, { "from", "Singer" }, { "to", "Lead" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["effectsChanged"] == 1);
    CHECK(f.Grid()->GetFaceInfo().count("Lead") == 1);
    CHECK(f.Grid()->GetFaceInfo().count("Singer") == 0);
    CHECK(used->GetSettings().Get("E_CHOICE_Faces_FaceDefinition", "") == "Lead");
    CHECK(other->GetSettings().Get("E_CHOICE_Faces_FaceDefinition", "") == "Default");
    CHECK(f.host.layoutUndo.size() == steps + 1);
    REQUIRE(f.Undo().CanUndo());
    REQUIRE(f.Undo().UndoLastStep());
    CHECK(used->GetSettings().Get("E_CHOICE_Faces_FaceDefinition", "") == "Singer");
    f.UndoTo(steps);
    CHECK(f.Grid()->GetFaceInfo().count("Singer") == 1);

    CHECK(f.Run("renameFace", { { "model", "Grid" }, { "from", "Nope" }, { "to", "X" } }).code == 404);
    REQUIRE(f.Run("setFace", { { "model", "Grid" }, { "name", "Other" }, { "type", "NodeRange" }, { "nodes", { { "Mouth-AI", "2" } } } }).code == 200);
    CHECK(f.Run("renameFace", { { "model", "Grid" }, { "from", "Singer" }, { "to", "Other" } }).code == 409);
}

TEST_CASE("renameFace in a row-limited session is refused when it would change effects outside it", "[automation][layout][faces]") {
    SubFixture f;
    REQUIRE(f.Run("setFace", { { "model", "Grid" }, { "name", "Singer" }, { "type", "NodeRange" }, { "nodes", { { "Mouth-AI", "1" } } } }).code == 200);
    Effect* used = f.Seed("Grid", 0, "Faces", 0, 1000, "E_CHOICE_Faces_FaceDefinition=Singer");
    const size_t steps = f.host.layoutUndo.size();
    const std::string token = f.RowLimitedSession(json::array({ "Line" }));
    auto r = f.Run("renameFace", { { "session", token }, { "model", "Grid" }, { "from", "Singer" }, { "to", "Lead" } });
    INFO(r.body.dump());
    CHECK(r.code == 409);
    CHECK(f.host.layoutUndo.size() == steps);
    CHECK(used->GetSettings().Get("E_CHOICE_Faces_FaceDefinition", "") == "Singer");
    CHECK(f.Grid()->GetFaceInfo().count("Singer") == 1);
}

TEST_CASE("deleteFace is refused while effects use it unless forced", "[automation][layout][faces]") {
    SubFixture f;
    REQUIRE(f.Run("setFace", { { "model", "Grid" }, { "name", "Singer" }, { "type", "NodeRange" }, { "nodes", { { "Mouth-AI", "1" } } } }).code == 200);
    f.Seed("Grid", 0, "Faces", 0, 1000, "E_CHOICE_Faces_FaceDefinition=Singer");
    auto r = f.Run("deleteFace", { { "model", "Grid" }, { "name", "Singer" } });
    CHECK(r.code == 409);
    CHECK(r.body["effects"] == 1);
    CHECK(f.Grid()->GetFaceInfo().count("Singer") == 1);
    r = f.Run("deleteFace", { { "model", "Grid" }, { "name", "Singer" }, { "force", true } });
    REQUIRE(r.code == 200);
    CHECK(f.Grid()->GetFaceInfo().count("Singer") == 0);
    CHECK(f.Run("deleteFace", { { "model", "Grid" }, { "name", "Singer" }, { "force", true } }).code == 404);
    REQUIRE(f.host.UndoLayout());
    CHECK(f.Grid()->GetFaceInfo().count("Singer") == 1);
}

// ---- states -------------------------------------------------------------------------

TEST_CASE("setState creates states that round-trip through getStates", "[automation][layout][states]") {
    SubFixture f;
    const std::string before = f.host.LayoutText();
    json state = { { "model", "Grid" },
                   { "name", "Lights" },
                   { "type", "NodeRange" },
                   { "states", json::array({ { { "name", "On" }, { "nodes", "1-6" }, { "color", "#00FF00" } }, { { "name", "half \"<&>\"" }, { "nodes", "7-12" } } }) } };
    auto r = f.Run("setState", state);
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(f.Grid()->GetStateInfo().count("Lights"));
    const auto& info = f.Grid()->GetStateInfo().at("Lights");
    CHECK(info.at("s001") == "1-6");
    CHECK(info.at("s001-Name") == "on");
    CHECK(info.at("s001-Color") == "#00FF00");
    CHECK(info.at("s002-Name") == "half \"<&>\"");
    CHECK(info.at("CustomColors") == "1");

    auto g = f.Run("getStates", { { "model", "Grid" } });
    INFO(g.body.dump());
    REQUIRE(g.code == 200);
    REQUIRE(g.body["states"].size() == 1);
    json got = g.body["states"][0];
    CHECK(got["type"] == "NodeRange");
    REQUIRE(got["states"].size() == 2);
    CHECK(got["states"][0] == json({ { "index", 1 }, { "name", "on" }, { "nodes", "1-6" }, { "color", "#00FF00" } }));
    CHECK(got["states"][1]["name"] == "half \"<&>\"");
    got["model"] = "Grid";
    auto same = f.Run("setState", got);
    REQUIRE(same.code == 200);
    CHECK(same.body["changed"].empty());

    f.UndoTo(0);
    CHECK(f.Grid()->GetStateInfo().count("Lights") == 0);
    CHECK(f.SameLayout(before));
}

TEST_CASE("setState validates nodes, colors, indexes and names", "[automation][layout][states]") {
    SubFixture f;
    auto set = [&](const std::string& type, json states) { return f.Run("setState", { { "model", "Grid" }, { "name", "S" }, { "type", type }, { "states", states } }); };
    CHECK(set("NodeRange", json::array({ { { "name", "a" }, { "nodes", "1-13" } } })).code == 400);
    CHECK(set("NodeRange", json::array({ { { "name", "a" }, { "nodes", "x" } } })).code == 400);
    CHECK(set("NodeRange", json::array({ { { "name", "a" }, { "nodes", "1" }, { "color", "green" } } })).code == 400);
    CHECK(set("NodeRange", json::array({ { { "name", "a" }, { "nodes", "1" }, { "index", 2 } }, { { "name", "b" }, { "nodes", "2" }, { "index", 2 } } })).code == 400);
    CHECK(set("NodeRange", json::array({ { { "name", "a" }, { "nodes", "1" }, { "index", 1000 } } })).code == 400);
    CHECK(set("NodeRange", json::array({ json::object() })).code == 400);
    CHECK(set("NodeRange", json::array()).code == 400);
    CHECK(set("SingleNode", json::array({ { { "name", "a" }, { "nodes", "Node 13" } } })).code == 400);
    CHECK(set("Matrix", json::array({ { { "name", "a" }, { "nodes", "1" } } })).code == 400);
    CHECK(f.Run("setState", { { "model", "Grid" }, { "name", "S" }, { "type", "NodeRange" }, { "states", json::array({ { { "nodes", "1" } } }) }, { "extra", { { "s005", "1-12" } } } }).code == 400);
    for (const char* bad : { "", "a/b", "a\"b", "<x>" }) {
        INFO(bad);
        CHECK(f.Run("setState", { { "model", "Grid" }, { "name", bad }, { "type", "NodeRange" }, { "states", json::array({ { { "nodes", "1" } } }) } }).code == 400);
    }
    CHECK(f.host.layoutApplies == 0);
    // Indexes are kept; others fill the free slots.
    auto r = set("SingleNode", json::array({ { { "name", "a" }, { "nodes", "Node 1" }, { "index", 1 } }, { { "name", "b" }, { "nodes", "Node 2,Node 3" } }, { { "name", "c" }, { "nodes", "Node 4" }, { "index", 7 } } }));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    const auto& info = f.Grid()->GetStateInfo().at("S");
    CHECK(info.at("s002-Name") == "b");
    CHECK(info.at("s007-Name") == "c");
}

TEST_CASE("renameState and deleteState keep a face's outline state in step", "[automation][layout][states]") {
    SubFixture f;
    REQUIRE(f.Run("setState", { { "model", "Grid" }, { "name", "Lights" }, { "type", "NodeRange" }, { "states", json::array({ { { "name", "on" }, { "nodes", "1-12" }, { "color", "#00FF00" } } }) } }).code == 200);
    REQUIRE(f.Run("setFace", { { "model", "Grid" }, { "name", "F" }, { "type", "NodeRange" }, { "nodes", { { "Mouth-AI", "1" } } }, { "stateOutline", "Lights" } }).code == 200);
    auto outline = [&] {
        auto r = f.Run("getFaces", { { "model", "Grid" } });
        const json& face = r.body["faces"][0];
        return face.value("stateOutline", "");
    };
    CHECK(outline() == "Lights");
    REQUIRE(f.Run("renameState", { { "model", "Grid" }, { "from", "Lights" }, { "to", "Glow" } }).code == 200);
    CHECK(outline() == "Glow");
    REQUIRE(f.Run("deleteState", { { "model", "Grid" }, { "name", "Glow" } }).code == 200);
    CHECK(outline().empty());
}

TEST_CASE("renameState and deleteState count Faces effects using the state as their outline", "[automation][layout][states]") {
    SubFixture f;
    REQUIRE(f.Run("setState", { { "model", "Grid" }, { "name", "Lights" }, { "type", "NodeRange" }, { "states", json::array({ { { "name", "on" }, { "nodes", "1-12" } } }) } }).code == 200);
    Effect* used = f.Seed("Grid", 0, "Faces", 0, 1000, "E_CHECKBOX_Faces_Outline=1,E_CHOICE_Faces_UseState=Lights");
    auto r = f.Run("renameState", { { "model", "Grid" }, { "from", "Lights" }, { "to", "Glow" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["effectsChanged"] == 1);
    CHECK(used->GetSettings().Get("E_CHOICE_Faces_UseState", "") == "Glow");
    CHECK(f.Run("deleteState", { { "model", "Grid" }, { "name", "Glow" } }).code == 409);
}

TEST_CASE("setFace takes a stateOutline, and added Faces effects use it", "[automation][layout][states]") {
    SubFixture f;
    auto state = [&](const std::string& name, bool coloured) {
        json row = { { "name", "on" }, { "nodes", "1-12" } };
        if (coloured) row["color"] = "#00FF00";
        return f.Run("setState", { { "model", "Grid" }, { "name", name }, { "type", "NodeRange" }, { "states", json::array({ row }) } }).code;
    };
    REQUIRE(state("Ring", true) == 200);
    REQUIRE(state("Plain", false) == 200);
    auto face = [&](const std::string& type, const std::string& outline) {
        return f.Run("setFace", { { "model", "Grid" }, { "name", "F" }, { "type", type }, { "stateOutline", outline } }).code;
    };
    CHECK(face("NodeRange", "Missing") == 400);
    CHECK(face("NodeRange", "Plain") == 400);
    CHECK(face("SingleNode", "Ring") == 400);
    CHECK(f.Grid()->GetFaceInfo().count("F") == 0);
    REQUIRE(face("NodeRange", "Ring") == 200);
    CHECK(f.Run("getFaces", { { "model", "Grid" } }).body["faces"][0]["stateOutline"] == "Ring");

    auto add = [&](int start, const json& settings) {
        auto r = f.Run("editEffects", { { "ops", json::array({ { { "op", "add" }, { "row", "Grid" }, { "name", "Faces" }, { "start", start }, { "end", start + 500 }, { "settings", settings } } }) } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        auto* me = dynamic_cast<ModelElement*>(f.se.GetElement("Grid"));
        return me->GetEffectLayer(0)->GetEffectByTime(start + 1);
    };
    Effect* filled = add(0, json::object());
    REQUIRE(filled != nullptr);
    CHECK(filled->GetSettings().Get("E_CHECKBOX_Faces_Outline", "") == "1");
    CHECK(filled->GetSettings().Get("E_CHOICE_Faces_UseState", "") == "Ring");
    Effect* chosen = add(1000, { { "E_CHECKBOX_Faces_Outline", "0" } });
    REQUIRE(chosen != nullptr);
    CHECK(chosen->GetSettings().Get("E_CHOICE_Faces_UseState", "").empty());
}

TEST_CASE("renameState points the State effects at the new name; deleteState is refused while used", "[automation][layout][states]") {
    SubFixture f;
    REQUIRE(f.Run("setState", { { "model", "Grid" }, { "name", "Lights" }, { "type", "NodeRange" }, { "states", json::array({ { { "name", "on" }, { "nodes", "1-12" } } }) } }).code == 200);
    Effect* used = f.Seed("Grid", 0, "State", 0, 1000, "E_CHOICE_State_StateDefinition=Lights");
    auto r = f.Run("renameState", { { "model", "Grid" }, { "from", "Lights" }, { "to", "Glow" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["effectsChanged"] == 1);
    CHECK(used->GetSettings().Get("E_CHOICE_State_StateDefinition", "") == "Glow");
    CHECK(f.Grid()->GetStateInfo().count("Glow") == 1);

    CHECK(f.Run("deleteState", { { "model", "Grid" }, { "name", "Glow" } }).code == 409);
    REQUIRE(f.Run("deleteState", { { "model", "Grid" }, { "name", "Glow" }, { "force", true } }).code == 200);
    CHECK(f.Grid()->GetStateInfo().count("Glow") == 0);
    REQUIRE(f.host.UndoLayout());
    CHECK(f.Grid()->GetStateInfo().count("Glow") == 1);
}

TEST_CASE("submodel, face and state edits need a layout edit session from a remote caller", "[automation][layout][submodels]") {
    SubFixture f;
    f.MakeRemote();
    auto r = f.Run("setSubModel", { { "model", "Grid" }, { "name", "X" }, { "strands", json::array({ "1" }) } });
    CHECK(r.code >= 400);
    CHECK(f.Sub("X") == nullptr);
    CHECK(f.host.layoutApplies == 0);
}

TEST_CASE("A model read on its own is the same as in the whole layout", "[automation][layout][submodels]") {
    SubFixture f;
    REQUIRE(f.Run("setFace", { { "model", "Grid" }, { "name", "F" }, { "type", "NodeRange" }, { "nodes", { { "FaceOutline", "1-3" } } } }).code == 200);
    REQUIRE(f.Run("setState", { { "model", "Grid" }, { "name", "S" }, { "type", "NodeRange" }, { "states", json::array({ { { "name", "on" }, { "nodes", "1" } } }) } }).code == 200);
    f.host.recordsAlone = GENERATE(true, false);
    pugi::xml_document doc;
    REQUIRE(doc.load_string(f.host.LayoutText().c_str()));
    for (const auto& [name, node] : { std::pair{ "Grid", doc.document_element().child("models").find_child_by_attribute("model", "name", "Grid") },
                                      std::pair{ "All", doc.document_element().child("modelGroups").find_child_by_attribute("modelGroup", "name", "All") } }) {
        INFO(name);
        auto r = f.Run("getLayoutRecord", { { "name", name } });
        REQUIRE(r.code == 200);
        json attrs = json::object();
        for (pugi::xml_attribute a : node.attributes()) attrs[a.name()] = a.value();
        CHECK(r.body["attributes"] == attrs);
        json children = json::array();
        for (pugi::xml_node c : node.children()) {
            if (c.type() != pugi::node_element) continue;
            std::ostringstream out;
            c.print(out, "", pugi::format_raw);
            children.push_back(out.str());
        }
        CHECK(r.body["children"] == children);
    }
}

TEST_CASE("Reading submodels, faces and states says what is wrong with the name", "[automation][layout][submodels]") {
    SubFixture f;
    REQUIRE(f.Run("addViewObject", { { "type", "Gridlines" }, { "name", "Ground" } }).code == 200);
    f.host.recordsAlone = GENERATE(true, false);
    for (const char* cmd : { "getSubModels", "getFaces", "getStates" }) {
        INFO(cmd);
        CHECK(f.Run(cmd).code == 400);
        CHECK(f.Run(cmd, { { "model", "Nope" } }).code == 404);
        CHECK(f.Run(cmd, { { "model", " Grid" } }).code == 404);
        CHECK(f.Run(cmd, { { "model", "Grid/Top" } }).code == 404);
        CHECK(f.Run(cmd, { { "model", "All" } }).code == 400);
        CHECK(f.Run(cmd, { { "model", "Ground" } }).code == 400);
        CHECK(f.Run(cmd, { { "model", "Grid" } }).code == 200);
    }
}

TEST_CASE("A changed submodel changes the groups it is in, and undo takes it back", "[automation][layout][submodels]") {
    SubFixture f;
    REQUIRE(f.Run("setGroup", { { "name", "Parts" }, { "create", true }, { "members", json::array({ "Grid/Top", "Line" }) } }).code == 200);
    REQUIRE(f.Run("setGroup", { { "name", "Above" }, { "create", true }, { "members", json::array({ "Parts" }) } }).code == 200);
    const size_t steps = f.host.layoutUndo.size();
    // The channels each group has, which must come from submodels and models that still exist.
    auto channels = [&](const char* name) {
        auto* g = dynamic_cast<ModelGroup*>(f.ctx.AllModels.GetModel(name));
        REQUIRE(g != nullptr);
        g->CheckForChanges();
        std::vector<int> out;
        for (uint32_t i = 0; i < g->GetNodeCount(); ++i) {
            CHECK(f.ctx.AllModels.IsModelValid(g->GetNode(i)->model));
            out.push_back((int)g->GetNode(i)->ActChan);
        }
        std::sort(out.begin(), out.end());
        return out;
    };
    const std::vector<int> was{ 0, 3, 99, 102, 105, 108 };
    CHECK(channels("Above") == was);
    CHECK(channels("Parts") == was);

    // As many nodes as before, but others.
    auto r = f.Run("setSubModel", { { "model", "Grid" }, { "name", "Top" }, { "strands", json::array({ "3-4" }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    const std::vector<int> now{ 6, 9, 99, 102, 105, 108 };
    CHECK(channels("Above") == now);
    CHECK(channels("Parts") == now);
    CHECK(channels("All").size() == 16);
    f.UndoTo(steps);
    CHECK(channels("Above") == was);
    CHECK(channels("Parts") == was);
}

// ---- several at once, and shorter replies ----------------------------------------

TEST_CASE("setSubModel, setFace and setState set several as one undo step, all or nothing", "[automation][layout][submodels]") {
    SubFixture f;
    const std::string before = f.host.LayoutText();
    auto r = f.Run("setSubModel", { { "model", "Grid" },
                                    { "subModels", json::array({ { { "name", "L" }, { "strands", json::array({ "1-4" }) } },
                                                                 { { "name", "R" }, { "strands", json::array({ "5-8" }) } },
                                                                 { { "model", "Line" }, { "name", "Half" }, { "strands", json::array({ "1" }) } } }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["subModels"].size() == 3);
    CHECK(r.body["subModels"][1] == json({ { "model", "Grid" }, { "name", "R" }, { "created", true } }));
    CHECK(r.body["changed"].size() == 2);
    CHECK(f.host.layoutUndo.size() == 1);
    CHECK(f.host.layoutUndo[0].label == "Set submodels");
    REQUIRE(f.Sub("L") != nullptr);
    REQUIRE(f.Sub("R") != nullptr);
    CHECK(f.ctx.AllModels.GetModel("Line")->GetSubModel("Half") != nullptr);

    r = f.Run("setFace", { { "model", "Grid" },
                           { "label", "Two faces" },
                           { "faces", json::array({ { { "name", "F1" }, { "type", "NodeRange" }, { "nodes", { { "FaceOutline", "1-3" } } } },
                                                    { { "name", "F2" }, { "type", "NodeRange" }, { "nodes", { { "Mouth-AI", "4" } } } } }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.host.layoutUndo.size() == 2);
    CHECK(f.host.layoutUndo[1].label == "Two faces");
    r = f.Run("setState", { { "definitions", json::array({ { { "model", "Grid" }, { "name", "S1" }, { "type", "NodeRange" }, { "states", json::array({ { { "name", "on" }, { "nodes", "1" } } }) } },
                                                           { { "model", "Grid" }, { "name", "S2" }, { "type", "NodeRange" }, { "states", json::array({ { { "name", "off" }, { "nodes", "2" } } }) } } }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.host.layoutUndo.size() == 3);
    CHECK(f.Grid()->GetFaceInfo().size() == 2);
    CHECK(f.Grid()->GetStateInfo().size() == 2);

    // One that is wrong, whether that shows before or during the edit, stops them all.
    const std::string now = f.host.LayoutText();
    for (const json& bad : { json{ { "name", "Y" }, { "strands", json::array({ "99" }) } }, json{ { "name", "a/b" }, { "strands", json::array({ "1" }) } }, json(5) }) {
        r = f.Run("setSubModel", { { "model", "Grid" }, { "subModels", json::array({ { { "name", "X" }, { "strands", json::array({ "1" }) } }, bad }) } });
        INFO(r.body.dump());
        CHECK(r.code == 400);
        CHECK(r.body["msg"].get<std::string>().rfind("subModels[1]: ", 0) == 0);
    }
    CHECK(f.Run("setSubModel", { { "model", "Grid" }, { "subModels", json::array() } }).code == 400);
    CHECK(f.Run("setSubModel", { { "subModels", json::array({ { { "name", "X" }, { "strands", json::array({ "1" }) } } }) } }).code == 400);
    CHECK(f.host.LayoutText() == now);
    CHECK(f.host.layoutUndo.size() == 3);

    f.UndoTo(0);
    CHECK(f.SameLayout(before));
}

TEST_CASE("getSubModels, getFaces and getStates can give some definitions or just the names", "[automation][layout][submodels]") {
    SubFixture f;
    REQUIRE(f.Run("setSubModel", { { "model", "Grid" }, { "name", "Left" }, { "strands", json::array({ "1-4" }) } }).code == 200);
    REQUIRE(f.Run("setFace", { { "model", "Grid" }, { "name", "F" }, { "type", "NodeRange" }, { "nodes", { { "FaceOutline", "1-3" } } } }).code == 200);
    REQUIRE(f.Run("setState", { { "model", "Grid" }, { "name", "S" }, { "type", "NodeRange" }, { "states", json::array({ { { "name", "on" }, { "nodes", "1" } } }) } }).code == 200);

    auto r = f.Run("getSubModels", { { "model", "Grid" }, { "namesOnly", true } });
    REQUIRE(r.code == 200);
    CHECK(r.body["names"] == json::array({ "Top", "Left" }));
    CHECK_FALSE(r.body.contains("subModels"));
    r = f.Run("getSubModels", { { "model", "Grid" }, { "names", json::array({ "Left", "Gone" }) } });
    REQUIRE(r.code == 200);
    REQUIRE(r.body["subModels"].size() == 1);
    CHECK(r.body["subModels"][0]["strands"] == json::array({ "1-4" }));
    CHECK(r.body["notFound"] == json::array({ "Gone" }));
    CHECK(f.Run("getFaces", { { "model", "Grid" }, { "namesOnly", true } }).body["names"] == json::array({ "F" }));
    CHECK(f.Run("getStates", { { "model", "Grid" }, { "namesOnly", true } }).body["names"] == json::array({ "S" }));
    CHECK_FALSE(f.Run("getStates", { { "model", "Grid" } }).body.contains("notFound"));

    // An empty list is all of them, as in getLayout.
    CHECK(f.Run("getSubModels", { { "model", "Grid" }, { "names", json::array() } }).body["subModels"].size() == 2);
    CHECK(f.Run("getFaces", { { "model", "Grid" }, { "names", json::array() } }).body["faces"].size() == 1);
    CHECK(f.Run("getStates", { { "model", "Grid" }, { "names", json::array() }, { "namesOnly", true } }).body["names"] == json::array({ "S" }));
}

TEST_CASE("Reading a model while the app can't give its layout says to try again", "[automation][layout][submodels]") {
    SubFixture f;
    f.host.layoutEditable = false;
    for (const char* cmd : { "getSubModels", "getFaces", "getStates" }) {
        INFO(cmd);
        CHECK(f.Run(cmd, { { "model", "Grid" } }).code == 503);
    }
    CHECK(f.Run("getLayoutRecord", { { "name", "Grid" } }).code == 503);
}

TEST_CASE("Records are read from the app's stored layout when it keeps one", "[automation][layout][submodels]") {
    struct StoredHost : TestHost {
        using TestHost::TestHost;
        bool SerializeLayout(Collab::LayoutFiles& out) override {
            if (!TestHost::SerializeLayout(out)) return false;
            pugi::xml_document doc;
            if (!doc.load_string(out.rgbEffects.c_str())) return false;
            pugi::xml_node grid = doc.document_element().child("models").find_child_by_attribute("model", "name", "Grid");
            grid.append_attribute("FromLater") = "kept";
            pugi::xml_node face = grid.append_child("faceInfo");
            face.append_attribute("Name") = "Stored";
            face.append_attribute("Type") = "NodeRange";
            std::ostringstream os;
            doc.save(os);
            out.rgbEffects = os.str();
            return true;
        }
    };
    SubFixture f;
    StoredHost host(f.ctx);
    host.recordsAlone = false;
    auto r = RunSeqAutomation(host, "getLayoutRecord", { { "name", "Grid" } });
    REQUIRE(r.has_value());
    REQUIRE(r->code == 200);
    CHECK(r->body["attributes"].value("FromLater", "") == "kept");
    r = RunSeqAutomation(host, "getFaces", { { "model", "Grid" }, { "namesOnly", true } });
    REQUIRE(r.has_value());
    CHECK(r->body["names"] == json::array({ "Stored" }));
}

TEST_CASE("setSubModel, setFace and setState refuse fields beside their array and a name given twice", "[automation][layout][submodels]") {
    SubFixture f;
    const std::string before = f.host.LayoutText();
    const json sub = { { "name", "L" }, { "strands", json::array({ "1-4" }) } };
    const json face = { { "name", "F" }, { "type", "NodeRange" }, { "nodes", { { "FaceOutline", "1-3" } } } };
    const json state = { { "name", "S" }, { "type", "NodeRange" }, { "states", json::array({ { { "name", "on" }, { "nodes", "1" } } }) } };
    for (const auto& [cmd, key, item] : { std::tuple{ "setSubModel", "subModels", sub }, std::tuple{ "setFace", "faces", face }, std::tuple{ "setState", "definitions", state } }) {
        // A whole one beside the array would be left out without a word.
        json args = item;
        args["model"] = "Grid";
        args[key] = json::array({ item });
        auto r = f.Run(cmd, args);
        INFO(cmd << " " << r.body.dump());
        CHECK(r.code == 400);
        CHECK(r.body["msg"].get<std::string>().find("beside '" + std::string(key) + "'") != std::string::npos);

        r = f.Run(cmd, { { "model", "Grid" }, { key, json::array({ item, item }) } });
        INFO(r.body.dump());
        CHECK(r.code == 400);
        CHECK(r.body["msg"].get<std::string>().rfind(std::string(key) + "[1]: ", 0) == 0);

        // The same name on another model is another one.
        json other = item;
        other["model"] = "Line";
        r = f.Run(cmd, { { "model", "Grid" }, { "label", "Two" }, { key, json::array({ item, other }) } });
        INFO(r.body.dump());
        CHECK(r.code == 200);
    }
    CHECK(f.host.layoutUndo.size() == 3);
    f.UndoTo(0);
    CHECK(f.SameLayout(before));
}

TEST_CASE("Commands that take one or several say which fields they need", "[automation][layout][submodels]") {
    for (const char* name : { "setSubModel", "setFace", "setState", "setGroup" }) {
        INFO(name);
        const SeqAutomationCommand* found = nullptr;
        for (const auto& c : SeqAutomationCommands()) {
            if (c.name == name) found = &c;
        }
        REQUIRE(found != nullptr);
        CHECK(found->description.find("Needs ") != std::string::npos);
    }
}
