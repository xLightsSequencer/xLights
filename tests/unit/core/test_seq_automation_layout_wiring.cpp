#include "test_seq_automation_common.h"

#include "models/Model.h"
#include "models/ModelManager.h"
#include "models/ModelSetManager.h"
#include "outputs/Controller.h"
#include "outputs/OutputManager.h"
#include "support/VendorCapsFixture.h"

#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <pugixml.hpp>
#include <set>
#include <sstream>

// Wiring (controller, protocol, port, start channel), model sets and the
// layout's settings (backgrounds, canvas size, 2D/3D) through automation: one
// layout undo step each, through the shared layout edit path.
//
// The host here also holds the sections only the apps hold (settings and
// layoutGroups) and the controllers file, and reloads them on apply the way
// the desktop (ReloadMergedLayoutSections) and the iPad
// (ReloadHostLayoutSections, ReloadControllers) do.

using namespace seqauto_test;

namespace {

const char* kCaps = R"(<Vendor Name="TestVendor">
    <Controller Name="Cape">
        <Variant Name="" ID="Cape">
            <SupportsAutoLayout/>
            <MaxPixelPort>4</MaxPixelPort>
            <MaxSerialPort>1</MaxSerialPort>
            <MaxPixelPortChannels>4800</MaxPixelPortChannels>
            <MaxSerialPortChannels>512</MaxSerialPortChannels>
            <SupportsSmartRemotes>3</SupportsSmartRemotes>
            <SmartRemoteTypes><Type>falcon_v1</Type><Type>fpp_v2</Type></SmartRemoteTypes>
            <PixelProtocols><Protocol>ws2811</Protocol><Protocol>apa102</Protocol></PixelProtocols>
            <SerialProtocols><Protocol>dmx</Protocol></SerialProtocols>
            <InputProtocols><Protocol>ddp</Protocol></InputProtocols>
        </Variant>
    </Controller>
</Vendor>)";

void Loggers() {
    for (const char* n : { "work", "curl", "render", "job" }) {
        if (!spdlog::get(n)) spdlog::register_logger(std::make_shared<spdlog::logger>(n, std::make_shared<spdlog::sinks::null_sink_mt>()));
    }
}

const char* kModels = "<model name=\"Grid\" DisplayAs=\"Matrix\" StartChannel=\"1\" NumStrings=\"3\" NodesPerString=\"4\" StrandsPerString=\"1\"/>\n"
                      "<model name=\"Line\" DisplayAs=\"Single Line\" StartChannel=\"100\" NumStrings=\"1\" NodesPerString=\"4\"/>\n"
                      "<model name=\"Arch\" DisplayAs=\"Single Line\" StartChannel=\"200\" NumStrings=\"1\" NodesPerString=\"2\"/>\n";
const char* kGroups = "<modelGroup name=\"All\" models=\"Grid,Line\" layout=\"minimalGrid\" GridSize=\"400\" selected=\"0\"/>\n";

struct WiringShow {
    TempDir dir;
    FixFileReset reset;
    VendorCapsFixture caps{ kCaps };
    explicit WiringShow(const std::string& models = kModels, const std::string& groups = kGroups) {
        Loggers();
        // Ctl: 1-6000. Fixed (no auto layout): 6001-6510 (universe 10). Auto (auto size): after.
        dir.Write("xlights_networks.xml",
                  "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Networks computer=\"one\">\n"
                  "<Controller Id=\"1\" Name=\"Ctl\" Type=\"Ethernet\" Protocol=\"DDP\" IP=\"10.0.0.5\" Vendor=\"TestVendor\" Model=\"Cape\" Variant=\"\" AutoLayout=\"1\" AutoSize=\"0\">"
                  "<network NetworkType=\"DDP\" MaxChannels=\"6000\"/></Controller>\n"
                  "<Controller Id=\"2\" Name=\"Fixed\" Type=\"Ethernet\" Protocol=\"E131\" IP=\"10.0.0.6\" AutoLayout=\"0\">"
                  "<network NetworkType=\"E131\" ComPort=\"10.0.0.6\" BaudRate=\"10\" MaxChannels=\"510\"/></Controller>\n"
                  "<Controller Id=\"3\" Name=\"Auto\" Type=\"Ethernet\" Protocol=\"DDP\" IP=\"10.0.0.7\" Vendor=\"TestVendor\" Model=\"Cape\" Variant=\"\" AutoLayout=\"1\" AutoSize=\"1\">"
                  "<network NetworkType=\"DDP\" MaxChannels=\"3000\"/></Controller>\n"
                  "</Networks>\n");
        dir.Write("Back.png", "not really a png");
        dir.Write("xlights_rgbeffects.xml",
                  "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb>\n<models>\n" + models +
                  "</models>\n<modelGroups>\n" + groups +
                  "</modelGroups>\n"
                  "<settings><previewWidth value=\"1280\"/><previewHeight value=\"720\"/><LayoutMode3D value=\"0\"/></settings>\n"
                  "<layoutGroups><layoutGroup name=\"Yard\" backgroundImage=\"\" backgroundBrightness=\"100\" backgroundAlpha=\"100\" scaleImage=\"0\"/></layoutGroups>\n"
                  "</xrgb>\n");
    }
};

// The app's side: memory's records as TestHost serializes them, plus the
// settings and layout groups this host keeps, and the controllers.
struct WiringHost : TestHost {
    pugi::xml_document held; // <held><settings/><layoutGroups/></held>
    int sectionReloads = 0;
    int controllerReloads = 0;
    explicit WiringHost(HeadlessRenderContext& c) : TestHost(c) {}

