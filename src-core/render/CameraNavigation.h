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

// Mouse navigation for the 3D layout view and 3D previews, shared by
// ModelPreview and LayoutPanel so both views map buttons the same way.
// Wheel zooms in every style. MMB is the middle button.
//
//   Style     Orbit                          Pan                Zoom drag
//   xLights   Left drag                      MMB drag           -
//   CAD       MMB+Left/Right, Shift+Right    MMB, Ctrl+Right    Ctrl+Shift+Right
//   Blender   MMB drag                       Shift+MMB          Ctrl+MMB, Ctrl+Shift+MMB
//   SketchUp  MMB drag                       Shift+MMB          -
//   Fusion    Shift+MMB                      MMB drag           Ctrl+Shift+MMB
//
// Every style but xLights leaves a plain left click for selection, and a style
// that drags with the right button opens the context menu on release instead of
// on press. FreeCAD's Shift/Ctrl+Right are "click once, then move" modes; here
// they are press-and-drag so there is no sticky mode to leave.

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <glm/glm.hpp>

#include "utils/FloatChecks.h"

namespace CameraNavigation {

// The values are stored in the user's config, so never renumber them.
enum class Style : int {
    XLIGHTS = 0,
    CAD = 1,
    BLENDER = 2,
    SKETCHUP = 3,
    FUSION = 4
};

constexpr int STYLE_COUNT = 5;

enum class Action {
    NONE,
    ORBIT,
    PAN,
    ZOOM
};

struct ButtonState {
    bool left = false;
    bool middle = false;
    bool right = false;
    bool shift = false;
    bool control = false;
    bool alt = false;
};

inline Style StyleFromInt(int i) {
    return (i >= 0 && i < STYLE_COUNT) ? static_cast<Style>(i) : Style::XLIGHTS;
}

inline bool UsesNavigationTracker(Style style) {
    return style != Style::XLIGHTS;
}

// In the xLights style the caller still gives handles and selection priority
// over the left button, as it always has.
inline Action GetDragAction(Style style, const ButtonState& b) {
    switch (style) {
    case Style::CAD:
        if (b.middle) {
            return (b.left || b.right) ? Action::ORBIT : Action::PAN;
        }
        if (b.right && !b.left) {
            if (b.control && b.shift) {
                return Action::ZOOM;
            }
            if (b.shift) {
                return Action::ORBIT;
            }
            if (b.control) {
                return Action::PAN;
            }
        }
        return Action::NONE;
    case Style::BLENDER:
        if (!b.middle) {
            return Action::NONE;
        }
        if (b.control) {
            return Action::ZOOM;
        }
        return b.shift ? Action::PAN : Action::ORBIT;
    case Style::SKETCHUP:
        if (!b.middle) {
            return Action::NONE;
        }
        return b.shift ? Action::PAN : Action::ORBIT;
    case Style::FUSION:
        if (!b.middle) {
            return Action::NONE;
        }
        if (b.control && b.shift) {
            return Action::ZOOM;
        }
        return b.shift ? Action::ORBIT : Action::PAN;
    case Style::XLIGHTS:
    default:
        if (b.middle) {
            return Action::PAN;
        }
        if (b.left) {
            return Action::ORBIT;
        }
        return Action::NONE;
    }
}

// True if the right button alone, with any modifiers, drags the camera in this
// style; the context menu then has to wait for the release.
inline bool RightButtonDrags(Style style) {
    for (int m = 0; m < 8; m++) {
        ButtonState b;
        b.right = true;
        b.shift = (m & 1) != 0;
        b.control = (m & 2) != 0;
        b.alt = (m & 4) != 0;
        if (GetDragAction(style, b) != Action::NONE) {
            return true;
        }
    }
    return false;
}

inline bool ContextMenuOnRightDown(Style style) {
    return !RightButtonDrags(style);
}

// A left press that joins a camera gesture (such as Middle+Left) must not click
// whatever is under the cursor.
inline bool LeftDownIsNavigation(Style style, const ButtonState& b) {
    if (!UsesNavigationTracker(style)) {
        return false;
    }
    ButtonState withLeft = b;
    withLeft.left = true;
    return GetDragAction(style, withLeft) != Action::NONE;
}

constexpr int CLICK_TOLERANCE = 3;
constexpr float DRAG_ZOOM_PER_PIXEL = 0.005f;

// What a drag multiplies the camera's distance by; dragging up (negative dy) zooms in.
// Exponential, so it does not matter how the mouse splits the movement into steps.
inline float DragZoomFactor(int dy) {
    return std::exp(dy * DRAG_ZOOM_PER_PIXEL);
}

// The same for a pinch, from the scale it had, since it started, at the last event and now.
inline float PinchZoomFactor(double last, double now) {
    return last > 0.0 && now > 0.0 ? (float)(last / now) : 1.0f;
}

// What a zoom delta (negative zooms in) multiplies the camera's distance by.
// Equal and opposite deltas cancel out, so as long as no limit is reached (see
// PreviewCamera::ZoomBy) zooming in and back out returns to the same place.
inline float ZoomFactor(float delta) {
    const float mag = std::min(std::fabs(delta), 0.5f);
    return delta < 0.0f ? 1.0f - mag : 1.0f / (1.0f - mag);
}

struct Step {
    Action action = Action::NONE;
    Action ended = Action::NONE; // finished before this event; an orbit must be latched
    bool started = false;        // first event of this action, no movement yet
    int totalDx = 0;             // since the action started
    int totalDy = 0;
    int stepDx = 0;              // since the previous event
    int stepDy = 0;
};

// Changing buttons mid-drag (middle -> middle+left) ends one action and starts
// the next from the current position.
class NavigationTracker {
public:
    Step Motion(Style style, const ButtonState& buttons, int x, int y) {
        Step s;
        s.action = GetDragAction(style, buttons);
        if (s.action != _active) {
            s.ended = _active;
            _active = s.action;
            _anchorX = _lastX = x;
            _anchorY = _lastY = y;
            s.started = s.action != Action::NONE;
            return s;
        }
        if (_active == Action::NONE) {
            return s;
        }
        s.totalDx = x - _anchorX;
        s.totalDy = y - _anchorY;
        s.stepDx = x - _lastX;
        s.stepDy = y - _lastY;
        _lastX = x;
        _lastY = y;
        if (std::abs(x - _rightDownX) > CLICK_TOLERANCE || std::abs(y - _rightDownY) > CLICK_TOLERANCE) {
            _navigatedSinceRightDown = true;
        }
        return s;
    }

