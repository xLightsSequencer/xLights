#include <filesystem>
#include <memory>
#include <string>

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

// The controller files xLights ships, and one WLED controller on DDP.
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
        ctl->SetProtocol(OUTPUT_DDP);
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

    Model* Matrix(int strings, int nodes) {
        pugi::xml_document doc;
        const std::string xml = "<model name=\"M\" DisplayAs=\"Horiz Matrix\" parm1=\"" + std::to_string(strings) + "\" parm2=\"" + std::to_string(nodes) +
                                "\" parm3=\"1\" StringType=\"RGB Nodes\" StartChannel=\"1\" Controller=\"Wled\"><ControllerConnection Protocol=\"ws2811\" Port=\"1\"/></model>";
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
    INFO(res);
    CHECK(f.Check(res));
    CHECK(res.find("ERR") == std::string::npos);
}

TEST_CASE("The WLED virtual matrix takes the whole matrix as one string", "[controllers][wled]") {
    WledFixture f(VARIANT);
    f.Matrix(1, 1600);
    std::string res;
    CHECK(f.Check(res));
    CHECK(res.find("ERR") == std::string::npos);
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
    CHECK(caps->DDPStartsAtOne());
}

TEST_CASE("A WLED controller with real pins still refuses more strings than it has", "[controllers][wled]") {
    WledFixture f("Generic ESP32");
    f.Matrix(100, 16);
    std::string res;
    CHECK_FALSE(f.Check(res));
    CHECK(res.find("Pixel port 9 is not valid") != std::string::npos);
    CHECK(ControllerCaps::GetControllerConfig(f.ctl)->SupportsUpload());
}
