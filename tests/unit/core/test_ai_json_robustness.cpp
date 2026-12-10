// AI services parse free-form LLM output: a reply that leaves out a field or
// uses an unexpected shape must give an error or a partial result, never
// undefined behaviour or an escaping exception.  The services are pointed at a
// loopback server so no real network is used.  POSIX only, like FakeHttpServer.
#ifndef _WIN32

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>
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

FakeHttpServer::Handler Reply(std::string body) {
    return [body](const FakeRequest&) {
        FakeResponse r;
        r.status = 200;
        r.body = body;
        return r;
    };
}

std::string OpenAICompletion(const std::string& content) {
    nlohmann::json message = nlohmann::json::object();
    message["content"] = content;
    nlohmann::json choice = nlohmann::json::object();
    choice["message"] = message;
    nlohmann::json root = nlohmann::json::object();
    root["choices"] = nlohmann::json::array();
    root["choices"].push_back(choice);
    return root.dump();
}

aiBase* GenericClientFor(ServiceManager& sm, const FakeHttpServer& srv) {
    aiBase* g = sm.getService("genericClient");
    if (g != nullptr) {
        g->SetProperty("GenericClient.BaseURL", std::string("http://") + srv.Address());
        g->SetProperty("GenericClient.APIKey", std::string("test-token"));
    }
    return g;
}

// The second color leaves out "usage_notes" and "name", the third has no hex code.
const char* kSparsePalette = R"({"description":"Sunset","colors":[)"
                             R"({"hex_code":"#FF0000","name":"Red","usage_notes":"Base"},)"
                             R"({"hex_code":"#00FF00"},)"
                             R"({"name":"No hex"}]})";

void CheckSparsePalette(const aiBase::AIColorPalette& pal) {
    CHECK(pal.description == "Sunset");
    REQUIRE(pal.colors.size() == 2);
    CHECK(pal.colors[0].hexValue == "#FF0000");
    CHECK(pal.colors[0].name == "Red");
    CHECK(pal.colors[0].description == "Base");
    CHECK(pal.colors[1].hexValue == "#00FF00");
    CHECK(pal.colors[1].name.empty());
    CHECK(pal.colors[1].description.empty());
}

} // namespace

TEST_CASE("OpenAI compatible color palette tolerates colors with missing fields", "[ai]") {
    RegisterCurlLogger();
    FakeHttpServer srv(Reply(OpenAICompletion(kSparsePalette)));
    REQUIRE(srv.ok());
    MemStore store;
    ServiceManager sm(&store);
    aiBase* g = GenericClientFor(sm, srv);
    REQUIRE(g != nullptr);

    aiBase::AIColorPalette pal;
    REQUIRE_NOTHROW(pal = g->GenerateColorPalette("sunset"));
    CHECK(srv.Count("/chat/completions") == 1);
    CheckSparsePalette(pal);
}

TEST_CASE("OpenAI compatible color palette skips colors of the wrong shape", "[ai]") {
    RegisterCurlLogger();
    // a bare string entry, a numeric hex code, a numeric name and a non-string description
    const char* palette = R"({"description":7,"colors":[)"
                          R"("#123456",)"
                          R"({"hex_code":255,"name":"Number"},)"
                          R"({"hex_code":"#0000FF","name":12,"usage_notes":["a"]}]})";
    FakeHttpServer srv(Reply(OpenAICompletion(palette)));
    REQUIRE(srv.ok());
    MemStore store;
    ServiceManager sm(&store);
    aiBase* g = GenericClientFor(sm, srv);
    REQUIRE(g != nullptr);

    aiBase::AIColorPalette pal;
    REQUIRE_NOTHROW(pal = g->GenerateColorPalette("sunset"));
    CHECK(pal.description == "sunset");
    REQUIRE(pal.colors.size() == 1);
    CHECK(pal.colors[0].hexValue == "#0000FF");
    CHECK(pal.colors[0].name.empty());
    CHECK(pal.colors[0].description.empty());
}

TEST_CASE("ollama color palette tolerates colors with missing fields", "[ai]") {
    RegisterCurlLogger();
    nlohmann::json body = nlohmann::json::object();
    body["response"] = kSparsePalette;
    FakeHttpServer srv(Reply(body.dump()));
    REQUIRE(srv.ok());
    MemStore store;
    ServiceManager sm(&store);
    aiBase* o = sm.getService("ollama");
    REQUIRE(o != nullptr);
    std::string const addr = srv.Address();
    o->SetProperty("ollama.Host", addr.substr(0, addr.find(':')));
    o->SetProperty("ollama.Port", (int)std::strtol(addr.c_str() + addr.find(':') + 1, nullptr, 10));
    o->SetProperty("ollama.Https", false);

    aiBase::AIColorPalette pal;
    REQUIRE_NOTHROW(pal = o->GenerateColorPalette("sunset"));
    CHECK(srv.Count("/api/generate") == 1);
    CheckSparsePalette(pal);
}

TEST_CASE("OpenAI compatible CallLLM reports unexpected completion shapes instead of throwing", "[ai]") {
    RegisterCurlLogger();
    const std::vector<std::string> bodies = {
        R"({"choices":[{"message":{"content":[{"type":"text","text":"hi"}]}}]})",
        R"({"choices":[{"message":{"content":42}}]})",
        R"({"choices":{"first":{"message":{"content":"hi"}}}})",
        R"({"choices":["hi"]})",
        R"([{"choices":[]}])",
    };
    for (auto const& b : bodies) {
        INFO(b);
        FakeHttpServer srv(Reply(b));
        REQUIRE(srv.ok());
        MemStore store;
        ServiceManager sm(&store);
        aiBase* g = GenericClientFor(sm, srv);
        REQUIRE(g != nullptr);
        std::pair<std::string, bool> r{ "", true };
        CHECK_NOTHROW(r = g->CallLLM("hi"));
        CHECK_FALSE(r.second);
        CHECK_FALSE(r.first.empty());
    }

    FakeHttpServer ok(Reply(OpenAICompletion("hello there")));
    REQUIRE(ok.ok());
    MemStore store;
    ServiceManager sm(&store);
    aiBase* g = GenericClientFor(sm, ok);
    REQUIRE(g != nullptr);
    auto r = g->CallLLM("hi");
    CHECK(r.second);
    CHECK(r.first == "hello there");
}

#endif
