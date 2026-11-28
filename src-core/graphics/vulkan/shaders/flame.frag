#version 450
// Procedural flame (xlProceduralKind::Flame), drawn on texture.vert quads.
// Keep in step with MetalShaders.metal and xlOGL3GraphicsContext.cpp.

// Same layout as frame_data.glsl; drawProcedural fills the per-draw fields
// with the procedural parameters.
layout(push_constant) uniform ProceduralData {
    mat4 MVP;
    vec4 tint;        // fragmentColor
    float intensity;  // brightness
    int renderType;
    float time;       // pointSize
    float seed;       // pointSmoothMin
    float aspect;     // pointSmoothMax
} p;

layout(location = 0) in vec4 vColor;
layout(location = 1) in vec2 vTex;

layout(location = 0) out vec4 outColor;

float procHash(vec2 q) {
    q = fract(q * vec2(123.34, 456.21));
    q += dot(q, q + 45.32);
    return fract(q.x * q.y);
}
float procNoise(vec2 q) {
    vec2 i = floor(q);
    vec2 f = fract(q);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(procHash(i), procHash(i + vec2(1.0, 0.0)), u.x),
               mix(procHash(i + vec2(0.0, 1.0)), procHash(i + vec2(1.0, 1.0)), u.x), u.y);
}
float procFbm(vec2 q) {
    float v = 0.0;
    float a = 0.5;
    for (int i = 0; i < 5; i++) {
        v += a * procNoise(q);
        q = q * 2.03 + vec2(1.7, 9.2);
        a *= 0.5;
    }
    return v;
}
vec4 procFlame(vec2 uv, float t, float seed, float intensity, float aspect, vec4 tint) {
    float x = (uv.x - 0.5) * 2.0;
    float y = uv.y;
    vec2 q = vec2(x * 1.2, y * aspect * 0.8);
    float n = procFbm(q * 2.0 + vec2(seed * 7.13, -t * 2.6));
    float n2 = procFbm(q * 4.0 + vec2(-seed * 3.1, -t * 4.3));
    x += (n - 0.5) * 0.9 * y;
    float w = 0.62 * pow(max(1.0 - y, 0.0), 0.55) * (0.6 + 0.6 * smoothstep(0.0, 0.18, y));
    float body = 1.0 - smoothstep(w * 0.45, w + 0.0001, abs(x));
    float tip = 1.0 - smoothstep(0.45, 0.95, y + (n2 - 0.5) * 0.5);
    float heat = body * tip * (0.75 + 0.5 * n2) * intensity;
    float core = (1.0 - smoothstep(0.0, w * 0.5 + 0.001, abs(x))) * (1.0 - smoothstep(0.1, 0.6, y));
    heat = clamp(heat + core * 0.35 * intensity, 0.0, 1.4);
    vec3 col = vec3(clamp(heat * 1.7, 0.0, 1.0), clamp(heat * heat * 1.3, 0.0, 1.0), clamp(heat * heat * heat * heat * 1.1, 0.0, 1.0));
    return vec4(col * tint.rgb, smoothstep(0.04, 0.35, heat) * tint.a);
}

void main() {
    vec4 c = procFlame(vTex, p.time, p.seed, p.intensity, p.aspect, p.tint);
    if (c.a < 0.01) discard;
    outColor = c;
}
