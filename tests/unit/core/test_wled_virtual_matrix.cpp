#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "controllers/ControllerCaps.h"
#include "controllers/ControllerUploadData.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "outputs/ControllerEthernet.h"
#include "outputs/DDPOutput.h"
#include "outputs/Output.h"
#include "outputs/OutputManager.h"
#include "utils/FileUtils.h"

namespace {

constexpr const char* VARIANT = "2D Virtual Matrix (DDP)";

// The controller files xLights ships, and one WLED controller, which starts on E1.31 as a new one does.
struct WledFixture {
    std::string prevResources = FileUtils::GetResourcesDir();
    OutputManager om;
    ModelManager mm{ &om };
    ControllerEthernet* ctl = nullptr;

    explicit WledFixture(const std::string& variant) {
        if (!spdlog::get("work")) {
            spdlog::register_logger(std::make_shared<spdlog::logger>("work", std::make_shared<spdlog::sinks::null_sink_mt>()));
        }
        ControllerCaps::UnloadControllers();
        FileUtils::SetResourcesDir((std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path() / "resources").string());
        ControllerCaps::LoadControllers();
        ctl = new ControllerEthernet(&om);
        ctl->SetName("Wled");
        ctl->SetIP("10.0.0.5");
        ctl->SetVendor("WLED");
        ctl->SetModel("WLED");
        ctl->SetVariant(variant);
        ctl->SetAutoLayout(true);
        ctl->SetAutoSize(true, nullptr);
        om.AddController(ctl);
        om.SomethingChanged();
    }
    ~WledFixture() {
        ControllerCaps::UnloadControllers();
        FileUtils::SetResourcesDir(prevResources);
    }

    DDPOutput* Ddp() const {
        return dynamic_cast<DDPOutput*>(ctl->GetFirstOutput());
    }

    Model* Matrix(int strings, int nodes, int port = 1, const std::string& stringType = "RGB Nodes", const std::string& protocol = "ws2811", const std::string& extra = "", const std::string& name = "") {
        pugi::xml_document doc;
        const std::string xml = "<model name=\"" + (name.empty() ? "M" + std::to_string(port) : name) + "\" DisplayAs=\"Horiz Matrix\" parm1=\"" + std::to_string(strings) + "\" parm2=\"" + std::to_string(nodes) +
                                (extra.find("parm3=") == std::string::npos ? "\" parm3=\"1\"" : "\"") + " StringType=\"" + stringType + "\" " + extra + " StartChannel=\"1\" Controller=\"Wled\"><ControllerConnection Protocol=\"" + protocol + "\" Port=\"" + std::to_string(port) + "\"/></model>";
        REQUIRE(doc.load_string(xml.c_str()));
        Model* m = mm.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(m != nullptr);
        mm.ReworkStartChannel();
        mm.RecalcStartChannels();
        return m;
    }

    // C, a custom model of two strings whose second string comes first
    void Custom(int port) {
        pugi::xml_document doc;
        const std::string xml = R"(<model name="C" DisplayAs="Custom" StringType="RGB Nodes" StartChannel="1" CustomWidth="4" CustomHeight="1" CustomModel="1,2,3,4" CustomStrings="2"
            NodeStart1="3" NodeStart2="1" Controller="Wled"><ControllerConnection Protocol="ws2811" Port=")" + std::to_string(port) + R"("/></model>)";
        REQUIRE(doc.load_string(xml.c_str()));
        REQUIRE(mm.createAndAddModel(doc.first_child(), 100, 100) != nullptr);
        mm.ReworkStartChannel();
        mm.RecalcStartChannels();
    }

    bool Check(std::string& res) {
        UDController cud(ctl, &om, &mm, false);
        return cud.Check(ControllerCaps::GetControllerConfig(ctl), res);
    }
};

} // namespace

TEST_CASE("The WLED virtual matrix takes a 100 string matrix", "[controllers][wled]") {
    WledFixture f(VARIANT);
    REQUIRE(ControllerCaps::GetControllerConfig(f.ctl) != nullptr);
    Model* m = f.Matrix(100, 16);
    CHECK(m->GetModelStartChannel() == "!Wled:1");
    CHECK(m->GetChanCount() == 4800);
    CHECK(f.ctl->GetChannels() == 4800);
    std::string res;
    const bool ok = f.Check(res);
    INFO(res);
    CHECK(ok);
    CHECK(res.find("ERR") == std::string::npos);
}

TEST_CASE("The WLED virtual matrix takes the whole matrix as one string", "[controllers][wled]") {
    WledFixture f(VARIANT);
    f.Matrix(1, 1600);
    std::string res;
    CHECK(f.Check(res));
    CHECK(res.find("ERR") == std::string::npos);
}

TEST_CASE("Matrices on the WLED virtual matrix are sent in row order past port 99", "[controllers][wled]") {
    WledFixture f(VARIANT);
    Model* bottom = f.Matrix(64, 16, 129);
    Model* top = f.Matrix(64, 16, 1);
    Model* middle = f.Matrix(64, 16, 65);
    CHECK(top->GetModelStartChannel() == "!Wled:1");
    CHECK(middle->GetModelStartChannel() == "!Wled:3073");
    CHECK(bottom->GetModelStartChannel() == "!Wled:6145");
    std::string res;
    const bool ok = f.Check(res);
    INFO(res);
    CHECK(ok);
}

