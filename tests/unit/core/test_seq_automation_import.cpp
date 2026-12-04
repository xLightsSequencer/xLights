#include "test_seq_automation_common.h"
#include "test_render_common.h"

#include <algorithm>
#include <string>

// importSequence / previewImport (SeqAutomationImport.cpp): bringing effects in from
// another sequence file through a JSON mapping.

using namespace seqauto_test;

namespace {

std::string SourceXsq() {
    renderhelp::ShowSpec spec;
    spec.modelElements = { "Grid", "Ghost", "Line" };
    spec.durationMs = 4000;
    spec.frameMs = 25;
    spec.effects.push_back({ "Grid", 0, "On", 0, 1000 });
    spec.effects.push_back({ "Grid", 0, "Color Wash", 1000, 2000 });
    spec.effects.push_back({ "Ghost", 0, "Bars", 500, 1500 });
    spec.effects.push_back({ "Ghost", 1, "On", 0, 500 });
    spec.effects.push_back({ "Line", 0, "Twinkle", 0, 700 });
    std::string xml = renderhelp::BuildXsq(spec);
    const std::string de = "</DisplayElements>";
    xml.replace(xml.find(de), de.size(), "<Element collapsed=\"0\" type=\"timing\" name=\"Beats\" visible=\"1\" active=\"1\"/>" + de);
    const std::string ee = "</ElementEffects>";
    xml.replace(xml.find(ee), ee.size(),
                "<Element type=\"timing\" name=\"Beats\"><EffectLayer><Effect label=\"a\" startTime=\"0\" endTime=\"500\"/>"
                "<Effect label=\"b\" startTime=\"500\" endTime=\"1000\"/></EffectLayer></Element>" + ee);
    return xml;
}

struct ImportFixture : AutoFixture {
    std::string file;
    ImportFixture() {
        renderhelp::EnsureLoggers();
        file = show.dir.Write("source.xsq", SourceXsq());
    }
    int Count(const std::string& row) {
        Element* el = se.GetElement(row);
        int n = 0;
        for (size_t l = 0; el != nullptr && l < el->GetEffectLayerCount(); ++l) n += el->GetEffectLayer(l)->GetEffectCount();
        return n;
    }
    std::string FirstName(const std::string& row) {
        Element* el = se.GetElement(row);
        return el->GetEffectLayer(0)->GetEffectCount() ? el->GetEffectLayer(0)->GetEffect(0)->GetEffectName() : "";
    }
};

} // namespace