    void Hold(pugi::xml_node root) {
        held.reset();
        pugi::xml_node h = held.append_child("held");
        for (const char* s : { "settings", "layoutGroups" }) {
            if (root.child(s)) h.append_copy(root.child(s));
        }
    }
    bool SerializeLayout(Collab::LayoutFiles& out) override {
        if (!TestHost::SerializeLayout(out)) return false;
        pugi::xml_document doc;
        if (!doc.load_string(out.rgbEffects.c_str())) return false;
        for (pugi::xml_node s : held.child("held").children()) doc.document_element().append_copy(s);
        std::ostringstream os;
        doc.save(os, "  ");
        out.rgbEffects = os.str();
        out.networks = ctx._outputManager.SaveToString();
        return true;
    }
    bool ApplyLayout(const Collab::LayoutFiles& current, const Collab::LayoutFiles& target, std::string& why) override {
        if (!TestHost::ApplyLayout(current, target, why)) return false;
        pugi::xml_document mine, result;
        mine.load_string(current.rgbEffects.c_str());
        result.load_string(target.rgbEffects.c_str());
        bool differ = false;
        for (const char* s : { "settings", "layoutGroups" }) {
            std::ostringstream a, b;
            mine.document_element().child(s).print(a);
            result.document_element().child(s).print(b);
            differ |= a.str() != b.str();
        }
        if (differ) {
            Hold(result.document_element());
            ++sectionReloads;
        }
        if (current.networks != target.networks) {
            ShowMergeApply::ReloadControllers(ctx, target.networks, true);
            ++controllerReloads;
        }
        return true;
    }
};

struct WiringFixture {
    WiringShow show;
    AutoRenderContext ctx;
    WiringHost host;
    SeqAutomationSessions table;

    explicit WiringFixture(const std::string& models = kModels, const std::string& groups = kGroups) : show(models, groups), host(ctx) {
        REQUIRE(ctx.LoadShowFolder(show.dir.path.string()));
        ctx.GetSequenceElements().SetViewsManager(&ctx._sequenceViewManager);
        ctx.GetSequenceElements().SetFrequency(40);
        pugi::xml_document doc;
        REQUIRE(doc.load_file((show.dir.path / "xlights_rgbeffects.xml").string().c_str()));
        host.Hold(doc.document_element());
    }
    SeqAutomationResult Run(const std::string& cmd, const json& args = json::object()) {
        auto r = RunSeqAutomation(host, cmd, args);
        REQUIRE(r.has_value());
        return *r;
    }
    SeqAutomationResult Wire(const json& changes) { return Run("setModelWiring", { { "changes", changes } }); }
    Model* M(const std::string& n) { return ctx.AllModels.GetModel(n); }
    long long First(const std::string& n) { return (long long)M(n)->GetFirstChannel() + 1; }
    long long Last(const std::string& n) { return (long long)M(n)->GetLastChannel() + 1; }
    Collab::LayoutFiles Files() {
        Collab::LayoutFiles f;
        host.SerializeLayout(f);
        return f;
    }
    bool Same(const Collab::LayoutFiles& a) { return Collab::LayoutDelta::Diff(a, Files()).is_null(); }
    // A refusal leaves memory, the layout and the undo stack as they were.
    void RequireRefused(const SeqAutomationResult& r, int code = 400) {
        INFO(r.body.dump());
        REQUIRE(r.code == code);
    }
    void MakeRemote() {
        host.sessions = &table;
        host.requireConsent = true;
        AutomationCaller page;
        page.kind = AutomationCaller::Kind::Remote;
        page.id = "host:192.0.2.5";
        host.SetCaller(page);
    }
    std::string Approve() {
        auto r = Run("requestEditSession", { { "client", "Claude" }, { "purpose", "Set up the layout" }, { "layout", true } });
        REQUIRE(r.code == 200);
        const std::string id = r.body["request"];
        REQUIRE(table.Approve(id, host.now));
        return Run("getEditSession", { { "request", id } }).body["session"];
    }
};

json ModelOf(const SeqAutomationResult& r, const std::string& name) {
    for (const auto& m : r.body["models"]) {
        if (m["model"] == name) return m;
    }
    return json();
}

} // namespace

TEST_CASE("getModelWiring reads each model's wiring and the controllers", "[automation][layout][wiring]") {
    WiringFixture f;
    auto r = f.Run("getModelWiring");
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    json line = ModelOf(r, "Line");
    CHECK(line["controller"] == "");
    CHECK(line["startChannel"] == "100");
    CHECK(line["firstChannel"] == 100);
    CHECK(line["lastChannel"] == 111);
    CHECK(line["channels"] == 12);
    CHECK(ModelOf(r, "All").is_null()); // groups have no wiring
    std::map<std::string, json> ctls;
    for (const auto& c : r.body["controllers"]) ctls[c["name"]] = c;
    REQUIRE(ctls.count("Ctl"));
    CHECK(ctls["Ctl"]["autoLayout"] == true);
    CHECK(ctls["Ctl"]["maxPixelPort"] == 4);
    CHECK(ctls["Ctl"]["smartRemotes"] == 3);
    CHECK(ctls["Fixed"]["autoLayout"] == false);
    CHECK(f.Run("getModelWiring", { { "models", json::array({ "Nope" }) } }).code == 404);
    CHECK(f.Run("getModelWiring", { { "models", json::array({ "All" }) } }).code == 400);
}

