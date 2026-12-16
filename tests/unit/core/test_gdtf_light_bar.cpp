// GDTF fixtures made of repeated cells (LED bars, blinders, moving bars):
// GeometryReferences and sibling pixel geometries spread a mode's channels
// over the cells, and such fixtures without pan import as DMX light bars.

#include <memory>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>
#include <spdlog/fmt/fmt.h>

#include "XmlSerializer/GdtfParser.h"
#include "models/DMX/DmxColorAbilityRGB.h"
#include "models/DMX/DmxLightBar.h"
#include "models/DMX/DmxMovingHead.h"
#include "models/DMX/DmxMovingHeadAdv.h"
#include "models/DMX/DmxPresetAbility.h"
#include "models/DMX/DmxShutterAbility.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "outputs/OutputManager.h"

using Catch::Approx;
using Role = DmxLightBar::Role;

namespace {

struct Gdtf {
    OutputManager om;
    ModelManager mm{ &om };
    pugi::xml_document doc;
    XmlSerialize::GdtfModelData data;
    bool cancelled = false;

    void Parse(const std::string& xml) {
        INFO(xml);
        REQUIRE(doc.load_string(xml.c_str()));
        REQUIRE(XmlSerialize::ParseGdtfDescriptionXml(doc, mm, nullptr, cancelled, data));
    }
    // The model the import makes; the caller owns it.
    Model* Convert() {
        Model* existing = mm.CreateDefaultModel("Custom", "1");
        REQUIRE(existing != nullptr);
        Model* m = XmlSerialize::CreateDmxModelFromGdtfData(existing, data, mm);
        REQUIRE(m != nullptr);
        m->Setup();
        return m;
    }
};

std::string Fixture(const std::string& geometries, const std::string& channels) {
    return "<GDTF DataVersion=\"1.1\"><FixtureType Name=\"Test\"><Geometries>" + geometries +
           "</Geometries><DMXModes><DMXMode Name=\"Std\" Geometry=\"Base\"><DMXChannels>" + channels +
           "</DMXChannels></DMXMode></DMXModes></FixtureType></GDTF>";
}

std::string At(float x, float y) {
    return fmt::format("{{1,0,0,{}}}{{0,1,0,{}}}{{0,0,1,0}}{{0,0,0,1}}", x, y);
}

std::string Ref(const std::string& name, const std::string& geometry, int dmxOffset, float x, float y = 0.0f) {
    return "<GeometryReference Name=\"" + name + "\" Geometry=\"" + geometry + "\" Position=\"" + At(x, y) +
           "\"><Break DMXBreak=\"1\" DMXOffset=\"" + std::to_string(dmxOffset) + "\"/></GeometryReference>";
}

std::string Chan(const std::string& offset, const std::string& geometry, const std::string& attribute, const std::string& functions = "",
                 const std::string& extra = "") {
    return "<DMXChannel DMXBreak=\"1\" Offset=\"" + offset + "\" Geometry=\"" + geometry + "\" " + extra + "><LogicalChannel Attribute=\"" +
           attribute + "\">" + functions + "</LogicalChannel></DMXChannel>";
}

// An 8-pixel RGBW bar: 16 bit dimmer and a shutter, the pixels (written
// once for the Pixel geometry and repeated by references), and a control
// channel that rests at 200.
std::string EightPixelBar(bool reversed = false) {
    std::string refs;
    for (int i = 0; i < 8; ++i) {
        const float x = -0.35f + 0.1f * (float)i;
        refs += Ref("Pixel " + std::to_string(i + 1), "Pixel", 4 + 4 * i, reversed ? -x : x);
    }
    const std::string geometries = "<Geometry Name=\"Base\">" + refs + "</Geometry><Geometry Name=\"Pixel\"><Beam Name=\"PixelBeam\"/></Geometry>";
    const std::string shutter = "<ChannelFunction Attribute=\"Shutter1\" Name=\"Open\" DMXFrom=\"0/1\"/>"
                                "<ChannelFunction Attribute=\"Shutter1Strobe\" Name=\"Strobe\" DMXFrom=\"10/1\" PhysicalFrom=\"1\" PhysicalTo=\"25\"/>";
    return Fixture(geometries,
                   Chan("1,2", "Base", "Dimmer") + Chan("3", "Base", "Shutter1", shutter) +
                       "<DMXChannel DMXBreak=\"Overwrite\" Offset=\"1\" Geometry=\"Pixel\"><LogicalChannel Attribute=\"ColorAdd_R\"/></DMXChannel>"
                       "<DMXChannel DMXBreak=\"Overwrite\" Offset=\"2\" Geometry=\"Pixel\"><LogicalChannel Attribute=\"ColorAdd_G\"/></DMXChannel>"
                       "<DMXChannel DMXBreak=\"Overwrite\" Offset=\"3\" Geometry=\"Pixel\"><LogicalChannel Attribute=\"ColorAdd_B\"/></DMXChannel>"
                       "<DMXChannel DMXBreak=\"Overwrite\" Offset=\"4\" Geometry=\"PixelBeam\"><LogicalChannel Attribute=\"ColorAdd_W\"/></DMXChannel>" +
                       Chan("36", "Base", "Control", "<ChannelFunction Name=\"Ctl\" Default=\"200/1\"/>"));
}

} // namespace

