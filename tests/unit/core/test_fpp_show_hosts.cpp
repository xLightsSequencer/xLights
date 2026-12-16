// Which FPPs FPP Connect counts as part of the show (Only Show Configured FPPs), and the
// delegate that asks for a password only for those.
#include <catch2/catch_test_macros.hpp>

#include <list>
#include <set>
#include <string>

#include <pugixml.hpp>

#include "controllers/FPP.h"
#include "discovery/Discovery.h"
#include "outputs/ControllerEthernet.h"
#include "outputs/OutputManager.h"

namespace {

// The IP is a literal or an unresolvable name, so nothing here waits on DNS.
ControllerEthernet* Configure(OutputManager& om, const std::string& name, const std::string& ip) {
    std::string xml = "<Controller Name=\"" + name + "\" Type=\"Ethernet\" Protocol=\"DDP\" IP=\"" + ip + "\" ActiveState=\"Inactive\">"
                      "<network NetworkType=\"DDP\" ComPort=\"" + ip + "\" BaudRate=\"1\" MaxChannels=\"512\"/></Controller>";
    pugi::xml_document doc;
    REQUIRE(doc.load_string(xml.c_str()));
    auto* c = dynamic_cast<ControllerEthernet*>(Controller::Create(&om, doc.first_child(), ""));
    REQUIRE(c != nullptr);
    om.AddController(c);
    return c;
}

class CountingDelegate : public DiscoveryDelegate {
public:
    bool PromptForPassword(const std::string& host, std::string& username, std::string& password, bool& savePassword) override {
        prompted.push_back(host);
        password = "pw";
        return true;
    }
    bool GetStoredPassword(const std::string& service, std::string& user, std::string& pwd) override {
        stored.push_back(service);
        return false;
    }
    std::list<std::string> prompted;
    std::list<std::string> stored;
};

} // namespace

TEST_CASE("FPP show hosts are the controllers, their proxies and the forced addresses", "[fpp][discovery]") {
    OutputManager om;
    Configure(om, "Tree", "10.0.0.5");
    auto* proxied = Configure(om, "Arch", "10.0.1.20");
    proxied->SetFPPProxy("10.0.0.9");
    Configure(om, "Player", "Player.invalid");

    auto hosts = FPP::GetShowHosts(&om, { "10.0.2.7", "Garage.Lan" });

    CHECK(hosts.count("10.0.0.5") == 1);
    CHECK(hosts.count("10.0.1.20") == 1);
    CHECK(hosts.count("10.0.0.9") == 1);
    CHECK(hosts.count("player.invalid") == 1);
    CHECK(hosts.count("10.0.2.7") == 1);
    CHECK(hosts.count("garage.lan") == 1);
    CHECK(hosts.count("") == 0);

    SECTION("an FPP matches by IP or host name, ignoring case") {
        CHECK(FPP::IsShowHost(hosts, "10.0.0.5"));
        CHECK(FPP::IsShowHost(hosts, "10.0.0.9", "proxy"));
        CHECK(FPP::IsShowHost(hosts, "10.0.3.3", "PLAYER.invalid"));
        CHECK_FALSE(FPP::IsShowHost(hosts, "10.0.3.4", "neighbor"));
        CHECK_FALSE(FPP::IsShowHost(hosts, "", ""));
    }

    SECTION("a bare host name matches a show host given with a domain") {
        CHECK(FPP::IsShowHost(hosts, "10.0.3.3", "player"));
        CHECK(FPP::IsShowHost(hosts, "10.0.3.5", "garage"));
        CHECK_FALSE(FPP::IsShowHost(hosts, "10.0.3.3", "play"));
        CHECK_FALSE(FPP::IsShowHost(hosts, "10.0.3.3", "playerx"));
    }

    SECTION("an IP is never matched as a host name prefix") {
        // "10" is not the first label of "10.0.0.5"
        CHECK_FALSE(FPP::IsShowHost(hosts, "10.9.9.9", "10"));
    }
}

TEST_CASE("FPP show hosts include the global FPP proxy", "[fpp][discovery]") {
    OutputManager om;
    om.SetGlobalFPPProxy("10.0.0.2");
    Configure(om, "Tree", "10.0.0.5");

    auto hosts = FPP::GetShowHosts(&om, {});
    CHECK(FPP::IsShowHost(hosts, "10.0.0.2"));
    CHECK_FALSE(FPP::IsShowHost(hosts, "10.0.0.3"));
}

TEST_CASE("PromptFilterDiscoveryDelegate prompts only for allowed hosts", "[discovery]") {
    CountingDelegate inner;
    PromptFilterDiscoveryDelegate filter(&inner, [](const std::string& host) { return host == "10.0.0.5"; });

    std::string user = "admin";
    std::string pwd;
    bool save = false;
    CHECK(filter.PromptForPassword("10.0.0.5", user, pwd, save));
    CHECK(pwd == "pw");

    pwd.clear();
    CHECK_FALSE(filter.PromptForPassword("10.0.0.6", user, pwd, save));
    CHECK(pwd.empty());
    CHECK(inner.prompted == std::list<std::string>{ "10.0.0.5" });

    // stored passwords are still looked up for every host
    filter.GetStoredPassword("10.0.0.6", user, pwd);
    CHECK(inner.stored == std::list<std::string>{ "10.0.0.6" });

    CHECK(filter.TakeRefusedHosts() == std::set<std::string>{ "10.0.0.6" });
    CHECK(filter.TakeRefusedHosts().empty());
}