TEST_CASE("The WLED virtual matrix reports models without three channels per node", "[controllers][wled]") {
    WledFixture f(VARIANT);
    f.Matrix(4, 16, 1);
    std::string stringType;
    std::string protocol;
    std::string channels = "4";
    SECTION("RGBW") {
        stringType = "RGBW Nodes";
        protocol = "ws2811";
    }
    SECTION("RGBW on an RGBW strip") {
        stringType = "RGBW Nodes";
        protocol = "sk6812rgbw";
    }
    SECTION("WRGB") {
        stringType = "WRGB Nodes";
        protocol = "ws2811";
    }
    SECTION("RGBWW") {
        stringType = "RGBWW Nodes";
        protocol = "ws2811";
        channels = "5";
    }
    SECTION("Node Single Color") {
        stringType = "Node Single Color";
        protocol = "ws2811";
        channels = "1";
    }
    f.Matrix(4, 16, 5, stringType, protocol);
    std::string res;
    CHECK_FALSE(f.Check(res));
    INFO(res);
    const std::string error = "ERR: Model M5 has " + channels + " channels per node";
    CHECK(res.find(error) != std::string::npos);
    CHECK(res.find(error) == res.rfind(error));
    CHECK(res.find("Model M1 has") == std::string::npos);
}

TEST_CASE("The WLED virtual matrix takes superstrings of whole pixels only", "[controllers][wled]") {
    WledFixture f(VARIANT);
    std::string extra = "SuperStringColour0=\"#FF0000\" SuperStringColour1=\"#00FF00\" SuperStringColour2=\"#0000FF\"";
    bool valid = true;
    SECTION("three colours") {
    }
    SECTION("four colours") {
        extra += " SuperStringColour3=\"#FFFFFF\"";
        valid = false;
    }
    f.Matrix(4, 16, 1, "Superstring", "ws2811", extra);
    std::string res;
    CHECK(f.Check(res) == valid);
    INFO(res);
    const std::string error = "ERR: Model M1 has strings of 4 channels";
    CHECK((res.find(error) == std::string::npos) == valid);
    CHECK(res.find(error) == res.rfind(error));
}

TEST_CASE("The WLED virtual matrix refuses packets that split a pixel and Keep Channel Numbers", "[controllers][wled]") {
    WledFixture f(VARIANT);
    f.Matrix(40, 16);
    REQUIRE(f.Ddp() != nullptr);
    std::string res;
    CHECK(f.Check(res));
    CHECK(res.find("Channels Per Packet") == std::string::npos);
    f.Ddp()->SetChannelsPerPacket(500);
    CHECK_FALSE(f.Check(res));
    CHECK(res.find("ERR: Channels Per Packet is 500.") != std::string::npos);
    CHECK(res.find("Keep Channel Numbers") == std::string::npos);
    f.Ddp()->SetChannelsPerPacket(1440);
    f.Ddp()->SetKeepChannelNumber(true);
    res.clear();
    CHECK_FALSE(f.Check(res));
    CHECK(res.find("Channels Per Packet") == std::string::npos);
    CHECK(res.find("ERR: Keep Channel Numbers is on") != std::string::npos);
}

TEST_CASE("The WLED virtual matrix takes any packet size when one packet holds everything", "[controllers][wled]") {
    WledFixture f(VARIANT);
    f.Matrix(8, 16);
    REQUIRE(f.Ddp() != nullptr);
    f.Ddp()->SetChannelsPerPacket(500);
    std::string res;
    const bool ok = f.Check(res);
    INFO(res);
    CHECK(ok);
    CHECK(res.find("Channels Per Packet") == std::string::npos);
}

TEST_CASE("The WLED virtual matrix takes RGB nodes on an RGBW strip", "[controllers][wled]") {
    WledFixture f(VARIANT);
    f.Matrix(16, 16, 1, "RGB Nodes", "sk6812rgbw");
    std::string res;
    const bool ok = f.Check(res);
    INFO(res);
    CHECK(ok);
    CHECK(res.find("channels per node") == std::string::npos);
}

TEST_CASE("A WLED controller on E1.31 takes RGBW nodes", "[controllers][wled]") {
    WledFixture f("Generic ESP32");
    REQUIRE(f.ctl->GetProtocol() == OUTPUT_E131);
    f.Matrix(4, 16, 1, "RGBW Nodes", "sk6812rgbw");
    std::string res;
    f.Check(res);
    INFO(res);
    CHECK(res.find("channels per node") == std::string::npos);
}

TEST_CASE("A matrix past port 400 only gets the invalid port error", "[controllers][wled]") {
    WledFixture f(VARIANT);
    f.Matrix(455, 4);
    std::string res;
    CHECK_FALSE(f.Check(res));
    INFO(res);
    CHECK(res.find("Pixel port 256 is not valid") == std::string::npos);
    CHECK(res.find("ERR: Pixel port 455 is not valid on this controller. Valid ports 1-256.") != std::string::npos);
    CHECK(res.find("smart remote") == std::string::npos);
}

TEST_CASE("Choosing the WLED virtual matrix moves the controller to DDP counted from one", "[controllers][wled]") {
    WledFixture f("Generic ESP32");
    REQUIRE(f.ctl->GetProtocol() == OUTPUT_E131);
    SECTION("from E1.31") {
    }
    SECTION("from DDP with Keep Channel Numbers on") {
        f.ctl->SetProtocol(OUTPUT_DDP);
        REQUIRE(f.Ddp() != nullptr);
        f.Ddp()->SetKeepChannelNumber(true);
    }
    f.ctl->SetVariant(VARIANT);
    CHECK(f.ctl->GetProtocol() == OUTPUT_DDP);
    REQUIRE(f.ctl->GetOutputCount() == 1);
    REQUIRE(f.Ddp() != nullptr);
    CHECK_FALSE(f.Ddp()->IsKeepChannelNumbers());
    CHECK(f.Ddp()->GetIP() == "10.0.0.5");
}