TEST_CASE("GDTF geometry references spread a mode's channels over the cells", "[models2][gdtf][lightbar]") {
    Gdtf g;
    g.Parse(EightPixelBar());
    REQUIRE(g.data.cells.size() == 8);
    CHECK(g.data.cells[0].name == "Pixel 1");
    CHECK(g.data.cells[0].dmxOffset == 4);
    CHECK(g.data.cells[0].hasPosition);
    CHECK(g.data.cells[0].x == Approx(-0.35f));
    CHECK(g.data.cells[7].dmxOffset == 32);
    CHECK(g.data.totalChannels == 36);
    CHECK(g.data.channels.size() == 3 + 8 * 4);
    int reds = 0;
    for (const auto& ch : g.data.channels) {
        if (ch.attribute == "ColorAdd_R") {
            CHECK(ch.channelStart == 4 + 4 * ch.cell);
            ++reds;
        }
        if (ch.attribute == "ColorAdd_W") { // written for a geometry inside Pixel
            CHECK(ch.channelStart == 7 + 4 * ch.cell);
        }
        if (ch.attribute == "Control") {
            CHECK(ch.cell == -1);
            CHECK(ch.defaultValue == 200);
        }
    }
    CHECK(reds == 8);
}

TEST_CASE("A GDTF pixel bar imports as a light bar", "[models2][gdtf][lightbar]") {
    Gdtf g;
    g.Parse(EightPixelBar());
    std::unique_ptr<Model> m(g.Convert());
    auto* lb = dynamic_cast<DmxLightBar*>(m.get());
    REQUIRE(lb != nullptr);
    CHECK(lb->GetChannelsBefore() == "DFS");
    CHECK(lb->GetCellChannels() == "RGBW");
    CHECK(lb->GetChannelsAfter() == "-");
    CHECK(lb->GetCellLayout() == DmxLightBar::CellLayout::PerCell);
    CHECK(lb->GetColumns() == 8);
    CHECK(lb->GetRows() == 1);
    CHECK(lb->GetStartCorner() == DmxLightBar::StartCorner::TopLeft);
    CHECK(lb->GetDmxChannelCount() == 36);
    CHECK(lb->GetNodeCount() == 36);
    // RGBW cells: a White submodel, made when the cells were set
    REQUIRE(lb->GetNumSubModels() == 1);
    CHECK(lb->GetSubModel("White") != nullptr);
    CHECK(lb->GetDescription() == "Mode: Std");
    // The shutter's functions are its ranges.
    const auto& ranges = lb->GetShutterAbility()->GetRanges();
    REQUIRE(ranges.size() == 2);
    CHECK(ranges[0].type == (int)DmxShutterAbility::RangeType::Open);
    CHECK(ranges[1].type == (int)DmxShutterAbility::RangeType::Strobe);
    CHECK(ranges[1].phys_to == Approx(25.0f));
    CHECK(lb->GetShutterAbility()->GetShutterChannel() == 3);
    // The control channel is held where the fixture rests.
    REQUIRE(lb->GetPresetAbility()->GetPresetsCount() == 1);
    CHECK(lb->GetPresetAbility()->GetPresetSettings()[0].DMXChannel == 36);
    CHECK(lb->GetPresetAbility()->GetPresetSettings()[0].DMXValue == 200);
    // The light bar's names, and the GDTF attribute where it has none.
    const std::string names = m->GetNodeNames();
    CHECK(names.rfind("Dimmer,Dimmer Fine,Shutter,Cell 1 Red,Cell 1 Green,Cell 1 Blue,Cell 1 White,Cell 2 Red,", 0) == 0);
    CHECK(names.size() > 8);
    CHECK(names.substr(names.size() - 8) == ",Control");
}

