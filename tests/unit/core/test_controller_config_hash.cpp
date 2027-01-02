#include <filesystem>
#include <memory>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "controllers/ControllerCaps.h"
#include "controllers/ControllerConfigHash.h"
#include "controllers/ControllerReadback.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "outputs/ControllerEthernet.h"
#include "outputs/OutputManager.h"
#include "utils/FileUtils.h"

namespace {

struct Fixture {
    std::string prevResources = FileUtils::GetResourcesDir();
    OutputManager om;
    ModelManager mm{ &om };
    ControllerEthernet* ctl = nullptr;
    ControllerEthernet* other = nullptr;

    Fixture() {
        if (!spdlog::get("work")) {
            spdlog::register_logger(std::make_shared<spdlog::logger>("work", std::make_shared<spdlog::sinks::null_sink_mt>()));
        }
        ControllerCaps::UnloadControllers();
        FileUtils::SetResourcesDir((std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path() / "resources").string());
        ControllerCaps::LoadControllers();
        ctl = AddController("Ctl", "10.0.0.5");
        other = AddController("Other", "10.0.0.6");
        om.SomethingChanged();
    }
    ~Fixture() {
        ControllerCaps::UnloadControllers();
        FileUtils::SetResourcesDir(prevResources);
    }

    ControllerEthernet* AddController(const std::string& name, const std::string& ip) {
        auto* c = new ControllerEthernet(&om);
        c->SetName(name);
        c->SetIP(ip);
        c->SetVendor("Falcon");
        c->SetModel("F16V3");
        c->SetVariant("No Expansion Boards");
        c->SetAutoLayout(true);
        c->SetAutoSize(true, nullptr);
        om.AddController(c);
        return c;
    }

    Model* Line(const std::string& name, int port, int nodes = 10, const std::string& chain = "", const std::string& controller = "Ctl", const std::string& extra = "") {
        pugi::xml_document doc;
        const std::string xml = "<model name=\"" + name + "\" DisplayAs=\"Single Line\" parm1=\"1\" parm2=\"" + std::to_string(nodes) +
                                "\" parm3=\"1\" StringType=\"RGB Nodes\" StartChannel=\"1\" Controller=\"" + controller + "\" ModelChain=\"" + chain +
                                "\"><ControllerConnection Protocol=\"ws2811\" Port=\"" + std::to_string(port) + "\" " + extra + "/></model>";
        REQUIRE(doc.load_string(xml.c_str()));
        Model* m = mm.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(m != nullptr);
        Rework();
        return m;
    }

    void Rework() {
        mm.ReworkStartChannel();
        mm.RecalcStartChannels();
    }

    ControllerConfigHashes Hashes() { return HashControllerConfig(ctl, &om, &mm); }
};

ControllerUploadRecord Record(const std::string& input, const std::string& output) {
    ControllerUploadRecord r;
    r.input = input;
    r.output = output;
    return r;
}

} // namespace

TEST_CASE("The controller config hash is stable and ignores what isn't uploaded", "[controllers][confighash]") {
    Fixture f;
    Model* a = f.Line("A", 1);
    const auto before = f.Hashes();
    CHECK(f.Hashes().output == before.output);
    CHECK(f.Hashes().input == before.input);
    CHECK_FALSE(before.hasPWM);

    a->GetModelScreenLocation().SetHcenterPos(123.0f);
    f.ctl->SetAutoUpload(true);
    f.Line("Z", 1, 20, "", "Other");
    CHECK(f.Hashes().output == before.output);
    CHECK(f.Hashes().input == before.input);
}

TEST_CASE("The output hash changes with the models on the ports", "[controllers][confighash]") {
    Fixture f;
    Model* a = f.Line("A", 1);
    f.Line("B", 2);
    const std::string before = f.Hashes().output;

    SECTION("port") {
        a->SetControllerPort(3);
    }
    SECTION("brightness") {
        a->SetControllerBrightness(40);
        CHECK(f.Hashes().output == before); // not sent until it is switched on
        a->GetCtrlConn().SetProperty(CtrlProps::BRIGHTNESS_ACTIVE);
    }
    SECTION("another model") {
        f.Line("C", 4);
    }
    SECTION("another model chained in") {
        f.Line("C", 1, 10, ">A");
    }
    f.Rework();
    CHECK(f.Hashes().output != before);
}

TEST_CASE("A longer model changes the hash for the controllers it moves", "[controllers][confighash]") {
    Fixture f;
    f.Line("A", 1);
    f.Line("Z", 1, 20, "", "Other");
    const auto before = HashControllerConfig(f.other, &f.om, &f.mm);
    f.Line("B", 2, 200);
    CHECK(HashControllerConfig(f.other, &f.om, &f.mm).output != before.output);
}