TEST_CASE("Choosing a DDP controller on a controller already on DDP keeps its DDP settings", "[controllers][wled]") {
    WledFixture f("Generic ESP32");
    f.ctl->SetProtocol(OUTPUT_DDP);
    REQUIRE(f.Ddp() != nullptr);
    f.Ddp()->SetChannelsPerPacket(480);
    f.Ddp()->SetChannels(4800);
    f.ctl->SetForceLocalIP("10.0.0.2");
    const int id = f.ctl->GetId();
    bool keep = false;
    SECTION("WLED virtual matrix") {
        f.ctl->SetVariant(VARIANT);
    }
    SECTION("FPP, which needs Keep Channel Numbers on") {
        f.ctl->SetVendor("FPP");
        f.ctl->SetModel("LED Panels");
        f.ctl->SetVariant("");
        keep = true;
    }
    REQUIRE(ControllerCaps::GetControllerConfig(f.ctl) != nullptr);
    REQUIRE(ControllerCaps::GetControllerConfig(f.ctl)->GetPreferredInputProtocol() == OUTPUT_DDP);
    CHECK(f.ctl->GetProtocol() == OUTPUT_DDP);
    REQUIRE(f.ctl->GetOutputCount() == 1);
    REQUIRE(f.Ddp() != nullptr);
    CHECK(f.Ddp()->GetChannelsPerPacket() == 480);
    CHECK(f.Ddp()->GetForceLocalIP() == "10.0.0.2");
    CHECK(f.Ddp()->GetChannels() == 4800);
    CHECK(f.Ddp()->IsKeepChannelNumbers() == keep);
    CHECK(f.ctl->GetId() == id);
}

TEST_CASE("Keep Channel Numbers only changes with a controller whose default is different", "[controllers][ddp]") {
    WledFixture f("Generic ESP32");
    // the order and the blanks in between are those of the Controllers tab
    auto choose = [&f](const std::string& vendor, const std::string& model, const std::string& variant) {
        if (vendor != f.ctl->GetVendor()) {
            f.ctl->SetVendor(vendor);
            f.ctl->SetModel("");
            f.ctl->SetVariant("");
        }
        f.ctl->SetModel(model);
        f.ctl->SetVariant(variant);
        REQUIRE(ControllerCaps::GetControllerConfig(f.ctl) != nullptr);
        REQUIRE(f.Ddp() != nullptr);
    };
    SECTION("turned off on a Falcon, where the default is on") {
        choose("Falcon", "F16V4", "16 Local Ports");
        CHECK(f.Ddp()->IsKeepChannelNumbers());
        f.Ddp()->SetKeepChannelNumber(false);
        choose("Falcon", "F16V4", "16 + 16 Local Ports");
        CHECK_FALSE(f.Ddp()->IsKeepChannelNumbers());
        choose("Falcon", "F48V4", "4 + 4 Smart Receiver Chains");
        CHECK_FALSE(f.Ddp()->IsKeepChannelNumbers());
        choose("FPP", "LED Panels", "");
        CHECK_FALSE(f.Ddp()->IsKeepChannelNumbers());
    }
    SECTION("turned on on an ESPixelStick, where the default is off") {
        choose("ForkInEye", "ESPixelStickV4", "ESP8266");
        CHECK_FALSE(f.Ddp()->IsKeepChannelNumbers());
        f.Ddp()->SetKeepChannelNumber(true);
        choose("ForkInEye", "ESPixelStickV4", "ESP32");
        CHECK(f.Ddp()->IsKeepChannelNumbers());
        // this one only works with it off
        choose("WLED", "WLED", VARIANT);
        CHECK_FALSE(f.Ddp()->IsKeepChannelNumbers());
    }
    SECTION("from a default of on to off and back") {
        choose("Falcon", "F16V4", "16 Local Ports");
        choose("ForkInEye", "ESPixelStickV4", "ESP32");
        CHECK_FALSE(f.Ddp()->IsKeepChannelNumbers());
        choose("Falcon", "F16V4", "16 Local Ports");
        CHECK(f.Ddp()->IsKeepChannelNumbers());
    }
    SECTION("through a WLED, which has no preferred protocol") {
        choose("Falcon", "F16V4", "16 Local Ports");
        choose("WLED", "WLED", "Generic ESP32");
        REQUIRE(ControllerCaps::GetControllerConfig(f.ctl)->GetPreferredInputProtocol().empty());
        CHECK_FALSE(f.Ddp()->IsKeepChannelNumbers());
        choose("ForkInEye", "ESPixelStickV4", "ESP32");
        CHECK_FALSE(f.Ddp()->IsKeepChannelNumbers());
        f.Ddp()->SetKeepChannelNumber(true);
        choose("WLED", "WLED", "Generic ESP32");
        CHECK(f.Ddp()->IsKeepChannelNumbers());
        choose("WLED", "WLED", "Generic ESP8266");
        CHECK(f.Ddp()->IsKeepChannelNumbers());
    }
    SECTION("changed with auto layout off, which leaves the outputs alone") {
        choose("Falcon", "F16V4", "16 Local Ports");
        f.ctl->SetAutoLayout(false);
        choose("ForkInEye", "ESPixelStickV4", "ESP8266");
        CHECK(f.Ddp()->IsKeepChannelNumbers());
        f.ctl->SetAutoLayout(true);
        choose("ForkInEye", "ESPixelStickV4", "ESP32");
        CHECK_FALSE(f.Ddp()->IsKeepChannelNumbers());
    }
    SECTION("switched to DDP with auto layout off") {
        f.ctl->SetAutoLayout(false);
        f.ctl->SetProtocol(OUTPUT_DDP);
        CHECK_FALSE(f.Ddp()->IsKeepChannelNumbers());
        f.Ddp()->SetKeepChannelNumber(true);
        f.ctl->SetAutoLayout(true);
        choose("ForkInEye", "ESPixelStickV4", "ESP32");
        CHECK(f.Ddp()->IsKeepChannelNumbers());
    }
    SECTION("taken from the base show with auto layout off") {
        choose("Falcon", "F16V4", "16 Local Ports");
        f.ctl->SetAutoLayout(false);
        ControllerEthernet base(&f.om, *f.ctl);
        base.SetVendor("ForkInEye");
        base.SetModel("ESPixelStickV4");
        base.SetVariant("ESP8266");
        pugi::xml_document doc;
        base.Save(doc);
        ControllerEthernet loaded(&f.om, doc.first_child(), "");
        CHECK(f.ctl->UpdateFrom(&loaded));
        REQUIRE(f.Ddp()->IsKeepChannelNumbers());
        f.ctl->SetAutoLayout(true);
        choose("ForkInEye", "ESPixelStickV4", "ESP32");
        CHECK(f.Ddp()->IsKeepChannelNumbers());
    }
    SECTION("a controller loaded or copied from one") {
        choose("ForkInEye", "ESPixelStickV4", "ESP8266");
        f.Ddp()->SetKeepChannelNumber(true);
        pugi::xml_document doc;
        f.ctl->Save(doc);
        ControllerEthernet loaded(&f.om, doc.first_child(), "");
        ControllerEthernet copied(&f.om, *f.ctl);
        for (auto* c : { &loaded, &copied }) {
            auto* ddp = dynamic_cast<DDPOutput*>(c->GetFirstOutput());
            REQUIRE(ddp != nullptr);
            c->SetVariant("ESP32");
            CHECK(ddp->IsKeepChannelNumbers());
            c->SetVendor("Falcon");
            c->SetModel("F16V4");
            c->SetVariant("16 Local Ports");
            ddp->SetKeepChannelNumber(false);
            c->SetVendor("ForkInEye");
            c->SetModel("ESPixelStickV4");
            c->SetVariant("ESP32");
            CHECK_FALSE(ddp->IsKeepChannelNumbers());
        }
    }
}

