// Layout pictures (LayoutRasterizer): how the picture is framed around the
// lights.

#include <algorithm>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <glm/glm.hpp>

#include "models/CustomModel.h"
#include "render/LayoutAlign.h"
#include "render/LayoutRaster.h"
#include "render/SequenceData.h"
#include "render/ViewpointMgr.h"
#include "support/TempDir.h"
#include "utils/xlImage.h"
#include "test_dmx2_support.h"

using namespace dmx2;

TEST_CASE("A flat row of lights fills the picture's width", "[render][layoutraster]") {
    // 50 lights in a 1000 wide horizontal line: a thin picture, not one
    // squashed to a dot.
    dmx2::Show show;
    show.Add("<model name=\"L\" DisplayAs=\"Single Line\" StartChannel=\"1\" StringType=\"RGB Nodes\" parm1=\"1\" parm2=\"50\" parm3=\"1\" "
             "X1=\"0\" Y1=\"0\" Z1=\"0\" X2=\"1000\" Y2=\"0\" Z2=\"0\" WorldPosX=\"0\" WorldPosY=\"100\" WorldPosZ=\"0\" LayoutGroup=\"Default\"/>");
    SequenceData data;
    data.init(160, 10, 50);
    for (unsigned c = 0; c < 150; c += 3) {
        data[5][c] = 255;
    }
    for (bool orbit : { false, true }) {
        INFO("orbit " << orbit);
        LayoutRasterOptions o;
        o.models = { "L" };
        o.orbit = orbit;
        o.width = 400;
        o.pointSize = 4;
        o.renderer = LayoutRasterRenderer::Cpu;
        LayoutRasterizer r(show.mm, o);
        REQUIRE(r.Error().empty());
        std::vector<LayoutRasterModel> infos;
        xlImage img = r.Draw(&data, 5, &infos);
        REQUIRE(infos.size() == 1);
        CHECK(infos[0].w > 300);
        CHECK(r.Height() < 100);
        CHECK(infos[0].lit == 50);
        int red = 0;
        const uint8_t* p = img.GetData();
        for (int i = 0; i < img.GetWidth() * img.GetHeight(); ++i) {
            red += p[i * 4] > 100 ? 1 : 0;
        }
        // every light shows as its own dot
        CHECK(red >= 50 * 4);
    }
}

namespace {

// A 4-cell RGB bar, 400 x 60 x 60, its dimmer before the cells; `attrs`
// replace the defaults of the same name.
std::string Bar(const std::string& name, int x, int start, std::map<std::string, std::string> attrs = {}) {
    std::map<std::string, std::string> a = { { "LightBarColumns", "4" }, { "LightBarCellChannels", "RGB" }, { "LightBarChannelsBefore", "D" },
                                             { "DmxBeamWidth", "10" }, { "DmxBeamLength", "1.5" }, { "ScaleX", "400" }, { "ScaleY", "60" }, { "ScaleZ", "60" },
                                             { "WorldPosX", std::to_string(x) }, { "WorldPosY", "100" }, { "WorldPosZ", "0" } };
    for (const auto& [k, v] : attrs) {
        a[k] = v;
    }
    std::string xml = "<model name=\"" + name + "\" DisplayAs=\"DmxLightBar\" StartChannel=\"" + std::to_string(start) + "\" StringType=\"Single Color White\" LayoutGroup=\"Default\"";
    for (const auto& [k, v] : a) {
        xml += " " + k + "=\"" + v + "\"";
    }
    return xml + "/>";
}

struct Extent {
    glm::vec3 lo{ 1e30f }, hi{ -1e30f };
    explicit Extent(const Model* m) {
        std::vector<glm::vec3> pts;
        m->GetPreviewExtent(pts);
        REQUIRE_FALSE(pts.empty());
        for (const glm::vec3& p : pts) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
    }
};

} // namespace

