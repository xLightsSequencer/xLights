#include <list>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "XmlSerializer/GdtfParser.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "outputs/OutputManager.h"

namespace {

struct GdtfStates {
    OutputManager om;
    ModelManager mm{ &om };
    pugi::xml_document doc;
    XmlSerialize::GdtfModelData data;
    bool cancelled = false;

    Model* Import(const std::string& channels) {
        std::string xml = "<GDTF DataVersion=\"1.1\"><FixtureType Name=\"Test\"><DMXModes><DMXMode Name=\"Std\"><DMXChannels>" +
                          channels + "</DMXChannels></DMXMode></DMXModes></FixtureType></GDTF>";
        REQUIRE(doc.load_string(xml.c_str()));
        REQUIRE(XmlSerialize::ParseGdtfDescriptionXml(doc, mm, nullptr, cancelled, data));
        Model* existing = mm.CreateDefaultModel("Custom", "1");
        return XmlSerialize::CreateDmxModelFromGdtfData(existing, data, mm);
    }
};

std::string StateChan(const std::string& offset, const std::string& attribute, const std::string& sets) {
    return "<DMXChannel Offset=\"" + offset + "\"><LogicalChannel Attribute=\"" + attribute +
           "\"><ChannelFunction Name=\"f\">" + sets + "</ChannelFunction></LogicalChannel></DMXChannel>";
}

std::string StateSet(const std::string& name, const std::string& from) {
    return "<ChannelSet Name=\"" + name + "\" DMXFrom=\"" + from + "\"/>";
}

const std::string PanTilt = "<DMXChannel Offset=\"1\"><LogicalChannel Attribute=\"Pan\"/></DMXChannel>"
                            "<DMXChannel Offset=\"2\"><LogicalChannel Attribute=\"Tilt\"/></DMXChannel>";

} // namespace

TEST_CASE("GDTF channel-set states are node range states with their own colours", "[gdtf]") {
    GdtfStates g;
    Model* m = g.Import(PanTilt + StateChan("3", "Color1", StateSet("Open", "0/1") + StateSet("Red", "40/1")));
    REQUIRE(m != nullptr);

    const auto& states = m->GetStateInfo();
    auto it = states.find("Color1");
    REQUIRE(it != states.end());
    CHECK(it->second.count("Type") == 1);
    if (it->second.count("Type")) {
        CHECK(it->second.at("Type") == "NodeRange");
    }
    CHECK(it->second.count("CustomColors") == 1);
    if (it->second.count("CustomColors")) {
        CHECK(it->second.at("CustomColors") == "1");
    }

    const auto& nodes = m->GetStateInfoNodes();
    auto nit = nodes.find("Color1");
    REQUIRE(nit != nodes.end());
    auto sit = nit->second.find("s2");
    REQUIRE(sit != nit->second.end());
    CHECK(sit->second == std::list<int>{ 2 });
    delete m;
}

TEST_CASE("GDTF channel-set states on a 16-bit channel get a valid colour", "[gdtf]") {
    GdtfStates g;
    Model* m = g.Import(PanTilt + StateChan("3,4", "Zoom", StateSet("Wide", "0/1") + StateSet("Narrow", "40/1")));
    REQUIRE(m != nullptr);

    const auto& states = m->GetStateInfo();
    auto it = states.find("Zoom");
    REQUIRE(it != states.end());
    CHECK(it->second.at("s1-Color") == "#000000");
    CHECK(it->second.at("s2-Color") == "#282828");
    CHECK(it->second.at("s2") == "3");
    delete m;
}