TEST_CASE("Updating from the base show takes its DDP settings along with a new variant", "[controllers][wled]") {
    WledFixture f("Generic ESP32");
    f.ctl->SetProtocol(OUTPUT_DDP);
    std::unique_ptr<Controller> base(f.ctl->Copy(&f.om));
    REQUIRE(base != nullptr);
    base->SetVariant(VARIANT);
    auto* ddp = dynamic_cast<DDPOutput*>(base->GetFirstOutput());
    REQUIRE(ddp != nullptr);
    ddp->SetKeepChannelNumber(true);
    ddp->SetChannelsPerPacket(480);
    CHECK(f.ctl->UpdateFrom(base.get()));
    CHECK(f.ctl->GetVariant() == VARIANT);
    REQUIRE(f.Ddp() != nullptr);
    CHECK(f.Ddp()->IsKeepChannelNumbers());
    CHECK(f.Ddp()->GetChannelsPerPacket() == 480);
}

TEST_CASE("Updating from the base show takes its Id along with a new controller type", "[controllers][ddp]") {
    WledFixture f("Generic ESP32");
    REQUIRE(f.ctl->GetProtocol() == OUTPUT_E131);
    std::unique_ptr<Controller> base(f.ctl->Copy(&f.om));
    base->SetVendor("Falcon");
    base->SetModel("F16V4");
    base->SetVariant("16 Local Ports");
    REQUIRE(base->GetProtocol() == OUTPUT_DDP);
    f.ctl->SetId(5);
    base->SetId(7);
    CHECK(f.ctl->UpdateFrom(base.get()));
    CHECK(f.ctl->GetId() == 7);
    CHECK_FALSE(f.ctl->UpdateFrom(base.get()));
}

TEST_CASE("The WLED virtual matrix has nothing to upload and counts channels from one", "[controllers][wled]") {
    WledFixture f(VARIANT);
    auto* caps = ControllerCaps::GetControllerConfig(f.ctl);
    REQUIRE(caps != nullptr);
    CHECK_FALSE(caps->SupportsUpload());
    CHECK_FALSE(caps->SupportsAutoUpload());
    CHECK(caps->GetConfigDriver().empty());
    CHECK(caps->SupportsAutoLayout());
    CHECK(caps->GetInputProtocols() == std::vector<std::string>{ "ddp" });
    REQUIRE(f.Ddp() != nullptr);
    CHECK_FALSE(f.Ddp()->IsKeepChannelNumbers());
}

TEST_CASE("The WLED virtual matrix has the pacing and pixel protocols of the other WLED controllers", "[controllers][wled]") {
    WledFixture f(VARIANT);
    auto* caps = ControllerCaps::GetControllerConfig(f.ctl);
    auto* esp32 = ControllerCaps::GetControllerConfig("WLED", "WLED", "Generic ESP32");
    REQUIRE(caps != nullptr);
    REQUIRE(esp32 != nullptr);
    CHECK(caps->GetMaxPacing() == 30);
    CHECK(caps->GetPixelProtocols() == esp32->GetPixelProtocols());
}

