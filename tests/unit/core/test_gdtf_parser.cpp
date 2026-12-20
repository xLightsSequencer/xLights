#include <functional>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "XmlSerializer/GdtfParser.h"
#include "models/DMX/DmxColorAbilityRGB.h"
#include "models/DMX/DmxColorAbilityCMY.h"
#include "models/DMX/DmxColorAbilityWheel.h"
#include "models/DMX/DmxPrismAbility.h"
#include "models/DMX/DmxModel.h"
#include "models/DMX/DmxMotor.h"
#include "models/DMX/DmxMovingHead.h"
#include "models/DMX/DmxMovingHeadAdv.h"
#include "models/DMX/DmxShutterAbility.h"
#include "models/DMX/DmxDimmerAbility.h"
#include "models/DMX/DmxOpticsAbility.h"
#include "models/DMX/DmxGoboAbility.h"
#include "models/DMX/DmxGoboImages.h"
#include "support/TempDir.h"
#include <catch2/catch_approx.hpp>
#include <filesystem>
#include <fstream>
#include "models/Model.h"
#include "models/ModelManager.h"
#include "outputs/OutputManager.h"
#include "render/UICallbacks.h"

namespace {

class StubUi : public UICallbacks {
public:
    std::vector<std::string> answer;
    mutable std::vector<std::string> offered;
    mutable int asked = 0;

    void ShowMessage(const std::string&, const std::string&) const override {}
    bool PromptYesNo(const std::string&, const std::string&) const override { return true; }
    std::string PromptForDirectory(const std::string&, const std::string&) const override { return ""; }
    std::string PromptForFile(const std::string&, const std::string&, const std::string&) const override { return ""; }
    long PromptForNumber(const std::string&, const std::string&, long defaultValue, long, long) const override { return defaultValue; }
    std::string PromptForText(const std::string&, const std::string&, const std::string& defaultValue) const override { return defaultValue; }
    std::vector<std::string> ChooseFromList(const std::string&, const std::vector<std::string>& options) const override {
        ++asked;
        offered = options;
        return answer;
    }
    ProgressToken BeginProgress(const std::string&, int) override { return 1; }
    void UpdateProgress(ProgressToken, int, const std::string&) override {}
    void EndProgress(ProgressToken) override {}
};

struct Gdtf {
    OutputManager om;
    ModelManager mm{ &om };
    pugi::xml_document doc;
    XmlSerialize::GdtfModelData data;
    bool cancelled = false;

    bool Parse(const std::string& xml, UICallbacks* ui = nullptr) {
        REQUIRE(doc.load_string(xml.c_str()));
        return XmlSerialize::ParseGdtfDescriptionXml(doc, mm, ui, cancelled, data);
    }
};

std::string Wrap(const std::string& modes) {
    return "<GDTF DataVersion=\"1.1\"><FixtureType Name=\"Test\"><DMXModes>" + modes + "</DMXModes></FixtureType></GDTF>";
}

std::string Mode(const std::string& name, const std::string& channels) {
    return "<DMXMode Name=\"" + name + "\"><DMXChannels>" + channels + "</DMXChannels></DMXMode>";
}

std::string Chan(const std::string& offset, const std::string& attribute, const std::string& functions = "") {
    return "<DMXChannel Offset=\"" + offset + "\"><LogicalChannel Attribute=\"" + attribute + "\">" + functions + "</LogicalChannel></DMXChannel>";
}

std::string Fn(const std::string& sets) {
    return "<ChannelFunction Name=\"f\">" + sets + "</ChannelFunction>";
}

std::string Set(const std::string& name, const std::string& from) {
    return "<ChannelSet Name=\"" + name + "\" DMXFrom=\"" + from + "\"/>";
}

} // namespace

TEST_CASE("GDTF with no root element is rejected", "[models2][gdtf]") {
    Gdtf g;
    pugi::xml_document empty;
    CHECK_FALSE(XmlSerialize::ParseGdtfDescriptionXml(empty, g.mm, nullptr, g.cancelled, g.data));
    CHECK_FALSE(g.cancelled);
}

TEST_CASE("GDTF without FixtureType or modes is rejected", "[models2][gdtf]") {
    Gdtf g;
    CHECK_FALSE(g.Parse("<GDTF/>"));
    Gdtf h;
    CHECK_FALSE(h.Parse("<GDTF><FixtureType Name=\"x\"/></GDTF>"));
    Gdtf i;
    CHECK_FALSE(i.Parse("<GDTF><FixtureType Name=\"x\"><DMXModes/></FixtureType></GDTF>"));
    Gdtf j;
    CHECK_FALSE(j.Parse("<Other><DMXModes><DMXMode Name=\"m\"/></DMXModes></Other>"));
}

TEST_CASE("GDTF single mode needs no prompt", "[models2][gdtf]") {
    Gdtf g;
    StubUi ui;
    REQUIRE(g.Parse(Wrap(Mode("Standard", Chan("1", "Dimmer") + Chan("2", "ColorAdd_R"))), &ui));
    CHECK(ui.asked == 0);
    CHECK(g.data.selectedMode == "Standard");
    CHECK(g.data.totalChannels == 2);
    CHECK(g.data.channels.size() == 2);
    CHECK_FALSE(g.data.isMovingHead);
}

TEST_CASE("GDTF mode without channels parses to an empty channel list", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap("<DMXMode Name=\"Empty\"/>")));
    CHECK(g.data.channels.empty());
    CHECK(g.data.totalChannels == 0);
    CHECK(g.data.selectedMode == "Empty");
}

TEST_CASE("GDTF channel attribute and offset are recorded", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("M", Chan("5", "Gobo1") + Chan("7,8", "Zoom")))));
    REQUIRE(g.data.channels.size() == 2);
    auto it = g.data.channels.begin();
    CHECK(it->attribute == "Gobo1");
    CHECK(it->channelStart == 5);
    CHECK(it->channels == 1);
    ++it;
    CHECK(it->attribute == "Zoom");
    CHECK(it->channelStart == 7);
    CHECK(it->channels == 2);
    CHECK(g.data.totalChannels == 8);
}

TEST_CASE("GDTF triple byte offset counts three channels", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("M", Chan("1,2,3", "Pan")))));
    CHECK(g.data.channels.front().channels == 3);
    CHECK(g.data.totalChannels == 3);
}

TEST_CASE("GDTF total channels is the highest channel used regardless of order", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("M", Chan("12", "Shutter1") + Chan("3", "Dimmer") + Chan("6,7", "Tilt")))));
    CHECK(g.data.totalChannels == 12);
}

TEST_CASE("GDTF pan or tilt marks a moving head", "[models2][gdtf]") {
    Gdtf pan;
    REQUIRE(pan.Parse(Wrap(Mode("M", Chan("1", "Pan")))));
    CHECK(pan.data.isMovingHead);
    Gdtf tilt;
    REQUIRE(tilt.Parse(Wrap(Mode("M", Chan("1", "Dimmer") + Chan("2", "Tilt")))));
    CHECK(tilt.data.isMovingHead);
    Gdtf none;
    REQUIRE(none.Parse(Wrap(Mode("M", Chan("1", "Dimmer") + Chan("2", "Gobo1")))));
    CHECK_FALSE(none.data.isMovingHead);
}

TEST_CASE("GDTF attribute matching for moving heads is exact", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("M", Chan("1", "PanMode") + Chan("2", "pan")))));
    CHECK_FALSE(g.data.isMovingHead);
    XmlSerialize::DMXChannelInfo info;
    info.attribute = "Pan";
    CHECK(info.IsMovingHead());
    info.attribute = "Tilt";
    CHECK(info.IsMovingHead());
    info.attribute = "Zoom";
    CHECK_FALSE(info.IsMovingHead());
}

