#include "test_seq_automation_common.h"

#include "models/Model.h"
#include "utils/LayoutRecords.h"

#include <sstream>

// Layout commands: the shared edit path (serialize, edit records, apply, one
// layout undo step), consent for layout edits, and the generic record
// commands.

using namespace seqauto_test;

namespace {

struct LayoutFixture : AutoFixture {
    SeqAutomationSessions table;
    std::string Approve(bool layout, const json& rows = json()) {
        json args = { { "client", "Claude" }, { "purpose", "Set up the layout" } };
        if (layout) args["layout"] = true;
        if (!rows.is_null()) args["rows"] = rows;
        auto r = Run("requestEditSession", args);
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        const std::string id = r.body["request"];
        REQUIRE(table.Approve(id, host.now));
        auto p = Run("getEditSession", { { "request", id } });
        REQUIRE(p.body["status"] == "approved");
        REQUIRE(p.body["layout"] == layout);
        return p.body["session"];
    }
    void RequireConsent() {
        host.sessions = &table;
        host.requireConsent = true;
    }
    int LineNodes() { return (int)ctx.AllModels["Line"]->GetNodeCount(); }
    json SetLineNodes(int n) {
        return { { "changes", json::array({ { { "name", "Line" }, { "attributes", { { "NodesPerString", n } } } } }) } };
    }
};

} // namespace

TEST_CASE("setLayoutAttributes changes the model in memory as one layout undo step", "[automation][layout]") {
    LayoutFixture f;
    REQUIRE(f.LineNodes() == 4);
    const std::string before = f.host.LayoutText();
    auto r = f.Run("setLayoutAttributes", f.SetLineNodes(8));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["undo"] == "Set layout properties");
    CHECK(f.LineNodes() == 8);
    REQUIRE(f.host.layoutUndo.size() == 1);
    CHECK(f.host.layoutUndo.back().label == "Set layout properties");
    // The sequence's row for the model is kept, and the sequence undo stack is untouched.
    CHECK(SeqAuto::FindRow(f.host, "Line") != nullptr);
    CHECK_FALSE(f.Undo().CanUndo());

    REQUIRE(f.host.UndoLayout());
    CHECK(f.LineNodes() == 4);
    Collab::LayoutFiles a, b;
    a.rgbEffects = before;
    b.rgbEffects = f.host.LayoutText();
    a.networks = b.networks = "<xrgb/>";
    CHECK(Collab::LayoutDelta::Diff(a, b).is_null());
}

TEST_CASE("setLayoutAttributes is all or nothing", "[automation][layout]") {
    LayoutFixture f;
    json args = { { "changes", json::array({ { { "name", "Line" }, { "attributes", { { "NodesPerString", 8 } } } },
                                             { { "name", "Nope" }, { "attributes", { { "NodesPerString", 8 } } } } }) } };
    auto r = f.Run("setLayoutAttributes", args);
    CHECK(r.code == 404);
    CHECK(f.LineNodes() == 4);
    CHECK(f.host.layoutApplies == 0);
    CHECK(f.host.layoutUndo.empty());
}

TEST_CASE("setLayoutAttributes refuses the name, type and bookkeeping attributes", "[automation][layout]") {
    LayoutFixture f;
    for (const char* key : { "name", "DisplayAs", "xlId" }) {
        INFO(key);
        json args = { { "changes", json::array({ { { "name", "Line" }, { "attributes", { { key, "x" } } } } }) } };
        auto r = f.Run("setLayoutAttributes", args);
        CHECK(r.code == 400);
    }
    CHECK(f.host.layoutApplies == 0);
}

TEST_CASE("setLayoutAttributes with no change applies nothing and pushes no undo step", "[automation][layout]") {
    LayoutFixture f;
    auto r = f.Run("setLayoutAttributes", f.SetLineNodes(4));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["changed"].empty());
    CHECK_FALSE(r.body.contains("undo"));
    CHECK(f.host.layoutApplies == 0);
    CHECK(f.host.layoutUndo.empty());
}

TEST_CASE("A layout edit the app can't apply changes nothing", "[automation][layout]") {
    LayoutFixture f;
    f.host.applyRefusal = "the render did not stop";
    auto r = f.Run("setLayoutAttributes", f.SetLineNodes(8));
    CHECK(r.code == 503);
    CHECK(f.LineNodes() == 4);
    CHECK(f.host.layoutUndo.empty());

    f.host.applyRefusal.clear();
    f.host.layoutEditable = false;
    r = f.Run("setLayoutAttributes", f.SetLineNodes(8));
    CHECK(r.code == 503);
    CHECK(f.LineNodes() == 4);
}

