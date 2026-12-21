/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// An FPP whose web UI is not on port 80 (a desktop install) announces the port in its
// MultiSync ping (v5) and in /api/fppd/multiSyncSystems.  Discovery, FPP Connect and
// the controller links must all use it.
#ifndef _WIN32

#include "test_fpp3_common.h"

#include <cstring>

#include "utils/ip_utils.h"

using namespace fpp3;

namespace {

int PortOf(const FppServer& srv) {
    std::string const a = srv.Address();
    return (int)std::strtol(a.substr(a.rfind(':') + 1).c_str(), nullptr, 10);
}

// Forgets the ports a test recorded: the table is process wide.
struct WebPortsReset {
    std::vector<std::string> hosts;
    explicit WebPortsReset(std::vector<std::string> h) : hosts(std::move(h)) {
        for (auto& x : hosts) {
            ip_utils::SetWebPort(x, 80);
        }
    }
    ~WebPortsReset() {
        for (auto& x : hosts) {
            ip_utils::SetWebPort(x, 80);
        }
    }
};

using PingCallback = std::function<void(uint8_t*, int, const std::string&)>;

// The ping handler FPP registers, with the UDP sockets closed so nothing from the
// network reaches the test.
PingCallback StartSingle(Discovery& d, const std::string& address) {
    FPP::PrepareSingleDiscovery(d, address);
    REQUIRE(d.datagrams.size() == 1);
    PingCallback cb = d.datagrams.front()->callbacks.front();
    for (auto* dg : d.datagrams) {
        delete dg;
    }
    d.datagrams.clear();
    return cb;
}

// A ping as FPP sends it: v4 carries the UUID, v5 adds the web UI port after it.
struct Ping {
    uint8_t b[512] = {};
    int len = 0;
    Ping(const uint8_t ip[4], int typeId, const std::string& host, int webPort) {
        memcpy(b, "FPPD", 4);
        b[4] = 0x04;
        int extra = 294 + 65;
        b[7] = 4;
        if (webPort >= 0) {
            extra += 2;
            b[7] = 5;
            b[7 + 294 + 65] = (webPort >> 8) & 0xFF;
            b[7 + 294 + 65 + 1] = webPort & 0xFF;
        }
        b[5] = extra & 0xFF;
        b[6] = extra >> 8;
        len = 7 + extra;
        b[9] = (uint8_t)typeId;
        b[11] = 10;
        b[14] = 2;
        memcpy(&b[15], ip, 4);
        strcpy((char*)&b[19], host.c_str());
        strcpy((char*)&b[84], "10.0");
        strcpy((char*)&b[125], "MacOS");
        strcpy((char*)&b[166], "1-512");
        strcpy((char*)&b[7 + 294], "U-DESK");
    }
};

const uint8_t kLoopback[4] = { 127, 0, 0, 1 };
const char* kDeskInfo = R"({"Platform":"MacOS","Version":"10.0","HostName":"desk","Mode":"player","uuid":"U-DESK","typeId":3})";

} // namespace

TEST_CASE("Web UI ports are recorded per host", "[fpp][webport]") {
    WebPortsReset reset({ "192.0.2.1", "fd00::1" });
    CHECK(ip_utils::GetWebPort("192.0.2.1") == 80);
    CHECK(ip_utils::WebHost("192.0.2.1") == "192.0.2.1");

    CHECK(ip_utils::SetWebPort("192.0.2.1", 8080));
    CHECK_FALSE(ip_utils::SetWebPort("192.0.2.1", 8080));
    CHECK(ip_utils::GetWebPort("192.0.2.1") == 8080);
    CHECK(ip_utils::WebHost("192.0.2.1") == "192.0.2.1:8080");

    // 80, and anything that is not a port, puts it back on 80
    CHECK(ip_utils::SetWebPort("192.0.2.1", 0));
    CHECK(ip_utils::GetWebPort("192.0.2.1") == 80);
    CHECK_FALSE(ip_utils::SetWebPort("192.0.2.1", 80));
    ip_utils::SetWebPort("192.0.2.1", 8080);
    CHECK(ip_utils::SetWebPort("192.0.2.1", 70000));
    CHECK(ip_utils::GetWebPort("192.0.2.1") == 80);

    CHECK(ip_utils::WebHost("fd00::1") == "[fd00::1]");
    ip_utils::SetWebPort("fd00::1", 8080);
    CHECK(ip_utils::WebHost("fd00::1") == "[fd00::1]:8080");
    CHECK(ip_utils::WebHost("fpp.local", 81) == "fpp.local:81");
}

