#include "test_seq_automation_common.h"

#include "render/SequenceData.h"

#include <catch2/catch_approx.hpp>
#include "utils/Base64.h"
#include "utils/xlImage.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <memory>
#include <set>

// Seeing the show: render status, a frame or layout picture, one model's
// colours, and model info (SeqAutomationRender.cpp, LayoutRaster.cpp).

using namespace seqauto_test;

namespace {

xlImage Decode(const json& body) {
    REQUIRE(body.contains("image"));
    REQUIRE(body["mimeType"] == "image/png");
    std::vector<uint8_t> png = Base64::Decode(body["image"].get<std::string>());
    xlImage img;
    REQUIRE(img.LoadFromMemory(png.data(), png.size()));
    REQUIRE(img.GetWidth() == body["width"].get<int>());
    REQUIRE(img.GetHeight() == body["height"].get<int>());
    return img;
}

// Pixels in the image matching `pred`.
template <typename F>
int Count(const xlImage& img, F pred) {
    int n = 0;
    const uint8_t* p = img.GetData();
    for (int i = 0; i < img.GetWidth() * img.GetHeight(); ++i) {
        if (pred(p[i * 4], p[i * 4 + 1], p[i * 4 + 2])) ++n;
    }
    return n;
}

json Box(const json& body, const std::string& name) {
    for (const auto& m : body["models"]) {
        if (m["name"] == name) return m;
    }
    FAIL("no box for " << name);
    return json();
}

std::string LowerHex(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

struct RenderFixture : AutoFixture {
    int frameMS = 0;
    RenderFixture() {
        frameMS = se.GetFrameMS();
        REQUIRE(frameMS > 0);
    }
    // Rendered data for the whole sequence, all black.
    void InitData() {
        ctx.GetSeqData().init(512, (unsigned int)(host.durationMS / frameMS), (unsigned int)frameMS);
    }
    // Line's first light (StartChannel 100, so 0-based 99) red in `frame`.
    void LightLine(int frame) {
        auto& fd = ctx.GetSeqData()[frame];
        fd[99] = 255;
        fd[100] = 0;
        fd[101] = 0;
    }
};

} // namespace

TEST_CASE("Render: model info lists models and describes one", "[automation][render]") {
    RenderFixture f;
    auto all = f.Run("getModelInfo");
    INFO(all.body.dump());
    REQUIRE(all.code == 200);
    std::set<std::string> names;
    for (const auto& m : all.body["models"]) names.insert(m["name"]);
    REQUIRE(names.count("Grid"));
    REQUIRE(names.count("Line"));
    REQUIRE(names.count("All"));

    auto grid = f.Run("getModelInfo", { { "model", "Grid" } });
    REQUIRE(grid.code == 200);
    const json g = grid.body["models"][0];
    REQUIRE(g["type"] == "Matrix");
    REQUIRE(g["nodes"] == 12);
    REQUIRE(g["strings"] == 3);
    REQUIRE(g["submodels"] == json::array({ "Grid/Top" }));
    REQUIRE(g["groups"] == json::array({ "All" }));
    REQUIRE(g.contains("bounds"));
    REQUIRE(g["bounds"]["maxX"].get<float>() >= g["bounds"]["minX"].get<float>());
    REQUIRE(g["buffer"]["width"].get<int>() * g["buffer"]["height"].get<int>() >= 12);

    auto group = f.Run("getModelInfo", { { "model", "All" } });
    REQUIRE(group.body["models"][0]["members"] == json::array({ "Grid", "Line" }));

    REQUIRE(f.Run("getModelInfo", { { "model", "Nope" } }).code == 404);
    auto mixed = f.Run("getModelInfo", { { "models", json::array({ "Line", "Nope" }) } });
    REQUIRE(mixed.code == 200);
    REQUIRE(mixed.body["missing"] == json::array({ "Nope" }));
}

TEST_CASE("Render: layout picture shows each model in its own colour", "[automation][render]") {
    RenderFixture f;
    auto r = f.Run("exportLayoutImage", { { "preview", "All Models" }, { "width", 400 } });
    INFO(r.body.dump().substr(0, 400));
    REQUIRE(r.code == 200);
    xlImage img = Decode(r.body);
    REQUIRE(img.GetWidth() == 400);
    const json grid = Box(r.body, "Grid");
    const json line = Box(r.body, "Line");
    REQUIRE(grid["colour"] != line["colour"]);
    REQUIRE(grid["nodes"] == 12);
    for (const json& b : { grid, line }) {
        REQUIRE(b["x"].get<int>() >= 0);
        REQUIRE(b["y"].get<int>() >= 0);
        REQUIRE(b["x"].get<int>() + b["w"].get<int>() <= img.GetWidth() + 1);
        REQUIRE(b["y"].get<int>() + b["h"].get<int>() <= img.GetHeight() + 1);
    }
    REQUIRE(Count(img, [](int rr, int gg, int bb) { return rr + gg + bb > 200; }) > 0);

    auto only = f.Run("exportLayoutImage", { { "models", json::array({ "Line" }) } });
    REQUIRE(only.body["models"].size() == 1);
    auto viaGroup = f.Run("exportLayoutImage", { { "model", "All" } });
    REQUIRE(viaGroup.body["models"].size() == 2);
    REQUIRE(f.Run("exportLayoutImage", { { "preview", "No Such Group" } }).code == 404);
    REQUIRE(f.Run("exportLayoutImage", json::object()).code == 404); // house preview: these models are unassigned
    REQUIRE(f.Run("exportLayoutImage", { { "width", 5 } }).code == 400);
}

TEST_CASE("Render: a frame shows what is lit, and one model's colours", "[automation][render]") {
    RenderFixture f;
    const int frame = 10;
    REQUIRE(f.Run("exportFrame", { { "time", frame * f.frameMS }, { "preview", "All Models" } }).code == 503); // nothing rendered yet
    f.InitData();
    f.LightLine(frame);

    auto lit = f.Run("exportFrame", { { "time", frame * f.frameMS }, { "preview", "All Models" }, { "showOff", false } });
    INFO(lit.body.dump().substr(0, 400));
    REQUIRE(lit.code == 200);
    REQUIRE(lit.body["frame"] == frame);
    REQUIRE(Box(lit.body, "Line")["lit"] == 1);
    REQUIRE(Box(lit.body, "Grid")["lit"] == 0);
    xlImage img = Decode(lit.body);
    auto red = [](int r, int g, int b) { return r > 200 && g < 40 && b < 40; };
    REQUIRE(Count(img, red) > 0);
    REQUIRE(Count(img, [&](int r, int g, int b) { return (r || g || b) && !red(r, g, b); }) == 0); // unlit not drawn

    auto dark = f.Run("exportFrame", { { "time", (frame + 1) * f.frameMS }, { "preview", "All Models" }, { "showOff", false } });
    REQUIRE(Count(Decode(dark.body), [](int r, int g, int b) { return r || g || b; }) == 0);
    auto dim = f.Run("exportFrame", { { "time", (frame + 1) * f.frameMS }, { "preview", "All Models" } });
    REQUIRE(Count(Decode(dim.body), [](int r, int g, int b) { return r > 0 && r == g && g == b; }) > 0); // unlit shown dimly

    auto buffer = f.Run("exportFrame", { { "time", frame * f.frameMS }, { "model", "Line" }, { "view", "buffer" } });
    REQUIRE(buffer.code == 200);
    REQUIRE(Count(Decode(buffer.body), red) > 0);
    REQUIRE(f.Run("exportFrame", { { "time", 0 }, { "models", json::array({ "Line", "Grid" }) }, { "view", "buffer" } }).code == 400);
    REQUIRE(f.Run("exportFrame", { { "time", -5 } }).code == 400);
    REQUIRE(f.Run("exportFrame", {}).code == 400);

    auto px = f.Run("getModelPixels", { { "model", "Line" }, { "time", frame * f.frameMS } });
    REQUIRE(px.code == 200);
    REQUIRE(px.body["nodes"] == 4);
    REQUIRE(px.body["lit"] == 1);
    REQUIRE(LowerHex(px.body["pixels"][0].get<std::string>()) == "#ff0000");
    REQUIRE(LowerHex(px.body["pixels"][1].get<std::string>()) == "#000000");
    auto capped = f.Run("getModelPixels", { { "model", "Line" }, { "time", frame * f.frameMS }, { "maxNodes", 2 } });
    REQUIRE(capped.body["pixels"].size() == 2);
    REQUIRE(capped.body["truncated"] == true);
    REQUIRE(f.Run("getModelPixels", { { "model", "All" }, { "time", 0 } }).code == 404);
}

TEST_CASE("Render: status reports rows waiting to render", "[automation][render]") {
    RenderFixture f;
    f.InitData();
    auto idle = f.Run("getRenderStatus");
    INFO(idle.body.dump());
    REQUIRE(idle.code == 200);
    REQUIRE(idle.body["idle"] == true);
    auto add = f.Run("editEffects", { { "ops", json::array({ { { "op", "add" }, { "row", "Line" }, { "layer", 0 }, { "name", "On" }, { "start", 0 }, { "end", 1000 } } }) } });
    REQUIRE(add.code == 200);
    auto busy = f.Run("getRenderStatus");
    REQUIRE(busy.body["idle"] == false);
    REQUIRE(busy.body["pendingRows"] == json::array({ "Line" }));
}

TEST_CASE("Render: only programs on this computer may write files", "[automation][render]") {
    RenderFixture f;
    SeqAutomationSessions table;
    f.host.sessions = &table;
    f.host.requireConsent = true;
    const std::string path = f.show.dir.File("layout.png");

    AutomationCaller page;
    page.kind = AutomationCaller::Kind::Browser;
    page.id = "origin:https://a.test";
    page.origin = "https://a.test";
    f.host.SetCaller(page);
    REQUIRE(f.Run("exportLayoutImage", { { "preview", "All Models" }, { "file", path } }).code == 403);
    REQUIRE(f.Run("exportLayoutImage", { { "preview", "All Models" } }).code == 200); // inline is fine

    AutomationCaller local;
    local.kind = AutomationCaller::Kind::Local;
    local.id = "local";
    f.host.SetCaller(local);
    auto written = f.Run("exportLayoutImage", { { "preview", "All Models" }, { "file", path } });
    REQUIRE(written.code == 200);
    REQUIRE(written.body["file"] == path);
    REQUIRE_FALSE(written.body.contains("image"));
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    REQUIRE(in.good());
    REQUIRE(in.tellg() > 8);
}

TEST_CASE("Render: Never still keeps file paths to programs on this computer", "[automation][render]") {
    RenderFixture f;
    f.host.requireConsent = false; // approval set to Never: no prompts
    const std::string path = f.show.dir.File("never.png");
    for (auto kind : { AutomationCaller::Kind::Browser, AutomationCaller::Kind::Remote }) {
        AutomationCaller c;
        c.kind = kind;
        c.id = "origin:https://a.test";
        f.host.SetCaller(c);
        CHECK(f.Run("exportLayoutImage", { { "preview", "All Models" }, { "file", path } }).code == 403);
    }
    CHECK_FALSE(std::filesystem::exists(path));
    AutomationCaller local;
    local.kind = AutomationCaller::Kind::Local;
    f.host.SetCaller(local);
    CHECK(f.Run("exportLayoutImage", { { "preview", "All Models" }, { "file", path } }).code == 200);
}

namespace {
struct HouseShow {
    TempDir dir;
    FixFileReset reset;
    HeadlessRenderContext ctx;
    std::unique_ptr<TestHost> host;
    HouseShow() {
        dir.Write("xlights_networks.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb version=\"2\"/>\n");
        dir.Write("xlights_rgbeffects.xml",
                  "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb>\n<models>\n"
                  "<model name=\"House\" LayoutGroup=\"Default\" DisplayAs=\"Single Line\" StartChannel=\"1\" NumStrings=\"1\" NodesPerString=\"4\" WorldPosX=\"10\" WorldPosY=\"20\" WorldPosZ=\"0\" X2=\"100\" Y2=\"0\" Z2=\"0\"/>\n"
                  "<model name=\"Everywhere\" LayoutGroup=\"All Previews\" DisplayAs=\"Matrix\" StartChannel=\"20\" NumStrings=\"2\" NodesPerString=\"2\" StrandsPerString=\"1\" WorldPosX=\"60\" WorldPosY=\"80\" WorldPosZ=\"0\"/>\n"
                  "<model name=\"Spare\" DisplayAs=\"Single Line\" StartChannel=\"40\" NumStrings=\"1\" NodesPerString=\"4\"/>\n"
                  "</models>\n<modelGroups/>\n</xrgb>\n");
        REQUIRE(ctx.LoadShowFolder(dir.path.string()));
        host = std::make_unique<TestHost>(ctx);
    }
    json Run(const std::string& cmd, const json& args = json::object()) {
        auto r = RunSeqAutomation(*host, cmd, args);
        REQUIRE(r);
        INFO(r->body.dump().substr(0, 400));
        REQUIRE(r->code == 200);
        return r->body;
    }
};
} // namespace

TEST_CASE("Render: house preview draws Default and All Previews models", "[automation][render]") {
    HouseShow h;
    REQUIRE(h.ctx.AllModels["House"]->GetLayoutGroup() == "Default");
    json body = h.Run("exportLayoutImage", { { "width", 400 } });
    std::set<std::string> names;
    for (const auto& m : body["models"]) names.insert(m["name"]);
    REQUIRE(names == std::set<std::string>{ "House", "Everywhere" });
    // The line runs across most of the picture, not collapsed to a point.
    REQUIRE(Box(body, "House")["w"].get<int>() > 150);
}

TEST_CASE("Render: model info places two-point models where they are", "[automation][render]") {
    HouseShow h;
    json info = h.Run("getModelInfo", { { "model", "House" } });
    const json b = info["models"][0]["bounds"];
    REQUIRE(b["minX"].get<float>() == Catch::Approx(10).margin(1));
    REQUIRE(b["maxX"].get<float>() == Catch::Approx(110).margin(1));
    REQUIRE(b["minY"].get<float>() == Catch::Approx(20).margin(1));
}
