// DMX light bars (LED bars, blinders, strobe bars, moving bars): the channel
// map, where the cells sit, what pixel effects and the DMX effect write, model
// groups, the preview's cell light, tilt and zoom, saving, and the checks.

#include <algorithm>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <glm/glm.hpp>
#include <pugixml.hpp>

#include "XmlSerializer/XmlSerializer.h"
#include "diagnostics/CheckSequenceReport.h"
#include "diagnostics/SequenceChecker.h"
#include "models/DMX/DmxBeamAbility.h"
#include "models/DMX/DmxLightBar.h"
#include "models/DMX/DmxPresetAbility.h"
#include "models/DMX/DmxShutterAbility.h"
#include "render/SequenceData.h"
#include "render/SequenceElements.h"
#include "test_dmx2_support.h"
#include "test_render_common.h"

using Catch::Approx;
using Role = DmxLightBar::Role;

namespace {

constexpr int kFrame = 10; // inside a 0-1000 ms effect

std::string Serialize(const Model* m) {
    pugi::xml_document doc;
    XmlSerializingVisitor v(&doc);
    m->Accept(v);
    std::ostringstream os;
    doc.save(os, "", pugi::format_raw);
    return os.str();
}

std::string BarXml(const std::string& name, int start, const std::string& attrs) {
    return "<model name=\"" + name + "\" DisplayAs=\"DmxLightBar\" StartChannel=\"" + std::to_string(start) +
           "\" StringType=\"Single Color White\" " + attrs + "/>";
}

renderhelp::ShowSpec OneEffect(const std::string& models, const std::string& model, const std::string& effect,
                               const std::string& palette, const std::string& settings) {
    renderhelp::ShowSpec s;
    s.durationMs = 1500; // the last frames come after the effect
    s.models = models;
    s.modelElements = { model };
    s.effects = { renderhelp::Eff(model, 0, effect, 0, 1000, palette, settings) };
    return s;
}

} // namespace

TEST_CASE("Light bar channel map", "[dmx][lightbar]") {
    dmx2::Show show;
    auto* lb = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar",
        "LightBarColumns=\"4\" LightBarRows=\"1\" LightBarCellChannels=\"RGBW\" LightBarChannelsBefore=\"DS\" LightBarChannelsAfter=\"-\"")));
    CHECK(lb->IsDMXModel());
    CHECK(lb->GetNumCells() == 4);
    CHECK(lb->ComputeChannelCount() == 2 + 4 * 4 + 1);
    CHECK(lb->GetDmxChannelCount() == 19);
    CHECK(lb->GetNodeCount() == 19);
    CHECK(lb->GetFixtureChannel(Role::Dimmer) == 0);
    CHECK(lb->GetFixtureChannel(Role::Shutter) == 1);
    CHECK(lb->GetFixtureChannel(Role::DimmerFine) == -1);
    CHECK(lb->GetFixtureChannel(Role::Unused) == 18);
    // The shutter ability follows the S channel (1-based).
    CHECK(lb->GetShutterAbility()->GetShutterChannel() == 2);

    // Per cell: RGBW RGBW ...
    CHECK(lb->GetCellChannel(0, 0) == 2);
    CHECK(lb->GetCellChannel(0, 3) == 5);
    CHECK(lb->GetCellChannel(1, 0) == 6);
    CHECK(lb->GetCellChannel(3, 3) == 17);
    CHECK(lb->GetCellChannel(4, 0) == -1);
    CHECK(lb->GetCellChannel(0, 4) == -1);

    const auto names = lb->GenerateNodeNames();
    REQUIRE(names.size() == 19);
    CHECK(names[0] == "Dimmer");
    CHECK(names[1] == "Shutter");
    CHECK(names[2] == "Cell 1 Red");
    CHECK(names[5] == "Cell 1 White");
    CHECK(names[6] == "Cell 2 Red");
    CHECK(names[18].empty());

    // Grouped: every cell's red, then every cell's green...
    lb->SetCellLayout(DmxLightBar::CellLayout::Grouped);
    CHECK(lb->GetCellChannel(0, 0) == 2);
    CHECK(lb->GetCellChannel(1, 0) == 3);
    CHECK(lb->GetCellChannel(0, 1) == 6);
    CHECK(lb->GetCellChannel(3, 3) == 17);
    const auto info = lb->GetChannelInfo();
    REQUIRE(info.size() == 19);
    CHECK(info[3].cell == 1);
    CHECK(info[3].role == Role::Red);
    CHECK(info[6].cell == 0);
    CHECK(info[6].role == Role::Green);
    CHECK(info[18].cell == -1);

    // A fixture-wide dimmer after the cells, with its fine byte.
    lb->SetChannelsBefore("");
    lb->SetChannelsAfter("DF");
    CHECK(lb->ComputeChannelCount() == 18);
    CHECK(lb->GetFixtureChannel(Role::Dimmer) == 16);
    CHECK(lb->GetFixtureChannel(Role::DimmerFine) == 17);
    CHECK(lb->GetFixtureChannel(Role::Shutter) == -1);
    CHECK(lb->GetCellChannel(0, 0) == 0);
}

TEST_CASE("Light bar channel letters are cleaned up", "[dmx][lightbar]") {
    CHECK(DmxLightBar::NormalizeCellChannels("rgbw") == "RGBW");
    CHECK(DmxLightBar::NormalizeCellChannels("R G B, x") == "RGB");
    CHECK(DmxLightBar::NormalizeCellChannels("") == "RGB");
    CHECK(DmxLightBar::NormalizeCellChannels("xyq") == "RGB");
    CHECK(DmxLightBar::NormalizeCellChannels("d-rgbwaus") == "D-RGBWAUS");
    CHECK(DmxLightBar::NormalizeCellChannels(std::string(100, 'R')).size() == (size_t)DmxLightBar::kMaxLetters);
    CHECK(DmxLightBar::NormalizeFixtureChannels("dfs-rgb") == "DFS-");
    CHECK(DmxLightBar::NormalizeCellChannels("rgbtfzf") == "RGBTFZF");
    CHECK(DmxLightBar::NormalizeFixtureChannels("tfzfdx") == "TFZFD");
    CHECK(DmxLightBar::NormalizeFixtureChannels("") == "");
}