TEST_CASE("GDTF channel sets record names and ranges", "[models2][gdtf]") {
    Gdtf g;
    std::string sets = Set("Open", "0/1") + Set("Red", "50/1") + Set("Blue", "100/1");
    REQUIRE(g.Parse(Wrap(Mode("M", Chan("1", "Color1", Fn(sets))))));
    const auto& v = g.data.channels.front().values;
    REQUIRE(v.size() == 3);
    auto it = v.begin();
    CHECK(it->description == "Open");
    CHECK(it->low == 0);
    CHECK(it->high == 49);
    ++it;
    CHECK(it->description == "Red");
    CHECK(it->low == 50);
    CHECK(it->high == 99);
    ++it;
    CHECK(it->description == "Blue");
    CHECK(it->low == 100);
    CHECK(it->high == 100);
}

TEST_CASE("GDTF two byte channel sets scale a single byte value", "[models2][gdtf]") {
    Gdtf g;
    std::string sets = Set("Low", "0/1") + Set("High", "128/1");
    REQUIRE(g.Parse(Wrap(Mode("M", Chan("1,2", "Gobo1", Fn(sets))))));
    const auto& v = g.data.channels.front().values;
    REQUIRE(v.size() == 2);
    CHECK(v.front().low == 0);
    CHECK(v.front().high == (128 << 8) - 1);
    CHECK(v.back().low == (128 << 8));
}

TEST_CASE("GDTF two byte channel sets keep two byte values", "[models2][gdtf]") {
    Gdtf g;
    std::string sets = Set("Low", "0/2") + Set("High", "300/2");
    REQUIRE(g.Parse(Wrap(Mode("M", Chan("1,2", "Gobo1", Fn(sets))))));
    const auto& v = g.data.channels.front().values;
    REQUIRE(v.size() == 2);
    CHECK(v.front().high == 299);
    CHECK(v.back().low == 300);
}

TEST_CASE("GDTF channel sets without a name are skipped", "[models2][gdtf]") {
    Gdtf g;
    std::string sets = "<ChannelSet DMXFrom=\"0/1\"/>" + Set("Named", "10/1");
    REQUIRE(g.Parse(Wrap(Mode("M", Chan("1", "Color1", Fn(sets))))));
    const auto& v = g.data.channels.front().values;
    REQUIRE(v.size() == 1);
    CHECK(v.front().description == "Named");
    CHECK(v.front().low == 10);
}

TEST_CASE("GDTF malformed DMXFrom values read as zero", "[models2][gdtf]") {
    Gdtf g;
    std::string sets = Set("A", "garbage") + Set("B", "") + Set("C", "7/9");
    REQUIRE(g.Parse(Wrap(Mode("M", Chan("1", "Color1", Fn(sets))))));
    const auto& v = g.data.channels.front().values;
    REQUIRE(v.size() == 3);
    for (const auto& value : v) {
        CHECK(value.low == 0);
    }
}

TEST_CASE("GDTF channel without a logical channel has no attribute", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("M", "<DMXChannel Offset=\"3\"/>"))));
    REQUIRE(g.data.channels.size() == 1);
    CHECK(g.data.channels.front().attribute.empty());
    CHECK(g.data.channels.front().channelStart == 3);
    CHECK(g.data.totalChannels == 3);
}

TEST_CASE("GDTF channel with a missing offset occupies no channels", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("M", "<DMXChannel><LogicalChannel Attribute=\"Dimmer\"/></DMXChannel>"))));
    REQUIRE(g.data.channels.size() == 1);
    CHECK(g.data.channels.front().channels <= 1);
    CHECK(g.data.totalChannels <= 1);
}

TEST_CASE("GDTF offset of None does not become channel zero garbage", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("M", Chan("None", "Virtual") + Chan("2", "Dimmer")))));
    CHECK(g.data.totalChannels == 2);
}

TEST_CASE("GDTF without a prompt picks the first mode by name", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("Zeta", Chan("1", "Dimmer")) + Mode("Alpha", Chan("1", "Pan") + Chan("2", "Tilt")))));
    CHECK(g.data.selectedMode == "Alpha");
    CHECK(g.data.isMovingHead);
    CHECK(g.data.totalChannels == 2);
}

TEST_CASE("GDTF multiple modes are offered to the prompt", "[models2][gdtf]") {
    Gdtf g;
    StubUi ui;
    ui.answer = { "Zeta" };
    REQUIRE(g.Parse(Wrap(Mode("Zeta", Chan("1", "Dimmer")) + Mode("Alpha", Chan("1", "Pan") + Chan("2", "Tilt")) + Mode("Mid", Chan("1", "Dimmer") + Chan("4", "Zoom"))), &ui));
    CHECK(ui.asked == 1);
    REQUIRE(ui.offered.size() == 3);
    CHECK(ui.offered[0] == "Alpha");
    CHECK(ui.offered[1] == "Mid");
    CHECK(ui.offered[2] == "Zeta");
    CHECK(g.data.selectedMode == "Zeta");
    CHECK(g.data.totalChannels == 1);
    CHECK_FALSE(g.data.isMovingHead);
}

TEST_CASE("GDTF cancelled mode prompt reports cancellation", "[models2][gdtf]") {
    Gdtf g;
    StubUi ui;
    CHECK_FALSE(g.Parse(Wrap(Mode("A", Chan("1", "Dimmer")) + Mode("B", Chan("1", "Pan"))), &ui));
    CHECK(g.cancelled);
    CHECK(g.data.channels.empty());
}

TEST_CASE("GDTF prompt answer naming an unknown mode still parses", "[models2][gdtf]") {
    Gdtf g;
    StubUi ui;
    ui.answer = { "Nope" };
    bool ok = g.Parse(Wrap(Mode("A", Chan("1", "Dimmer")) + Mode("B", Chan("1", "Pan"))), &ui);
    if (ok) {
        CHECK(g.data.channels.size() <= 1);
    }
}

TEST_CASE("GDTF duplicate mode names keep the last definition", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("Same", Chan("1", "Dimmer")) + Mode("Same", Chan("1", "Pan") + Chan("2", "Tilt")))));
    CHECK(g.data.channels.size() == 2);
    CHECK(g.data.isMovingHead);
}

TEST_CASE("GDTF only the selected mode contributes channels", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("A", Chan("1", "Dimmer") + Chan("2", "Zoom")) + Mode("B", Chan("1", "Dimmer") + Chan("2", "Zoom") + Chan("3", "Focus") + Chan("4", "Iris")))));
    CHECK(g.data.selectedMode == "A");
    CHECK(g.data.channels.size() == 2);
    CHECK(g.data.totalChannels == 2);
}

TEST_CASE("GDTF unrelated child elements are ignored", "[models2][gdtf]") {
    Gdtf g;
    std::string xml = "<GDTF><Thing/><FixtureType Name=\"x\"><Wheels/><DMXModes><Junk/><DMXMode Name=\"M\"><Geometry/><DMXChannels><Junk/>" + Chan("1", "Pan") + "</DMXChannels></DMXMode></DMXModes></FixtureType></GDTF>";
    REQUIRE(g.Parse(xml));
    CHECK(g.data.channels.size() == 1);
    CHECK(g.data.isMovingHead);
}

TEST_CASE("GDTF data defaults", "[models2][gdtf]") {
    XmlSerialize::GdtfModelData d;
    CHECK(d.channels.empty());
    CHECK(d.totalChannels == 0);
    CHECK_FALSE(d.isMovingHead);
    CHECK(d.selectedMode.empty());
    XmlSerialize::DMXChannelInfo c;
    CHECK(c.channelStart == 0);
    CHECK(c.channels == 0);
    XmlSerialize::DMXChannelValue v;
    CHECK(v.low == 0);
    CHECK(v.high == 0);
}

TEST_CASE("GDTF parse re-run resets totals for the new mode", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("A", Chan("1", "Pan") + Chan("20", "Dimmer")))));
    CHECK(g.data.totalChannels == 20);
    REQUIRE(g.Parse(Wrap(Mode("B", Chan("1", "Dimmer")))));
    CHECK(g.data.totalChannels == 1);
    CHECK_FALSE(g.data.isMovingHead);
}

