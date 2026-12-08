#version 450
// Procedural smoke / vapour puff (xlProceduralKind::Vapor), drawn on
// texture.vert quads. Keep in step with MetalShaders.metal and
// xlOGL3GraphicsContext.cpp.
#include "procedural.glsl"

layout(location = 0) in vec4 vColor;
layout(location = 1) in vec2 vTex;

layout(location = 0) out vec4 outColor;

// Each puff's texture coordinates carry its own pattern seed and density as
// whole-number offsets (xlPackVaporUV), so one draw holds a whole cloud.
vec4 procVapor(vec2 uv, float t, float seed, float intensity, vec4 tint) {
    vec2 cell = floor(uv * 0.5);
    vec2 lp = uv - 2.0 * cell;
    float s = seed + fract(cell.x * 0.618) * 10.0;
    float dens = cell.y / 255.0 * intensity;
    vec2 q = (lp - 0.5) * 2.0;
    float n = procFbm(q * 1.6 + vec2(s * 3.7, s * 1.3 - t * 0.35));
    float n2 = procFbm(q * 3.1 + vec2(-s * 2.1 + t * 0.2, s * 4.9));
    float r = length(q + (vec2(n, n2) - 0.5) * 0.5);
    float edge = 0.8 + (n - 0.5) * 0.35;
    float body = 1.0 - smoothstep(edge * 0.2, edge, r);
    float a = clamp(body * (0.45 + 0.9 * n2) * dens, 0.0, 1.0) * tint.a;
    // Lit from above. Premultiplied, and it covers what is behind it.
    float shade = 0.72 + 0.28 * lp.y + 0.15 * (n2 - 0.5);
    return vec4(tint.rgb * shade * a, a);
}

void main() {
    vec4 c = procVapor(vTex, p.time, p.seed, p.intensity, p.tint);
    if (c.a < 0.004) discard;
    outColor = c;
}