TEST_CASE("Light bar cells are placed from the start corner", "[dmx][lightbar]") {
    dmx2::Show show;
    auto* lb = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar", "LightBarColumns=\"3\" LightBarRows=\"2\"")));
    auto pos = [&](int cell) {
        int c = 0;
        int r = 0;
        lb->GetCellPosition(cell, c, r);
        return std::make_pair(c, r);
    };
    // Top left, reading order; row 0 is the bottom of the buffer.
    CHECK(pos(0) == std::make_pair(0, 1));
    CHECK(pos(2) == std::make_pair(2, 1));
    CHECK(pos(3) == std::make_pair(0, 0));
    lb->SetZigZag(true);
    CHECK(pos(3) == std::make_pair(2, 0));
    CHECK(pos(5) == std::make_pair(0, 0));
    lb->SetZigZag(false);
    lb->SetStartCorner(DmxLightBar::StartCorner::BottomRight);
    CHECK(pos(0) == std::make_pair(2, 0));
    CHECK(pos(5) == std::make_pair(0, 1));
    float x = 0.0f;
    float y = 0.0f;
    lb->GetCellCenter(0, x, y);
    CHECK(x == Approx(1.0f / 3.0f));
    CHECK(y == Approx(-0.25f));

    // The Default buffer is the grid of cells; every channel of a cell
    // shares its pixel.
    lb->SetStartCorner(DmxLightBar::StartCorner::TopLeft);
    lb->SetCellChannels("RGB");
    lb->SetChannelsBefore("D");
    lb->Setup();
    int w = 0;
    int h = 0;
    lb->GetBufferSize("Default", "2D", "None", w, h, 0);
    CHECK(w == 3);
    CHECK(h == 2);
    std::vector<NodeBaseClassPtr> nodes;
    lb->InitRenderBufferNodes("Default", "2D", "None", nodes, w, h, 0);
    REQUIRE(nodes.size() == 19);
    CHECK(nodes[1]->Coords[0].bufX == 0);
    CHECK(nodes[1]->Coords[0].bufY == 1);
    CHECK(nodes[3]->Coords[0].bufY == 1);
    CHECK(nodes[10]->Coords[0].bufX == 0); // cell 4 red: row below
    CHECK(nodes[10]->Coords[0].bufY == 0);

    lb->GetBufferSize("Single Line", "2D", "None", w, h, 0);
    CHECK(w == 6);
    CHECK(h == 1);
    lb->GetBufferSize("As Pixel", "2D", "None", w, h, 0);
    CHECK(w == 1);
    CHECK(h == 1);
    lb->GetBufferSize("DMX Channels", "2D", "None", w, h, 0);
    CHECK(w == 19);
    CHECK(h == 1);
    CHECK_FALSE(lb->IsDmxBufferStyle("Default"));
    CHECK(lb->IsDmxBufferStyle("DMX Channels"));
    CHECK(lb->GetDmxEffectBufferStyle() == "DMX Channels");
    CHECK(lb->GetGroupHeadCount() == 6);
}

TEST_CASE("Pixel effects drive light bar cells and hold the dimmer and shutter open", "[dmx][lightbar][render]") {
    // Open at 200 so the held value can't be mistaken for an unwritten 0.
    const std::string shutter = "DmxShutterRangeType0=\"Closed\" DmxShutterRangeMin0=\"0\" DmxShutterRangeMax0=\"199\" "
                                "DmxShutterRangeType1=\"Open\" DmxShutterRangeMin1=\"200\" DmxShutterRangeMax1=\"255\" ";
    auto run = [&](const std::string& attrs, const std::string& color, const std::string& settings = "") {
        return renderhelp::Render(OneEffect(BarXml("B", 1, "LightBarColumns=\"2\" LightBarCellChannels=\"RGBW\" LightBarChannelsBefore=\"DS\" "
                                                       "LightBarChannelsAfter=\"-\" DmxPresetChannel0=\"11\" DmxPresetValue0=\"77\" DmxPresetDesc0=\"Mode\" " +
                                                       shutter + attrs),
                                            "B", "On", renderhelp::Pal(color), settings));
    };
    // Mix (the default): white takes the common part out of red, green and blue.
    auto r = run("", "#FF8040");
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 0) == 255); // master dimmer held at Dimmer Level
    CHECK(r.at(kFrame, 1) == 200); // shutter held open
    for (int cell = 0; cell < 2; ++cell) {
        INFO("cell " << cell);
        const int base = 2 + cell * 4;
        CHECK(r.at(kFrame, base + 0) == 0xFF - 0x40);
        CHECK(r.at(kFrame, base + 1) == 0x80 - 0x40);
        CHECK(r.at(kFrame, base + 2) == 0);
        CHECK(r.at(kFrame, base + 3) == 0x40);
    }
    CHECK(r.at(kFrame, 10) == 77); // the preset on the '-' channel
    // Nothing is held once the effect ends.
    CHECK(r.at(r.frames - 1, 0) == 0);
    CHECK(r.at(r.frames - 1, 2) == 0);

    r = run("LightBarWhiteMode=\"1\" LightBarDimmerLevel=\"180\"", "#FF8040");
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 0) == 180);
    CHECK(r.at(kFrame, 2) == 0xFF);
    CHECK(r.at(kFrame, 3) == 0x80);
    CHECK(r.at(kFrame, 4) == 0x40);
    CHECK(r.at(kFrame, 5) == 0x40);

    r = run("LightBarWhiteMode=\"2\"", "#FF8040");
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 2) == 0xFF);
    CHECK(r.at(kFrame, 5) == 0);

    // A white-only cell (a blinder) gets the pixel's brightness.
    r = renderhelp::Render(OneEffect(BarXml("W", 1, "LightBarColumns=\"2\" LightBarRows=\"2\" LightBarCellChannels=\"DW\""), "W", "On",
                                     renderhelp::Pal("#2060A0"), ""));
    REQUIRE(r.rendered);
    for (int cell = 0; cell < 4; ++cell) {
        INFO("cell " << cell);
        CHECK(r.at(kFrame, cell * 2) == 255); // cell dimmer held full
        CHECK(r.at(kFrame, cell * 2 + 1) == 0xA0);
    }
}

