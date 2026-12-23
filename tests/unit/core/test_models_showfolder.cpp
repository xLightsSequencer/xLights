#include <functional>
#include <list>
#include <optional>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "support/TempDir.h"
#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/ModelManager.h"
#include "render/HeadlessRenderContext.h"
#include "utils/FileUtils.h"

namespace {

const char* kNetworks = R"(<?xml version="1.0" encoding="UTF-8"?>
<xrgb version="2"/>
)";

std::string ShowXml(const std::string& models, const std::string& groups = "") {
    return std::string("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb>\n<models>\n") + models + "\n</models>\n<modelGroups>\n" + groups + "\n</modelGroups>\n</xrgb>\n";
}

struct FixFileReset {
    ~FixFileReset() {
        FileUtils::SetFixFileShowDir("");
        FileUtils::SetFixFileDirectories({});
        FileUtils::ClearNonExistentFiles();
    }
};

} // namespace

TEST_CASE("Show folder loads models and groups", "[models][showfolder]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    dir.Write("xlights_rgbeffects.xml",
              ShowXml(R"(<model name="A" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="10"/>
<model name="B" DisplayAs="Matrix" StartChannel="&gt;A:1" NumStrings="1" NodesPerString="12" StrandsPerString="3"/>)",
                      R"(<modelGroup name="G" models="A,B"/>)"));
    FixFileReset reset;
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(dir.path.string()));
    CHECK(ctx.AllModels.size() == 3);
    Model* a = ctx.GetModel("A");
    Model* b = ctx.GetModel("B");
    REQUIRE(a != nullptr);
    REQUIRE(b != nullptr);
    CHECK(a->GetNodeCount() == 10);
    CHECK(b->GetNodeCount() == 12);
    CHECK(b->GetFirstChannel() == a->GetLastChannel() + 1);
    auto* g = dynamic_cast<ModelGroup*>(ctx.GetModel("G"));
    REQUIRE(g != nullptr);
    CHECK(g->ModelNames() == std::vector<std::string>{ "A", "B" });
    CHECK(g->GetModelCount() == 2);
}

TEST_CASE("Show folder without a layout file fails to load", "[models][showfolder]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    FixFileReset reset;
    HeadlessRenderContext ctx;
    CHECK_FALSE(ctx.LoadShowFolder(dir.path.string()));
}

TEST_CASE("Show folder with a malformed layout file fails to load", "[models][showfolder]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    dir.Write("xlights_rgbeffects.xml", "<xrgb><models><model name=\"A\"");
    FixFileReset reset;
    HeadlessRenderContext ctx;
    CHECK_FALSE(ctx.LoadShowFolder(dir.path.string()));
}

TEST_CASE("Show folder with the wrong root or no models element fails to load", "[models][showfolder]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    dir.Write("xlights_rgbeffects.xml", "<other><models/></other>");
    {
        FixFileReset reset;
        HeadlessRenderContext ctx;
        CHECK_FALSE(ctx.LoadShowFolder(dir.path.string()));
    }
    dir.Write("xlights_rgbeffects.xml", "<xrgb><settings/></xrgb>");
    {
        FixFileReset reset;
        HeadlessRenderContext ctx;
        CHECK_FALSE(ctx.LoadShowFolder(dir.path.string()));
    }
}

TEST_CASE("Show folder with no models loads an empty show", "[models][showfolder]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    dir.Write("xlights_rgbeffects.xml", ShowXml(""));
    FixFileReset reset;
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(dir.path.string()));
    CHECK(ctx.AllModels.size() == 0);
}

TEST_CASE("Show folder skips models that cannot be created", "[models][showfolder]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    dir.Write("xlights_rgbeffects.xml",
              ShowXml(R"(<model name="Good" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="10"/>
<model name="Weird" DisplayAs="NotARealType" StartChannel="1"/>
<model DisplayAs="Single Line" StartChannel="1"/>
<model name="NoType" StartChannel="1"/>)"));
    FixFileReset reset;
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(dir.path.string()));
    CHECK(ctx.GetModel("Good") != nullptr);
    CHECK(ctx.GetModel("Weird") == nullptr);
    CHECK(ctx.GetModel("NoType") == nullptr);
    CHECK(ctx.AllModels.size() == 1);
}

