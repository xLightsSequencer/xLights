#version 450
// Procedural flame (xlProceduralKind::Flame), drawn on texture.vert quads.
// Keep in step with MetalShaders.metal and xlOGL3GraphicsContext.cpp.
#include "procedural.glsl"

layout(location = 0) in vec4 vColor;
layout(location = 1) in vec2 vTex;

layout(location = 0) out vec4 outColor;

vec4 procFlame(vec2 uv, float t, float seed, float intensity, float aspect, vec4 tint) {
    float x = (uv.x - 0.5) * 2.0;
    float y = uv.y;
    vec2 q = vec2(x * 1.2, y * aspect * 0.8);
    float n = procFbm(q * 2.0 + vec2(seed * 7.13, -t * 2.6));
    float n2 = procFbm(q * 4.0 + vec2(-seed * 3.1, -t * 4.3));
    x += (n - 0.5) * 0.9 * y;
    float w = 0.62 * pow(max(1.0 - y, 0.0), 0.55) * (0.15 + 1.05 * smoothstep(0.0, 0.22, y));
    float body = 1.0 - smoothstep(w * 0.45, w + 0.0001, abs(x));
    float tip = 1.0 - smoothstep(0.45, 0.95, y + (n2 - 0.5) * 0.5);
    float heat = body * tip * (0.75 + 0.5 * n2) * intensity;
    float core = (1.0 - smoothstep(0.0, w * 0.5 + 0.001, abs(x))) * (1.0 - smoothstep(0.1, 0.6, y));
    heat = clamp(heat + core * 0.35 * intensity, 0.0, 1.4);
    // Narrow at the nozzle and fading in over its first few percent, so the
    // quad's base edge never shows as a hard cut, whatever the aim.
    heat *= smoothstep(0.0, 0.05, y);
    vec3 col = vec3(clamp(heat * 1.7, 0.0, 1.0), clamp(heat * heat * 0.85, 0.0, 1.0), clamp(heat * heat * heat * heat * 0.4, 0.0, 1.0));
    // Premultiplied and blended (one, one - alpha). Where it is bright it
    // covers most of what is behind it, so crossing flames keep their shape
    // instead of adding up to white; its alpha never exceeds the light it
    // adds, so the dim rim of one flame can't draw a dark seam over a
    // brighter one behind it.
    vec3 e = col * smoothstep(0.04, 0.35, heat);
    return vec4(e * tint.rgb * tint.a, 0.8 * max(max(e.r, e.g), e.b) * tint.a);
}

void main() {
    vec4 c = procFlame(vTex, p.time, p.seed, p.intensity, p.aspect, p.tint);
    if (max(max(c.r, c.g), max(c.b, c.a)) < 0.004) discard;
    outColor = c;
}
