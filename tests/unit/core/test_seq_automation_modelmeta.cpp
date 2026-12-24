#include "test_seq_automation_common.h"

#include "utils/LayoutRecords.h"

#include <catch2/catch_approx.hpp>
#include <pugixml.hpp>
#include <cmath>
#include <set>

// describeModelType (what a model type's attributes mean), the DMX / emitter
// additions to getModelInfo, and the layout's real-world scale (getLayout
// "scale" and the "units" of setModelLocation / addModel).

using namespace seqauto_test;
using Catch::Approx;

namespace {

struct MetaFixture : AutoFixture {
    json Info(const std::string& name) {
        auto r = Run("getModelInfo", { { "model", name } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        REQUIRE(r.body["models"].size() == 1);
        return r.body["models"][0];
    }
};

// The layout of AutoFixture plus a ruler: 100 world units long, standing for
// 10 feet, so a foot is 10 world units.
struct RulerShow {
    TempDir dir;
    FixFileReset reset;
    RulerShow() {
        dir.Write("xlights_networks.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb version=\"2\"/>\n");
        dir.Write("xlights_rgbeffects.xml",
                  "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb>\n<models>\n"
                  "<model name=\"Tree\" DisplayAs=\"Tree\" StartChannel=\"1\" NumStrings=\"4\" NodesPerString=\"10\" "
                  "WorldPosX=\"50\" WorldPosY=\"20\" WorldPosZ=\"0\" ScaleX=\"1\" ScaleY=\"1\" ScaleZ=\"1\"/>\n"
                  "<model name=\"Line\" DisplayAs=\"Single Line\" StartChannel=\"400\" NumStrings=\"1\" NodesPerString=\"4\" "
                  "WorldPosX=\"0\" WorldPosY=\"10\" WorldPosZ=\"5\" X2=\"40\" Y2=\"0\" Z2=\"0\"/>\n"
                  "</models>\n<view_objects>\n"
                  "<view_object name=\"Tape\" DisplayAs=\"Ruler\" Units=\"4\" Length=\"10\" WorldPosX=\"0\" WorldPosY=\"0\" WorldPosZ=\"0\" X2=\"100\" Y2=\"0\" Z2=\"0\"/>\n"
                  "</view_objects>\n</xrgb>\n");
    }
};

struct RulerFixture {
    RulerShow show;
    HeadlessRenderContext ctx;
    SequenceElements& se;
    TestHost host;
    RulerFixture() : se(ctx.GetSequenceElements()), host(ctx) {
        if (!spdlog::get("work")) spdlog::register_logger(std::make_shared<spdlog::logger>("work", std::make_shared<spdlog::sinks::null_sink_mt>()));
        REQUIRE(ctx.LoadShowFolder(show.dir.path.string()));
        se.SetViewsManager(&ctx._sequenceViewManager);
        se.SetFrequency(40);
    }
    SeqAutomationResult Run(const std::string& cmd, const json& args = json::object()) {
        auto r = RunSeqAutomation(host, cmd, args);
        REQUIRE(r.has_value());
        return *r;
    }
    json Loc(const std::string& name) {
        auto r = Run("getLayout", { { "names", json::array({ name }) } });
        REQUIRE(r.code == 200);
        return r.body["items"][0]["location"];
    }
};

double D(const json& v) { return v.get<double>(); }

} // namespace

TEST_CASE("describeModelType's keys match what each type serializes", "[automation][layout][modelmeta]") {
    MetaFixture f;
    auto list = f.Run("listModelTypes");
    REQUIRE(list.code == 200);
    REQUIRE(list.body["types"].size() >= 30);
    int described = 0;
    for (const auto& t : list.body["types"]) {
        const std::string type = t["type"];
        const json defaults = t["defaults"];
        auto r = f.Run("describeModelType", { { "type", type } });
        INFO(type << ": " << r.body.dump());
        REQUIRE(r.code == 200);
        CHECK(r.body["type"] == type);
        CHECK_FALSE(r.body["location"].get<std::string>().empty());
        CHECK_FALSE(r.body["locationType"].get<std::string>().empty());
        CHECK(r.body["bufferStyles"].size() >= 1);
        std::set<std::string> seen;
        auto check = [&](const json& attrs) {
            for (const auto& a : attrs) {
                const std::string key = a["key"];
                INFO(type << " " << key);
                CHECK(seen.insert(key).second);
                CHECK_FALSE(a["label"].get<std::string>().empty());
                CHECK_FALSE(a["description"].get<std::string>().empty());
                // Written by a default model, or declared optional (only present once set).
                CHECK((defaults.contains(key) || a.value("optional", false)));
                CHECK((a.contains("default") == defaults.contains(key)));
                if (defaults.contains(key)) CHECK(a["default"] == defaults[key]);
                if (a["valueType"] == "enum") {
                    REQUIRE(a.contains("choices"));
                    if (defaults.contains(key)) {
                        bool inChoices = false;
                        for (const auto& c : a["choices"]) inChoices |= c["value"] == defaults[key];
                        CHECK(inChoices);
                    }
                }
                if (a.contains("min")) CHECK(a["min"].get<double>() <= a["max"].get<double>());
                if (a["valueType"] == "bool") CHECK(a["values"].size() == 2);
            }
        };
        check(r.body["attributes"]);
        check(r.body["common"]);
        ++described;
    }
    CHECK(described == (int)list.body["types"].size());
}

TEST_CASE("describeModelType with no type lists the types and the common attributes; unknown types are 404", "[automation][layout][modelmeta]") {
    MetaFixture f;
    auto r = f.Run("describeModelType");
    REQUIRE(r.code == 200);
    CHECK(r.body["types"].size() >= 30);
    bool hasStringType = false;
    for (const auto& a : r.body["common"]) hasStringType |= a["key"] == "StringType";
    CHECK(hasStringType);
    CHECK(f.Run("describeModelType", { { "type", "Nope" } }).code == 404);
    CHECK(f.Run("listModelTypes").body["msg"].get<std::string>().find("describeModelType") != std::string::npos);
}

TEST_CASE("describeModelType leaves nothing a DMX colour type, fixed channel or superstring stores undescribed", "[automation][layout][modelmeta]") {
    MetaFixture f;
    for (const char* colorType : { "0", "1", "2" }) {
        INFO("DmxColorType " << colorType);
        const std::string name = std::string("Fixture") + colorType;
        const char* type = *colorType == '0' ? "DmxGeneral" : "DmxMovingHead";
        json attrs = { { "DmxColorType", colorType }, { "DmxChannelCount", "12" }, { "DmxPresetChannel0", "9" }, { "DmxPresetValue0", "200" }, { "DmxPresetDesc0", "Mode" } };
        if (*colorType == '0') attrs.update({ { "DmxRedBrightness", "80" }, { "DmxWhiteGamma", "2" } });
        if (*colorType == '1') attrs.update({ { "DmxColorWheelChannel", "3" }, { "DmxDimmerChannel", "4" }, { "DmxColorWheelColor0", "#ff0000" }, { "DmxColorWheelDMX0", "20" },
                                              { "DmxColorWheelSplit", "1" }, { "DmxColorWheelScroll0Min", "200" }, { "DmxColorWheelScroll0Max", "255" }, { "DmxColorWheelScroll0From", "5" }, { "DmxColorWheelScroll0To", "60" } });
        if (*colorType == '2') attrs.update({ { "DmxCyanChannel", "5" }, { "DmxMagentaChannel", "6" }, { "DmxYellowChannel", "7" } });
        auto add = f.Run("addModel", { { "type", type }, { "name", name }, { "attributes", attrs } });
        INFO(add.body.dump());
        REQUIRE(add.code == 200);
        std::set<std::string> described;
        auto d = f.Run("describeModelType", { { "type", type } });
        for (const char* part : { "attributes", "common" }) {
            for (const auto& a : d.body[part]) described.insert(a["key"].get<std::string>());
        }
        // The model as it saves itself: the values survived and each has a description.
        Collab::LayoutFiles files;
        REQUIRE(f.host.SerializeLayout(files));
        pugi::xml_document doc;
        REQUIRE(doc.load_string(files.rgbEffects.c_str()));
        pugi::xml_node rec = doc.document_element().child("models").find_child_by_attribute("model", "name", name.c_str());
        REQUIRE(rec);
        for (const auto& [k, v] : attrs.items()) {
            INFO(k);
            CHECK(described.count(k));
            CHECK(std::string(rec.attribute(k.c_str()).value()).rfind(k.rfind("DmxColorWheelColor", 0) == 0 ? "#" : v.get<std::string>(), 0) == 0);
        }
        for (pugi::xml_attribute a : rec.attributes()) {
            const std::string k = a.name();
            if (k.rfind("DmxColor", 0) != 0 && k.rfind("DmxPreset", 0) != 0 && k.find("Channel") == std::string::npos) continue;
            INFO(k);
            CHECK(described.count(k));
        }
    }
    REQUIRE(f.Run("addModel", { { "type", "Single Line" }, { "name", "Super" }, { "attributes", { { "StringType", "Superstring" }, { "SuperStringColour0", "#ff0000" }, { "SuperStringColour1", "#ffff00" } } } }).code == 200);
    CHECK(f.host.LayoutText().find("SuperStringColour1") != std::string::npos);
    CHECK(f.Run("describeModelType").body["common"].dump().find("SuperStringColour0") != std::string::npos);
}

TEST_CASE("describeModelType only offers colour types the model keeps", "[automation][layout][modelmeta]") {
    MetaFixture f;
    for (const char* type : { "DmxGeneral", "DmxFloodlight", "DmxFloodArea", "DmxSkull", "DmxMovingHead", "DmxMovingHeadAdv" }) {
        auto d = f.Run("describeModelType", { { "type", type } });
        REQUIRE(d.code == 200);
        std::set<std::string> offered;
        for (const auto& a : d.body["attributes"]) {
            if (a["key"] != "DmxColorType") continue;
            for (const auto& c : a["choices"]) offered.insert(c["value"].get<std::string>());
        }
        for (const char* ct : { "0", "1", "2", "3" }) {
            INFO(type << " " << ct);
            const std::string name = std::string(type) + ct;
            REQUIRE(f.Run("addModel", { { "type", type }, { "name", name }, { "attributes", { { "DmxColorType", ct } } } }).code == 200);
            auto rec = f.Run("getLayoutRecord", { { "name", name } });
            INFO(rec.body.dump());
            REQUIRE(rec.code == 200);
            CHECK((rec.body.dump().find("\"DmxColorType\":\"" + std::string(ct) + "\"") != std::string::npos) == (offered.count(ct) == 1));
        }
    }
}

TEST_CASE("describeModelType describes every attribute a group stores", "[automation][layout][modelmeta]") {
    MetaFixture f;
    auto d = f.Run("describeModelType", { { "type", "ModelGroup" } });
    REQUIRE(d.code == 200);
    std::map<std::string, json> byKey;
    for (const auto& a : d.body["attributes"]) CHECK(byKey.emplace(a["key"].get<std::string>(), a).second);
    json attrs = { { "XCentreOffset", "250" }, { "YCentreOffset", "-100" }, { "centreDefined", "1" }, { "centrex", "12" }, { "centrey", "8" }, { "centreMinx", "1" },
                   { "centreMiny", "2" }, { "centreMaxx", "30" }, { "centreMaxy", "20" }, { "TagColour", "#00ff00" }, { "GridSize", "300" } };
    auto r = f.Run("setGroup", { { "name", "Every" }, { "create", true }, { "members", json::array({ "Grid" }) }, { "attributes", attrs } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    Collab::LayoutFiles files;
    REQUIRE(f.host.SerializeLayout(files));
    pugi::xml_document doc;
    REQUIRE(doc.load_string(files.rgbEffects.c_str()));
    pugi::xml_node rec = doc.document_element().child("modelGroups").find_child_by_attribute("modelGroup", "name", "Every");
    REQUIRE(rec);
    for (const auto& [k, v] : attrs.items()) {
        INFO(k);
        CHECK(rec.attribute(k.c_str()));
    }
    for (pugi::xml_attribute a : rec.attributes()) {
        const std::string k = a.name();
        if (k == "name" || k == "DisplayAs" || k == "models" || LayoutRecords::IsBookkeepingAttribute(k)) continue;
        INFO(k);
        CHECK(byKey.count(k));
    }
    // Each style offered is one a group takes.
    for (const auto& c : byKey["layout"]["choices"]) {
        REQUIRE(f.Run("setGroup", { { "name", "Every" }, { "attributes", { { "layout", c["value"] } } } }).code == 200);
        REQUIRE(f.host.SerializeLayout(files));
        CHECK(files.rgbEffects.find("layout=\"" + c["value"].get<std::string>() + "\"") != std::string::npos);
    }
}

TEST_CASE("describeModelType describes the cold spark machine", "[automation][layout][modelmeta]") {
    MetaFixture f;
    auto r = f.Run("describeModelType", { { "type", "DmxColdSpark" } });
    REQUIRE(r.code == 200);
    std::map<std::string, json> byKey;
    for (const auto& a : r.body["attributes"]) byKey[a["key"]] = a;
    REQUIRE(byKey.count("ColdSparkWarmUp"));
    CHECK(byKey["ColdSparkWarmUp"]["default"] == "300");
    CHECK(byKey["ColdSparkWarmUp"]["max"].get<double>() == 1800);
    CHECK(byKey["ColdSparkWarmUp"]["units"] == "s");
    REQUIRE(byKey.count("ColdSparkArmOn"));
    CHECK(byKey["ColdSparkArmOn"]["default"] == "250");
    REQUIRE(byKey.count("EmitterHeight16Bit"));
    REQUIRE(byKey.count("EmitterMaxHeight"));
    CHECK(byKey["EmitterMaxHeight"]["units"] == "m");
    CHECK(r.body["location"].get<std::string>().find("nozzle") != std::string::npos);
    std::string notes;
    for (const auto& n : r.body["notes"]) notes += n.get<std::string>() + "\n";
    CHECK(notes.find("warm") != std::string::npos);
    CHECK(notes.find("Check Sequence") != std::string::npos);
    bool perHead = false;
    for (const auto& s : r.body["bufferStyles"]) {
        if (s["name"] == "Per Head") {
            perHead = true;
            CHECK_FALSE(s["description"].get<std::string>().empty());
        }
    }
    CHECK(perHead);
}

TEST_CASE("getModelInfo names a DMX model's channels and places an emitter's nozzles", "[automation][layout][modelmeta]") {
    MetaFixture f;
    auto add = f.Run("addModel", { { "type", "DmxColdSpark" }, { "name", "Sparks" }, { "center", { { "x", 10 }, { "y", 5 }, { "z", 0 } } },
                                   { "attributes", { { "ScaleX", "4" }, { "ScaleY", "6" }, { "ScaleZ", "1" }, { "StartChannel", "101" } } } });
    INFO(add.body.dump());
    REQUIRE(add.code == 200);
    const json info = f.Info("Sparks");

    // Two heads, each Height + Arm, per head.
    REQUIRE(info["channels"].size() == 4);
    CHECK(info["channels"][0]["name"] == "Head 1 Height");
    CHECK(info["channels"][0]["channel"] == 101);
    CHECK(info["channels"][0]["role"] == "height");
    CHECK(info["channels"][1]["name"] == "Head 1 Arm");
    CHECK(info["channels"][1]["channel"] == 102);
    CHECK(info["channels"][1]["role"] == "gate");
    CHECK(info["channels"][2]["name"] == "Head 2 Height");
    CHECK(info["channels"][3]["channel"] == 104);
    CHECK(info["channels"][3]["head"] == 2);

    // The box is 4 x 6 centred on (10, 5): its bottom edge is y = 2, the nozzles
    // sit 3% of the height above it, and head 1 / 2 are a quarter of the width
    // either side of the middle.
    const json heads = info["emitter"]["headPositions"];
    REQUIRE(heads.size() == 2);
    CHECK(D(heads[0]["nozzle"]["y"]) == Approx(2.0 + 0.03 * 6.0).margin(1e-3));
    CHECK(D(heads[0]["nozzle"]["x"]) == Approx(9.0).margin(1e-3));
    CHECK(D(heads[1]["nozzle"]["x"]) == Approx(11.0).margin(1e-3));
    // A vertical jet reaches the box's height above the nozzle.
    CHECK(D(heads[0]["reach"]["y"]) - D(heads[0]["nozzle"]["y"]) == Approx(6.0).margin(1e-3));
    CHECK(D(heads[0]["aim"]["y"]) == Approx(1.0).margin(1e-4));
    CHECK(heads[0]["channels"]["height"] == 101);
    CHECK(heads[0]["channels"]["gate"] == 102);
    CHECK(heads[1]["channels"]["height"] == 103);
    // 3 m of height drawn over 6 world units.
    CHECK(D(info["emitter"]["worldUnitsPerMetre"]) == Approx(2.0).margin(1e-4));

    bool perHead = false;
    for (const auto& s : info["bufferStyles"]) {
        if (s["name"] == "Per Head") {
            perHead = true;
            CHECK(s["width"] == 2);
            CHECK(s["height"] == 1);
        }
    }
    CHECK(perHead);

    // A model that is not DMX has no channel list but does have buffer styles.
    const json grid = f.Info("Grid");
    CHECK_FALSE(grid.contains("channels"));
    CHECK_FALSE(grid.contains("emitter"));
    CHECK(grid["bufferStyles"].size() >= 4);
}

TEST_CASE("getModelInfo aims a leaning emitter's heads", "[automation][layout][modelmeta]") {
    MetaFixture f;
    REQUIRE(f.Run("addModel", { { "type", "DmxFountain" }, { "name", "Jets" }, { "center", { { "x", 0 }, { "y", 0 }, { "z", 0 } } },
                                { "attributes", { { "ScaleX", "5" }, { "ScaleY", "3" }, { "ScaleZ", "1" }, { "EmitterFixedTilt", "30" }, { "EmitterFixedPan", "0" } } } })
                .code == 200);
    const json info = f.Info("Jets");
    const json h = info["emitter"]["headPositions"][0];
    // Tilted 30 degrees toward +x: the aim leans right and up.
    CHECK(D(h["aim"]["x"]) == Approx(0.5).margin(1e-3));
    CHECK(D(h["aim"]["y"]) == Approx(std::cos(30.0 * 3.14159265 / 180.0)).margin(1e-3));
    CHECK(D(h["reach"]["x"]) > D(h["nozzle"]["x"]));
    CHECK(info["channels"][0]["name"] == "Nozzle 1 Height");
}

TEST_CASE("getModelInfo names a snow machine's fan channel and describes the new machines", "[automation][layout][modelmeta][snow]") {
    MetaFixture f;
    REQUIRE(f.Run("addModel", { { "type", "DmxSnow" }, { "name", "Snow" }, { "center", { { "x", 0 }, { "y", 0 }, { "z", 0 } } },
                                { "attributes", { { "StartChannel", "201" } } } })
                .code == 200);
    const json info = f.Info("Snow");
    REQUIRE(info["channels"].size() == 2);
    CHECK(info["channels"][0]["name"] == "Output");
    CHECK(info["channels"][1]["name"] == "Fan");
    CHECK(info["channels"][1]["role"] == "fan");
    CHECK(info["emitter"]["headPositions"][0]["channels"]["fan"] == 202);

    for (const char* type : { "DmxSnow", "DmxBubble" }) {
        INFO(type);
        auto r = f.Run("describeModelType", { { "type", type } });
        REQUIRE(r.code == 200);
        CHECK(r.body.dump().find("EmitterFanMode") != std::string::npos);
        CHECK(r.body.dump().find("EmitterDropHeight") != std::string::npos);
    }
}

TEST_CASE("getLayout reports the real-world scale from the ruler", "[automation][layout][scale]") {
    RulerFixture f;
    auto r = f.Run("getLayout");
    REQUIRE(r.code == 200);
    const json s = r.body["scale"];
    CHECK(s["ruler"] == "Tape");
    CHECK(s["rulerUnits"] == "ft");
    // 100 world units stand for 10 feet.
    CHECK(D(s["worldUnitsPerFoot"]) == Approx(10.0).margin(1e-3));
    CHECK(D(s["worldUnitsPerInch"]) == Approx(10.0 / 12.0).margin(1e-3));
    CHECK(D(s["worldUnitsPerMetre"]) == Approx(10.0 / 0.3048).margin(1e-2));
    CHECK(D(s["worldUnitsPerCentimetre"]) == Approx(10.0 / 30.48).margin(1e-3));
}

TEST_CASE("getLayout says so when there is no ruler", "[automation][layout][scale]") {
    MetaFixture f;
    auto r = f.Run("getLayout");
    REQUIRE(r.code == 200);
    const json s = r.body["scale"];
    CHECK(s["ruler"].is_null());
    CHECK(s["msg"].get<std::string>().find("addViewObject") != std::string::npos);
    CHECK_FALSE(s.contains("worldUnitsPerFoot"));
}

TEST_CASE("setModelLocation takes units through the ruler", "[automation][layout][scale]") {
    RulerFixture f;
    auto r = f.Run("setModelLocation", { { "changes", json::array({ { { "name", "Tree" }, { "units", "ft" }, { "center", { { "x", 3 }, { "y", 2.5 } } } } }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    json loc = f.Loc("Tree");
    CHECK(D(loc["center"]["x"]) == Approx(30.0).margin(1e-3));
    CHECK(D(loc["center"]["y"]) == Approx(25.0).margin(1e-3));
    CHECK(D(loc["center"]["z"]) == Approx(0.0).margin(1e-3));

    // Inches, and sizes.
    r = f.Run("setModelLocation", { { "changes", json::array({ { { "name", "Tree" }, { "units", "in" }, { "size", { { "width", 24 } } } } }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    loc = f.Loc("Tree");
    CHECK(D(loc["size"]["width"]) == Approx(20.0).margin(1e-3));
    // Positions given in world units are untouched by a change without units.
    r = f.Run("setModelLocation", { { "changes", json::array({ { { "name", "Tree" }, { "center", { { "x", 7 } } } } }) } });
    REQUIRE(r.code == 200);
    CHECK(D(f.Loc("Tree")["center"]["x"]) == Approx(7.0).margin(1e-3));

    // Two-point models convert their end points.
    r = f.Run("setModelLocation", { { "changes", json::array({ { { "name", "Line" }, { "units", "ft" }, { "start", { { "x", 1 }, { "y", 1 }, { "z", 0 } } }, { "end", { { "x", 5 }, { "y", 1 }, { "z", 0 } } } } }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    loc = f.Loc("Line");
    CHECK(D(loc["start"]["x"]) == Approx(10.0).margin(1e-3));
    CHECK(D(loc["end"]["x"]) == Approx(50.0).margin(1e-3));
    CHECK(D(loc["length"]) == Approx(40.0).margin(1e-3));

    // Metres.
    r = f.Run("setModelLocation", { { "changes", json::array({ { { "name", "Tree" }, { "units", "m" }, { "center", { { "x", 1 } } } } }) } });
    REQUIRE(r.code == 200);
    CHECK(D(f.Loc("Tree")["center"]["x"]) == Approx(10.0 / 0.3048).margin(1e-2));

    // Bad uses are refused and change nothing.
    const std::string before = f.host.LayoutText();
    CHECK(f.Run("setModelLocation", { { "changes", json::array({ { { "name", "Tree" }, { "units", "furlongs" }, { "center", { { "x", 1 } } } } }) } }).code == 400);
    CHECK(f.Run("setModelLocation", { { "changes", json::array({ { { "name", "Tree" }, { "units", "ft" }, { "scale", { { "x", 2 } } } } }) } }).code == 400);
    CHECK(f.host.LayoutText() == before);
}

TEST_CASE("units are refused without a ruler", "[automation][layout][scale]") {
    MetaFixture f;
    const std::string before = f.host.LayoutText();
    auto r = f.Run("setModelLocation", { { "changes", json::array({ { { "name", "Grid" }, { "units", "ft" }, { "center", { { "x", 3 } } } } }) } });
    INFO(r.body.dump());
    CHECK(r.code == 409);
    CHECK(r.body["msg"].get<std::string>().find("ruler") != std::string::npos);
    CHECK(f.host.LayoutText() == before);
    auto a = f.Run("addModel", { { "type", "Arches" }, { "name", "A1" }, { "units", "ft" }, { "center", { { "x", 3 }, { "y", 1 } } } });
    CHECK(a.code == 409);
    CHECK(f.host.LayoutText() == before);
}

TEST_CASE("addModel takes a center in real units", "[automation][layout][scale]") {
    RulerFixture f;
    auto r = f.Run("addModel", { { "type", "Matrix" }, { "name", "M1" }, { "units", "ft" }, { "center", { { "x", 4 }, { "y", 2 } } } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    json loc = f.Loc("M1");
    CHECK(D(loc["center"]["x"]) == Approx(40.0).margin(1e-3));
    CHECK(D(loc["center"]["y"]) == Approx(20.0).margin(1e-3));
    // Units may also sit inside center.
    r = f.Run("addModel", { { "type", "Matrix" }, { "name", "M2" }, { "center", { { "x", 6 }, { "y", 1 }, { "units", "ft" } } } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    loc = f.Loc("M2");
    CHECK(D(loc["center"]["x"]) == Approx(60.0).margin(1e-3));
    CHECK(D(loc["center"]["y"]) == Approx(10.0).margin(1e-3));
}

TEST_CASE("addViewObject takes a center in real units", "[automation][layout][scale]") {
    RulerFixture f;
    auto r = f.Run("addViewObject", { { "type", "Gridlines" }, { "name", "G1" }, { "units", "ft" }, { "center", { { "x", 2 }, { "y", 1 } } } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    auto g = f.Run("getLayout", { { "names", json::array({ "G1" }) } });
    REQUIRE(g.code == 200);
    const json loc = g.body["items"][0]["location"];
    CHECK(D(loc["center"]["x"]) == Approx(20.0).margin(1e-3));
    CHECK(D(loc["center"]["y"]) == Approx(10.0).margin(1e-3));
    r = f.Run("addViewObject", { { "type", "Gridlines" }, { "name", "G2" }, { "center", { { "x", 3 }, { "y", 1 }, { "units", "ft" } } } });
    REQUIRE(r.code == 200);
    g = f.Run("getLayout", { { "names", json::array({ "G2" }) } });
    CHECK(D(g.body["items"][0]["location"]["center"]["x"]) == Approx(30.0).margin(1e-3));
}

TEST_CASE("addViewObject refuses units without a ruler", "[automation][layout][scale]") {
    MetaFixture f;
    const std::string before = f.host.LayoutText();
    auto r = f.Run("addViewObject", { { "type", "Gridlines" }, { "name", "G1" }, { "units", "ft" }, { "center", { { "x", 2 }, { "y", 1 } } } });
    INFO(r.body.dump());
    CHECK(r.code == 409);
    CHECK(f.host.LayoutText() == before);
}