TEST_CASE("setModelWiring puts models on a controller port and their start follows the port and chain", "[automation][layout][wiring]") {
    WiringFixture f;
    const Collab::LayoutFiles before = f.Files();
    auto r = f.Wire(json::array({ { { "model", "Line" }, { "controller", "Ctl" }, { "protocol", "WS2811" }, { "port", 1 } },
                                  { { "model", "Grid" }, { "controller", "Ctl" }, { "protocol", "ws2811" }, { "port", 1 }, { "chainAfter", "Line" } } }));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.host.layoutUndo.size() == 1);
    CHECK(f.M("Line")->GetControllerName() == "Ctl");
    CHECK(f.M("Line")->GetControllerProtocol() == "ws2811"); // the controller's own spelling
    CHECK(f.M("Line")->GetModelStartChannel() == "!Ctl:1");
    CHECK(f.M("Grid")->GetModelStartChannel() == "!Ctl:13");
    CHECK(f.First("Line") == 1);
    CHECK(f.First("Grid") == 13);
    CHECK(ModelOf(r, "Grid")["firstChannel"] == 13);
    CHECK(ModelOf(r, "Grid")["lastChannel"] == 48);
    CHECK(ModelOf(r, "Grid")["chainAfter"] == "Line");
    // The settled start channels are in the layout (what the next save writes).
    CHECK(f.host.LayoutText().find("StartChannel=\"!Ctl:13\"") != std::string::npos);

    // Moving the first model off the port: the chained one starts the port.
    r = f.Wire(json::array({ { { "model", "Line" }, { "controller", "" }, { "startChannel", "5000" } },
                             { { "model", "Grid" }, { "chainAfter", nullptr } } }));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.M("Grid")->GetModelStartChannel() == "!Ctl:1");
    CHECK(f.First("Line") == 5000);

    // Undo goes back one step at a time.
    REQUIRE(f.host.UndoLayout());
    CHECK(f.M("Grid")->GetModelStartChannel() == "!Ctl:13");
    REQUIRE(f.host.UndoLayout());
    CHECK(f.M("Line")->GetControllerName() == "");
    CHECK(f.M("Line")->GetModelStartChannel() == "100");
    CHECK(f.First("Grid") == 1);
    CHECK(f.Same(before));
}

TEST_CASE("setModelWiring sets absolute, chained and controller-relative start channels", "[automation][layout][wiring]") {
    WiringFixture f;
    auto r = f.Wire(json::array({ { { "model", "Grid" }, { "startChannel", "300" } } }));
    REQUIRE(r.code == 200);
    CHECK(f.First("Grid") == 300);
    CHECK(ModelOf(r, "Grid")["firstChannel"] == 300);

    // Chained after Line: it follows Line when Line moves.
    r = f.Wire(json::array({ { { "model", "Grid" }, { "startChannel", ">Line:1" } } }));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.First("Grid") == f.Last("Line") + 1);
    CHECK(f.First("Grid") == 112);
    r = f.Wire(json::array({ { { "model", "Line" }, { "startChannel", "1000" } } }));
    REQUIRE(r.code == 200);
    CHECK(f.First("Grid") == 1012);
    CHECK(f.M("Grid")->GetModelStartChannel() == ">Line:1");

    // From a model's start, and relative to a controller.
    r = f.Wire(json::array({ { { "model", "Grid" }, { "startChannel", "@Line:4" } } }));
    REQUIRE(r.code == 200);
    CHECK(f.First("Grid") == 1003); // "@model:1" is the model's own start
    r = f.Wire(json::array({ { { "model", "Grid" }, { "startChannel", "!Fixed:10" } } }));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.First("Grid") == 6010);
    CHECK(ModelOf(r, "Grid")["valid"] == true);
    r = f.Wire(json::array({ { { "model", "Grid" }, { "startChannel", "#10:2" } } }));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.First("Grid") == 6002);
}

TEST_CASE("setModelWiring refuses bad controllers, protocols, ports and start channels", "[automation][layout][wiring]") {
    WiringFixture f;
    REQUIRE(f.Wire(json::array({ { { "model", "Line" }, { "controller", "Ctl" }, { "protocol", "ws2811" }, { "port", 2 } } })).code == 200);
    const Collab::LayoutFiles before = f.Files();
    const size_t steps = f.host.layoutUndo.size();
    auto refused = [&](const json& change, int code = 400) {
        auto r = f.Wire(json::array({ change }));
        INFO(change.dump());
        INFO(r.body.dump());
        CHECK(r.code == code);
        CHECK(f.host.layoutUndo.size() == steps);
        CHECK(f.Same(before));
    };
    refused({ { "model", "Grid" }, { "controller", "Nope" } });
    refused({ { "model", "Grid" }, { "controller", "Fixed" } }); // not auto layout
    refused({ { "model", "Grid" }, { "controller", "Ctl" }, { "protocol", "tm1814" }, { "port", 1 } }); // not on this controller
    refused({ { "model", "Grid" }, { "controller", "Ctl" }, { "protocol", "notaprotocol" } });
    refused({ { "model", "Grid" }, { "controller", "Ctl" }, { "protocol", "ws2811" }, { "port", 5 } });
    refused({ { "model", "Grid" }, { "controller", "Ctl" }, { "protocol", "dmx" }, { "port", 2 } }); // one serial port
    refused({ { "model", "Grid" }, { "controller", "Ctl" }, { "protocol", "ws2811" }, { "port", -1 } });
    refused({ { "model", "Line" }, { "smartRemote", 4 } });
    refused({ { "model", "Line" }, { "smartRemote", 1 }, { "smartRemoteType", "acme" } });
    refused({ { "model", "Line" }, { "dmxChannel", 3 } }); // not serial
    refused({ { "model", "Line" }, { "startChannel", "1" } }); // on a controller port
    refused({ { "model", "Grid" }, { "controller", "Ctl" }, { "protocol", "ws2811" }, { "port", 1 }, { "chainAfter", "Line" } }); // Line is on port 2
    refused({ { "model", "Grid" }, { "chainAfter", "Grid" } });
    refused({ { "model", "Line" }, { "portSettings", { { "brightness", 150 } } } });
    refused({ { "model", "Line" }, { "portSettings", { { "colorOrder", "XYZ" } } } });
    refused({ { "model", "Line" }, { "portSettings", { { "volume", 1 } } } });
    refused({ { "model", "Grid" }, { "colour", "red" } }); // not a wiring field
    refused({ { "model", "All" }, { "controller", "Ctl" } });
    refused({ { "model", "Nope" }, { "controller", "Ctl" } }, 404);
    for (const char* sc : { "abc", "0", "!Nope:1", ">Nope:1", ">Grid:1", ">Line:0", "@Line", "#99:1", "!Ctl" }) {
        refused({ { "model", "Grid" }, { "startChannel", sc } });
    }
    // A start that leads back to the model itself.
    REQUIRE(f.Wire(json::array({ { { "model", "Arch" }, { "startChannel", ">Grid:1" } } })).code == 200);
    auto r = f.Wire(json::array({ { { "model", "Grid" }, { "startChannel", ">Arch:1" } } }));
    INFO(r.body.dump());
    CHECK(r.code == 400);
    // All or nothing: the good change in a call with a bad one isn't made.
    r = f.Wire(json::array({ { { "model", "Grid" }, { "startChannel", "50" } }, { { "model", "Arch" }, { "port", 999 } } }));
    CHECK(r.code == 400);
    CHECK(f.M("Grid")->GetModelStartChannel() == "1");
}

