/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxBeamRenderer.h"

#include <algorithm>
#include <cmath>

#include "../../graphics/xlGraphicsAccumulators.h"

namespace DmxBeamRenderer {

static float Radians(float deg)
{
    return deg * 3.14159265358979f / 180.0f;
}

int LayerAngles(float angle, float softness, float* out_angles)
{
    softness = std::clamp(softness, 0.0f, 1.0f);
    if (softness < 0.01f) {
        out_angles[0] = angle;
        return 1;
    }
    // the light spreads both inside and outside the hard edge
    const float inner = angle * (1.0f - 0.35f * softness);
    const float outer = angle * (1.0f + 0.6f * softness);
    for (int i = 0; i < SOFT_LAYERS; ++i) {
        out_angles[i] = inner + (outer - inner) * (float)i / (float)(SOFT_LAYERS - 1);
    }
    return SOFT_LAYERS;
}

static xlColor LayerColor(const xlColor& color, int layers)
{
    xlColor c(color);
    c.alpha = (uint8_t)std::lround((float)color.alpha / (float)layers);
    return c;
}

void AddCone(xlVertexColorAccumulator* vac, const xlColor& color, float length, float angle, float softness,
             const std::function<glm::vec3(const glm::vec3&)>& xform)
{
    float angles[SOFT_LAYERS];
    int layers = LayerAngles(angle, softness, angles);
    xlColor apex_color = LayerColor(color, layers);
    xlColor end_color(apex_color);
    end_color.alpha = 0;

    const glm::vec3 apex = xform(glm::vec3(0.0f, 0.0f, 0.0f));
    for (int l = 0; l < layers; ++l) {
        float half = Radians(std::min(angles[l], 179.0f) / 2.0f);
        float x = std::cos(half) * length;
        float r = std::sin(half) * length;
        glm::vec3 ring[CONE_SEGMENTS];
        for (int i = 0; i < CONE_SEGMENTS; ++i) {
            float a = 2.0f * 3.14159265358979f * (float)i / (float)CONE_SEGMENTS;
            ring[i] = xform(glm::vec3(x, r * std::cos(a), r * std::sin(a)));
        }
        for (int i = 0; i < CONE_SEGMENTS; ++i) {
            const glm::vec3& e1 = ring[i];
            const glm::vec3& e2 = ring[(i + 1) % CONE_SEGMENTS];
            vac->AddVertex(e1.x, e1.y, e1.z, end_color);
            vac->AddVertex(e2.x, e2.y, e2.z, end_color);
            vac->AddVertex(apex.x, apex.y, apex.z, apex_color);
        }
    }
}

void AddFan(xlVertexColorAccumulator* vac, const xlColor& color, float length, float direction, float angle, float softness)
{
    float angles[SOFT_LAYERS];
    int layers = LayerAngles(angle, softness, angles);
    xlColor apex_color = LayerColor(color, layers);
    xlColor end_color(apex_color);
    end_color.alpha = 0;
    for (int l = 0; l < layers; ++l) {
        float a1 = Radians(direction - angles[l] / 2.0f);
        float a2 = Radians(direction + angles[l] / 2.0f);
        vac->AddVertex(0, 0, 0, apex_color);
        vac->AddVertex(std::cos(a1) * length, std::sin(a1) * length, 0, end_color);
        vac->AddVertex(std::cos(a2) * length, std::sin(a2) * length, 0, end_color);
    }
}

xlColor ApplyOpenness(const xlColor& color, float openness)
{
    openness = std::clamp(openness, 0.0f, 1.0f);
    xlColor c(color);
    c.red = (uint8_t)std::lround(color.red * openness);
    c.green = (uint8_t)std::lround(color.green * openness);
    c.blue = (uint8_t)std::lround(color.blue * openness);
    return c;
}

} // namespace DmxBeamRenderer
