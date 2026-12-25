/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/


#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <glm/glm.hpp>

#include "models/BoxedScreenLocation.h"
#include "models/PolyPointScreenLocation.h"
#include "models/TwoPointScreenLocation.h"
#include "render/LayoutAlign.h"
#include "render/ViewpointMgr.h"
#include "test_modelcore_fakegfx.h"
#include "test_screenloc_common.h"
#include "utils/VectorMath.h"

using Catch::Approx;
using handles::Axis;
using handles::Modifier;
using handles::Role;
using LayoutAlign::Box;
using LayoutAlign::Options;
using LayoutAlign::Snapper;

namespace {

constexpr int W = 1000;
constexpr int H = 800;

struct View {
    PreviewCamera cam{ true };
    View(float angleX, float angleY, bool ortho = true, float zoom = 1.0f) {
        cam.SetAngleX(angleX);
        cam.SetAngleY(angleY);
        cam.SetZoom(zoom);
        cam.SetOrthographic(ortho);
    }
    glm::mat4 Matrix() { return cam.GetProjectionMatrix((float)W / H) * cam.GetViewMatrix(); }
    handles::WorldRay Ray(const glm::vec3& world) {
        const glm::vec4 c = Matrix() * glm::vec4(world, 1.0f);
        const glm::mat4 inv = glm::inverse(Matrix());
        glm::vec4 a = inv * glm::vec4(c.x / c.w, c.y / c.w, 0.1f, 1.0f);
        glm::vec4 b = inv * glm::vec4(c.x / c.w, c.y / c.w, 0.6f, 1.0f);
        handles::WorldRay r;
        r.origin = glm::vec3(a) / a.w;
        r.direction = glm::normalize(glm::vec3(b) / b.w - r.origin);
        return r;
    }
};

Box MakeBox(const glm::vec3& center, const glm::vec3& size) {
    Box b;
    b.Add(center - size * 0.5f);
    b.Add(center + size * 0.5f);
    return b;
}

Options Models(float tolerance) {
    Options o;
    o.toModels = true;
    o.tolerance = tolerance;
    return o;
}

handles::Id Arrow(Axis a, int index = 0) {
    handles::Id id;
    id.role = Role::AxisArrow;
    id.axis = a;
    id.index = index;
    return id;
}

} // namespace

TEST_CASE("The orthographic grid faces each square-on view", "[layoutalign][ortho]") {
    struct Side {
        float x, y;
        int facing;
    };
    for (const Side s : { Side{ 0, 0, 2 }, Side{ 0, 180, 2 }, Side{ 0, 90, 0 }, Side{ 0, 270, 0 }, Side{ 90, 0, 1 }, Side{ 270, 0, 1 } }) {
        CAPTURE(s.x, s.y);
        View v(s.x, s.y);
        const auto lines = LayoutAlign::ViewGrid(v.cam, v.Matrix(), W, H, 100.0f);
        REQUIRE(lines.size() > 10);
        int origins = 0;
        for (const auto& l : lines) {
            CHECK(l.from[s.facing] == l.to[s.facing]);
            int held = 0;
            for (int i = 0; i < 3; i++) {
                if (i != s.facing && l.from[i] == l.to[i]) {
                    held++;
                    CHECK(std::fmod(l.from[i], 100.0f) == 0.0f);
                    CHECK(l.origin == (l.from[i] == 0.0f));
                }
            }
            CHECK(held == 1);
            origins += l.origin;
            // Drawn, and behind the scene
            const glm::vec4 c = v.Matrix() * glm::vec4((l.from + l.to) * 0.5f, 1.0f);
            const glm::vec4 scene = v.Matrix() * glm::vec4(0, 0, 0, 1);
            CHECK(c.z < 1.0f);
            CHECK(c.z > scene.z);
        }
        CHECK(origins == 2);
    }
}

TEST_CASE("The orthographic grid is only for square-on orthographic views", "[layoutalign][ortho]") {
    View tilted(20, 5);
    CHECK(LayoutAlign::ViewGrid(tilted.cam, tilted.Matrix(), W, H, 100).empty());
    View perspective(0, 0, false);
    CHECK(LayoutAlign::ViewGrid(perspective.cam, perspective.Matrix(), W, H, 100).empty());
    View front(0, 0);
    CHECK(LayoutAlign::ViewGrid(front.cam, front.Matrix(), W, H, 0).empty());
    CHECK(LayoutAlign::ViewGrid(front.cam, front.Matrix(), 0, 0, 100).empty());
}

