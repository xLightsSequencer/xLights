/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/


#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <glm/glm.hpp>
#include <pugixml.hpp>

#include "XmlSerializer/XmlSerializingVisitor.h"
#include "models/BoxedScreenLocation.h"
#include "models/Node.h"
#include "models/PolyPointScreenLocation.h"
#include "models/TwoPointScreenLocation.h"
#include "models/handles/HitTest.h"
#include "render/CameraNavigation.h"
#include "render/ViewCube.h"
#include "render/ViewpointMgr.h"
#include "test_screenloc_common.h"
#include "utils/VectorMath.h"

using Catch::Approx;
using handles::Axis;
using handles::Role;
using handles::Tool;
using handles::UpdateResult;
using handles::ViewMode;

namespace {

constexpr int W = 1000;
constexpr int H = 800;

struct View {
    PreviewCamera cam{ true };

    View(float angleX, float angleY, bool ortho = true) {
        cam.SetAngleX(angleX);
        cam.SetAngleY(angleY);
        cam.SetOrthographic(ortho);
    }
    glm::mat4 Matrix() { return cam.GetProjectionMatrix((float)W / H) * cam.GetViewMatrix(); }
    // Window pixels, y down
    glm::vec2 Pixel(const glm::vec3& world) {
        const glm::vec4 c = Matrix() * glm::vec4(world, 1.0f);
        return { (c.x / c.w * 0.5f + 0.5f) * W, (0.5f - c.y / c.w * 0.5f) * H };
    }
    handles::WorldRay Ray(const glm::vec2& pixel) {
        handles::WorldRay r;
        VectorMath::ScreenPosToWorldRay((int)std::lround(pixel.x), H - (int)std::lround(pixel.y), W, H, Matrix(), r.origin, r.direction);
        return r;
    }
};

struct TopBottomSide {
    const char* name;
    float x, y;
};
const std::vector<TopBottomSide> SQUARE_ON = {
    { "front", 0, 0 }, { "back", 0, 180 }, { "right", 0, 270 }, { "left", 0, 90 }, { "top", 90, 0 }, { "bottom", 270, 0 }
};

glm::vec3 Unit(Axis a) {
    return handles::AxisVector(a);
}

handles::Id ArrowId(Axis a, int index = 0) {
    handles::Id id;
    id.role = Role::AxisArrow;
    id.axis = a;
    id.index = index;
    return id;
}

// Drags an arrow from pixel to pixel, as a mouse would, and returns how far the
// location moved.
template <typename Loc, typename Where>
glm::vec3 DragArrow(Loc& loc, View& v, const handles::Id& id, const glm::vec3& grab, const glm::vec3& by, Where where) {
    const glm::vec3 before = where();
    auto s = loc.CreateDragSession("m", id, v.Ray(v.Pixel(grab)));
    REQUIRE(s);
    s->Update(v.Ray(v.Pixel(grab + by)), handles::Modifier::None);
    s->Commit();
    return where() - before;
}

} // namespace

TEST_CASE("An orthographic camera shows the pivot plane at the size perspective does", "[camera][ortho]") {
    const float zoom = GENERATE(0.1f, 1.0f, 3.0f);
    View o(0, 0, true);
    View p(0, 0, false);
    o.cam.SetZoom(zoom);
    p.cam.SetZoom(zoom);
    for (const glm::vec3 pt : { glm::vec3(0, 0, 0), glm::vec3(50, 0, 0), glm::vec3(-20, 35, 0) }) {
        CHECK(o.Pixel(pt).x == Approx(p.Pixel(pt).x).margin(0.1));
        CHECK(o.Pixel(pt).y == Approx(p.Pixel(pt).y).margin(0.1));
    }
    // Depth changes nothing on the screen, unlike perspective.
    CHECK(glm::length(o.Pixel({ 50, 20, -1000 }) - o.Pixel({ 50, 20, 100 })) < 0.05f);
    CHECK(glm::length(p.Pixel({ 50, 20, -1000 }) - p.Pixel({ 50, 20, 100 })) > 1.0f);
}

TEST_CASE("Orthographic depth stays inside every backend's clip range, nearer first", "[camera][ortho]") {
    View v(0, 0);
    v.cam.SetZoom(0.01f); // the camera is 20 units off; the scene still runs well past it
    float last = -1.0f;
    for (float z : { 40000.0f, 500.0f, 0.0f, -500.0f, -40000.0f }) {
        const glm::vec4 c = v.Matrix() * glm::vec4(0, 0, z, 1);
        CAPTURE(z);
        CHECK(c.w == 1.0f);
        CHECK(c.z >= 0.0f);
        CHECK(c.z <= 1.0f);
        CHECK(c.z > last);
        last = c.z;
    }
}

