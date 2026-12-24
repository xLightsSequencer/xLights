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
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include "render/CameraNavigation.h"

using Catch::Matchers::WithinAbs;

using namespace CameraNavigation;

namespace {
ButtonState Buttons(bool left, bool middle, bool right, bool shift = false, bool control = false, bool alt = false)
{
    ButtonState b;
    b.left = left;
    b.middle = middle;
    b.right = right;
    b.shift = shift;
    b.control = control;
    b.alt = alt;
    return b;
}
}

// ---------------------------------------------------------------- mapping

TEST_CASE("CameraNavigation StyleFromInt DefaultsToXLights", "[camera_navigation]") {
    CHECK(Style::XLIGHTS == StyleFromInt(0));
    CHECK(Style::CAD == StyleFromInt(1));
    CHECK(Style::BLENDER == StyleFromInt(2));
    CHECK(Style::SKETCHUP == StyleFromInt(3));
    CHECK(Style::FUSION == StyleFromInt(4));
    CHECK(Style::XLIGHTS == StyleFromInt(-1));
    CHECK(Style::XLIGHTS == StyleFromInt(STYLE_COUNT));
    CHECK(Style::XLIGHTS == StyleFromInt(42));
    CHECK_FALSE(UsesNavigationTracker(Style::XLIGHTS));
    for (int i = 1; i < STYLE_COUNT; i++) {
        CHECK(UsesNavigationTracker(StyleFromInt(i)));
    }
}

TEST_CASE("CameraNavigation XLightsStyle KeepsOriginalMapping", "[camera_navigation]") {
    CHECK(Action::ORBIT == GetDragAction(Style::XLIGHTS, Buttons(true, false, false)));
    CHECK(Action::PAN == GetDragAction(Style::XLIGHTS, Buttons(false, true, false)));
    CHECK(Action::NONE == GetDragAction(Style::XLIGHTS, Buttons(false, false, true)));
    CHECK(Action::NONE == GetDragAction(Style::XLIGHTS, Buttons(false, false, false)));
    CHECK(ContextMenuOnRightDown(Style::XLIGHTS));
    CHECK_FALSE(LeftDownIsNavigation(Style::XLIGHTS, Buttons(true, true, false)));
}

TEST_CASE("CameraNavigation CADStyle FreeCADMapping", "[camera_navigation]") {
    // left alone selects, never moves the camera
    CHECK(Action::NONE == GetDragAction(Style::CAD, Buttons(true, false, false)));
    CHECK(Action::NONE == GetDragAction(Style::CAD, Buttons(true, false, false, true, true)));
    // middle pans
    CHECK(Action::PAN == GetDragAction(Style::CAD, Buttons(false, true, false)));
    // middle + left / right orbits
    CHECK(Action::ORBIT == GetDragAction(Style::CAD, Buttons(true, true, false)));
    CHECK(Action::ORBIT == GetDragAction(Style::CAD, Buttons(false, true, true)));
    // right with modifiers
    CHECK(Action::ORBIT == GetDragAction(Style::CAD, Buttons(false, false, true, true, false)));
    CHECK(Action::PAN == GetDragAction(Style::CAD, Buttons(false, false, true, false, true)));
    CHECK(Action::ZOOM == GetDragAction(Style::CAD, Buttons(false, false, true, true, true)));
    // right alone is the context menu, not a drag
    CHECK(Action::NONE == GetDragAction(Style::CAD, Buttons(false, false, true)));
    CHECK_FALSE(ContextMenuOnRightDown(Style::CAD));
    CHECK(LeftDownIsNavigation(Style::CAD, Buttons(true, true, false)));
    CHECK_FALSE(LeftDownIsNavigation(Style::CAD, Buttons(true, false, false)));
}

