#include "test_seq_automation_wiring_show.h"

#include "controllers/ControllerCaps.h"
#include "outputs/ControllerEthernet.h"
#include "outputs/DDPOutput.h"

#include <pugixml.hpp>

// Adding, changing, renaming, ordering and deleting controllers through
// automation: one layout undo step each, all or nothing, with the models that
// refer to a controller following it.

using namespace seqauto_test;

namespace {

struct ControllerFixture : WiringFixture {
    using WiringFixture::WiringFixture;
    Controller* C(const std::string& n) { return ctx._outputManager.GetController(n); }
    std::vector<std::string> Order() {
        std::vector<std::string> out;
        for (Controller* c : ctx._outputManager.GetControllers()) out.push_back(c->GetName());
        return out;
    }
    SeqAutomationResult Set(const std::string& name, const json& settings) {
        return Run("setControllers", { { "changes", json::array({ { { "controller", name }, { "settings", settings } } }) } });
    }
    SeqAutomationResult Create(json settings, const std::string& type = "Ethernet") {
        settings["active"] = "Inactive"; // not pinged
        return Run("addControllers", { { "controllers", json::array({ { { "type", type }, { "settings", settings } } }) } });
    }
    json Settings(const std::string& name) {
        auto r = Run("getControllerSettings", { { "names", json::array({ name }) } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        REQUIRE(r.body["controllers"].size() == 1);
        return r.body["controllers"][0]["settings"];
    }
    // The refused call left the controllers, the layout and the undo stack alone.
    void Refused(const std::function<SeqAutomationResult()>& call, const std::string& says, int code = 400) {
        const Collab::LayoutFiles before = Files();
        const size_t steps = host.layoutUndo.size();
        auto r = call();
        INFO(r.body.dump());
        CHECK(r.code == code);
        CHECK(r.body.dump().find(says) != std::string::npos);
        CHECK(host.layoutUndo.size() == steps);
        CHECK(Files().networks == before.networks);
        CHECK(Same(before));
    }
};

// Models the shared fixture's vendor doesn't have.
struct MoreCaps {
    explicit MoreCaps(ControllerFixture& f) {
        auto& dir = f.show.caps.dir;
        dir.Write("controllers/other.xcontroller", R"(<Vendor Name="OtherVendor">
            <Controller Name="Strings"><Variant Name="" ID="Strings"><SupportsAutoLayout/><SupportsUniversePerString/>
                <InputProtocols><Protocol>e131</Protocol><Protocol>ddp</Protocol></InputProtocols></Variant></Controller>
            <Controller Name="Prefers"><Variant Name="" ID="Prefers"><SupportsAutoLayout/><PreferredInputProtocol>DDP</PreferredInputProtocol>
                <InputProtocols><Protocol>e131</Protocol><Protocol>ddp</Protocol></InputProtocols></Variant></Controller>
        </Vendor>)");
        dir.Write("controllers/fpp.xcontroller", R"(<Vendor Name="FPP">
            <Controller Name="FPP"><Variant Name="" ID="FPP">
                <SerialProtocols><Protocol>DMX</Protocol><Protocol>GenericSerial</Protocol></SerialProtocols>
                <InputProtocols><Protocol>ddp-input</Protocol></InputProtocols></Variant></Controller>
        </Vendor>)");
        ControllerCaps::UnloadControllers();
        ControllerCaps::LoadControllers();
    }
};

bool Warns(const SeqAutomationResult& r, const std::string& text) {
    return r.body.contains("warnings") && r.body["warnings"].dump().find(text) != std::string::npos;
}

} // namespace

TEST_CASE("listControllerTypes gives the vendors, then a vendor's models", "[automation][layout][controllers]") {
    ControllerFixture f;
    auto r = f.Run("listControllerTypes");
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    bool found = false;
    for (const auto& v : r.body["vendors"]) found |= v["vendor"] == "TestVendor" && v["models"] == json::array({ "Cape" });
    CHECK(found);
    CHECK(r.body["protocols"].dump().find("E131") != std::string::npos);

    r = f.Run("listControllerTypes", { { "vendor", "testvendor" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    const json v = r.body["models"][0]["variants"][0];
    CHECK(v["protocols"] == json::array({ "DDP" }));
    CHECK(v["maxPixelPort"] == 4);
    CHECK(v["autoLayout"] == true);
    CHECK(f.Run("listControllerTypes", { { "vendor", "Nope" } }).code == 404);
    CHECK(f.Run("listControllerTypes", { { "type", "Wireless" } }).code == 400);
}

TEST_CASE("addControllers adds one ready to wire, as one undo step", "[automation][layout][controllers]") {
    ControllerFixture f;
    const Collab::LayoutFiles before = f.Files();
    // The vendor has one model, which takes only DDP: both are filled in.
    auto r = f.Create({ { "name", " Roof " }, { "vendor", "TestVendor" }, { "ip", "10.0.0.8" }, { "description", "Up top" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(f.C("Roof") != nullptr);
    CHECK(f.C("Roof")->GetModel() == "Cape");
    CHECK(f.C("Roof")->GetProtocol() == "DDP");
    CHECK(f.C("Roof")->GetIP() == "10.0.0.8");
    CHECK(f.C("Roof")->IsAutoLayout());
    CHECK(f.C("Roof")->IsAutoSize());
    CHECK(f.Order() == std::vector<std::string>{ "Ctl", "Fixed", "Auto", "Roof" });
    CHECK(r.body["controllers"][0]["settings"]["description"] == "Up top");
    CHECK_FALSE(r.body.contains("warnings"));
    CHECK(f.host.layoutUndo.size() == 1);

    REQUIRE(f.Wire(json::array({ { { "model", "Grid" }, { "controller", "Roof" }, { "protocol", "ws2811" }, { "port", 1 } } })).code == 200);
    CHECK(f.C("Roof")->GetChannels() == 36);
    CHECK(f.First("Grid") == f.C("Roof")->GetStartChannel());

    REQUIRE(f.host.UndoLayout());
    REQUIRE(f.host.UndoLayout());
    CHECK(f.C("Roof") == nullptr);
    CHECK(f.Same(before));
}

TEST_CASE("addControllers places several, of every type, all or nothing", "[automation][layout][controllers]") {
    ControllerFixture f;
    auto r = f.Run("addControllers", { { "controllers", json::array({
        { { "position", 1 }, { "settings", { { "name", "Flood" }, { "active", "Inactive" }, { "protocol", "sACN" }, { "ip", "multicast" }, { "autoSize", false }, { "universe", 20 }, { "universes", 3 }, { "channels", 510 } } } },
        { { "type", "serial" }, { "settings", { { "name", "Dongle" }, { "vendor", "" }, { "protocol", "dmx" }, { "port", "ttyTest" }, { "autoSize", false }, { "channels", 100 } } } },
        { { "type", "Null" }, { "settings", { { "name", "Spare" }, { "autoSize", false }, { "channels", 50 } } } } }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.Order() == std::vector<std::string>{ "Flood", "Ctl", "Fixed", "Auto", "Dongle", "Spare" });
    CHECK(f.C("Flood")->GetProtocol() == "E131");
    CHECK(f.C("Flood")->GetIP() == "MULTICAST");
    CHECK(f.C("Flood")->GetChannels() == 1530);
    CHECK(f.C("Flood")->GetOutputs().back()->GetUniverse() == 22);
    CHECK(f.C("Dongle")->GetProtocol() == "DMX");
    CHECK(f.C("Dongle")->GetChannels() == 100);
    CHECK(f.C("Spare")->GetChannels() == 50);
    // Later controllers moved up, and what starts on them went along.
    CHECK(f.C("Ctl")->GetStartChannel() == 1531);
    CHECK(f.host.layoutUndo.size() == 1);

    f.Refused([&] {
        return f.Run("addControllers", { { "controllers", json::array({ { { "settings", { { "name", "One" } } } }, { { "settings", { { "name", "Ctl" } } } } }) } });
    }, "already a controller");
}

TEST_CASE("setControllers changes settings and can take its own reply back", "[automation][layout][controllers]") {
    ControllerFixture f;
    const Collab::LayoutFiles before = f.Files();
    for (const auto& name : f.Order()) {
        INFO(name);
        auto r = f.Set(name, f.Settings(name));
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        CHECK(f.Same(before));
    }
    CHECK(f.host.layoutUndo.empty());

    auto r = f.Set("Ctl", { { "ip", "10.0.0.50" }, { "channels", 3000 }, { "active", "xlights only" }, { "channelsPerPacket", 1200 }, { "monitor", false } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.C("Ctl")->GetIP() == "10.0.0.50");
    CHECK(f.C("Ctl")->GetFirstOutput()->GetIP() == "10.0.0.50");
    CHECK(f.C("Ctl")->GetChannels() == 3000);
    CHECK(f.C("Ctl")->GetActive() == Controller::ACTIVESTATE::ACTIVEINXLIGHTSONLY);
    CHECK(dynamic_cast<DDPOutput*>(f.C("Ctl")->GetFirstOutput())->GetChannelsPerPacket() == 1200);
    CHECK_FALSE(f.C("Ctl")->IsMonitoring());
    CHECK(f.C("Fixed")->GetStartChannel() == 3001);

    r = f.Set("Fixed", { { "universe", 40 }, { "universes", 2 }, { "channels", 512 }, { "priority", 50 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.C("Fixed")->GetChannels() == 1024);
    CHECK(f.C("Fixed")->GetFirstOutput()->GetUniverse() == 40);
    CHECK(f.C("Fixed")->GetOutputs().back()->GetUniverse() == 41);
    r = f.Set("Fixed", { { "protocol", "DDP" } });
    REQUIRE(r.code == 200);
    CHECK(f.C("Fixed")->GetProtocol() == "DDP");
    CHECK(f.C("Fixed")->GetOutputCount() == 1);
    REQUIRE(f.Set("Fixed", { { "protocol", "Player Only" } }).code == 200);
    REQUIRE(f.Set("Fixed", { { "protocol", "ArtNet" } }).code == 200);
    CHECK(f.C("Fixed")->GetOutputCount() == 1);

    while (!f.host.layoutUndo.empty()) REQUIRE(f.host.UndoLayout());
    CHECK(f.Same(before));
}

TEST_CASE("setControllers renames a controller and what refers to it follows", "[automation][layout][controllers]") {
    ControllerFixture f;
    REQUIRE(f.Wire(json::array({ { { "model", "Line" }, { "controller", "Ctl" }, { "protocol", "ws2811" }, { "port", 2 } },
                                 { { "model", "Arch" }, { "startChannel", "!Ctl:700" } } })).code == 200);
    const Collab::LayoutFiles before = f.Files();
    const long long line = f.First("Line");
    auto r = f.Set("Ctl", { { "name", "Porch" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.C("Ctl") == nullptr);
    REQUIRE(f.C("Porch") != nullptr);
    CHECK(f.M("Line")->GetControllerName() == "Porch");
    CHECK(f.M("Line")->GetControllerPort() == 2);
    CHECK(f.First("Line") == line);
    CHECK(f.M("Arch")->GetModelStartChannel() == "!Porch:700");
    CHECK(f.First("Arch") == 700);
    CHECK(f.Files().rgbEffects.find("Ctl:") == std::string::npos);
    REQUIRE(f.host.UndoLayout());
    CHECK(f.M("Line")->GetControllerName() == "Ctl");
    CHECK(f.Same(before));
}

TEST_CASE("setControllers swaps names in one call without mixing the models up", "[automation][layout][controllers]") {
    ControllerFixture f;
    REQUIRE(f.Wire(json::array({ { { "model", "Line" }, { "controller", "Ctl" }, { "protocol", "ws2811" }, { "port", 1 } },
                                 { { "model", "Grid" }, { "controller", "Auto" }, { "protocol", "ws2811" }, { "port", 1 } } })).code == 200);
    auto change = [](const char* from, const char* to) { return json{ { "controller", from }, { "settings", { { "name", to } } } }; };
    auto r = f.Run("setControllers", { { "changes", json::array({ change("Ctl", "Temp"), change("Auto", "Ctl"), change("Temp", "Auto") }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.M("Line")->GetControllerName() == "Auto");
    CHECK(f.M("Grid")->GetControllerName() == "Ctl");
    CHECK(f.C("Auto")->GetIP() == "10.0.0.5");
    CHECK(f.C("Ctl")->GetIP() == "10.0.0.7");
    CHECK(r.body["controllers"].size() == 2);
}

TEST_CASE("setControllers moves a controller and the models on it", "[automation][layout][controllers]") {
    ControllerFixture f;
    REQUIRE(f.Wire(json::array({ { { "model", "Line" }, { "controller", "Auto" }, { "protocol", "ws2811" }, { "port", 1 } } })).code == 200);
    auto r = f.Run("setControllers", { { "changes", json::array({ { { "controller", "Auto" }, { "position", 1 } } }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.Order() == std::vector<std::string>{ "Auto", "Ctl", "Fixed" });
    CHECK(r.body["controllers"][0]["position"] == 1);
    CHECK(f.First("Line") == 1);
    REQUIRE(f.Run("setControllers", { { "changes", json::array({ { { "controller", "Auto" }, { "position", 3 } } }) } }).code == 200);
    CHECK(f.Order() == std::vector<std::string>{ "Ctl", "Fixed", "Auto" });
    CHECK(f.First("Line") == f.C("Auto")->GetStartChannel());
    f.Refused([&] { return f.Run("setControllers", { { "changes", json::array({ { { "controller", "Auto" }, { "position", 4 } } }) } }); }, "position");
}

TEST_CASE("setControllers follows an address in start channels", "[automation][layout][controllers]") {
    ControllerFixture f;
    REQUIRE(f.Wire(json::array({ { { "model", "Grid" }, { "startChannel", "#10.0.0.6:10:5" } } })).code == 200);
    const long long first = f.First("Grid");
    auto r = f.Set("Fixed", { { "ip", "10.0.0.60" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.M("Grid")->GetModelStartChannel() == "#10.0.0.60:10:5");
    CHECK(f.First("Grid") == first);
}

TEST_CASE("setControllers reloads the controllers once when an auto-sized one is resized too", "[automation][layout][controllers]") {
    ControllerFixture f;
    REQUIRE(f.Wire(json::array({ { { "model", "Line" }, { "controller", "Ctl" }, { "protocol", "ws2811" }, { "port", 1 } } })).code == 200);
    const Collab::LayoutFiles before = f.Files();
    const int reloads = f.host.controllerReloads;
    auto r = f.Set("Ctl", { { "autoSize", true } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.C("Ctl")->GetChannels() == 12);
    CHECK(r.body["controllers"][0]["totalChannels"] == 12);
    CHECK(f.host.controllerReloads == reloads + 1);
    CHECK(f.host.layoutUndo.back().after.networks == f.Files().networks);
    REQUIRE(f.host.UndoLayout());
    CHECK(f.C("Ctl")->GetChannels() == 6000);
    CHECK(f.Same(before));
}

TEST_CASE("setControllers refuses what the editors don't allow", "[automation][layout][controllers]") {
    ControllerFixture f;
    auto refused = [&](const char* name, const json& s, const char* says, int code = 400) {
        INFO(s.dump());
        f.Refused([&] { return f.Set(name, s); }, says, code);
    };
    refused("Nope", { { "ip", "10.0.0.9" } }, "no controller", 404);
    refused("Ctl", { { "colour", "red" } }, "isn't a controller setting");
    refused("Ctl", { { "name", "Auto" } }, "already a controller");
    refused("Ctl", { { "name", "" } }, "can't be");
    refused("Ctl", { { "name", "No Controller" } }, "can't be");
    refused("Ctl", { { "name", "a:b" } }, "can't be");
    refused("Ctl", { { "name", nullptr } }, "null");
    refused("Ctl", { { "vendor", "Nope" } }, "isn't a vendor");
    refused("Ctl", { { "model", "Nope" } }, "isn't a model");
    refused("Ctl", { { "variant", "Nope" } }, "isn't a variant");
    refused("Ctl", { { "protocol", "E131" } }, "isn't a protocol");
    refused("Fixed", { { "protocol", "ZCPP" } }, "isn't a protocol");
    refused("Fixed", { { "protocol", "DMX" } }, "isn't a protocol");
    refused("Ctl", { { "ip", "not an ip!" } }, "isn't an IP");
    refused("Ctl", { { "ip", "MULTICAST" } }, "only E131");
    refused("Ctl", { { "fppProxy", "10.0.0.5" } }, "own FPP proxy");
    refused("Ctl", { { "id", 3 } }, "used by another");
    refused("Fixed", { { "id", 9 } }, "doesn't apply");
    refused("Ctl", { { "universe", 9 } }, "doesn't apply");
    refused("Ctl", { { "port", "COM1" } }, "doesn't apply");
    refused("Auto", { { "channels", 500 } }, "autoSize");
    refused("Fixed", { { "autoSize", true } }, "autoLayout");
    refused("Fixed", { { "universe", 0 } }, "from 1 to 64000");
    refused("Fixed", { { "universe", 63999 }, { "universes", 5 } }, "go past");
    refused("Fixed", { { "channels", 513 } }, "from 1 to 512");
    refused("Fixed", { { "priority", 101 } }, "from 0 to 100");
    refused("Ctl", { { "active", "maybe" } }, "xLights Only");
    refused("Ctl", { { "monitor", "maybe" } }, "true or false");
    refused("Ctl", { { "description", 5 } }, "a string");
    // One bad change undoes the good one before it.
    f.Refused([&] {
        return f.Run("setControllers", { { "changes", json::array({ { { "controller", "Ctl" }, { "settings", { { "ip", "10.0.0.9" } } } }, { { "controller", "Auto" }, { "settings", { { "ip", "?" } } } } }) } });
    }, "isn't an IP");
    f.Refused([&] { return f.Run("setControllers", { { "changes", json::array({ { { "controller", "Ctl" }, { "ip", "10.0.0.9" } } }) } }); }, "go in 'settings'");
}

TEST_CASE("Controller edits warn about addresses that clash or are missing", "[automation][layout][controllers]") {
    ControllerFixture f;
    CHECK(Warns(f.Create({ { "name", "NoIP" }, { "vendor", "TestVendor" } }), "no ip"));
    CHECK(Warns(f.Create({ { "name", "Twin" }, { "vendor", "TestVendor" }, { "ip", "10.0.0.5" } }), "same ip"));
    CHECK(Warns(f.Create({ { "name", "Same" }, { "protocol", "E131" }, { "ip", "10.0.0.6" }, { "universe", 10 } }), "same universes"));
    CHECK_FALSE(Warns(f.Create({ { "name", "Next" }, { "protocol", "E131" }, { "ip", "10.0.0.6" }, { "universe", 11 } }), "same universes"));
}

TEST_CASE("deleteControllers takes the models off it and undo puts them back", "[automation][layout][controllers]") {
    ControllerFixture f;
    REQUIRE(f.Wire(json::array({ { { "model", "Line" }, { "controller", "Ctl" }, { "protocol", "ws2811" }, { "port", 2 } },
                                 { { "model", "Grid" }, { "controller", "Ctl" }, { "protocol", "ws2811" }, { "port", 2 }, { "chainAfter", "Line" } },
                                 { { "model", "Arch" }, { "startChannel", "!Ctl:700" } } })).code == 200);
    const Collab::LayoutFiles before = f.Files();
    auto r = f.Run("deleteControllers", { { "names", json::array({ "Ctl" }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.Order() == std::vector<std::string>{ "Fixed", "Auto" });
    CHECK(r.body["modelsUnwired"].size() == 3);
    CHECK(f.M("Line")->GetControllerName() == "No Controller");
    CHECK(f.M("Grid")->GetModelChain() == "");
    CHECK(f.First("Arch") == 1);
    CHECK(f.Files().rgbEffects.find("!Ctl") == std::string::npos);
    REQUIRE(f.host.UndoLayout());
    CHECK(f.M("Line")->GetControllerPort() == 2);
    CHECK(f.First("Arch") == 700);
    CHECK(f.Same(before));
    f.Refused([&] { return f.Run("deleteControllers", { { "names", json::array({ "Auto", "Nope" }) } }); }, "Nope", 404);
}

TEST_CASE("Controller edits need a session that may change the layout", "[automation][layout][controllers]") {
    ControllerFixture f;
    f.MakeRemote();
    const json change = { { "changes", json::array({ { { "controller", "Ctl" }, { "settings", { { "ip", "10.0.0.9" } } } } }) } };
    CHECK(f.Run("setControllers", change).code >= 400);
    CHECK(f.C("Ctl")->GetIP() == "10.0.0.5");
    json with = change;
    with["session"] = f.Approve();
    auto r = f.Run("setControllers", with);
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.C("Ctl")->GetIP() == "10.0.0.9");
}

TEST_CASE("Controller names are found however they are spaced", "[automation][layout][controllers]") {
    ControllerFixture f;
    REQUIRE(f.Wire(json::array({ { { "model", "Line" }, { "controller", "Ctl" }, { "protocol", "ws2811" }, { "port", 2 } } })).code == 200);
    CHECK(f.Settings(" Ctl ")["name"] == "Ctl");
    REQUIRE(f.Set("Ctl ", { { "name", "Porch" } }).code == 200);
    CHECK(f.M("Line")->GetControllerName() == "Porch");
    auto r = f.Run("deleteControllers", { { "names", json::array({ "Porch ", " Porch" }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.C("Porch") == nullptr);
    CHECK(r.body["deleted"] == json::array({ "Porch" }));
    CHECK(r.body["modelsUnwired"] == json::array({ "Line" }));
    CHECK(f.M("Line")->GetControllerName() == "No Controller");
}

TEST_CASE("setControllers follows an address given together with a state", "[automation][layout][controllers]") {
    ControllerFixture f;
    REQUIRE(f.Wire(json::array({ { { "model", "Grid" }, { "startChannel", "#10.0.0.6:10:5" } } })).code == 200);
    // Active first, so the address has been resolved before it goes inactive.
    REQUIRE(f.Set("Fixed", { { "active", "Active" } }).code == 200);
    auto r = f.Set("Fixed", { { "ip", "10.0.0.60" }, { "active", "Inactive" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.M("Grid")->GetModelStartChannel() == "#10.0.0.60:10:5");
}

TEST_CASE("setControllers swaps two addresses and keeps one that is still in use", "[automation][layout][controllers]") {
    ControllerFixture f;
    REQUIRE(f.Create({ { "name", "Other" }, { "protocol", "E131" }, { "ip", "10.0.0.16" }, { "universe", 30 } }).code == 200);
    REQUIRE(f.Wire(json::array({ { { "model", "Grid" }, { "startChannel", "#10.0.0.6:10:5" } }, { { "model", "Line" }, { "startChannel", "#10.0.0.16:30:7" } } })).code == 200);
    auto change = [](const char* name, const char* ip) { return json{ { "controller", name }, { "settings", { { "ip", ip } } } }; };
    auto r = f.Run("setControllers", { { "changes", json::array({ change("Fixed", "10.0.0.16"), change("Other", "10.0.0.6") }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.M("Grid")->GetModelStartChannel() == "#10.0.0.16:10:5");
    CHECK(f.M("Line")->GetModelStartChannel() == "#10.0.0.6:30:7");

    REQUIRE(f.Create({ { "name", "Shares" }, { "protocol", "E131" }, { "ip", "10.0.0.16" }, { "universe", 50 } }).code == 200);
    REQUIRE(f.Set("Shares", { { "ip", "10.0.0.17" } }).code == 200);
    CHECK(f.M("Grid")->GetModelStartChannel() == "#10.0.0.16:10:5");
}

TEST_CASE("Generic Serial can be used through an FPP", "[automation][layout][controllers]") {
    ControllerFixture f;
    MoreCaps more(f);
    auto l = f.Run("listControllerTypes", { { "type", "Serial" }, { "vendor", "FPP" } });
    REQUIRE(l.code == 200);
    CHECK(l.body["models"][0]["variants"][0]["protocols"] == json::array({ "DMX", "Generic Serial" }));
    auto r = f.Create({ { "name", "Remote" }, { "vendor", "FPP" }, { "model", "FPP" }, { "protocol", "Generic Serial" }, { "ip", "10.0.0.30" }, { "port", "ttyUSB0" }, { "prefix", "\\x55" } }, "Serial");
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.C("Remote")->GetProtocol() == "Generic Serial");
    CHECK(f.Settings("Remote")["prefix"] == "\\x55");
}

TEST_CASE("Settings the capability files no longer list can be sent back", "[automation][layout][controllers]") {
    ControllerFixture f;
    MoreCaps more(f);
    // Only DDP and E131 are taken now; then the model goes altogether.
    REQUIRE(f.Set("Fixed", { { "protocol", "ArtNet" } }).code == 200);
    f.C("Fixed")->SetVendor("OtherVendor");
    f.C("Fixed")->SetModel("Strings");
    json s = f.Settings("Fixed");
    REQUIRE(s["protocol"] == "ArtNet");
    s["description"] = "Kept";
    auto r = f.Set("Fixed", s);
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.C("Fixed")->GetProtocol() == "ArtNet");
    CHECK(f.C("Fixed")->GetDescription() == "Kept");

    // The model first: one that is still known is moved to its new vendor on load.
    for (auto set : { &Controller::SetModel, &Controller::SetVendor, &Controller::SetVariant }) {
        (f.C("Ctl")->*set)("Gone");
        s = f.Settings("Ctl");
        s["description"] = s["description"].get<std::string>() + "x";
        r = f.Set("Ctl", s);
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        CHECK(f.C("Ctl")->GetProtocol() == "DDP");
    }
    CHECK(f.C("Ctl")->GetVendor() == "Gone");
    // A protocol that is asked for is still checked.
    f.Refused([&] { return f.Set("Fixed", { { "protocol", "OPC" } }); }, "isn't a protocol");
}

TEST_CASE("OPC universes can be larger than DMX ones and are split for protocols that can't", "[automation][layout][controllers]") {
    ControllerFixture f;
    auto r = f.Set("Fixed", { { "protocol", "OPC" }, { "universe", 0 }, { "channels", 2000 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.C("Fixed")->GetChannels() == 2000);
    f.Refused([&] { return f.Set("Fixed", { { "channels", 65536 } }); }, "to 65535");
    r = f.Set("Fixed", { { "protocol", "E131" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.C("Fixed")->GetOutputCount() == 4);
    CHECK(f.C("Fixed")->GetFirstOutput()->GetChannels() == 510);
    CHECK(f.C("Fixed")->GetFirstOutput()->GetUniverse() == 1);
    CHECK(f.C("Fixed")->GetOutputs().back()->GetUniverse() == 4);
    CHECK(Warns(r, "too large"));
    CHECK(Warns(r, "start at 1"));
}

TEST_CASE("A protocol change moves universes the new protocol can't have", "[automation][layout][controllers]") {
    ControllerFixture f;
    REQUIRE(f.Set("Fixed", { { "protocol", "ArtNet" }, { "universe", 0 }, { "universes", 2 } }).code == 200);
    auto r = f.Set("Fixed", { { "protocol", "E131" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.C("Fixed")->GetFirstOutput()->GetUniverse() == 1);
    CHECK(f.C("Fixed")->GetOutputs().back()->GetUniverse() == 2);
    CHECK(Warns(r, "start at 1"));
    r = f.Set("Fixed", { { "protocol", "ArtNet" } });
    REQUIRE(r.code == 200);
    CHECK(f.C("Fixed")->GetFirstOutput()->GetUniverse() == 1);
    CHECK_FALSE(r.body.contains("warnings"));
}

TEST_CASE("A model's preferred protocol is used when the same call turns auto layout on", "[automation][layout][controllers]") {
    ControllerFixture f;
    MoreCaps more(f);
    auto r = f.Set("Fixed", { { "vendor", "OtherVendor" }, { "model", "Prefers" }, { "autoLayout", true } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.C("Fixed")->GetProtocol() == "DDP");
}

TEST_CASE("Universes an auto size would discard are refused", "[automation][layout][controllers]") {
    ControllerFixture f;
    MoreCaps more(f);
    REQUIRE(f.Create({ { "name", "Str" }, { "vendor", "OtherVendor" }, { "model", "Strings" }, { "protocol", "E131" }, { "ip", "10.0.0.40" } }).code == 200);
    f.Refused([&] { return f.Set("Str", { { "universe", 20 } }); }, "universePerString");
    f.Refused([&] { return f.Set("Str", { { "channels", 170 } }); }, "autoSize false");
    f.Refused([&] { return f.Set("Str", { { "channels", 170 }, { "universePerString", true } }); }, "autoSize false");
    auto r = f.Set("Str", { { "universe", 20 }, { "universePerString", true } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(f.Wire(json::array({ { { "model", "Line" }, { "controller", "Str" }, { "port", 1 } } })).code == 200);
    CHECK(f.C("Str")->GetFirstOutput()->GetUniverse() == 20);
    REQUIRE(f.Set("Str", { { "autoSize", false }, { "universe", 25 }, { "channels", 170 } }).code == 200);
    CHECK(f.C("Str")->GetFirstOutput()->GetUniverse() == 25);
    CHECK(f.C("Str")->GetFirstOutput()->GetChannels() == 170);
}

TEST_CASE("A serial controller needs auto layout to be auto sized", "[automation][layout][controllers]") {
    ControllerFixture f;
    REQUIRE(f.Create({ { "name", "Dongle" }, { "vendor", "" }, { "protocol", "DMX" }, { "port", "ttyTest" }, { "autoLayout", false } }, "Serial").code == 200);
    CHECK_FALSE(f.Settings("Dongle").contains("autoSize"));
    f.Refused([&] { return f.Set("Dongle", { { "autoSize", true } }); }, "needs autoLayout");
    REQUIRE(f.Set("Dongle", { { "autoLayout", true }, { "autoSize", true } }).code == 200);
    CHECK(f.C("Dongle")->IsAutoSize());
}

TEST_CASE("The prefix setting shows escapes as they are typed", "[automation][layout][controllers]") {
    const auto* cmd = FindSeqAutomationCommand("setControllers");
    REQUIRE(cmd != nullptr);
    const std::string d = cmd->inputSchema["properties"]["changes"]["items"]["properties"]["settings"]["properties"]["prefix"]["description"];
    CHECK(d.find("(\\xNN, \\n...)") != std::string::npos);
}

TEST_CASE("A controller can leave a shared address and be auto sized in one call", "[automation][layout][controllers]") {
    ControllerFixture f;
    REQUIRE(f.Create({ { "name", "Twin" }, { "vendor", "TestVendor" }, { "ip", "10.0.0.5" }, { "autoSize", false } }).code == 200);
    f.Refused([&] { return f.Set("Twin", { { "autoSize", true } }); }, "auto sized");
    auto r = f.Set("Twin", { { "autoSize", true }, { "ip", "10.0.0.50" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.C("Twin")->IsAutoSize());
    CHECK(f.C("Twin")->GetIP() == "10.0.0.50");
}

TEST_CASE("A serial controller starts without a vendor and loses an FPP's address with it", "[automation][layout][controllers]") {
    ControllerFixture f;
    MoreCaps more(f);
    auto r = f.Create({ { "name", "Dongle" }, { "protocol", "DMX" }, { "port", "ttyTest" } }, "Serial");
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.C("Dongle")->GetVendor().empty());
    CHECK(f.C("Dongle")->GetModel().empty());
    REQUIRE(f.Set("Dongle", { { "vendor", "FPP" }, { "ip", "10.0.0.30" }, { "port", "ttyUSB0" } }).code == 200);
    CHECK(f.C("Dongle")->GetIP() == "10.0.0.30");
    REQUIRE(f.Set("Dongle", { { "vendor", "" } }).code == 200);
    CHECK(f.Settings("Dongle")["port"] == "ttyUSB0");
}

TEST_CASE("A new address can't make a controller its own FPP proxy", "[automation][layout][controllers]") {
    ControllerFixture f;
    REQUIRE(f.Set("Ctl", { { "fppProxy", "10.0.0.8" } }).code == 200);
    f.Refused([&] { return f.Set("Ctl", { { "ip", "10.0.0.8" } }); }, "own FPP proxy");
    REQUIRE(f.Set("Ctl", { { "ip", "10.0.0.8" }, { "fppProxy", "10.0.0.5" } }).code == 200);
}

TEST_CASE("Controller edits warn once about a clash, and about deleting a base controller", "[automation][layout][controllers]") {
    ControllerFixture f;
    json both = json::array();
    for (const char* n : { "One", "Two" }) both.push_back({ { "settings", { { "name", n }, { "vendor", "TestVendor" }, { "ip", "10.0.0.70" }, { "active", "Inactive" } } } });
    auto r = f.Run("addControllers", { { "controllers", both } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    int clashes = 0;
    for (const auto& w : r.body["warnings"]) clashes += w.get<std::string>().find("same ip") != std::string::npos;
    CHECK(clashes == 1);
    CHECK_FALSE(Warns(f.Run("deleteControllers", { { "names", json::array({ "One" }) } }), "base show folder"));
    f.C("Two")->SetFromBase(true);
    CHECK(Warns(f.Run("deleteControllers", { { "names", json::array({ "Two" }) } }), "adds it back"));
}

TEST_CASE("The fixed channel value says what 0 does", "[automation][layout][modelmeta]") {
    ControllerFixture f;
    CHECK(f.Run("describeModelType", { { "type", "DmxGeneral" } }).body.dump().find("0 leaves the channel alone") != std::string::npos);
}

TEST_CASE("Wiring, controller and preview size edits and their undo make the frames older than the layout", "[automation][layout][controllers]") {
    ControllerFixture f;
    SequenceData& sd = f.ctx.GetSeqData();
    sd.init(512, 40, 25);
    auto older = [&](const SeqAutomationResult& r) {
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        CHECK(sd.LayoutIsNewer());
        sd.SetLayoutIsNewer(false);
        REQUIRE(f.host.UndoLayout());
        CHECK(sd.LayoutIsNewer());
        sd.SetLayoutIsNewer(false);
    };
    older(f.Wire(json::array({ { { "model", "Line" }, { "controller", "Ctl" }, { "protocol", "ws2811" }, { "port", 1 } } })));
    older(f.Set("Ctl", { { "channels", 3000 } }));
    older(f.Run("setLayoutSettings", { { "width", 1920 }, { "height", 1080 } }));

    REQUIRE(f.Run("setLayoutSettings", { { "backgroundBrightness", 60 } }).code == 200);
    CHECK_FALSE(sd.LayoutIsNewer());
}
