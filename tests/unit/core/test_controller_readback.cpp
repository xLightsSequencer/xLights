// Needs a loopback server, POSIX only.
#ifndef _WIN32

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "controllers/ControllerReader.h"
#include "controllers/ControllerUploadTracker.h"
#include "controllers/ESPixelStick.h"
#include "controllers/Experience.h"
#include "controllers/FPP.h"
#include "controllers/Falcon.h"
#include "controllers/ILightThat.h"
#include "controllers/WLED.h"
#include "support/FakeHttpServer.h"
#include "support/VendorShow.h"

namespace {

// Serves files; posts to one of them, or to /api/configfile/ as on an FPP, are kept.
struct FakeController {
    std::mutex m;
    std::map<std::string, std::string> files;
    std::map<std::string, int> codes;
    int requests = 0;
    std::vector<std::string> paths;
    std::unique_ptr<FakeHttpServer> srv;

    FakeController() {
        if (!spdlog::get("curl")) {
            spdlog::register_logger(std::make_shared<spdlog::logger>("curl", std::make_shared<spdlog::sinks::null_sink_mt>()));
        }
        srv = std::make_unique<FakeHttpServer>([this](const FakeRequest& r) {
            std::lock_guard<std::mutex> l(m);
            ++requests;
            paths.push_back(r.path);
            FakeResponse resp;
            if (codes.count(r.path)) {
                resp.status = codes[r.path];
            } else if (r.method == "POST" && (r.path.rfind("/api/configfile/", 0) == 0 || files.count(r.path))) {
                files[r.path] = r.body;
                resp.body = "OK";
            } else {
                // a Falcon V4 query is looked up by its body
                const std::string key = r.method == "POST" ? r.body : r.path;
                if (files.count(key)) {
                    resp.body = files[key];
                } else {
                    resp.status = 404;
                }
            }
            return resp;
        });
    }
    void Set(const std::string& path, const std::string& body) {
        std::lock_guard<std::mutex> l(m);
        files[path] = body;
    }
    std::string Get(const std::string& path) {
        std::lock_guard<std::mutex> l(m);
        return files[path];
    }
    void Code(const std::string& path, int code) {
        std::lock_guard<std::mutex> l(m);
        if (code == 0) {
            codes.erase(path);
        } else {
            codes[path] = code;
        }
    }
    // A controller's IP loses its port, a host name keeps it
    std::string HostName() const {
        const std::string address = srv->Address();
        return "localhost" + address.substr(address.find(':'));
    }
    // The settings a vendor's reader takes besides the target go in extra
    template<typename Vendor, typename... Extra>
    std::shared_ptr<const ControllerReader> Reader(bool ownsBrightness = false, Extra... extra) const {
        return Vendor::CreateReader({ srv->Address(), "", ownsBrightness }, extra...);
    }
    std::shared_ptr<const ControllerReader> FPPReader(bool ownsBrightness = false) const {
        return Reader<FPP>(ownsBrightness, "co-pixelStrings");
    }
};

const std::string STRINGS = "/api/channel/output/co-pixelStrings";
const std::string RECORD = "/api/configfile/xlights-upload.json";

std::string FPPStrings(int pixels, int brightness) {
    return R"({"channelOutputs":[{"type":"DPIPixels","outputs":[{"virtualStrings":[{"pixelCount":)" + std::to_string(pixels) +
           R"(,"brightness":)" + std::to_string(brightness) + R"(,"gamma":"1.0"}]}]}]})";
}

std::string Query(const std::string& what, int batch) {
    return R"({"T":"Q","M":")" + what + R"(","B":)" + std::to_string(batch) + R"(,"E":0,"I":0,"P":{}})";
}

std::string Answer(const std::string& params, bool last = true) {
    return R"({"R":200,"T":"Q","F":)" + std::string(last ? "1" : "0") + R"(,"B":0,"RB":0,"P":)" + params + R"(,"W":"","L":""})";
}

struct Results {
    std::mutex m;
    std::vector<ControllerReadbackWorker::Result> all;
    void Add(const ControllerReadbackWorker::Result& r) {
        std::lock_guard<std::mutex> l(m);
        all.push_back(r);
    }
    bool Wait(size_t count) {
        for (int i = 0; i < 500; i++) {
            {
                std::lock_guard<std::mutex> l(m);
                if (all.size() >= count) return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return false;
    }
};

const ControllerReadbackWorker::Timing FAST{ std::chrono::milliseconds(20), std::chrono::milliseconds(20), 5 };

} // namespace

TEST_CASE("Reading back an FPP sees its outputs, inputs and upload record", "[controllers][readback][http]") {
    FakeController fpp;
    auto reader = fpp.FPPReader();
    fpp.Set(STRINGS, FPPStrings(50, 30));
    const auto before = reader->Read();
    REQUIRE(before.ok);
    CHECK(reader->Read().reported == before.reported);
    CHECK(before.record.output.empty());

    SECTION("brightness set on the controller only counts under full control") {
        fpp.Set(STRINGS, FPPStrings(50, 80));
        CHECK(reader->Read().reported == before.reported);
        reader = fpp.FPPReader(true);
        const auto owned = reader->Read();
        fpp.Set(STRINGS, FPPStrings(50, 30));
        CHECK_FALSE(reader->Read().reported == owned.reported);
    }
    SECTION("outputs") {
        fpp.Set(STRINGS, FPPStrings(51, 30));
        const auto after = reader->Read();
        CHECK(after.reported.output != before.reported.output);
        CHECK(after.reported.input == before.reported.input);
    }
    SECTION("inputs") {
        fpp.Set("/api/configfile/ci-universes.json", R"({"channelInputs":[{"enabled":1}]})");
        const auto after = reader->Read();
        CHECK(after.reported.output == before.reported.output);
        CHECK(after.reported.input != before.reported.input);
    }
    SECTION("the record") {
        ControllerUploadRecord record;
        record.input = "1:in";
        record.output = "1:out";
        record.reported = before.reported;
        REQUIRE(reader->StoreRecord(record));
        const auto after = reader->Read();
        CHECK(after.reported == before.reported);
        CHECK(after.record.input == "1:in");
        CHECK(after.record.output == "1:out");
        CHECK(after.record.reported == before.reported);
    }
    SECTION("an error is not taken for a missing file") {
        for (int code : { 401, 503 }) {
            fpp.Code("/api/configfile/co-pwm.json", code);
            CHECK_FALSE(reader->Read().ok);
        }
    }
    SECTION("a damaged record") {
        fpp.Set(RECORD, "[1,2");
        const auto after = reader->Read();
        CHECK(after.ok);
        CHECK(after.record.output.empty());
    }
}

TEST_CASE("Reading back a WLED looks only at what an upload sets", "[controllers][readback][http]") {
    FakeController wled;
    auto reader = wled.Reader<WLED>(false, false);
    auto cfg = [](int len, int uni, int bri, const std::string& name) {
        return R"({"id":{"name":")" + name + R"("},"hw":{"led":{"total":50,"ins":[{"start":0,"len":)" + std::to_string(len) +
               R"(,"pin":[16],"type":22,"order":0,"rev":false,"skip":0,"ref":false}]}},"light":{"scale-bri":)" + std::to_string(bri) +
               R"(},"if":{"live":{"en":true,"port":5568,"mc":false,"dmx":{"uni":)" + std::to_string(uni) + R"(,"addr":1}}}})";
    };
    wled.Set("/json/cfg", cfg(50, 1, 100, "a"));
    const auto before = reader->Read();
    REQUIRE(before.ok);

    wled.Set("/json/cfg", cfg(50, 2, 60, "b"));
    CHECK(reader->Read().reported == before.reported);
    reader = wled.Reader<WLED>(true, true);
    const auto owned = reader->Read();
    wled.Set("/json/cfg", cfg(50, 3, 60, "b"));
    CHECK_FALSE(reader->Read().reported == owned.reported);
    wled.Set("/json/cfg", cfg(50, 2, 61, "b"));
    CHECK_FALSE(reader->Read().reported == owned.reported);
    wled.Set("/json/cfg", cfg(60, 2, 60, "b"));
    CHECK_FALSE(reader->Read().reported == owned.reported);

    wled.Set("/json/cfg", R"({"error":1})");
    CHECK_FALSE(reader->Read().ok);
    wled.Set("/json/cfg", "rebooting");
    CHECK_FALSE(reader->Read().ok);
}

TEST_CASE("Reading back a Falcon V4 gathers every batch", "[controllers][readback][http]") {
    FakeController falcon;
    const auto reader = falcon.Reader<Falcon>();
    auto str = [](int port, int pixels, int brightness) {
        return R"({"p":)" + std::to_string(port) + R"(,"s":0,"r":0,"v":0,"u":1,"sc":0,"n":)" + std::to_string(pixels) +
               R"(,"z":0,"ns":0,"ne":0,"g":10,"o":0,"b":)" + std::to_string(brightness) + R"(,"gp":1,"nm":"x","bl":0,"l":0})";
    };
    falcon.Set("/status.xml", "<response><fv>1</fv><p>128</p></response>");
    falcon.Set(Query("ST", 0), Answer(R"({"T1":341,"B":0})", false));
    falcon.Set(Query("ST", 1), Answer(R"({"O":0,"ps":0,"A":1,"TM":"04:12:48"})"));
    falcon.Set(Query("IN", 0), Answer(R"({"A":[{"u":1,"c":510,"uc":4,"p":"e"}]})"));
    falcon.Set(Query("SP", 0), Answer(R"({"A":[)" + str(0, 50, 40) + "]}", false));
    falcon.Set(Query("SP", 1), Answer(R"({"A":[)" + str(1, 50, 40) + "]}"));
    const auto before = reader->Read();
    REQUIRE(before.ok);

    // the clock, temperature and a brightness xLights doesn't own
    falcon.Set(Query("ST", 0), Answer(R"({"T1":399,"B":0})", false));
    falcon.Set(Query("ST", 1), Answer(R"({"O":0,"ps":0,"A":1,"TM":"05:00:00"})"));
    falcon.Set(Query("SP", 1), Answer(R"({"A":[)" + str(1, 50, 90) + "]}"));
    CHECK(reader->Read().reported == before.reported);

    SECTION("second batch of strings") {
        falcon.Set(Query("SP", 1), Answer(R"({"A":[)" + str(1, 51, 40) + "]}"));
        CHECK(reader->Read().reported.output != before.reported.output);
    }
    SECTION("inputs") {
        falcon.Set(Query("IN", 0), Answer(R"({"A":[{"u":5,"c":510,"uc":4,"p":"e"}]})"));
        CHECK(reader->Read().reported.input != before.reported.input);
    }
    SECTION("mode") {
        falcon.Set(Query("ST", 1), Answer(R"({"O":1,"ps":0,"A":1})"));
        CHECK(reader->Read().reported.shared != before.reported.shared);
    }
    SECTION("a batch that fails") {
        falcon.Code("/api", 500);
        CHECK_FALSE(reader->Read().ok);
    }
}

TEST_CASE("Reading back a Falcon V3 uses strings.xml", "[controllers][readback][http]") {
    FakeController falcon;
    const auto reader = falcon.Reader<Falcon>();
    falcon.Set("/status.xml", "<s><fv>2.60</fv><a>1</a><p>5</p><m>0</m><t>40</t></s>");
    falcon.Set("/strings.xml", R"(<strings k0="340"><vs p="0" c="50" b="4" ga="2"/></strings>)");
    const auto before = reader->Read();
    REQUIRE(before.ok);
    CHECK(before.reported.input.empty());
    falcon.Set("/status.xml", "<s><fv>2.60</fv><a>1</a><p>5</p><m>0</m><t>45</t></s>");
    falcon.Set("/strings.xml", R"(<strings k0="340"><vs p="0" c="50" b="9" ga="2"/></strings>)");
    CHECK(reader->Read().reported == before.reported);
    falcon.Set("/strings.xml", R"(<strings k0="340"><vs p="0" c="51" b="4" ga="2"/></strings>)");
    CHECK(reader->Read().reported.output != before.reported.output);
}

TEST_CASE("What an upload sends a Genius is read back", "[controllers][readback][http]") {
    FakeController genius;
    const auto reader = genius.Reader<Experience>();
    genius.Set("/api/state", R"({"system":{"controller_model_name":"Genius 16","controller_model":"G16_2023","firmware_version":"2.3.1-45","controller_line":"Genius",)"
                             R"("number_of_local_outputs":16,"number_of_long_range_pixel_ports":2,"number_of_long_range_dmx_ports":2,"has_efuses":true}})");
    genius.Set("/api/config", R"({"system":{"operating_mode":"ddp","friendly_name":"old","time_zone":"UTC"},"outputs":[]})");
    VendorShow s("Experience Lights", "Genius Pixel 16", "", 4);
    s.Pixels("Arch", 1, 50, 1, "Brightness=\"55\" gamma=\"2.2\"");
    Experience e(genius.srv->Address(), "");
    REQUIRE(e.IsConnected());
    REQUIRE_UPLOAD(s, e.SetOutputs(&s.mm, &s.om, s.ctl, &s.ui));
    const auto before = reader->Read();
    REQUIRE(before.ok);

    auto edit = [&](const std::function<void(nlohmann::json&)>& change) {
        auto cfg = nlohmann::json::parse(genius.Get("/api/config"));
        change(cfg);
        genius.Set("/api/config", cfg.dump());
        return reader->Read().reported == before.reported;
    };
    CHECK(edit([](auto& c) { c["system"]["time_zone"] = "EST"; }));
    CHECK(edit([](auto& c) { c["outputs"][0]["power_enabled"] = false; }));
    SECTION("pixels") { CHECK_FALSE(edit([](auto& c) { c["outputs"][0]["virtual_strings"][0]["ec"] = 51; })); }
    // an upload sets or clears it, full control or not
    SECTION("brightness") { CHECK_FALSE(edit([](auto& c) { c["outputs"][0]["virtual_strings"][0]["b"] = 1; })); }
    SECTION("universes") { CHECK_FALSE(edit([](auto& c) { c["inputs"][0]["start_universe"] = 7; })); }
    SECTION("mode") { CHECK_FALSE(edit([](auto& c) { c["system"]["operating_mode"] = "standalone"; })); }
    SECTION("not a config") {
        genius.Set("/api/config", "{}");
        CHECK_FALSE(reader->Read().ok);
    }
}

TEST_CASE("What an upload sends an ESPixelStick is read back", "[controllers][readback][http]") {
    FakeController esps;
    auto reader = esps.Reader<ESPixelStick>();
    esps.Set("/conf/admininfo.json", R"({"admin":{"version":"4.0"}})");
    esps.Set("/conf/input_config.json", R"({"input_config":{"channels":{"0":{"type":0,"0":{"type":"E1.31","universe":"99","universe_limit":"512"},"1":{"type":"DDP"}},"1":{"type":5}}}})");
    esps.Set("/conf/output_config.json", R"({"output_config":{"channels":{"0":{"type":1,"0":{"type":"Disabled"},"1":{"type":"WS2811","color_order":"rgb","pixel_count":"170","brightness":"100","gamma":"2.2","group_size":"1"}}}}})");
    const auto before = reader->Read();
    REQUIRE(before.ok);

    // the firmware may write its numbers another way once it restarts
    esps.Set("/conf/output_config.json", R"({"output_config":{"channels":{"0":{"type":1,"0":{"type":"Disabled","data_pin":2},"1":{"type":"WS2811","color_order":"rgb","pixel_count":170,"brightness":80,"gamma":2.200000048,"group_size":1}}}}})");
    CHECK(reader->Read().reported == before.reported);
    reader = esps.Reader<ESPixelStick>(true);
    CHECK_FALSE(reader->Read().reported == before.reported);
    reader = esps.Reader<ESPixelStick>();

    SECTION("pixel count") {
        esps.Set("/conf/output_config.json", R"({"output_config":{"channels":{"0":{"type":1,"1":{"type":"WS2811","color_order":"rgb","pixel_count":171,"group_size":1}}}}})");
        const auto after = reader->Read();
        CHECK(after.reported.output != before.reported.output);
        CHECK(after.reported.input == before.reported.input);
    }
    SECTION("protocol") {
        esps.Set("/conf/output_config.json", R"({"output_config":{"channels":{"0":{"type":0,"0":{"type":"Disabled"}}}}})");
        CHECK(reader->Read().reported.output != before.reported.output);
    }
    SECTION("inputs") {
        esps.Set("/conf/input_config.json", R"({"input_config":{"channels":{"0":{"type":1,"1":{"type":"DDP"}},"1":{"type":5}}}})");
        const auto after = reader->Read();
        CHECK(after.reported.input != before.reported.input);
        CHECK(after.reported.output == before.reported.output);
    }
    SECTION("an upload") {
        VendorShow s("ESPixelStick", "ESPixelStick", "", 1, OUTPUT_E131, 510, 7);
        ESPixelStick e(esps.srv->Address(), "");
        REQUIRE(e.IsConnected());
        REQUIRE_UPLOAD(s, e.SetInputUniverses(s.ctl, &s.ui));
        CHECK(reader->Read().reported.input != before.reported.input);
    }
    SECTION("older firmware") {
        esps.Code("/conf/output_config.json", 404);
        CHECK_FALSE(reader->Read().ok);
    }
}

TEST_CASE("What an upload sends an ILightThat is read back", "[controllers][readback][http]") {
    FakeController baldrick;
    const auto reader = baldrick.Reader<ILightThat>();
    baldrick.Set("/settings", R"({"ports":[{"port_type":"ws2811"},{"port_type":"relay"},{"port_type":"ws2811"}]})");
    VendorShow s("ILightThat", "Baldrick8", "", 3);
    s.Pixels("Arch", 1, 50, 1, "Brightness=\"50\" gamma=\"2.2\"");
    ILightThat c(baldrick.srv->Address(), "");
    REQUIRE(c.IsConnected());
    REQUIRE_UPLOAD(s, c.SetOutputs(&s.mm, &s.om, s.ctl, &s.ui));
    const auto before = reader->Read();
    REQUIRE(before.ok);

    auto edit = [&](const std::function<void(nlohmann::json&)>& change) {
        auto cfg = nlohmann::json::parse(baldrick.Get("/settings"));
        for (auto& port : cfg["ports"]) {
            if (port.contains("models") && !port["models"].empty()) {
                change(port["models"][0]);
            }
        }
        cfg["uptime"] = 12;
        baldrick.Set("/settings", cfg.dump());
        return reader->Read().reported == before.reported;
    };
    CHECK(edit([](auto& m) { m["test_colour"] = 99; }));
    CHECK(edit([](auto& m) { m["gamma"] = 2.2; }));
    SECTION("length") { CHECK_FALSE(edit([](auto& m) { m["num_channels"] = 3; })); }
    SECTION("brightness") { CHECK_FALSE(edit([](auto& m) { m["brightness"] = 51; })); }
    SECTION("not settings") {
        baldrick.Set("/settings", "[]");
        CHECK_FALSE(reader->Read().ok);
    }
}

TEST_CASE("After an upload the record is saved once the controller has settled", "[controllers][readback][http]") {
    FakeController fpp;
    const auto reader = fpp.FPPReader();
    fpp.Set(STRINGS, FPPStrings(50, 30));
    fpp.Set(RECORD, R"({"version":1,"input":"1:theirs","output":"1:old","reportedInput":"1:x","reportedOutput":"1:y"})");
    fpp.Code(STRINGS, 503); // restarting
    Results results;
    ControllerReadbackWorker worker([&](const ControllerReadbackWorker::Result& r) { results.Add(r); },
                                    { std::chrono::milliseconds(20), std::chrono::milliseconds(20), 200 });
    ControllerUploadRecord record;
    record.output = "1:new";
    worker.AfterUpload("Ctl", reader, record, false, true);
    worker.Check("Ctl", reader); // must not report the old record
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    CHECK(results.all.empty());
    fpp.Code(STRINGS, 0);
    REQUIRE(results.Wait(1));

    const auto& r = results.all[0];
    CHECK(r.afterUpload);
    CHECK(r.stored);
    CHECK(worker.IsCurrent(r));
    const auto now = reader->Read();
    CHECK(now.record.output == "1:new");
    CHECK(now.record.reported.output == now.reported.output);
    CHECK(now.record.input == "1:theirs");

    worker.Check("Ctl", reader);
    REQUIRE(results.Wait(2));
    CHECK_FALSE(results.all[1].afterUpload);
    worker.Forget();
    CHECK_FALSE(worker.IsCurrent(results.all[1]));
}

TEST_CASE("Uploading inputs then outputs records both", "[controllers][readback][http]") {
    FakeController fpp;
    const auto reader = fpp.FPPReader();
    Results results;
    ControllerReadbackWorker worker([&](const ControllerReadbackWorker::Result& r) { results.Add(r); },
                                    { std::chrono::milliseconds(150), std::chrono::milliseconds(20), 5 });
    ControllerUploadRecord record;
    record.input = "1:in";
    worker.AfterUpload("Ctl", reader, record, true, false);
    record = {};
    record.output = "1:out";
    worker.AfterUpload("Ctl", reader, record, false, true);
    REQUIRE(results.Wait(1));
    CHECK(results.all[0].inputs);
    CHECK(results.all[0].outputs);
    const auto now = reader->Read();
    CHECK(now.record.input == "1:in");
    CHECK(now.record.output == "1:out");
}

TEST_CASE("A controller that stays away after an upload is given up on", "[controllers][readback][http]") {
    FakeController wled; // answers 404
    Results results;
    ControllerReadbackWorker worker([&](const ControllerReadbackWorker::Result& r) { results.Add(r); }, FAST);
    worker.AfterUpload("Ctl", wled.Reader<WLED>(false, false), {}, true, true);
    REQUIRE(results.Wait(1));
    CHECK_FALSE(results.all[0].read.ok);
    CHECK_FALSE(results.all[0].stored);
}

TEST_CASE("The reader follows the controller", "[controllers][readback][http]") {
    SECTION("address") {
        VendorShow s("Falcon", "F16V4", "16 Local Ports");
        auto* caps = ControllerCaps::GetControllerConfig(s.ctl);
        auto reader = BaseController::CreateReader(s.ctl, caps, "10.1.2.3");
        REQUIRE(reader != nullptr);
        CHECK(reader->Target().host == "10.1.2.3");
        CHECK_FALSE(reader->Target().ownsBrightness);
        CHECK_FALSE(reader->KeepsRecord());
        CHECK_FALSE(reader->StoreRecord({}));
        s.ctl->SetFullxLightsControl(true);
        CHECK(BaseController::CreateReader(s.ctl, caps, "10.1.2.3")->Target().ownsBrightness);
        CHECK(BaseController::CreateReader(s.ctl, caps, "MULTICAST") == nullptr);
        CHECK(BaseController::CreateReader(s.ctl, nullptr, "10.1.2.3") == nullptr);
        s.ctl->SetFPPProxy("10.9.9.9");
        reader = BaseController::CreateReader(s.ctl, caps, "10.1.2.3");
        CHECK(reader->Target().host == "10.9.9.9");
        CHECK(reader->Target().pathPrefix == "/proxy/10.1.2.3");
    }
    SECTION("vendor") {
        using Paths = std::vector<std::string>;
        auto asks = [](const std::string& vendor, const std::string& model, const std::string& variant) {
            FakeController fake;
            VendorShow s(vendor, model, variant);
            auto* caps = ControllerCaps::GetControllerConfig(s.ctl);
            REQUIRE(caps != nullptr);
            auto reader = BaseController::CreateReader(s.ctl, caps, fake.HostName());
            CHECK(fake.requests == 0);
            if (reader != nullptr) {
                (void)reader->Read();
            }
            return fake.paths;
        };
        CHECK(asks("Falcon", "F16V4", "16 Local Ports") == Paths{ "/status.xml" });
        CHECK(asks("WLED", "WLED", "Generic ESP32") == Paths{ "/json/cfg" });
        CHECK(asks("Experience Lights", "Genius Pixel 16", "") == Paths{ "/api/config" });
        CHECK(asks("ForkInEye", "ESPixelStickV4", "ESP32") == Paths{ "/conf/input_config.json" });
        CHECK(asks("ILightThat", "Baldrick8", "") == Paths{ "/settings" });
        const auto fpp = asks("FPP", "PiHat", "");
        CHECK(std::find(fpp.begin(), fpp.end(), STRINGS) != fpp.end());
        CHECK(asks("J1Sys", "P12S", "").empty());
    }
}

namespace {

// One computer's records
struct Computer {
    std::mutex m;
    std::map<std::string, std::string> settings;
    std::atomic<int> changes{ 0 };
    ControllerUploadTracker tracker{
        { [this](const std::string& k) {
             std::lock_guard<std::mutex> l(m);
             auto it = settings.find(k);
             return it == settings.end() ? std::string() : it->second;
         },
          [this](const std::string& k, const std::string& v) {
              std::lock_guard<std::mutex> l(m);
              settings[k] = v;
          },
          [] {} },
        [this] { ++changes; }, FAST
    };
    bool WaitForChange(int count) {
        for (int i = 0; i < 500 && changes < count; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return changes >= count;
    }
};

} // namespace

TEST_CASE("The tracker follows a WLED from upload to a change made on it", "[controllers][readback][http]") {
    FakeController wled;
    auto cfg = [](int len) {
        return R"({"hw":{"led":{"ins":[{"start":0,"len":)" + std::to_string(len) + R"(,"pin":[16]}]}},"if":{"live":{"en":true}}})";
    };
    wled.Set("/json/cfg", cfg(50));
    Computer pc;
    VendorShow s("WLED", "WLED", "Generic ESP32", 4, OUTPUT_E131, 510, 1, wled.HostName());
    REQUIRE(ControllerCaps::GetControllerConfig(s.ctl) != nullptr);
    s.ctl->SetActive("Active");
    s.Pixels("Arch", 1, 50, 1);
    pc.tracker.SetShow("show");
    auto status = [&] { return pc.tracker.GetStatus(s.ctl, &s.om, &s.mm).state; };
    CHECK(status() == ControllerUploadState::Unknown);
    CHECK(pc.tracker.GetLastUploadTime("Ctl", false).empty());

    pc.tracker.RecordUpload(s.ctl, HashControllerConfig(s.ctl, &s.om, &s.mm), true, true);
    CHECK(status() == ControllerUploadState::UpToDate);
    CHECK_FALSE(pc.tracker.GetLastUploadTime("Ctl", false).empty());
    REQUIRE(pc.WaitForChange(2)); // recorded, then read back
    CHECK(status() == ControllerUploadState::UpToDate);

    wled.Set("/json/cfg", cfg(60));
    pc.tracker.ReadBack(&s.om);
    REQUIRE(pc.WaitForChange(3));
    CHECK(status() == ControllerUploadState::ChangedOnController);

    s.Pixels("Tree", 2, 20, 200);
    CHECK(status() == ControllerUploadState::NeedsUpload);

    pc.tracker.SetShow("another show");
    CHECK(status() == ControllerUploadState::Unknown);
    pc.tracker.Stop();
}

TEST_CASE("Another computer sees an upload to an FPP", "[controllers][readback][http]") {
    FakeController fpp;
    fpp.Set(STRINGS, FPPStrings(50, 30));
    Computer first;
    Computer second;
    VendorShow s("Acme", "Plain", "", 4, OUTPUT_E131, 510, 1, fpp.HostName());
    s.ctl->SetActive("Active");
    s.Pixels("Arch", 1, 50, 1);
    for (auto* pc : { &first, &second }) pc->tracker.SetShow("show");
    const auto hashes = HashControllerConfig(s.ctl, &s.om, &s.mm);

    first.tracker.RecordUpload(s.ctl, hashes, true, true);
    REQUIRE(first.WaitForChange(2));
    CHECK(second.tracker.GetStatus(s.ctl, &s.om, &s.mm).state == ControllerUploadState::Unknown);
    second.tracker.ReadBack(&s.om);
    REQUIRE(second.WaitForChange(1));
    CHECK(second.tracker.GetStatus(s.ctl, &s.om, &s.mm).state == ControllerUploadState::UpToDate);

    s.Pixels("Tree", 2, 20, 200);
    CHECK(second.tracker.GetStatus(s.ctl, &s.om, &s.mm).state == ControllerUploadState::NeedsUpload);
    first.tracker.Stop();
    second.tracker.Stop();
}

#endif