TEST_CASE("Layout edits are refused while the layout is busy or locked", "[automation][layout]") {
    LayoutFixture f;
    f.host.layoutBusy = "a collaboration session without live layout locks it";
    auto r = f.Run("setLayoutAttributes", f.SetLineNodes(8));
    CHECK(r.code == 409);
    CHECK(f.LineNodes() == 4);
    // Reading is still allowed.
    CHECK(f.Run("getLayoutRecord", { { "name", "Line" } }).code == 200);
}

TEST_CASE("Layout edits need a session that allows the layout", "[automation][layout][consent]") {
    LayoutFixture f;
    f.RequireConsent();
    // No session: the refusal says how to ask for a layout session.
    auto none = f.Run("setLayoutAttributes", f.SetLineNodes(8));
    CHECK(none.code == 401);
    CHECK(none.body["msg"].get<std::string>().find("\"layout\": true") != std::string::npos);
    // A sequence-only session.
    json args = f.SetLineNodes(8);
    args["session"] = f.Approve(false);
    auto r = f.Run("setLayoutAttributes", args);
    CHECK(r.code == 401);
    CHECK(r.body["msg"].get<std::string>().find("\"layout\": true") != std::string::npos);
    CHECK(f.LineNodes() == 4);
    // A layout session, row-limited or not.
    args["session"] = f.Approve(true, json::array({ "Grid" }));
    r = f.Run("setLayoutAttributes", args);
    INFO(r.body.dump());
    CHECK(r.code == 200);
    CHECK(f.LineNodes() == 8);
}

TEST_CASE("A layout session can be asked for with no sequence open", "[automation][layout][consent]") {
    LayoutFixture f;
    f.RequireConsent();
    f.host.open = false;
    // A sequence session needs a sequence.
    CHECK(f.Run("requestEditSession", { { "client", "Claude" } }).code == 503);
    const std::string token = f.Approve(true);
    json args = f.SetLineNodes(8);
    args["session"] = token;
    auto r = f.Run("setLayoutAttributes", args);
    INFO(r.body.dump());
    CHECK(r.code == 200);
    CHECK(f.LineNodes() == 8);
    // Opening a sequence ends the match: the session was for no sequence.
    f.host.open = true;
    args = f.SetLineNodes(6);
    args["session"] = token;
    CHECK(f.Run("setLayoutAttributes", args).code == 401);
}

