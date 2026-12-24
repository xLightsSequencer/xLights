#pragma once

// A show with controllers and a host that keeps the layout sections and the
// controllers file only the apps hold, for the wiring and controller tests.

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

namespace seqauto_test {

inline const char* const kCaps = R"(<Vendor Name="TestVendor">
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

inline void Loggers() {
    for (const char* n : { "work", "curl", "render", "job" }) {
        if (!spdlog::get(n)) spdlog::register_logger(std::make_shared<spdlog::logger>(n, std::make_shared<spdlog::sinks::null_sink_mt>()));
    }
}

inline const char* const kModels = "<model name=\"Grid\" DisplayAs=\"Matrix\" StartChannel=\"1\" NumStrings=\"3\" NodesPerString=\"4\" StrandsPerString=\"1\"/>\n"
                      "<model name=\"Line\" DisplayAs=\"Single Line\" StartChannel=\"100\" NumStrings=\"1\" NodesPerString=\"4\"/>\n"
                      "<model name=\"Arch\" DisplayAs=\"Single Line\" StartChannel=\"200\" NumStrings=\"1\" NodesPerString=\"2\"/>\n";
inline const char* const kGroups = "<modelGroup name=\"All\" models=\"Grid,Line\" layout=\"minimalGrid\" GridSize=\"400\" selected=\"0\"/>\n";

struct WiringShow {
    TempDir dir;
    FixFileReset reset;
    VendorCapsFixture caps{ kCaps };
    explicit WiringShow(const std::string& models = kModels, const std::string& groups = kGroups) {
        Loggers();
        // Inactive, so a reload doesn't wait for pings to addresses nobody has.
        // Ctl: 1-6000. Fixed (no auto layout): 6001-6510 (universe 10). Auto (auto size): after.
        dir.Write("xlights_networks.xml",
                  "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Networks computer=\"one\">\n"
                  "<Controller Id=\"1\" Name=\"Ctl\" Type=\"Ethernet\" Protocol=\"DDP\" IP=\"10.0.0.5\" Vendor=\"TestVendor\" Model=\"Cape\" Variant=\"\" ActiveState=\"Inactive\" AutoLayout=\"1\" AutoSize=\"0\">"
                  "<network NetworkType=\"DDP\" MaxChannels=\"6000\"/></Controller>\n"
                  "<Controller Id=\"2\" Name=\"Fixed\" Type=\"Ethernet\" Protocol=\"E131\" IP=\"10.0.0.6\" ActiveState=\"Inactive\" AutoLayout=\"0\">"
                  "<network NetworkType=\"E131\" ComPort=\"10.0.0.6\" BaudRate=\"10\" MaxChannels=\"510\"/></Controller>\n"
                  "<Controller Id=\"3\" Name=\"Auto\" Type=\"Ethernet\" Protocol=\"DDP\" IP=\"10.0.0.7\" Vendor=\"TestVendor\" Model=\"Cape\" Variant=\"\" ActiveState=\"Inactive\" AutoLayout=\"1\" AutoSize=\"1\">"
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

inline json ModelOf(const SeqAutomationResult& r, const std::string& name) {
    for (const auto& m : r.body["models"]) {
        if (m["model"] == name) return m;
    }
    return json();
}

} // namespace seqauto_test