TEST_CASE("CameraNavigation BlenderStyle Mapping", "[camera_navigation]") {
    CHECK(Action::ORBIT == GetDragAction(Style::BLENDER, Buttons(false, true, false)));
    CHECK(Action::PAN == GetDragAction(Style::BLENDER, Buttons(false, true, false, true, false)));
    CHECK(Action::ZOOM == GetDragAction(Style::BLENDER, Buttons(false, true, false, false, true)));
    CHECK(Action::ZOOM == GetDragAction(Style::BLENDER, Buttons(false, true, false, true, true)));
    CHECK(Action::NONE == GetDragAction(Style::BLENDER, Buttons(true, false, false)));
    CHECK(Action::NONE == GetDragAction(Style::BLENDER, Buttons(false, false, true, true, true)));
}

TEST_CASE("CameraNavigation SketchUpStyle Mapping", "[camera_navigation]") {
    CHECK(Action::ORBIT == GetDragAction(Style::SKETCHUP, Buttons(false, true, false)));
    CHECK(Action::PAN == GetDragAction(Style::SKETCHUP, Buttons(false, true, false, true, false)));
    CHECK(Action::ORBIT == GetDragAction(Style::SKETCHUP, Buttons(false, true, false, false, true)));
    CHECK(Action::NONE == GetDragAction(Style::SKETCHUP, Buttons(true, false, false)));
    CHECK(Action::NONE == GetDragAction(Style::SKETCHUP, Buttons(false, false, true, true, false)));
}

TEST_CASE("CameraNavigation FusionStyle Mapping", "[camera_navigation]") {
    CHECK(Action::PAN == GetDragAction(Style::FUSION, Buttons(false, true, false)));
    CHECK(Action::ORBIT == GetDragAction(Style::FUSION, Buttons(false, true, false, true, false)));
    CHECK(Action::ZOOM == GetDragAction(Style::FUSION, Buttons(false, true, false, true, true)));
    CHECK(Action::PAN == GetDragAction(Style::FUSION, Buttons(false, true, false, false, true)));
    CHECK(Action::NONE == GetDragAction(Style::FUSION, Buttons(true, false, false)));
    CHECK(Action::NONE == GetDragAction(Style::FUSION, Buttons(false, false, true, true, true)));
}

TEST_CASE("CameraNavigation DerivedRules FollowEachStylesTable", "[camera_navigation]") {
    // only CAD drags with the right button, so only CAD defers the menu
    CHECK(RightButtonDrags(Style::CAD));
    for (Style s : {Style::XLIGHTS, Style::BLENDER, Style::SKETCHUP, Style::FUSION}) {
        CHECK_FALSE(RightButtonDrags(s));
        CHECK(ContextMenuOnRightDown(s));
    }
    // a left press while the middle button drags is part of the gesture, never a click
    for (Style s : {Style::CAD, Style::BLENDER, Style::SKETCHUP, Style::FUSION}) {
        CHECK(LeftDownIsNavigation(s, Buttons(true, true, false)));
        CHECK_FALSE(LeftDownIsNavigation(s, Buttons(true, false, false)));
        CHECK_FALSE(LeftDownIsNavigation(s, Buttons(true, false, false, true, true)));
    }
    CHECK_FALSE(LeftDownIsNavigation(Style::XLIGHTS, Buttons(true, true, false)));
}

TEST_CASE("CameraNavigation Tracker SwitchesActionWhenModifierChanges", "[camera_navigation]") {
    NavigationTracker t;
    auto s = t.Motion(Style::BLENDER, Buttons(false, true, false), 10, 10);
    CHECK(Action::ORBIT == s.action);
    t.Motion(Style::BLENDER, Buttons(false, true, false), 30, 10);
    s = t.Motion(Style::BLENDER, Buttons(false, true, false, true, false), 30, 10);
    CHECK(Action::PAN == s.action);
    CHECK(Action::ORBIT == s.ended);
    CHECK(s.started);
}