TEST_CASE("Show folder resolves start channel chains regardless of file order", "[models][showfolder]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    dir.Write("xlights_rgbeffects.xml",
              ShowXml(R"(<model name="C" DisplayAs="Single Line" StartChannel="&gt;B:1" NumStrings="1" NodesPerString="4"/>
<model name="B" DisplayAs="Single Line" StartChannel="&gt;A:1" NumStrings="1" NodesPerString="4"/>
<model name="A" DisplayAs="Single Line" StartChannel="100" NumStrings="1" NodesPerString="4"/>)"));
    FixFileReset reset;
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(dir.path.string()));
    CHECK(ctx.GetModel("A")->GetFirstChannel() == 99);
    CHECK(ctx.GetModel("B")->GetFirstChannel() == 111);
    CHECK(ctx.GetModel("C")->GetFirstChannel() == 123);
}

TEST_CASE("Show folder keeps groups that name models loaded later", "[models][showfolder]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    dir.Write("xlights_rgbeffects.xml",
              ShowXml(R"(<model name="A" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="4"/>)",
                      R"(<modelGroup name="Outer" models="Inner,A"/>
<modelGroup name="Inner" models="A"/>)"));
    FixFileReset reset;
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(dir.path.string()));
    auto* outer = dynamic_cast<ModelGroup*>(ctx.GetModel("Outer"));
    auto* inner = dynamic_cast<ModelGroup*>(ctx.GetModel("Inner"));
    REQUIRE(outer != nullptr);
    REQUIRE(inner != nullptr);
    CHECK(outer->ContainsModelGroup(inner));
    CHECK(outer->GetFlatModels().size() == 1);
}

TEST_CASE("Show folder drops group members that do not exist", "[models][showfolder]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    dir.Write("xlights_rgbeffects.xml",
              ShowXml(R"(<model name="A" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="4"/>)",
                      R"(<modelGroup name="G" models="A,Ghost,Phantom/Sub"/>)"));
    FixFileReset reset;
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(dir.path.string()));
    auto* g = dynamic_cast<ModelGroup*>(ctx.GetModel("G"));
    REQUIRE(g != nullptr);
    CHECK(g->ModelNames() == std::vector<std::string>{ "A" });
}

TEST_CASE("Show folder breaks group loops", "[models][showfolder]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    dir.Write("xlights_rgbeffects.xml",
              ShowXml(R"(<model name="A" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="4"/>)",
                      R"(<modelGroup name="One" models="A,Two"/>
<modelGroup name="Two" models="One"/>
<modelGroup name="Self" models="Self,A"/>)"));
    FixFileReset reset;
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(dir.path.string()));
    for (const char* name : { "One", "Two", "Self" }) {
        INFO(name);
        auto* g = dynamic_cast<ModelGroup*>(ctx.GetModel(name));
        if (g == nullptr) {
            continue;
        }
        CHECK_FALSE(g->ContainsModelGroup(g));
        CHECK(g->GetFlatModels().size() <= 1);
    }
    CHECK(ctx.GetModel("A") != nullptr);
}

TEST_CASE("Show folder reads the preview size from settings", "[models][showfolder]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    dir.Write("xlights_rgbeffects.xml",
              "<xrgb><settings><previewWidth value=\"640\"/><previewHeight value=\"480\"/></settings><models/></xrgb>");
    FixFileReset reset;
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(dir.path.string()));
    int w = 0, h = 0;
    ctx.GetRenderPreviewSize(w, h);
    CHECK(w == 640);
    CHECK(h == 480);
}

