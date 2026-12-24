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

#include <cmath>

#include <glm/glm.hpp>

#include "render/ViewpointMgr.h"

using Catch::Matchers::WithinAbs;

TEST_CASE("A 3D pan moves the scene with the pointer at any rotation", "[camera]") {
    const float angleX = GENERATE(0.0f, 20.0f, 60.0f, 90.0f, 180.0f, 270.0f, 300.0f);
    const float angleY = GENERATE(0.0f, 35.0f, 90.0f, 200.0f);
    const float angleZ = GENERATE(0.0f, 25.0f, 180.0f);
    const float height = GENERATE(500.0f, 1600.0f);
    const float distance = GENERATE(-2000.0f, -600.0f);
    CAPTURE(angleX, angleY, angleZ, height, distance);

    PreviewCamera cam(true);
    cam.SetAngleX(angleX);
    cam.SetAngleY(angleY);
    cam.SetAngleZ(angleZ);
    cam.SetZoom(0.5f);
    cam.SetDistance(distance);
    cam.SetPanX(12.0f);
    cam.SetPanY(-7.0f);
    cam.SetPanZ(30.0f);

    const glm::vec4 point(100.0f, 50.0f, -25.0f, 1.0f);
    const glm::vec4 before = cam.GetViewMatrix() * point;
    cam.PanByScreenDelta(10.0f, 4.0f, height);
    const glm::vec4 moved = cam.GetViewMatrix() * point - before;

    // The view has y up, the pointer y down; the window shows a 45 degree slice of the pivot's plane
    const double unit = -distance * 0.5 * 2.0 * std::tan(glm::radians(22.5)) / height;
    CHECK_THAT(moved.x, WithinAbs(10.0 * unit, 0.01));
    CHECK_THAT(moved.y, WithinAbs(-4.0 * unit, 0.01));
    CHECK_THAT(moved.z, WithinAbs(0.0, 0.01));
}