TEST_CASE("Each light bar cell gets its own pixel", "[dmx][lightbar][render]") {
    // A left-to-right sweep of Bars across a 4-cell bar lights different
    // cells differently; with every channel on one pixel they'd match.
    renderhelp::ShowSpec s = OneEffect(BarXml("B", 1, "LightBarColumns=\"4\" LightBarCellChannels=\"R\""), "B", "On",
                                       renderhelp::Pal("#FF0000"), "");
    s.effects = { renderhelp::Eff("B", 0, "Color Wash", 0, 1000, renderhelp::Pal("#000000", "#FF0000"),
                                  "E_CHECKBOX_ColorWash_HFade=1,E_CHECKBOX_ColorWash_VFade=0") };
    auto r = renderhelp::Render(s);
    REQUIRE(r.rendered);
    // A horizontal fade is darkest at the ends and brightest in the middle,
    // and mirror-symmetric.
    CHECK(r.at(kFrame, 0) == r.at(kFrame, 3));
    CHECK(r.at(kFrame, 1) == r.at(kFrame, 2));
    CHECK(r.at(kFrame, 0) != r.at(kFrame, 1));
}

TEST_CASE("The DMX effect writes a light bar's raw channels", "[dmx][lightbar][render]") {
    auto r = renderhelp::Render(OneEffect(BarXml("B", 1, "LightBarColumns=\"2\" LightBarCellChannels=\"RGB\" LightBarChannelsBefore=\"DS\""), "B", "DMX",
                                          renderhelp::Pal("#FFFFFF"),
                                          "E_SLIDER_DMX1=200,E_SLIDER_DMX2=50,E_SLIDER_DMX3=17,E_SLIDER_DMX4=0,E_SLIDER_DMX5=255,"
                                          "E_SLIDER_DMX6=3,E_SLIDER_DMX7=4,E_SLIDER_DMX8=5"));
    REQUIRE(r.rendered);
    // Exactly the slider values: not the held dimmer, not a cell colour.
    const int expected[] = { 200, 50, 17, 0, 255, 3, 4, 5 };
    for (int ch = 0; ch < 8; ++ch) {
        INFO("channel " << ch + 1);
        CHECK(r.at(kFrame, ch) == expected[ch]);
    }
}

TEST_CASE("Pixel effects on a group light every bar's cells", "[dmx][lightbar][render][group]") {
    renderhelp::ShowSpec s;
    s.models = BarXml("L", 1, "LightBarColumns=\"3\" LightBarCellChannels=\"RGB\" LightBarChannelsBefore=\"D\" WorldPosX=\"-100\"") +
               BarXml("R", 11, "LightBarColumns=\"2\" LightBarCellChannels=\"RGB\" WorldPosX=\"100\"");
    s.groups = R"(<modelGroup name="G" models="L,R" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "G" };
    for (const char* style : { "Default", "Per Preview", "Horizontal Per Model", "Single Line", "Per Model Default", "Per Model Per Preview" }) {
        INFO(style);
        s.effects = { renderhelp::Eff("G", 0, "On", 0, 1000, renderhelp::Pal("#204060"), std::string("B_CHOICE_BufferStyle=") + style) };
        auto r = renderhelp::Render(s);
        REQUIRE(r.rendered);
        CHECK(r.at(kFrame, 0) == 255); // L's dimmer held
        for (int cell = 0; cell < 3; ++cell) {
            CHECK(r.at(kFrame, 1 + cell * 3) == 0x20);
            CHECK(r.at(kFrame, 2 + cell * 3) == 0x40);
            CHECK(r.at(kFrame, 3 + cell * 3) == 0x60);
        }
        for (int cell = 0; cell < 2; ++cell) {
            CHECK(r.at(kFrame, 10 + cell * 3) == 0x20);
            CHECK(r.at(kFrame, 12 + cell * 3) == 0x60);
        }
    }
}

