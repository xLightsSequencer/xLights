// Force Local IP is set on an Ethernet controller (or globally on the OutputManager) but it is the
// outputs that bind to it, so every output a controller loads or makes has to be given it.
#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>

#include "../support/ProtocolAccess.h"
#include "../support/TempDir.h"
#include "outputs/SocketAbstraction.h"
#include "utils/ip_utils.h"

PT_STEAL(udp_handle, sockets::UDPSocket, sockets::SocketHandle sockets::UDPSocket::*, _socket)
PT_STEAL(out_global_force_ip, Output, std::string Output::*, _globalForceLocalIP)

using namespace protocols_test;

namespace {

const std::string kForced = "10.9.8.7";
const std::string kGlobal = "10.9.8.6";

std::string Networks(const std::string& forceLocalIP, const std::string& extra = "") {
    return "<Networks " + extra + "><Controller Id=\"5\" Name=\"Roof\" Type=\"Ethernet\" Protocol=\"E131\" IP=\"10.1.2.3\" ActiveState=\"Inactive\" FromBase=\"1\" ForceLocalIP=\"" + forceLocalIP + "\">" +
           R"(<network NetworkType="E131" ComPort="10.1.2.3" BaudRate="1" MaxChannels="510"/>)"
           R"(<network NetworkType="E131" ComPort="10.1.2.3" BaudRate="2" MaxChannels="510"/>)"
           "</Controller></Networks>";
}

ControllerEthernet* Roof(OutputManager& om) {
    auto* c = dynamic_cast<ControllerEthernet*>(om.GetController("Roof"));
    REQUIRE(c != nullptr);
    return c;
}

void CheckOutputs(const ControllerEthernet& c, size_t count, const std::string& forceLocalIP) {
    REQUIRE((size_t)c.GetOutputCount() == count);
    for (const auto& o : c.GetOutputs()) {
        CHECK(o->GetForceLocalIP() == forceLocalIP);
    }
}

void CheckGlobal(const ControllerEthernet& c, const std::string& globalForceLocalIP) {
    for (const auto& o : c.GetOutputs()) {
        CHECK(PT(*o, out_global_force_ip) == globalForceLocalIP);
    }
}

std::string BoundAddress(sockets::UDPSocket* s) {
    REQUIRE(s != nullptr);
    sockaddr_in a{};
    socklen_t len = sizeof(a);
    REQUIRE(getsockname(PT(*s, udp_handle), reinterpret_cast<sockaddr*>(&a), &len) == 0);
    char buf[INET_ADDRSTRLEN] = { 0 };
    REQUIRE(inet_ntop(AF_INET, &a.sin_addr, buf, sizeof(buf)) != nullptr);
    return buf;
}

} // namespace

TEST_CASE("Loading a show gives the outputs the controller's Force Local IP", "[outputs][forcelocalip]") {
    TempDir dir;
    OutputManager om;
    REQUIRE(om.LoadFromText(dir.path.string(), Networks(kForced)));
    CHECK(Roof(om)->GetControllerForceLocalIP() == kForced);
    CheckOutputs(*Roof(om), 2, kForced);

    std::unique_ptr<Controller> copy(Roof(om)->Copy(&om));
    CheckOutputs(*dynamic_cast<ControllerEthernet*>(copy.get()), 2, kForced);
}

TEST_CASE("Changing protocol keeps Force Local IP on the new outputs", "[outputs][forcelocalip]") {
    OutputManager om;
    om.SetGlobalForceLocalIP(kGlobal);
    ControllerEthernet c(&om);
    c.SetIP("10.1.2.3");
    c.SetForceLocalIP(kForced);

    for (const char* protocol : { OUTPUT_ARTNET, OUTPUT_DDP, OUTPUT_E131, OUTPUT_ZCPP, OUTPUT_KINET, OUTPUT_TWINKLY, OUTPUT_OPC, OUTPUT_xxxETHERNET }) {
        INFO(protocol);
        c.SetProtocol(protocol);
        REQUIRE(c.GetOutputCount() > 0);
        CheckOutputs(c, c.GetOutputCount(), kForced);
        CheckGlobal(c, kGlobal);
    }
}