TEST_CASE("Orthographic is kept by copies, Reset and saved viewpoints", "[camera][ortho]") {
    PreviewCamera cam(true);
    CHECK_FALSE(cam.IsOrthographic());
    cam.SetOrthographic(true);
    CHECK(PreviewCamera(cam).IsOrthographic());
    PreviewCamera assigned(true);
    assigned = cam;
    CHECK(assigned.IsOrthographic());
    cam.Reset();
    CHECK(cam.IsOrthographic());

    ViewpointMgr mgr;
    mgr.AddCamera("top", &cam, true);
    mgr.AddCamera("street", nullptr, true);
    mgr.SetDefaultCamera3D(&cam);
    pugi::xml_document doc;
    XmlSerializingVisitor visitor(&doc);
    mgr.Save(visitor);

    ViewpointMgr loaded;
    loaded.Load(doc.child("Viewpoints"));
    REQUIRE(loaded.GetNum3DCameras() == 2);
    CHECK(loaded.GetNamedCamera3D("top")->IsOrthographic());
    CHECK_FALSE(loaded.GetNamedCamera3D("street")->IsOrthographic());
    REQUIRE(loaded.GetDefaultCamera3D() != nullptr);
    CHECK(loaded.GetDefaultCamera3D()->IsOrthographic());
}

TEST_CASE("A click in an orthographic view picks the model under it", "[camera][ortho]") {
    for (const auto& side : SQUARE_ON) {
        CAPTURE(side.name);
        View v(side.x, side.y);
        BoxedScreenLocation b;
        b.SetRenderSize(100, 100, 100);
        b.SetWorldPosition({ 60, 40, -30 });
        b.Init();
        std::vector<NodeBaseClassPtr> none;
        b.PrepareToDraw(true, true);
        b.UpdateBoundingBox(none);
        auto hit = v.Ray(v.Pixel({ 60, 40, -30 }));
        float d = 0;
        CHECK(VectorMath::TestRayOBBIntersection(hit.origin, hit.direction, glm::vec3(-50), glm::vec3(50),
                                                 glm::translate(glm::mat4(1.0f), glm::vec3(60, 40, -30)), d));
        auto miss = v.Ray(v.Pixel({ 60 + 90, 40 + 90, -30 + 90 }));
        CHECK_FALSE(VectorMath::TestRayOBBIntersection(miss.origin, miss.direction, glm::vec3(-50), glm::vec3(50),
                                                       glm::translate(glm::mat4(1.0f), glm::vec3(60, 40, -30)), d));
    }
}

TEST_CASE("Arrows drag along their own axis in square-on views", "[camera][ortho][handles]") {
    const bool ortho = GENERATE(true, false);
    CAPTURE(ortho);
    for (const auto& side : SQUARE_ON) {
        View v(side.x, side.y, ortho);
        const glm::vec3 dir = v.Ray({ W / 2, H / 2 }).direction;
        for (Axis a : { Axis::X, Axis::Y, Axis::Z }) {
            CAPTURE(side.name, (int)a);
            const glm::vec3 at(5, 10, -15);
            const glm::vec3 grab = at + Unit(a) * 50.0f;
            const glm::vec3 by = Unit(a) * 100.0f;
            const bool endOn = std::fabs(glm::dot(dir, Unit(a))) > 0.99f;
            if (endOn && !ortho) {
                continue; // off-centre rays graze the plane; HitTest never starts this drag
            }
            const glm::vec3 want = endOn ? glm::vec3(0.0f) : by;
            auto check = [&](const glm::vec3& moved) {
                CAPTURE(moved.x, moved.y, moved.z);
                CHECK(glm::length(moved - want) < 5.0f); // mouse positions are whole pixels
            };

            BoxedScreenLocation b;
            b.SetRenderSize(10, 10, 0);
            b.SetWorldPosition(at);
            check(DragArrow(b, v, ArrowId(a), grab, by, [&] { return b.GetWorldPosition(); }));

            TwoPointScreenLocation t;
            t.SetRenderSize(10, 1, 0);
            t.SetWorldPosition(at);
            t.SetX2(0.0f);
            t.SetY2(0.0f);
            t.SetZ2(0.0f);
            t.PrepareToDraw(true, true);
            check(DragArrow(t, v, ArrowId(a, CENTER_HANDLE), grab, by, [&] { return t.GetWorldPosition(); }));

            PolyPointScreenLocation p;
            p.SetNumPoints(2);
            p.SetDataFromString("0,0,0,10,0,0");
            p.SetWorldPosition(at);
            p.Init();
            p.PrepareToDraw(true, true);
            handles::Id vertex;
            vertex.role = Role::Vertex;
            vertex.index = 0;
            p.SetActiveHandle(vertex);
            check(DragArrow(p, v, ArrowId(a, 0), grab, by, [&] { return p.GetWorldPosition() + p.GetPoint(0) * p.GetScaleMatrix(); }));
        }
    }
}

TEST_CASE("A plane seen edge-on to within rounding has no intersection", "[ortho][handles]") {
    glm::vec3 hit(0.0f);
    CHECK_FALSE(VectorMath::GetPlaneIntersect({ 0, 10, 5000 }, glm::normalize(glm::vec3(0, -4e-8f, -1)), { 0, 0, 0 }, { 0, 1, 0 }, hit));
    CHECK(VectorMath::GetPlaneIntersect({ 0, 10, 5000 }, glm::normalize(glm::vec3(0, -0.01f, -1)), { 0, 0, 0 }, { 0, 1, 0 }, hit));
}

