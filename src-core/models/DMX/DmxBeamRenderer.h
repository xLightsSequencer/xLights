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

    // How much light a gobo passes at a point of the beam's cross-section,
    // x and y in -1..1 (the unit disc is the beam edge). 0..1.
    using GoboMask = std::function<float(float x, float y)>;

    // Polar grid the gobo is sampled on: the cone is drawn as RAY_RINGS nested
    // cones with per-sector light, so the gobo's shape shows as rays, and the
    // pattern is projected on a disc at the far end.
    constexpr int RAY_RINGS = 6;
    constexpr int RAY_SECTORS = 32;
    constexpr int DISC_RINGS = 24;
    constexpr int DISC_SECTORS = 96;
    constexpr int GoboVertices(int disc_rings, int disc_sectors) {
        return RAY_RINGS * RAY_SECTORS * 3 + disc_sectors * 3 + (disc_rings - 1) * disc_sectors * 6;
    }
    constexpr int GOBO_VERTICES = GoboVertices(DISC_RINGS, DISC_SECTORS);
    // a beam split by a prism or a colour boundary is drawn as several cones,
    // each on this coarser grid
    constexpr int PART_DISC_RINGS = 12;
    constexpr int PART_DISC_SECTORS = 48;
    // the projected pattern's brightness relative to the beam at the apex
    constexpr float PROJECTION_ALPHA = 0.5f;

    // the rays alone, without the projected disc
    constexpr int RAY_VERTICES = RAY_RINGS * RAY_SECTORS * 3;

    // A cone shaped by a gobo. Softness (focus, frost) blurs the pattern
    // towards its average. Adds GoboVertices(disc_rings, disc_sectors) vertices,
    // or RAY_VERTICES when `project` is false (no pattern where the beam lands:
    // a mask that is only a colour split has nothing to project).
    void AddGoboCone(xlVertexColorAccumulator* vac, const xlColor& color, float length, float angle, float softness,
                     const GoboMask& mask, const std::function<glm::vec3(const glm::vec3&)>& xform,
                     int disc_rings = DISC_RINGS, int disc_sectors = DISC_SECTORS, bool project = true);

    // Everything about a 3D beam beyond its colour, angle and softness.
    struct BeamLook {
        // gobo mask; empty = open
        GoboMask gobo;
        // a colour wheel between two slots: `split_color` fills the `split`
        // share (0..1) of the beam, the boundary running across it
        xlColor split_color;
        float split = 0.0f;
        // a prism: `facets` copies of the beam fanned out in a ring (or a row
        // when linear), turned to `prism_deg`
        int facets = 0;
        bool linear = false;
        float prism_deg = 0.0f;
    };
    // How far a prism facet's beam leans out from the axis, in degrees, for a
    // beam of `angle` degrees.
    float PrismSpread(float angle);
    // A 3D beam with its gobo, colour split and prism. Plain beams draw as AddCone.
    void AddBeam(xlVertexColorAccumulator* vac, const xlColor& color, float length, float angle, float softness,
                 const BeamLook& look, const std::function<glm::vec3(const glm::vec3&)>& xform);

    // Flat fan in the XY plane centred on `direction` degrees.
    void AddFan(xlVertexColorAccumulator* vac, const xlColor& color, float length, float direction, float angle, float softness);

    // slices across a flat beam that has a gobo, split or prism
    constexpr int FLAT_SLICES = 32;
    // The flat (2D) beam seen side on: a prism's facets fan out in the plane, a
    // gobo dims each slice by how much light gets through along that line, and
    // a split shows its two colours side by side. Plain beams are AddFan.
    void AddFlatBeam(xlVertexColorAccumulator* vac, const xlColor& color, float length, float direction, float angle,
                     float softness, const BeamLook& look);

    // Scale a beam colour by the shutter's openness (0..1).
    xlColor ApplyOpenness(const xlColor& color, float openness);
}