TEST_CASE("A DMX model's 3D extent takes in its body and its beams", "[render][layoutraster][dmx]") {
    Show show;
    // A 400 x 60 x 60 bar at (0, 100, 0), beams 1.5 x its long side out of
    // the front.
    Model* bar = show.Add(Bar("A", 0, 1));
    bar->GetModelScreenLocation().PrepareToDraw(true, false);
    {
        Extent e(bar);
        CHECK(e.lo.x <= -200.0f + 0.5f);
        CHECK(e.hi.x >= 200.0f - 0.5f);
        CHECK(e.lo.y <= 70.0f + 0.5f);
        CHECK(e.hi.y >= 130.0f - 0.5f);
        CHECK(e.lo.z <= -30.0f + 0.5f); // its back
        CHECK(e.hi.z >= 600.0f - 1.0f); // the beams' far end
        CHECK(e.hi.z < 700.0f);
    }
    // Tilting 180 degrees: the beams can point straight up or down.
    Model* tilt = show.Add(Bar("T", 0, 101, { { "LightBarChannelsBefore", "DT" }, { "LightBarTiltRange", "180" } }));
    tilt->GetModelScreenLocation().PrepareToDraw(true, false);
    {
        Extent e(tilt);
        CHECK(e.hi.y >= 100.0f + 600.0f - 1.0f);
        CHECK(e.lo.y <= 100.0f - 600.0f + 1.0f);
        CHECK(e.hi.z >= 600.0f - 1.0f);
    }
    // No beam: just the box.
    Model* dark = show.Add(Bar("N", 0, 201, { { "DmxBeamLength", "0" } }));
    dark->GetModelScreenLocation().PrepareToDraw(true, false);
    {
        Extent e(dark);
        CHECK(e.hi.z <= 30.0f + 0.5f);
    }
    // A moving head's beam can point anywhere.
    Model* mh = show.Add(Dmx("DmxMovingHead", "DmxChannelCount=\"8\" DmxPanChannel=\"1\" DmxTiltChannel=\"3\" DmxRedChannel=\"5\" DmxGreenChannel=\"6\" DmxBlueChannel=\"7\" "
                                              "DmxBeamLength=\"4\" ScaleX=\"100\" ScaleY=\"100\" ScaleZ=\"100\" WorldPosX=\"0\" WorldPosY=\"0\" WorldPosZ=\"0\""));
    mh->GetModelScreenLocation().PrepareToDraw(true, false);
    {
        Extent e(mh);
        for (int axis = 0; axis < 3; ++axis) {
            INFO("axis " << axis);
            CHECK(e.lo[axis] <= -200.0f + 1.0f);
            CHECK(e.hi[axis] >= 200.0f - 1.0f);
        }
    }
    // Models with nothing beyond their lights add nothing.
    Model* line = show.Add("<model name=\"L\" DisplayAs=\"Single Line\" StartChannel=\"1\" StringType=\"RGB Nodes\" parm1=\"1\" parm2=\"5\" parm3=\"1\" "
                           "X1=\"0\" Y1=\"0\" Z1=\"0\" X2=\"100\" Y2=\"0\" Z2=\"0\" LayoutGroup=\"Default\"/>");
    std::vector<glm::vec3> none;
    line->GetPreviewExtent(none);
    CHECK(none.empty());
}

TEST_CASE("Pictures make room for a background picture only when it is drawn", "[render][layoutraster]") {
    TempDir dir;
    std::vector<uint8_t> png;
    REQUIRE(xlImage(4, 2).SaveAsPNG(png));
    Show show;
    auto* m = dynamic_cast<CustomModel*>(show.Add("<model name=\"C\" DisplayAs=\"Custom\" StartChannel=\"1\" CustomWidth=\"2\" CustomHeight=\"2\" CustomModel=\"1,2;3,4\" "
                                                  "ScaleX=\"100\" ScaleY=\"100\" ScaleZ=\"100\" WorldPosX=\"0\" WorldPosY=\"0\" WorldPosZ=\"0\" LayoutGroup=\"Default\"/>"));
    REQUIRE(m != nullptr);
    m->SetCustomBkgScale(400);
    const bool orbit = GENERATE(false, true);
    INFO("orbit " << orbit);
    auto lightsWidth = [&](LayoutRasterRenderer renderer) {
        LayoutRasterOptions o;
        o.models = { "C" };
        o.orbit = orbit;
        o.width = 400;
        o.height = 400;
        o.renderer = renderer;
        LayoutRasterizer r(show.mm, o);
        if (r.GpuMissing()) {
            return -1;
        }
        REQUIRE(r.Error().empty());
        std::vector<LayoutRasterModel> infos;
        r.Draw(nullptr, -1, &infos);
        REQUIRE(infos.size() == 1);
        return infos[0].w;
    };
    const int without = lightsWidth(LayoutRasterRenderer::Cpu);
    CHECK(without > 200);
    m->SetCustomBackground(dir.Write("bkg.png", std::string(png.begin(), png.end())));
    CHECK(std::abs(lightsWidth(LayoutRasterRenderer::Cpu) - without) <= 1);
    if (const int gpu = lightsWidth(LayoutRasterRenderer::Gpu); gpu >= 0) {
        CHECK(gpu < without / 2);
    }
}

