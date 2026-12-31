#include "test_seq_automation_common.h"

#include "render/LayoutRaster.h"
#include "render/SequenceData.h"
#include "render/ViewpointMgr.h"

#include <catch2/catch_approx.hpp>
#include "utils/Base64.h"
#include "utils/xlImage.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <tuple>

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

    // The CPU dots: every light its own dot (the GPU draws this layout's
    // line, whose lights share one spot, as the preview does: last on top).
    auto lit = f.Run("exportFrame", { { "time", frame * f.frameMS }, { "preview", "All Models" }, { "showOff", false }, { "renderer", "cpu" } });
    INFO(lit.body.dump().substr(0, 400));
    REQUIRE(lit.code == 200);
    REQUIRE(lit.body["frame"] == frame);
    REQUIRE(Box(lit.body, "Line")["lit"] == 1);
    REQUIRE(Box(lit.body, "Grid")["lit"] == 0);
    xlImage img = Decode(lit.body);
    auto red = [](int r, int g, int b) { return r > 200 && g < 40 && b < 40; };
    REQUIRE(Count(img, red) > 0);
    REQUIRE(Count(img, [&](int r, int g, int b) { return (r || g || b) && !red(r, g, b); }) == 0); // unlit not drawn

    REQUIRE(lit.body["renderer"] == "CPU");
    auto dark = f.Run("exportFrame", { { "time", (frame + 1) * f.frameMS }, { "preview", "All Models" }, { "showOff", false }, { "renderer", "cpu" } });
    REQUIRE(Count(Decode(dark.body), [](int r, int g, int b) { return r || g || b; }) == 0);
    auto dim = f.Run("exportFrame", { { "time", (frame + 1) * f.frameMS }, { "preview", "All Models" }, { "renderer", "cpu" } });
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