TEST_CASE("Zooming out thins the grid to round multiples of the spacing", "[layoutalign][ortho]") {
    for (float zoom : { 0.1f, 1.0f, 8.0f, 60.0f }) {
        CAPTURE(zoom);
        View v(0, 0, true, zoom);
        const auto lines = LayoutAlign::ViewGrid(v.cam, v.Matrix(), W, H, 10.0f);
        std::vector<float> xs;
        for (const auto& l : lines) {
            if (l.from.x == l.to.x) {
                xs.push_back(l.from.x);
            }
        }
        std::sort(xs.begin(), xs.end());
        REQUIRE(xs.size() >= 2);
        const float step = (xs.back() - xs.front()) / (float)(xs.size() - 1);
        CHECK(step / LayoutAlign::WorldPerPixel(v.Matrix(), glm::vec3(0), H) >= 13.9f);
        float mantissa = step / 10.0f;
        while (mantissa > 9.9f) {
            mantissa /= 10.0f;
        }
        CHECK((mantissa == Approx(1) || mantissa == Approx(2) || mantissa == Approx(5)));
    }
}

TEST_CASE("Snapping lines up edges with edges and centres with centres", "[layoutalign]") {
    Snapper s;
    // Moving: 20 wide at 0. Other: 40 wide, its edges at 80 and 120.
    s.Begin(MakeBox({ 0, 0, 0 }, { 20, 20, 20 }), { MakeBox({ 100, 300, 0 }, { 40, 40, 40 }) }, glm::vec3(0));
    const auto x = [&](float moved) { return moved + s.Find({ moved, 0, 0 }, Models(4)).x; };
    CHECK(x(87) == Approx(90));   // left to left
    CHECK(x(112) == Approx(110)); // right to right
    CHECK(x(101) == Approx(100)); // centres
    CHECK(x(133) == Approx(130)); // left to right
    CHECK(x(68) == Approx(70));   // right to left
    CHECK(x(50) == Approx(50));   // out of reach
    CHECK(x(65.5f) == Approx(65.5f));
}

TEST_CASE("Close models catch a drag before distant ones", "[layoutalign]") {
    auto o = Models(5);
    o.axes = glm::bvec3(true, false, false);
    Snapper s;
    // The far one is the better fit, and listed first
    s.Begin(MakeBox({ 0, 0, 0 }, { 20, 20, 0 }), { MakeBox({ 1, 900, 0 }, { 20, 20, 0 }), MakeBox({ 4, 50, 0 }, { 20, 20, 0 }) }, glm::vec3(0));
    CHECK(s.Find(glm::vec3(0), o).x == Approx(4));
    REQUIRE_FALSE(s.Guides().empty());
    for (const auto& g : s.Guides()) {
        CHECK(std::max(g.from.y, g.to.y) == Approx(60));
    }

    // One across the yard snaps in a small layout...
    std::vector<Box> others{ MakeBox({ 2, 900, 0 }, { 20, 20, 0 }) };
    s.Begin(MakeBox({ 0, 0, 0 }, { 20, 20, 0 }), others, glm::vec3(0));
    CHECK(s.Find(glm::vec3(0), o).x == Approx(2));
    // ...but not past a crowd of closer ones, none of which line up
    for (int i = 0; i < 8; i++) {
        others.push_back(MakeBox({ 60, i * 30.0f, 0 }, { 20, 20, 0 }));
    }
    s.Begin(MakeBox({ 0, 0, 0 }, { 20, 20, 0 }), others, glm::vec3(0));
    CHECK(s.Find(glm::vec3(0), o).x == 0.0f);
    CHECK(s.Guides().empty());
    // Closeness is judged from where the drag is now
    CHECK(s.Find({ 0, 880, 0 }, o).x == Approx(2));
}

TEST_CASE("Only the axes a drag moves along snap", "[layoutalign]") {
    Snapper s;
    s.Begin(MakeBox({ 0, 0, 0 }, { 20, 20, 20 }), { MakeBox({ 1, 2, 3 }, { 20, 20, 20 }) }, glm::vec3(0));
    auto o = Models(5);
    CHECK(s.Find(glm::vec3(0), o) == glm::vec3(1, 2, 3));
    o.axes = glm::bvec3(false, true, false);
    CHECK(s.Find(glm::vec3(0), o) == glm::vec3(0, 2, 0));
}