TEST_CASE("A WLED controller with real pins still refuses more strings than it has", "[controllers][wled]") {
    WledFixture f("Generic ESP32");
    f.ctl->SetProtocol(OUTPUT_DDP);
    f.Matrix(100, 16);
    std::string res;
    CHECK_FALSE(f.Check(res));
    CHECK(res.find("Pixel port 9 is not valid") != std::string::npos);
    CHECK(ControllerCaps::GetControllerConfig(f.ctl)->SupportsUpload());
}

TEST_CASE("The WLED virtual matrix takes models that fill the rows without gaps", "[controllers][wled]") {
    WledFixture f(VARIANT);
    SECTION("two matrices, one below the other") {
        f.Matrix(16, 16, 1);
        f.Matrix(16, 16, 17);
    }
    SECTION("the lower matrix was added first") {
        f.Matrix(16, 16, 17);
        f.Matrix(16, 16, 1);
    }
    SECTION("a matrix on one port and a matrix with a port for each row below it") {
        f.Matrix(1, 256, 1);
        f.Matrix(16, 16, 2);
    }
    SECTION("a one string matrix after the last row of another") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(1, 256, 16, "RGB Nodes", "ws2811", "ModelChain=\">A\"", "B");
    }
    SECTION("the first string is the bottom row") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "StartSide=\"B\"");
    }
    std::string res;
    const bool ok = f.Check(res);
    INFO(res);
    CHECK(ok);
    CHECK(res.find("ERR") == std::string::npos);
    CHECK(res.find("WARN") == std::string::npos);
}

TEST_CASE("The WLED virtual matrix reports empty ports before the last one used", "[controllers][wled]") {
    WledFixture f(VARIANT);
    std::string error;
    SECTION("at the start") {
        f.Matrix(16, 16, 5);
        error = "ERR: Pixel ports 1-4 have no model, but a later port has one.";
    }
    SECTION("in the middle") {
        f.Matrix(4, 16, 1);
        f.Matrix(4, 16, 6);
        error = "ERR: Pixel port 5 has no model, but a later port has one.";
    }
    SECTION("in more than one place") {
        f.Matrix(4, 16, 2);
        f.Matrix(4, 16, 9);
        error = "ERR: Pixel ports 1, 6-8 have no model, but a later port has one.";
    }
    std::string res;
    CHECK_FALSE(f.Check(res));
    INFO(res);
    CHECK(res.find(error) != std::string::npos);
    CHECK(res.find("ERR:") == res.rfind("ERR:"));
    CHECK(res.back() == '\n');
}

TEST_CASE("The WLED virtual matrix counts a port without models as empty", "[controllers][wled]") {
    WledFixture f(VARIANT);
    f.Matrix(4, 16, 1);
    f.Matrix(4, 16, 6);
    UDController cud(f.ctl, &f.om, &f.mm, false);
    // asking for a port adds it to the list
    REQUIRE(cud.GetControllerPixelPort(5)->GetModelCount() == 0);
    REQUIRE(cud.GetControllerPixelPort(20)->GetModelCount() == 0);
    std::string res;
    CHECK_FALSE(cud.Check(ControllerCaps::GetControllerConfig(f.ctl), res));
    INFO(res);
    CHECK(res.find("ERR: Pixel port 5 has no model") != std::string::npos);
}

TEST_CASE("The WLED virtual matrix reports matrices side by side on the same ports", "[controllers][wled]") {
    WledFixture f(VARIANT);
    f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "A");
    Model* b = f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "ModelChain=\">A\"", "B");
    REQUIRE(b->GetModelStartChannel() == "!Wled:769");
    std::string res;
    CHECK_FALSE(f.Check(res));
    INFO(res);
    // once for the two models, not once for each row, and without the general warning on every port
    CHECK(res.find("WARN") == std::string::npos);
    CHECK(res.find("ERR: Pixel port 1 has models A and B, but their channels don't follow each other.") != std::string::npos);
    CHECK(res.find("ERR:") == res.rfind("ERR:"));
    CHECK(res.back() == '\n');
}

