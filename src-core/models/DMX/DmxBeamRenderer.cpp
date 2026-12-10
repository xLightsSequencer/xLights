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
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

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

void AddGoboCone(xlVertexColorAccumulator* vac, const xlColor& color, float length, float angle, float softness,
                 const GoboMask& mask, const std::function<glm::vec3(const glm::vec3&)>& xform,
                 int disc_rings, int disc_sectors, bool project)
{
    const int rings = std::max(2, disc_rings);
    const int sectors = std::max(3, disc_sectors);
    softness = std::clamp(softness, 0.0f, 1.0f);
    // a soft beam spreads wider, as the plain cone's outer layer does
    float spread = angle * (1.0f + 0.3f * softness);
    float half = Radians(std::min(spread, 179.0f) / 2.0f);
    const float far_x = std::cos(half) * length;
    const float radius = std::sin(half) * length;
    constexpr float TWO_PI = 2.0f * 3.14159265358979f;

    auto point = [&](float f, float a) {
        return xform(glm::vec3(far_x, radius * f * std::cos(a), radius * f * std::sin(a)));
    };

    // sample the disc grid once; ring 0 is the centre
    std::vector<float> sampleGrid((size_t)(rings + 1) * (size_t)sectors);
    auto samples = [&](int r) { return &sampleGrid[(size_t)r * (size_t)sectors]; };
    float total = 0.0f;
    int count = 0;
    for (int r = 0; r <= rings; ++r) {
        float f = (float)r / (float)rings;
        for (int s = 0; s < sectors; ++s) {
            float a = TWO_PI * (float)s / (float)sectors;
            // the edge itself sits just inside the gobo's aperture
            float sf = std::min(f, 0.995f);
            float m = std::clamp(mask(sf * std::cos(a), sf * std::sin(a)), 0.0f, 1.0f);
            samples(r)[s] = m;
            total += m;
            ++count;
        }
    }
    const float average = total / (float)count;
    auto soft = [&](float m) {
        return m + (average - m) * softness * 0.8f;
    };

    // rays: nested cones whose sectors carry the light the gobo lets through there
    const float ray_alpha = (float)color.alpha * 2.0f / (float)RAY_RINGS;
    xlColor end_color(color);
    end_color.alpha = 0;
    const glm::vec3 apex = xform(glm::vec3(0.0f, 0.0f, 0.0f));
    for (int r = 1; r <= RAY_RINGS; ++r) {
        float f = (float)r / (float)RAY_RINGS;
        float fm = ((float)r - 0.5f) / (float)RAY_RINGS;
        for (int s = 0; s < RAY_SECTORS; ++s) {
            float a1 = TWO_PI * (float)s / (float)RAY_SECTORS;
            float a2 = TWO_PI * (float)(s + 1) / (float)RAY_SECTORS;
            float am = (a1 + a2) * 0.5f;
            float m = soft(std::clamp(mask(fm * std::cos(am), fm * std::sin(am)), 0.0f, 1.0f));
            xlColor c(color);
            c.alpha = (uint8_t)std::clamp((int)std::lround(ray_alpha * m), 0, 255);
            glm::vec3 e1 = point(f, a1);
            glm::vec3 e2 = point(f, a2);
            vac->AddVertex(e1.x, e1.y, e1.z, end_color);
            vac->AddVertex(e2.x, e2.y, e2.z, end_color);
            vac->AddVertex(apex.x, apex.y, apex.z, c);
        }
    }

    if (!project) {
        return;
    }
    // the pattern where the beam lands
    auto disc_color = [&](int r, int s) {
        xlColor c(color);
        c.alpha = (uint8_t)std::clamp((int)std::lround((float)color.alpha * PROJECTION_ALPHA * soft(samples(r)[s % sectors])), 0, 255);
        return c;
    };
    float centre = 0.0f;
    for (int s = 0; s < sectors; ++s) {
        centre += samples(0)[s];
    }
    xlColor centre_color(color);
    centre_color.alpha = (uint8_t)std::clamp((int)std::lround((float)color.alpha * PROJECTION_ALPHA * soft(centre / (float)sectors)), 0, 255);
    const glm::vec3 c0 = point(0.0f, 0.0f);
    for (int s = 0; s < sectors; ++s) {
        float a1 = TWO_PI * (float)s / (float)sectors;
        float a2 = TWO_PI * (float)(s + 1) / (float)sectors;
        float f = 1.0f / (float)rings;
        glm::vec3 p1 = point(f, a1);
        glm::vec3 p2 = point(f, a2);
        vac->AddVertex(c0.x, c0.y, c0.z, centre_color);
        vac->AddVertex(p1.x, p1.y, p1.z, disc_color(1, s));
        vac->AddVertex(p2.x, p2.y, p2.z, disc_color(1, s + 1));
    }
    for (int r = 1; r < rings; ++r) {
        float f1 = (float)r / (float)rings;
        float f2 = (float)(r + 1) / (float)rings;
        for (int s = 0; s < sectors; ++s) {
            float a1 = TWO_PI * (float)s / (float)sectors;
            float a2 = TWO_PI * (float)(s + 1) / (float)sectors;
            glm::vec3 p11 = point(f1, a1), p12 = point(f1, a2);
            glm::vec3 p21 = point(f2, a1), p22 = point(f2, a2);
            xlColor c11 = disc_color(r, s), c12 = disc_color(r, s + 1);
            xlColor c21 = disc_color(r + 1, s), c22 = disc_color(r + 1, s + 1);
            vac->AddVertex(p11.x, p11.y, p11.z, c11);
            vac->AddVertex(p21.x, p21.y, p21.z, c21);
            vac->AddVertex(p22.x, p22.y, p22.z, c22);
            vac->AddVertex(p11.x, p11.y, p11.z, c11);
            vac->AddVertex(p22.x, p22.y, p22.z, c22);
            vac->AddVertex(p12.x, p12.y, p12.z, c12);
        }
    }
}

