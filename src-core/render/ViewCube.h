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

// The orientation cube drawn in a corner of the 3D layout. It turns with the
// camera, and each face, edge and corner can be clicked to look at the layout
// from that side. Shared by the desktop and iPad layout editors.

#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "utils/Color.h"

class xlGraphicsContext;
class xlTexture;
class PreviewCamera;

namespace ViewCube {

// A side of the cube as a direction from its centre: one non-zero component is
// a face, two an edge, three a corner. +X is right, +Y up and +Z the front.
struct Region {
    int x = 0;
    int y = 0;
    int z = 0;
    bool operator==(const Region& o) const { return x == o.x && y == o.y && z == o.z; }
};

// Camera rotation in degrees, as PreviewCamera holds it.
struct Angles {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

enum class Corner {
    TOP_RIGHT,
    BOTTOM_LEFT
};

// Where the cube sits, in window units with y down.
struct Placement {
    float centerX = 0.0f;
    float centerY = 0.0f;
    float halfEdge = 0.0f;
};

struct Polygon {
    Region region;
    std::vector<glm::vec2> points; // window units, y down
    float facing = 0.0f;           // 1 when square on to the viewer, 0 edge-on
};

constexpr int REGION_COUNT = 26;
constexpr float DEFAULT_HALF_EDGE = 32.0f;
constexpr int ANIMATION_MS = 250;

// All faces, then edges, then corners. The index is stable for a given build,
// for callers that can only pass an integer around.
const std::vector<Region>& Regions();
int RegionIndex(const Region& r); // -1 if r is not a side of the cube

std::string FaceName(const Region& r); // empty for an edge or a corner

// No value when the window is too small to give up a corner.
std::optional<Placement> Place(float windowW, float windowH, float halfEdge, Corner corner);

// The sides facing the viewer. They do not overlap.
std::vector<Polygon> VisiblePolygons(const Angles& camera, const Placement& p);
std::optional<Region> HitTest(const Angles& camera, const Placement& p, float x, float y);

// Takes window units (y down) to what a 3D scene whose matrix is projView draws
// in, just in front of it. Apply it to draw over the scene.
glm::mat4 WindowOverlay(const glm::mat4& projView, float windowW, float windowH);

// The button under a TOP_RIGHT cube that names the projection in use.
struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    bool Contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};
Rect ProjectionButton(const Placement& p);

// The camera rotation that looks straight at a side, with up kept up. Whole
// degrees, as the desktop camera drag latches whole degrees.
Angles AnglesFor(const Region& r);

// Eased rotation from one view to another, each axis the short way round; t is 0..1.
Angles Interpolate(const Angles& from, const Angles& to, float t);

// What to centre and fit while turning, in world units.
struct Bounds {
    glm::vec3 lo;
    glm::vec3 hi;
};

// The animated move to a side of the cube. Given bounds, the camera also pans
// and zooms to fit them; otherwise it keeps its place and only turns.
class Turn {
public:
    void Start(const PreviewCamera& camera, const Region& region, const std::optional<Bounds>& frame, float aspect);
    enum class State {
        MOVING,
        ARRIVED,
        INTERRUPTED // something else moved the camera, which is left alone
    };
    // Moves the camera to where it should be ms after Start.
    State Step(PreviewCamera& camera, float ms);

private:
    struct View {
        Angles angles;
        glm::vec3 pan{ 0.0f };
        float zoom = 1.0f;
    };
    static View Read(const PreviewCamera& camera);

    View _from;
    View _to;
    View _last;
    bool _frame = false;
};

// Draws over the 3D scene. Call with the scene's matrix still set on ctx;
// projView is that matrix. font is a texture of xlFontInfo::FindFont(FONT_SIZE).
constexpr int FONT_SIZE = 28;
void Draw(xlGraphicsContext* ctx, const glm::mat4& projView, float windowW, float windowH,
          const Angles& camera, const Placement& p, const std::optional<Region>& highlight,
          xlTexture* font);
void DrawProjectionButton(xlGraphicsContext* ctx, const glm::mat4& projView, float windowW, float windowH,
                          const Placement& p, bool orthographic, bool highlight, xlTexture* font);

} // namespace ViewCube