TEST_CASE("Show folder ignores non positive preview sizes", "[models][showfolder]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    dir.Write("xlights_rgbeffects.xml",
              "<xrgb><settings><previewWidth value=\"-5\"/><previewHeight value=\"abc\"/></settings><models/></xrgb>");
    FixFileReset reset;
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(dir.path.string()));
    int w = 0, h = 0;
    ctx.GetRenderPreviewSize(w, h);
    CHECK(w == 1280);
    CHECK(h == 720);
}

TEST_CASE("Loading a show folder builds each group once", "[models][showfolder][group]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    // Outer comes before the group inside it, and B before the model it follows.
    dir.Write("xlights_rgbeffects.xml",
              ShowXml(R"(<model name="B" DisplayAs="Single Line" StartChannel="&gt;C:1" NumStrings="1" NodesPerString="10"/>
<model name="C" DisplayAs="Tree 360" StartChannel="31" NumStrings="1" NodesPerString="12" StrandsPerString="3">
<subModel name="h" layout="horizontal" type="ranges" bufferstyle="Default" line0="1-5"/></model>)",
                      R"(<modelGroup name="Outer" models="Inner,B"/>
<modelGroup name="Inner" models="C/h,B"/>
<modelGroup name="Plain" models="B,C"/>
<modelGroup name="Grid" models="B,C" layout="grid"/>)"));
    FixFileReset reset;
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(dir.path.string()));
    for (const auto& name : { "Outer", "Inner", "Plain", "Grid" }) {
        INFO(name);
        auto* g = dynamic_cast<ModelGroup*>(ctx.GetModel(name));
        REQUIRE(g != nullptr);
        CHECK_FALSE(g->CheckForChanges());
        CHECK(g->GetRebuildCount() == 1);

        // The one build gave what another gives now.
        const uint32_t nodes = g->GetBuiltNodeCount();
        const auto channels = g->GetChannelRanges();
        const int wi = g->GetDefaultBufferWi();
        const int ht = g->GetDefaultBufferHt();
        g->RebuildBuffers();
        CHECK(g->GetBuiltNodeCount() == nodes);
        CHECK(g->GetChannelRanges() == channels);
        CHECK(g->GetDefaultBufferWi() == wi);
        CHECK(g->GetDefaultBufferHt() == ht);
    }
    CHECK(ctx.GetModel("Inner")->GetBuiltNodeCount() == 15);
    CHECK(ctx.GetModel("Outer")->GetBuiltNodeCount() == 25);
}

TEST_CASE("A grid group made while the show is open is sized like one loaded with it", "[models][showfolder][group]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    dir.Write("xlights_rgbeffects.xml",
              ShowXml(R"(<model name="A" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="10"/>)",
                      R"(<modelGroup name="Loaded" models="A" layout="grid"/><modelGroup name="Minimal" models="A"/>)"));
    FixFileReset reset;
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(dir.path.string()));
    Model* loaded = ctx.GetModel("Loaded");
    REQUIRE(loaded != nullptr);
    // The grid covers the whole preview, not just the model.
    CHECK(loaded->GetDefaultBufferHt() > ctx.GetModel("Minimal")->GetDefaultBufferHt());

    pugi::xml_document doc;
    REQUIRE(doc.load_string(R"(<modelGroup name="Made" models="A" layout="grid"/>)"));
    Model* made = ctx.AllModels.createAndAddModel(doc.first_child(), ctx.AllModels.GetPreviewWidth(), ctx.AllModels.GetPreviewHeight());
    REQUIRE(made != nullptr);
    CHECK(made->GetDefaultBufferWi() == loaded->GetDefaultBufferWi());
    CHECK(made->GetDefaultBufferHt() == loaded->GetDefaultBufferHt());
}

TEST_CASE("A model group record that builds another kind of model is skipped", "[models][showfolder][group]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    dir.Write("xlights_rgbeffects.xml",
              ShowXml(R"(<model name="A" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="10"/>)",
                      R"(<modelGroup name="Bad" models="A" DisplayAs="Arches"/><modelGroup name="Good" models="A"/>)"));
    FixFileReset reset;
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(dir.path.string()));
    CHECK(ctx.GetModel("Bad") == nullptr);
    CHECK(ctx.GetModel("Good") != nullptr);
}