TEST_CASE("CameraNavigation DragZoomFactor UpZoomsInHoweverItIsSplit", "[camera_navigation]") {
    CHECK(DragZoomFactor(-10) < 1.0f);
    CHECK(DragZoomFactor(10) > 1.0f);
    CHECK(DragZoomFactor(0) == 1.0f);
    float zoom = 1.0f;
    for (int i = 0; i < 100; i++) {
        zoom *= DragZoomFactor(-1);
    }
    CHECK_THAT(zoom, WithinAbs(DragZoomFactor(-100), 1e-4f));
    CHECK_THAT(zoom * DragZoomFactor(70) * DragZoomFactor(30), WithinAbs(1.0f, 1e-4f));
}

TEST_CASE("CameraNavigation PinchZoomFactor FollowsTheFingers", "[camera_navigation]") {
    for (int steps : { 1, 7, 200 }) {
        CAPTURE(steps);
        float zoom = 1.0f;
        for (int i = 0; i < steps; i++) {
            zoom *= PinchZoomFactor(1.0 + 2.0 * i / steps, 1.0 + 2.0 * (i + 1) / steps);
        }
        CHECK_THAT(1.0f / zoom, WithinAbs(3.0f, 1e-3f));
    }
    CHECK(PinchZoomFactor(0.0, 1.0) == 1.0f);
    CHECK(PinchZoomFactor(1.0, 0.0) == 1.0f);
}

// ---------------------------------------------------------------- tracker

TEST_CASE("CameraNavigation Tracker ReportsDeltasAndActionChanges", "[camera_navigation]") {
    NavigationTracker t;
    auto s = t.Motion(Style::CAD, Buttons(false, true, false), 100, 100);
    CHECK(Action::PAN == s.action);
    CHECK(s.started);
    CHECK(0 == s.stepDx);

    s = t.Motion(Style::CAD, Buttons(false, true, false), 110, 95);
    CHECK(Action::PAN == s.action);
    CHECK_FALSE(s.started);
    CHECK(10 == s.stepDx);
    CHECK(-5 == s.stepDy);

    // add the left button: pan ends, orbit starts from here
    s = t.Motion(Style::CAD, Buttons(true, true, false), 120, 95);
    CHECK(Action::ORBIT == s.action);
    CHECK(Action::PAN == s.ended);
    CHECK(s.started);

    s = t.Motion(Style::CAD, Buttons(true, true, false), 130, 105);
    CHECK(10 == s.totalDx);
    CHECK(10 == s.totalDy);
    s = t.Motion(Style::CAD, Buttons(true, true, false), 140, 100);
    CHECK(20 == s.totalDx);
    CHECK(5 == s.totalDy);
    CHECK(10 == s.stepDx);
    CHECK(-5 == s.stepDy);

    CHECK(Action::ORBIT == t.Stop());
    CHECK(Action::NONE == t.Active());
}

TEST_CASE("CameraNavigation Tracker RightClickVersusDrag", "[camera_navigation]") {
    NavigationTracker t;
    // plain click
    t.RightDown(Buttons(false, false, true), 50, 50);
    CHECK(t.RightUpIsClick(51, 49));
    CHECK_FALSE(t.RightUpIsClick(60, 50));

    // shift + right drag that returns to where it started is still a drag
    t.RightDown(Buttons(false, false, true, true), 50, 50);
    t.Motion(Style::CAD, Buttons(false, false, true, true), 50, 50);
    t.Motion(Style::CAD, Buttons(false, false, true, true), 80, 50);
    t.Motion(Style::CAD, Buttons(false, false, true, true), 50, 50);
    t.Stop();
    CHECK_FALSE(t.RightUpIsClick(50, 50));

    // right pressed while middle held (middle+right orbit) is never a menu click
    t.RightDown(Buttons(false, true, true), 50, 50);
    CHECK_FALSE(t.RightUpIsClick(50, 50));
}

// ---------------------------------------------------------------- framing 3D