TEST_CASE("Render: an edited timing track isn't a row waiting to render", "[automation][render]") {
    RenderFixture f;
    f.InitData();
    f.AddTimingRow("Beats");
    f.Seed("Beats", 0, "1", 0, 500);
    auto status = f.Run("getRenderStatus");
    INFO(status.body.dump());
    REQUIRE(status.code == 200);
    REQUIRE(status.body["idle"] == true);
    REQUIRE(status.body["pendingRows"].empty());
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

TEST_CASE("Render: orbit view turns the layout", "[automation][render]") {
    HouseShow h;
    // The line runs along x at z 0: wide from the front, nearly a point from the side.
    json front = h.Run("exportLayoutImage", { { "width", 400 }, { "yaw", 0 }, { "pitch", 0 } });
    json side = h.Run("exportLayoutImage", { { "width", 400 }, { "yaw", 90 }, { "pitch", 0 } });
    INFO(front.dump().substr(0, 300) << "\n" << side.dump().substr(0, 300));
    REQUIRE(Box(front, "House")["w"].get<int>() > 100);
    REQUIRE(Box(side, "House")["w"].get<int>() < 20);
    // Seen from above, still wide across.
    json above = h.Run("exportLayoutImage", { { "width", 400 }, { "yaw", 0 }, { "pitch", 80 } });
    REQUIRE(Box(above, "House")["w"].get<int>() > 100);
}

TEST_CASE("Render: views square on from each side", "[automation][render][ortho]") {
    HouseShow h;
    auto put = [&](const char* name, float x, float y, float z) {
        auto& loc = h.ctx.AllModels[name]->GetModelScreenLocation();
        loc.SetWorldPosition(glm::vec3(x, y, z));
    };
    put("House", 0, 0, 0);         // x 0 to 100
    put("Everywhere", 50, 300, 400); // above it and nearer the front
    auto view = [&](const std::string& from, const std::string& renderer) {
        json body = h.Run("exportLayoutImage", { { "width", 400 }, { "height", 400 }, { "viewFrom", from }, { "renderer", renderer } });
        const json a = Box(body, "House"), b = Box(body, "Everywhere");
        auto mid = [](const json& j, const char* at, const char* size) { return j[at].get<int>() + j[size].get<int>() / 2; };
        // Where Everywhere is from House, y down the picture
        return std::pair<int, int>{ mid(b, "x", "w") - mid(a, "x", "w"), mid(b, "y", "h") - mid(a, "y", "h") };
    };
    auto near0 = [](int v) { return std::abs(v) <= 3; };
    auto front = view("front", "cpu");
    CHECK(near0(front.first));
    CHECK(front.second < -100);
    auto back = view("back", "cpu");
    CHECK(near0(back.first));
    CHECK(back.second < -100);
    auto right = view("right", "cpu");
    CHECK(right.first < -100); // the front is on the left, seen from the right
    CHECK(right.second < -100);
    auto left = view("left", "cpu");
    CHECK(left.first > 100);
    auto top = view("top", "cpu");
    CHECK(near0(top.first));
    CHECK(top.second > 100); // the front is at the bottom
    auto bottom = view("bottom", "cpu");
    CHECK(near0(bottom.first));
    CHECK(bottom.second < -100);

    auto code = [&](const json& args) { return RunSeqAutomation(*h.host, "exportLayoutImage", args)->code; };
    CHECK(code({ { "viewFrom", "above" } }) == 400);
    CHECK(code({ { "viewFrom", "top" }, { "yaw", 10 } }) == 400);
    CHECK(code({ { "viewFrom", "top" }, { "camera", "3D" } }) == 400);
    CHECK(code({ { "projection", "isometric" } }) == 400);
    CHECK(code({ { "projection", "perspective" } }) == 400);
    CHECK(code({ { "projection", "orthographic" } }) == 200); // the front view already is
}

TEST_CASE("Render: orthographic views draw near and far lights the same size", "[automation][render][ortho]") {
    HouseShow h;
    Model* spare = h.ctx.AllModels["Spare"];
    Model* house = h.ctx.AllModels["House"];
    for (Model* m : { spare, house }) {
        auto* loc = dynamic_cast<TwoPointScreenLocation*>(&m->GetModelScreenLocation());
        REQUIRE(loc != nullptr);
        loc->SetX2(100);
    }
    spare->GetModelScreenLocation().SetWorldPosition(glm::vec3(0, 0, -500));
    house->GetModelScreenLocation().SetWorldPosition(glm::vec3(0, 50, 500));
    PreviewCamera cam(true);
    cam.SetAngleX(0);
    cam.SetAngleY(0);
    cam.SetName("Street");
    h.ctx.viewpoint_mgr.AddCamera(cam.GetName(), &cam, true);
    auto widths = [&](json args) {
        args["width"] = 1000;
        args["models"] = { "House", "Spare" };
        args["renderer"] = "cpu";
        json body = h.Run("exportLayoutImage", args);
        return std::pair<int, int>{ Box(body, "House")["w"].get<int>(), Box(body, "Spare")["w"].get<int>() };
    };
    auto same = [](std::pair<int, int> w) { return std::abs(w.first - w.second) <= 2; };
    CHECK(same(widths({ { "viewFrom", "front" } })));
    CHECK_FALSE(same(widths({ { "viewFrom", "front" }, { "projection", "perspective" } })));
    CHECK_FALSE(same(widths({ { "yaw", 0 } })));
    CHECK(same(widths({ { "yaw", 0 }, { "projection", "orthographic" } })));
    CHECK_FALSE(same(widths({ { "camera", "Street" } })));
    CHECK(same(widths({ { "camera", "Street" }, { "projection", "orthographic" } })));
    CHECK_FALSE(h.ctx.viewpoint_mgr.GetNamedCamera3D("Street")->IsOrthographic()); // the saved camera is left alone
}

TEST_CASE("Render: 3D cameras by name", "[automation][render]") {
    HouseShow h;
    auto missing = RunSeqAutomation(*h.host, "exportLayoutImage", { { "camera", "Street" } });
    REQUIRE(missing);
    REQUIRE(missing->code == 404);
    REQUIRE(missing->body["msg"].get<std::string>().find("Cameras:") != std::string::npos);

    PreviewCamera cam(true);
    cam.SetDistance(-400);
    cam.SetPosX(-60);
    cam.SetPosY(-50);
    h.ctx.viewpoint_mgr.AddCamera("Street", &cam, true);
    json layout = h.Run("exportLayoutImage", { { "width", 640 } });
    REQUIRE(std::find(layout["cameras"].begin(), layout["cameras"].end(), "Street") != layout["cameras"].end());
    json street = h.Run("exportLayoutImage", { { "width", 640 }, { "camera", "Street" } });
    INFO(street.dump().substr(0, 400));
    int pw = 0, ph = 0;
    h.ctx.GetRenderPreviewSize(pw, ph);
    REQUIRE(street["height"].get<int>() == (int)std::lround(640.0 * ph / pw)); // the camera's framing
    REQUIRE(Count(Decode(street), [](int r, int g, int b) { return r || g || b; }) > 0);
}

TEST_CASE("Render: a clip as a contact sheet and as a video", "[automation][render]") {
    RenderFixture f;
    f.InitData();
    const int lit = 30;
    f.LightLine(lit);
    // Four moments from frame 0 to frame 30: only the last has the light on.
    auto sheet = f.Run("exportClip", { { "start", 0 }, { "end", (lit + 1) * f.frameMS }, { "frames", 4 }, { "columns", 2 },
                                       { "preview", "All Models" }, { "width", 200 }, { "renderer", "cpu" } });
    INFO(sheet.body.dump().substr(0, 500));
    REQUIRE(sheet.code == 200);
    REQUIRE(sheet.body["tiles"].size() == 4);
    REQUIRE(sheet.body["tiles"][3]["frame"] == lit);
    REQUIRE(sheet.body["tiles"][3]["lit"] == 1);
    REQUIRE(sheet.body["tiles"][0]["lit"] == 0);
    xlImage img = Decode(sheet.body);
    const int tw = sheet.body["tileWidth"], th = sheet.body["tileHeight"];
    REQUIRE(img.GetWidth() == 2 * tw + 4);
    REQUIRE(img.GetHeight() == 2 * th + 4);
    // The red light is in the bottom-right tile only.
    auto red = [](int r, int g, int b) { return r > 200 && g < 40 && b < 40; };
    int redOutside = 0, redInside = 0;
    const uint8_t* p = img.GetData();
    for (int y = 0; y < img.GetHeight(); ++y) {
        for (int x = 0; x < img.GetWidth(); ++x) {
            const uint8_t* q = p + ((size_t)y * img.GetWidth() + x) * 4;
            if (!red(q[0], q[1], q[2])) continue;
            (x >= tw + 4 && y >= th + 4 ? redInside : redOutside)++;
        }
    }
    REQUIRE(redInside > 0);
    REQUIRE(redOutside == 0);

    REQUIRE(f.Run("exportClip", { { "start", 100 }, { "end", 50 } }).code == 400);
    auto noLength = f.Run("exportClip", { { "start", 100 }, { "end", 100 } });
    REQUIRE(noLength.code == 400);
    REQUIRE(noLength.body.dump().find("later than") != std::string::npos);
    REQUIRE(f.Run("exportClip", { { "start", 0 }, { "end", 1000 }, { "frames", 0 } }).code == 400);
    REQUIRE(f.Run("exportClip", { { "start", 0 }, { "end", 1000 }, { "format", "webm" } }).code == 400);
    REQUIRE(f.Run("exportClip", { { "start", 0 }, { "end", 1000 }, { "format", "mp4" }, { "file", true } }).code == 400);

    auto video = f.Run("exportClip", { { "start", 0 }, { "end", 1000 }, { "format", "mp4" }, { "fps", 10 },
                                       { "preview", "All Models" }, { "width", 128 } });
    INFO(video.body.dump().substr(0, 300));
#ifndef __APPLE__
    // FFmpeg builds without an H.264 encoder can't make the video; AVFoundation always can.
    if (video.code == 500) {
        SKIP("No H.264 encoder here: " << video.body["msg"].get<std::string>());
    }
#endif
    REQUIRE(video.code == 200);
    REQUIRE(video.body["frames"] == 10);
    REQUIRE(video.body["mimeType"] == "video/mp4");
    std::vector<uint8_t> mp4 = Base64::Decode(video.body["video"].get<std::string>());
    REQUIRE(mp4.size() > 100);
    REQUIRE(std::string(mp4.begin() + 4, mp4.begin() + 8) == "ftyp");
}

TEST_CASE("Render: exportClip makes an animated GIF", "[automation][render]") {
    RenderFixture f;
    f.InitData();
    const int lit = 30;
    f.LightLine(lit);
    const int fps = 1000 / f.frameMS;
    auto gif = f.Run("exportClip", { { "start", 0 }, { "end", (lit + 1) * f.frameMS }, { "format", "gif" }, { "fps", fps },
                                     { "preview", "All Models" }, { "width", 128 }, { "renderer", "cpu" } });
    INFO(gif.body.dump().substr(0, 300));
    REQUIRE(gif.code == 200);
    REQUIRE(gif.body["format"] == "gif");
    REQUIRE(gif.body["mimeType"] == "image/gif");
    const int frames = gif.body["frames"];
    REQUIRE(frames > 1);
    std::vector<uint8_t> bytes = Base64::Decode(gif.body["image"].get<std::string>());
    REQUIRE(bytes.size() > 20);
    REQUIRE(std::string(bytes.begin(), bytes.begin() + 6) == "GIF89a");
    AnimatedImageData a = LoadAnimatedGIFFromMemory(bytes.data(), bytes.size());
    REQUIRE((int)a.frames.size() == frames);
    REQUIRE(a.width == gif.body["width"].get<int>());
    REQUIRE(a.height == gif.body["height"].get<int>());
    REQUIRE(a.frameTimes[0] == Catch::Approx(100.0 / fps * 10).margin(10));
    auto red = [](int r, int g, int b) { return r > 200 && g < 40 && b < 40; };
    auto count = [&](const xlImage& img) {
        int n = 0;
        const uint8_t* p = img.GetData();
        for (int i = 0; i < img.GetWidth() * img.GetHeight(); ++i) n += red(p[i * 4], p[i * 4 + 1], p[i * 4 + 2]);
        return n;
    };
    CHECK(count(a.frames.front()) == 0);
    CHECK(count(a.frames.back()) > 0);

    auto noFile = f.Run("exportClip", { { "start", 0 }, { "end", 1000 }, { "format", "gif" }, { "file", true } });
    CHECK(noFile.code == 400);
}

TEST_CASE("Render: sizes, dot size, times and clip length are bounded", "[automation][render]") {
    RenderFixture f;
    f.InitData();
    REQUIRE(f.Run("exportLayoutImage", { { "preview", "All Models" }, { "pointSize", 64 } }).code == 200);
    CHECK(f.Run("exportLayoutImage", { { "preview", "All Models" }, { "pointSize", 65 } }).code == 400);
    CHECK(f.Run("exportLayoutImage", { { "preview", "All Models" }, { "pointSize", 2147483647 } }).code == 400);
    // 4294967296 + 800 would wrap to a valid width when cast to int.
    CHECK(f.Run("exportLayoutImage", { { "preview", "All Models" }, { "width", 4294968096LL } }).code == 400);

    CHECK(f.Run("getModelPixels", { { "model", "Line" }, { "time", -1 } }).code == 400);
    CHECK(f.Run("getModelPixels", { { "model", "Line" }, { "time", f.host.durationMS + 1000 } }).code == 400);

    auto big = f.Run("exportClip", { { "start", 0 }, { "end", 60000 }, { "format", "mp4" }, { "fps", 60 }, { "width", 4096 }, { "preview", "All Models" } });
    INFO(big.body.dump());
    CHECK(big.code == 400);

    // A dot may be at most half the width: 64 pixel dots on a 16 pixel picture are all overdraw.
    CHECK(f.Run("exportLayoutImage", { { "preview", "All Models" }, { "width", 16 }, { "pointSize", 64 } }).code == 400);
    CHECK(f.Run("exportLayoutImage", { { "preview", "All Models" }, { "width", 128 }, { "pointSize", 64 } }).code == 200);
}

namespace {
// The centre of the pixels matching pred, and how many there are.
template <typename F>
std::tuple<double, double, int> Centroid(const xlImage& img, F pred) {
    double sx = 0, sy = 0;
    int n = 0;
    const uint8_t* p = img.GetData();
    for (int y = 0; y < img.GetHeight(); ++y) {
        for (int x = 0; x < img.GetWidth(); ++x) {
            const uint8_t* q = p + ((size_t)y * img.GetWidth() + x) * 4;
            if (!pred(q[0], q[1], q[2])) continue;
            sx += x;
            sy += y;
            ++n;
        }
    }
    return { n ? sx / n : -1.0, n ? sy / n : -1.0, n };
}
} // namespace

TEST_CASE("Render: the GPU draws each light where the dots go", "[automation][render][gpu]") {
    RenderFixture f;
    f.InitData();
    const int frame = 10;
    f.ctx.GetSeqData()[frame][15] = 255; // Grid's sixth light red (the grid's lights are spread out)
    const json at = { { "time", frame * f.frameMS }, { "model", "Grid" } };
    json probe = at;
    probe["renderer"] = "gpu";
    auto first = f.Run("exportFrame", probe);
    if (first.code == 503) {
        SKIP("No GPU drawing here: " << first.body["msg"].get<std::string>());
    }
    REQUIRE(first.code == 200);
    REQUIRE(first.body["renderer"] != "CPU");
    // At 800 pixels of a 1280 wide layout a size-2 light is about 1 pixel:
    // the reply says how to see each light.
    REQUIRE(first.body.contains("hint"));
    json sized = probe, dots = probe;
    sized["pointSize"] = 4;
    dots["renderer"] = "cpu";
    CHECK_FALSE(f.Run("exportFrame", sized).body.contains("hint"));
    CHECK_FALSE(f.Run("exportFrame", dots).body.contains("hint"));
    json wide = probe;
    wide["width"] = 4096; // 2 x 3.2 pixels
    CHECK_FALSE(f.Run("exportFrame", wide).body.contains("hint"));

    auto red = [](int r, int g, int b) { return r > 100 && g < 40 && b < 40; };
    Model* grid = f.ctx.AllModels["Grid"];
    REQUIRE(grid != nullptr);
    // pointSize sizes the circle pixel styles (drawn in world units) in
    // pixels too, in 3D as in 2D: about as many pixels as a square light.
    for (const json& view : { json::object(), json{ { "yaw", 35 }, { "pitch", 20 } } }) {
        std::map<int, int> litPixels;
        for (Model::PIXEL_STYLE style : { Model::PIXEL_STYLE::PIXEL_STYLE_SQUARE, Model::PIXEL_STYLE::PIXEL_STYLE_SOLID_CIRCLE }) {
            grid->SetPixelStyle(style);
            json args = at;
            args["showOff"] = false;
            args["pointSize"] = 6;
            args["width"] = 300;
            args["renderer"] = "gpu";
            args.update(view);
            auto res = f.Run("exportFrame", args);
            REQUIRE(res.code == 200);
            litPixels[(int)style] = std::get<2>(Centroid(Decode(res.body), red));
        }
        INFO(view.dump());
        const int square = litPixels[(int)Model::PIXEL_STYLE::PIXEL_STYLE_SQUARE];
        const int circle = litPixels[(int)Model::PIXEL_STYLE::PIXEL_STYLE_SOLID_CIRCLE];
        REQUIRE(square > 0);
        CHECK(circle > square / 3);
        CHECK(circle < square * 3);
    }
    grid->SetPixelStyle(Model::PIXEL_STYLE::PIXEL_STYLE_SQUARE);

    for (const json& view : { json::object(), json{ { "yaw", 35 }, { "pitch", 20 } }, json{ { "yaw", 35 }, { "pitch", 20 }, { "projection", "orthographic" } },
                              json{ { "viewFrom", "front" } }, json{ { "viewFrom", "back" } } }) {
        json args = at;
        args["showOff"] = false;
        args["pointSize"] = 6;
        args["width"] = 300;
        args.update(view);
        json g = args, c = args;
        g["renderer"] = "gpu";
        c["renderer"] = "cpu";
        auto gpu = f.Run("exportFrame", g);
        auto cpu = f.Run("exportFrame", c);
        INFO(view.dump() << " " << gpu.body.dump().substr(0, 300));
        REQUIRE(gpu.code == 200);
        REQUIRE(cpu.code == 200);
        // The framing and the boxes come from the lights' positions either way.
        REQUIRE(gpu.body["width"] == cpu.body["width"]);
        REQUIRE(gpu.body["height"] == cpu.body["height"]);
        REQUIRE(gpu.body["models"] == cpu.body["models"]);
        const auto [gx, gy, gn] = Centroid(Decode(gpu.body), red);
        const auto [cx, cy, cn] = Centroid(Decode(cpu.body), red);
        REQUIRE(gn > 0);
        REQUIRE(cn > 0);
        CHECK(std::abs(gx - cx) <= 1.5);
        CHECK(std::abs(gy - cy) <= 1.5);
    }

    // A layout picture: the model in its own colour.
    auto layout = f.Run("exportLayoutImage", { { "model", "Grid" }, { "renderer", "gpu" }, { "pointSize", 4 } });
    REQUIRE(layout.code == 200);
    const json box = Box(layout.body, "Grid");
    const std::string hex = box["colour"];
    const int cr = std::strtol(hex.substr(1, 2).c_str(), nullptr, 16), cg = std::strtol(hex.substr(3, 2).c_str(), nullptr, 16),
              cb = std::strtol(hex.substr(5, 2).c_str(), nullptr, 16);
    CHECK(Count(Decode(layout.body), [&](int r, int g, int b) { return std::abs(r - cr) < 8 && std::abs(g - cg) < 8 && std::abs(b - cb) < 8; }) > 0);
}

TEST_CASE("Render: default dot size follows the lights' spacing, not their bounding box", "[automation][render]") {
    using Pts = std::vector<std::pair<float, float>>;
    // A "^" roofline: 50 lights over two 285 pixel slopes, about 11.6 pixels
    // apart, in a 448x176 box. The box's area would suggest ~40 pixels.
    Pts roof;
    for (int i = 0; i < 50; ++i) {
        const float t = i / 49.0f;
        roof.emplace_back(448.0f * t, t < 0.5f ? 176.0f * (1.0f - 2.0f * t) : 176.0f * (2.0f * t - 1.0f));
    }
    CHECK(LayoutDotDiameter(roof) == 8);

    // Icicles on a roof pitch: drops 9 pixels apart stepping down a slope,
    // each 6 lights 2 pixels apart.
    Pts icicles;
    for (int d = 0; d < 25; ++d) {
        for (int k = 0; k < 6; ++k) icicles.emplace_back(9.0f * d, 7.0f * d + 2.0f * k);
    }
    CHECK(LayoutDotDiameter(icicles) == 1);

    // An even grid is sized as before: 10 pixels apart gives 7.
    Pts grid;
    for (int y = 0; y < 20; ++y) {
        for (int x = 0; x < 20; ++x) grid.emplace_back(10.0f * x, 10.0f * y);
    }
    CHECK(LayoutDotDiameter(grid) == 7);
    Pts doubled = grid; // several lights on one spot aren't spacing
    doubled.insert(doubled.end(), grid.begin(), grid.end());
    CHECK(LayoutDotDiameter(doubled) == 7);

    // Sparse props are capped; nothing to measure gives a single pixel.
    CHECK(LayoutDotDiameter({ { 0.0f, 0.0f }, { 500.0f, 300.0f } }) == 12);
    CHECK(LayoutDotDiameter({ { 5.0f, 5.0f } }) == 1);
    CHECK(LayoutDotDiameter({ { 5.0f, 5.0f }, { 5.0f, 5.0f } }) == 1);
    CHECK(LayoutDotDiameter({}) == 1);

    // A big dense prop, and a cluster with one far-off light, stay quick.
    Pts dense;
    for (int y = 0; y < 400; ++y) {
        for (int x = 0; x < 400; ++x) dense.emplace_back(x * 1.5f, y * 1.5f);
    }
    Pts cluster;
    for (int i = 0; i < 100000; ++i) cluster.emplace_back(std::fmod(i * 0.618f, 3.0f), std::fmod(i * 0.414f, 3.0f));
    cluster.emplace_back(4000.0f, 4000.0f);
    const auto t0 = std::chrono::steady_clock::now();
    CHECK(LayoutDotDiameter(dense) == 1);
    CHECK(LayoutDotDiameter(cluster) == 1);
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(2));
}