TEST_CASE("The preview's cell light follows the dimmers and strobes", "[dmx][lightbar][preview]") {
    dmx2::Show show;
    auto* lb = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar",
        "LightBarColumns=\"2\" LightBarCellChannels=\"DRGBS\" LightBarChannelsBefore=\"DFS\" "
        "DmxShutterRangeType0=\"Open\" DmxShutterRangeMin0=\"0\" DmxShutterRangeMax0=\"9\" "
        "DmxShutterRangeType1=\"Strobe\" DmxShutterRangeMin1=\"10\" DmxShutterRangeMax1=\"255\" DmxShutterRangeFrom1=\"1\" DmxShutterRangeTo1=\"20\"")));
    std::vector<int> ch(lb->ComputeChannelCount(), 0);
    auto value = [&](int c) { return c >= 0 && c < (int)ch.size() ? ch[c] : 0; };
    auto cell0 = [&](int k) { return lb->GetCellChannel(0, k); };
    ch[0] = 255;
    ch[1] = 255; // master dimmer at full (16 bit)
    ch[cell0(0)] = 255;
    ch[cell0(1)] = 200;
    ch[cell0(2)] = 100;
    xlColor c = lb->GetCellLight(0, value, 0, 0);
    CHECK((int)c.red == 200);
    CHECK((int)c.green == 100);
    CHECK((int)c.blue == 0);
    // The cell dimmer and the master dimmer scale it.
    ch[cell0(0)] = 128;
    c = lb->GetCellLight(0, value, 0, 0);
    CHECK((int)c.red == Approx(100).margin(1));
    ch[0] = 128;
    ch[1] = 0;
    c = lb->GetCellLight(0, value, 0, 0);
    CHECK((int)c.red == Approx(50).margin(1));
    // 0-9 open, then a strobe.
    ch[2] = 200;
    bool dark = false;
    bool lit = false;
    for (uint32_t ms = 0; ms < 2000; ms += 10) {
        const xlColor s = lb->GetCellLight(0, value, ms, 20);
        dark |= s.red == 0;
        lit |= s.red > 0;
    }
    CHECK(dark);
    CHECK(lit);
    // A cell's own strobe uses the same ranges.
    ch[2] = 0;
    ch[cell0(4)] = 200;
    dark = false;
    for (uint32_t ms = 0; ms < 2000; ms += 10) {
        dark |= lb->GetCellLight(0, value, ms, 20).red == 0;
    }
    CHECK(dark);
    // The other cell is unaffected.
    CHECK(lb->GetCellLight(1, value, 0, 0) == xlBLACK);

    // Amber and UV show as their colours; white as white.
    auto* aw = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar", "LightBarColumns=\"1\" LightBarCellChannels=\"WAU\"")));
    std::vector<int> v3 = { 0, 255, 0 };
    c = aw->GetCellLight(0, [&](int k) { return v3[k]; }, 0, 0);
    CHECK((int)c.red == 255);
    CHECK((int)c.green > 150);
    CHECK((int)c.blue == 0);
    v3 = { 100, 0, 0 };
    c = aw->GetCellLight(0, [&](int k) { return v3[k]; }, 0, 0);
    CHECK(c == xlColor(100, 100, 100));
}

TEST_CASE("The light bar preview draws a lens per cell in its light", "[dmx][lightbar][preview]") {
    dmx2::Show show;
    auto* lb = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar", "LightBarColumns=\"3\" LightBarCellChannels=\"RGB\"")));
    dmx2::Chan(lb, 1, 250); // cell 1 red
    dmx2::Chan(lb, 9, 240); // cell 3 blue
    dmx2::FakePreview p;
    dmx2::DrawEffect(lb, p);
    const auto& acc = static_cast<const dmx2::RecColorAcc&>(*p.solid.getAccumulator());
    // The housing (two triangles), 20 triangles per lens, then the outline.
    REQUIRE(acc.v.size() >= 6 + 3 * 60);
    auto lensColor = [&](int cell) { return acc.v[6 + cell * 60].c; };
    CHECK(lensColor(0).red == 250);
    CHECK(lensColor(2).blue == 240);
    CHECK(lensColor(1).red < 30); // unlit, drawn dim
    // Lenses sit at the cell centres.
    CHECK(acc.v[6].x == Approx(-1.0f / 3.0f));
    CHECK(acc.v[6 + 120].x == Approx(1.0f / 3.0f));
}

TEST_CASE("Light bar settings save and load", "[dmx][lightbar][xml]") {
    dmx2::Show show;
    auto* lb = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar", "")));
    lb->SetRows(3);
    lb->SetColumns(5);
    lb->SetCellChannels("DRGBWS");
    lb->SetChannelsBefore("DF");
    lb->SetChannelsAfter("S-");
    lb->SetCellLayout(DmxLightBar::CellLayout::Grouped);
    lb->SetStartCorner(DmxLightBar::StartCorner::BottomRight);
    lb->SetZigZag(true);
    lb->SetWhiteMode(DmxLightBar::WhiteMode::RGBOnly);
    lb->SetDimmerLevel(150);
    lb->SetMaxFlashRate(4);
    lb->GetBeamAbility()->SetBeamWidth(40.0f);
    DmxChannelRange open;
    open.type = (int)DmxShutterAbility::RangeType::Open;
    open.dmx_min = 0;
    open.dmx_max = 20;
    lb->GetShutterAbility()->SetRanges({ open });
    lb->Setup();
    const std::string xml = Serialize(lb);
    INFO(xml);
    auto* back = dmx2::As<DmxLightBar>(show.Add(xml));
    CHECK(back->GetColumns() == 5);
    CHECK(back->GetRows() == 3);
    CHECK(back->GetCellChannels() == "DRGBWS");
    CHECK(back->GetChannelsBefore() == "DF");
    CHECK(back->GetChannelsAfter() == "S-");
    CHECK(back->GetCellLayout() == DmxLightBar::CellLayout::Grouped);
    CHECK(back->GetStartCorner() == DmxLightBar::StartCorner::BottomRight);
    CHECK(back->GetZigZag());
    CHECK(back->GetWhiteMode() == DmxLightBar::WhiteMode::RGBOnly);
    CHECK(back->GetDimmerLevel() == 150);
    CHECK(back->GetMaxFlashRate() == 4);
    CHECK(back->GetBeamAbility()->GetBeamWidth() == Approx(40.0f));
    CHECK(back->ComputeChannelCount() == 2 + 15 * 6 + 2);
    CHECK(back->GetDmxChannelCount() == 94);
    CHECK(back->GetShutterAbility()->GetShutterChannel() == 93);
    REQUIRE(back->GetShutterAbility()->GetRanges().size() == 1);
    CHECK(back->GetShutterAbility()->GetRanges()[0].dmx_max == 20);

    // A new light bar is the default 8-cell RGB bar with a dimmer and strobe.
    std::unique_ptr<Model> d(show.mm.CreateDefaultModel("DmxLightBar", "1"));
    REQUIRE(d != nullptr);
    CHECK(d->GetChanCount() == 26);
    // with the usual LED bar shutter: open at the bottom, a strobe above
    const auto& ranges = static_cast<DmxLightBar*>(d.get())->GetShutterAbility()->GetRanges();
    REQUIRE(ranges.size() == 2);
    CHECK(ranges[0].type == (int)DmxShutterAbility::RangeType::Open);
    CHECK(ranges[1].type == (int)DmxShutterAbility::RangeType::Strobe);
    CHECK(static_cast<DmxLightBar*>(d.get())->GetPixelShutterValue() == 0);
    std::unique_ptr<Model> blinder(show.mm.CreateDefaultModel("DmxBlinder", "1"));
    REQUIRE(blinder != nullptr);
    CHECK(blinder->GetDisplayAs() == DisplayAsType::DmxLightBar);
    CHECK(static_cast<DmxLightBar*>(blinder.get())->GetNumCells() == 4);
    CHECK(blinder->GetChanCount() == 6);
}