TEST_CASE("A controller's web link uses the port its FPP announced", "[fpp][webport]") {
    WebPortsReset reset({ "192.0.2.7", "192.0.2.8" });
    OutputManager om;
    ControllerEthernet c(&om, false);
    c.SetIP("192.0.2.7");
    CHECK(c.GetWebURL() == "http://192.0.2.7/");
    ip_utils::SetWebPort("192.0.2.7", 8080);
    CHECK(c.GetWebURL() == "http://192.0.2.7:8080/");

    c.SetFPPProxy("192.0.2.8");
    ip_utils::SetWebPort("192.0.2.8", 8081);
    CHECK(c.GetWebURL() == "http://192.0.2.8:8081/proxy/192.0.2.7:8080/");
    CHECK(c.GetWebURL(false) == "http://192.0.2.7:8080/");
}

TEST_CASE("A v5 ping's web UI port is where discovery asks that FPP", "[fpp][webport][discovery]") {
    VendorCapsFixture caps(kFppCaps);
    InitLoggers();
    WebPortsReset reset({ "127.0.0.1" });
    FppServer single; // the address PrepareSingleDiscovery is given
    FppServer desk;   // an FPP whose web UI is not on 80
    desk.Get("/api/system/info", kDeskInfo);
    desk.Get("/api/fppd/multiSyncSystems", R"({"systems":[]})");

    OutputManager om;
    {
        Discovery d(&om);
        auto cb = StartSingle(d, single.Address());
        Ping p(kLoopback, 0x03, "desk", PortOf(desk));
        cb(p.b, p.len, "127.0.0.1");
        CHECK(ip_utils::GetWebPort("127.0.0.1") == PortOf(desk));
        d.Discover();
        d.Close(true);
        INFO(desk.All());
        CHECK(desk.Has("GET", "/api/system/info"));
        CHECK(desk.Has("GET", "/api/fppd/multiSyncSystems"));
        // what the system info leads to goes there too
        CHECK(desk.Has("GET", "/api/playlists"));

        auto* r = d.FindByIp("127.0.0.1");
        REQUIRE(r != nullptr);
        CHECK(r->extraData["httpConnected"] == true);

        // and FPP Connect's instance talks to it there
        std::list<FPP*> instances;
        FPP::MapToFPPInstances(d, instances, &om);
        FPP* inst = nullptr;
        for (auto* f : instances) {
            if (f->ipAddress == "127.0.0.1") {
                inst = f;
            }
        }
        REQUIRE(inst != nullptr);
        CHECK(inst->WebPort() == PortOf(desk));
        desk.Get("/api/fppd/version", R"({"version":"10.0"})");
        std::string val;
        CHECK(inst->GetURLAsString("/api/fppd/version", val));
        CHECK(desk.Has("GET", "/api/fppd/version"));
        for (auto* f : instances) {
            delete f;
        }
    }
}

TEST_CASE("A ping without the port puts the FPP back on 80", "[fpp][webport][discovery]") {
    InitLoggers();
    WebPortsReset reset({ "127.0.0.1" });
    FppServer single;
    FppServer desk;
    desk.Get("/api/system/info", kDeskInfo);
    ip_utils::SetWebPort("127.0.0.1", PortOf(desk));

    OutputManager om;
    Discovery d(&om);
    auto cb = StartSingle(d, single.Address());
    // an FPP that predates the field serves its UI on 80, and so does one that sends 0
    Ping v4(kLoopback, 0x03, "desk", -1);
    cb(v4.b, v4.len, "127.0.0.1");
    CHECK(ip_utils::GetWebPort("127.0.0.1") == 80);

    ip_utils::SetWebPort("127.0.0.1", PortOf(desk));
    Ping zero(kLoopback, 0x03, "desk", 0);
    cb(zero.b, zero.len, "127.0.0.1");
    CHECK(ip_utils::GetWebPort("127.0.0.1") == 80);

    // the field is only read when the packet is long enough to carry it
    ip_utils::SetWebPort("127.0.0.1", PortOf(desk));
    Ping cut(kLoopback, 0x03, "desk", 8080);
    cb(cut.b, cut.len - 1, "127.0.0.1");
    CHECK(ip_utils::GetWebPort("127.0.0.1") == 80);
    d.Close(true);
}

