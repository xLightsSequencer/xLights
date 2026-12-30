#include "test_seq_automation_common.h"

#include "effects/EffectManager.h"
#include "models/ModelGroup.h"
#include "render/AutomationGuide.h"
#include "render/AutomationService.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <map>
#include <regex>

// What an AI client is told: the server instructions, the prompts and the
// design guide. Everything they name has to exist.

using namespace seqauto_test;

namespace {

bool HasCoreTool(const std::string& name) {
    return name == "getVersion" || FindSeqAutomationCommand(name) != nullptr;
}
// The desktop's own tools (xLightsMCPServer.cpp) the texts may name when offered.
bool HasDesktopTool(const std::string& name) {
    return name == "openSequence" || name == "newSequence" || name == "closeSequence" || HasCoreTool(name);
}

// Every word shaped like a tool name ("getRows"): lower case first, an upper
// case letter later.
std::set<std::string> ToolWords(const std::string& text) {
    static const std::regex word("[A-Za-z_][A-Za-z0-9_]*");
    std::set<std::string> out;
    for (auto it = std::sregex_iterator(text.begin(), text.end(), word); it != std::sregex_iterator(); ++it) {
        const std::string w = it->str();
        // "xLights" and value-free words such as "eSports" aren't tools.
        if (w == "xLights" || !std::islower((unsigned char)w[0])) continue;
        if (std::any_of(w.begin(), w.end(), [](unsigned char c) { return std::isupper(c); })) out.insert(w);
    }
    return out;
}

std::string AllGuide() {
    std::string s;
    for (const auto& g : AutomationGuide::DesignGuide()) s += g + "\n";
    return s;
}

std::string HeaderNone(const std::string&) { return {}; }

struct McpFixture : AutoFixture {
    AutomationServiceOptions options;
    AutomationMcpTools tools = AutomationCoreMcpTools(host, options);
    json Rpc(const std::string& method, const json& params = json::object()) {
        const json req = { { "jsonrpc", "2.0" }, { "id", 1 }, { "method", method }, { "params", params } };
        return json::parse(HandleAutomationMcp("POST", req.dump(), options, tools, HeaderNone).body);
    }
    AutomationHttpResponse Modern(const std::string& method, json params, const std::string& nameHeader = {}) {
        params["_meta"] = { { "io.modelcontextprotocol/protocolVersion", "2026-07-28" }, { "io.modelcontextprotocol/clientCapabilities", json::object() } };
        const json req = { { "jsonrpc", "2.0" }, { "id", 1 }, { "method", method }, { "params", params } };
        return HandleAutomationMcp("POST", req.dump(), options, tools, [&](const std::string& n) -> std::string {
            if (n == "MCP-Protocol-Version") return "2026-07-28";
            if (n == "Mcp-Method") return method;
            if (n == "Mcp-Name") return nameHeader;
            return {};
        });
    }
};

} // namespace

TEST_CASE("Automation guide: every tool the texts name exists", "[automation][guide]") {
    for (const bool desktop : { false, true }) {
        const std::function<bool(const std::string&)> has = desktop ? HasDesktopTool : HasCoreTool;
        std::map<std::string, std::string> texts;
        texts["instructions"] = AutomationGuide::Instructions(has);
        for (const auto& p : AutomationGuide::Prompts()) texts[p.name] = AutomationGuide::PromptText(p, {}, has);
        for (const auto& [name, text] : texts) {
            const auto words = ToolWords(text);
            REQUIRE(words.size() > 3);
            for (const auto& w : words) {
                INFO((desktop ? "desktop " : "core ") << name << " names " << w);
                REQUIRE(has(w));
            }
        }
        REQUIRE((texts["instructions"].find("newSequence") != std::string::npos) == desktop);
        REQUIRE((texts["sequence_song"].find("newSequence") != std::string::npos) == desktop);
    }
}

TEST_CASE("Automation guide: the instructions fit the clients that cut them", "[automation][guide]") {
    REQUIRE(AutomationGuide::Instructions(HasDesktopTool).size() < 2048);
    REQUIRE(AutomationGuide::Instructions(HasCoreTool).size() < 2048);
}

