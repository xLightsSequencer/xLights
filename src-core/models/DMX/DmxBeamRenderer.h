#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <functional>

#include <glm/glm.hpp>

#include "../../utils/Color.h"

class xlVertexColorAccumulator;

// The translucent light beam the moving heads draw. Both shapes run from the
// apex at the origin, bright at the apex and transparent at the far end. Each
// triangle is (edge, edge, apex). A soft beam (0 < softness <= 1) is drawn as
// nested layers that share the light, so its edge fades out instead of
// stopping hard.
namespace DmxBeamRenderer {
    constexpr int CONE_SEGMENTS = 16;
    constexpr int SOFT_LAYERS = 3;

    // Layer count and per-layer angles for a beam of `angle` degrees.
    int LayerAngles(float angle, float softness, float* out_angles);

    // 3D cone along local +X, `angle` the full angle in degrees. `xform` maps a
    // local point to model coordinates (pan/tilt rotation, beam offset).
    void AddCone(xlVertexColorAccumulator* vac, const xlColor& color, float length, float angle, float softness,
                 const std::function<glm::vec3(const glm::vec3&)>& xform);

    // Flat fan in the XY plane centred on `direction` degrees.
    void AddFan(xlVertexColorAccumulator* vac, const xlColor& color, float length, float direction, float angle, float softness);

    // Scale a beam colour by the shutter's openness (0..1).
    xlColor ApplyOpenness(const xlColor& color, float openness);
}