TEST_CASE("Import: preview lists source rows, targets and suggestions", "[automation][import]") {
    ImportFixture f;
    auto r = f.Run("previewImport", { { "file", f.file } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    std::vector<std::string> rows;
    for (const auto& row : r.body["rows"]) rows.push_back(row["name"]);
    CHECK(std::find(rows.begin(), rows.end(), "Ghost") != rows.end());
    CHECK(std::find(rows.begin(), rows.end(), "Grid") != rows.end());
    for (const auto& row : r.body["rows"]) {
        if (row["name"] == "Grid") {
            CHECK(row["effects"] == 2);
            CHECK(row["durationMS"] == 2000);
        }
        if (row["name"] == "Ghost") CHECK(row["effects"] == 2);
    }
    REQUIRE(r.body["timingTracks"].size() == 1);
    CHECK(r.body["timingTracks"][0]["name"] == "Beats");
    CHECK(r.body["timingTracks"][0]["effects"] == 2);
    bool hasGrid = false;
    for (const auto& t : r.body["targets"]) hasGrid = hasGrid || t["name"] == "Grid";
    CHECK(hasGrid);
    CHECK(r.body["suggestions"]["Grid"] == "Grid");
    CHECK(r.body["suggestions"]["Line"] == "Line");
    CHECK_FALSE(r.body["suggestions"].contains("Ghost"));
    CHECK(f.Count("Grid") == 0); // read only
    CHECK_FALSE(f.Undoable().canUndo);
}

TEST_CASE("Import: a mapping copies the source row's effects onto the target row", "[automation][import]") {
    ImportFixture f;
    auto r = f.Run("importSequence", { { "file", f.file }, { "mapping", { { "Line", "Ghost" }, { "Grid", "Grid" } } } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["mappedRows"] == 2);
    CHECK(f.Count("Line") == 2); // Ghost's two layers
    CHECK(f.Count("Grid") == 2);
    CHECK(f.FirstName("Line") == "Bars");
    CHECK(f.FirstName("Grid") == "On");
    CHECK(f.se.GetElement("Line")->GetEffectLayerCount() == 2);
    CHECK(r.body["undo"] == "Import Sequence");
}

TEST_CASE("Import: auto fills the targets left out of the mapping", "[automation][import]") {
    ImportFixture f;
    auto r = f.Run("importSequence", { { "file", f.file }, { "mapping", { { "Grid", "Ghost" } } }, { "auto", true } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.FirstName("Grid") == "Bars"); // the explicit mapping wins
    CHECK(f.Count("Line") == 1);
    CHECK(f.FirstName("Line") == "Twinkle");

    ImportFixture g;
    auto none = g.Run("importSequence", { { "file", g.file }, { "mapping", { { "Grid", "Ghost" } } } });
    REQUIRE(none.code == 200);
    CHECK(g.Count("Line") == 0);
}

TEST_CASE("Import: eraseExisting clears mapped targets first", "[automation][import]") {
    ImportFixture f;
    f.Seed("Line", 0, "Fire", 3000, 3500);
    auto keep = f.Run("importSequence", { { "file", f.file }, { "mapping", { { "Line", "Line" } } } });
    REQUIRE(keep.code == 200);
    CHECK(f.Count("Line") == 2);

    ImportFixture g;
    g.Seed("Line", 0, "Fire", 3000, 3500);
    auto erased = g.Run("importSequence", { { "file", g.file }, { "mapping", { { "Line", "Line" } } }, { "eraseExisting", true } });
    REQUIRE(erased.code == 200);
    CHECK(g.Count("Line") == 1);
    CHECK(g.FirstName("Line") == "Twinkle");
}

TEST_CASE("Import: timing tracks come across when asked for", "[automation][import]") {
    ImportFixture f;
    auto r = f.Run("importSequence", { { "file", f.file }, { "timingTracks", { "Beats" } } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    TimingElement* t = f.se.GetTimingElement("Beats");
    REQUIRE(t != nullptr);
    CHECK(t->GetEffectLayer(0)->GetEffectCount() == 2);
    auto undo = f.Run("undo");
    REQUIRE(undo.code == 200);
    CHECK(f.se.GetTimingElement("Beats") == nullptr);
}

TEST_CASE("Import: unknown names and missing arguments are refused without a trace", "[automation][import]") {
    ImportFixture f;
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    f.RequireNoChange(f.Run("importSequence", { { "file", f.file }, { "mapping", { { "Nope", "Grid" } } } }), before, undoBefore);
    auto badSource = f.Run("importSequence", { { "file", f.file }, { "mapping", { { "Grid", "Nope" } } } });
    f.RequireNoChange(badSource, before, undoBefore);
    CHECK(badSource.code == 404);
    CHECK(f.Run("importSequence", { { "file", f.file }, { "mapping", { { "Grid", "Grid" } } }, { "timingTracks", { "Nope" } } }).code == 404);
    CHECK(f.Run("importSequence", { { "file", f.file } }).code == 400);
    CHECK(f.Run("importSequence", { { "file", f.file }, { "mapping", "Grid" } }).code == 400);
    CHECK(f.Run("importSequence", { { "mapping", { { "Grid", "Grid" } } } }).code == 400);
    CHECK(f.Run("importSequence", { { "file", f.show.dir.File("missing.xsq") }, { "mapping", { { "Grid", "Grid" } } } }).code == 404);
    f.show.dir.Write("junk.xsq", "not xml");
    CHECK(f.Run("previewImport", { { "file", f.show.dir.File("junk.xsq") } }).code == 400);
    CHECK(f.Describe() == before);
}

TEST_CASE("Import: only local callers may name a file", "[automation][import]") {
    ImportFixture f;
    SeqAutomationSessions table;
    f.host.sessions = &table;
    f.host.requireConsent = true;
    AutomationCaller page;
    page.kind = AutomationCaller::Kind::Browser;
    page.id = "origin:https://a.test";
    page.origin = "https://a.test";
    f.host.SetCaller(page);
    const std::string before = f.Describe();
    auto req = f.Run("requestEditSession", { { "client", "Claude" }, { "purpose", "Import" } });
    REQUIRE(req.code == 200);
    const std::string id = req.body["request"];
    REQUIRE(table.Approve(id, f.host.now));
    const std::string token = f.Run("getEditSession", { { "request", id } }).body["session"];
    auto r = f.Run("importSequence", { { "session", token }, { "file", f.file }, { "mapping", { { "Grid", "Grid" } } } });
    INFO(r.body.dump());
    CHECK(r.code == 403);
    CHECK(f.Run("previewImport", { { "file", f.file } }).code == 403);
    CHECK(f.Describe() == before);
}

TEST_CASE("Import: the whole import is one undo step", "[automation][import]") {
    ImportFixture f;
    const std::string before = f.Describe();
    auto r = f.Run("importSequence",
                   { { "file", f.file }, { "mapping", { { "Grid", "Grid" } } }, { "auto", true }, { "timingTracks", { "Beats" } } });
    REQUIRE(r.code == 200);
    REQUIRE(f.Describe() != before);
    CHECK(f.host.afterEdits >= 1);
    auto undo = f.Run("undo");
    REQUIRE(undo.code == 200);
    CHECK(f.Describe() == before);
    CHECK_FALSE(f.Undoable().canUndo);
    auto redo = f.Run("redo");
    REQUIRE(redo.code == 200);
    CHECK(f.Count("Grid") == 2);
    CHECK(f.Count("Line") == 1);
    CHECK(f.se.GetTimingElement("Beats") != nullptr);
}