    Action Stop() {
        Action a = _active;
        _active = Action::NONE;
        return a;
    }

    Action Active() const { return _active; }

    void RightDown(const ButtonState& buttons, int x, int y) {
        _rightDownX = x;
        _rightDownY = y;
        _navigatedSinceRightDown = false;
        _rightDownWithOtherButton = buttons.left || buttons.middle;
    }

    // A drag that comes back to where it started is still a drag.
    bool RightUpIsClick(int x, int y) const {
        return !_navigatedSinceRightDown && !_rightDownWithOtherButton &&
               std::abs(x - _rightDownX) <= CLICK_TOLERANCE &&
               std::abs(y - _rightDownY) <= CLICK_TOLERANCE;
    }

private:
    Action _active = Action::NONE;
    int _anchorX = 0;
    int _anchorY = 0;
    int _lastX = 0;
    int _lastY = 0;
    int _rightDownX = 0;
    int _rightDownY = 0;
    bool _navigatedSinceRightDown = false;
    bool _rightDownWithOtherButton = false;
};

constexpr float FRAME_MARGIN = 0.9f;     // fraction of the window the framed bounds fill
constexpr float FRAME_MIN_EXTENT = 10.0f; // so a point or a flat line still gets a sane zoom

struct Frame3DResult {
    glm::vec3 pan;
    float zoom;
};

// The 3D view matrix is T(0,0,distance*zoom) * R * T(pos + pan): the orbit
// pivot is -(pos + pan), |distance| * zoom in front of the camera. Put the pivot
// at the box centre and back off until the bounding sphere fits both fields of view.
inline Frame3DResult FrameBounds3D(const glm::vec3& bmin, const glm::vec3& bmax,
                                   const glm::vec3& cameraPos, float cameraDistance,
                                   float aspect, float fovYDegrees = 45.0f) {
    glm::vec3 lo = glm::min(bmin, bmax);
    glm::vec3 hi = glm::max(bmin, bmax);
    glm::vec3 center = (lo + hi) * 0.5f;
    float radius = std::max(glm::length(hi - lo) * 0.5f, FRAME_MIN_EXTENT * 0.5f);

    if (!(aspect > 0.0f) || !xl::isfinite(aspect)) {
        aspect = 1.0f;
    }
    float halfY = glm::radians(fovYDegrees) * 0.5f;
    float halfX = std::atan(std::tan(halfY) * aspect);
    float half = std::min(halfX, halfY);

    float needed = radius / std::sin(half) / FRAME_MARGIN;
    float base = std::max(std::fabs(cameraDistance), 1.0f);

    Frame3DResult r;
    r.pan = -center - cameraPos;
    r.zoom = needed / base;
    return r;
}

struct Frame2DResult {
    float panX;
    float panY;
    float zoom;
    float zoomCorrX;
    float zoomCorrY;
};

// Inverts the 2D view matrix ModelPreview::StartDrawing builds:
//   T(panX*zoom - zoomCorrX + scaleCorrX, panY*zoom - zoomCorrY + scaleCorrY)
//     * S(zoom*scale2d) [* T(virtualW/2, 0) when centred on 0]
// with zoomCorr = (window*zoom - window)/2 and a bottom-left origin.
inline Frame2DResult FrameBounds2D(float minX, float minY, float maxX, float maxY,
                                   float windowW, float windowH,
                                   float virtualW, float virtualH,
                                   bool center2D0) {
    float lox = std::min(minX, maxX);
    float hix = std::max(minX, maxX);
    float loy = std::min(minY, maxY);
    float hiy = std::max(minY, maxY);
    float bw = std::max(hix - lox, FRAME_MIN_EXTENT);
    float bh = std::max(hiy - loy, FRAME_MIN_EXTENT);
    float cx = (lox + hix) * 0.5f;
    float cy = (loy + hiy) * 0.5f;

    windowW = std::max(windowW, 1.0f);
    windowH = std::max(windowH, 1.0f);

    float scale2d = 1.0f;
    float corrXPerZoom = 0.0f;
    float corrYPerZoom = 0.0f;
    if (virtualW > 0.0f && virtualH > 0.0f) {
        float sh = windowH / virtualH;
        float sw = windowW / virtualW;
        if (sh < sw) {
            scale2d = sh;
            corrXPerZoom = (sw * virtualW - scale2d * virtualW) / 2.0f;
        } else {
            scale2d = sw;
            corrYPerZoom = (sh * virtualH - scale2d * virtualH) / 2.0f;
        }
    }
    float offsetX = center2D0 ? virtualW / 2.0f : 0.0f;

    Frame2DResult r;
    r.zoom = FRAME_MARGIN * std::min(windowW / (scale2d * bw), windowH / (scale2d * bh));
    r.zoomCorrX = (windowW * r.zoom - windowW) / 2.0f;
    r.zoomCorrY = (windowH * r.zoom - windowH) / 2.0f;
    r.panX = windowW / 2.0f - corrXPerZoom - scale2d * (cx + offsetX);
    r.panY = windowH / 2.0f - corrYPerZoom - scale2d * cy;
    return r;
}

// Like FrameBounds3D, but for a 3D view that keeps its angle: as close as leaves
// the box's eight corners inside the margin, and centred as seen from there.
// viewRotation is the rotation part of the view matrix.
inline Frame3DResult FrameBounds3DFixedAngle(const glm::vec3& bmin, const glm::vec3& bmax,
                                             const glm::vec3& cameraPos, float cameraDistance,
                                             const glm::mat3& viewRotation, bool orthographic,
                                             float aspect, float fovYDegrees = 45.0f) {
    // OpenGL's near plane is 50 away when the depth buffer has fewer than 24 bits
    constexpr float NEAR_CLEARANCE = 50.0f;

    Frame3DResult r = FrameBounds3D(bmin, bmax, cameraPos, cameraDistance, aspect, fovYDegrees);
    const float base = std::max(std::fabs(cameraDistance), 1.0f);

    if (!(aspect > 0.0f) || !xl::isfinite(aspect)) {
        aspect = 1.0f;
    }
    const float slopeY = std::tan(glm::radians(fovYDegrees) * 0.5f) * FRAME_MARGIN;
    const float slope[2] = { slopeY * aspect, slopeY };

    // From the box centre along the view's axes, z towards the camera
    glm::vec3 corners[8];
    const glm::vec3 half = (bmax - bmin) * 0.5f;
    for (int i = 0; i < 8; i++) {
        corners[i] = viewRotation * (half * glm::vec3((i & 1) ? 1 : -1, (i & 2) ? 1 : -1, (i & 4) ? 1 : -1));
    }
    // How much nearer than the pivot a corner is, as far as its size on the screen goes
    auto nearer = [orthographic](const glm::vec3& c) { return orthographic ? 0.0f : c.z; };

    float needed = 0.0f;
    for (const auto& c : corners) {
        needed = std::max(needed, nearer(c) + (orthographic ? FRAME_MIN_EXTENT : NEAR_CLEARANCE));
    }
    for (int axis = 0; axis < 2; axis++) {
        float above = 0.0f;
        float below = 0.0f;
        for (const auto& c : corners) {
            above = std::max(above, slope[axis] * nearer(c) + c[axis]);
            below = std::max(below, slope[axis] * nearer(c) - c[axis]);
        }
        needed = std::max(needed, (above + below) / (2.0f * slope[axis]));
    }

    // The view matrix also moves everything by 1, 1
    glm::vec3 shift(1.0f, 1.0f, 0.0f);
    for (int axis = 0; axis < 2; axis++) {
        float hi = 0.0f;
        for (const auto& c : corners) {
            hi = std::max(hi, std::fabs(c[axis]));
        }
        float lo = -hi;
        for (int i = 0; i < 32; i++) {
            const float mid = (lo + hi) * 0.5f;
            float most = 0.0f;
            float least = 0.0f;
            for (const auto& c : corners) {
                const float seen = (c[axis] - mid) / (needed - nearer(c));
                most = std::max(most, seen);
                least = std::min(least, seen);
            }
            (most + least > 0.0f ? lo : hi) = mid;
        }
        shift[axis] += (lo + hi) * 0.5f;
    }

    r.pan -= glm::transpose(viewRotation) * shift;
    r.zoom = needed / base;
    return r;
}

} // namespace CameraNavigation
