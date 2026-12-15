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
//
//   xLights (default)        CAD (FreeCAD "CAD Navigation")
//   Left drag     orbit      Left             select only
//   Middle drag   pan        Middle drag      pan
//   Wheel         zoom       Middle+Left/Right drag, Shift+Right drag   orbit
//   Right press   menu       Ctrl+Right drag  pan
//                            Ctrl+Shift+Right drag  zoom (up = in)
//                            Wheel            zoom
//                            Right click      menu, on release, if nothing moved
//
// FreeCAD's Shift/Ctrl+Right are "click once, then move" modes; here they are
// press-and-drag so there is no sticky mode to leave.

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <glm/glm.hpp>

#include "utils/FloatChecks.h"

namespace CameraNavigation {

enum class Style : int {
    XLIGHTS = 0,
    CAD = 1
};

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
    return i == static_cast<int>(Style::CAD) ? Style::CAD : Style::XLIGHTS;
}

// In the xLights style the caller still gives handles and selection priority
// over the left button, as it always has.
inline Action GetDragAction(Style style, const ButtonState& b) {
    if (style == Style::CAD) {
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
    }
    if (b.middle) {
        return Action::PAN;
    }
    if (b.left) {
        return Action::ORBIT;
    }
    return Action::NONE;
}

inline bool ContextMenuOnRightDown(Style style) {
    return style != Style::CAD;
}

inline bool LeftDownIsNavigation(Style style, const ButtonState& b) {
    return style == Style::CAD && b.middle;
}

constexpr int CLICK_TOLERANCE = 3;
constexpr float DRAG_ZOOM_PER_PIXEL = 0.005f;

// Delta for ModelPreview::SetZoomDelta; dragging up (negative dy) zooms in.
inline float DragZoomDelta(int dy) {
    return std::clamp(dy * DRAG_ZOOM_PER_PIXEL, -0.5f, 0.5f);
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

} // namespace CameraNavigation