TEST_CASE("GDTF cell positions set the light bar's start corner and grid", "[models2][gdtf][lightbar]") {
    SECTION("cell 1 on the right") {
        Gdtf g;
        g.Parse(EightPixelBar(true));
        std::unique_ptr<Model> m(g.Convert());
        auto* lb = dynamic_cast<DmxLightBar*>(m.get());
        REQUIRE(lb != nullptr);
        CHECK(lb->GetStartCorner() == DmxLightBar::StartCorner::TopRight);
    }
    SECTION("a 2x2 blinder of sibling pixel geometries, snaking") {
        // No references: each cell is its own geometry with the same channels.
        std::string geometries = "<Geometry Name=\"Base\">"
                                 "<Geometry Name=\"Cell 1\" Position=\"" + At(-0.1f, 0.1f) + "\"/>"
                                 "<Geometry Name=\"Cell 2\" Position=\"" + At(0.1f, 0.1f) + "\"/>"
                                 "<Geometry Name=\"Cell 3\" Position=\"" + At(0.1f, -0.1f) + "\"/>"
                                 "<Geometry Name=\"Cell 4\" Position=\"" + At(-0.1f, -0.1f) + "\"/></Geometry>";
        std::string channels;
        for (int i = 0; i < 4; ++i) {
            channels += Chan(std::to_string(i + 1), "Cell " + std::to_string(i + 1), "ColorAdd_W");
        }
        Gdtf g;
        g.Parse(Fixture(geometries, channels));
        REQUIRE(g.data.cells.size() == 4);
        std::unique_ptr<Model> m(g.Convert());
        auto* lb = dynamic_cast<DmxLightBar*>(m.get());
        REQUIRE(lb != nullptr);
        CHECK(lb->GetColumns() == 2);
        CHECK(lb->GetRows() == 2);
        CHECK(lb->GetCellChannels() == "W");
        CHECK(lb->GetStartCorner() == DmxLightBar::StartCorner::TopLeft);
        CHECK(lb->GetZigZag());
        CHECK(lb->GetDmxChannelCount() == 4);
    }
}

TEST_CASE("GDTF cells grouped by colour import as a grouped light bar", "[models2][gdtf][lightbar]") {
    // Four cells; every cell's red, then every cell's green, then blue.
    std::string refs;
    for (int i = 0; i < 4; ++i) {
        refs += Ref("P" + std::to_string(i + 1), "Pixel", 1 + i, 0.1f * (float)i);
    }
    Gdtf g;
    g.Parse(Fixture("<Geometry Name=\"Base\">" + refs + "</Geometry><Geometry Name=\"Pixel\"/>",
                    Chan("1", "Pixel", "ColorAdd_R") + Chan("5", "Pixel", "ColorAdd_G") + Chan("9", "Pixel", "ColorAdd_B") +
                        Chan("13", "Base", "Dimmer")));
    CHECK(g.data.totalChannels == 13);
    std::unique_ptr<Model> m(g.Convert());
    auto* lb = dynamic_cast<DmxLightBar*>(m.get());
    REQUIRE(lb != nullptr);
    CHECK(lb->GetCellLayout() == DmxLightBar::CellLayout::Grouped);
    CHECK(lb->GetCellChannels() == "RGB");
    CHECK(lb->GetChannelsAfter() == "D");
    CHECK(lb->GetCellChannel(1, 0) == 1); // cell 2 red is channel 2
    CHECK(lb->GetCellChannel(1, 1) == 5); // cell 2 green is channel 6
}

TEST_CASE("A GDTF moving bar keeps its tilt, zoom and fine bytes", "[models2][gdtf][lightbar][tilt]") {
    std::string refs;
    for (int i = 0; i < 4; ++i) {
        refs += Ref("P" + std::to_string(i + 1), "Pixel", 5 + 5 * i, 0.1f * (float)i);
    }
    Gdtf g;
    g.Parse(Fixture("<Geometry Name=\"Base\">" + refs + "</Geometry><Geometry Name=\"Pixel\"/>",
                    Chan("1,2", "Base", "Tilt", "<ChannelFunction Attribute=\"Tilt\" Name=\"Tilt\" PhysicalFrom=\"-110\" PhysicalTo=\"110\"/>") +
                        Chan("3", "Base", "Zoom", "<ChannelFunction Attribute=\"Zoom\" Name=\"Zoom\" PhysicalFrom=\"5\" PhysicalTo=\"40\"/>") +
                        Chan("4", "Base", "Dimmer") + Chan("1", "Pixel", "ColorAdd_R") + Chan("2", "Pixel", "ColorAdd_G") +
                        Chan("3", "Pixel", "ColorAdd_B") + Chan("4,5", "Pixel", "Tilt")));
    std::unique_ptr<Model> m(g.Convert());
    auto* lb = dynamic_cast<DmxLightBar*>(m.get());
    REQUIRE(lb != nullptr);
    CHECK(lb->GetChannelsBefore() == "TFZD");
    CHECK(lb->GetCellChannels() == "RGBTF");
    CHECK(lb->GetTiltRange() == 220);
    CHECK(lb->GetZoomAt0() == 5);
    CHECK(lb->GetZoomAt255() == 40);
    CHECK(lb->HasTilt());
    CHECK(lb->HasCellTilt());
    CHECK(lb->GetFixtureChannel(Role::TiltFine) == 1);
}