TEST_CASE("A group with the name of a model doesn't replace it", "[models][showfolder][group]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    dir.Write("xlights_rgbeffects.xml",
              ShowXml(R"(<model name="A" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="10"/>
<model name="Tree" DisplayAs="Single Line" StartChannel="31" NumStrings="1" NodesPerString="7"/>)",
                      R"(<modelGroup name="Tree" models="A"/><modelGroup name="G" models="Tree"/>)"));
    FixFileReset reset;
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(dir.path.string()));
    Model* tree = ctx.GetModel("Tree");
    REQUIRE(tree != nullptr);
    CHECK(tree->GetDisplayAs() == DisplayAsType::SingleLine);
    REQUIRE(ctx.GetModel("G") != nullptr);
    CHECK(ctx.GetModel("G")->GetBuiltNodeCount() == 7);
}

TEST_CASE("A group that can't be read doesn't stop the rest from loading", "[models][showfolder][group]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    // The factory throws for an empty DisplayAs. BadLate is only read once Late is, and the groups
    // containing the bad ones still load with their other members.
    dir.Write("xlights_rgbeffects.xml",
              ShowXml(R"(<model name="A" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="10"/>)",
                      R"(<modelGroup name="Bad" models="A" DisplayAs=""/>
<modelGroup name="HasBad" models="A,Bad"/>
<modelGroup name="HasBadLate" models="A,BadLate"/>
<modelGroup name="BadLate" models="Late" DisplayAs=""/>
<modelGroup name="Late" models="Last"/>
<modelGroup name="Last" models="A"/>)"));
    FixFileReset reset;
    HeadlessRenderContext ctx;
    bool loaded = false;
    REQUIRE_NOTHROW(loaded = ctx.LoadShowFolder(dir.path.string()));
    REQUIRE(loaded);
    CHECK(ctx.GetModel("Bad") == nullptr);
    CHECK(ctx.GetModel("BadLate") == nullptr);
    for (const auto& name : { "HasBad", "HasBadLate", "Late", "Last" }) {
        INFO(name);
        REQUIRE(ctx.GetModel(name) != nullptr);
        CHECK(ctx.GetModel(name)->GetBuiltNodeCount() == 10);
    }
}

TEST_CASE("Groups follow the preview size", "[models][showfolder][group]") {
    TempDir dir;
    dir.Write("xlights_networks.xml", kNetworks);
    dir.Write("xlights_rgbeffects.xml",
              ShowXml(R"(<model name="A" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="10"/>)",
                      R"(<modelGroup name="Grid" models="A" layout="grid"/><modelGroup name="Minimal" models="A"/>)"));
    FixFileReset reset;
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(dir.path.string()));
    auto* grid = dynamic_cast<ModelGroup*>(ctx.GetModel("Grid"));
    REQUIRE(grid != nullptr);

    // One made in code, as the layout tab does, and switched to the grid layout.
    auto* made = new ModelGroup(ctx.AllModels);
    made->SetName("Made");
    made->SetModels({ "A" });
    ctx.AllModels.AddModel(made);
    made->SetLayout("grid");
    made->RebuildBuffers();
    CHECK(made->GetDefaultBufferWi() == grid->GetDefaultBufferWi());
    CHECK(made->GetDefaultBufferHt() == grid->GetDefaultBufferHt());

    const int height = grid->GetDefaultBufferHt();
    const int w = ctx.AllModels.GetPreviewWidth();
    const int h = ctx.AllModels.GetPreviewHeight();
    CHECK_FALSE(ctx.AllModels.SetPreviewSize(w, h));
    CHECK_FALSE(grid->CheckForChanges());
    CHECK(ctx.AllModels.SetPreviewSize(w, h / 2));
    CHECK(grid->CheckForChanges());
    CHECK(made->CheckForChanges());
    CHECK(grid->GetDefaultBufferHt() < height);
    CHECK(made->GetDefaultBufferHt() == grid->GetDefaultBufferHt());
}
