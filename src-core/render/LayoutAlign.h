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
// What helps line models up in the layout editors: the grid behind a square-on
// orthographic view, snapping a drag to the grid or to other models, and the
// guide lines that show what it snapped to. Shared by desktop and iPad.

#include <functional>
#include <limits>
#include <vector>

#include <glm/glm.hpp>

#include "models/handles/DragSession.h"

class BaseObject;
class Model;
class PreviewCamera;
class xlGraphicsContext;

namespace LayoutAlign {

struct Box {
    glm::vec3 lo{ std::numeric_limits<float>::max() };
    glm::vec3 hi{ std::numeric_limits<float>::lowest() };

    bool Valid() const { return lo.x <= hi.x && lo.y <= hi.y && lo.z <= hi.z; }
    void Add(const glm::vec3& p) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    void Add(const Box& b) {
        if (b.Valid()) {
            Add(b.lo);
            Add(b.hi);
        }
    }
    glm::vec3 Center() const { return (lo + hi) * 0.5f; }
};

// World extent of a model's lights, rotation and arch height included. An
// object without lights to measure gives its handles' box.
Box BoxOf(BaseObject& object);

struct Guide {
    glm::vec3 from{ 0.0f };
    glm::vec3 to{ 0.0f };
};

struct Options {
    bool toModels = false;
    float gridSpacing = 0.0f; // 0: no snapping to the grid
    float tolerance = 0.0f;   // world units to a model's edge or centre that still snaps
    glm::bvec3 axes{ true };  // the ones this drag can move along
    glm::vec3 viewDirection{ 0.0f, 0.0f, -1.0f };

    bool Enabled() const { return toModels || gridSpacing > 0.0f; }
};

// World units a screen pixel covers at a point, for a window this high.
float WorldPerPixel(const glm::mat4& projView, const glm::vec3& at, float windowH);
glm::vec3 ViewDirection(const glm::mat4& projView);

// One drag. Boxes are measured once, at its start, so a move costs little
// however many models there are.
class Snapper {
public:
    // anchor: the point that lands on the grid
    void Begin(const Box& moving, std::vector<Box> others, const glm::vec3& anchor);
    void End();
    bool Active() const { return _active; }
    const glm::vec3& Anchor() const { return _anchor; }

    // How much further to move something already moved this far from its start.
    // Only the closest few models count, and the closest that lines up wins,
    // whether or not another is a better fit. Any of them wins over the grid.
    glm::vec3 Find(const glm::vec3& moved, const Options& o);

    // For drags that arrive as steps: the step to apply in place of `delta`.
    // The unsnapped distance is kept, so slow drags still get off a grid line.
    glm::vec3 Step(const glm::vec3& delta, const Options& o);

    const std::vector<Guide>& Guides() const { return _guides; }
    void ClearGuides() { _guides.clear(); }

private:
    void AddGuides(const Box& at, int axis, const Options& o);

    bool _active = false;
    Box _moving;
    std::vector<Box> _others;
    struct Near {
        float gap;
        const Box* box;
    };
    std::vector<Near> _near; // the closest of _others, nearest first
    glm::vec3 _anchor{ 0.0f };
    glm::vec3 _raw{ 0.0f };
    glm::vec3 _applied{ 0.0f };
    std::vector<Guide> _guides;
};

// session.Update, snapped. `begin` is called on a drag's first update, before
// anything moves, and must call Snapper::Begin.
handles::UpdateResult UpdateSnapped(handles::DragSession& session, const handles::WorldRay& ray, handles::Modifier mods,
                                    Snapper& snapper, Options o,
                                    const std::function<void(const handles::SnapSubject&)>& begin);

void DrawGuides(xlGraphicsContext* ctx, const glm::mat4& projView, float windowW, float windowH, bool is3d,
                float lineWidth, const std::vector<Guide>& guides);

struct GridLine {
    glm::vec3 from{ 0.0f };
    glm::vec3 to{ 0.0f };
    bool major = false;
    bool origin = false;
};
// The grid behind a 3D orthographic view that looks straight along an axis;
// empty for any other view. Lines are `spacing` apart, or a round multiple of
// it when they would crowd the screen.
std::vector<GridLine> ViewGrid(const PreviewCamera& camera, const glm::mat4& projView, float windowW, float windowH,
                               float spacing);
void DrawViewGrid(xlGraphicsContext* ctx, const std::vector<GridLine>& lines);

} // namespace LayoutAlign
