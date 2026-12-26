#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <memory>
#include <string>
#include <vector>

#include <pugixml.hpp>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "discovery/Discovery.h"
#include "outputs/ControllerEthernet.h"
#include "outputs/OutputManager.h"
#include "utils/ip_utils.h"

#include "../support/FakeHttpServer.h"

namespace {

ControllerEthernet* Configure(OutputManager& om, const std::string& name, const std::string& ip, const std::string& uuid = "") {
    std::string xml = "<Controller Name=\"" + name + "\" Type=\"Ethernet\" Protocol=\"DDP\" IP=\"" + ip + "\" ActiveState=\"Inactive\"";
    if (!uuid.empty()) {
        xml += " UUID=\"" + uuid + "\"";
    }
    xml += "><network NetworkType=\"DDP\" ComPort=\"" + ip + "\" BaudRate=\"1\" MaxChannels=\"512\"/></Controller>";
    pugi::xml_document doc;
    REQUIRE(doc.load_string(xml.c_str()));
    auto* c = dynamic_cast<ControllerEthernet*>(Controller::Create(&om, doc.first_child(), ""));
    REQUIRE(c != nullptr);
    om.AddController(c);
    return c;
}

DiscoveredData* Discover(Discovery& d, OutputManager& om, const std::string& name, const std::string& ip, const std::string& uuid) {
    auto* c = new ControllerEthernet(&om, true);
    c->SetName(name);
    c->SetIP(ip);
    auto* dd = new DiscoveredData();
    dd->ip = ip;
    dd->uuid = uuid;
    dd->controller = c;
    d.GetResults().push_back(dd);
    return dd;
}

std::vector<std::string> ResultIPs(Discovery& d) {
    std::vector<std::string> ips;
    for (auto r : d.GetResults()) {
        ips.push_back(r->ip);
    }
    return ips;
}

using IPs = std::vector<std::string>;
bool Reachable(const DiscoveredData&) { return true; }

} // namespace

TEST_CASE("Ethernet controller keeps the device uuid", "[outputs][discovery]") {
    OutputManager om;
    auto* c = Configure(om, "Tree", "10.0.0.5", "M1-0000abcd1234");
    CHECK(c->GetUUID() == "M1-0000abcd1234");

    pugi::xml_document doc;
    pugi::xml_node saved = c->Save(doc.append_child("root"));
    CHECK(std::string(saved.attribute("UUID").as_string()) == "M1-0000abcd1234");

    std::unique_ptr<Controller> copy(c->Copy(&om));
    CHECK(dynamic_cast<ControllerEthernet*>(copy.get())->GetUUID() == "M1-0000abcd1234");

    auto* other = Configure(om, "Star", "10.0.0.6");
    CHECK(other->GetUUID().empty());
    pugi::xml_document doc2;
    CHECK(other->Save(doc2.append_child("root")).attribute("UUID").empty());
}

TEST_CASE("Discovery ignores uuids that do not identify a device", "[discovery]") {
    CHECK(Discovery::UsableUUID("").empty());
    CHECK(Discovery::UsableUUID("Unknown").empty());
    CHECK(Discovery::UsableUUID(" unknown ").empty());
    CHECK(Discovery::UsableUUID(" M1-0000abcd1234 ") == "M1-0000abcd1234");
    CHECK(Discovery::UsableUUID("a4:cf:12:fd:ae:b8") == "a4:cf:12:fd:ae:b8");
}

TEST_CASE("Discovery moves a configured controller whose device changed IP", "[discovery]") {
    OutputManager om;
    auto* known = Configure(om, "Tree", "10.0.0.5", "M1-0000abcd1234");
    Discovery d(&om);
    auto* found = Discover(d, om, "Tree", "10.0.0.9", "M1-0000abcd1234");

    bool changed = false;
    CHECK(d.MatchConfiguredController(found, &changed) == known);
    CHECK(changed);
    CHECK(known->GetIP() == "10.0.0.9");
}

TEST_CASE("Discovery finds a moved device even after it was renamed", "[discovery]") {
    OutputManager om;
    auto* known = Configure(om, "Tree", "10.0.0.5", "a4cf12fdaeb8");
    Discovery d(&om);
    auto* found = Discover(d, om, "WLED-Garage", "10.0.0.9", "a4cf12fdaeb8");

    CHECK(d.MatchConfiguredController(found) == known);
    CHECK(known->GetIP() == "10.0.0.9");
    CHECK(known->GetName() == "Tree");
}

TEST_CASE("Discovery records the uuid of a configured controller at the same IP", "[discovery]") {
    OutputManager om;
    auto* known = Configure(om, "Tree", "10.0.0.5");
    Discovery d(&om);
    auto* found = Discover(d, om, "Tree", "10.0.0.5", "M1-0000abcd1234");

    bool changed = false;
    CHECK(d.MatchConfiguredController(found, &changed) == nullptr);
    CHECK(changed);
    CHECK(known->GetUUID() == "M1-0000abcd1234");
    CHECK(found->controller->GetUUID() == "M1-0000abcd1234");
}