TEST_CASE("A picture of a whole preview leaves out inactive models", "[render][layoutraster]") {
    Show show;
    auto line = [&](const std::string& name, int x) {
        return show.Add("<model name=\"" + name + "\" DisplayAs=\"Single Line\" StartChannel=\"1\" StringType=\"RGB Nodes\" parm1=\"1\" parm2=\"5\" parm3=\"1\" "
                        "X2=\"100\" Y2=\"0\" Z2=\"0\" WorldPosX=\"" + std::to_string(x) + "\" WorldPosY=\"0\" WorldPosZ=\"0\" LayoutGroup=\"Default\"/>");
    };
    line("Near", 0);
    Model* far = line("Far", 5000);
    auto boxes = [&](std::vector<std::string> names) {
        LayoutRasterOptions o;
        o.models = std::move(names);
        o.width = 400;
        o.renderer = LayoutRasterRenderer::Cpu;
        LayoutRasterizer r(show.mm, o);
        REQUIRE(r.Error().empty());
        std::vector<LayoutRasterModel> infos;
        r.Draw(nullptr, -1, &infos);
        return infos;
    };
    REQUIRE(boxes({}).size() == 2);
    far->SetActive(false);
    const auto whole = boxes({});
    REQUIRE(whole.size() == 1);
    CHECK(whole[0].name == "Near");
    CHECK(whole[0].w > 300);
    // asked for by name, it shows
    CHECK(boxes({ "Far" }).size() == 1);
}

TEST_CASE("3D pictures keep every light bar's beams in view", "[render][layoutraster][dmx][gpu]") {
    // Two bars side by side, A's cells red and B's blue: the picture frames
    // both bars' beams, and the second model drawn (one after the other in
    // the same additive pass) gets its beams too. From the front the two are
    // at the same depth, so they draw in list order.
    Show show;
    show.Add(Bar("A", 0, 1));
    show.Add(Bar("B", 2500, 21));
    SequenceData data;
    data.init(64, 10, 50);
    const int b0 = (int)show.mm["B"]->GetFirstChannel();
    for (unsigned f = 0; f < 10; ++f) {
        data[f][0] = 255;
        data[f][b0] = 255;
        for (int c = 0; c < 4; ++c) {
            data[f][1 + 3 * c] = 255;
            data[f][b0 + 1 + 3 * c + 2] = 255;
        }
    }
    for (float yaw : { 40.0f, -40.0f, 0.0f }) {
        INFO("yaw " << yaw);
        LayoutRasterOptions o;
        o.models = { "A", "B" };
        o.orbit = true;
        o.yaw = yaw;
        o.pitch = 30;
        o.width = 400;
        o.renderer = LayoutRasterRenderer::Gpu;
        LayoutRasterizer r(show.mm, o);
        if (r.GpuMissing()) {
            SKIP("No GPU drawing here");
        }
        REQUIRE(r.Error().empty());
        std::vector<LayoutRasterModel> infos;
        xlImage img = r.Draw(&data, 5, &infos);
        REQUIRE(infos.size() == 2);
        // Beam pixels: lit, outside both bars' fronts.
        auto outside = [&](int x, int y) {
            for (const auto& m : infos) {
                if (x >= m.x - 2 && x <= m.x + m.w + 2 && y >= m.y - 2 && y <= m.y + m.h + 2) return false;
            }
            return true;
        };
        int red = 0, blue = 0;
        const uint8_t* p = img.GetData();
        for (int y = 0; y < img.GetHeight(); ++y) {
            for (int x = 0; x < img.GetWidth(); ++x) {
                const uint8_t* q = p + (y * img.GetWidth() + x) * 4;
                if (!outside(x, y)) continue;
                if (q[0] > 20 && q[0] > 2 * q[2]) ++red;
                if (q[2] > 20 && q[2] > 2 * q[0]) ++blue;
            }
        }
        CHECK(red > 100);
        CHECK(blue > 100);
        CHECK(red < 4 * blue);
        CHECK(blue < 4 * red);
    }
}