TEST_CASE("A tilted view keeps the usual drag plane", "[handles]") {
    handles::WorldRay r;
    r.direction = glm::normalize(glm::vec3(0.1f, -0.4f, -1.0f));
    CHECK(handles::AxisDragPlane(Axis::X, glm::vec3(1, 2, 3), r).normal == Unit(Axis::Z));
    CHECK(handles::AxisDragPlane(Axis::Y, glm::vec3(1, 2, 3), r).normal == Unit(Axis::Z));
    CHECK(handles::AxisDragPlane(Axis::Z, glm::vec3(1, 2, 3), r).normal == Unit(Axis::Y));
}

TEST_CASE("The handle pointing at the viewer does not take the click", "[camera][ortho][handles]") {
    const Tool tool = GENERATE(Tool::Translate, Tool::Rotate);
    CAPTURE((int)tool);
    View v(90, 0); // from above
    BoxedScreenLocation b;
    b.SetRenderSize(10, 10, 0);
    const auto handles3d = b.GetHandles(ViewMode::ThreeD, tool, {});
    const handles::ScreenProjection proj{ v.Matrix(), W, H };

    // The Y arrow's head is over the centre; the centre handle gets the click.
    auto centre = handles::HitTest(handles3d, proj, v.Pixel(b.GetWorldPosition()));
    REQUIRE(centre);
    CHECK(centre->id.role == Role::CentreCycle);

    for (const auto& d : handles3d) {
        if (d.id.role == Role::CentreCycle || d.id.axis == Axis::Y) {
            continue;
        }
        CAPTURE((int)d.id.axis);
        const auto hit = handles::HitTest(handles3d, proj, v.Pixel(d.worldPos));
        // From above only the turn about Y works, and Z's neighbour X carries that ring.
        const bool usable = tool == Tool::Translate || handles::NextAxis(d.id.axis) == Axis::Y;
        CHECK(hit.has_value() == usable);
        if (hit) {
            CHECK(hit->id == d.id);
        }
    }
}

TEST_CASE("A model placed in a square-on view lands under the click", "[camera][ortho]") {
    struct Preview : sl::FakePreview {
        explicit Preview(View& v) {
            w = W;
            h = H;
            is3d = true;
            camRotX = v.cam.GetAngleX();
            camRotY = v.cam.GetAngleY();
            proj = v.cam.GetProjectionMatrix((float)W / H);
            projView = v.Matrix();
        }
    };
    for (const auto& side : SQUARE_ON) {
        CAPTURE(side.name);
        View v(side.x, side.y);
        Preview p(v);
        BoxedScreenLocation b;
        b.SetRenderSize(10, 10, 0);
        std::vector<NodeBaseClassPtr> nodes;
        int handle = -1;
        const glm::vec2 click(700, 250);
        b.InitializeLocation(handle, (int)click.x, (int)click.y, nodes, &p);
        // The click is a corner, so the centre is within the model's size of it.
        CHECK(glm::length(v.Pixel(b.GetWorldPosition()) - click) < 20.0f);
        CHECK(glm::length(b.GetWorldPosition()) < 2000.0f);
    }
}

TEST_CASE("The projection button sits under the cube, clear of it and inside the window", "[viewcube][ortho]") {
    const auto place = ViewCube::Place(1000, 800, 32, ViewCube::Corner::TOP_RIGHT);
    REQUIRE(place);
    const auto r = ViewCube::ProjectionButton(*place);
    CHECK(r.x + r.w <= 1000.0f);
    CHECK(r.y + r.h <= 800.0f);
    CHECK(r.Contains(place->centerX, r.y + 1));
    CHECK_FALSE(r.Contains(place->centerX, r.y - 1));
    CHECK_FALSE(ViewCube::HitTest({ 20, 5, 0 }, *place, place->centerX, r.y));
}

TEST_CASE("Framing a deep layout away from the origin fits it in every square-on view", "[ortho][camera_navigation]") {
    const bool ortho = GENERATE(true, false);
    const glm::vec3 lo(-400, 0, 900);
    const glm::vec3 hi(100, 150, 3400);
    for (const auto& side : SQUARE_ON) {
        CAPTURE(side.name, ortho);
        View v(side.x, side.y, ortho);
        const auto f = CameraNavigation::FrameBounds3D(lo, hi, glm::vec3(v.cam.GetPosX(), v.cam.GetPosY(), v.cam.GetPosZ()),
                                                       v.cam.GetDistance(), (float)W / H);
        v.cam.SetPanX(f.pan.x);
        v.cam.SetPanY(f.pan.y);
        v.cam.SetPanZ(f.pan.z);
        v.cam.SetZoom(f.zoom);
        const glm::vec2 middle = v.Pixel((lo + hi) * 0.5f);
        CHECK(middle.x == Approx(W / 2.0f).margin(2));
        CHECK(middle.y == Approx(H / 2.0f).margin(2));
        for (int i = 0; i < 8; i++) {
            const glm::vec2 p = v.Pixel({ i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z });
            CHECK((p.x >= 0 && p.x <= W && p.y >= 0 && p.y <= H));
        }
    }
}