TEST_CASE("Fixed channels past 255 keep their channel when saved", "[dmx][lightbar][xml][preset]") {
    dmx2::Show show;
    auto* lb = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar", "LightBarColumns=\"100\" LightBarCellChannels=\"RGB\" LightBarChannelsAfter=\"-\"")));
    REQUIRE(lb->GetDmxChannelCount() == 301);
    lb->GetPresetAbility()->AddPreset(301, 9, "Mode");
    auto* back = dmx2::As<DmxLightBar>(show.Add(Serialize(lb)));
    REQUIRE(back->GetPresetAbility()->GetPresetsCount() == 1);
    CHECK(back->GetPresetAbility()->GetPresetSettings()[0].DMXChannel == 301);
    CHECK(back->GetPresetAbility()->IsValidModelSettings(back));
}

TEST_CASE("Light bar model settings checks", "[dmx][lightbar][check]") {
    dmx2::Show show;
    auto* lb = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar", "LightBarColumns=\"4\" LightBarChannelsBefore=\"F\"")));
    auto stray = "a fine channel (F) that doesn't follow a D, T or Z";
    auto has = [&](const char* what) {
        for (const auto& s : lb->CheckModelSettings()) {
            if (s.find(what) != std::string::npos) {
                return true;
            }
        }
        return false;
    };
    CHECK(has(stray));
    CHECK_FALSE(has("holds its master dimmer at 0"));
    lb->SetChannelsBefore("D");
    lb->SetDimmerLevel(0);
    CHECK(has("holds its master dimmer at 0"));
    CHECK_FALSE(has(stray));
    lb->SetChannelsBefore("DFTFZF");
    CHECK_FALSE(has(stray));
    lb->SetCellChannels("RGBF");
    CHECK(has(stray));
    lb->SetCellChannels("RGBTF");
    CHECK_FALSE(has(stray));
    lb->SetColumns(128);
    lb->SetRows(4);
    lb->SetCellChannels("RGBW");
    CHECK(lb->GetNumCells() == 512);
    CHECK(has("more than one DMX universe"));
    // Never more than kMaxCells.
    lb->SetRows(64);
    CHECK(lb->GetNumCells() <= DmxLightBar::kMaxCells);
}

TEST_CASE("Light bars mix with pixel models in a group without a DMX warning", "[dmx][lightbar][check][sequencechecker]") {
    auto groupWarnings = [](const std::string& members) {
        dmx2::Show show;
        show.Add(BarXml("Bar", 1, "LightBarColumns=\"4\""));
        show.Add("<model name=\"Line\" DisplayAs=\"Single Line\" StartChannel=\"100\" NumStrings=\"1\" NodesPerString=\"4\" StringType=\"RGB Nodes\"/>");
        show.Add("<model name=\"Gen\" DisplayAs=\"DmxGeneral\" StartChannel=\"200\" StringType=\"Single Color White\" DmxChannelCount=\"4\"/>");
        show.Add("<modelGroup name=\"G\" models=\"" + members + "\" layout=\"minimalGrid\" GridSize=\"400\"/>");
        SequenceElements elements(nullptr);
        CheckSequenceReport report;
        for (const auto& sec : CheckSequenceReport::REPORT_SECTIONS) {
            report.AddSection(sec);
        }
        SequenceChecker checker(elements, show.mm, show.om, nullptr, "");
        checker.RunModelChecks(report);
        int n = 0;
        for (const auto& sec : report.GetSections()) {
            for (const auto& i : sec.issues) {
                if (i.category == "groupdmx") {
                    ++n;
                }
            }
        }
        return n;
    };
    CHECK(groupWarnings("Bar,Line") == 0);
    // A plain DMX model still can't be mixed with pixels (the control).
    CHECK(groupWarnings("Gen,Line") == 1);
}


