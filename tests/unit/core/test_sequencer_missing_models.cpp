#include <algorithm>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "models/Model.h"
#include "models/ModelManager.h"
#include "render/HeadlessRenderContext.h"
#include "support/TempDir.h"
#include "utils/FileUtils.h"

// ScanForMissingModels feeds the "N models are not in your layout, import
// instead?" prompt when a sequence is opened.

namespace {

struct FixFileReset {
    ~FixFileReset() {
        FileUtils::SetFixFileShowDir("");
        FileUtils::SetFixFileDirectories({});
        FileUtils::ClearNonExistentFiles();
    }
};

std::string Rgb(const std::vector<std::string>& models) {
    std::string s = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb>\n<models>\n";
    int start = 1;
    for (const auto& m : models) {
        s += "<model name=\"" + m + "\" DisplayAs=\"Single Line\" StartChannel=\"" + std::to_string(start) +
             "\" NumStrings=\"1\" NodesPerString=\"10\" StringType=\"RGB Nodes\"/>\n";
        start += 30;
    }
    s += "</models>\n<modelGroups/>\n</xrgb>\n";
    return s;
}

std::string Xsq(const std::vector<std::string>& rows) {
    std::string display, effects;
    for (const auto& r : rows) {
        display += "<Element collapsed=\"0\" type=\"model\" name=\"" + r + "\" visible=\"1\"/>";
        effects += "<Element type=\"model\" name=\"" + r + "\"><EffectLayer><Effect ref=\"0\" name=\"On\" startTime=\"0\" endTime=\"500\" palette=\"0\"/></EffectLayer></Element>";
    }
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xsequence BaseChannel=\"0\" ChanCtrlBasic=\"0\" ChanCtrlColor=\"0\" FixedPointTiming=\"1\" ModelBlending=\"true\">"
           "<head><version>2026.20</version><mediaFile></mediaFile><sequenceTiming>50 ms</sequenceTiming><sequenceType>Animation</sequenceType><sequenceDuration>0.500</sequenceDuration></head>"
           "<DisplayElements>" + display + "</DisplayElements>"
           "<EffectDB><Effect>E_TEXTCTRL_Eff_On_Start=100</Effect></EffectDB><ColorPalettes><ColorPalette>C_BUTTON_Palette1=#FFFFFF,C_CHECKBOX_Palette1=1</ColorPalette></ColorPalettes>"
           "<ElementEffects>" + effects + "</ElementEffects></xsequence>";
}

struct OpenedShow {
    TempDir dir;
    FixFileReset reset;
    HeadlessRenderContext ctx;

    OpenedShow(const std::vector<std::string>& models, const std::vector<std::string>& rows) {
        dir.Write("xlights_networks.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Networks/>\n");
        dir.Write("xlights_rgbeffects.xml", Rgb(models));
        REQUIRE(ctx.LoadShowFolder(dir.path.string()));
        REQUIRE(ctx.OpenSequence(dir.Write("seq.xsq", Xsq(rows))));
    }

    Model* M(const std::string& name) {
        Model* m = ctx.AllModels.GetModel(name);
        REQUIRE(m != nullptr);
        return m;
    }
};

} // namespace

TEST_CASE("ScanForMissingModels counts missing models that no model aliases", "[sequence]") {
    OpenedShow s({ "Tree", "Star" }, { "Tree", "Gone 1", "Gone 2" });
    auto missing = s.ctx.ScanForMissingModels().missing;
    std::sort(missing.begin(), missing.end());
    CHECK(missing == std::vector<std::string>{ "Gone 1(1)", "Gone 2(1)" });
}

TEST_CASE("ScanForMissingModels skips a missing model an oldname alias renames", "[sequence]") {
    OpenedShow s({ "Tree", "Star" }, { "Tree", "Gone 1", "Gone 2" });
    REQUIRE(s.M("Star")->AddAlias("oldname:Gone 1"));
    CHECK(s.ctx.ScanForMissingModels().missing == std::vector<std::string>{ "Gone 2(1)" });
}

TEST_CASE("ScanForMissingModels counts a missing model once when several models alias it", "[sequence]") {
    OpenedShow s({ "Tree", "Star" }, { "Gone 1" });
    REQUIRE(s.M("Tree")->AddAlias("Gone 1"));
    REQUIRE(s.M("Star")->AddAlias("Gone 1"));
    CHECK(s.ctx.ScanForMissingModels().missing == std::vector<std::string>{ "Gone 1(1)" });
}
