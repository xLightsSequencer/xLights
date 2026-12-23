// Shared by the procedural fragment programs (flame.frag, fireball.frag, vapor.frag).
// Keep the noise in step with MetalShaders.metal and xlOGL3GraphicsContext.cpp.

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