TEST_CASE("Render: drawing work is bounded, not just the output size", "[automation][render]") {
    TempDir dir;
    FixFileReset reset;
    dir.Write("xlights_networks.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb version=\"2\"/>\n");
    dir.Write("xlights_rgbeffects.xml",
              "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb>\n<models>\n"
              "<model name=\"Big\" LayoutGroup=\"Default\" DisplayAs=\"Matrix\" StartChannel=\"1\" NumStrings=\"200\" NodesPerString=\"200\" StrandsPerString=\"1\" "
              "WorldPosX=\"0\" WorldPosY=\"0\" WorldPosZ=\"0\"/>\n</models>\n<modelGroups/>\n</xrgb>\n");
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(dir.path.string()));
    TestHost host(ctx);
    ctx.GetSeqData().init(120000, 100, 50);
    auto run = [&](const json& args) {
        auto r = RunSeqAutomation(host, "exportClip", args);
        REQUIRE(r);
        INFO(r->body.dump().substr(0, 300));
        return r->code;
    };
    // 16 pixels wide is under the output cap at any length, but each frame draws 40,000 dots.
    CHECK(run({ { "start", 0 }, { "end", 60000 }, { "format", "mp4" }, { "fps", 60 }, { "width", 16 }, { "pointSize", 8 } }) == 400);
    // The same picture as a sheet of 64 frames is within the work cap.
    CHECK(run({ { "start", 0 }, { "end", 4000 }, { "frames", 64 }, { "width", 320 } }) == 200);
}