TEST_CASE("getLayoutRecord returns a record's attributes and children", "[automation][layout]") {
    LayoutFixture f;
    auto r = f.Run("getLayoutRecord", { { "name", "Grid" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["kind"] == "model");
    CHECK(r.body["attributes"]["DisplayAs"] == "Matrix");
    REQUIRE(r.body["children"].is_array());
    bool hasTop = false;
    for (const auto& c : r.body["children"]) hasTop |= c.get<std::string>().find("Top") != std::string::npos;
    CHECK(hasTop);
    r = f.Run("getLayoutRecord", { { "name", "All" } });
    CHECK(r.body["kind"] == "group");
    CHECK(f.Run("getLayoutRecord", { { "name", "All" }, { "kind", "model" } }).code == 404);
}

TEST_CASE("Undoing a layout step keeps changes made since", "[automation][layout]") {
    LayoutFixture f;
    REQUIRE(f.Run("setLayoutAttributes", f.SetLineNodes(8)).code == 200);
    // A later edit of another model that isn't on this undo stack (the user's own).
    json other = { { "changes", json::array({ { { "name", "Grid" }, { "attributes", { { "Description", "later" } } } } }) } };
    REQUIRE(f.Run("setLayoutAttributes", other).code == 200);
    f.host.layoutUndo.pop_back();

    REQUIRE(f.host.UndoLayout());
    CHECK(f.LineNodes() == 4);
    auto r = f.Run("getLayoutRecord", { { "name", "Grid" } });
    CHECK(r.body["attributes"]["Description"] == "later");
}

TEST_CASE("Undoing a layout step wins over a later change to the same model", "[automation][layout]") {
    LayoutFixture f;
    REQUIRE(f.Run("setLayoutAttributes", f.SetLineNodes(8)).code == 200);
    REQUIRE(f.Run("setLayoutAttributes", f.SetLineNodes(6)).code == 200);
    f.host.layoutUndo.pop_back();
    REQUIRE(f.host.UndoLayout());
    CHECK(f.LineNodes() == 4);
}

TEST_CASE("A layout-only session is bound to the show folder it was approved in", "[automation][layout][consent]") {
    LayoutFixture f;
    f.RequireConsent();
    f.host.open = false;
    f.ctx.showDirectory = "/shows/A";
    const std::string token = f.Approve(true);
    json args = f.SetLineNodes(8);
    args["session"] = token;
    CHECK(f.Run("setLayoutAttributes", args).code == 200);
    f.ctx.showDirectory = "/shows/B";
    args = f.SetLineNodes(6);
    args["session"] = token;
    auto r = f.Run("setLayoutAttributes", args);
    CHECK(r.code == 401);
    CHECK(r.body["msg"].get<std::string>().find("show folder") != std::string::npos);
    f.ctx.showDirectory = "/shows/A";
    CHECK(f.Run("setLayoutAttributes", args).code == 200);
}

TEST_CASE("attribute names that are not plain XML names are refused by every layout command", "[automation][layout]") {
    LayoutFixture f;
    const std::string inject = "x=\"1\"/><model name=\"Evil\" DisplayAs=\"Matrix\" parm1=\"2\" parm2=\"2\" y";
    const std::string before = f.host.LayoutText();
    const size_t undo = f.host.layoutUndo.size();
    for (const std::string& key : { inject, std::string("a b"), std::string("1a"), std::string("a:b"), std::string("a\"") }) {
        INFO(key);
        json attrs = { { key, "1" } };
        CHECK(f.Run("setLayoutAttributes", { { "changes", json::array({ { { "name", "Line" }, { "attributes", attrs } } }) } }).code == 400);
        CHECK(f.Run("setLayoutAttributes", { { "changes", json::array({ { { "name", "Line" }, { "attributes", { { key, nullptr } } } } }) } }).code == 400);
        CHECK(f.Run("addModel", { { "type", "Single Line" }, { "attributes", attrs } }).code == 400);
        CHECK(f.Run("addViewObject", { { "type", "Gridlines" }, { "attributes", attrs } }).code == 400);
        CHECK(f.Run("setGroup", { { "name", "All" }, { "attributes", attrs } }).code == 400);
    }
    CHECK(f.ctx.AllModels["Evil"] == nullptr);
    CHECK(f.host.LayoutText() == before);
    CHECK(f.host.layoutUndo.size() == undo);
}

TEST_CASE("LayoutRecords::SetAttribute refuses invalid names and escapes values", "[layout][xml]") {
    pugi::xml_document d;
    pugi::xml_node n = d.append_child("model");
    CHECK_FALSE(LayoutRecords::SetAttribute(n, "x=\"1\"/><model name=\"Evil\" y", "1"));
    CHECK_FALSE(LayoutRecords::SetAttribute(n, "", "1"));
    CHECK_FALSE(LayoutRecords::SetAttribute(n, "a:b", "1"));
    CHECK_FALSE(LayoutRecords::SetAttribute(n, "9a", "1"));
    CHECK(n.first_attribute().empty());
    CHECK(LayoutRecords::SetAttribute(n, "_ok.name-1", "v"));

    const std::string nasty = "q\" onload=\"x\"/><model name=\"Evil\" a='<&>";
    REQUIRE(LayoutRecords::SetAttribute(n, "Label", nasty));
    std::ostringstream out;
    d.save(out);
    pugi::xml_document back;
    REQUIRE(back.load_string(out.str().c_str()));
    CHECK(std::distance(back.children().begin(), back.children().end()) == 1);
    CHECK(std::string(back.child("model").attribute("Label").as_string()) == nasty);
    CHECK(std::string(back.child("model").attribute("name").as_string()).empty());
}

TEST_CASE("getLayoutRecord takes only the exact name of a record", "[automation][layout]") {
    LayoutFixture f;
    // GetModel finds a submodel by its path, and a model with spaces around its name; neither is a record's name.
    for (const char* name : { "Grid/Top", " Grid", "Grid ", "grid", "Nope" }) {
        INFO(name);
        CHECK(f.Run("getLayoutRecord", { { "name", name } }).code == 404);
        CHECK(f.Run("getLayoutRecord", { { "name", name }, { "kind", "model" } }).code == 404);
    }
    CHECK(f.Run("getLayoutRecord", { { "name", "Grid" }, { "kind", "group" } }).code == 404);
    CHECK(f.Run("getLayoutRecord", { { "name", "Grid" }, { "kind", "object" } }).code == 404);
    CHECK(f.Run("getLayoutRecord", { { "name", "Grid" }, { "kind", "tree" } }).code == 400);
    CHECK_FALSE(f.Run("getLayoutRecord", { { "name", "Grid" }, { "children", false } }).body.contains("children"));
}
