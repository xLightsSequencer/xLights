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

// Registers OpenGL as the offscreen preview backend (xlOffscreenSurface) for
// the desktop when it draws with OpenGL: a framebuffer drawn with
// xlOGL3GraphicsContext on the main thread, in the context of one of the
// app's GL canvases. That context's share group is the one the shared
// programs were compiled in (GLContextManager's pooled contexts share a
// different group, and making their first one asks the main thread for help,
// which a main-thread caller would deadlock on).

#include <functional>
#include <memory>
#include <vector>

class xlGLCanvas;
class xlOffscreenSurface;

// `canvases` lists the canvases to borrow a context from, first choice first.
void RegisterGLOffscreenSurface(std::function<std::vector<xlGLCanvas*>()> canvases);

// A surface that draws in the context of `canvas`, which must outlive it.
// Nullptr when OpenGL cannot be used.
std::unique_ptr<xlOffscreenSurface> CreateGLOffscreenSurface(xlGLCanvas* canvas);