TEST_CASE("The WLED virtual matrix reports models that share channels on a port", "[controllers][wled]") {
    WledFixture f(VARIANT);
    std::string advice = "Put B on ports of its own after the other models. If they are side by side, use one model as wide as both. All rows need the same number of pixels.";
    SECTION("two matrices without a model chain") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "B");
    }
    SECTION("the second one is wider") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(16, 32, 1, "RGB Nodes", "ws2811", "", "B");
    }
    SECTION("the second one is narrower") {
        f.Matrix(16, 32, 1, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "B");
    }
    SECTION("a matrix and a model of one row") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(1, 16, 1, "RGB Nodes", "ws2811", "", "B");
    }
    SECTION("a model of one long row and a matrix") {
        f.Matrix(1, 50, 1, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "B");
    }
    SECTION("chained matrices with their own start channels") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "A");
        Model* b = f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "ModelChain=\">A\"", "B");
        f.ctl->SetAutoLayout(false);
        SECTION("on the same channel") {
            b->SetStartChannel("!Wled:1");
        }
        SECTION("half a row apart") {
            b->SetStartChannel("!Wled:25");
        }
        f.mm.RecalcStartChannels();
    }
    SECTION("two models of one string") {
        f.Matrix(1, 256, 1, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(1, 256, 1, "RGB Nodes", "ws2811", "", "B");
    }
    SECTION("the same start channel without auto layout") {
        f.Matrix(1, 256, 1, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(1, 256, 1, "RGB Nodes", "ws2811", "", "B");
        f.ctl->SetAutoLayout(false);
        advice = "Set the start channels so each model follows the one before it.";
    }
    SECTION("only part of the channels") {
        f.Matrix(1, 256, 1, "RGB Nodes", "ws2811", "", "A");
        Model* b = f.Matrix(1, 256, 1, "RGB Nodes", "ws2811", "ModelChain=\">A\"", "B");
        f.ctl->SetAutoLayout(false);
        b->SetStartChannel("!Wled:385");
        f.mm.RecalcStartChannels();
        advice = "Set the start channels so each model follows the one before it.";
    }
    std::string res;
    CHECK_FALSE(f.Check(res));
    INFO(res);
    CHECK(res == "ERR: Pixel port 1 has models A and B, but they share channels. This controller takes the pixels row by row, so the picture would be mixed up. " + advice + "\n");
}

TEST_CASE("Following the WLED virtual matrix's advice for three models on a port clears the errors", "[controllers][wled]") {
    WledFixture f(VARIANT);
    bool chained = false;
    SECTION("none of them chained") {}
    SECTION("two of them chained") { chained = true; }
    f.Matrix(1, 16, 1, "RGB Nodes", "ws2811", "", "A");
    Model* b = f.Matrix(1, 16, 1, "RGB Nodes", "ws2811", chained ? "ModelChain=\">A\"" : "", "B");
    Model* c = f.Matrix(1, 16, 1, "RGB Nodes", "ws2811", "", "C");
    std::string res;
    CHECK_FALSE(f.Check(res));
    INFO(res);
    CHECK((res.find("Put B on ports of its own after the other models.") != std::string::npos) == !chained);
    CHECK(res.find("Put C on ports of its own after the other models.") != std::string::npos);
    if (!chained) b->SetControllerPort(2);
    c->SetControllerPort(chained ? 2 : 3);
    f.mm.ReworkStartChannel();
    f.mm.RecalcStartChannels();
    std::string after;
    CHECK(f.Check(after));
    CHECK(after == "");
}

TEST_CASE("The WLED virtual matrix doesn't blame mixed protocols that are in port order", "[controllers][wled]") {
    WledFixture f(VARIANT);
    f.Matrix(1, 16, 1, "RGB Nodes", "apa102", "", "X");
    std::string advice;
    SECTION("two models that share channels") {
        f.Matrix(1, 16, 2, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(1, 16, 2, "RGB Nodes", "ws2811", "", "B");
        advice = "Put B on ports of its own after the other models.";
    }
    SECTION("strings that are not in port order") {
        f.Custom(2);
        advice = "check that the strings of C are in the order of their ports.";
    }
    std::string res;
    CHECK_FALSE(f.Check(res));
    INFO(res);
    CHECK(res.find(advice) != std::string::npos);
    CHECK(res.find("same pixel protocol") == std::string::npos);
}

TEST_CASE("The WLED virtual matrix names the protocol when it splits the models on a port", "[controllers][wled]") {
    WledFixture f(VARIANT);
    for (int port : { 1, 2 }) {
        f.Matrix(1, 16, port, "RGB Nodes", "ws2811", "", "A" + std::to_string(port));
        f.Matrix(1, 16, port, "RGB Nodes", "sk6812rgbw", "", "B" + std::to_string(port));
    }
    std::string res;
    CHECK_FALSE(f.Check(res));
    INFO(res);
    CHECK(res.find("Give all the models on the controller the same pixel protocol.") != std::string::npos);
    CHECK(res.find("side by side") == std::string::npos);
}

TEST_CASE("The WLED virtual matrix takes shadow models on the ports of their model", "[controllers][wled]") {
    WledFixture f(VARIANT);
    SECTION("the shadow comes second") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "ShadowModelFor=\"A\"", "B");
    }
    SECTION("the shadow comes first") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "ShadowModelFor=\"B\"", "A");
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "B");
    }
    SECTION("two shadows of one model") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "ShadowModelFor=\"C\"", "A");
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "ShadowModelFor=\"C\"", "B");
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "C");
    }
    SECTION("a shadow of a shadow") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "ShadowModelFor=\"A\"", "B");
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "ShadowModelFor=\"B\"", "C");
    }
    SECTION("the shadow has the whole matrix on one string") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(1, 256, 1, "RGB Nodes", "ws2811", "ShadowModelFor=\"A\"", "B");
    }
    UDController cud(f.ctl, &f.om, &f.mm, false);
    REQUIRE_FALSE(cud.GetControllerPixelPort(1)->GetOverlappingModels().empty());
    std::string res;
    const bool ok = f.Check(res);
    INFO(res);
    CHECK(ok);
    CHECK(res.find("ERR") == std::string::npos);
}

TEST_CASE("The WLED virtual matrix reports a shadow model that has channels of its own", "[controllers][wled]") {
    WledFixture f(VARIANT);
    f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "A");
    f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "ShadowModelFor=\"A\" ModelChain=\">A\"", "B");
    std::string res;
    CHECK_FALSE(f.Check(res));
    INFO(res);
    CHECK(res.find("ERR: Pixel port 1 has models A and B, but their channels don't follow each other.") != std::string::npos);
}