namespace {
// Same matrices ModelPreview::StartDrawing builds for 3D.
glm::mat4 ProjView3D(const glm::vec3& pos, const glm::vec3& pan, float distance, float zoom,
                     float angleX, float angleY, float aspect)
{
    glm::mat4 tPan = glm::translate(glm::mat4(1.0f), pos + pan);
    glm::mat4 tDist = glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, 1.0f, distance * zoom));
    glm::mat4 rx = glm::rotate(glm::mat4(1.0f), glm::radians(angleX), glm::vec3(1, 0, 0));
    glm::mat4 ry = glm::rotate(glm::mat4(1.0f), glm::radians(angleY), glm::vec3(0, 1, 0));
    glm::mat4 view = tDist * rx * ry * tPan;
    glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 1.0f, 200000.0f);
    return proj * view;
}

void ExpectBoxOnScreen(const glm::vec3& lo, const glm::vec3& hi, float angleX, float angleY, float aspect)
{
    glm::vec3 pos(0.0f);
    float distance = -2000.0f;
    auto f = FrameBounds3D(lo, hi, pos, distance, aspect);
    glm::mat4 pv = ProjView3D(pos, f.pan, distance, f.zoom, angleX, angleY, aspect);

    // centre of the box lands in the middle of the window
    glm::vec4 c = pv * glm::vec4((lo + hi) * 0.5f, 1.0f);
    REQUIRE(c.w > 0.0f);
    CHECK_THAT(c.x / c.w, WithinAbs(0.0f, 0.01f));
    CHECK_THAT(c.y / c.w, WithinAbs(0.0f, 0.01f));

    // every corner is in front of the camera and inside the window
    float maxExtent = 0.0f;
    for (int i = 0; i < 8; i++) {
        glm::vec3 p((i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z);
        glm::vec4 q = pv * glm::vec4(p, 1.0f);
        REQUIRE(q.w > 1.0f);
        float nx = q.x / q.w;
        float ny = q.y / q.w;
        CHECK(std::fabs(nx) <= 1.0f);
        CHECK(std::fabs(ny) <= 1.0f);
        maxExtent = std::max(maxExtent, std::max(std::fabs(nx), std::fabs(ny)));
    }
    // and it is not framed absurdly small either
    CHECK(maxExtent > 0.25f);
}
}

TEST_CASE("CameraNavigation Frame3D CentresAndFitsSelection", "[camera_navigation]") {
    ExpectBoxOnScreen(glm::vec3(500, 100, -50), glm::vec3(700, 400, 50), 20.0f, 5.0f, 16.0f / 9.0f);
}

TEST_CASE("CameraNavigation Frame3D FitsFromAnyAngleAndAspect", "[camera_navigation]") {
    glm::vec3 lo(-1200, 0, -300);
    glm::vec3 hi(-800, 900, 300);
    ExpectBoxOnScreen(lo, hi, 0.0f, 0.0f, 1.0f);
    ExpectBoxOnScreen(lo, hi, 85.0f, 140.0f, 0.5f);   // tall narrow window, looking down
    ExpectBoxOnScreen(lo, hi, -30.0f, 270.0f, 3.0f);  // very wide window
}

TEST_CASE("CameraNavigation Frame3D ZeroSizeSelectionStillFrames", "[camera_navigation]") {
    auto f = FrameBounds3D(glm::vec3(10, 20, 30), glm::vec3(10, 20, 30), glm::vec3(0), -2000.0f, 1.5f);
    CHECK(xl::isfinite(f.zoom));
    CHECK(f.zoom > 0.0f);
    CHECK_THAT(f.pan.x, WithinAbs(-10.0f, 1e-5));
    CHECK_THAT(f.pan.y, WithinAbs(-20.0f, 1e-5));
    CHECK_THAT(f.pan.z, WithinAbs(-30.0f, 1e-5));
}

TEST_CASE("CameraNavigation Frame3D AccountsForCameraPosition", "[camera_navigation]") {
    auto f = FrameBounds3D(glm::vec3(0), glm::vec3(100), glm::vec3(5, -5, 7), -2000.0f, 1.0f);
    // pivot -(pos + pan) is the box centre
    glm::vec3 pivot = -(glm::vec3(5, -5, 7) + f.pan);
    CHECK_THAT(pivot.x, WithinAbs(50.0f, 1e-3));
    CHECK_THAT(pivot.y, WithinAbs(50.0f, 1e-3));
    CHECK_THAT(pivot.z, WithinAbs(50.0f, 1e-3));
}