TEST_CASE("multiSyncSystems ports send discovery to each FPP's web UI", "[fpp][webport][discovery]") {
    VendorCapsFixture caps(kFppCaps);
    InitLoggers();
    WebPortsReset reset({ "127.0.0.1", "192.0.2.60", "192.0.2.61" });
    FppServer master;
    FppServer desk;
    desk.Get("/api/system/info", kDeskInfo);
    desk.Get("/api/fppd/multiSyncSystems", R"({"systems":[]})");
    ip_utils::SetWebPort("192.0.2.61", 8080);
    nlohmann::json systems = { { "systems", nlohmann::json::array({
        { { "address", "127.0.0.1" }, { "hostname", "desk" }, { "typeId", 3 }, { "uuid", "U-DESK" }, { "port", PortOf(desk) }, { "local", 0 } },
        // a port of 80 for a remote only means the master never heard otherwise
        { { "address", "192.0.2.61" }, { "hostname", "other" }, { "typeId", 0x88 }, { "port", 80 }, { "local", 0 } },
    }) } };
    master.GetJson("/api/fppd/multiSyncSystems", systems);

    OutputManager om;
    {
        Discovery d(&om);
        FPP::PrepareDiscovery(d, { master.Address() }, false);
        // no network: just the HTTP to the two loopback servers (and localhost)
        for (auto* dg : d.datagrams) {
            delete dg;
        }
        d.datagrams.clear();
        for (auto* bj : d.bonjours) {
            delete bj;
        }
        d.bonjours.clear();
        d.Discover();
        d.Close(true);
        INFO(master.All() + "--\n" + desk.All());
        CHECK(master.Has("GET", "/api/fppd/multiSyncSystems"));
        CHECK(ip_utils::GetWebPort("127.0.0.1") == PortOf(desk));
        CHECK(desk.Has("GET", "/api/system/info"));
        CHECK(desk.Has("GET", "/api/fppd/multiSyncSystems"));
        CHECK(ip_utils::GetWebPort("192.0.2.61") == 8080);
    }

    // a system's own entry is believed, 80 included
    ip_utils::SetWebPort("192.0.2.60", 8080);
    master.GetJson("/api/fppd/multiSyncSystems", { { "systems", nlohmann::json::array({
        { { "address", "192.0.2.60" }, { "hostname", "master" }, { "typeId", 0x88 }, { "port", 80 }, { "local", 1 } },
    }) } });
    {
        Discovery d(&om);
        FPP::PrepareDiscovery(d, { master.Address() }, false);
        for (auto* dg : d.datagrams) {
            delete dg;
        }
        d.datagrams.clear();
        for (auto* bj : d.bonjours) {
            delete bj;
        }
        d.bonjours.clear();
        d.Discover();
        d.Close(true);
        CHECK(ip_utils::GetWebPort("192.0.2.60") == 80);
    }
}

TEST_CASE("FPP requests go to the FPP's web UI port, through a proxy too", "[fpp][webport]") {
    InitLoggers();
    WebPortsReset reset({ "127.0.0.1", "192.0.2.5", "192.0.2.1" });
    FppServer desk;
    desk.Get("/api/configfile/a.json", "hello");
    ip_utils::SetWebPort("127.0.0.1", PortOf(desk));

    FPP f("127.0.0.1", "", "");
    f.sysInfoLoaded = true;
    f.majorVersion = 10;
    std::string val;
    CHECK(f.GetURLAsString("/api/configfile/a.json", val));
    CHECK(val == "hello");

    ip_utils::SetWebPort("192.0.2.5", 8080);
    ip_utils::SetWebPort("192.0.2.1", 8081);
    FPP behind("192.0.2.5", "192.0.2.1", "");
    std::string host;
    CHECK(behind.MakeFullURL("/api/system/info", host) == "http://192.0.2.1:8081/proxy/192.0.2.5:8080/api/system/info");
    // credentials are kept by the URL's host part, port included
    CHECK(host == "192.0.2.1:8081");
    FPP direct("192.0.2.5", "", "");
    CHECK(direct.MakeFullURL("/api/system/info", host) == "http://192.0.2.5:8080/api/system/info");
    CHECK(host == "192.0.2.5:8080");
}

#endif