float PrismSpread(float angle)
{
    return std::clamp(angle * 0.7f, 4.0f, 20.0f);
}

void AddBeam(xlVertexColorAccumulator* vac, const xlColor& color, float length, float angle, float softness,
             const BeamLook& look, const std::function<glm::vec3(const glm::vec3&)>& xform)
{
    const bool prism = look.facets >= 2;
    const bool split = look.split > 0.0f && look.split < 1.0f;
    // the facets share the light, but each is still a visible beam
    xlColor base(color);
    xlColor second(look.split_color);
    if (prism) {
        float share = std::min(1.0f, 2.0f / (float)look.facets);
        base.alpha = (uint8_t)std::lround(color.alpha * share);
        second.alpha = base.alpha;
    } else {
        second.alpha = color.alpha;
    }
    if (look.split >= 1.0f) {
        base = second;
    }

    auto drawOne = [&](const std::function<glm::vec3(const glm::vec3&)>& fx) {
        const int rings = prism || split ? PART_DISC_RINGS : DISC_RINGS;
        const int sectors = prism || split ? PART_DISC_SECTORS : DISC_SECTORS;
        if (split) {
            // the wheel's edge crosses the beam as a straight line, a little
            // soft so it doesn't alias
            const float boundary = 1.0f - 2.0f * look.split;
            auto first = [&](float x) { return std::clamp((boundary - x) / 0.1f + 0.5f, 0.0f, 1.0f); };
            const bool project = (bool)look.gobo;
            AddGoboCone(vac, base, length, angle, softness,
                        [&](float x, float y) { return first(x) * (look.gobo ? look.gobo(x, y) : 1.0f); }, fx, rings, sectors, project);
            AddGoboCone(vac, second, length, angle, softness,
                        [&](float x, float y) { return (1.0f - first(x)) * (look.gobo ? look.gobo(x, y) : 1.0f); }, fx, rings, sectors, project);
        } else if (look.gobo) {
            AddGoboCone(vac, base, length, angle, softness, look.gobo, fx, rings, sectors);
        } else {
            AddCone(vac, base, length, angle, softness, fx);
        }
    };
    if (!prism) {
        drawOne(xform);
        return;
    }
    const float spread = PrismSpread(angle);
    for (int k = 0; k < look.facets; ++k) {
        // which way this facet's beam leans, and how far
        float dir_deg = look.prism_deg;
        float lean = spread;
        if (look.linear) {
            lean = spread * (2.0f * (float)k / (float)(look.facets - 1) - 1.0f);
        } else {
            dir_deg += 360.0f * (float)k / (float)look.facets;
        }
        float dir = Radians(dir_deg);
        glm::vec3 axis(0.0f, -std::sin(dir), std::cos(dir));
        glm::mat4 lean_m = glm::rotate(glm::mat4(1.0f), Radians(lean), axis);
        drawOne([&](const glm::vec3& p) { return xform(glm::vec3(lean_m * glm::vec4(p, 1.0f))); });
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

void AddFlatBeam(xlVertexColorAccumulator* vac, const xlColor& color, float length, float direction, float angle,
                 float softness, const BeamLook& look)
{
    const bool prism = look.facets >= 2;
    const bool split = look.split > 0.0f && look.split < 1.0f;
    if (!prism && !split && !look.gobo) {
        AddFan(vac, look.split >= 1.0f ? look.split_color : color, length, direction, angle, softness);
        return;
    }
    xlColor base(color);
    xlColor second(look.split_color);
    second.alpha = color.alpha;
    if (prism) {
        float share = std::min(1.0f, 2.0f / (float)look.facets);
        base.alpha = (uint8_t)std::lround(color.alpha * share);
        second.alpha = base.alpha;
    }
    if (look.split >= 1.0f) {
        base = second;
    }

    // how much of each colour gets out along each slice across the beam
    float through[FLAT_SLICES];
    float first_w[FLAT_SLICES];
    const float boundary = 1.0f - 2.0f * look.split;
    for (int s = 0; s < FLAT_SLICES; ++s) {
        const float x = -1.0f + 2.0f * ((float)s + 0.5f) / (float)FLAT_SLICES;
        first_w[s] = split ? std::clamp((boundary - x) / 0.1f + 0.5f, 0.0f, 1.0f) : 1.0f;
        through[s] = 1.0f;
        if (look.gobo) {
            // seen from the side, the light along a line through the beam adds up
            constexpr int DEPTH = 8;
            const float h = std::sqrt(std::max(0.0f, 1.0f - x * x));
            float sum = 0.0f;
            for (int d = 0; d < DEPTH; ++d) {
                sum += look.gobo(x, -h + 2.0f * h * ((float)d + 0.5f) / (float)DEPTH);
            }
            through[s] = sum / (float)DEPTH;
        }
    }

    float angles[SOFT_LAYERS];
    const int layers = LayerAngles(angle, softness, angles);
    const float spread = PrismSpread(angle);
    const int beams = prism ? look.facets : 1;
    for (int k = 0; k < beams; ++k) {
        // a ring of facets seen side on lands spread across the plane; a row
        // turns out of the plane as the prism rotates
        float lean = 0.0f;
        if (prism) {
            if (look.linear) {
                lean = spread * (2.0f * (float)k / (float)(look.facets - 1) - 1.0f) * std::cos(Radians(look.prism_deg));
            } else {
                lean = spread * std::cos(Radians(look.prism_deg + 360.0f * (float)k / (float)look.facets));
            }
        }
        const float dir = direction + lean;
        for (int part = 0; part < (split ? 2 : 1); ++part) {
            const xlColor apex = LayerColor(part == 0 ? base : second, layers);
            for (int l = 0; l < layers; ++l) {
                for (int s = 0; s < FLAT_SLICES; ++s) {
                    float w = through[s] * (part == 0 ? first_w[s] : 1.0f - first_w[s]);
                    if (w <= 0.002f) {
                        continue;
                    }
                    xlColor c(apex);
                    c.alpha = (uint8_t)std::lround(apex.alpha * w);
                    xlColor end(c);
                    end.alpha = 0;
                    const float t0 = -1.0f + 2.0f * (float)s / (float)FLAT_SLICES;
                    const float t1 = t0 + 2.0f / (float)FLAT_SLICES;
                    const float a1 = Radians(dir + t0 * angles[l] / 2.0f);
                    const float a2 = Radians(dir + t1 * angles[l] / 2.0f);
                    vac->AddVertex(0, 0, 0, c);
                    vac->AddVertex(std::cos(a1) * length, std::sin(a1) * length, 0, end);
                    vac->AddVertex(std::cos(a2) * length, std::sin(a2) * length, 0, end);
                }
            }
        }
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
