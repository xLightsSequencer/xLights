#pragma once

#include <algorithm>
#include <vector>
#include <map>
#include <memory>

#include <glm/fwd.hpp>

#include "Color.h"
#include "../utils/xlImage.h"
#include "xlGraphicsAccumulators.h"
#include "xlFontInfo.h"

class xlMesh;

// Built-in fragment programs that shade a quad procedurally (no texture).
enum class xlProceduralKind : uint8_t {
    Flame = 0,    // a tongue of flame rising from the bottom edge (v = 0)
    Fireball = 1, // a round, billowing ball of fire centred in the quad
    // A soft puff of smoke or vapour centred in the quad, coloured by the
    // tint. Each puff carries its own pattern seed and density in its
    // texture coordinates, so a whole cloud of puffs is one draw: u is the
    // position across plus 2 * seed (a whole number), v the position up plus
    // 2 * density (a whole number 0..255). See xlPackVaporUV.
    Vapor = 2,
};

// Texture coordinate for corner (u, v) of a Vapor puff with pattern seed
// `seed` (0..999) and `density` (0..1).
inline void xlPackVaporUV(float u, float v, int seed, float density, float& pu, float& pv) {
    const int d = density <= 0.0f ? 0 : density >= 1.0f ? 255 : (int)(density * 255.0f + 0.5f);
    const int s = seed < 0 ? 0 : seed % 1000;
    // Keep the corner inside its [2k, 2k + 1] cell.
    pu = std::min(std::max(u, 0.0f), 0.999f) + 2.0f * (float)s;
    pv = std::min(std::max(v, 0.0f), 0.999f) + 2.0f * (float)d;
}

// Inputs to a procedural program. The quad's texture coordinates give the
// position inside it: u across (0..1), v from base (0) to tip (1).
struct xlProceduralParams {
    float time = 0.0f;      // seconds; animates the pattern (sequence time, so redraws repeat)
    float seed = 0.0f;      // varies the pattern between quads
    float intensity = 1.0f; // 0..1 overall strength
    float aspect = 1.0f;    // quad height / width, so the pattern is not stretched
    xlColor tint = xlWHITE; // multiplies the program's colour; alpha scales its opacity
};

class xlGraphicsContext {
public:

    xlGraphicsContext() {}
    virtual ~xlGraphicsContext() {}

    // Setup the Viewport
    virtual xlGraphicsContext* SetViewport(int x1, int y1, int x2, int y2, bool is3D = false) = 0;
    // Replaces the projection SetViewport chose. Call it right after, before SetCamera.
    virtual xlGraphicsContext* SetProjection(const glm::mat4& m) = 0;


    //create various accumulators/buffers/textures
    virtual xlVertexAccumulator *createVertexAccumulator() = 0;
    virtual xlVertexColorAccumulator *createVertexColorAccumulator() = 0;
    virtual xlVertexTextureAccumulator *createVertexTextureAccumulator() = 0;
    virtual xlVertexIndexedColorAccumulator *createVertexIndexedColorAccumulator() = 0;
    virtual xlTexture *createTextureMipMaps(const std::vector<xlImage> &images, const std::string &name) = 0;
    virtual xlTexture *createTexture(const xlImage &image, const std::string &name, bool finalize = false) = 0;
    virtual xlTexture *createTexture(int w, int h, bool bgr, bool alpha) = 0;
    virtual xlTexture *createTextureForFont(const xlFontInfo &font) = 0;
    virtual xlGraphicsProgram *createGraphicsProgram() = 0;
    virtual std::unique_ptr<xlMesh> loadMeshFromObjFile(const std::string &file) = 0;


    //manipulating the matrices
    virtual xlGraphicsContext* PushMatrix() = 0;
    virtual xlGraphicsContext* PopMatrix() = 0;
    virtual xlGraphicsContext* Translate(float x, float y, float z) = 0;
    virtual xlGraphicsContext* Rotate(float angle, float x, float y, float z) = 0;
    virtual xlGraphicsContext* ApplyMatrix(const glm::mat4 &m) = 0;
    virtual xlGraphicsContext* Scale(float w, float h, float z) = 0;
    virtual xlGraphicsContext* SetCamera(const glm::mat4 &m) = 0;
    virtual xlGraphicsContext* SetModelMatrix(const glm::mat4 &m) = 0;

    virtual xlGraphicsContext* ScaleViewMatrix(float w, float h, float z) = 0;
    virtual xlGraphicsContext* TranslateViewMatrix(float x, float y, float z) = 0;



    //setters for various states
    virtual xlGraphicsContext* enableBlending(bool e = true) = 0;
    virtual xlGraphicsContext* disableBlending() { enableBlending(false); return this; }