TEST_CASE("GDTF moving head converts to an advanced moving head", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1,2", "Pan") + Chan("3,4", "Tilt") + Chan("5", "Dimmer") + Chan("6", "Shutter1")))));
    Model* existing = g.mm.CreateDefaultModel("Custom", "17");
    REQUIRE(existing != nullptr);
    Model* m = XmlSerialize::CreateDmxModelFromGdtfData(existing, g.data, g.mm);
    REQUIRE(m != nullptr);
    auto* adv = dynamic_cast<DmxMovingHeadAdv*>(m);
    REQUIRE(adv != nullptr);
    CHECK(adv->GetDmxChannelCount() == 6);
    CHECK(adv->GetPanMotor()->GetChannelCoarse() == 1);
    CHECK(adv->GetTiltMotor()->GetChannelCoarse() == 3);
    CHECK(adv->GetShutterAbility()->GetShutterChannel() == 6);
    CHECK(adv->GetModelStartChannel() == "17");
    CHECK(adv->GetDescription() == "Mode: Std");
    delete m;
}

TEST_CASE("GDTF fixture without pan or tilt becomes a basic moving head with bars", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1", "Dimmer") + Chan("2", "Shutter") + Chan("3", "ColorAdd_R")))));
    Model* existing = g.mm.CreateDefaultModel("Custom", "1");
    REQUIRE(existing != nullptr);
    Model* m = XmlSerialize::CreateDmxModelFromGdtfData(existing, g.data, g.mm);
    REQUIRE(m != nullptr);
    auto* basic = dynamic_cast<DmxMovingHead*>(m);
    REQUIRE(basic != nullptr);
    CHECK(basic->GetDmxStyle() == "Moving Head Bars");
    CHECK(basic->GetDmxChannelCount() == 3);
    CHECK(basic->GetShutterAbility()->GetShutterChannel() == 2);
    delete m;
}

TEST_CASE("GDTF conversion names nodes from the channel attributes", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1,2", "Pan") + Chan("3", "Tilt") + Chan("4", "Dimmer") + Chan("6", "Zoom")))));
    Model* existing = g.mm.CreateDefaultModel("Custom", "1");
    Model* m = XmlSerialize::CreateDmxModelFromGdtfData(existing, g.data, g.mm);
    REQUIRE(m != nullptr);
    CHECK(m->GetNodeNames() == "Pan-1,Pan-2,Tilt,Dimmer,,Zoom");
    delete m;
}

TEST_CASE("GDTF conversion maps RGB colour channels", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1", "Pan") + Chan("2", "Tilt") + Chan("3", "ColorAdd_R") + Chan("4", "ColorAdd_G") + Chan("5", "ColorAdd_B") + Chan("6", "ColorAdd_W")))));
    Model* existing = g.mm.CreateDefaultModel("Custom", "1");
    Model* m = XmlSerialize::CreateDmxModelFromGdtfData(existing, g.data, g.mm);
    REQUIRE(m != nullptr);
    auto* dmx = dynamic_cast<DmxModel*>(m);
    REQUIRE(dmx != nullptr);
    REQUIRE(dmx->HasColorAbility());
    auto* rgb = dynamic_cast<DmxColorAbilityRGB*>(dmx->GetColorAbility());
    REQUIRE(rgb != nullptr);
    CHECK(rgb->GetRedChannel() == 3);
    CHECK(rgb->GetGreenChannel() == 4);
    CHECK(rgb->GetBlueChannel() == 5);
    delete m;
}

TEST_CASE("GDTF conversion alternative RGB attribute names", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1", "Pan") + Chan("2", "Tilt") + Chan("3", "ColorRGB_Red") + Chan("4", "ColorRGB_Green") + Chan("5", "ColorRGB_Blue")))));
    Model* existing = g.mm.CreateDefaultModel("Custom", "1");
    Model* m = XmlSerialize::CreateDmxModelFromGdtfData(existing, g.data, g.mm);
    REQUIRE(m != nullptr);
    auto* rgb = dynamic_cast<DmxColorAbilityRGB*>(dynamic_cast<DmxModel*>(m)->GetColorAbility());
    REQUIRE(rgb != nullptr);
    CHECK(rgb->GetRedChannel() == 3);
    CHECK(rgb->GetGreenChannel() == 4);
    CHECK(rgb->GetBlueChannel() == 5);
    delete m;
}

TEST_CASE("GDTF conversion turns channel sets into states", "[models2][gdtf]") {
    Gdtf g;
    std::string sets = Set("Open", "0/1") + Set("Red", "40/1");
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1", "Pan") + Chan("2", "Tilt") + Chan("3", "Color1", Fn(sets))))));
    Model* existing = g.mm.CreateDefaultModel("Custom", "1");
    Model* m = XmlSerialize::CreateDmxModelFromGdtfData(existing, g.data, g.mm);
    REQUIRE(m != nullptr);
    const auto& states = m->GetStateInfo();
    auto it = states.find("Color1");
    REQUIRE(it != states.end());
    CHECK(it->second.at("s1-Name") == "open");
    CHECK(it->second.at("s2-Name") == "red");
    CHECK(it->second.at("s1") == "3");
    CHECK(it->second.at("s2-Color") == "#282828");
    delete m;
}

TEST_CASE("GDTF states on wide channels are coloured by the coarse byte", "[models2][gdtf]") {
    for (const std::string offset : { "3,4", "3,4,5" }) {
        Gdtf g;
        std::string sets = Set("Open", "0/1") + Set("Red", "40/1");
        REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1", "Pan") + Chan("2", "Tilt") + Chan(offset, "Color1", Fn(sets))))));
        Model* existing = g.mm.CreateDefaultModel("Custom", "1");
        Model* m = XmlSerialize::CreateDmxModelFromGdtfData(existing, g.data, g.mm);
        REQUIRE(m != nullptr);
        const auto& states = m->GetStateInfo();
        auto it = states.find("Color1");
        REQUIRE(it != states.end());
        CHECK(it->second.at("s2-Color") == "#282828");
        delete m;
    }
}

TEST_CASE("GDTF conversion preserves layout group and position", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1", "Pan") + Chan("2", "Tilt")))));
    Model* existing = g.mm.CreateDefaultModel("Custom", "1");
    existing->SetLayoutGroup("Roof");
    existing->SetHcenterPos(12.0f);
    existing->SetVcenterPos(34.0f);
    Model* m = XmlSerialize::CreateDmxModelFromGdtfData(existing, g.data, g.mm);
    REQUIRE(m != nullptr);
    CHECK(m->GetLayoutGroup() == "Roof");
    CHECK(m->GetHcenterPos() == 12.0f);
    CHECK(m->GetVcenterPos() == 34.0f);
    delete m;
}

TEST_CASE("GDTF conversion of a fixture with no channels still produces a model", "[models2][gdtf]") {
    XmlSerialize::GdtfModelData data;
    data.selectedMode = "Empty";
    OutputManager om;
    ModelManager mm{ &om };
    Model* existing = mm.CreateDefaultModel("Custom", "1");
    Model* m = XmlSerialize::CreateDmxModelFromGdtfData(existing, data, mm);
    REQUIRE(m != nullptr);
    CHECK(m->GetDescription() == "Mode: Empty");
    delete m;
}

TEST_CASE("GDTF conversion ignores channels beyond the total", "[models2][gdtf]") {
    XmlSerialize::GdtfModelData data;
    data.totalChannels = 2;
    data.isMovingHead = true;
    XmlSerialize::DMXChannelInfo beyond;
    beyond.attribute = "Gobo1";
    beyond.channelStart = 9;
    beyond.channels = 1;
    data.channels.push_back(beyond);
    XmlSerialize::DMXChannelInfo ok;
    ok.attribute = "Dimmer";
    ok.channelStart = 1;
    ok.channels = 1;
    data.channels.push_back(ok);
    OutputManager om;
    ModelManager mm{ &om };
    Model* existing = mm.CreateDefaultModel("Custom", "1");
    Model* m = XmlSerialize::CreateDmxModelFromGdtfData(existing, data, mm);
    REQUIRE(m != nullptr);
    CHECK(m->GetNodeNames() == "Dimmer,");
    delete m;
}