TEST_CASE("Light bar tilt, zoom and fine channels", "[dmx][lightbar][tilt]") {
    dmx2::Show show;
    auto* lb = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar",
        "LightBarColumns=\"2\" LightBarCellChannels=\"RGBTFZ\" LightBarChannelsBefore=\"TFDFZ-F\"")));
    CHECK(lb->ComputeChannelCount() == 7 + 2 * 6);
    CHECK(lb->GetFixtureChannel(Role::Tilt) == 0);
    CHECK(lb->GetFixtureChannel(Role::TiltFine) == 1);
    CHECK(lb->GetFixtureChannel(Role::Dimmer) == 2);
    CHECK(lb->GetFixtureChannel(Role::DimmerFine) == 3);
    CHECK(lb->GetFixtureChannel(Role::Zoom) == 4);
    CHECK(lb->GetFixtureChannel(Role::ZoomFine) == -1);
    CHECK(lb->GetFixtureChannel(Role::Unused) == 5); // the '-'; the F after it is unused too
    CHECK(lb->HasTilt());
    CHECK(lb->HasCellTilt());
    CHECK(lb->HasZoom());
    CHECK(lb->CellLetter(Role::CellTilt) == 3);
    CHECK(lb->CellLetter(Role::CellTiltFine) == 4);
    CHECK(lb->CellLetter(Role::CellZoom) == 5);
    const auto names = lb->GenerateNodeNames();
    CHECK(names[0] == "Tilt");
    CHECK(names[1] == "Tilt Fine");
    CHECK(names[3] == "Dimmer Fine");
    CHECK(names[4] == "Zoom");
    CHECK(names[6].empty());
    CHECK(names[7 + 3] == "Cell 1 Tilt");
    CHECK(names[7 + 4] == "Cell 1 Tilt Fine");
    CHECK(names[7 + 6 + 5] == "Cell 2 Zoom");

    std::vector<int> ch(lb->ComputeChannelCount(), 0);
    auto value = [&](int c) { return c >= 0 && c < (int)ch.size() ? ch[c] : 0; };
    // 16 bit fixture tilt across 180 degrees, centred on the front.
    lb->SetTiltRange(180);
    ch[0] = 0x80;
    ch[1] = 0x00;
    CHECK(lb->GetTiltFraction(-1, value) == Approx(0x8000 / 65535.0f));
    CHECK(lb->TiltDegrees(lb->GetTiltFraction(-1, value)) == Approx(0.0f).margin(0.01f));
    ch[0] = 0xFF;
    ch[1] = 0xFF;
    CHECK(lb->TiltDegrees(lb->GetTiltFraction(-1, value)) == Approx(90.0f));
    ch[0] = 0;
    ch[1] = 0;
    CHECK(lb->TiltDegrees(lb->GetTiltFraction(-1, value)) == Approx(-90.0f));
    // Each cell's own tilt.
    ch[lb->GetCellChannel(1, 3)] = 0xFF;
    ch[lb->GetCellChannel(1, 4)] = 0xFF;
    CHECK(lb->GetTiltFraction(1, value) == Approx(1.0f));
    CHECK(lb->GetTiltFraction(0, value) == Approx(0.0f));

    // A cell's zoom wins over the fixture's; with neither the beam width is used.
    lb->SetZoomAt0(10);
    lb->SetZoomAt255(50);
    ch[4] = 255;
    ch[lb->GetCellChannel(0, 5)] = 0;
    CHECK(lb->GetBeamAngle(0, value) == Approx(10.0f));
    ch[lb->GetCellChannel(0, 5)] = 255;
    CHECK(lb->GetBeamAngle(0, value) == Approx(50.0f));
    lb->SetCellChannels("RGB");
    CHECK(lb->GetBeamAngle(0, value) == Approx(50.0f)); // the fixture's zoom (channel 5, still 255)
    lb->SetChannelsBefore("D");
    lb->GetBeamAbility()->SetBeamWidth(33.0f);
    CHECK_FALSE(lb->HasZoom());
    CHECK(lb->GetBeamAngle(0, value) == Approx(33.0f));
    // A fixture with no tilt sits at the centre of its range.
    CHECK(lb->GetTiltFraction(-1, value) == Approx(0.5f));
    CHECK(lb->GetMotionParts().empty());
}

TEST_CASE("Pixel effects hold a light bar's tilt and zoom", "[dmx][lightbar][tilt][render]") {
    auto r = renderhelp::Render(OneEffect(BarXml("MB", 1, "LightBarColumns=\"2\" LightBarCellChannels=\"RGBTF\" LightBarChannelsBefore=\"TFZD\" "
                                                          "LightBarTiltHold=\"100\" LightBarZoomHold=\"60\""),
                                          "MB", "On", renderhelp::Pal("#FF0000"), ""));
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 0) == 100); // tilt
    CHECK(r.at(kFrame, 1) == 0);   // tilt fine
    CHECK(r.at(kFrame, 2) == 60);  // zoom
    CHECK(r.at(kFrame, 3) == 255); // dimmer
    for (int cell = 0; cell < 2; ++cell) {
        INFO("cell " << cell);
        const int base = 4 + cell * 5;
        CHECK(r.at(kFrame, base) == 255);
        CHECK(r.at(kFrame, base + 3) == 100);
        CHECK(r.at(kFrame, base + 4) == 0);
    }
}