TEST_CASE("Automation guide: the settings, styles and effects in the design guide exist", "[automation][guide]") {
    AutoFixture f;
    const std::string guide = AllGuide();

    auto keys = [&f](const std::string& panel) {
        std::set<std::string> k;
        const auto r = f.Run("describeEffect", { { "name", panel } });
        REQUIRE(r.code == 200);
        for (const auto& s : r.body["settings"]) k.insert(s.value("key", std::string()));
        return k;
    };
    std::set<std::string> known = keys("Buffer");
    known.merge(keys("Blending"));
    static const std::regex key("[BT]_[A-Z]+_[A-Za-z_]+");
    int found = 0;
    for (auto it = std::sregex_iterator(guide.begin(), guide.end(), key); it != std::sregex_iterator(); ++it, ++found) {
        INFO(it->str());
        REQUIRE(known.count(it->str()) == 1);
    }
    REQUIRE(found == 3);

    const auto* group = dynamic_cast<ModelGroup*>(f.ctx.AllModels["All"]);
    REQUIRE(group != nullptr);
    const auto& styles = group->GetBufferStyles();
    for (const char* style : { "Per Model Default", "Per Preview" }) {
        REQUIRE(guide.find(std::string("'") + style + "'") != std::string::npos);
        REQUIRE(std::find(styles.begin(), styles.end(), style) != styles.end());
    }

    for (const char* effect : { "VU Meter", "Shape", "Shockwave", "SingleStrand", "Faces" }) {
        REQUIRE(guide.find(effect) != std::string::npos);
        REQUIRE(f.ctx.GetEffectManager().GetEffect(effect) != nullptr);
    }
    // They follow a timing track, as the guide says.
    for (const auto& [effect, setting] : std::map<std::string, std::string>{ { "VU Meter", "E_CHOICE_VUMeter_TimingTrack" },
                                                                          { "Shape", "E_CHOICE_Shape_FireTimingTrack" },
                                                                          { "Shockwave", "E_CHOICE_Shockwave_TimingTrack" },
                                                                          { "SingleStrand", "E_CHOICE_SingleStrand_TimingTrack" } }) {
        INFO(effect);
        REQUIRE(keys(effect).count(setting) == 1);
    }
    REQUIRE(guide.find("setting of Shape, Shockwave and SingleStrand") != std::string::npos);
    REQUIRE(guide.find("Timing Event types of VU Meter") != std::string::npos);
    REQUIRE(f.Run("describeEffect", { { "name", "VU Meter" } }).body.dump().find("\"Timing Event ") != std::string::npos);
}

TEST_CASE("Automation guide: listEffectTypes answers with the design guide", "[automation][guide]") {
    AutoFixture f;
    const auto r = f.Run("listEffectTypes", json::object());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["designGuide"] == json(AutomationGuide::DesignGuide()));
}