TEST_CASE("Discovery keeps the uuid already recorded at the same IP", "[discovery]") {
    OutputManager om;
    auto* known = Configure(om, "Tree", "10.0.0.5", "M1-old");
    Discovery d(&om);
    auto* found = Discover(d, om, "Tree", "10.0.0.5", "M1-new");

    bool changed = false;
    CHECK(d.MatchConfiguredController(found, &changed) == nullptr);
    CHECK_FALSE(changed);
    CHECK(known->GetUUID() == "M1-old");
}

TEST_CASE("Discovery gives a new device its uuid", "[discovery]") {
    OutputManager om;
    Configure(om, "Tree", "10.0.0.5", "M1-0000abcd1234");
    Discovery d(&om);
    auto* found = Discover(d, om, "Star", "10.0.0.7", "M1-0000ffff9999");

    bool changed = false;
    CHECK(d.MatchConfiguredController(found, &changed) == nullptr);
    CHECK_FALSE(changed);
    CHECK(found->controller->GetUUID() == "M1-0000ffff9999");
}

TEST_CASE("Discovery does not move a device that answers on several IPs", "[discovery]") {
    OutputManager om;
    auto* known = Configure(om, "Tree", "10.0.0.5", "M1-0000abcd1234");
    Discovery d(&om);
    auto* wired = Discover(d, om, "Tree", "10.0.0.9", "M1-0000abcd1234");
    Discover(d, om, "Tree", "10.0.1.9", "M1-0000abcd1234");

    bool changed = false;
    CHECK(d.MatchConfiguredController(wired, &changed) == nullptr);
    CHECK_FALSE(changed);
    CHECK(known->GetIP() == "10.0.0.5");
}

TEST_CASE("Discovery leaves a controller set by hostname where it is", "[discovery]") {
    OutputManager om;
    auto* known = Configure(om, "Tree", "tree.local", "M1-0000abcd1234");
    Discovery d(&om);
    auto* found = Discover(d, om, "Tree", "10.0.0.9", "M1-0000abcd1234");

    bool changed = false;
    CHECK(d.MatchConfiguredController(found, &changed) == known);
    CHECK_FALSE(changed);
    CHECK(known->GetIP() == "tree.local");
}

TEST_CASE("Discovery matches nothing without a usable uuid", "[discovery]") {
    OutputManager om;
    auto* known = Configure(om, "Tree", "10.0.0.5", "Unknown");
    Discovery d(&om);
    auto* noId = Discover(d, om, "Tree", "10.0.0.9", "");
    auto* unknown = Discover(d, om, "Star", "10.0.0.10", "Unknown");

    CHECK(d.MatchConfiguredController(noId) == nullptr);
    CHECK(d.MatchConfiguredController(unknown) == nullptr);
    CHECK(known->GetIP() == "10.0.0.5");
    CHECK(noId->controller->GetUUID().empty());
    CHECK(unknown->controller->GetUUID().empty());
}

TEST_CASE("Discovery ranks local addresses ahead of VPN ones", "[discovery]") {
    const std::list<std::string> local = { "127.0.0.1", "192.0.2.10", "100.100.1.1" };
    CHECK(Discovery::AddressRank("192.0.2.77", local) == 0);
    CHECK(Discovery::AddressRank("172.16.0.1", {}) == 1);
    CHECK(Discovery::AddressRank("172.32.0.1", {}) == 2);
    CHECK(Discovery::AddressRank("100.63.0.1", {}) == 2);
    CHECK(Discovery::AddressRank("fd00::1", {}) == 2);
    CHECK(Discovery::AddressRank("100.100.1.2", local) == 3);
    CHECK(Discovery::AddressRank("169.254.3.4", {}) == 3);
    CHECK(Discovery::AddressRank("127.0.0.1", local) == 4);
}

TEST_CASE("Discovery offers a new device at its LAN address whichever was found first", "[discovery]") {
    OutputManager om;
    Discovery d(&om);
    Discover(d, om, "Tree-vpn", "100.100.1.2", "M1-0000abcd1234");
    Discover(d, om, "Tree", "10.0.0.9", "M1-0000abcd1234");
    Discover(d, om, "Star", "10.0.0.10", "M1-0000ffff9999");

    d.MergeDeviceAddresses(Reachable);
    CHECK(ResultIPs(d) == IPs{ "10.0.0.9", "10.0.0.10" });
}