TEST_CASE("Render: reply text survives names that aren't UTF-8", "[automation]") {
    const nlohmann::json j = { { "label", std::string("caf\xe9") } }; // CP1252
    std::string text;
    REQUIRE_NOTHROW(text = AutomationJsonText(j));
    CHECK(text.find("caf") != std::string::npos);
}

TEST_CASE("Render: a view object changes nothing about what is rendered", "[automation][render][layout]") {
    RenderFixture f;
    f.InitData();
    REQUIRE(f.Run("getRenderStatus").body["msg"] == "Everything is rendered.");
    REQUIRE(f.Run("addViewObject", { { "type", "Gridlines" }, { "name", "Ground" } }).code == 200);
    REQUIRE(f.Run("setLayoutAttributes", { { "changes", json::array({ { { "name", "Ground" }, { "attributes", { { "GridLineSpacing", 30 } } } } }) } }).code == 200);
    auto status = f.Run("getRenderStatus");
    INFO(status.body.dump());
    CHECK(status.body["idle"] == true);
    CHECK(status.body["msg"] == "Everything is rendered.");
}

TEST_CASE("Render: status doesn't say all is rendered after a layout edit", "[automation][render][layout]") {
    RenderFixture f;
    f.InitData();
    // How the lights look in the previews only, not a model.
    REQUIRE(f.Run("setLayoutSettings", { { "backgroundBrightness", 60 } }).code == 200);
    CHECK_FALSE(f.Run("getRenderStatus").body.contains("layoutChanged"));

    REQUIRE(f.Run("setGroup", { { "name", "All" }, { "removeMembers", json::array({ "Line" }) } }).code == 200);
    auto status = f.Run("getRenderStatus");
    INFO(status.body.dump());
    CHECK(status.body["idle"] == true);
    CHECK(status.body["layoutChanged"] == true);
    CHECK(status.body["msg"] != "Everything is rendered.");

    f.host.lastRenderIncomplete = true;
    status = f.Run("getRenderStatus");
    CHECK(status.body["incomplete"] == true);
    CHECK(status.body["layoutChanged"] == true);
}