    //drawing methods
    virtual xlGraphicsContext* drawLines(xlVertexAccumulator *vac, const xlColor &c, int start = 0, int count = -1) = 0;
    virtual xlGraphicsContext* drawLineStrip(xlVertexAccumulator *vac, const xlColor &c, int start = 0, int count = -1) = 0;
    virtual xlGraphicsContext* drawTriangles(xlVertexAccumulator *vac, const xlColor &c, int start = 0, int count = -1) = 0;
    virtual xlGraphicsContext* drawTriangleStrip(xlVertexAccumulator *vac, const xlColor &c, int start = 0, int count = -1) = 0;
    virtual xlGraphicsContext* drawPoints(xlVertexAccumulator *vac, const xlColor &c, float pointSize, bool smoothPoints, int start = 0, int count = -1) = 0;

    virtual xlGraphicsContext* drawLines(xlVertexColorAccumulator *vac, int start = 0, int count = -1) = 0;
    virtual xlGraphicsContext* drawLineStrip(xlVertexColorAccumulator *vac, int start = 0, int count = -1) = 0;
    virtual xlGraphicsContext* drawTriangles(xlVertexColorAccumulator *vac, int start = 0, int count = -1) = 0;
    virtual xlGraphicsContext* drawTriangleStrip(xlVertexColorAccumulator *vac, int start = 0, int count = -1) = 0;
    virtual xlGraphicsContext* drawPoints(xlVertexColorAccumulator *vac, float pointSize, bool smoothPoints, int start = 0, int count = -1) = 0;

    virtual xlGraphicsContext* drawLines(xlVertexIndexedColorAccumulator *vac, int start = 0, int count = -1) = 0;
    virtual xlGraphicsContext* drawLineStrip(xlVertexIndexedColorAccumulator *vac, int start = 0, int count = -1) = 0;
    virtual xlGraphicsContext* drawTriangles(xlVertexIndexedColorAccumulator *vac, int start = 0, int count = -1) = 0;
    virtual xlGraphicsContext* drawTriangleStrip(xlVertexIndexedColorAccumulator *vac, int start = 0, int count = -1) = 0;
    virtual xlGraphicsContext* drawPoints(xlVertexIndexedColorAccumulator *vac, float pointSize, bool smoothPoints, int start = 0, int count = -1) = 0;


    virtual xlGraphicsContext* drawTexture(xlTexture *texture,
                             float x, float y, float x2, float y2,
                             float tx = 0.0, float ty = 0.0, float tx2 = 1.0, float ty2 = 1.0,
                             bool smoothScale = true,
                             int brightness = 100, int alpha = 255) = 0;
    virtual xlGraphicsContext* drawTexture(xlVertexTextureAccumulator *vac, xlTexture *texture, int start = 0, int count = -1) {
        return drawTexture(vac, texture, 100, 255, start, count);
    }
    virtual xlGraphicsContext* drawTexture(xlVertexTextureAccumulator *vac, xlTexture *texture, const xlColor &c, int start = 0, int count = -1) = 0;
    virtual xlGraphicsContext* drawTexture(xlVertexTextureAccumulator *vac, xlTexture *texture, int brightness, uint8_t alpha, int start, int count) = 0;

    // Procedural quads (triangles with texture coordinates). A context that
    // has no program for `kind` reports false and draws nothing, so callers
    // check first and draw their own fallback.
    // Light (beams, glows): adds to what is already drawn instead of covering it, and is
    // depth-tested against solid geometry without writing depth, so overlapping light
    // brightens rather than hiding whatever was drawn first. Falls back to normal blending.
    virtual xlGraphicsContext* drawAdditiveTriangles(xlVertexColorAccumulator *vac, int start = 0, int count = -1) { return drawTriangles(vac, start, count); }

    virtual bool supportsProcedural(xlProceduralKind kind) const { return false; }
    virtual xlGraphicsContext* drawProcedural(xlProceduralKind kind, xlVertexTextureAccumulator *vac, const xlProceduralParams &params, int start = 0, int count = -1) { return this; }

    virtual xlGraphicsContext* drawMeshSolids(xlMesh *mesh, int brightness, bool useViewMatrix) = 0;
    virtual xlGraphicsContext* drawMeshTransparents(xlMesh *mesh, int brightness) = 0;
    virtual xlGraphicsContext* drawMeshWireframe(xlMesh *mesh, int brightness) = 0;


    virtual xlGraphicsContext* pushDebugContext(const std::string &label) { return this; }
    virtual xlGraphicsContext* popDebugContext() { return this; }


    xlGraphicsContext* setContextualValue(const std::string &n, void *v) {
        contextMap[n] = v;
        return this;
    }
    void *getContextualValue(const std::string &n) {
        return contextMap[n];
    }
protected:
    std::map<std::string, void*> contextMap;
};