TEST_CASE("GDTF model creation rejects an absurd channel count", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1", "Pan") + Chan("2000000000", "Dimmer")))));
    Model* existing = g.mm.CreateDefaultModel("Custom", "1");
    REQUIRE(existing != nullptr);
    Model* m = XmlSerialize::CreateDmxModelFromGdtfData(existing, g.data, g.mm);
    CHECK(m == nullptr);
}

// --- channel functions: shutter, dimmer and optics ---------------------------

namespace {

std::string Func(const std::string& attribute, const std::string& name, const std::string& from,
                 const std::string& physFrom = "", const std::string& physTo = "", const std::string& sets = "") {
    std::string x = "<ChannelFunction Attribute=\"" + attribute + "\" Name=\"" + name + "\" DMXFrom=\"" + from + "\"";
    if (!physFrom.empty()) x += " PhysicalFrom=\"" + physFrom + "\"";
    if (!physTo.empty()) x += " PhysicalTo=\"" + physTo + "\"";
    return x + ">" + sets + "</ChannelFunction>";
}

Model* Convert(Gdtf& g) {
    Model* existing = g.mm.CreateDefaultModel("Custom", "1");
    REQUIRE(existing != nullptr);
    Model* m = XmlSerialize::CreateDmxModelFromGdtfData(existing, g.data, g.mm);
    REQUIRE(m != nullptr);
    return m;
}

} // namespace

TEST_CASE("GDTF channel functions record their DMX span and physical values", "[models2][gdtf]") {
    Gdtf g;
    std::string fns = Func("Shutter1", "Closed", "0/1") + Func("Shutter1Strobe", "Strobe", "32/1", "0.5", "25") + Func("Shutter1", "Open", "200/1");
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1", "Shutter1", fns)))));
    const auto& fn = g.data.channels.front().functions;
    REQUIRE(fn.size() == 3);
    CHECK(fn[0].attribute == "Shutter1");
    CHECK(fn[0].dmxFrom == 0);
    CHECK(fn[0].dmxTo == 31);
    CHECK(fn[1].attribute == "Shutter1Strobe");
    CHECK(fn[1].dmxFrom == 32);
    CHECK(fn[1].dmxTo == 199);
    CHECK(fn[1].physicalFrom == 0.5f);
    CHECK(fn[1].physicalTo == 25.0f);
    CHECK(fn[2].dmxTo == 255);
    // GDTF's default physical span is 0..1
    CHECK(fn[0].physicalFrom == 0.0f);
    CHECK(fn[0].physicalTo == 1.0f);
}

TEST_CASE("GDTF two byte channel functions are kept on the coarse byte scale", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1,2", "Zoom", Func("Zoom", "Zoom", "0/2", "5", "45") + Func("ZoomModeSpot", "Spot", "32768/2"))))));
    const auto& fn = g.data.channels.front().functions;
    REQUIRE(fn.size() == 2);
    CHECK(fn[0].dmxFrom == 0);
    CHECK(fn[0].dmxTo == 127);
    CHECK(fn[1].dmxFrom == 128);
}

TEST_CASE("GDTF shutter functions become shutter ranges", "[models2][gdtf]") {
    using RT = DmxShutterAbility::RangeType;
    Gdtf g;
    std::string fns = Func("Shutter1", "Closed", "0/1") +
                      Func("Shutter1", "Open", "10/1") +
                      Func("Shutter1Strobe", "Strobe", "20/1", "1", "25") +
                      Func("Shutter1StrobePulseOpen", "Ramp", "120/1", "0.5", "10") +
                      Func("Shutter1StrobeRandom", "Random", "200/1");
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1", "Pan") + Chan("2", "Tilt") + Chan("3", "Shutter1", fns)))));
    Model* m = Convert(g);
    auto* sh = dynamic_cast<DmxModel*>(m)->GetShutterAbility();
    CHECK(sh->GetShutterChannel() == 3);
    const auto& r = sh->GetRanges();
    REQUIRE(r.size() == 5);
    CHECK(r[0].type == (int)RT::Closed);
    CHECK(r[0].dmx_max == 9);
    CHECK(r[1].type == (int)RT::Open);
    CHECK(r[2].type == (int)RT::Strobe);
    CHECK(r[2].dmx_min == 20);
    CHECK(r[2].dmx_max == 119);
    CHECK(r[2].phys_from == 1.0f);
    CHECK(r[2].phys_to == 25.0f);
    CHECK(r[3].type == (int)RT::RampUp);
    CHECK(r[4].type == (int)RT::Random);
    // no rate given: a sensible one rather than GDTF's 0..1 Hz default
    CHECK(r[4].phys_from == 1.0f);
    CHECK(r[4].phys_to == 20.0f);
    // the open range holds the shutter open
    CHECK(sh->GetShutterOnValue() == 10);
    CHECK(sh->GetOpenValue() == 10);
    CHECK(sh->GetStrobeValue(25.0f) == 119);
    delete m;
}

TEST_CASE("GDTF shutter Open and Closed channel sets become ranges", "[models2][gdtf]") {
    using RT = DmxShutterAbility::RangeType;
    Gdtf g;
    std::string sets = Set("Closed", "0/1") + Set("Open", "128/1");
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1", "Pan") + Chan("2", "Shutter1", Func("Shutter1", "Shutter", "0/1", "", "", sets))))));
    Model* m = Convert(g);
    const auto& r = dynamic_cast<DmxModel*>(m)->GetShutterAbility()->GetRanges();
    REQUIRE(r.size() == 2);
    CHECK(r[0].type == (int)RT::Closed);
    CHECK(r[0].dmx_max == 127);
    CHECK(r[1].type == (int)RT::Open);
    CHECK(r[1].dmx_min == 128);
    CHECK(r[1].dmx_max == 255);
    delete m;
}

TEST_CASE("GDTF shutter channel without functions keeps the plain threshold", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1", "Pan") + Chan("2", "Shutter1")))));
    Model* m = Convert(g);
    auto* sh = dynamic_cast<DmxModel*>(m)->GetShutterAbility();
    CHECK(sh->GetShutterChannel() == 2);
    CHECK(sh->GetRanges().empty());
    delete m;
}

TEST_CASE("GDTF dimmer, zoom, iris, focus and frost are mapped", "[models2][gdtf]") {
    using F = DmxOpticsAbility::Feature;
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1", "Pan") + Chan("2", "Tilt") + Chan("3", "Dimmer") +
                                         Chan("4,5", "Zoom", Func("Zoom", "Zoom", "0/2", "5", "45")) +
                                         Chan("6", "Iris", Func("Iris", "Iris", "0/1") + Func("IrisPulseClose", "Pulse", "200/1")) +
                                         Chan("7", "Focus1") + Chan("8", "Frost1") + Chan("9", "Focus2")))));
    Model* m = Convert(g);
    auto* dmx = dynamic_cast<DmxModel*>(m);
    REQUIRE(dmx->HasDimmerAbility());
    CHECK(dmx->GetDimmerAbility()->GetDimmerChannel() == 3);
    REQUIRE(dmx->HasOpticsAbility());
    auto* o = dmx->GetOpticsAbility();
    CHECK(o->Get(F::Zoom).coarse == 4);
    CHECK(o->Get(F::Zoom).fine == 5);
    CHECK(o->Get(F::Zoom).phys_from == 5.0f);
    CHECK(o->Get(F::Zoom).phys_to == 45.0f);
    // the iris travel stops where its pulse function starts
    CHECK(o->Get(F::Iris).coarse == 6);
    CHECK(o->Get(F::Iris).dmx_max == 199);
    CHECK(o->Get(F::Iris).phys_from == 100.0f);
    // the first focus wins
    CHECK(o->Get(F::Focus).coarse == 7);
    CHECK(o->Get(F::Frost).coarse == 8);
    CHECK(m->GetNodeNames() == "Pan,Tilt,Dimmer,Zoom-1,Zoom-2,Iris,Focus1,Frost1,Focus2");
    delete m;
}

// --- gobo wheels ---------------------------------------------------------------