TEST_CASE("Render: pictures and pixels don't say rendered after a layout edit", "[automation][render][layout]") {
    RenderFixture f;
    f.InitData();
    auto rendered = [&](const char* cmd, const json& args) {
        auto r = f.Run(cmd, args);
        INFO(cmd << " " << r.body.dump().substr(0, 500));
        REQUIRE(r.code == 200);
        return r.body["rendered"].get<bool>();
    };
    const json frame = { { "time", 0 }, { "preview", "All Models" }, { "width", 64 }, { "renderer", "cpu" } };
    const json clip = { { "start", 0 }, { "end", 1000 }, { "frames", 2 }, { "preview", "All Models" }, { "width", 64 }, { "renderer", "cpu" } };
    const json pixels = { { "model", "Line" }, { "time", 0 } };
    CHECK(rendered("exportFrame", frame));
    CHECK(rendered("exportClip", clip));
    CHECK(rendered("getModelPixels", pixels));

    REQUIRE(f.Run("setGroup", { { "name", "All" }, { "removeMembers", json::array({ "Line" }) } }).code == 200);
    CHECK_FALSE(rendered("exportFrame", frame));
    CHECK_FALSE(rendered("exportClip", clip));
    CHECK_FALSE(rendered("getModelPixels", pixels));
}