TEST_CASE("An orthographic camera's picture draws near and far lights the same size", "[render][layoutraster][ortho][gpu]") {
    Show show;
    show.Add(Bar("A", 0, 1));
    SequenceData data;
    data.init(64, 10, 50);
    for (unsigned f = 0; f < 10; ++f) {
        data[f][0] = 255;
        for (int c = 0; c < 4; ++c) {
            data[f][1 + 3 * c] = 255;
        }
    }
    PreviewCamera cam(true);
    cam.SetAngleX(0.0f);
    cam.SetAngleY(0.0f);
    // Width in pixels of the bar's red cells and beams
    auto width = [&](bool ortho, float z) {
        show.mm["A"]->SetDcenterPos(z);
        cam.SetOrthographic(ortho);
        LayoutRasterOptions o;
        o.models = { "A" };
        o.camera = &cam;
        o.width = 640;
        o.renderer = LayoutRasterRenderer::Gpu;
        LayoutRasterizer r(show.mm, o);
        if (r.GpuMissing()) {
            SKIP("No GPU drawing here");
        }
        REQUIRE(r.Error().empty());
        xlImage img = r.Draw(&data, 5, nullptr);
        int lo = 1 << 20;
        int hi = -1;
        const uint8_t* p = img.GetData();
        for (int y = 0; y < img.GetHeight(); ++y) {
            for (int x = 0; x < img.GetWidth(); ++x) {
                const uint8_t* q = p + (y * img.GetWidth() + x) * 4;
                if (q[0] > 60 && q[0] > 2 * q[2]) {
                    lo = std::min(lo, x);
                    hi = std::max(hi, x);
                }
            }
        }
        REQUIRE(hi >= lo);
        return hi - lo + 1;
    };
    const int atPivot = width(true, 0.0f);
    CHECK(atPivot > 40);
    CHECK(std::abs(width(true, -4000.0f) - atPivot) <= 1);
    // Closer than the camera itself, which perspective could not show
    CHECK(std::abs(width(true, 4000.0f) - atPivot) <= 1);
    CHECK(width(false, -4000.0f) * 4 < width(false, 0.0f) * 3);
}

TEST_CASE("Alignment measures the lights: rotation and an arch's height count", "[layoutalign]") {
    Show show;
    Model* line = show.Add("<model name=\"Row\" DisplayAs=\"Matrix\" StartChannel=\"1\" StringType=\"RGB Nodes\" parm1=\"1\" parm2=\"50\" parm3=\"1\" "
                           "ScaleX=\"10\" ScaleY=\"1\" ScaleZ=\"1\" RotateZ=\"90\" WorldPosX=\"100\" WorldPosY=\"400\" WorldPosZ=\"0\" LayoutGroup=\"Default\"/>");
    line->GetModelScreenLocation().PrepareToDraw(true, false);
    auto b = LayoutAlign::BoxOf(*line);
    REQUIRE(b.Valid());
    CHECK(b.hi.y - b.lo.y > 10.0f * (b.hi.x - b.lo.x + 1.0f));
    CHECK(std::abs(b.Center().x - 100.0f) < 10.0f);

    Model* arch = show.Add("<model name=\"Arch\" DisplayAs=\"Arches\" StartChannel=\"200\" StringType=\"RGB Nodes\" parm1=\"1\" parm2=\"50\" parm3=\"1\" "
                           "X2=\"400\" Y2=\"0\" Z2=\"0\" WorldPosX=\"0\" WorldPosY=\"10\" WorldPosZ=\"0\" LayoutGroup=\"Default\"/>");
    arch->GetModelScreenLocation().PrepareToDraw(true, false);
    b = LayoutAlign::BoxOf(*arch);
    CHECK(std::abs(b.lo.y - 10.0f) < 5.0f);
    CHECK(b.hi.y > 100.0f);
}

TEST_CASE("3D pictures frame a light bar's body and beams too", "[render][layoutraster][dmx]") {
    Show show;
    show.Add(Bar("A", 0, 1));
    for (float yaw : { 0.0f, 90.0f }) {
        LayoutRasterOptions o;
        o.models = { "A" };
        o.orbit = true;
        o.yaw = yaw;
        o.width = 400;
        o.renderer = LayoutRasterRenderer::Cpu;
        LayoutRasterizer r(show.mm, o);
        REQUIRE(r.Error().empty());
        std::vector<LayoutRasterModel> infos;
        r.Draw(nullptr, -1, &infos);
        REQUIRE(infos.size() == 1);
        INFO("yaw " << yaw << " " << r.Width() << "x" << r.Height() << " box " << infos[0].x << "," << infos[0].y << " " << infos[0].w << "x" << infos[0].h);
        if (yaw == 0.0f) {
            // From the front the beams come toward the camera and spread
            // wider than the bar: it doesn't fill the picture.
            CHECK(infos[0].w < 300);
        } else {
            // From the side: the bar's 60 deep body and 600 long beams, not
            // its face edge-on (a sliver as tall as pictures go).
            CHECK(r.Height() < 200);
            CHECK(infos[0].w < r.Width() / 4);
        }
    }
}
