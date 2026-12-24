/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "xlGLOffscreenSurface.h"

#if !defined(__APPLE__)

#include "xlGLCanvas.h"
#include "xlOGL3GraphicsContext.h"

#include "graphics/xlOffscreenSurface.h"
#include "utils/xlImage.h"

#include <wx/thread.h>

#include <GL/gl.h>
#include <GL/glext.h>
#ifndef _WIN32
#include <GL/glx.h>
#endif

#include <cstring>
#include <vector>

extern PFNGLGENFRAMEBUFFERSPROC glGenFramebuffers;
extern PFNGLBINDFRAMEBUFFERPROC glBindFramebuffer;
extern PFNGLDELETEFRAMEBUFFERSPROC glDeleteFramebuffers;
extern PFNGLGENRENDERBUFFERSPROC glGenRenderbuffers;
extern PFNGLDELETERENDERBUFFERSPROC glDeleteRenderbuffers;
extern PFNGLBINDRENDERBUFFERPROC glBindRenderbuffer;
extern PFNGLRENDERBUFFERSTORAGEPROC glRenderbufferStorage;
extern PFNGLFRAMEBUFFERRENDERBUFFERPROC glFramebufferRenderbuffer;

namespace {

// Not among the entry points xlOGL3GraphicsContext loads; Windows' opengl32
// only exports GL 1.1, so it's looked up here.
PFNGLCHECKFRAMEBUFFERSTATUSPROC CheckFramebufferStatus() {
    static PFNGLCHECKFRAMEBUFFERSTATUSPROC fn = []() {
#ifdef _WIN32
        return (PFNGLCHECKFRAMEBUFFERSTATUSPROC)wglGetProcAddress("glCheckFramebufferStatus");
#else
        return (PFNGLCHECKFRAMEBUFFERSTATUSPROC)glXGetProcAddress((const GLubyte*)"glCheckFramebufferStatus");
#endif
    }();
    return fn;
}

bool HaveFramebufferFunctions() {
    return glGenFramebuffers != nullptr && glBindFramebuffer != nullptr && glDeleteFramebuffers != nullptr && glGenRenderbuffers != nullptr &&
           glDeleteRenderbuffers != nullptr && glBindRenderbuffer != nullptr && glRenderbufferStorage != nullptr &&
           glFramebufferRenderbuffer != nullptr && CheckFramebufferStatus() != nullptr;
}

class GLOffscreenSurface : public xlOffscreenSurface, public IGLCanvas {
public:
    explicit GLOffscreenSurface(std::function<std::vector<xlGLCanvas*>()> canvases) :
        _canvases(std::move(canvases)) {}

    std::string Name() const override { return "OpenGL"; }