TEST_CASE("A light bar's tilt follows its travel time in the preview", "[dmx][lightbar][tilt][preview]") {
    dmx2::Show show;
    auto* lb = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar",
        "LightBarColumns=\"2\" LightBarCellChannels=\"RGBT\" LightBarChannelsBefore=\"T\" LightBarTiltTravel=\"1000\" LightBarTiltRange=\"180\"")));
    CHECK(lb->GetPreviewMemoryMs() == 1000);
    REQUIRE(lb->GetMotionParts() == std::vector<std::string>{ "Tilt" });

    // The fixture tilt turns a point in front of the bar about its long axis.
    auto front = [&](const std::string& preview) {
        glm::mat4 motion(1.0f);
        REQUIRE(lb->GetPartMotion("Tilt", true, preview, motion));
        const glm::vec3 c(lb->GetModelScreenLocation().GetWorldPosition());
        return glm::vec3(motion * glm::vec4(c + glm::vec3(0.0f, 0.0f, 10.0f), 1.0f)) - c;
    };
    dmx2::Chan(lb, 1, 0);
    dmx2::FakePreview p;
    p.frameTime = 1000;
    lb->AdvancePreviewState(&p);
    glm::vec3 d = front(p.name);
    CHECK(d.y == Approx(-10.0f).margin(0.01f)); // DMX 0: pointing down
    CHECK(d.z == Approx(0.0f).margin(0.01f));

    // Sent to full, it takes the travel time to get there.
    dmx2::Chan(lb, 1, 255);
    p.frameTime = 1250;
    lb->AdvancePreviewState(&p);
    d = front(p.name);
    // a quarter of the way: from -90 to -45 degrees
    CHECK(d.y == Approx(-10.0f * std::sqrt(0.5f)).margin(0.05f));
    CHECK(d.z == Approx(10.0f * std::sqrt(0.5f)).margin(0.05f));
    for (uint32_t t = 1300; t <= 2300; t += 50) {
        p.frameTime = t;
        lb->AdvancePreviewState(&p);
    }
    d = front(p.name);
    CHECK(d.y == Approx(10.0f).margin(0.01f));
    // Another preview that hasn't drawn it yet sees where the channels put it.
    d = front("Other");
    CHECK(d.y == Approx(10.0f).margin(0.01f));

    // The cells' tilts move the same way, and the lenses turn with them.
    dmx2::Chan(lb, 1, 128); // the bar itself about level
    dmx2::Chan(lb, 2, 255); // cell 1 red
    dmx2::Chan(lb, 5, 255); // cell 1 tilt full: up 90 degrees
    dmx2::Chan(lb, 9, 128); // cell 2 about level
    auto lensHeight = [](const dmx2::RecColorAcc& acc, int cell) {
        float lo = 1e9f;
        float hi = -1e9f;
        for (int i = 6 + cell * 60; i < 6 + (cell + 1) * 60; ++i) {
            lo = std::min(lo, acc.v[i].y);
            hi = std::max(hi, acc.v[i].y);
        }
        return hi - lo;
    };
    dmx2::FakePreview e;
    e.name = "Effect";
    e.frameTime = 5000;
    dmx2::DrawEffect(lb, e);
    REQUIRE(e.SolidAcc().v.size() >= 6 + 2 * 60);
    // Cell 1's lens is edge-on, so it has next to no height; cell 2's faces the front.
    CHECK(lensHeight(e.SolidAcc(), 1) > 0.1f);
    CHECK(lensHeight(e.SolidAcc(), 0) < 0.05f * lensHeight(e.SolidAcc(), 1));
    // The layout shows the rest pose: both lenses face the front.
    dmx2::FakePreview l;
    dmx2::DrawLayout(lb, l);
    CHECK(lensHeight(l.SolidAcc(), 0) == Approx(lensHeight(l.SolidAcc(), 1)));
    CHECK(lensHeight(l.SolidAcc(), 0) > 0.1f);
}

TEST_CASE("Check Sequence warns when a light bar tilt moves faster than its travel time", "[dmx][lightbar][tilt][check]") {
    dmx2::Show show;
    auto* lb = dmx2::As<DmxLightBar>(show.Add(BarXml("Mover", 1,
        "LightBarColumns=\"3\" LightBarCellChannels=\"RGBT\" LightBarChannelsBefore=\"T\" LightBarTiltTravel=\"1000\"")));
    constexpr int frames = 200;
    constexpr int frameMs = 25;
    std::vector<std::vector<int>> data(frames, std::vector<int>(lb->ComputeChannelCount(), 0));
    auto channel = [&](int f, int c) { return data[(size_t)f][(size_t)c]; };
    // A slow sweep it can follow: no warning.
    for (int f = 0; f < frames; ++f) {
        data[(size_t)f][0] = std::min(255, f * 255 / 160);
    }
    CHECK(lb->CheckOutputTiming(frames, frameMs, channel).empty());
    // A snap from 0 to full at 0.5 s.
    for (int f = 0; f < frames; ++f) {
        data[(size_t)f][0] = f >= 20 ? 255 : 0;
    }
    auto issues = lb->CheckOutputTiming(frames, frameMs, channel);
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].message.find("Light bar 'Mover' tilt: asked to move faster than its travel time of 1000 ms allows (1 time, first at 0:00.500)") != std::string::npos);
    CHECK(issues[0].timeMs == 500);
    // Two of the three cells snap: one line for the cells.
    data.assign(frames, std::vector<int>(lb->ComputeChannelCount(), 0));
    for (int f = 40; f < frames; ++f) {
        data[(size_t)f][(size_t)lb->GetCellChannel(0, 3)] = 255;
        data[(size_t)f][(size_t)lb->GetCellChannel(2, 3)] = 255;
    }
    issues = lb->CheckOutputTiming(frames, frameMs, channel);
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].message.find("Light bar 'Mover' cell tilt (2 of 3 cells): asked to move faster than its travel time of 1000 ms allows (2 times, first at 0:01.000)") != std::string::npos);
    // No travel time: nothing to check.
    lb->SetTiltTravelMs(0);
    CHECK(lb->CheckOutputTiming(frames, frameMs, channel).empty());
    lb->SetTiltTravelMs(1000);

    // Through Check Sequence, on the rendered channels.
    SequenceElements elements(nullptr);
    SequenceData seq;
    seq.init(lb->ComputeChannelCount() + 8, frames, frameMs);
    for (unsigned int f = 20; f < (unsigned int)frames; ++f) {
        seq[f][0] = 255;
    }
    CheckSequenceReport report;
    for (const auto& sec : CheckSequenceReport::REPORT_SECTIONS) {
        report.AddSection(sec);
    }
    SequenceChecker checker(elements, show.mm, show.om, nullptr, "");
    checker.SetSequenceData(&seq);
    checker.RunSequenceChecks(report);
    int found = 0;
    for (const auto& sec : report.GetSections()) {
        for (const auto& i : sec.issues) {
            if (i.message.find("Light bar 'Mover' tilt: asked to move faster") != std::string::npos) {
                ++found;
                CHECK(i.startTimeMS == 500);
            }
        }
    }
    CHECK(found == 1);
}