TEST_CASE("The grid catches what no model does", "[layoutalign]") {
    Snapper s;
    s.Begin(MakeBox({ 7, 0, 0 }, { 20, 20, 0 }), { MakeBox({ 104, 0, 0 }, { 20, 20, 0 }) }, glm::vec3(7, 0, 0));
    auto o = Models(5);
    o.gridSpacing = 50;
    o.axes = glm::bvec3(true, false, false);
    CHECK(7 + 95 + s.Find({ 95, 0, 0 }, o).x == Approx(104));  // the model is nearer than the tolerance
    CHECK(s.Guides().size() > 0);
    CHECK(7 + 160 + s.Find({ 160, 0, 0 }, o).x == Approx(150)); // the anchor lands on the grid
    CHECK(s.Guides().empty());
}

TEST_CASE("A guide runs across both models at the line they share", "[layoutalign]") {
    Snapper s;
    s.Begin(MakeBox({ 0, 0, 0 }, { 20, 20, 0 }),
            { MakeBox({ 300, 900, 0 }, { 60, 40, 0 }), MakeBox({ 300, 200, 0 }, { 60, 40, 0 }) }, glm::vec3(0));
    auto o = Models(4);
    o.axes = glm::bvec3(true, false, false);
    const glm::vec3 off = s.Find({ 279, 0, 0 }, o); // left edge 269, theirs 270
    CHECK(off.x == Approx(1));
    REQUIRE(s.Guides().size() == 1);
    const auto g = s.Guides()[0];
    CHECK(g.from.x == Approx(270));
    CHECK(g.to.x == Approx(270));
    // To the nearer of the two that match
    CHECK(std::min(g.from.y, g.to.y) == Approx(-10));
    CHECK(std::max(g.from.y, g.to.y) == Approx(220));

    // The same size: both edges and the centre line up, each once
    s.Begin(MakeBox({ 0, 0, 0 }, { 20, 20, 0 }), { MakeBox({ 0, 100, 0 }, { 20, 20, 0 }) }, glm::vec3(0));
    s.Find({ 1, 0, 0 }, o);
    CHECK(s.Guides().size() == 3);
}

TEST_CASE("Slow drags get off a grid line", "[layoutalign]") {
    Snapper s;
    s.Begin(Box(), {}, glm::vec3(0));
    Options o;
    o.gridSpacing = 100;
    float at = 0;
    for (int i = 0; i < 49; i++) {
        at += s.Step({ 1, 0, 0 }, o).x;
    }
    CHECK(at == 0.0f);
    for (int i = 0; i < 2; i++) {
        at += s.Step({ 1, 0, 0 }, o).x;
    }
    CHECK(at == Approx(100));
    for (int i = 0; i < 60; i++) {
        at += s.Step({ -1, 0, 0 }, o).x;
    }
    CHECK(at == Approx(0));
}

