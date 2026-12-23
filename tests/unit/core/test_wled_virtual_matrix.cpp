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

    Model* Matrix(int strings, int nodes, int port = 1, const std::string& stringType = "RGB Nodes", const std::string& protocol = "ws2811", const std::string& extra = "") {
        pugi::xml_document doc;
        const std::string xml = "<model name=\"M" + std::to_string(port) + "\" DisplayAs=\"Horiz Matrix\" parm1=\"" + std::to_string(strings) + "\" parm2=\"" + std::to_string(nodes) +
                                "\" parm3=\"1\" StringType=\"" + stringType + "\" " + extra + " StartChannel=\"1\" Controller=\"Wled\"><ControllerConnection Protocol=\"" + protocol + "\" Port=\"" + std::to_string(port) + "\"/></model>";
        REQUIRE(doc.load_string(xml.c_str()));
        Model* m = mm.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(m != nullptr);
        mm.ReworkStartChannel();
        mm.RecalcStartChannels();
        return m;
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
    f.Matrix(200, 4, 256);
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