TEST_CASE("setModelWiring sets smart remotes, DMX channels and port settings", "[automation][layout][wiring]") {
    WiringFixture f;
    auto r = f.Wire(json::array({ { { "model", "Line" }, { "controller", "Ctl" }, { "protocol", "ws2811" }, { "port", 3 }, { "smartRemote", 2 }, { "smartRemoteType", "fpp_v2" },
                                    { "portSettings", { { "brightness", 50 }, { "gamma", 2.2 }, { "colorOrder", "GRB" }, { "startNulls", 1 } } } },
                                  { { "model", "Arch" }, { "controller", "Ctl" }, { "protocol", "DMX" }, { "port", 1 }, { "dmxChannel", 7 } } }));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    Model* line = f.M("Line");
    CHECK(line->GetSmartRemote() == 2);
    CHECK(line->GetSmartRemoteType() == "fpp_v2");
    CHECK(line->GetControllerBrightness() == 50);
    CHECK(line->IsCtrlPropertySet(CtrlProps::BRIGHTNESS_ACTIVE));
    CHECK(line->GetControllerColorOrder() == "GRB");
    CHECK(line->GetControllerStartNulls() == 1);
    json lw = ModelOf(r, "Line");
    CHECK(lw["smartRemoteLetter"] == "B");
    CHECK(lw["portSettings"]["gamma"] == 2.2);
    CHECK(f.M("Arch")->GetControllerDMXChannel() == 7);
    CHECK(f.M("Arch")->GetControllerProtocol() == "dmx");

    // null removes; smartRemote 0 turns it off.
    r = f.Wire(json::array({ { { "model", "Line" }, { "smartRemote", 0 }, { "portSettings", { { "brightness", nullptr } } } } }));
    REQUIRE(r.code == 200);
    CHECK(f.M("Line")->GetSmartRemote() == 0);
    CHECK_FALSE(f.M("Line")->IsCtrlPropertySet(CtrlProps::BRIGHTNESS_ACTIVE));
    CHECK(f.M("Line")->GetControllerColorOrder() == "GRB");
}

TEST_CASE("setModelWiring warns about overlapping channels", "[automation][layout][wiring]") {
    WiringFixture f;
    auto r = f.Wire(json::array({ { { "model", "Grid" }, { "startChannel", "105" } } }));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body.contains("warnings"));
    CHECK(r.body["warnings"].dump().find("overlaps 'Line' (100-111)") != std::string::npos);
    CHECK(ModelOf(r, "Grid")["overlaps"][0]["model"] == "Line");
    r = f.Wire(json::array({ { { "model", "Grid" }, { "startChannel", "1" } } }));
    REQUIRE(r.code == 200);
    CHECK_FALSE(r.body.contains("warnings"));
}

TEST_CASE("setModelWiring resizes an auto-sized controller and undo puts it back", "[automation][layout][wiring]") {
    WiringFixture f;
    Controller* autoCtl = f.ctx._outputManager.GetController("Auto");
    REQUIRE(autoCtl != nullptr);
    const int32_t channels = autoCtl->GetChannels();
    const Collab::LayoutFiles before = f.Files();
    auto r = f.Wire(json::array({ { { "model", "Line" }, { "controller", "Auto" }, { "protocol", "ws2811" }, { "port", 1 } } }));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    autoCtl = f.ctx._outputManager.GetController("Auto");
    CHECK(autoCtl->GetChannels() == 12);
    CHECK(f.M("Line")->GetModelStartChannel() == "!Auto:1");
    CHECK(f.First("Line") == autoCtl->GetStartChannel());
    // The undo step carries the controllers file it changed.
    REQUIRE(f.host.layoutUndo.size() == 1);
    CHECK(f.host.layoutUndo.back().after.networks != before.networks);
    REQUIRE(f.host.UndoLayout());
    CHECK(f.ctx._outputManager.GetController("Auto")->GetChannels() == channels);
    CHECK(f.M("Line")->GetModelStartChannel() == "100");
}