TEST_CASE("Discovery falls back to the address that is reachable", "[discovery]") {
    OutputManager om;
    Discovery d(&om);
    Discover(d, om, "Tree", "10.0.0.9", "M1-0000abcd1234");
    Discover(d, om, "Tree", "100.100.1.2", "M1-0000abcd1234");

    SECTION("only the VPN address") {
        d.MergeDeviceAddresses([](const DiscoveredData& r) { return r.ip == "100.100.1.2"; });
        CHECK(ResultIPs(d) == IPs{ "100.100.1.2" });
    }
    SECTION("neither") {
        d.MergeDeviceAddresses([](const DiscoveredData&) { return false; });
        CHECK(d.GetResults().empty());
    }
}

TEST_CASE("Discovery drops the other address of a configured controller", "[discovery]") {
    OutputManager om;
    const std::string uuid = GENERATE("", "M1-0000abcd1234");
    const std::string ip = GENERATE("10.0.0.9", "100.100.1.2");
    Configure(om, "My Tree", ip, uuid);
    Discovery d(&om);
    Discover(d, om, "Tree", "100.100.1.2", "M1-0000abcd1234");
    Discover(d, om, "Tree", "10.0.0.9", "M1-0000abcd1234");

    int checks = 0;
    d.MergeDeviceAddresses([&](const DiscoveredData&) { ++checks; return false; });
    CHECK(ResultIPs(d) == IPs{ ip });
    CHECK(checks == 0);
}

TEST_CASE("Discovery moves a configured multi-address device once, to its LAN address", "[discovery]") {
    OutputManager om;
    auto* known = Configure(om, "My Tree", "10.0.0.5", "M1-0000abcd1234");
    Discovery d(&om);
    Discover(d, om, "Tree", "100.100.1.2", "M1-0000abcd1234");
    Discover(d, om, "Tree", "10.0.0.9", "M1-0000abcd1234");

    d.MergeDeviceAddresses(Reachable);
    REQUIRE(d.GetResults().size() == 1);
    CHECK(d.MatchConfiguredController(d.GetResults().front()) == known);
    CHECK(known->GetIP() == "10.0.0.9");
}

TEST_CASE("Discovery avoids an address configured for a different device", "[discovery]") {
    OutputManager om;
    Configure(om, "Star", "10.0.0.9", "M1-0000ffff9999");
    Discovery d(&om);
    Discover(d, om, "Tree", "10.0.0.9", "M1-0000abcd1234");
    Discover(d, om, "Tree", "10.0.1.9", "M1-0000abcd1234");

    d.MergeDeviceAddresses(Reachable);
    CHECK(ResultIPs(d) == IPs{ "10.0.1.9" });
}

TEST_CASE("Discovery keeps separate devices that report no usable id", "[discovery]") {
    OutputManager om;
    Discovery d(&om);
    Discover(d, om, "Tree", "10.0.0.9", "Unknown");
    Discover(d, om, "Star", "10.0.0.10", "Unknown");
    Discover(d, om, "Arch", "10.0.0.11", "");
    Discover(d, om, "Mega", "10.0.0.12", "");

    d.MergeDeviceAddresses([](const DiscoveredData&) { return false; });
    CHECK(d.GetResults().size() == 4);
}

TEST_CASE("Discovery prefers a direct address over a proxied one", "[discovery]") {
    OutputManager om;
    Discovery d(&om);
    // TEST-NET-3 and -2: neither is on a local network
    Discover(d, om, "Tree", "203.0.113.9", "M1-0000abcd1234")->SetProxy("198.51.100.1");
    Discover(d, om, "Tree", "198.51.100.9", "M1-0000abcd1234");

    d.MergeDeviceAddresses(Reachable);
    CHECK(ResultIPs(d) == IPs{ "198.51.100.9" });
}

#ifndef _WIN32
TEST_CASE("Discovery checks a proxied device through its proxy", "[discovery]") {
    // The app registers this at startup; a bare test process has no such logger.
    if (!spdlog::get("curl")) {
        spdlog::register_logger(std::make_shared<spdlog::logger>("curl", std::make_shared<spdlog::sinks::null_sink_mt>()));
    }
    FakeHttpServer proxy([](const FakeRequest&) { return FakeResponse{ 200, "ok" }; });
    REQUIRE(proxy.ok());
    const std::string address = proxy.Address();
    ip_utils::SetWebPort("127.0.0.1", (int)std::strtol(address.substr(address.rfind(':') + 1).c_str(), nullptr, 10));

    OutputManager om;
    Discovery d(&om);
    Discover(d, om, "Tree", "203.0.113.9", "M1-0000abcd1234")->SetProxy("127.0.0.1");
    Discover(d, om, "Tree", "203.0.113.10", "M1-0000abcd1234")->SetProxy("127.0.0.1");
    d.MergeDeviceAddresses();
    ip_utils::SetWebPort("127.0.0.1", 80);

    CHECK(ResultIPs(d) == IPs{ "203.0.113.9" });
    CHECK(proxy.Count("/proxy/203.0.113.9/") == 1);
}
#endif
