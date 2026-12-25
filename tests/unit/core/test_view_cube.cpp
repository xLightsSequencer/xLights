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
#include <set>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "render/ViewCube.h"
#include "render/ViewpointMgr.h"
#include "test_modelcore_fakegfx.h"

using Catch::Matchers::WithinAbs;
using namespace ViewCube;

namespace {
const Placement PLACE{ 300.0f, 200.0f, 50.0f };

PreviewCamera CameraAt(const Angles& a) {
    PreviewCamera cam(true);
    cam.SetAngleX(a.x);
    cam.SetAngleY(a.y);
    cam.SetAngleZ(a.z);
    return cam;
}

// Keeps what Draw sends, with the matrix it asked for.
struct CubeContext : fakegfx::FakeContext {
    glm::mat4 applied{ 1.0f };
    std::vector<fakegfx::V> solids;
    xlGraphicsContext* ApplyMatrix(const glm::mat4& m) override {
        applied = applied * m;
        return this;
    }
    xlGraphicsContext* drawTriangles(xlVertexColorAccumulator* v, int s, int c) override {
        const auto& rec = static_cast<fakegfx::RecCVA*>(v)->v;
        solids.insert(solids.end(), rec.begin(), rec.end());
        return fakegfx::FakeContext::drawTriangles(v, s, c);
    }
};
}

TEST_CASE("The view cube has 6 faces, 12 edges and 8 corners", "[viewcube]") {
    const auto& all = Regions();
    REQUIRE(all.size() == (size_t)REGION_COUNT);
    int kinds[4] = {};
    std::set<std::string> names;
    for (size_t i = 0; i < all.size(); i++) {
        kinds[(all[i].x != 0) + (all[i].y != 0) + (all[i].z != 0)]++;
        CHECK(RegionIndex(all[i]) == (int)i);
        if (!FaceName(all[i]).empty()) {
            names.insert(FaceName(all[i]));
        }
    }
    CHECK(kinds[1] == 6);
    CHECK(kinds[2] == 12);
    CHECK(kinds[3] == 8);
    CHECK(names == std::set<std::string>{ "Front", "Back", "Left", "Right", "Top", "Bottom" });
    CHECK(RegionIndex({ 0, 0, 0 }) == -1);
}

TEST_CASE("Clicking a side of the view cube turns the real camera to face it", "[viewcube]") {
    for (const auto& r : Regions()) {
        CAPTURE(r.x, r.y, r.z);
        const Angles a = AnglesFor(r);
        CHECK(a.x == std::round(a.x));
        CHECK(a.y == std::round(a.y));

        PreviewCamera cam = CameraAt(a);
        const glm::mat3 view(cam.GetViewMatrix());
        const glm::vec3 seen = view * glm::normalize(glm::vec3(r.x, r.y, r.z));
        CHECK(seen.z > 0.9999f); // within the whole-degree rounding of a corner
        CHECK((view * glm::vec3(0.0f, 1.0f, 0.0f)).y > -0.0001f); // never upside down

        const auto hit = HitTest(a, PLACE, PLACE.centerX, PLACE.centerY);
        REQUIRE(hit);
        CHECK(*hit == r);
    }
}

TEST_CASE("The default views are the way round the layout is", "[viewcube]") {
    CHECK(AnglesFor({ 0, 0, 1 }).x == 0.0f);
    CHECK(AnglesFor({ 0, 0, 1 }).y == 0.0f);

    // From above, the front of the layout is at the bottom and its right on the right
    PreviewCamera top = CameraAt(AnglesFor({ 0, 1, 0 }));
    const glm::mat3 view(top.GetViewMatrix());
    CHECK((view * glm::vec3(0.0f, 0.0f, 1.0f)).y < -0.99f);
    CHECK((view * glm::vec3(1.0f, 0.0f, 0.0f)).x > 0.99f);

    // The cube agrees: from the front, the strip right of the face is its right edge
    const Angles front = AnglesFor({ 0, 0, 1 });
    CHECK(HitTest(front, PLACE, PLACE.centerX + 42.0f, PLACE.centerY) == Region{ 1, 0, 1 });
    CHECK(HitTest(front, PLACE, PLACE.centerX, PLACE.centerY - 42.0f) == Region{ 0, 1, 1 });
    CHECK(HitTest(front, PLACE, PLACE.centerX - 40.0f, PLACE.centerY + 40.0f) == Region{ -1, -1, 1 });
}