TEST_CASE("Controller settings change the hash", "[controllers][confighash]") {
    Fixture f;
    f.Line("A", 1);
    f.ctl->SetFullxLightsControl(true);
    const auto before = f.Hashes();

    SECTION("default brightness is only sent with full control") {
        f.ctl->SetDefaultBrightnessUnderFullControl(55);
        CHECK(f.Hashes().output != before.output);
        CHECK(f.Hashes().input == before.input);
        f.ctl->SetFullxLightsControl(false);
        const std::string partial = f.Hashes().output;
        f.ctl->SetDefaultBrightnessUnderFullControl(66);
        CHECK(f.Hashes().output == partial);
    }
    SECTION("protocol") {
        f.ctl->SetProtocol(OUTPUT_DDP);
        f.om.SomethingChanged();
        CHECK(f.Hashes().input != before.input);
        CHECK(f.Hashes().output != before.output);
    }
}

TEST_CASE("The upload status compares with what was uploaded", "[controllers][confighash]") {
    Fixture f;
    f.Line("A", 1);
    const ControllerCaps* caps = ControllerCaps::GetControllerConfig(f.ctl);
    REQUIRE(caps != nullptr);
    REQUIRE(HasSeparateInputUpload(f.ctl, caps));
    const auto was = f.Hashes();

    CHECK(GetControllerUploadStatus(f.ctl, caps, was, {}).state == ControllerUploadState::Unknown);
    CHECK(GetControllerUploadStatus(f.ctl, caps, was, Record("", was.output)).state == ControllerUploadState::Unknown);
    CHECK(GetControllerUploadStatus(f.ctl, caps, was, Record("0:1", "0:1")).state == ControllerUploadState::Unknown);
    CHECK(GetControllerUploadStatus(f.ctl, caps, was, Record(was.input, was.output)).state == ControllerUploadState::UpToDate);
    CHECK(GetControllerUploadStatus(f.ctl, nullptr, was, Record(was.input, was.output)).state == ControllerUploadState::NotApplicable);

    f.ctl->SetDefaultBrightnessUnderFullControl(55);
    auto status = GetControllerUploadStatus(f.ctl, caps, f.Hashes(), Record(was.input, was.output));
    CHECK(status.state == ControllerUploadState::NeedsUpload);
    CHECK(status.outputChanged);
    CHECK_FALSE(status.inputChanged);
    CHECK(status.Label() == "Needs Output Upload");
    CHECK(status.Token() == "needsUpload");
}

TEST_CASE("The upload status tells of changes made on the controller", "[controllers][confighash]") {
    Fixture f;
    f.Line("A", 1);
    const ControllerCaps* caps = ControllerCaps::GetControllerConfig(f.ctl);
    const auto was = f.Hashes();
    auto record = Record(was.input, was.output);
    record.reported = { HashConfigText("in"), HashConfigText("out"), HashConfigText("mode") };
    ControllerReadback read;
    read.ok = true;
    read.reported = record.reported;
    auto state = [&] { return GetControllerUploadStatus(f.ctl, caps, f.Hashes(), record, &read).state; };
    CHECK(state() == ControllerUploadState::UpToDate);

    read.reported.input = ""; // not reported by this controller
    CHECK(state() == ControllerUploadState::UpToDate);

    SECTION("outputs") { read.reported.output = HashConfigText("edited"); }
    SECTION("inputs") { read.reported.input = HashConfigText("edited"); }
    SECTION("mode") { read.reported.shared = HashConfigText("edited"); }
    CHECK(state() == ControllerUploadState::ChangedOnController);
    CHECK(GetControllerUploadStatus(f.ctl, caps, was, record, &read).Token() == "changedOnController");

    read.ok = false;
    CHECK(state() == ControllerUploadState::UpToDate);

    read.ok = true;
    f.ctl->SetDefaultBrightnessUnderFullControl(55);
    CHECK(state() == ControllerUploadState::NeedsUpload);
}

TEST_CASE("The record kept on the controller wins over this computer's", "[controllers][confighash]") {
    const auto local = Record("localIn", "localOut");
    ControllerReadback read;
    read.ok = true;
    CHECK(ChooseUploadRecord(local, false, nullptr).output == "localOut");
    CHECK(ChooseUploadRecord(local, false, &read).output == "localOut");

    read.record = Record("", "theirsOut");
    read.record.reported.output = "theirsReported";
    const auto chosen = ChooseUploadRecord(local, false, &read);
    CHECK(chosen.input == "localIn");
    CHECK(chosen.output == "theirsOut");
    CHECK(chosen.reported.output == "theirsReported");
    CHECK(ChooseUploadRecord(local, true, &read).output == "localOut");
}