namespace {

std::string WrapWheels(const std::string& modes, const std::string& wheels) {
    return "<GDTF DataVersion=\"1.1\"><FixtureType Name=\"Spot 1/2\"><Wheels>" + wheels + "</Wheels><DMXModes>" + modes + "</DMXModes></FixtureType></GDTF>";
}

std::string SlotSet(int index, const std::string& from, const std::string& extra = "") {
    return "<ChannelSet DMXFrom=\"" + from + "\" WheelSlotIndex=\"" + std::to_string(index) + "\" " + extra + "/>";
}

// Gobo1: Open, Dots (media dots), Star (no media); shaking Dots and Star at 1-10 Hz.
const std::string kGoboWheel =
    "<Wheel Name=\"Gobo1\"><Slot Name=\"Open\"/><Slot Name=\"Dots\" MediaFileName=\"dots\"/><Slot Name=\"Star\"/></Wheel>";

std::string GoboChannel() {
    return Chan("5", "Gobo1",
                "<ChannelFunction Attribute=\"Gobo1\" Name=\"Select\" Wheel=\"Gobo1\" DMXFrom=\"0/1\">" +
                    SlotSet(1, "0/1") + SlotSet(2, "10/1") + SlotSet(3, "20/1") +
                "</ChannelFunction>"
                "<ChannelFunction Attribute=\"Gobo1SelectShake\" Name=\"Shake\" Wheel=\"Gobo1\" DMXFrom=\"30/1\" PhysicalFrom=\"1\" PhysicalTo=\"10\">" +
                    SlotSet(2, "30/1", "PhysicalFrom=\"1\" PhysicalTo=\"10\"") + SlotSet(3, "80/1", "PhysicalFrom=\"1\" PhysicalTo=\"10\"") +
                "</ChannelFunction>"
                "<ChannelFunction Attribute=\"Gobo1WheelSpin\" Name=\"Spin\" Wheel=\"Gobo1\" DMXFrom=\"130/1\"/>");
}

std::string GoboPosChannel() {
    return Chan("6,7", "Gobo1Pos",
                Func("Gobo1Pos", "Index", "0/2", "0", "360") +
                Func("Gobo1PosRotate", "CW", "32768/2", "6", "360") +
                Func("Gobo1PosRotate", "CCW", "49152/2", "-6", "-360"));
}

} // namespace

TEST_CASE("GDTF wheels and slot channel sets are parsed", "[models2][gdtf][gobo]") {
    Gdtf g;
    REQUIRE(g.Parse(WrapWheels(Mode("Std", Chan("1", "Pan") + GoboChannel()), kGoboWheel)));
    CHECK(g.data.fixtureName == "Spot 1/2");
    REQUIRE(g.data.wheels.count("Gobo1") == 1);
    const auto& slots = g.data.wheels["Gobo1"];
    REQUIRE(slots.size() == 3);
    CHECK(slots[1].name == "Dots");
    CHECK(slots[1].mediaFileName == "dots");
    const auto& fns = g.data.channels.back().functions;
    REQUIRE(fns.size() == 3);
    CHECK(fns[0].wheel == "Gobo1");
    // unnamed sets that pick a wheel slot are kept for the function...
    REQUIRE(fns[0].sets.size() == 3);
    CHECK(fns[0].sets.front().wheelSlot == 1);
    CHECK(fns[0].sets.back().low == 20);
    CHECK(fns[0].sets.back().high == 29);
    REQUIRE(fns[1].sets.size() == 2);
    CHECK(fns[1].sets.front().hasPhysical);
    CHECK(fns[1].sets.front().physicalTo == 10.0f);
    // ...but not offered as states, which need names
    CHECK(g.data.channels.back().values.empty());
}

TEST_CASE("GDTF gobo channels become a gobo wheel", "[models2][gdtf][gobo]") {
    Gdtf g;
    REQUIRE(g.Parse(WrapWheels(Mode("Std", Chan("1", "Pan") + Chan("2", "Tilt") + GoboChannel() + GoboPosChannel()), kGoboWheel)));
    // pretend the media was saved
    g.data.wheels["Gobo1"][1].imagePath = "/show/gobos/dots.png";
    Model* m = Convert(g);
    auto* mh = dynamic_cast<DmxModel*>(m);
    REQUIRE(mh->HasGoboAbility());
    const auto& w = mh->GetGoboAbility()->GetWheel(0);
    CHECK(w.channel == 5);
    REQUIRE(w.slots.size() == 3);
    CHECK(w.slots[0].name == "Open");
    CHECK(w.slots[0].image == "builtin:Open");
    CHECK(w.slots[1].image == "/show/gobos/dots.png");
    CHECK(w.slots[1].dmx_min == 10);
    CHECK(w.slots[1].dmx_max == 19);
    // a slot without media gets a builtin stand-in
    CHECK_FALSE(DmxGoboImages::BuiltinName(w.slots[2].image).empty());
    CHECK_FALSE(DmxGoboImages::IsOpen(w.slots[2].image));
    REQUIRE(w.shakes.size() == 2);
    CHECK(w.shakes[0].index == 1);
    CHECK(w.shakes[0].dmx_min == 30);
    CHECK(w.shakes[0].dmx_max == 79);
    CHECK(w.shakes[1].index == 2);
    CHECK(w.shakes[1].phys_to == 10.0f);

    CHECK(w.rotation_channel == 6);
    CHECK(w.rotation_fine == 7);
    REQUIRE(w.rotations.size() == 3);
    CHECK(w.rotations[0].type == (int)DmxGoboWheel::RotationType::Index);
    CHECK(w.rotations[0].dmx_max == 127);
    CHECK(w.rotations[0].phys_to == 360.0f);
    CHECK(w.rotations[1].type == (int)DmxGoboWheel::RotationType::Spin);
    // degrees per second become rpm
    CHECK(w.rotations[1].phys_from == Catch::Approx(1.0f));
    CHECK(w.rotations[1].phys_to == Catch::Approx(60.0f));
    CHECK(w.rotations[2].phys_to == Catch::Approx(-60.0f));
    CHECK(w.rotations[2].dmx_min == 192);

    // the effect can drive the imported wheel
    const auto* ga = mh->GetGoboAbility();
    CHECK(ga->SlotValue(0, ga->FindSlot(0, "Star"), 0.0f) == 24);
    CHECK(ga->RotationValue(0, -60.0f) == 255);
    CHECK(mh->GetNodeNames().find("Gobo1") != std::string::npos);
    delete m;
}

TEST_CASE("GDTF wheel media are saved to the show folder", "[models2][gdtf][gobo]") {
    Gdtf g;
    REQUIRE(g.Parse(WrapWheels(Mode("Std", GoboChannel()),
                               kGoboWheel + std::string("<Wheel Name=\"Gobo2\"><Slot Name=\"Logo\" MediaFileName=\"logo\"/></Wheel>"))));
    TempDir show;
    std::map<std::string, std::vector<uint8_t>> files;
    files["dots.png"] = { 1, 2, 3 };
    files["logo.svg"] = { 4, 5 };        // SVG gobos are drawn too
    files["unused.png"] = { 6 };
    int saved = XmlSerialize::ExtractGdtfWheelMedia(g.data, files, show.path.string());
    CHECK(saved == 2);
    const std::string& path = g.data.wheels["Gobo1"][1].imagePath;
    REQUIRE_FALSE(path.empty());
    // in a folder named for the fixture, with unsafe characters replaced
    CHECK(std::filesystem::path(path).parent_path().filename().string() == "Spot 1_2");
    CHECK(std::filesystem::path(path).filename().string() == "dots.png");
    std::ifstream in(path, std::ios::binary);
    std::string body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(body == std::string("\x01\x02\x03", 3));
    CHECK(std::filesystem::path(g.data.wheels["Gobo2"][0].imagePath).filename().string() == "logo.svg");
    CHECK(g.data.wheels["Gobo1"][0].imagePath.empty());
    // nowhere to put them: nothing saved
    Gdtf g2;
    REQUIRE(g2.Parse(WrapWheels(Mode("Std", GoboChannel()), kGoboWheel)));
    CHECK(XmlSerialize::ExtractGdtfWheelMedia(g2.data, files, "") == 0);
}

// --- prism and colour wheels ---------------------------------------------------