TEST_CASE("View cube hit testing covers the cube once and nothing outside it", "[viewcube]") {
    const Angles a{ GENERATE(0.0f, 20.0f, 100.0f, 300.0f), GENERATE(5.0f, 45.0f, 215.0f), GENERATE(0.0f, 30.0f) };
    CAPTURE(a.x, a.y, a.z);
    for (const auto& poly : VisiblePolygons(a, PLACE)) {
        glm::vec2 mid(0.0f);
        for (const auto& p : poly.points) {
            mid += p / (float)poly.points.size();
        }
        const auto hit = HitTest(a, PLACE, mid.x, mid.y);
        REQUIRE(hit);
        CHECK(*hit == poly.region);
    }
    CHECK_FALSE(HitTest(a, PLACE, PLACE.centerX + 90.0f, PLACE.centerY));
    CHECK_FALSE(HitTest(a, PLACE, PLACE.centerX + 80.0f, PLACE.centerY + 80.0f));
}

TEST_CASE("The view cube turns the short way round and lands exactly", "[viewcube]") {
    const Angles from{ 350.0f, 10.0f, 40.0f };
    const Angles to{ 20.0f, 270.0f, 0.0f };
    const Angles mid = Interpolate(from, to, 0.5f);
    CHECK_THAT(mid.x, WithinAbs(5.0f, 0.001f));
    CHECK_THAT(mid.y, WithinAbs(320.0f, 0.001f));
    CHECK_THAT(mid.z, WithinAbs(20.0f, 0.001f));
    CHECK(Interpolate(from, to, 0.0f).x == 350.0f);
    const Angles end = Interpolate(from, to, 1.5f);
    CHECK(end.x == to.x);
    CHECK(end.y == to.y);
    CHECK(end.z == to.z);
}

TEST_CASE("The view cube keeps to its corner and gives up a tiny window", "[viewcube]") {
    const auto tr = Place(1000.0f, 800.0f, 26.0f, Corner::TOP_RIGHT);
    REQUIRE(tr);
    CHECK(tr->centerX > 900.0f);
    CHECK(tr->centerX < 1000.0f - 26.0f * 1.75f);
    CHECK(tr->centerY < 100.0f);
    const auto bl = Place(1000.0f, 800.0f, 26.0f, Corner::BOTTOM_LEFT);
    REQUIRE(bl);
    CHECK(bl->centerX < 100.0f);
    CHECK(bl->centerY > 700.0f);
    CHECK_FALSE(Place(150.0f, 800.0f, 26.0f, Corner::TOP_RIGHT));
    CHECK_FALSE(Place(1000.0f, 100.0f, 26.0f, Corner::TOP_RIGHT));
}

TEST_CASE("The view cube is drawn where it is hit, in front of the scene", "[viewcube]") {
    const float w = 1000.0f;
    const float h = 800.0f;
    const float zoom = GENERATE(0.1f, 1.0f, 10.0f);
    PreviewCamera cam = CameraAt({ 25.0f, 330.0f, 0.0f });
    cam.SetZoom(zoom);
    cam.SetPanX(1500.0f);
    const glm::mat4 projView = glm::perspective(glm::radians(45.0f), w / h, 1.0f, 200000.0f) * cam.GetViewMatrix();
    const Angles a{ cam.GetAngleX(), cam.GetAngleY(), cam.GetAngleZ() };
    const auto place = Place(w, h, 26.0f, Corner::TOP_RIGHT);
    REQUIRE(place);
    const Region lit{ 0, 0, 1 };

    CubeContext ctx;
    fakegfx::FakeTexture font;
    Draw(&ctx, projView, w, h, a, *place, lit, &font);

    CHECK(ctx.textures == 4); // the face names together, and X, Y, Z
    REQUIRE_FALSE(ctx.solids.empty());
    int litVertices = 0;
    glm::vec2 litMid(0.0f);
    for (const auto& v : ctx.solids) {
        const glm::vec4 clip = projView * ctx.applied * glm::vec4(v.x, v.y, v.z, 1.0f);
        REQUIRE(clip.w > 0.0f);
        const glm::vec3 ndc = glm::vec3(clip) / clip.w;
        CHECK_THAT((ndc.x + 1.0f) * w * 0.5f, WithinAbs(v.x, 1.0f));
        CHECK_THAT((1.0f - ndc.y) * h * 0.5f, WithinAbs(v.y, 1.0f));
        CHECK(ndc.z > 0.0f); // Metal and Vulkan clip at 0
        CHECK(ndc.z < 0.1f); // nearer than anything a few units from the camera
        if (v.c.blue == 255 && v.c.red == 92 && v.c.green == 108) {
            litVertices++;
            litMid += glm::vec2(v.x, v.y);
        }
    }
    REQUIRE(litVertices == 6);
    litMid /= 6.0f;
    CHECK(HitTest(a, *place, litMid.x, litMid.y) == lit);
}