TEST_CASE("Render: undoing a layout edit makes the frames older than the layout", "[automation][render][layout]") {
    RenderFixture f;
    f.InitData();
    SequenceData& sd = f.ctx.GetSeqData();
    REQUIRE(f.Run("setGroup", { { "name", "All" }, { "removeMembers", json::array({ "Line" }) } }).code == 200);
    CHECK(sd.LayoutIsNewer());
    sd.SetLayoutIsNewer(false); // rendered with the edit
    REQUIRE(f.host.UndoLayout());
    CHECK(sd.LayoutIsNewer());
}

TEST_CASE("Render: only layout edits that can change the frames make them older", "[automation][render][layout]") {
    RenderFixture f;
    f.InitData();
    SequenceData& sd = f.ctx.GetSeqData();
    auto set = [&](const json& attributes) {
        auto r = f.Run("setLayoutAttributes", { { "changes", json::array({ { { "name", "Grid" }, { "attributes", attributes } } }) } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
    };
    set({ { "Description", "by the door" }, { "TagColour", "#ff0000" }, { "PixelSize", 4 } });
    CHECK_FALSE(sd.LayoutIsNewer());
    set({ { "Description", "by the tree" }, { "StartSide", "T" } });
    CHECK(sd.LayoutIsNewer());

    // Faces and states count once an effect can show them.
    const json face = { { "model", "Grid" }, { "name", "F" }, { "type", "NodeRange" }, { "nodes", { { "FaceOutline", "1-3" } } } };
    const json state = { { "model", "Grid" }, { "name", "S" }, { "type", "NodeRange" }, { "states", json::array({ { { "name", "on" }, { "nodes", "1" } } }) } };
    sd.SetLayoutIsNewer(false);
    REQUIRE(f.Run("setFace", face).code == 200);
    REQUIRE(f.Run("setState", state).code == 200);
    f.Seed("Line", 0, "Faces", 0, 1000, "E_CHOICE_Faces_FaceDefinition=F");
    REQUIRE(f.Run("deleteFace", { { "model", "Grid" }, { "name", "F" } }).code == 200);
    CHECK_FALSE(sd.LayoutIsNewer());
    // Another name than the effect asks for: it shows the model's first then.
    f.Seed("Grid", 0, "Faces", 0, 1000, "E_CHOICE_Faces_FaceDefinition=Other");
    REQUIRE(f.Run("setFace", face).code == 200);
    CHECK(sd.LayoutIsNewer());
}

TEST_CASE("Render: a face used through a group counts", "[automation][render][layout]") {
    RenderFixture f;
    f.InitData();
    f.AddModelRow("All");
    f.Seed("All", 0, "Faces", 0, 1000, "E_CHOICE_Faces_FaceDefinition=F");
    REQUIRE(f.Run("setFace", { { "model", "Grid" }, { "name", "F" }, { "type", "NodeRange" }, { "nodes", { { "FaceOutline", "1-3" } } } }).code == 200);
    CHECK(f.ctx.GetSeqData().LayoutIsNewer());
}

TEST_CASE("Render: a face shown by a Duplicate counts", "[automation][render][layout]") {
    RenderFixture f;
    f.InitData();
    // Line's Faces effect drawn on Grid, with Grid's faces.
    f.Seed("Line", 0, "Faces", 0, 1000, "E_CHOICE_Faces_FaceDefinition=F");
    f.Seed("Grid", 0, "Duplicate", 0, 1000, "E_CHOICE_Duplicate_Model=Line,E_SPINCTRL_Duplicate_Layer=1");
    REQUIRE(f.Run("setFace", { { "model", "Grid" }, { "name", "F" }, { "type", "NodeRange" }, { "nodes", { { "FaceOutline", "1-3" } } } }).code == 200);
    CHECK(f.ctx.GetSeqData().LayoutIsNewer());
}