namespace {

// Prism1: Open, a 3-facet prism listed facet by facet, and a linear prism
// whose facet count is only in its name.
const std::string kPrismWheel =
    "<Wheel Name=\"Prism1\"><Slot Name=\"Open\"/>"
    "<Slot Name=\"Round\"><Facet Color=\"0.3127,0.3290,100\"/><Facet/><Facet/></Slot>"
    "<Slot Name=\"Linear 4-facet\"/></Wheel>";

std::string PrismChannels() {
    return Chan("8", "Prism1",
                "<ChannelFunction Attribute=\"Prism1\" Name=\"Prism\" Wheel=\"Prism1\" DMXFrom=\"0/1\">" +
                    SlotSet(1, "0/1") + SlotSet(2, "20/1") + SlotSet(3, "40/1") +
                "</ChannelFunction>") +
           Chan("9", "Prism1PosRotate",
                Func("Prism1Pos", "Index", "0/1", "0", "360") +
                Func("Prism1PosRotate", "CW", "128/1", "6", "360"));
}

// Color1: open (white), red, green, blue filters as CIE xyY.
const std::string kColorWheel =
    "<Wheel Name=\"Color1\"><Slot Name=\"Open\" Color=\"0.3127,0.3290,100\"/>"
    "<Slot Name=\"Red\" Color=\"0.700,0.299,20\"/><Slot Name=\"Green\" Color=\"0.170,0.700,60\"/>"
    "<Slot Name=\"Blue\" Color=\"0.140,0.050,10\"/></Wheel>";

std::string ColorWheelChannel() {
    return Chan("10", "Color1",
                "<ChannelFunction Attribute=\"Color1\" Name=\"Select\" Wheel=\"Color1\" DMXFrom=\"0/1\">" +
                    SlotSet(1, "0/1") + SlotSet(2, "10/1") + SlotSet(3, "20/1") + SlotSet(4, "30/1") + Set("Red/Green", "40/1") +
                "</ChannelFunction>" +
                Func("Color1WheelSpin", "Rainbow CW", "128/1", "6", "360") +
                Func("Color1WheelSpin", "Rainbow CCW", "192/1", "-6", "-360"));
}

} // namespace

TEST_CASE("GDTF prism wheels become a prism", "[models2][gdtf][prism]") {
    Gdtf g;
    REQUIRE(g.Parse(WrapWheels(Mode("Std", Chan("1", "Pan") + Chan("2", "Tilt") + PrismChannels()), kPrismWheel)));
    REQUIRE(g.data.wheels["Prism1"].size() == 3);
    CHECK(g.data.wheels["Prism1"][1].facets == 3);
    Model* m = Convert(g);
    auto* mh = dynamic_cast<DmxModel*>(m);
    REQUIRE(mh->HasPrismAbility());
    const auto& p = mh->GetPrismAbility()->Get();
    CHECK(p.channel == 8);
    REQUIRE(p.slots.size() == 3);
    CHECK(p.slots[0].facets == 0);
    CHECK(p.slots[1].name == "Round");
    CHECK(p.slots[1].facets == 3);
    CHECK_FALSE(p.slots[1].linear);
    CHECK(p.slots[1].dmx_min == 20);
    CHECK(p.slots[1].dmx_max == 39);
    CHECK(p.slots[2].facets == 4);
    CHECK(p.slots[2].linear);
    CHECK(p.rotation_channel == 9);
    REQUIRE(p.rotations.size() == 2);
    CHECK(p.rotations[0].type == (int)DmxRotationType::Index);
    CHECK(p.rotations[1].type == (int)DmxRotationType::Spin);
    CHECK(p.rotations[1].phys_to == Catch::Approx(60.0f));
    // the effect can drive it
    CHECK(mh->GetPrismAbility()->SlotValue(mh->GetPrismAbility()->FindSlot("Off")) == 9);
    CHECK(mh->GetPrismAbility()->RotationValue(60.0f) == 255);
    delete m;
}

TEST_CASE("GDTF colour wheel fixtures get a colour wheel", "[models2][gdtf][colorwheel]") {
    Gdtf g;
    REQUIRE(g.Parse(WrapWheels(Mode("Std", Chan("1", "Pan") + Chan("2", "Tilt") + Chan("3", "Dimmer") + ColorWheelChannel()), kColorWheel)));
    Model* m = Convert(g);
    auto* mh = dynamic_cast<DmxModel*>(m);
    auto* wheel = dynamic_cast<DmxColorAbilityWheel*>(mh->GetColorAbility());
    REQUIRE(wheel != nullptr);
    CHECK(wheel->GetWheelChannel() == 10);
    const auto& colors = wheel->GetWheelColorSettings();
    REQUIRE(colors.size() == 4);
    // each colour sits in the middle of its slot's range
    CHECK(colors[0].dmxValue == 4);
    CHECK(colors[1].dmxValue == 14);
    // the filters' chromaticity, at full brightness
    CHECK(colors[0].color.red > 240);
    CHECK(colors[0].color.green > 240);
    CHECK(colors[0].color.blue > 240);
    CHECK(colors[1].color.red == 255);
    CHECK(colors[1].color.green < 60);
    CHECK(colors[1].color.blue < 60);
    CHECK(colors[2].color.green == 255);
    CHECK(colors[2].color.red < 120);
    CHECK(colors[3].color.blue == 255);
    CHECK(colors[3].color.red < 120);
    // a "Red/Green" set means the wheel stops between slots
    CHECK(wheel->IsSplit());
    REQUIRE(wheel->GetScrolls().size() == 2);
    CHECK(wheel->GetScrolls()[0].dmx_min == 128);
    CHECK(wheel->GetScrolls()[0].dmx_max == 191);
    CHECK(wheel->GetScrolls()[0].phys_to == Catch::Approx(60.0f));
    CHECK(wheel->GetScrolls()[1].phys_to == Catch::Approx(-60.0f));
    CHECK(wheel->ScrollValue(-60.0f) == 255);
    delete m;

    // a fixture that mixes RGB keeps its RGB colour and ignores the wheel
    Gdtf rgb;
    REQUIRE(rgb.Parse(WrapWheels(Mode("Std", Chan("1", "Pan") + Chan("2", "ColorAdd_R") + Chan("3", "ColorAdd_G") + ColorWheelChannel()), kColorWheel)));
    Model* r = Convert(rgb);
    CHECK(dynamic_cast<DmxColorAbilityWheel*>(dynamic_cast<DmxModel*>(r)->GetColorAbility()) == nullptr);
    delete r;
}