    void Run(const std::function<void()>& fn) override {
        if (!wxThread::IsMain() || !xlOGL3GraphicsContext::IsSharedContextReady() || !HaveFramebufferFunctions()) return;
        for (xlGLCanvas* c : _canvases()) {
            if (c != nullptr && c->MakeGLContextCurrent()) {
                _canvas = c;
                break;
            }
        }
        if (_canvas == nullptr) return;
        fn();
        if (_ctx != nullptr) {
            xlImage scratch;
            End(scratch);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        _canvas = nullptr;
    }

    xlGraphicsContext* Begin(int w, int h, bool is3d) override {
        if (_canvas == nullptr) return nullptr;
        if (_ctx != nullptr) {
            xlImage scratch;
            End(scratch);
        }
        _w = w;
        _h = h;
        _is3d = is3d;
        glGenFramebuffers(1, &_fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, _fbo);
        glGenRenderbuffers(1, &_colour);
        glBindRenderbuffer(GL_RENDERBUFFER, _colour);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, _colour);
        glGenRenderbuffers(1, &_depth);
        glBindRenderbuffer(GL_RENDERBUFFER, _depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, _depth);
        if (CheckFramebufferStatus()(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            FreeFramebuffer();
            return nullptr;
        }
        // As xlGLCanvas::PrepareContextForDrawing sets a frame up.
        glViewport(0, 0, w, h);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glDisable(GL_BLEND);
        if (is3d) {
            glEnable(GL_DEPTH_TEST);
        } else {
            glDisable(GL_DEPTH_TEST);
        }
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        _ctx = new xlOGL3GraphicsContext(this);
        return _ctx;
    }

    bool End(xlImage& out) override {
        if (_ctx == nullptr) return false;
        glFinish();
        out = xlImage(_w, _h);
        std::vector<uint8_t> rows((size_t)_w * _h * 4);
        GLint pack = 4;
        glGetIntegerv(GL_PACK_ALIGNMENT, &pack);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, _w, _h, GL_RGBA, GL_UNSIGNED_BYTE, rows.data());
        glPixelStorei(GL_PACK_ALIGNMENT, pack);
        // GL's first row is the bottom one.
        const size_t stride = (size_t)_w * 4;
        for (int y = 0; y < _h; ++y) {
            uint8_t* dst = out.GetData() + stride * y;
            std::memcpy(dst, rows.data() + stride * (_h - 1 - y), stride);
            for (int x = 0; x < _w; ++x) dst[x * 4 + 3] = 255;
        }
        delete _ctx;
        _ctx = nullptr;
        FreeFramebuffer();
        return true;
    }

    // IGLCanvas: the borrowed canvas's context, our framebuffer.
    bool IsCoreProfile() const override { return _canvas->IsCoreProfile(); }
    bool bindVertexArrayID(uint32_t programID) override { return _canvas->bindVertexArrayID(programID); }
    int GetZDepth() const override { return _canvas->GetZDepth(); }
    double GetGLContentScaleFactor() const override { return 1.0; }
    bool RequiresDepthBuffer() const override { return _is3d; }

private:
    void FreeFramebuffer() {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteFramebuffers(1, &_fbo);
        glDeleteRenderbuffers(1, &_colour);
        glDeleteRenderbuffers(1, &_depth);
        _fbo = _colour = _depth = 0;
    }

    std::function<std::vector<xlGLCanvas*>()> _canvases;
    xlGLCanvas* _canvas = nullptr;
    int _w = 0, _h = 0;
    bool _is3d = false;
    GLuint _fbo = 0, _colour = 0, _depth = 0;
    xlOGL3GraphicsContext* _ctx = nullptr;
};

} // namespace

void RegisterGLOffscreenSurface(std::function<std::vector<xlGLCanvas*>()> canvases) {
    xlSetOffscreenSurfaceFactory([canvases]() -> std::unique_ptr<xlOffscreenSurface> {
        // Only once a canvas has drawn with OpenGL (and so compiled the shared
        // programs); a desktop drawing with Vulkan never does, and gets the
        // built-in Vulkan surface instead.
        if (xlGLCanvas::GetSharedContext() == nullptr || !xlOGL3GraphicsContext::IsSharedContextReady()) return nullptr;
        return std::make_unique<GLOffscreenSurface>(canvases);
    });
}

std::unique_ptr<xlOffscreenSurface> CreateGLOffscreenSurface(xlGLCanvas* canvas) {
    if (!xlOGL3GraphicsContext::IsSharedContextReady() || !HaveFramebufferFunctions()) return nullptr;
    return std::make_unique<GLOffscreenSurface>([canvas]() { return std::vector<xlGLCanvas*>{ canvas }; });
}

#else

#include "graphics/xlOffscreenSurface.h"

std::unique_ptr<xlOffscreenSurface> CreateGLOffscreenSurface(xlGLCanvas* canvas) {
    (void)canvas;
    return nullptr;
}

void RegisterGLOffscreenSurface(std::function<std::vector<xlGLCanvas*>()> canvases) {
    (void)canvases;
}

#endif