TEST_CASE("Handle drags snap to other models in every view", "[layoutalign][handles][ortho]") {
    const bool ortho = GENERATE(true, false);
    struct Case {
        float x, y;
        Axis axis;
    };
    for (const Case c : { Case{ 0, 0, Axis::X }, Case{ 0, 0, Axis::Y }, Case{ 90, 0, Axis::X }, Case{ 90, 0, Axis::Z }, Case{ 0, 90, Axis::Y },
                          Case{ 0, 90, Axis::Z }, Case{ 25, 30, Axis::X }, Case{ 25, 30, Axis::Z } }) {
        CAPTURE(ortho, c.x, c.y, (int)c.axis);
        View v(c.x, c.y, ortho);
        const glm::vec3 along = handles::AxisVector(c.axis);
        const std::vector<Box> others{ MakeBox(along * 203.0f, { 10, 10, 10 }) };

        auto drag = [&](auto& loc, const handles::Id& id, const glm::vec3& grab, const Box& moving) {
            auto s = loc.CreateDragSession("m", id, v.Ray(grab));
            REQUIRE(s);
            Snapper snap;
            int begins = 0;
            auto begin = [&](const handles::SnapSubject& subject) {
                begins++;
                snap.Begin(moving, others, subject.point);
            };
            LayoutAlign::UpdateSnapped(*s, v.Ray(grab + along * 100.0f), Modifier::None, snap, Models(6), begin);
            CHECK(snap.Guides().empty());
            const auto r = LayoutAlign::UpdateSnapped(*s, v.Ray(grab + along * 199.0f), Modifier::None, snap, Models(6), begin);
            CHECK(r != handles::UpdateResult::Unchanged);
            CHECK(begins == 1);
            CHECK_FALSE(snap.Guides().empty());
            return s;
        };
        const int a = (int)c.axis;

        BoxedScreenLocation b;
        b.SetRenderSize(10, 10, 10);
        b.SetWorldPosition(glm::vec3(0));
        auto s = drag(b, Arrow(c.axis), along * 30.0f, MakeBox(glm::vec3(0), { 10, 10, 10 }));
        CHECK(b.GetWorldPosition()[a] == Approx(203).margin(0.1));
        s->Revert();
        CHECK(b.GetWorldPosition()[a] == Approx(0).margin(0.1));

        // The end of a line goes to the centre; its start stays put.
        TwoPointScreenLocation t;
        t.SetRenderSize(10, 1, 0);
        t.SetWorldPosition(glm::vec3(0));
        t.SetX2(0.0f);
        t.SetY2(0.0f);
        t.SetZ2(0.0f);
        t.PrepareToDraw(true, true);
        Box point;
        point.Add(glm::vec3(0));
        drag(t, Arrow(c.axis, END_HANDLE), along * 30.0f, point);
        const float end = glm::vec3(t.GetX2(), t.GetY2(), t.GetZ2())[a];
        CHECK((end == Approx(198).margin(0.1) || end == Approx(203).margin(0.1)));
        CHECK(t.GetWorldPosition() == glm::vec3(0));

        PolyPointScreenLocation p;
        p.SetNumPoints(2);
        p.SetDataFromString("0,0,0,10,0,0");
        p.SetWorldPosition(glm::vec3(0));
        p.Init();
        p.PrepareToDraw(true, true);
        handles::Id vertex;
        vertex.role = Role::Vertex;
        vertex.index = 0;
        p.SetActiveHandle(vertex);
        drag(p, Arrow(c.axis, 0), along * 30.0f, point);
        const float at = p.GetPoint(0)[a];
        CHECK((at == Approx(198).margin(0.1) || at == Approx(203).margin(0.1)));
    }
}

TEST_CASE("Turning a model is not snapped", "[layoutalign][handles]") {
    BoxedScreenLocation b;
    b.SetRenderSize(10, 10, 0);
    View v(0, 0);
    handles::Id ring;
    ring.role = Role::AxisRing;
    ring.axis = Axis::Y; // turns about Z
    auto s = b.CreateDragSession("m", ring, v.Ray({ 50, 0, 0 }));
    REQUIRE(s);
    Snapper snap;
    LayoutAlign::UpdateSnapped(*s, v.Ray({ 0, 50, 0 }), Modifier::None, snap, Models(6), [](const handles::SnapSubject&) { FAIL("not a move"); });
    CHECK(std::fabs(b.GetRotateZ()) > 45.0f);
}

TEST_CASE("Guides are drawn over the points they join", "[layoutalign][ortho]") {
    struct Ctx : fakegfx::FakeContext {
        glm::mat4 applied{ 1.0f };
        std::vector<fakegfx::V> drawn;
        xlGraphicsContext* ApplyMatrix(const glm::mat4& m) override {
            applied = applied * m;
            return this;
        }
        xlGraphicsContext* drawTriangles(xlVertexColorAccumulator* v, int s, int c) override {
            const auto& rec = static_cast<fakegfx::RecCVA*>(v)->v;
            drawn.insert(drawn.end(), rec.begin(), rec.end());
            return this;
        }
    };
    for (bool ortho : { true, false }) {
        View v(90, 0, ortho);
        LayoutAlign::Guide g;
        g.from = { 40, 5, -200 };
        g.to = { 40, 5, 300 };
        Ctx ctx;
        LayoutAlign::DrawGuides(&ctx, v.Matrix(), W, H, true, 2.0f, { g });
        REQUIRE(ctx.drawn.size() == 6);
        auto pixel = [](const glm::vec4& c) { return glm::vec2(c.x / c.w * W / 2, c.y / c.w * H / 2); };
        const glm::vec2 want = pixel(v.Matrix() * glm::vec4(g.from, 1.0f));
        const auto& a = ctx.drawn[0];
        const glm::vec4 clip = v.Matrix() * ctx.applied * glm::vec4(a.x, a.y, a.z, 1.0f);
        CHECK(glm::length(pixel(clip) - want) < 1.5f);
        CHECK(clip.z / clip.w > 0.0f);
        CHECK(clip.z / clip.w < 1.0f);
    }
}
