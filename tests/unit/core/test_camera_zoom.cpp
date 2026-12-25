/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "render/CameraNavigation.h"
#include "render/ViewpointMgr.h"

using Catch::Matchers::WithinAbs;

namespace {
constexpr float W = 1600.0f;

glm::vec2 OnScreen(PreviewCamera& cam, const glm::vec3& world, float h) {
    const glm::vec4 c = cam.GetProjectionMatrix(W / h) * cam.GetViewMatrix() * glm::vec4(world, 1.0f);
    return { (c.x / c.w + 1.0f) * W / 2.0f, (1.0f - c.y / c.w) * h / 2.0f };
}

// The world point at the pivot's depth that is dx, dy pixels from the centre
glm::vec3 AtPointer(PreviewCamera& cam, float dx, float dy, float h) {
    const float depth = std::fabs(cam.GetDistance() * cam.GetZoom());
    const float unitsPerPixel = depth * 2.0f * std::tan(glm::radians(22.5f)) / h;
    return glm::vec3(glm::inverse(cam.GetViewMatrix()) * glm::vec4(dx * unitsPerPixel, -dy * unitsPerPixel, -depth, 1.0f));
}

glm::vec3 Eye(PreviewCamera& cam) {
    return glm::vec3(glm::inverse(cam.GetViewMatrix()) * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
}

void Clicks(PreviewCamera& cam, int count, float delta, float dx = 0.0f, float dy = 0.0f, float h = 800.0f) {
    for (int i = 0; i < count; i++) {
        cam.ZoomBy(CameraNavigation::ZoomFactor(delta), dx, dy, h);
    }
}
}

TEST_CASE("3D zoom holds what is under the pointer still", "[camera]") {
    const bool ortho = GENERATE(false, true);
    const float zoom = GENERATE(3.0f, 1.0f, 0.2f, 0.1f, 0.02f);
    const float height = GENERATE(500.0f, 1100.0f);
    const float angleX = GENERATE(0.0f, 40.0f, 90.0f, 270.0f);
    const float delta = GENERATE(-0.1f, 0.1f);
    CAPTURE(ortho, zoom, height, angleX, delta);

    PreviewCamera cam(true);
    cam.SetOrthographic(ortho);
    cam.SetZoom(zoom);
    cam.SetAngleX(angleX);
    cam.SetAngleY(35.0f);
    cam.SetAngleZ(15.0f);
    cam.SetPanX(12.0f);

    const glm::vec3 point = AtPointer(cam, 300.0f, -120.0f, height);
    const glm::vec2 before = OnScreen(cam, point, height);
    cam.ZoomBy(CameraNavigation::ZoomFactor(delta), 300.0f, -120.0f, height);
    const glm::vec2 after = OnScreen(cam, point, height);
    // The view matrix's fixed 1 unit offset is some pixels when close and orthographic
    const float slack = ortho ? 0.2f * height / (2000.0f * zoom) + 0.2f : 0.2f;
    CHECK_THAT(after.x, WithinAbs(before.x, slack));
    CHECK_THAT(after.y, WithinAbs(before.y, slack));
}

TEST_CASE("3D zooming in and out does not drift", "[camera]") {
    PreviewCamera cam(true);
    for (int i = 0; i < 300; i++) {
        Clicks(cam, 5, -0.1f, 200.0f, 90.0f);
        Clicks(cam, 5, 0.1f, 200.0f, 90.0f);
    }
    CHECK_THAT(cam.GetZoom(), WithinAbs(1.0, 0.001));
    CHECK_THAT(cam.GetPanX(), WithinAbs(0.0, 0.5));
    CHECK_THAT(cam.GetPanY(), WithinAbs(0.0, 0.5));
    CHECK_THAT(cam.GetPanZ(), WithinAbs(0.0, 0.5));
}

TEST_CASE("3D perspective zoom goes on past the orbit pivot", "[camera]") {
    PreviewCamera cam(true);
    const glm::vec3 start = Eye(cam);
    float last = 0.0f;
    for (int i = 0; i < 150; i++) {
        Clicks(cam, 1, -0.1f);
        const float travelled = glm::length(Eye(cam) - start);
        REQUIRE(travelled > last + 10.0f);
        last = travelled;
    }
    CHECK(last > 4000.0f);

    // Backing out starts at once
    const float zoom = cam.GetZoom();
    Clicks(cam, 1, 0.1f);
    CHECK(cam.GetZoom() > zoom * 1.1f);
}

TEST_CASE("3D zooming in never moves back from a close view", "[camera]") {
    PreviewCamera cam(true);
    cam.SetZoom(0.02f);
    const glm::vec3 start = Eye(cam);
    Clicks(cam, 1, -0.1f);
    CHECK_THAT(cam.GetZoom(), WithinAbs(0.02, 1e-6));
    CHECK_THAT(glm::length(Eye(cam) - start), WithinAbs(4.0, 0.01));
}

TEST_CASE("3D orthographic zoom keeps magnifying", "[camera]") {
    PreviewCamera cam(true);
    cam.SetOrthographic(true);
    Clicks(cam, 50, -0.1f);
    CHECK_THAT(cam.GetZoom(), WithinAbs(std::pow(0.9, 50), 1e-5));
    CHECK_THAT(cam.GetPanZ(), WithinAbs(0.0, 1e-4));

    // Stops where the projection does, so zooming out answers at once
    Clicks(cam, 100, -0.1f);
    CHECK_THAT(cam.GetZoom(), WithinAbs(1.0 / 2000.0, 1e-7));
}

TEST_CASE("3D zooming out is limited", "[camera]") {
    PreviewCamera cam(true);
    Clicks(cam, 200, 0.1f, 300.0f, 100.0f);
    CHECK_THAT(cam.GetZoom(), WithinAbs(50.0, 1e-3));
    const float pan = cam.GetPanX();
    Clicks(cam, 1, 0.1f, 300.0f, 100.0f);
    CHECK_THAT(cam.GetPanX(), WithinAbs(pan, 1e-3));
}

TEST_CASE("3D zooming in from a close view picks up speed", "[camera]") {
    PreviewCamera cam(true);
    cam.SetZoom(0.007f); // as framing a small model leaves it
    float last = 0.0f;
    for (int i = 0; i < 20; i++) {
        const glm::vec3 before = Eye(cam);
        Clicks(cam, 1, -0.1f);
        const float step = glm::length(Eye(cam) - before);
        CAPTURE(i, step);
        REQUIRE(step > last * 0.99f);
        // Never more than a share of what the camera could have been framing
        REQUIRE(step < std::max(last, 1.4f) * 1.3f);
        last = step;
    }
    CHECK_THAT(last, WithinAbs(20.0, 0.1));
}

TEST_CASE("3D nudging in and out from a close view stays there", "[camera]") {
    PreviewCamera cam(true);
    cam.SetZoom(0.007f);
    const glm::vec3 start = Eye(cam);
    for (int i = 0; i < 50; i++) {
        Clicks(cam, 1, -0.1f);
        Clicks(cam, 1, 0.1f);
    }
    CHECK(cam.GetZoom() < 0.008f);
    CHECK(glm::length(Eye(cam) - start) < 3.0f);
}

TEST_CASE("Resetting the zoom undoes zooming but not panning", "[camera]") {
    PreviewCamera cam(true);
    cam.SetPanX(40.0f);
    Clicks(cam, 40, -0.1f, 250.0f, -80.0f);
    cam.PanBy(5.0f, 6.0f, 7.0f);
    cam.SetAngleY(120.0f);
    Clicks(cam, 10, -0.1f);
    Clicks(cam, 5, 0.1f, -100.0f, 30.0f);
    REQUIRE(glm::length(glm::vec3(cam.GetPanX() - 45.0f, cam.GetPanY() - 6.0f, cam.GetPanZ() - 7.0f)) > 100.0f);
    PreviewCamera copy(true);
    copy = cam;

    for (PreviewCamera* c : { &cam, &copy }) {
        c->ResetZoom();
        CHECK_THAT(c->GetZoom(), WithinAbs(1.0, 1e-6));
        CHECK_THAT(c->GetPanX(), WithinAbs(45.0, 0.01));
        CHECK_THAT(c->GetPanY(), WithinAbs(6.0, 0.01));
        CHECK_THAT(c->GetPanZ(), WithinAbs(7.0, 0.01));
    }
}

TEST_CASE("Resetting the zoom keeps a view that was placed after zooming", "[camera]") {
    PreviewCamera cam(true);
    Clicks(cam, 40, -0.1f, 250.0f, -80.0f);

    SECTION("placed by setting the pan") {
        cam.SetPanX(1.0f);
        cam.SetPanY(2.0f);
        cam.SetPanZ(3.0f);
        cam.ResetZoom();
        CHECK(cam.GetPanX() == 1.0f);
        CHECK(cam.GetPanY() == 2.0f);
        CHECK(cam.GetPanZ() == 3.0f);
    }
    SECTION("loaded from a viewpoint") {
        ViewpointMgr mgr;
        mgr.AddCamera("close", &cam, true);
        PreviewCamera loaded(true);
        loaded = *mgr.GetCamera3D(0);
        loaded.ResetZoom();
        CHECK(loaded.GetPanX() == cam.GetPanX());
        CHECK(loaded.GetPanZ() == cam.GetPanZ());
    }
}

namespace {
// Where the 2D views' matrix puts a point, in pixels from the bottom left. scaled is the
// point times the window's fit scale, plus the centring of the side that has room.
glm::vec2 OnScreen2D(const PreviewCamera& cam, const glm::vec2& scaled) {
    return { cam.GetZoom() * (scaled.x + cam.GetPanX()) - cam.GetZoomCorrX(),
             cam.GetZoom() * (scaled.y + cam.GetPanY()) - cam.GetZoomCorrY() };
}

glm::vec2 Under2D(const PreviewCamera& cam, const glm::vec2& screen) {
    return { (screen.x + cam.GetZoomCorrX()) / cam.GetZoom() - cam.GetPanX(),
             (screen.y + cam.GetZoomCorrY()) / cam.GetZoom() - cam.GetPanY() };
}
}

TEST_CASE("2D zoom holds what is under the pointer still", "[camera]") {
    const float factor = GENERATE(0.9f, 1.0f / 0.9f, 0.5f);
    const float dx = GENERATE(0.0f, 300.0f);
    // A saved viewpoint's correction may be missing, or for a window of another size
    const float corr = GENERATE(0.0f, 170.0f);
    CAPTURE(factor, dx, corr);

    PreviewCamera cam(false);
    cam.SetZoom(2.5f);
    cam.SetPanX(20.0f);
    cam.SetPanY(-35.0f);
    cam.SetZoomCorrX(corr);
    cam.SetZoomCorrY(corr);

    const glm::vec2 pointer(600.0f + dx, 400.0f - 90.0f);
    const glm::vec2 point = Under2D(cam, pointer);
    cam.SetWindow2D(1200.0f, 800.0f, 0.0f, 0.0f, false); // the first size is taken as it is
    cam.ZoomBy2D(factor, dx, 90.0f);
    CHECK_THAT(cam.GetZoom(), WithinAbs(2.5 / factor, 1e-4));
    CHECK_THAT(OnScreen2D(cam, point).x, WithinAbs(pointer.x, 0.02));
    CHECK_THAT(OnScreen2D(cam, point).y, WithinAbs(pointer.y, 0.02));
}

TEST_CASE("2D zoom undoes itself, resets and is limited", "[camera]") {
    PreviewCamera cam(false);
    cam.SetWindow2D(1200.0f, 800.0f, 0.0f, 0.0f, false);
    auto clicks = [&cam](int count, float delta) {
        for (int i = 0; i < count; i++) {
            cam.ZoomBy2D(CameraNavigation::ZoomFactor(delta), 200.0f, 50.0f);
        }
    };
    clicks(20, -0.1f);
    CHECK(cam.GetZoom() > 5.0f);
    clicks(20, 0.1f);
    CHECK_THAT(cam.GetZoom(), WithinAbs(1.0, 1e-4));
    CHECK_THAT(cam.GetPanX(), WithinAbs(0.0, 0.05));

    clicks(10, -0.1f);
    cam.PanBy(12.0f, 0.0f, 0.0f);
    cam.ResetZoom();
    CHECK_THAT(cam.GetZoom(), WithinAbs(1.0, 1e-6));
    CHECK_THAT(cam.GetPanX(), WithinAbs(12.0, 0.05));
    CHECK(cam.GetZoomCorrX() == 0.0f);

    clicks(200, 0.1f);
    CHECK_THAT(cam.GetZoom(), WithinAbs(0.1, 1e-6));
}

namespace {
constexpr float VIRTUAL_W = 1920.0f;
constexpr float VIRTUAL_H = 1080.0f;

// Where the previews put a point of the layout: fitted into the window and centred there
glm::vec2 LayoutOnScreen(const PreviewCamera& cam, const glm::vec2& at, float w, float h, const glm::vec2& layout = { VIRTUAL_W, VIRTUAL_H }) {
    const float fit = std::min(w / layout.x, h / layout.y);
    return OnScreen2D(cam, at * fit + (glm::vec2(w, h) - layout * fit) * 0.5f);
}
}

TEST_CASE("A 2D view keeps its centre when the window changes size", "[camera]") {
    // Taller, wider and other limiting sides than the window it starts in
    const glm::vec2 size = GENERATE(glm::vec2(1600.0f, 700.0f), glm::vec2(1000.0f, 300.0f), glm::vec2(500.0f, 1400.0f), glm::vec2(3840.0f, 2160.0f));
    const float corr = GENERATE(0.0f, 1.0f); // as a fraction of the centring value
    CAPTURE(size.x, size.y, corr);

    PreviewCamera cam(false);
    cam.SetWindow2D(1000.0f, 700.0f, VIRTUAL_W, VIRTUAL_H, false);
    cam.SetZoom(4.0f);
    cam.SetZoomCorrX(1500.0f * corr);
    cam.SetZoomCorrY(1050.0f * corr);
    cam.SetPanX(-60.0f);
    cam.SetPanY(25.0f);

    // The layout point in the middle, from two others as the view is linear
    const glm::vec2 a = LayoutOnScreen(cam, { 0.0f, 0.0f }, 1000.0f, 700.0f);
    const glm::vec2 b = LayoutOnScreen(cam, { 1000.0f, 1000.0f }, 1000.0f, 700.0f);
    const glm::vec2 middle = (glm::vec2(500.0f, 350.0f) - a) / (b - a) * 1000.0f;

    cam.SetWindow2D(size.x, size.y, VIRTUAL_W, VIRTUAL_H, false);
    CHECK(cam.GetZoom() == 4.0f);
    CHECK_THAT(LayoutOnScreen(cam, middle, size.x, size.y).x, WithinAbs(size.x * 0.5, 0.05));
    CHECK_THAT(LayoutOnScreen(cam, middle, size.x, size.y).y, WithinAbs(size.y * 0.5, 0.05));
}

TEST_CASE("2D zoom out after widening the window leaves the layout centred", "[camera]") {
    PreviewCamera cam(false);
    cam.SetWindow2D(1000.0f, 800.0f, VIRTUAL_W, VIRTUAL_H, false);
    cam.ZoomBy2D(0.25f, 0.0f, 0.0f);
    cam.SetWindow2D(1600.0f, 800.0f, VIRTUAL_W, VIRTUAL_H, false);
    cam.ZoomBy2D(4.0f, 0.0f, 0.0f);
    CHECK_THAT(cam.GetZoom(), WithinAbs(1.0, 1e-5));
    CHECK_THAT(LayoutOnScreen(cam, { VIRTUAL_W / 2, VIRTUAL_H / 2 }, 1600.0f, 800.0f).x, WithinAbs(800.0, 0.05));
    CHECK_THAT(LayoutOnScreen(cam, { VIRTUAL_W / 2, VIRTUAL_H / 2 }, 1600.0f, 800.0f).y, WithinAbs(400.0, 0.05));
}

TEST_CASE("Resetting a 2D zoom after a resize keeps the pan", "[camera]") {
    PreviewCamera cam(false);
    cam.SetWindow2D(1920.0f, 1080.0f, VIRTUAL_W, VIRTUAL_H, false);
    cam.PanBy(30.0f, 0.0f, 0.0f);
    cam.ZoomBy2D(0.25f, 300.0f, 100.0f);
    cam.SetWindow2D(960.0f, 540.0f, VIRTUAL_W, VIRTUAL_H, false);
    cam.ResetZoom();
    CHECK_THAT(cam.GetPanX(), WithinAbs(15.0, 0.01));
    CHECK_THAT(cam.GetPanY(), WithinAbs(0.0, 0.01));
}

TEST_CASE("A loaded 2D viewpoint keeps its centre once it has been drawn", "[camera]") {
    pugi::xml_document doc;
    REQUIRE(doc.load_string("<Viewpoints><Camera name=\"v\" is_3d=\"0\" zoom=\"4\" panx=\"-60\" pany=\"25\" zoom_corrx=\"1500\" zoom_corry=\"1050\"/></Viewpoints>"));
    ViewpointMgr mgr;
    mgr.Load(doc.child("Viewpoints"));
    REQUIRE(mgr.GetNum2DCameras() == 1);
    PreviewCamera cam(false);
    cam = *mgr.GetCamera2D(0);

    cam.SetWindow2D(1000.0f, 700.0f, VIRTUAL_W, VIRTUAL_H, false);
    CHECK(cam.GetPanX() == -60.0f);
    CHECK(cam.GetZoomCorrX() == 1500.0f);
    cam.SetWindow2D(2000.0f, 1400.0f, VIRTUAL_W, VIRTUAL_H, false);
    CHECK_THAT(cam.GetPanX(), WithinAbs(-120.0, 0.01));
    CHECK_THAT(cam.GetPanY(), WithinAbs(50.0, 0.01));
    CHECK_THAT(cam.GetZoomCorrX(), WithinAbs(3000.0, 0.01));
}

TEST_CASE("A 2D view keeps its place when the layout changes size", "[camera]") {
    const glm::vec2 before(VIRTUAL_W, VIRTUAL_H);
    const glm::vec2 after = GENERATE(glm::vec2(2400.0f, 1080.0f), glm::vec2(1280.0f, 720.0f), glm::vec2(1920.0f, 3000.0f));
    const bool center2D0 = GENERATE(false, true);
    CAPTURE(after.x, after.y, center2D0);
    // Where a model is counted from: the left edge, or with center2D0 the middle
    auto at = [center2D0](const glm::vec2& layout) {
        return glm::vec2(center2D0 ? layout.x * 0.5f - 300.0f : 300.0f, 200.0f);
    };

    PreviewCamera cam(false);
    cam.SetWindow2D(1000.0f, 700.0f, before.x, before.y, center2D0);
    cam.ZoomBy2D(0.25f, -200.0f, 60.0f);
    // Put the model in the middle
    const glm::vec2 off = (glm::vec2(500.0f, 350.0f) - LayoutOnScreen(cam, at(before), 1000.0f, 700.0f, before)) / cam.GetZoom();
    cam.PanBy(off.x, off.y, 0.0f);

    cam.SetWindow2D(1000.0f, 700.0f, after.x, after.y, center2D0);
    CHECK_THAT(LayoutOnScreen(cam, at(after), 1000.0f, 700.0f, after).x, WithinAbs(500.0, 0.05));
    CHECK_THAT(LayoutOnScreen(cam, at(after), 1000.0f, 700.0f, after).y, WithinAbs(350.0, 0.05));
}

TEST_CASE("A view of the whole 2D layout stays that when the layout changes size", "[camera]") {
    PreviewCamera cam(false);
    cam.SetWindow2D(1000.0f, 700.0f, VIRTUAL_W, VIRTUAL_H, false);
    cam.ZoomBy2D(0.5f, 100.0f, 0.0f);
    cam.ZoomBy2D(2.0f, 100.0f, 0.0f);
    cam.SetWindow2D(1000.0f, 700.0f, 3000.0f, 1000.0f, false);
    CHECK_THAT(cam.GetPanX(), WithinAbs(0.0, 0.01));
    CHECK_THAT(cam.GetPanY(), WithinAbs(0.0, 0.01));

    cam.ZoomBy2D(0.25f, 0.0f, 0.0f);
    cam.SetWindow2D(1000.0f, 700.0f, 1000.0f, 1000.0f, false);
    cam.ResetZoom();
    CHECK_THAT(cam.GetPanX(), WithinAbs(0.0, 0.01));
    CHECK_THAT(cam.GetPanY(), WithinAbs(0.0, 0.01));
}