TEST_CASE("GDTF cells that don't fit a light bar fall back to a moving head", "[models2][gdtf][lightbar]") {
    // Cells two channels apart but three channels long overlap: no layout fits.
    std::string refs;
    for (int i = 0; i < 3; ++i) {
        refs += Ref("P" + std::to_string(i + 1), "Pixel", 1 + 3 * i + (i == 2 ? 1 : 0), 0.1f * (float)i);
    }
    Gdtf g;
    g.Parse(Fixture("<Geometry Name=\"Base\">" + refs + "</Geometry><Geometry Name=\"Pixel\"/>",
                    Chan("1", "Pixel", "ColorAdd_R") + Chan("2", "Pixel", "ColorAdd_G") + Chan("3", "Pixel", "ColorAdd_B")));
    REQUIRE(g.data.cells.size() == 3);
    std::unique_ptr<Model> m(g.Convert());
    CHECK(dynamic_cast<DmxLightBar*>(m.get()) == nullptr);
    CHECK(dynamic_cast<DmxMovingHead*>(m.get()) != nullptr);
    // The cells' channels are still named by cell.
    CHECK(m->GetNodeNames().find("P3 ColorAdd_R") != std::string::npos);
}

TEST_CASE("A GDTF moving head with pixel cells maps the cells at their own addresses", "[models2][gdtf][lightbar]") {
    // Pan and tilt first, then two RGB pixels the mode writes once for Pixel.
    Gdtf g;
    g.Parse(Fixture("<Geometry Name=\"Base\">" + Ref("P1", "Pixel", 5, 0.0f) + Ref("P2", "Pixel", 8, 0.1f) + "</Geometry><Geometry Name=\"Pixel\"/>",
                    Chan("1,2", "Base", "Pan") + Chan("3,4", "Base", "Tilt") + Chan("1", "Pixel", "ColorAdd_R") + Chan("2", "Pixel", "ColorAdd_G") +
                        Chan("3", "Pixel", "ColorAdd_B")));
    CHECK(g.data.totalChannels == 10);
    std::unique_ptr<Model> m(g.Convert());
    auto* adv = dynamic_cast<DmxMovingHeadAdv*>(m.get());
    REQUIRE(adv != nullptr);
    CHECK(adv->GetDmxChannelCount() == 10);
    // The head's colour is the first pixel's, not channels 1-3 (pan and tilt).
    auto* rgb = dynamic_cast<DmxColorAbilityRGB*>(adv->GetColorAbility());
    REQUIRE(rgb != nullptr);
    CHECK(rgb->GetRedChannel() == 5);
    CHECK(rgb->GetGreenChannel() == 6);
    CHECK(rgb->GetBlueChannel() == 7);
}

TEST_CASE("GDTF Position matrices give the translation", "[models2][gdtf]") {
    float x = 0.0f;
    float y = 0.0f;
    REQUIRE(XmlSerialize::PositionOffset("{1,0,0,0.25}{0,1,0,-0.5}{0,0,1,3}{0,0,0,1}", x, y));
    CHECK(x == Approx(0.25f));
    CHECK(y == Approx(-0.5f));
    // translation in the last row
    REQUIRE(XmlSerialize::PositionOffset("{1,0,0,0}{0,1,0,0}{0,0,1,0}{0.4,0.2,0,1}", x, y));
    CHECK(x == Approx(0.4f));
    CHECK(y == Approx(0.2f));
    CHECK_FALSE(XmlSerialize::PositionOffset("", x, y));
    CHECK_FALSE(XmlSerialize::PositionOffset("{1,0,0}{0,1,0}{0,0,1}", x, y));
}