TEST_CASE("The WLED virtual matrix gives start channel advice for a gap after a model's last string", "[controllers][wled]") {
    WledFixture f(VARIANT);
    int port = 1;
    SECTION("two models of one string") {
        f.Matrix(1, 16, 1, "RGB Nodes", "ws2811", "", "A");
    }
    SECTION("a model after the last row of a matrix") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "A");
        port = 16;
    }
    Model* b = f.Matrix(1, 16, port, "RGB Nodes", "ws2811", "", "B");
    f.ctl->SetAutoLayout(false);
    f.Ddp()->SetChannels(2000);
    f.om.SomethingChanged();
    b->SetStartChannel("!Wled:1000");
    f.mm.RecalcStartChannels();
    std::string res;
    CHECK_FALSE(f.Check(res));
    INFO(res);
    CHECK(res.find("ERR: Pixel port " + std::to_string(port) + " has models A and B, but their channels don't follow each other. This controller takes the pixels row by row, so the picture would be mixed up. "
                   "Set the start channels so each model follows the one before it.\n") != std::string::npos);
    CHECK(res.find("side by side") == std::string::npos);
    CHECK(res.find("ERR:") == res.rfind("ERR:"));
}

TEST_CASE("The WLED virtual matrix reports ports whose channels are out of order", "[controllers][wled]") {
    WledFixture f(VARIANT);
    Model* a = f.Matrix(16, 16, 1);
    Model* b = f.Matrix(16, 16, 17);
    f.ctl->SetAutoLayout(false);
    std::string error;
    SECTION("the lower matrix comes first") {
        a->SetStartChannel("!Wled:769");
        b->SetStartChannel("!Wled:1");
        error = "ERR: Pixel port 1 (model M1) starts at channel 769 of the controller but has to start at 1, its first channel.";
    }
    SECTION("channels between the matrices") {
        a->SetStartChannel("!Wled:1");
        b->SetStartChannel("!Wled:772");
        error = "ERR: Pixel port 17 (model M17) starts at channel 772 of the controller but has to start at 769, right after the port before it.";
        f.Ddp()->SetChannels(1539);
        f.om.SomethingChanged();
    }
    SECTION("both on the same channels") {
        a->SetStartChannel("!Wled:1");
        b->SetStartChannel("!Wled:1");
        error = "ERR: Pixel port 17 (model M17) starts at channel 1 of the controller but has to start at 769, right after the port before it.";
    }
    f.mm.RecalcStartChannels();
    std::string res;
    CHECK_FALSE(f.Check(res));
    INFO(res);
    CHECK(res.find(error) != std::string::npos);
    CHECK(res.find("ERR:") == res.rfind("ERR:"));
    CHECK(res.back() == '\n');
}

TEST_CASE("The WLED virtual matrix reports rows that auto layout sorted by protocol", "[controllers][wled]") {
    WledFixture f(VARIANT);
    f.Matrix(4, 16, 1, "RGB Nodes", "ws2811");
    f.Matrix(4, 16, 5, "RGB Nodes", "sk6812rgbw");
    std::string res;
    CHECK_FALSE(f.Check(res));
    INFO(res);
    CHECK(res.find("ERR: Pixel port 1 (model M1) starts at channel 193 of the controller but has to start at 1, its first channel.") != std::string::npos);
    CHECK(res.find("Give all the models on the controller the same pixel protocol.") != std::string::npos);
    CHECK(res.find("Auto Layout") == std::string::npos);
}

TEST_CASE("The WLED virtual matrix names what pushed the rows out of place with auto layout on", "[controllers][wled]") {
    WledFixture f(VARIANT);
    SECTION("a model on a serial port") {
        f.Matrix(16, 16, 1);
        f.Matrix(1, 2, 1, "RGB Nodes", "DMX", "", "D");
    }
    SECTION("a custom model whose strings are not in port order") {
        f.Custom(1);
    }
    std::string res;
    CHECK_FALSE(f.Check(res));
    INFO(res);
    CHECK(res.find("ERR: Pixel port 1 (model ") != std::string::npos);
    CHECK(res.find("Take models that aren't rows of the matrix off the controller, and check that the strings of ") != std::string::npos);
    CHECK(res.find("same pixel protocol") == std::string::npos);
}

TEST_CASE("The WLED virtual matrix doesn't report a model on smart remotes against itself", "[controllers][wled]") {
    WledFixture f(VARIANT);
    Model* m = f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "A");
    m->SetSmartRemote(1);
    m->SetSRMaxCascade(2);
    f.mm.ReworkStartChannel();
    f.mm.RecalcStartChannels();
    std::string res;
    CHECK_FALSE(f.Check(res));
    INFO(res);
    CHECK(res.find("smart remote") != std::string::npos);
    CHECK(res.find("models A and A") == std::string::npos);
}

TEST_CASE("A WLED controller with real pins doesn't report models that share channels", "[controllers][wled]") {
    WledFixture f("Generic ESP32");
    f.ctl->SetProtocol(OUTPUT_DDP);
    f.Matrix(2, 16, 1, "RGB Nodes", "ws2811", "", "A");
    f.Matrix(2, 16, 1, "RGB Nodes", "ws2811", "", "B");
    std::string res;
    const bool ok = f.Check(res);
    INFO(res);
    CHECK(ok);
    CHECK(res.empty());
}

TEST_CASE("A WLED controller with real pins can leave pins empty and chain models", "[controllers][wled]") {
    WledFixture f("Generic ESP32");
    f.ctl->SetProtocol(OUTPUT_DDP);
    f.Matrix(2, 16, 3, "RGB Nodes", "ws2811", "", "A");
    f.Matrix(2, 16, 3, "RGB Nodes", "ws2811", "ModelChain=\">A\"", "B");
    std::string res;
    const bool ok = f.Check(res);
    INFO(res);
    CHECK(ok);
    CHECK(res.find("ERR") == std::string::npos);
}