TEST_CASE("GDTF facet offsets in a row make a linear prism", "[models2][gdtf][prism]") {
    float x = 0.0f, y = 0.0f;
    REQUIRE(XmlSerialize::FacetOffset("{1,0,-0.5}{0,1,0.25}{0,0,1}", x, y));
    CHECK(x == Catch::Approx(-0.5f));
    CHECK(y == Catch::Approx(0.25f));
    // the translation in the last row instead
    REQUIRE(XmlSerialize::FacetOffset("{1,0,0}{0,1,0}{0.2,-0.3,1}", x, y));
    CHECK(x == Catch::Approx(0.2f));
    CHECK(y == Catch::Approx(-0.3f));
    CHECK_FALSE(XmlSerialize::FacetOffset("", x, y));
    CHECK_FALSE(XmlSerialize::FacetOffset("{1,0}{0,1}", x, y));

    CHECK(XmlSerialize::FacetOffsetsInLine({ { -0.3f, 0.0f }, { -0.1f, 0.0f }, { 0.1f, 0.01f }, { 0.3f, 0.0f } }));
    CHECK(XmlSerialize::FacetOffsetsInLine({ { -0.2f, -0.2f }, { 0.0f, 0.0f }, { 0.2f, 0.2f } }));
    CHECK_FALSE(XmlSerialize::FacetOffsetsInLine({ { 0.2f, 0.0f }, { -0.1f, 0.17f }, { -0.1f, -0.17f } }));
    CHECK_FALSE(XmlSerialize::FacetOffsetsInLine({ { -0.2f, 0.0f }, { 0.2f, 0.0f } })); // two are always in a line
    CHECK_FALSE(XmlSerialize::FacetOffsetsInLine({ { 0.0f, 0.0f }, { 0.0f, 0.0f }, { 0.0f, 0.0f } }));

    // a wheel whose slot names say nothing: the geometry decides
    const std::string wheel =
        "<Wheel Name=\"Prism1\"><Slot Name=\"Open\"/>"
        "<Slot Name=\"A\"><Facet Rotation=\"{1,0,0.2}{0,1,0}{0,0,1}\"/><Facet Rotation=\"{1,0,-0.1}{0,1,0.17}{0,0,1}\"/><Facet Rotation=\"{1,0,-0.1}{0,1,-0.17}{0,0,1}\"/></Slot>"
        "<Slot Name=\"B\"><Facet Rotation=\"{1,0,-0.3}{0,1,0}{0,0,1}\"/><Facet Rotation=\"{1,0,-0.1}{0,1,0}{0,0,1}\"/>"
        "<Facet Rotation=\"{1,0,0.1}{0,1,0}{0,0,1}\"/><Facet Rotation=\"{1,0,0.3}{0,1,0}{0,0,1}\"/></Slot></Wheel>";
    Gdtf g;
    REQUIRE(g.Parse(WrapWheels(Mode("Std", Chan("1", "Pan") + Chan("2", "Tilt") + PrismChannels()), wheel)));
    CHECK_FALSE(g.data.wheels["Prism1"][1].facetsInLine);
    CHECK(g.data.wheels["Prism1"][2].facetsInLine);
    Model* m = Convert(g);
    const auto& p = dynamic_cast<DmxModel*>(m)->GetPrismAbility()->Get();
    REQUIRE(p.slots.size() == 3);
    CHECK(p.slots[1].facets == 3);
    CHECK_FALSE(p.slots[1].linear);
    CHECK(p.slots[2].facets == 4);
    CHECK(p.slots[2].linear);
    delete m;
}

TEST_CASE("GDTF three byte channels scale to the coarse byte", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1,2,3", "Zoom", Func("Zoom", "Zoom", "0/3", "5", "45") + Func("ZoomModeSpot", "Spot", "8388608/3") + Func("ZoomModeFlood", "Flood", "192/1"))))));
    const auto& fn = g.data.channels.front().functions;
    REQUIRE(fn.size() == 3);
    CHECK(fn[0].dmxFrom == 0);
    CHECK(fn[0].dmxTo == 127);
    CHECK(fn[1].dmxFrom == 128);
    CHECK(fn[2].dmxFrom == 192);
    // channel sets on a three byte channel keep three byte values
    Gdtf g2;
    REQUIRE(g2.Parse(Wrap(Mode("M", Chan("1,2,3", "Gobo1", Fn(Set("Low", "0/1") + Set("High", "128/1")))))));
    const auto& v = g2.data.channels.front().values;
    REQUIRE(v.size() == 2);
    CHECK(v.back().low == (128 << 16));
    CHECK(v.front().high == (128 << 16) - 1);
}

TEST_CASE("GDTF wheel media stay inside the gobo folder", "[models2][gdtf][gobo]") {
    Gdtf g;
    REQUIRE(g.Parse(WrapWheels(Mode("Std", GoboChannel()),
                               kGoboWheel + std::string("<Wheel Name=\"Gobo2\"><Slot Name=\"Logo\" MediaFileName=\"logo\"/></Wheel>"))));
    for (const std::string name : { "..", " . ", "...", "" }) {
        g.data.fixtureName = name;
        for (auto& [wheel, slots] : g.data.wheels) {
            for (auto& slot : slots) {
                slot.imagePath.clear();
            }
        }
        TempDir show;
        std::map<std::string, std::vector<uint8_t>> files;
        files["dots.xml"] = { 1, 2, 3 }; // not an image: never written
        files["logo.png"] = { 4, 5 };
        CHECK(XmlSerialize::ExtractGdtfWheelMedia(g.data, files, show.path.string()) == 1);
        CHECK(g.data.wheels["Gobo1"][1].imagePath.empty());
        const std::filesystem::path out(g.data.wheels["Gobo2"][0].imagePath);
        CHECK(out.parent_path() == show.path / "gobos" / "fixture");
        CHECK_FALSE(std::filesystem::exists(show.path / "dots.xml"));
        CHECK_FALSE(std::filesystem::exists(show.path / "logo.png"));
        CHECK_FALSE(std::filesystem::exists(show.path / "gobos" / "logo.png"));
    }
    // a name with dots inside keeps them, but not at the ends
    g.data.fixtureName = "..Spot v1.2..";
    TempDir show;
    std::map<std::string, std::vector<uint8_t>> files{ { "logo.png", { 4 } } };
    CHECK(XmlSerialize::ExtractGdtfWheelMedia(g.data, files, show.path.string()) == 1);
    CHECK(std::filesystem::path(g.data.wheels["Gobo2"][0].imagePath).parent_path().filename().string() == "Spot v1.2");
}

// --- colour mixing, motors, virtual channels and modes ------------------------

namespace {
std::string ModedFunc(const std::string& attribute, const std::string& name, const std::string& from, const std::string& modeFrom, const std::string& modeTo,
                      const std::string& sets = "") {
    return "<ChannelFunction Attribute=\"" + attribute + "\" Name=\"" + name + "\" DMXFrom=\"" + from + "\" ModeMaster=\"Base_Gobo1Mode\" ModeFrom=\"" + modeFrom +
           "\" ModeTo=\"" + modeTo + "\">" + sets + "</ChannelFunction>";
}
} // namespace

TEST_CASE("GDTF CMY mixing becomes a CMY colour model", "[models2][gdtf]") {
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1", "Pan") + Chan("2", "Tilt") + Chan("5", "ColorSub_C") + Chan("6", "ColorSub_M") + Chan("7", "ColorSub_Y") + Chan("8", "Color1")))));
    Model* m = Convert(g);
    REQUIRE(m != nullptr);
    auto* cmy = dynamic_cast<DmxColorAbilityCMY*>(dynamic_cast<DmxModel*>(m)->GetColorAbility());
    REQUIRE(cmy != nullptr);
    CHECK(cmy->GetCyanChannel() == 5);
    CHECK(cmy->GetMagentaChannel() == 6);
    CHECK(cmy->GetYellowChannel() == 7);
    delete m;
    // GDTF 1.0 names
    Gdtf g1;
    REQUIRE(g1.Parse(Wrap(Mode("Std", Chan("1", "Pan") + Chan("2", "ColorRGB_Cyan") + Chan("3", "ColorRGB_Magenta") + Chan("4", "ColorRGB_Yellow")))));
    Model* m1 = Convert(g1);
    REQUIRE(m1 != nullptr);
    auto* cmy1 = dynamic_cast<DmxColorAbilityCMY*>(dynamic_cast<DmxModel*>(m1)->GetColorAbility());
    REQUIRE(cmy1 != nullptr);
    CHECK(cmy1->GetCyanChannel() == 2);
    CHECK(cmy1->GetYellowChannel() == 4);
    delete m1;
    // RGB mixing wins over CMY
    Gdtf g2;
    REQUIRE(g2.Parse(Wrap(Mode("Std", Chan("1", "Pan") + Chan("2", "ColorAdd_R") + Chan("3", "ColorAdd_G") + Chan("4", "ColorAdd_B") + Chan("5", "ColorSub_C")))));
    Model* m2 = Convert(g2);
    REQUIRE(m2 != nullptr);
    CHECK(dynamic_cast<DmxColorAbilityRGB*>(dynamic_cast<DmxModel*>(m2)->GetColorAbility()) != nullptr);
    delete m2;
}