TEST_CASE("An added universe gets the controller's and the global Force Local IP", "[outputs][forcelocalip]") {
    OutputManager om;
    om.SetGlobalForceLocalIP(kGlobal);
    ControllerEthernet c(&om);
    c.SetIP("10.1.2.3");
    c.SetForceLocalIP(kForced);
    c.SetGlobalForceLocalIP(kGlobal);
    SECTION("from the Universes setting") {
        c.AddOutput();
        CheckOutputs(c, 2, kForced);
    }
    SECTION("from the desktop property adapter") {
        c.AppendOutput(new E131Output());
        CheckOutputs(c, 2, kForced);
    }
    SECTION("from a bigger channel count") {
        REQUIRE(c.SetChannelSize(c.GetFirstOutput()->GetChannels() * 3, {}));
        CheckOutputs(c, 3, kForced);
    }
    CheckGlobal(c, kGlobal);
}

TEST_CASE("A base show update passes a changed Force Local IP to the outputs", "[outputs][forcelocalip]") {
    TempDir base;
    base.Write("xlights_networks.xml", Networks(kForced));
    TempDir local;
    // only the Force Local IP differs, so the update keeps the outputs it has
    local.Write("xlights_networks.xml", Networks("10.9.8.1", "BaseShowDir=\"" + base.path.string() + "\""));
    OutputManager om;
    REQUIRE(om.Load(local.path.string()));
    bool acceptAll = false, rejectAll = false, changed = false;
    REQUIRE(om.MergeFromBase(false, acceptAll, rejectAll, nullptr, &changed));
    CHECK(changed);
    CHECK(Roof(om)->GetControllerForceLocalIP() == kForced);
    CheckOutputs(*Roof(om), 2, kForced);

    REQUIRE(om.MergeFromBase(false, acceptAll, rejectAll, nullptr, &changed));
    CHECK_FALSE(changed);
}

TEST_CASE("Outputs taken from a base show get this show's global Force Local IP", "[outputs][forcelocalip]") {
    TempDir base;
    base.Write("xlights_networks.xml", Networks("", "GlobalForceLocalIP=\"10.9.8.1\""));
    const std::string attrs = "GlobalForceLocalIP=\"" + kGlobal + "\" BaseShowDir=\"" + base.path.string() + "\"";
    TempDir local;
    SECTION("replacing the outputs of a controller it has") {
        std::string xml = Networks("", attrs);
        const std::string second = R"(<network NetworkType="E131" ComPort="10.1.2.3" BaudRate="2" MaxChannels="510"/>)";
        xml.erase(xml.find(second), second.size());
        local.Write("xlights_networks.xml", xml);
    }
    SECTION("with a controller it doesn't have") {
        local.Write("xlights_networks.xml", "<Networks " + attrs + "/>");
    }
    OutputManager om;
    REQUIRE(om.Load(local.path.string()));
    bool acceptAll = false, rejectAll = false, changed = false;
    REQUIRE(om.MergeFromBase(false, acceptAll, rejectAll, nullptr, &changed));
    CHECK(changed);
    REQUIRE(om.GetGlobalForceLocalIP() == kGlobal);
    REQUIRE(Roof(om)->GetOutputCount() == 2);
    CheckGlobal(*Roof(om), kGlobal);
}

TEST_CASE("DDP binds to the Force Local IP in use", "[outputs][forcelocalip]") {
    const auto ips = ip_utils::GetLocalIPs();
    if (ips.empty()) SKIP("this computer has no IPv4 address");
    const std::string ip = ips.front();

    DDPOutput o;
    o.SetIP("127.0.0.1", false, false);
    o.SetResolvedIP("127.0.0.1");
    int32_t start = 1;
    o.SetTransientData(start, 0);

    SECTION("none") {
        REQUIRE(o.Open());
        CHECK(BoundAddress(PT(o, ddp_dg)) == "0.0.0.0");
    }
    SECTION("the controller's") {
        o.SetForceLocalIP(ip);
        REQUIRE(o.Open());
        CHECK(BoundAddress(PT(o, ddp_dg)) == ip);
    }
    SECTION("the global one") {
        o.SetGlobalForceLocalIP(ip);
        REQUIRE(o.Open());
        CHECK(BoundAddress(PT(o, ddp_dg)) == ip);
    }
    SECTION("one this computer doesn't have is ignored") {
        o.SetForceLocalIP("192.0.2.1");
        REQUIRE(o.Open());
        CHECK(BoundAddress(PT(o, ddp_dg)) == "0.0.0.0");
    }
    o.Close();
}
