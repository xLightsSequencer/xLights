#version 450
// Procedural fireball (xlProceduralKind::Fireball), drawn on texture.vert
// quads. Keep in step with MetalShaders.metal and xlOGL3GraphicsContext.cpp.
#include "procedural.glsl"

layout(location = 0) in vec4 vColor;
layout(location = 1) in vec2 vTex;

layout(location = 0) out vec4 outColor;

vec4 procFireball(vec2 uv, float t, float seed, float intensity, float aspect, vec4 tint) {
    vec2 q = (uv - 0.5) * 2.0;
    float n = procFbm(q * 1.8 + vec2(seed * 5.3, -t * 1.6));
    float n2 = procFbm(q * 3.6 + vec2(-seed * 2.7, -t * 2.9));
    float r = length(q + (vec2(n, n2) - 0.5) * 0.35);
    float edge = 0.7 + (n2 - 0.5) * 0.45;
    float body = 1.0 - smoothstep(edge * 0.55, edge, r);
    float heat = body * (0.55 + 0.7 * n) * intensity;
    heat += (1.0 - smoothstep(0.0, 0.5, r)) * 0.3 * intensity * intensity;
    heat = clamp(heat, 0.0, 1.4);
    vec3 fire = vec3(clamp(heat * 1.7, 0.0, 1.0), clamp(heat * heat * 1.3, 0.0, 1.0), clamp(heat * heat * heat * heat * 1.1, 0.0, 1.0));
    float smoke = body * 1.1 * intensity * (1.0 - intensity);
    // Premultiplied, like the flame: the fire adds light and partly covers,
    // so a cool rim over a brighter flame doesn't ring the ball. Smoke covers.
    vec3 e = fire * smoothstep(0.04, 0.35, heat);
    float sa = smoke * (1.0 - smoothstep(0.04, 0.35, heat));
    float a = clamp(0.5 * max(max(e.r, e.g), e.b) + sa, 0.0, 1.0);
    return vec4((e + vec3(0.10, 0.09, 0.08) * sa) * tint.rgb * tint.a, a * tint.a);
}

void main() {
    vec4 c = procFireball(vTex, p.time, p.seed, p.intensity, p.aspect, p.tint);
    if (max(max(c.r, c.g), max(c.b, c.a)) < 0.004) discard;
    outColor = c;
}