// Without the bounds check the write past the banks only shows in a build that checks vector indexes.
TEST_CASE("The bank check leaves out ports the controller does not have", "[controllers]") {
    WledFixture f("");
    f.ctl->SetVendor("Falcon");
    f.ctl->SetModel("F16V3");
    f.ctl->SetVariant("One Expansion Board");
    auto* caps = ControllerCaps::GetControllerConfig(f.ctl);
    REQUIRE(caps != nullptr);
    REQUIRE(caps->GetNumberOfBanks() == 2);
    REQUIRE(caps->GetBankSize() == 16);
    std::string res;
    SECTION("banks within the limit") {
        f.Matrix(1, 16, 40);
        CHECK_FALSE(f.Check(res));
        INFO(res);
        CHECK(res.find("'Bank' channel count") == std::string::npos);
    }
    SECTION("banks over the limit") {
        f.Matrix(1, 700, 1);
        f.Matrix(1, 600, 17);
        f.Matrix(1, 800, 40);
        CHECK_FALSE(f.Check(res));
        INFO(res);
        CHECK(res.find("'Bank' channel count [3900 (1300)]") != std::string::npos);
        CHECK(res.find("Bank 1 - Port 1 [2100 (700)],  Bank 2 - Port 17 [1800 (600)]\n") != std::string::npos);
    }
    CHECK(res.find("ERR: Pixel port 40 is not valid on this controller. Valid ports 1-32.") != std::string::npos);
}

TEST_CASE("The K8-Pi expansion ports don't share a channel limit with the other ports", "[controllers]") {
    WledFixture f("");
    f.ctl->SetVendor("KulpLights");
    f.ctl->SetModel("K8");
    f.ctl->SetVariant("K8-Pi w/Expansion");
    auto* caps = ControllerCaps::GetControllerConfig(f.ctl);
    REQUIRE(caps != nullptr);
    REQUIRE(caps->GetMaxPixelPort() == 36);
    f.Matrix(1, 1000, 1);
    f.Matrix(1, 1000, 20);
    f.Matrix(1, 1000, 36);
    std::string res;
    f.Check(res);
    INFO(res);
    CHECK(res.find("'Bank' channel count") == std::string::npos);
    CHECK(res.find("ERR") == std::string::npos);
}

TEST_CASE("The WLED virtual matrix doesn't take a shadow model for rows of its own", "[controllers][wled]") {
    WledFixture f(VARIANT);
    std::string res;
    SECTION("the shadow is below its model") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(16, 16, 33, "RGB Nodes", "ws2811", "", "C");
        Model* b = f.Matrix(16, 16, 17, "RGB Nodes", "ws2811", "ShadowModelFor=\"A\"", "B");
        f.ctl->SetAutoLayout(false);
        f.mm.GetModel("A")->SetStartChannel("1");
        b->SetStartChannel("1");
        f.mm.GetModel("C")->SetStartChannel("769");
        f.mm.RecalcStartChannels();
        CHECK_FALSE(f.Check(res));
        INFO(res);
        CHECK(res.find("ERR: Pixel ports 17-32 have no model") != std::string::npos);
        CHECK(res.find("A shadow model has no rows of its own") != std::string::npos);
    }
    SECTION("the shadow has a port for each row of a matrix on one string") {
        f.Matrix(1, 256, 1, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(16, 16, 17, "RGB Nodes", "ws2811", "", "C");
        Model* b = f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "ShadowModelFor=\"A\"", "B");
        f.ctl->SetAutoLayout(false);
        f.mm.GetModel("A")->SetStartChannel("1");
        b->SetStartChannel("1");
        f.mm.GetModel("C")->SetStartChannel("769");
        f.mm.RecalcStartChannels();
        const bool ok = f.Check(res);
        INFO(res);
        CHECK(ok);
        CHECK(res.find("ERR") == std::string::npos);
    }
}

TEST_CASE("The WLED virtual matrix warns about rows of different lengths", "[controllers][wled]") {
    WledFixture f(VARIANT);
    std::string res;
    SECTION("a wider matrix below") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(16, 32, 17, "RGB Nodes", "ws2811", "", "B");
        CHECK(f.Check(res));
        INFO(res);
        CHECK(res.find("WARN: The rows of the matrix have different lengths: 48 channels in model A but 96 in model B (pixel port 17).") != std::string::npos);
    }
    SECTION("several rows on each string") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(2, 128, 17, "RGB Nodes", "ws2811", "parm3=\"8\"", "B");
        CHECK(f.Check(res));
        INFO(res);
        CHECK(res.find("WARN") == std::string::npos);
    }
}

// The Visualiser scans with eliminateOverlaps on.
TEST_CASE("Only models that aren't shadows of each other lose their port when they overlap", "[controllers]") {
    WledFixture f(VARIANT);
    bool keeps = true;
    SECTION("the shadow comes second") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "ShadowModelFor=\"A\"", "B");
    }
    SECTION("the shadow comes first") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "ShadowModelFor=\"B\"", "A");
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "B");
    }
    SECTION("a shadow of a shadow") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "Z");
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "ShadowModelFor=\"Z\"", "A");
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "ShadowModelFor=\"A\"", "B");
    }
    SECTION("no shadows") {
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "A");
        f.Matrix(16, 16, 1, "RGB Nodes", "ws2811", "", "B");
        keeps = false;
    }
    UDController cud(f.ctl, &f.om, &f.mm, true);
    REQUIRE_FALSE(cud.GetControllerPixelPort(1)->GetOverlappingModels().empty());
    CHECK((f.mm.GetModel("A")->GetControllerPort() == 1 && f.mm.GetModel("B")->GetControllerPort() == 1) == keeps);
}
