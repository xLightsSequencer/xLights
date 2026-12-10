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

// What xlOGL3GraphicsContext needs from the surface it draws to: a window's
// xlGLCanvas, or an offscreen framebuffer (xlGLOffscreenSurface).

#include <cstdint>

class IGLCanvas {
public:
    virtual ~IGLCanvas() = default;

    virtual bool IsCoreProfile() const = 0;
    // Binds this surface's vertex array for the program (vertex arrays are
    // per GL context, not shared). False without a core profile.
    virtual bool bindVertexArrayID(uint32_t programID) = 0;
    virtual int GetZDepth() const = 0;
    // Drawing pixels per viewport unit.
    virtual double GetGLContentScaleFactor() const = 0;
    virtual bool RequiresDepthBuffer() const = 0;
};