TEST_CASE("Light bar tilt and zoom settings save and load", "[dmx][lightbar][tilt][xml]") {
    dmx2::Show show;
    auto* lb = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar", "LightBarCellChannels=\"RGBTZ\" LightBarChannelsBefore=\"TFZF\"")));
    lb->SetTiltRange(270);
    lb->SetTiltTravelMs(2500);
    lb->SetTiltHold(90);
    lb->SetZoomAt0(45);
    lb->SetZoomAt255(6);
    lb->SetZoomHold(200);
    auto* back = dmx2::As<DmxLightBar>(show.Add(Serialize(lb)));
    CHECK(back->GetChannelsBefore() == "TFZF");
    CHECK(back->GetCellChannels() == "RGBTZ");
    CHECK(back->GetTiltRange() == 270);
    CHECK(back->GetTiltTravelMs() == 2500);
    CHECK(back->GetTiltHold() == 90);
    CHECK(back->GetZoomAt0() == 45);
    CHECK(back->GetZoomAt255() == 6);
    CHECK(back->GetZoomHold() == 200);
    CHECK(back->GetFixtureChannel(Role::ZoomFine) == 3);

    // The Add menu's moving bar: 16 bit tilt with a travel time, RGBW cells.
    std::unique_ptr<Model> d(show.mm.CreateDefaultModel("DmxMovingBar", "1"));
    REQUIRE(d != nullptr);
    auto* mb = static_cast<DmxLightBar*>(d.get());
    CHECK(d->GetDisplayAs() == DisplayAsType::DmxLightBar);
    CHECK(mb->HasTilt());
    CHECK(mb->GetFixtureChannel(Role::TiltFine) == 1);
    CHECK(mb->GetTiltTravelMs() > 0);
    CHECK(d->GetChanCount() == 4 + 8 * 4);
}

TEST_CASE("A light bar's 3D beams follow its tilt and zoom", "[dmx][lightbar][tilt][preview]") {
    dmx2::Show show;
    auto* lb = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar",
        "LightBarColumns=\"2\" LightBarCellChannels=\"RGB\" LightBarChannelsBefore=\"TZ\" LightBarTiltRange=\"180\" "
        "LightBarZoomAt0=\"10\" LightBarZoomAt255=\"40\" DmxBeamLength=\"1\" ScaleX=\"100\" ScaleY=\"20\" ScaleZ=\"20\"")));
    auto draw = [&](uint8_t tilt) {
        dmx2::Chan(lb, 1, tilt);
        dmx2::Chan(lb, 3, 255); // cell 1 red
        dmx2::FakePreview p;
        p.name = "3D " + std::to_string(tilt);
        p.is3d = true;
        lb->DisplayModelOnWindow(&p, &p.ctx, &p.solid, &p.transparent, true, nullptr, false);
        p.Run();
        float lo = 1e9f;
        float hi = -1e9f;
        for (const auto& v : p.TransAcc().v) {
            lo = std::min(lo, v.y);
            hi = std::max(hi, v.y);
        }
        return std::make_tuple(p.TransAcc().v.size(), lo, hi);
    };
    // Straight down: the beam reaches far below the bar.
    auto [n, lo, hi] = draw(0);
    REQUIRE(n > 0);
    CHECK(lo < -2.0f);
    // Straight up: far above it.
    std::tie(n, lo, hi) = draw(255);
    REQUIRE(n > 0);
    CHECK(hi > 2.0f);
}

TEST_CASE("A moving bar without zoom throws beams at its beam width", "[dmx][lightbar][tilt][preview]") {
    dmx2::Show show;
    auto* lb = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar",
        "LightBarColumns=\"8\" LightBarCellChannels=\"RGBW\" LightBarChannelsBefore=\"TFDS\" LightBarTiltRange=\"180\" LightBarTiltTravel=\"1500\" "
        "DmxShutterRangeType0=\"Open\" DmxShutterRangeMin0=\"0\" DmxShutterRangeMax0=\"9\" DmxShutterRangeType1=\"Strobe\" DmxShutterRangeMin1=\"10\" "
        "DmxShutterRangeMax1=\"255\" DmxShutterRangeFrom1=\"1\" DmxShutterRangeTo1=\"20\" DmxBeamLength=\"1.5\" ScaleX=\"700\" ScaleY=\"80\" ScaleZ=\"80\"")));
    dmx2::Chan(lb, 1, 128);
    dmx2::Chan(lb, 3, 255); // dimmer
    dmx2::Chan(lb, 5, 255); // cell 1 red
    dmx2::FakePreview p;
    p.is3d = true;
    p.frameTime = 1000;
    lb->DisplayModelOnWindow(&p, &p.ctx, &p.solid, &p.transparent, true, nullptr, false);
    p.Run();
    INFO("beam width " << lb->GetBeamAbility()->GetBeamWidth() << " length " << lb->GetBeamAbility()->GetBeamLength());
    REQUIRE(!p.TransAcc().v.empty());
    float maxZ = 0.0f;
    for (const auto& v : p.TransAcc().v) {
        maxZ = std::max(maxZ, v.z);
    }
    CHECK(maxZ > 2.0f); // out of the front
}
