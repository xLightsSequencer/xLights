#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <memory>
#include <string>

#include <pugixml.hpp>

#include "controllers/ControllerCaps.h"
#include "controllers/FPP.h"
#include "outputs/Controller.h"
#include "outputs/ControllerEthernet.h"
#include "outputs/OutputManager.h"
#include "support/TempDir.h"
#include "utils/FileUtils.h"

namespace {

const char* kCapes = R"(<Vendor Name="CapeCo">
    <Controller Name="K8">
        <Variant Name="K8-Max" ID="capeco-k8max"><MaxPixelPort>8</MaxPixelPort></Variant>
        <Variant Name="K8-Pro" ID="capeco-k8pro"><MaxPixelPort>8</MaxPixelPort></Variant>
    </Controller>
    <Controller Name="F32-B">
        <Variant Name="4 Serial" ID="capeco-f32b-4"><MaxPixelPort>32</MaxPixelPort></Variant>
        <Variant Name="16 + 16 Local Ports + 2 Smart Receiver Chains" DisplayName="F32-B 16+16+2SR" ID="capeco-f32b-long"><MaxPixelPort>32</MaxPixelPort></Variant>
    </Controller>
    <Controller Name="Solo">
        <Variant Name="" ID="capeco-solo"><MaxPixelPort>1</MaxPixelPort></Variant>
    </Controller>
</Vendor>)";

struct CapeCapsFixture {
    TempDir dir;
    std::string prevResources;

    CapeCapsFixture() {
        prevResources = FileUtils::GetResourcesDir();
        std::filesystem::create_directories(dir.path / "controllers");
        dir.Write("controllers/capeco.xcontroller", kCapes);
        ControllerCaps::UnloadControllers();
        FileUtils::SetResourcesDir(dir.path.string());
        ControllerCaps::LoadControllers();
    }
    ~CapeCapsFixture() {
        ControllerCaps::UnloadControllers();
        FileUtils::SetResourcesDir(prevResources);
    }
};

std::filesystem::path RepoResourcesDir() {
    // this file lives in tests/unit/core/
    return std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path() / "resources";
}

struct RealCapsFixture {
    std::string prevResources;

    RealCapsFixture() {
        prevResources = FileUtils::GetResourcesDir();
        ControllerCaps::UnloadControllers();
        FileUtils::SetResourcesDir(RepoResourcesDir().string());
        ControllerCaps::LoadControllers();
    }
    ~RealCapsFixture() {
        ControllerCaps::UnloadControllers();
        FileUtils::SetResourcesDir(prevResources);
    }
};

} // namespace

TEST_CASE("FPP cape display name uses the variant from the reported cape type", "[fpp][controllers]") {
    CapeCapsFixture f;
    CHECK(FPP::GetModel("capeco-k8max") == "K8");
    CHECK(FPP::GetCapeDisplayName("capeco-k8max", nullptr) == "K8-Max");
    CHECK(FPP::GetCapeDisplayName("capeco-k8pro", nullptr) == "K8-Pro");
}

TEST_CASE("FPP cape display name prefers the configured controller's variant", "[fpp][controllers]") {
    CapeCapsFixture f;
    const ControllerCaps* pro = ControllerCaps::GetControllerConfig("CapeCo", "K8", "K8-Pro");
    REQUIRE(pro != nullptr);
    CHECK(FPP::GetCapeDisplayName("capeco-k8max", pro) == "K8-Pro");
}

TEST_CASE("FPP cape display name qualifies a variant that doesn't name the model", "[fpp][controllers]") {
    CapeCapsFixture f;
    CHECK(FPP::GetCapeDisplayName("capeco-f32b-4", nullptr) == "F32-B (4 Serial)");
    const ControllerCaps* c = ControllerCaps::GetControllerConfig("CapeCo", "F32-B", "4 Serial");
    REQUIRE(c != nullptr);
    CHECK(FPP::GetCapeDisplayName("", c) == "F32-B (4 Serial)");
}

TEST_CASE("FPP cape display name uses the variant's DisplayName attribute", "[fpp][controllers]") {
    CapeCapsFixture f;
    CHECK(FPP::GetCapeDisplayName("capeco-f32b-long", nullptr) == "F32-B 16+16+2SR");
    const ControllerCaps* c = ControllerCaps::GetControllerConfig("CapeCo", "F32-B", "16 + 16 Local Ports + 2 Smart Receiver Chains");
    REQUIRE(c != nullptr);
    CHECK(c->GetDisplayName() == "F32-B 16+16+2SR");
    CHECK(c->GetVariantName() == "16 + 16 Local Ports + 2 Smart Receiver Chains");
}

TEST_CASE("ControllerCaps MakeDisplayName", "[controllers]") {
    CHECK(ControllerCaps::MakeDisplayName("K8", "K8-Max") == "K8-Max");
    CHECK(ControllerCaps::MakeDisplayName("rPi-28D", "RPI-28D-DPIPixels") == "RPI-28D-DPIPixels");
    CHECK(ControllerCaps::MakeDisplayName("Pi Hat", "24 Output DPI") == "Pi Hat (24 Output DPI)");
    CHECK(ControllerCaps::MakeDisplayName("K4-PB", "") == "K4-PB");
    CHECK(ControllerCaps::MakeDisplayName("", "").empty());
}

TEST_CASE("FPP cape display name falls back to the model without a variant name", "[fpp][controllers]") {
    CapeCapsFixture f;
    CHECK(FPP::GetCapeDisplayName("capeco-solo", nullptr) == "Solo");
    const ControllerCaps* solo = ControllerCaps::GetControllerConfig("CapeCo", "Solo", "");
    REQUIRE(solo != nullptr);
    CHECK(FPP::GetCapeDisplayName("", solo) == "Solo");
    CHECK(FPP::GetCapeDisplayName("not-a-cape", nullptr).empty());
}

TEST_CASE("K2-Pi boards have no variant and old No Expansion shows still load", "[fpp][controllers]") {
    RealCapsFixture f;
    for (const std::string model : { "K2-Pi0", "K2-Pi-Servo" }) {
        INFO(model);
        const ControllerCaps* c = ControllerCaps::GetControllerConfig("KulpLights", model, "");
        REQUIRE(c != nullptr);
        CHECK(c->GetVariantName().empty());
        CHECK(c->GetDisplayName() == model);
        CHECK(FPP::GetCapeDisplayName(model, nullptr) == model);
        CHECK(ControllerCaps::GetControllerConfig("KulpLights", model, "No Expansion") == c);

        OutputManager om;
        std::string xml = "<Controller Id=\"1\" Name=\"K2\" Type=\"Ethernet\" Protocol=\"DDP\" IP=\"10.0.0.2\" "
                          "Vendor=\"KulpLights\" Model=\"" + model + "\" Variant=\"No Expansion\">"
                          "<network NetworkType=\"DDP\" ComPort=\"10.0.0.2\" MaxChannels=\"512\"/></Controller>";
        pugi::xml_document doc;
        REQUIRE(doc.load_string(xml.c_str()));
        std::unique_ptr<Controller> ctl(Controller::Create(&om, doc.first_child(), ""));
        REQUIRE(ctl != nullptr);
        CHECK(ctl->GetVariant().empty());
        CHECK(ctl->GetControllerCaps() == c);
    }
}