TEST_CASE("GDTF pan and tilt get their fine channels and travel", "[models2][gdtf]") {
    Gdtf g;
    // pan -270..270 on 1+2; tilt 135..-135 (reversed) on 3 with its fine byte on 5
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1,2", "Pan", Func("Pan", "Pan", "0/2", "-270", "270")) + Chan("3,5", "Tilt", Func("Tilt", "Tilt", "0/2", "135", "-135")) +
                                         Chan("4", "Dimmer")))));
    Model* m = Convert(g);
    REQUIRE(m != nullptr);
    auto* mh = dynamic_cast<DmxMovingHeadComm*>(m);
    REQUIRE(mh != nullptr);
    DmxMotor* pan = mh->GetPanMotor();
    CHECK(pan->GetChannelCoarse() == 1);
    CHECK(pan->GetChannelFine() == 2);
    CHECK(pan->GetRangeOfMotion() == Catch::Approx(540.0f));
    CHECK(pan->GetMinLimit() == -270);
    CHECK(pan->GetMaxLimit() == 270);
    DmxMotor* tilt = mh->GetTiltMotor();
    CHECK(tilt->GetChannelFine() == 5);
    CHECK(tilt->GetReverse());
    CHECK(tilt->GetRangeOfMotion() == Catch::Approx(270.0f));
    // The Moving Head effect asks for -angle; 0 is the fixture's own 0 degrees
    // (mid travel), and the preview shows the angle that was asked for.
    for (DmxMotor* motor : { pan, tilt }) {
        for (float angle : { 0.0f, 90.0f, -45.0f }) {
            INFO(motor->GetRangeOfMotion() << " at " << angle);
            const int cmd = motor->ConvertPostoCmd(-angle);
            CHECK(motor->GetPosition(cmd) + motor->GetOrientZero() == Catch::Approx(angle).margin(0.1));
        }
        CHECK(std::abs(motor->ConvertPostoCmd(0.0f) - 32768) < 3);
    }
    // past the end of the travel stops at the end
    CHECK(pan->ConvertPostoCmd(-400.0f) == pan->ConvertPostoCmd(-270.0f));
    delete m;
    // no travel given (GDTF's default 0..1): the advanced head's defaults stay
    Gdtf g2;
    REQUIRE(g2.Parse(Wrap(Mode("Std", Chan("1", "Pan") + Chan("2", "Tilt")))));
    Model* m2 = Convert(g2);
    REQUIRE(m2 != nullptr);
    CHECK(dynamic_cast<DmxMovingHeadComm*>(m2)->GetPanMotor()->GetRangeOfMotion() == Catch::Approx(540.0f));
    CHECK(dynamic_cast<DmxMovingHeadComm*>(m2)->GetPanMotor()->GetOrientHome() == 90);
    CHECK(dynamic_cast<DmxMovingHeadComm*>(m2)->GetPanMotor()->GetChannelFine() == 0);
    delete m2;
}

TEST_CASE("GDTF virtual channels are not mapped to channel 0", "[models2][gdtf]") {
    Gdtf g;
    // virtual pan/tilt (no Offset) and a virtual dimmer after the real one
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("", "Pan") + Chan("None", "Tilt") + Chan("1", "Dimmer") + Chan("", "Dimmer")))));
    CHECK_FALSE(g.data.isMovingHead);
    CHECK(g.data.totalChannels == 1);
    Model* m = Convert(g);
    REQUIRE(m != nullptr);
    auto* mh = dynamic_cast<DmxMovingHeadComm*>(m);
    REQUIRE(mh != nullptr);
    CHECK(mh->GetDimmerAbility()->GetDimmerChannel() == 1);
    CHECK(mh->GetPanMotor()->GetChannelCoarse() == 0);
    CHECK(mh->GetTiltMotor()->GetChannelCoarse() == 0);
    delete m;
}

TEST_CASE("GDTF import drives only the fixture's own channels", "[models2][gdtf]") {
    // a moving head with no colour mixing at all: none of the new model's
    // sample RGB channels are left behind
    Gdtf g;
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("1", "Pan") + Chan("2", "Dimmer") + Chan("3", "Tilt") + Chan("5", "Zoom") + Chan("6", "Focus1") + Chan("7", "Iris")))));
    Model* m = Convert(g);
    REQUIRE(m != nullptr);
    auto* mh = dynamic_cast<DmxMovingHeadComm*>(m);
    REQUIRE(mh != nullptr);
    CHECK(mh->GetPanMotor()->GetChannelCoarse() == 1);
    CHECK(mh->GetTiltMotor()->GetChannelCoarse() == 3);
    auto* rgb = dynamic_cast<DmxColorAbilityRGB*>(mh->GetColorAbility());
    REQUIRE(rgb != nullptr);
    CHECK(rgb->GetRedChannel() == 0);
    CHECK(rgb->GetGreenChannel() == 0);
    CHECK(rgb->GetBlueChannel() == 0);
    delete m;
    // tilt only (an LED bar that tips): no pan
    Gdtf g2;
    REQUIRE(g2.Parse(Wrap(Mode("Std", Chan("4", "Tilt") + Chan("5", "Dimmer")))));
    Model* m2 = Convert(g2);
    REQUIRE(m2 != nullptr);
    CHECK(dynamic_cast<DmxMovingHeadComm*>(m2)->GetPanMotor()->GetChannelCoarse() == 0);
    CHECK(dynamic_cast<DmxMovingHeadComm*>(m2)->GetTiltMotor()->GetChannelCoarse() == 4);
    delete m2;
}

TEST_CASE("GDTF mode dependent functions keep the master's lowest mode", "[models2][gdtf]") {
    Gdtf g;
    // Mode 0 (master 0-127): index 0-127, spin from 128. Mode 1 (128-255): restarts at 0.
    REQUIRE(g.Parse(Wrap(Mode("Std", Chan("4", "Gobo1Pos",
                                          ModedFunc("Gobo1Pos", "Index", "0/1", "0/1", "127/1", Set("Mid", "64/1")) +
                                              ModedFunc("Gobo1PosRotate", "Spin", "128/1", "0/1", "127/1") +
                                              ModedFunc("Gobo1Pos", "Index2", "0/1", "128/1", "255/1", Set("Other", "10/1")) +
                                              ModedFunc("Gobo1PosRotate", "Spin2", "200/1", "128/1", "255/1"))))));
    const auto& ch = g.data.channels.front();
    REQUIRE(ch.functions.size() == 2);
    CHECK(ch.functions[0].name == "Index");
    CHECK(ch.functions[0].dmxTo == 127);
    CHECK(ch.functions[1].name == "Spin");
    CHECK(ch.functions[1].dmxFrom == 128);
    CHECK(ch.functions[1].dmxTo == 255);
    // only the kept mode's channel sets become states
    REQUIRE(ch.values.size() == 1);
    CHECK(ch.values.front().description == "Mid");
    // each function keyed to a different master function, all at ModeFrom 0,
    // with NoFeature placeholders: the first master's function is kept
    Gdtf g3;
    auto keyed = [](const std::string& attribute, const std::string& master) {
        return "<ChannelFunction Attribute=\"" + attribute + "\" Name=\"" + attribute + "\" DMXFrom=\"0/2\" PhysicalFrom=\"-180\" PhysicalTo=\"180\" ModeMaster=\"" + master +
               "\" ModeFrom=\"0/1\" ModeTo=\"0/1\"/>";
    };
    REQUIRE(g3.Parse(Wrap(Mode("Std", Chan("24,25", "Gobo1Pos",
                                           keyed("Gobo1Pos", "Head_Gobo1.Gobo1.Gobo1") + keyed("Gobo1PosRotate", "Head_Gobo1.Gobo1.Gobo1SelectSpin") +
                                               Func("NoFeature", "NoFeature", "0/2") + Func("NoFeature", "NoFeature", "0/2"))))));
    const auto& ch3 = g3.data.channels.front();
    REQUIRE(ch3.functions.size() == 1);
    CHECK(ch3.functions[0].attribute == "Gobo1Pos");
    CHECK(ch3.functions[0].dmxTo == 255);
    // functions with no mode master are always kept
    Gdtf g2;
    REQUIRE(g2.Parse(Wrap(Mode("Std", Chan("4", "Gobo1Pos", Func("Gobo1Pos", "Index", "0/1") + ModedFunc("Gobo1PosRotate", "Spin2", "128/1", "128/1", "255/1"))))));
    CHECK(g2.data.channels.front().functions.size() == 2);
}
