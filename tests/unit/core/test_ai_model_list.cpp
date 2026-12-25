// The model list of an AI service: fetched off the UI thread while the endpoint
// can be edited, and turned into the choices of the model settings. Uses a
// loopback server. POSIX only, like FakeHttpServer.
#ifndef _WIN32

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "ai/IServiceSettingsStore.h"
#include "ai/ServiceManager.h"
#include "ai/aiBase.h"
#include "support/FakeHttpServer.h"

namespace {

class MemStore : public IServiceSettingsStore {
public:
    std::map<std::string, std::string> strings;
    std::map<std::string, int> ints;
    std::map<std::string, bool> bools;
    std::map<std::string, std::string> secrets;

    std::string getString(std::string_view k, const std::string& d) const override {
        auto it = strings.find(std::string(k));
        return it == strings.end() ? d : it->second;
    }
    int getInt(std::string_view k, int d) const override {
        auto it = ints.find(std::string(k));
        return it == ints.end() ? d : it->second;
    }
    bool getBool(std::string_view k, bool d) const override {
        auto it = bools.find(std::string(k));
        return it == bools.end() ? d : it->second;
    }
    void setString(std::string_view k, const std::string& v) override { strings[std::string(k)] = v; }
    void setInt(std::string_view k, int v) override { ints[std::string(k)] = v; }
    void setBool(std::string_view k, bool v) override { bools[std::string(k)] = v; }
    std::string getSecret(std::string_view k) const override {
        auto it = secrets.find(std::string(k));
        return it == secrets.end() ? std::string() : it->second;
    }
    void setSecret(std::string_view k, const std::string& v) override { secrets[std::string(k)] = v; }
};

void RegisterCurlLogger() {
    if (!spdlog::get("curl")) {
        spdlog::register_logger(std::make_shared<spdlog::logger>("curl", std::make_shared<spdlog::sinks::null_sink_mt>()));
    }
}

FakeResponse Json(std::string body) {
    FakeResponse r;
    r.body = std::move(body);
    return r;
}

const char* kOpenAIModels = R"({"data":[{"id":"m2"},{"id":"m1"}]})";
const char* kOllamaModels = R"({"models":[{"name":"m2"},{"name":"m1"}]})";

ServiceProperty Prop(const aiBase* s, const std::string& id) {
    for (auto const& p : s->GetProperties()) {
        if (p.id == id) {
            return p;
        }
    }
    return {};
}

void PointAt(aiBase* s, const FakeHttpServer& srv) {
    std::string const address = srv.Address();
    size_t const colon = address.find(':');
    s->SetProperty("GenericClient.BaseURL", "http://" + address);
    s->SetProperty("ollama.Host", address.substr(0, colon));
    s->SetProperty("ollama.Port", (int)strtol(address.c_str() + colon + 1, nullptr, 10));
}

using Strings = std::vector<std::string>;

} // namespace

TEST_CASE("A blank model stays blank when the server's models are listed", "[ai]") {
    RegisterCurlLogger();
    FakeHttpServer srv([](const FakeRequest& r) { return Json(r.path == "/api/tags" ? kOllamaModels : kOpenAIModels); });
    REQUIRE(srv.ok());
    MemStore store;
    ServiceManager sm(&store);
    for (auto const& [name, id] : std::map<std::string, std::string>{ { "genericClient", "GenericClient.Model" }, { "ollama", "ollama.Model" } }) {
        INFO(name);
        aiBase* s = sm.getService(name);
        REQUIRE(s != nullptr);
        PointAt(s, srv);
        CHECK(s->GetAvailableModels() == Strings{ "m1", "m2" });

        s->SetProperty(id, std::string());
        ServiceProperty p = Prop(s, id);
        CHECK(p.kind == ServiceProperty::Kind::Choice);
        CHECK(p.choices == Strings{ "", "m1", "m2" });

        s->SetProperty(id, std::string("m2"));
        CHECK(Prop(s, id).choices == Strings{ "m1", "m2" });

        s->SetProperty(id, std::string("mine"));
        CHECK(Prop(s, id).choices == Strings{ "mine", "m1", "m2" });
    }
}

TEST_CASE("Only an endpoint change asks the server for its models again", "[ai]") {
    RegisterCurlLogger();
    FakeHttpServer srv([](const FakeRequest&) { return Json(kOpenAIModels); });
    REQUIRE(srv.ok());
    MemStore store;
    ServiceManager sm(&store);
    aiBase* g = sm.getService("genericClient");
    PointAt(g, srv);
    (void)g->GetAvailableModels();
    g->SetProperty("GenericClient.Enable_Prompt", true);
    g->SetProperty("GenericClient.Model", std::string("m2"));
    PointAt(g, srv); // same address
    CHECK(g->GetAvailableModels() == Strings{ "m1", "m2" });
    CHECK(srv.Count("/models") == 1);
    g->SetProperty("GenericClient.APIKey", std::string("other"));
    CHECK(Prop(g, "GenericClient.Model").kind == ServiceProperty::Kind::String);
    (void)g->GetAvailableModels();
    CHECK(srv.Count("/models") == 2);
}

TEST_CASE("A model list from the previous endpoint is dropped", "[ai]") {
    RegisterCurlLogger();
    std::promise<void> asked;
    std::promise<void> release;
    FakeHttpServer slow([&](const FakeRequest&) {
        asked.set_value();
        release.get_future().wait();
        return Json(R"({"data":[{"id":"old"}]})");
    });
    FakeHttpServer srv([](const FakeRequest&) { return Json(kOpenAIModels); });
    REQUIRE(slow.ok());
    REQUIRE(srv.ok());
    MemStore store;
    ServiceManager sm(&store);
    aiBase* g = sm.getService("genericClient");
    PointAt(g, slow);

    std::promise<void> done;
    sm.fetchModelsAsync(g, [&] { done.set_value(); });
    // Reached only if the call above did not wait for the answer.
    bool const wasAsked = asked.get_future().wait_for(std::chrono::seconds(10)) == std::future_status::ready;
    PointAt(g, srv);
    Strings const current = g->GetAvailableModels();
    release.set_value();
    REQUIRE(wasAsked);
    REQUIRE(done.get_future().wait_for(std::chrono::seconds(10)) == std::future_status::ready);
    CHECK(current == Strings{ "m1", "m2" });
    CHECK(g->GetAvailableModels() == Strings{ "m1", "m2" });
}

TEST_CASE("ServiceManager waits for a running model fetch before it goes away", "[ai]") {
    RegisterCurlLogger();
    FakeHttpServer srv([](const FakeRequest&) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        return Json(kOpenAIModels);
    });
    REQUIRE(srv.ok());
    std::atomic<bool> done{ false };
    {
        MemStore store;
        ServiceManager sm(&store);
        aiBase* g = sm.getService("genericClient");
        PointAt(g, srv);
        sm.fetchModelsAsync(g, [&] { done = true; });
        CHECK_FALSE(done);
    }
    CHECK(done);
}

#endif