TEST_CASE("Automation guide: a key the effect doesn't have is stored without an error", "[automation][guide]") {
    // The instructions and editEffects' description say so; if editEffects starts refusing them, reword both.
    AutoFixture f;
    const auto r = f.Run("editEffects", { { "ops", json::array({ { { "op", "add" }, { "row", "Grid" }, { "name", "Bars" }, { "start", 0 }, { "end", 1000 },
                                                                   { "settings", { { "E_SLIDER_Bars_NoSuchThing", "4" } } } } }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    const auto stored = f.Run("findEffects", { { "rows", json::array({ "Grid" }) }, { "include", json::array({ "settings" }) } });
    INFO(stored.body.dump());
    REQUIRE(stored.body.dump().find("E_SLIDER_Bars_NoSuchThing") != std::string::npos);
}

TEST_CASE("Automation MCP: initialize and server/discover carry the instructions and offer prompts", "[automation][service][guide]") {
    McpFixture f;
    const std::string text = AutomationGuide::Instructions(HasCoreTool);
    const json init = f.Rpc("initialize")["result"];
    REQUIRE(init["instructions"] == text);
    REQUIRE(init["capabilities"]["prompts"].is_object());
    REQUIRE(init["capabilities"]["tools"].is_object());

    const json disc = json::parse(f.Modern("server/discover", json::object()).body)["result"];
    REQUIRE(disc["instructions"] == text);
    REQUIRE(disc["capabilities"]["prompts"].is_object());

    // A host with the desktop's tools gets the sentence about them.
    f.tools.tools.push_back({ "openSequence", "", json::object() });
    f.tools.tools.push_back({ "newSequence", "", json::object() });
    REQUIRE(f.Rpc("initialize")["result"]["instructions"] == AutomationGuide::Instructions(HasDesktopTool));
}

TEST_CASE("Automation MCP: prompts/list and prompts/get", "[automation][service][guide]") {
    McpFixture f;
    const json list = f.Rpc("prompts/list")["result"];
    REQUIRE(list["prompts"].size() == AutomationGuide::Prompts().size());
    REQUIRE_FALSE(list.contains("resultType"));
    for (const auto& p : list["prompts"]) {
        INFO(p.dump());
        REQUIRE_FALSE(p["description"].get<std::string>().empty());
        // Every argument reaches the text, and none is needed.
        const std::string name = p["name"].get<std::string>();
        const json plain = f.Rpc("prompts/get", { { "name", name } })["result"];
        REQUIRE(plain["messages"].size() == 1);
        REQUIRE(plain["messages"][0]["role"] == "user");
        REQUIRE(plain["messages"][0]["content"]["type"] == "text");
        REQUIRE(plain["messages"][0]["content"]["text"].get<std::string>().find(AutomationGuide::DesignGuide().front()) != std::string::npos);
        for (const auto& a : p["arguments"]) {
            REQUIRE(a["required"] == false);
            const json got = f.Rpc("prompts/get", { { "name", name }, { "arguments", { { a["name"].get<std::string>(), "zebra stripes" } } } })["result"];
            REQUIRE(got["messages"][0]["content"]["text"].get<std::string>().find(": zebra stripes\n") != std::string::npos);
            REQUIRE(plain["messages"][0]["content"]["text"].get<std::string>().find("zebra") == std::string::npos);
        }
    }

    REQUIRE(f.Rpc("prompts/get")["error"]["code"] == -32602);
    REQUIRE(f.Rpc("prompts/get", { { "name", "nope" } })["error"]["code"] == -32602);
    REQUIRE(f.Rpc("prompts/get", { { "name", "review_sequence" }, { "arguments", { { "focus", 7 } } } })["error"]["code"] == -32602);
    REQUIRE(f.Rpc("prompts/get", { { "name", "review_sequence" }, { "arguments", json::array() } })["error"]["code"] == -32602);
}

TEST_CASE("Automation MCP 2026-07-28: prompts/list and prompts/get", "[automation][service][mcp2026][guide]") {
    McpFixture f;
    const json list = json::parse(f.Modern("prompts/list", json::object()).body)["result"];
    REQUIRE(list["resultType"] == "complete");
    REQUIRE(list["ttlMs"].is_number());
    REQUIRE(list["cacheScope"] == "public");
    REQUIRE(list["prompts"].size() == AutomationGuide::Prompts().size());

    const AutomationHttpResponse ok = f.Modern("prompts/get", { { "name", "sequence_song" } }, "sequence_song");
    REQUIRE(ok.status == 200);
    const json got = json::parse(ok.body)["result"];
    REQUIRE(got["resultType"] == "complete");
    REQUIRE(got["messages"].size() == 1);

    // Mcp-Name mirrors the prompt's name, as it does a tool's.
    for (const char* header : { "", "review_sequence" }) {
        const AutomationHttpResponse bad = f.Modern("prompts/get", { { "name", "sequence_song" } }, header);
        REQUIRE(bad.status == 400);
        REQUIRE(json::parse(bad.body)["error"]["code"] == -32020);
    }
    REQUIRE(json::parse(f.Modern("prompts/get", { { "name", "nope" } }, "nope").body)["error"]["code"] == -32602);
}