TEST_CASE("A plain turn leaves the pan and zoom alone", "[viewcube]") {
    PreviewCamera cam = CameraAt({ 20.0f, 5.0f, 0.0f });
    cam.SetPanX(300.0f);
    cam.SetZoom(0.4f);
    Turn turn;
    turn.Start(cam, { 1, 0, 0 }, std::nullopt, 1.5f);
    CHECK(turn.Step(cam, 100.0f) == Turn::State::MOVING);
    CHECK(cam.GetAngleY() != 5.0f);
    CHECK(turn.Step(cam, 400.0f) == Turn::State::ARRIVED);
    CHECK(cam.GetAngleX() == AnglesFor({ 1, 0, 0 }).x);
    CHECK(cam.GetAngleY() == AnglesFor({ 1, 0, 0 }).y);
    CHECK(cam.GetPanX() == 300.0f);
    CHECK(cam.GetZoom() == 0.4f);
}

TEST_CASE("A framing turn centres and fits the bounds from every side", "[viewcube]") {
    const Bounds box{ { 500.0f, 100.0f, -50.0f }, { 700.0f, 400.0f, 250.0f } };
    const float aspect = GENERATE(0.5f, 1.8f);
    const glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 1.0f, 200000.0f);
    for (const auto& r : Regions()) {
        CAPTURE(r.x, r.y, r.z, aspect);
        PreviewCamera cam = CameraAt({ 20.0f, 5.0f, 0.0f });
        cam.SetPanX(-3000.0f);
        cam.SetZoom(4.0f);
        cam.SetPosX(25.0f);
        Turn turn;
        turn.Start(cam, r, box, aspect);
        float zoom = cam.GetZoom();
        for (float ms = 25.0f; ms < (float)ANIMATION_MS; ms += 25.0f) {
            REQUIRE(turn.Step(cam, ms) == Turn::State::MOVING);
            CHECK(cam.GetZoom() < zoom);
            zoom = cam.GetZoom();
        }
        REQUIRE(turn.Step(cam, (float)ANIMATION_MS) == Turn::State::ARRIVED);

        const glm::mat4 pv = proj * cam.GetViewMatrix();
        const glm::vec4 mid = pv * glm::vec4((box.lo + box.hi) * 0.5f, 1.0f);
        CHECK_THAT(mid.x / mid.w, WithinAbs(0.0f, 0.02f));
        CHECK_THAT(mid.y / mid.w, WithinAbs(0.0f, 0.02f));
        float reach = 0.0f;
        for (int i = 0; i < 8; i++) {
            const glm::vec4 q = pv * glm::vec4((i & 1) ? box.hi.x : box.lo.x, (i & 2) ? box.hi.y : box.lo.y,
                                               (i & 4) ? box.hi.z : box.lo.z, 1.0f);
            REQUIRE(q.w > 0.0f);
            reach = std::max({ reach, std::fabs(q.x / q.w), std::fabs(q.y / q.w) });
        }
        CHECK(reach <= 1.0f);
        CHECK(reach > 0.25f);
    }
}

TEST_CASE("A turn gives way when something else moves the camera", "[viewcube]") {
    const Bounds box{ { 0.0f, 0.0f, 0.0f }, { 100.0f, 100.0f, 100.0f } };
    PreviewCamera cam = CameraAt({ 20.0f, 5.0f, 0.0f });
    Turn turn;
    turn.Start(cam, { 0, 1, 0 }, box, 1.0f);
    REQUIRE(turn.Step(cam, 50.0f) == Turn::State::MOVING);
    SECTION("orbited") {
        cam.SetAngleY(123.0f);
        CHECK(turn.Step(cam, 100.0f) == Turn::State::INTERRUPTED);
        CHECK(cam.GetAngleY() == 123.0f);
    }
    SECTION("zoomed") {
        cam.SetZoom(7.0f);
        CHECK(turn.Step(cam, 100.0f) == Turn::State::INTERRUPTED);
        CHECK(cam.GetZoom() == 7.0f);
    }
}