// ---------------------------------------------------------------- framing 2D

namespace {
// Screen position (window pixels, origin bottom-left) of a world point under the
// 2D matrices ModelPreview::StartDrawing builds.
glm::vec2 Screen2D(float wx, float wy, const Frame2DResult& f, float W, float H, float vw, float vh, bool center0)
{
    float s = 1.0f, scx = 0.0f, scy = 0.0f;
    if (vw > 0 && vh > 0) {
        float sh = H / vh, sw = W / vw;
        if (sh < sw) {
            s = sh;
            scx = ((sw * vw - s * vw) * f.zoom) / 2.0f;
        } else {
            s = sw;
            scy = ((sh * vh - s * vh) * f.zoom) / 2.0f;
        }
    }
    float off = center0 ? vw / 2.0f : 0.0f;
    float x = f.panX * f.zoom - f.zoomCorrX + scx + f.zoom * s * (wx + off);
    float y = f.panY * f.zoom - f.zoomCorrY + scy + f.zoom * s * wy;
    return glm::vec2(x, y);
}

void ExpectBox2DOnScreen(float x0, float y0, float x1, float y1, float W, float H, float vw, float vh, bool center0)
{
    auto f = FrameBounds2D(x0, y0, x1, y1, W, H, vw, vh, center0);
    glm::vec2 c = Screen2D((x0 + x1) / 2, (y0 + y1) / 2, f, W, H, vw, vh, center0);
    CHECK_THAT(c.x, WithinAbs(W / 2, 0.5f));
    CHECK_THAT(c.y, WithinAbs(H / 2, 0.5f));
    glm::vec2 a = Screen2D(x0, y0, f, W, H, vw, vh, center0);
    glm::vec2 b = Screen2D(x1, y1, f, W, H, vw, vh, center0);
    CHECK(std::min(a.x, b.x) >= -0.5f);
    CHECK(std::max(a.x, b.x) <= W + 0.5f);
    CHECK(std::min(a.y, b.y) >= -0.5f);
    CHECK(std::max(a.y, b.y) <= H + 0.5f);
    // the limiting dimension fills FRAME_MARGIN of the window
    float fillX = std::fabs(b.x - a.x) / W;
    float fillY = std::fabs(b.y - a.y) / H;
    CHECK_THAT(std::max(fillX, fillY), WithinAbs(FRAME_MARGIN, 0.01f));
}
}

TEST_CASE("CameraNavigation Frame2D CentresAndFits", "[camera_navigation]") {
    ExpectBox2DOnScreen(100, 200, 300, 260, 1200, 800, 1920, 1080, false);
    ExpectBox2DOnScreen(100, 200, 120, 700, 1200, 800, 1920, 1080, false);
    ExpectBox2DOnScreen(-300, 50, -100, 150, 900, 900, 1920, 1080, true);  // centred on 0
    ExpectBox2DOnScreen(10, 10, 50, 50, 640, 480, 0, 0, false);            // no virtual size
}

TEST_CASE("CameraNavigation ZoomFactor UndoesItself", "[camera_navigation]") {
    CHECK_THAT(ZoomFactor(-0.1f), WithinAbs(0.9f, 1e-6f));
    for (float delta : { 0.005f, 0.1f, 0.3f, 0.5f, 0.9f, 4.0f }) {
        CAPTURE(delta);
        CHECK(ZoomFactor(-delta) < 1.0f);
        CHECK(ZoomFactor(-delta) >= 0.5f);
        CHECK_THAT(ZoomFactor(-delta) * ZoomFactor(delta), WithinAbs(1.0f, 1e-6f));
    }
    CHECK_THAT(ZoomFactor(0.0f), WithinAbs(1.0f, 1e-6f));
}