TEST_CASE("setModelWiring puts a model on No Controller", "[automation][layout][wiring]") {
    WiringFixture f;
    auto r = f.Wire(json::array({ { { "model", "Arch" }, { "controller", "No Controller" } } }));
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.M("Arch")->GetControllerName() == "No Controller");
    // After every controller's channels.
    long long end = 0;
    for (Controller* c : f.ctx._outputManager.GetControllers()) end = std::max<long long>(end, c->GetEndChannel());
    CHECK(f.First("Arch") > end);
    CHECK(f.Wire(json::array({ { { "model", "Arch" }, { "port", 1 } } })).code == 400);
}

TEST_CASE("model sets are created, changed and deleted as layout steps", "[automation][layout][modelsets]") {
    WiringFixture f;
    auto& sets = f.ctx.AllModels.GetSetManager();
    auto r = f.Run("setModelSet", { { "name", "Porch" }, { "members", json::array({ "Grid", "Line" }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(sets.GetSetByName("Porch") != nullptr);
    CHECK(sets.GetSetByName("Porch")->GetMembers() == std::vector<std::string>{ "Grid", "Line" });
    CHECK(f.Run("getModelSets").body["sets"][0]["name"] == "Porch");

    r = f.Run("setModelSet", { { "name", "Porch" }, { "addMembers", json::array({ "Arch" }) }, { "rename", "Front" } });
    REQUIRE(r.code == 200);
    REQUIRE(sets.GetSetByName("Front") != nullptr);
    CHECK(sets.GetSetByName("Front")->GetMembers().size() == 3);
    CHECK(sets.GetSetByName("Porch") == nullptr);

    // A model joining another set leaves this one; a set left with one model goes.
    r = f.Run("setModelSet", { { "name", "Front" }, { "removeMembers", json::array({ "Arch" }) } });
    REQUIRE(r.code == 200);
    r = f.Run("setModelSet", { { "name", "Side" }, { "members", json::array({ "Arch", "Line" }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(sets.GetSetByName("Front") == nullptr);
    CHECK(r.body["dissolved"][0] == "Front");

    const size_t steps = f.host.layoutUndo.size();
    CHECK(f.Run("setModelSet", { { "name", "Side" }, { "removeMembers", json::array({ "Arch" }) } }).code == 400); // one left
    CHECK(f.Run("setModelSet", { { "name", "X" }, { "members", json::array({ "Grid", "All" }) } }).code == 400);  // a group
    CHECK(f.Run("setModelSet", { { "name", "X" }, { "members", json::array({ "Grid", "Nope" }) } }).code == 404);
    CHECK(f.Run("setModelSet", { { "name", "Nope" }, { "delete", true } }).code == 404);
    CHECK(f.host.layoutUndo.size() == steps);

    REQUIRE(f.Run("setModelSet", { { "name", "Side" }, { "delete", true } }).code == 200);
    CHECK(sets.GetAllSets().empty());
    REQUIRE(f.host.UndoLayout());
    REQUIRE(sets.GetSetByName("Side") != nullptr);
}

TEST_CASE("setLayoutSettings sets backgrounds, size and 2D/3D and undo restores them", "[automation][layout][settings]") {
    WiringFixture f;
    const Collab::LayoutFiles before = f.Files();
    auto r = f.Run("setLayoutSettings", { { "backgroundImage", "Back.png" }, { "backgroundBrightness", 60 }, { "backgroundAlpha", 40 }, { "scaleBackground", true },
                                          { "width", 1920 }, { "height", 1080 }, { "mode", "3D" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(r.body["width"] == 1920);
    CHECK(r.body["mode"] == "3D");
    CHECK(r.body["previews"][0]["backgroundImage"] == "Back.png");
    // The app's settings were brought up to date in memory.
    CHECK(f.host.sectionReloads == 1);
    pugi::xml_node held = f.host.held.child("held").child("settings");
    CHECK(std::string(held.child("backgroundImage").attribute("value").as_string()) == "Back.png");
    CHECK(std::string(held.child("backgroundAlpha").attribute("value").as_string()) == "40");
    CHECK(std::string(held.child("scaleImage").attribute("value").as_string()) == "1");
    CHECK(std::string(held.child("previewWidth").attribute("value").as_string()) == "1920");
    CHECK(std::string(held.child("LayoutMode3D").attribute("value").as_string()) == "1");

    r = f.Run("setLayoutSettings", { { "preview", "Yard" }, { "backgroundImage", "Back.png" }, { "backgroundBrightness", 30 } });
    REQUIRE(r.code == 200);
    auto g = f.Run("getLayoutSettings", { { "preview", "Yard" } });
    REQUIRE(g.code == 200);
    CHECK(g.body["previews"].size() == 1);
    CHECK(g.body["previews"][0]["backgroundBrightness"] == 30);
    CHECK(std::string(f.host.held.child("held").child("layoutGroups").child("layoutGroup").attribute("backgroundBrightness").as_string()) == "30");

    const size_t steps = f.host.layoutUndo.size();
    CHECK(f.Run("setLayoutSettings", { { "preview", "Yard" }, { "width", 100 } }).code == 400);
    CHECK(f.Run("setLayoutSettings", { { "preview", "Nope" }, { "backgroundBrightness", 3 } }).code == 404);
    CHECK(f.Run("setLayoutSettings", { { "backgroundBrightness", 101 } }).code == 400);
    CHECK(f.Run("setLayoutSettings", { { "mode", "4D" } }).code == 400);
    CHECK(f.Run("setLayoutSettings", { { "width", 0 } }).code == 400);
    CHECK(f.Run("setLayoutSettings", { { "backgroundImage", (f.show.dir.path / "Missing.png").string() } }).code == 400);
    CHECK(f.Run("setLayoutSettings", json::object()).code == 400);
    CHECK(f.host.layoutUndo.size() == steps);

    REQUIRE(f.host.UndoLayout());
    REQUIRE(f.host.UndoLayout());
    CHECK(f.Same(before));
    CHECK(std::string(f.host.held.child("held").child("settings").child("LayoutMode3D").attribute("value").as_string()) == "0");
    CHECK_FALSE(f.host.held.child("held").child("settings").child("backgroundImage"));
}

TEST_CASE("setLayoutSettings holds callers on other computers to files in the show", "[automation][layout][settings]") {
    WiringFixture f;
    f.MakeRemote();
    const std::string token = f.Approve();
    CHECK(f.Run("setLayoutSettings", { { "session", token }, { "backgroundImage", "/etc/hosts" } }).code == 403);
    CHECK(f.Run("setLayoutSettings", { { "session", token }, { "backgroundImage", "../Back.png" } }).code == 403);
    CHECK(f.Run("setLayoutSettings", { { "session", token }, { "preview", "Yard" }, { "backgroundImage", "Missing.png" } }).code == 403);
    CHECK(f.host.layoutUndo.empty());
    auto r = f.Run("setLayoutSettings", { { "session", token }, { "backgroundImage", "Back.png" } });
    INFO(r.body.dump());
    CHECK(r.code == 200);
    CHECK(f.Run("setModelWiring", { { "changes", json::array({ { { "model", "Grid" }, { "startChannel", "5" } } }) } }).code == 401);
}

TEST_CASE("setLayoutAttributes settles port start channels after a wiring or size change", "[automation][layout][wiring]") {
    WiringFixture f;
    REQUIRE(f.Wire(json::array({ { { "model", "Line" }, { "controller", "Ctl" }, { "protocol", "ws2811" }, { "port", 1 } },
                                 { { "model", "Grid" }, { "controller", "Ctl" }, { "protocol", "ws2811" }, { "port", 1 }, { "chainAfter", "Line" } } }))
                .code == 200);
    REQUIRE(f.M("Grid")->GetModelStartChannel() == "!Ctl:13");
    auto set = [&](const std::string& name, const std::string& key, const std::string& value) {
        return f.Run("setLayoutAttributes", { { "changes", json::array({ { { "name", name }, { "attributes", { { key, value } } } } }) } });
    };
    // A longer first model pushes the chained one along the port.
    auto r = set("Line", "NodesPerString", "10");
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    CHECK(f.M("Grid")->GetModelStartChannel() == "!Ctl:31");
    CHECK(f.First("Grid") == 31);
    CHECK(f.host.LayoutText().find("StartChannel=\"!Ctl:31\"") != std::string::npos);
    // Moving the first model to another controller: the chained one starts the port.
    r = set("Line", "Controller", "Auto");
    REQUIRE(r.code == 200);
    CHECK(f.M("Line")->GetModelStartChannel() == "!Auto:1");
    CHECK(f.M("Grid")->GetModelStartChannel() == "!Ctl:1");
    CHECK(f.M("Grid")->GetModelChain().empty());
    // Undo takes both steps back.
    REQUIRE(f.host.UndoLayout());
    CHECK(f.M("Grid")->GetModelStartChannel() == "!Ctl:31");
    REQUIRE(f.host.UndoLayout());
    CHECK(f.M("Grid")->GetModelStartChannel() == "!Ctl:13");
}

namespace {

// The per-model check getModelWiring made before it swept the channel ranges:
// every other model, through Model's channel helpers. The sweep must find
// exactly these, in this order.
bool OldSkipsOverlapCheck(Model* m) {
    return m->GetModelStartChannel().rfind('@', 0) == 0 && m->GetDisplayAs() == DisplayAsType::SingleLine && m->GetNumStrings() > 1;
}
json OldOverlapsOf(ModelManager& mm, Model* m) {
    json out = json::array();
    if (m->GetDisplayAs() == DisplayAsType::ModelGroup || OldSkipsOverlapCheck(m) || m->GetChanCount() == 0) return out;
    const long long s1 = (long long)m->GetFirstChannel() + 1;
    const long long e1 = (long long)m->GetLastChannel() + 1;
    for (const auto& [name, other] : mm) {
        if (other == nullptr || other == m || other->GetDisplayAs() == DisplayAsType::ModelGroup || other->GetChanCount() == 0) continue;
        if (other->GetShadowModelFor() == m->GetName() || m->GetShadowModelFor() == name || OldSkipsOverlapCheck(other)) continue;
        const long long s2 = (long long)other->GetFirstChannel() + 1;
        const long long e2 = (long long)other->GetLastChannel() + 1;
        if (s2 <= e1 && e2 >= s1) out.push_back({ { "model", name }, { "firstChannel", s2 }, { "lastChannel", e2 } });
    }
    return out;
}

// A layout full of overlaps: absolute, chained (">model:n"), from another
// model's start ("@model:n") and controller-relative ("!Fixed:n") starts,
// reversed lines, matrices, a submodel, plus what the rule leaves out: a
// shadow model on the model it shadows, a multi-string single line placed
// with "@", a group, and a model with no nodes.
std::string OverlapModels() {
    std::string xml;
    unsigned r = 12345;
    auto next = [&]() { r = r * 1103515245u + 12345u; return (r >> 8) & 0xFFFF; };
    for (int i = 0; i < 80; ++i) {
        char name[8];
        snprintf(name, sizeof(name), "M%02d", i);
        std::string start;
        switch (i == 0 ? 0 : next() % 6) {
        case 3: start = ">M" + std::string(i - 1 < 10 ? "0" : "") + std::to_string(i - 1) + ":1"; break;
        case 4: { int t = (int)(next() % i); start = "@M" + std::string(t < 10 ? "0" : "") + std::to_string(t) + ":" + std::to_string(1 + next() % 30); break; }
        case 5: start = "!Fixed:" + std::to_string(1 + next() % 400); break;
        default: start = std::to_string(1 + next() % 1500); break;
        }
        const bool matrix = next() % 5 == 0;
        xml += std::string("<model name=\"") + name + "\" DisplayAs=\"" + (matrix ? "Matrix" : "Single Line") + "\" StartChannel=\"" + start + "\" NumStrings=\"" +
               (matrix ? "3" : "1") + "\" NodesPerString=\"" + std::to_string(1 + next() % 40) + "\"" + (matrix ? " StrandsPerString=\"1\"" : "") +
               (next() % 3 == 0 ? " Dir=\"R\"" : "") + ">";
        if (i == 5) xml += "<subModel name=\"Half\" layout=\"horizontal\" type=\"ranges\" line0=\"1-2\"/>";
        xml += "</model>\n";
    }
    xml += "<model name=\"Span\" DisplayAs=\"Single Line\" StartChannel=\"1\" NumStrings=\"1\" NodesPerString=\"3000\"/>\n";
    xml += "<model name=\"Shadow\" DisplayAs=\"Single Line\" StartChannel=\"@M01:1\" NumStrings=\"1\" NodesPerString=\"60\" ShadowModelFor=\"M01\"/>\n";
    xml += "<model name=\"Twin\" DisplayAs=\"Single Line\" StartChannel=\"@M02:1\" NumStrings=\"1\" NodesPerString=\"60\" ShadowModelFor=\"M02\"/>\n";
    xml += "<model name=\"AtMulti\" DisplayAs=\"Single Line\" StartChannel=\"@M00:1\" NumStrings=\"2\" NodesPerString=\"50\"/>\n";
    xml += "<model name=\"Empty\" DisplayAs=\"Custom\" StartChannel=\"1\" CustomModel=\"\" CustomWidth=\"1\" CustomHeight=\"1\"/>\n";
    return xml;
}
const char* kOverlapGroups = "<modelGroup name=\"Many\" models=\"M00,M01,M02,M03\" layout=\"minimalGrid\" GridSize=\"400\" selected=\"0\"/>\n";

std::string Names(const json& list) {
    std::string out;
    for (const auto& o : list) out += o["model"].get<std::string>() + ",";
    return out;
}

} // namespace

TEST_CASE("getModelWiring finds the same overlaps as checking every pair of models", "[automation][layout][wiring]") {
    WiringFixture f(OverlapModels(), kOverlapGroups);
    ModelManager& mm = f.ctx.AllModels;
    // The left-out kinds are really there and really share channels.
    REQUIRE(f.M("Shadow")->GetShadowModelFor() == "M01");
    REQUIRE(f.First("Shadow") <= f.Last("M01"));
    REQUIRE(f.Last("Shadow") >= f.First("M01"));
    REQUIRE(f.M("AtMulti")->GetChanCount() > 0);
    REQUIRE(f.M("Empty")->GetChanCount() == 0);
    // A model whose first node has no channel works out to a range that ends
    // before it starts (GetLastChannel's rule); it overlaps only a model
    // covering both ends.
    Model* odd = f.M("M10");
    REQUIRE(odd->GetNodeCount() > 1);
    odd->GetNode(0)->ActChan = (uint32_t)-1;
    REQUIRE(f.First("M10") > f.Last("M10"));

    // Each listed model's overlaps against a copy of the old per-model check.
    auto check = [&](const json& w, Model* m, bool detail) {
        const json old = OldOverlapsOf(mm, m);
        INFO(w["model"].get<std::string>() << " old " << Names(old) << " new " << Names(w.value("overlaps", json::array())));
        if (old.empty()) {
            CHECK_FALSE(w.contains("overlaps"));
            CHECK_FALSE(w.contains("overlapCount"));
            CHECK_FALSE(w.contains("overlapsTruncated"));
            return old;
        }
        CHECK(w.value("overlapCount", (size_t)0) == old.size());
        REQUIRE(w.contains("overlaps"));
        if (detail) {
            CHECK(w["overlaps"] == old);
            CHECK(w.value("overlapsTruncated", true) == false);
        } else {
            json first = json::array();
            for (size_t i = 0; i < std::min<size_t>(5, old.size()); ++i) first.push_back(old[i]);
            CHECK(w["overlaps"] == first);
            CHECK(w.value("overlapsTruncated", false) == (old.size() > 5));
        }
        return old;
    };
    auto compare = [&](const json& body, bool detail) {
        size_t models = 0, truncated = 0, total = 0;
        for (const auto& w : body["models"]) {
            const json old = check(w, mm.GetModel(w["model"].get<std::string>()), detail);
            ++models;
            total += old.size();
            if (!detail && old.size() > 5) ++truncated;
        }
        CHECK(models == 85); // every model but the group
        CHECK(total > 200);  // not a vacuous comparison
        if (!detail) CHECK(truncated > 5);
    };
    compare(f.Run("getModelWiring", { { "overlapsDetail", true }, { "controllers", false } }).body, true);
    compare(f.Run("getModelWiring", { { "controllers", false } }).body, false);
    // Named models are each checked against the layout instead of swept.
    const auto listed = f.Run("getModelWiring", { { "controllers", false } });
    json every = json::array();
    for (const auto& w : listed.body["models"]) every.push_back(w["model"]);
    compare(f.Run("getModelWiring", { { "models", every }, { "overlapsDetail", true }, { "controllers", false } }).body, true);
    compare(f.Run("getModelWiring", { { "models", every }, { "controllers", false } }).body, false);

    // The shadow model and its model leave each other out, but still overlap others.
    auto all = f.Run("getModelWiring", { { "overlapsDetail", true } });
    CHECK(Names(ModelOf(all, "Shadow")["overlaps"]).find("M01,") == std::string::npos);
    CHECK(Names(ModelOf(all, "M01")["overlaps"]).find("Shadow,") == std::string::npos);
    CHECK(ModelOf(all, "AtMulti").count("overlaps") == 0);
    CHECK(Names(ModelOf(all, "M00")["overlaps"]).find("AtMulti,") == std::string::npos);
    CHECK(Names(ModelOf(all, "M10")["overlaps"]) == "Span,"); // only a range covering both ends

    // Asked by name, a submodel is checked against every model too.
    for (bool detail : { true, false }) {
        const std::vector<std::string> asked = { "M05/Half", "M10", "Empty" };
        auto r = f.Run("getModelWiring", { { "models", asked }, { "overlapsDetail", detail } });
        REQUIRE(r.code == 200);
        REQUIRE(r.body["models"].size() == asked.size());
        for (size_t i = 0; i < asked.size(); ++i) {
            const json& w = r.body["models"][i];
            Model* m = mm.GetModel(asked[i]);
            REQUIRE(m != nullptr);
            const json old = check(w, m, detail);
            if (i == 0) CHECK(old.size() > 5); // the submodel shares its model's channels, and the list is capped
        }
    }
}

TEST_CASE("getModelWiring onlyProblems lists only models that overlap or have a bad start channel", "[automation][layout][wiring]") {
    WiringFixture f(std::string(kModels) +
                        "<model name=\"Over\" DisplayAs=\"Single Line\" StartChannel=\"102\" NumStrings=\"1\" NodesPerString=\"2\"/>\n"
                        "<model name=\"Lost\" DisplayAs=\"Single Line\" StartChannel=\"&gt;Nobody:1\" NumStrings=\"1\" NodesPerString=\"2\"/>\n"
                        "<model name=\"Clear\" DisplayAs=\"Single Line\" StartChannel=\"5000\" NumStrings=\"1\" NodesPerString=\"2\"/>\n");
    REQUIRE_FALSE(f.M("Lost")->CouldComputeStartChannel);
    auto names = [](const SeqAutomationResult& r) {
        std::set<std::string> out;
        for (const auto& w : r.body["models"]) out.insert(w["model"]);
        return out;
    };
    auto r = f.Run("getModelWiring", { { "onlyProblems", true } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    // Lost is placed at channel 1, so it overlaps Grid as well.
    CHECK(names(r) == std::set<std::string>{ "Grid", "Line", "Over", "Lost" });
    CHECK(ModelOf(r, "Lost")["valid"] == false);
    CHECK(ModelOf(r, "Over")["overlapCount"] == 1);
    CHECK(r.body.contains("controllers"));
    r = f.Run("getModelWiring", { { "onlyProblems", true }, { "models", json::array({ "Clear", "Line", "Arch" }) } });
    CHECK(names(r) == std::set<std::string>{ "Line" });
    CHECK(f.Run("getModelWiring", { { "onlyProblems", "yes" } }).code == 400);
}

TEST_CASE("getModelWiring stays small when every model starts at channel 1", "[automation][layout][wiring]") {
    // What addModel leaves: every new model at channel 1, so every pair overlaps.
    constexpr int kCount = 500;
    std::string xml;
    for (int i = 0; i < kCount; ++i) {
        xml += "<model name=\"New" + std::to_string(i) + "\" DisplayAs=\"Single Line\" StartChannel=\"1\" NumStrings=\"1\" NodesPerString=\"50\"/>\n";
    }
    WiringFixture f(xml, "");
    auto r = f.Run("getModelWiring", { { "controllers", false } });
    REQUIRE(r.code == 200);
    REQUIRE(r.body["models"].size() == kCount);
    for (const auto& w : r.body["models"]) {
        REQUIRE(w.value("overlapCount", 0) == kCount - 1);
        REQUIRE(w.value("overlaps", json::array()).size() == 5);
        REQUIRE(w.value("overlapsTruncated", false) == true);
    }
    // Every pair listed was 500 x 499 entries (about 14 MB); now it grows
    // with the model count only.
    const size_t bytes = r.body.dump().size();
    INFO(bytes);
    CHECK(bytes < 400000);

    // Changing many of them warns once, with a few examples.
    json changes = json::array();
    for (int i = 0; i < 10; ++i) changes.push_back({ { "model", "New" + std::to_string(i) }, { "startChannel", "1" } });
    auto w = f.Wire(changes);
    INFO(w.body.dump());
    REQUIRE(w.code == 200);
    REQUIRE(w.body["warnings"].size() == 1);
    const std::string msg = w.body["warnings"][0];
    CHECK(msg.rfind("10 of the changed models overlap", 0) == 0);
    CHECK(msg.find("'New0' (1-150) overlaps 'New1' (1-150) and 498 other models") != std::string::npos);
    CHECK(msg.find("and 7 more") != std::string::npos);
    CHECK(msg.find("overlapsDetail") != std::string::npos);
    CHECK(msg.size() < 600);
    CHECK(w.body["models"][0]["overlaps"].size() == 5);
}
