/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <wx/file.h>
#include <wx/image.h>
#include <wx/log.h>
#include <wx/config.h>
#include <wx/msgdlg.h>
#include <log.h>

#include "graphics/GLBackend.h"
#include "graphics/xlGraphicsCapability.h"


#if !defined(__WXMAC__)
#ifdef _MSC_VER
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "GL\gl.h"
#else
    #include <GL/gl.h>
#endif
#include <GL/glext.h>

extern PFNGLGENFRAMEBUFFERSPROC glGenFramebuffers;
extern PFNGLBINDFRAMEBUFFERPROC glBindFramebuffer;
extern PFNGLDELETEFRAMEBUFFERSPROC glDeleteFramebuffers;
extern PFNGLGENRENDERBUFFERSPROC glGenRenderbuffers;
extern PFNGLDELETERENDERBUFFERSPROC glDeleteRenderbuffers;
extern PFNGLBINDRENDERBUFFERPROC glBindRenderbuffer;
extern PFNGLRENDERBUFFERSTORAGEPROC glRenderbufferStorage;
extern PFNGLFRAMEBUFFERRENDERBUFFERPROC glFramebufferRenderbuffer;
extern PFNGLGENVERTEXARRAYSPROC glGenVertexArrays;
extern PFNGLBINDVERTEXARRAYPROC glBindVertexArray;
extern PFNGLDELETEVERTEXARRAYSPROC glDeleteVertexArrays;

static bool hasOpenGL3FramebufferObjects()
{
    return glGenFramebuffers != nullptr
        && glBindFramebuffer != nullptr
        && glDeleteFramebuffers != nullptr
        && glGenRenderbuffers != nullptr
        && glDeleteRenderbuffers != nullptr
        && glBindRenderbuffer != nullptr
        && glRenderbufferStorage != nullptr
        && glFramebufferRenderbuffer != nullptr;
}
#else

// OpenGL is marked deprecated in OSX so we'll turn off the deprecation warnings for this file
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#include "OpenGL/gl3.h"
#define __gl_h_

#include <GL/glext.h>
static bool hasOpenGL3FramebufferObjects()
{
    return true;
}
#endif

#include "xlGLCanvas.h"
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "utils/ExternalHooks.h"
#include "utils/xlImage.h"
#include "graphics/xlOffscreenSurface.h"
#include "xlGLOffscreenSurface.h"
#include "xlOGL3GraphicsContext.h"

#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif

BEGIN_EVENT_TABLE(xlGLCanvas, wxGLCanvas)
    EVT_SIZE(xlGLCanvas::Resized)
    EVT_ERASE_BACKGROUND(xlGLCanvas::OnEraseBackGround)  // Override to do nothing on this event
END_EVENT_TABLE()

#include "graphics/xlMesh.h"
#include "effects/OpenGLShaders.h"
#include "media/VideoWriter.h"




static const int DEPTH_BUFFER_BITS[] = {32, 24, 16, 12, 10, 8};

wxGLContext *xlGLCanvas::m_sharedContext = nullptr;
static bool s_oglContextInitFailed = false;

static wxGLAttributes GetAttributes(int &zdepth, bool only2d) {
    OpenGLShaders::SetupDebugLogging();
    wxGLAttributes atts;
    for (size_t x = only2d ? 5 : 0; x < 6; ++x) {
        atts.Reset();
        atts.PlatformDefaults()
            .RGBA()
            .MinRGBA(8, 8, 8, 8)
            .DoubleBuffer();
        if (!only2d) {
            atts.Depth(DEPTH_BUFFER_BITS[x]);
        }
        atts.EndList();
        if (wxGLCanvas::IsDisplaySupported(atts)) {
            spdlog::debug("Depth of {} supported, using it", DEPTH_BUFFER_BITS[x]);
            zdepth = DEPTH_BUFFER_BITS[x];
            return atts;
        }
        spdlog::debug("Depth of {} not supported", DEPTH_BUFFER_BITS[x]);
    }
    spdlog::debug("Could not find an attribs thats working with MnRGBA\n");
    // didn't find a display, try without MinRGBA
    for (size_t x = only2d ? 5 : 0; x < 6; ++x) {
        atts.Reset();
        atts.PlatformDefaults()
            .RGBA()
            .DoubleBuffer();
        if (!only2d) {
            atts.Depth(DEPTH_BUFFER_BITS[x]);
        }
        atts.EndList();
        if (wxGLCanvas::IsDisplaySupported(atts)) {
            spdlog::debug("Depth of {} supported without MinRGBA, using it", DEPTH_BUFFER_BITS[x]);
            zdepth = DEPTH_BUFFER_BITS[x];
            return atts;
        }
        spdlog::debug("Depth of {} not supported without MinRGBA", DEPTH_BUFFER_BITS[x]);
    }
    spdlog::debug("Could not find an attribs thats working");
    zdepth = 0;
    atts.Reset();
    atts.PlatformDefaults()
        .RGBA()
        .DoubleBuffer()
        .EndList();
    if (wxGLCanvas::IsDisplaySupported(atts)) {
        return atts;
    }
               
    atts.Reset();
    atts.PlatformDefaults()
        .RGBA()
        .MinRGBA(8, 8, 8, 8)
        .DoubleBuffer()
        .EndList();
    if (wxGLCanvas::IsDisplaySupported(atts)) {
        return atts;
    }

    atts.Reset();
    atts.PlatformDefaults()
        .RGBA()
        .DoubleBuffer()
        .EndList();
    if (wxGLCanvas::IsDisplaySupported(atts)) {
        return atts;
    }

    spdlog::debug("Could not find an attribs thats working, using platform defaults");
    atts.Reset();
    atts.PlatformDefaults()
        .Defaults()
        .EndList();
    return atts;
}


static int tempZDepth = 0;
xlGLCanvas::xlGLCanvas(wxWindow* parent, wxWindowID id, const wxPoint& pos,
    const wxSize& size, long style, const wxString& name,
    bool only2d)
    : wxGLCanvas(parent, GetAttributes(tempZDepth, only2d), id, pos, size, wxFULL_REPAINT_ON_RESIZE | wxCLIP_CHILDREN | wxCLIP_SIBLINGS | style, name),
    mWindowWidth(0),
    mWindowHeight(0),
    mWindowResized(false),
    mIsInitialized(false),
    is3d(!only2d),
    _name(name.ToStdString()),
    m_zDepth(only2d ? 0 : tempZDepth),
    m_logger(spdlog::get("opengl"))
{
    m_logger->debug("                    Creating GL Canvas for {}", (const char*)name.c_str());

    this->GetGLCTXAttrs().PlatformDefaults();

#ifdef __WXMSW__
    int origPixelFormat = GetPixelFormat(m_hDC);
    PIXELFORMATDESCRIPTOR pfdOrig;
    DescribePixelFormat(m_hDC,
        origPixelFormat,
        sizeof(PIXELFORMATDESCRIPTOR),
        &pfdOrig
    );
    if ((pfdOrig.dwFlags & PFD_DOUBLEBUFFER) == 0) {
        //For some reason, it didn't honor the DOUBLEBUFFER flag, we'll try and recreate the
        //context and try again using raw Windows OpenGL code.
        //(this tends to happen with the generic GDI driver in Windows 10)
        parent->RemoveChild(this);
        ::ReleaseDC(((HWND)GetHWND()), m_hDC);
        ::DestroyWindow(m_hWnd);
        m_hWnd = nullptr;
        m_hDC = nullptr;

        int r = CreateWindow(parent, id, pos, size, wxFULL_REPAINT_ON_RESIZE | wxCLIP_CHILDREN | wxCLIP_SIBLINGS | style, name);

        PIXELFORMATDESCRIPTOR pfd = {
            sizeof(PIXELFORMATDESCRIPTOR),  //  size of this pfd
            1,                     // version number
            PFD_DRAW_TO_WINDOW     // support window
            | PFD_SUPPORT_OPENGL   // support OpenGL
            | PFD_DOUBLEBUFFER     // double buffered
            ,
            PFD_TYPE_RGBA,         // RGBA type
            24,                    // 24-bit color depth
            0, 0, 0, 0, 0, 0,      // color bits ignored
            8,                     // alpha buffer
            0,                     // shift bit ignored
            0,                     // no accumulation buffer
            0, 0, 0, 0,            // accum bits ignored
            only2d ? (uint8_t)0 : (uint8_t)16,       // 16-bit z-buffer
            0,                     // no stencil buffer
            0,                     // no auxiliary buffer
            PFD_MAIN_PLANE,        // main layer
            0,                     // reserved
            0, 0, 0                // layer masks ignored
        };
        m_hDC = ::GetDC(((HWND)GetHWND()));
        int iPixelFormat = ChoosePixelFormat(m_hDC, &pfd);

        DescribePixelFormat(m_hDC,
            iPixelFormat,
            sizeof(PIXELFORMATDESCRIPTOR),
            &pfd
        );
        m_zDepth = 0;
        if (!only2d) {
            m_zDepth = 16;
        }

        SetPixelFormat(m_hDC, iPixelFormat, &pfd);
    }
#endif
}

xlGLCanvas::xlGLCanvas(wxWindow* parent,
    const wxGLAttributes& dispAttrs,
    const wxString& name)
    : wxGLCanvas(parent, dispAttrs, -1, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE | wxCLIP_CHILDREN | wxCLIP_SIBLINGS, name),
    mWindowWidth(0),
    mWindowHeight(0),
    mWindowResized(false),
    mIsInitialized(false),
    _name(name.ToStdString()),
    m_logger(spdlog::get("opengl"))
{
    m_logger ->debug("                    Creating GL Canvas for {}", (const char*)name.c_str());

    this->GetGLCTXAttrs().PlatformDefaults();

#ifdef __WXMSW__
    int const origPixelFormat = GetPixelFormat(m_hDC);
    PIXELFORMATDESCRIPTOR pfdOrig;
    DescribePixelFormat(m_hDC,
        origPixelFormat,
        sizeof(PIXELFORMATDESCRIPTOR),
        &pfdOrig
    );
    printf("PixelFormatFlags:  %08X\n", pfdOrig.dwFlags);
#endif
}

xlGLCanvas::~xlGLCanvas()
{
    if (m_context && m_context != m_sharedContext) {
        // VAOs owned by m_context are freed automatically when the context is destroyed.
        // Do not call SetCurrent here: the window may already be hidden or destroyed
        // (e.g. during app shutdown), which causes an assert in wxGLContextX11::SetCurrent.
        delete m_context;
    }
}

#if defined(__WXMSW__)
static const char * getStringForSource(GLenum source) {

    switch(source) {
    case GL_DEBUG_SOURCE_API_ARB:
        return("API");
    case GL_DEBUG_SOURCE_WINDOW_SYSTEM_ARB:
        return("Window System");
    case GL_DEBUG_SOURCE_SHADER_COMPILER_ARB:
        return("Shader Compiler");
    case GL_DEBUG_SOURCE_THIRD_PARTY_ARB:
        return("Third Party");
    case GL_DEBUG_SOURCE_APPLICATION_ARB:
        return("Application");
    case GL_DEBUG_SOURCE_OTHER_ARB:
        return("Other");
    default:
        return("");
    }
}

// aux function to translate severity to string
static const char *getStringForSeverity(GLenum severity) {

    switch(severity) {
    case GL_DEBUG_SEVERITY_HIGH_ARB:
        return("High");
    case GL_DEBUG_SEVERITY_MEDIUM_ARB:
        return("Medium");
    case GL_DEBUG_SEVERITY_LOW_ARB:
        return("Low");
    default:
        return("");
    }
}

// aux function to translate type to string
static const char* getStringForType(GLenum type)
{
    switch (type) {
    case GL_DEBUG_TYPE_ERROR_ARB:
        return("Error");
    case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR_ARB:
        return("Deprecated Behaviour");
    case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR_ARB:
        return("Undefined Behaviour");
    case GL_DEBUG_TYPE_PORTABILITY_ARB:
        return("Portability Issue");
    case GL_DEBUG_TYPE_PERFORMANCE_ARB:
        return("Performance Issue");
    case GL_DEBUG_TYPE_OTHER_ARB:
        return("Other");
    default:
        return("");
    }
}

void CALLBACK DebugLog(GLenum source, GLenum type, GLuint id, GLenum severity,
    GLsizei length, const GLchar* message, const GLvoid* userParam)
{
    spdlog::get("opengl")->info("Type : {}; Source : {}; ID : {}; Severity : {}\n Message: {}",
        getStringForType(type),
        getStringForSource(source),
        id,
        getStringForSeverity(severity),
        message);
}

void CALLBACK DebugLogAMD(GLuint id, GLenum category, GLenum severity, GLsizei length, const GLchar* message, void* userParam)
{
    spdlog::get("opengl")->info("{}; ID : {}; Severity : {}\n Message: {}",
        getStringForType(category),
        id,
        getStringForSeverity(severity),
        message);
}


void AddDebugLog(xlGLCanvas* c)
{
    PFNGLDEBUGMESSAGECALLBACKARBPROC glDebugMessageCallbackARB = (PFNGLDEBUGMESSAGECALLBACKARBPROC)wglGetProcAddress("glDebugMessageCallbackARB");
    PFNGLDEBUGMESSAGECONTROLARBPROC glDebugMessageControlARB = (PFNGLDEBUGMESSAGECONTROLARBPROC)wglGetProcAddress("glDebugMessageControlARB");
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    auto logger = spdlog::get("opengl");
    if (glDebugMessageCallbackARB == nullptr) {
        logger->debug("Did not find debug callback ARB, attempting 4.3");
        glDebugMessageCallbackARB = (PFNGLDEBUGMESSAGECALLBACKARBPROC)wglGetProcAddress("glDebugMessageCallback");
        glDebugMessageControlARB = (PFNGLDEBUGMESSAGECONTROLARBPROC)wglGetProcAddress("glDebugMessageControl");
    }

    if (glDebugMessageCallbackARB != nullptr) {
        logger->debug("Adding debug callback.  {:#x}", reinterpret_cast<uintptr_t>(glDebugMessageControlARB));
        LOG_GL_ERRORV(glDebugMessageCallbackARB(DebugLog, c));
        if (glDebugMessageControlARB != nullptr) {
            GLuint unusedIds = 0;
            glDebugMessageControlARB(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, &unusedIds, GL_TRUE);
        }
    }
    PFNGLDEBUGMESSAGECALLBACKAMDPROC glDebugMessageCallbackAMD = (PFNGLDEBUGMESSAGECALLBACKAMDPROC)wglGetProcAddress("glDebugMessageCallbackAMD");
    if (glDebugMessageCallbackAMD != nullptr) {
        logger->debug("Adding AMD debug callback");
        LOG_GL_ERRORV(glDebugMessageCallbackAMD(DebugLogAMD, c));
    }
    glEnable(GL_DEBUG_OUTPUT);
}
#else
void AddDebugLog(xlGLCanvas *c) {
    glEnable(GL_DEBUG_OUTPUT);
}
#endif


void xlGLCanvas::DisplayWarning(const wxString& msg)
{
    ::DisplayWarning("Graphics Driver Problem: " + msg, this);
}

wxImage* xlGLCanvas::GrabImage(wxSize size /*=wxSize(0,0)*/)
{
    if (m_context == nullptr)
        return nullptr;

    if (!m_context->SetCurrent(*this))
        return nullptr;

    int width = mWindowWidth * GetContentScaleFactor();
    int height = mWindowHeight * GetContentScaleFactor();
    bool canScale = hasOpenGL3FramebufferObjects() && IsCoreProfile();
    if (canScale && size != wxSize(0, 0)) {
        width = size.GetWidth();
        height = size.GetHeight();
    }

    // We'll grab the image as RGBA and then convert to the RGB format that
    // wxImage uses; also doing a vertical flip along the way.

    GLubyte* tmpBuf = new GLubyte[width * 4 * height];

    GLint currentUnpackAlignment = 1;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &currentUnpackAlignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

    if (canScale) {
        GLuint fbID = 0, rbID = 0, depthRB = 0;

        glGenRenderbuffers(1, &rbID);
        glBindRenderbuffer(GL_RENDERBUFFER, rbID);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA, width, height);

        glGenRenderbuffers(1, &depthRB);
        glBindRenderbuffer(GL_RENDERBUFFER, depthRB);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT, width, height);

        glGenFramebuffers(1, &fbID);
        glBindFramebuffer(GL_FRAMEBUFFER, fbID);
        glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rbID);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthRB);

        render();

        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, tmpBuf);

        glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteFramebuffers(1, &fbID);

        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glDeleteRenderbuffers(1, &rbID);
        glDeleteRenderbuffers(1, &depthRB);
    }
    else {
        GLint currentReadBuffer = GL_NONE;
        glGetIntegerv(GL_READ_BUFFER, &currentReadBuffer);

        glReadBuffer(GL_FRONT);
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, tmpBuf);

        glReadBuffer(currentReadBuffer);
    }

    glPixelStorei(GL_UNPACK_ALIGNMENT, currentUnpackAlignment);

    // copying to wxImage
    wxSize dstSize = (canScale && size != wxSize(0, 0))
        ? wxSize(width, height)
        : wxSize(mWindowWidth * GetContentScaleFactor(),
            mWindowHeight * GetContentScaleFactor());
    unsigned char* buf = (unsigned char*)malloc(dstSize.GetWidth() * 3 * dstSize.GetHeight());
    if (buf != nullptr) {
        unsigned char* dst = buf;
        for (int y = dstSize.GetHeight() - 1; y >= 0; --y) {
            const unsigned char* src = tmpBuf + 4 * width * y;
            for (int x = 0; x < dstSize.GetWidth(); ++x, src += 4, dst += 3) {
                dst[0] = src[0];
                dst[1] = src[1];
                dst[2] = src[2];
            }
        }
    }

    delete[] tmpBuf;

    return new wxImage(dstSize.GetWidth(), dstSize.GetHeight(), buf, false);
}

void xlGLCanvas::SetCurrentGLContext()
{
    MakeGLContextCurrent();
}

bool xlGLCanvas::CanUseGLContext()
{
#ifdef __WXGTK__
    // On Linux/GLX we only need a realized X window (valid XID), not a visible one.
    // A hidden-but-realized canvas still has a valid drawable for glXMakeCurrent.
    if (GetXWindow() == 0 && offscreenCapture && GetHandle() != nullptr) {
        // Never shown: realizing it (and its parents) makes the X window.
        gtk_widget_realize(GetHandle());
    }
    return GetXWindow() != 0;
#else
    return offscreenCapture || IsShownOnScreen();
#endif
}

bool xlGLCanvas::MakeGLContextCurrent()
{
    if (!CanUseGLContext()) {
        return false;
    }
    static bool errorDisplayed = false;
    glGetError();
    if (m_context == nullptr) {
        LOG_GL_ERRORV(CreateGLContext());
        if (m_context == nullptr) {
            if (!errorDisplayed) {
                errorDisplayed = true;
                m_logger->error("Could not create GL context ... aborting.");
                wxMessageBox("Critical error preparing context to draw on. Likely you need to update your video drivers.");
            }
            return false;
        }
    }
    bool current = false;
    LOG_GL_ERRORV(current = m_context->SetCurrent(*this));
    return current;
}

void xlGLCanvas::CreateGLContext() {
    if (!CanUseGLContext()) {
        return;
    }
    if (m_context == nullptr) {
        wxGLContext *base = m_sharedContext;
        //trying to detect OGL versions and stuff can result in unwanted logs
        wxLogLevel cur = wxLog::GetLogLevel();
        wxLog::SetLogLevel(wxLOG_Error);
        wxLog::Suspend();
        
        wxGLContextAttrs atts;
        atts.PlatformDefaults().OGLVersion(3, 3).CoreProfile();
        //if (logger_opengl_trace.isDebugEnabled()) {
        //    atts.ForwardCompatible().DebugCtx();
        //}
        atts.EndList();
        glGetError();
        LOG_GL_ERRORV(m_context = new wxGLContext(this, base, &atts));
        if (!m_context || !m_context->IsOK()) {
            m_logger->debug("Could not create a valid CoreProfile context");
            if (m_context) {
                LOG_GL_ERRORV(delete m_context);
            }
            m_context = nullptr;
            
            wxGLContextAttrs atts2;
            atts2.PlatformDefaults().OGLVersion(2, 1);
            //if (logger_opengl_trace.isDebugEnabled()) {
            //    atts2.ForwardCompatible().DebugCtx();
            //}
            atts2.EndList();
            glGetError();
            LOG_GL_ERRORV(m_context = new wxGLContext(this, base, &atts2));
        }
        if (m_context && !m_context->IsOK()) {
            LOG_GL_ERRORV(delete m_context);
            m_context = nullptr;
        }
        if (m_context == nullptr) {
            glGetError();
            LOG_GL_ERRORV(m_context = new wxGLContext(this, base));
        }
        if (m_context && !m_context->IsOK()) {
            LOG_GL_ERRORV(delete m_context);
            m_context = nullptr;
        }
        wxLog::SetLogLevel(cur);
        wxLog::Resume();

        
        if (m_context == nullptr) {
            m_logger->error("Error creating GL context.");
            m_context = m_sharedContext;
        } else if (m_sharedContext == nullptr) {
            //use this as the shared context, then create a new one.
            m_sharedContext = m_context;
            m_context->SetCurrent(*this);
            
            const GLubyte* str = glGetString(GL_VERSION);
            const GLubyte* sharedRend = glGetString(GL_RENDERER);
            const GLubyte* sharedVend = glGetString(GL_VENDOR);
            // Into the machine-config banner, not just the log: a machine whose
            // driver cannot give us a usable context is exactly the one whose
            // crash report needs to say so, and the log may have rotated.
            xlGraphicsCapability::Instance().RecordGL((const char*)str, (const char*)sharedRend, (const char*)sharedVend);
            if (str[0] <= '1') {
                static bool hasWarned = false;
                if (!hasWarned) {
                    hasWarned = true;
                    CallAfter([]() {
                        wxMessageBox("OpenGL 1.x/2.x are no longer supported.  Please update your video drivers.",
                                     "OpenGL Version",
                                      wxICON_INFORMATION | wxCENTER | wxOK);
                    });
                }
            }
            
            if (!xlOGL3GraphicsContext::InitializeSharedContext()) {
                m_logger->error("Failed to initialise shared OpenGL context.");
                xlGraphicsCapability::Instance().RecordGLInitFailed();
                s_oglContextInitFailed = true;
            }

            m_context = nullptr;
            CreateGLContext();
        } else {
            m_context->SetCurrent(*this);
            const GLubyte* str = glGetString(GL_VERSION);
            const GLubyte* rend = glGetString(GL_RENDERER);
            const GLubyte* vend = glGetString(GL_VENDOR);
            std::string configs = fmt::format("{} - glVer:  {}  ({})({})",
                GetName().ToStdString(),
                (const char*)str,
                (const char*)rend,
                (const char*)vend);

            if (str[0] > '3') {
                isCoreProfile = true;
            } else if (str[0] == '3') {
                isCoreProfile = str[2] >= '3';
            } else {
                isCoreProfile = false;
            }
            m_logger->info(configs);
            printf("%s\n", configs.c_str());

            m_logger->info("GL backend (compiled): {}",
                           xlGLBackend::ToString(xlGLBackend::CompiledBackend()));

            if (m_logger->level() == spdlog::level::level_enum::debug) {
                AddDebugLog(this);
            }
            InitializeGLContext();
        }
    }
}

void xlGLCanvas::Resized(wxSizeEvent& evt)
{
    mWindowWidth = evt.GetSize().GetWidth();
    mWindowHeight = evt.GetSize().GetHeight();
    mWindowResized = true;
    Refresh();
}

double xlGLCanvas::translateToBacking(double x) const {
    if (offscreenCapture) {
        return x; // the window size is already in capture pixels
    }
    return GetContentScaleFactor() * x;
}
double xlGLCanvas::mapLogicalToAbsolute(double x) const {
    if (drawingUsingLogicalSize()) {
        return x;
    }
    return translateToBacking(x);
}

void xlGLCanvas::PrepareCanvas() {
    InitializeGLCanvas();
}

xlGraphicsContext *xlGLCanvas::PrepareContextForDrawing() {
    return PrepareContextForDrawing(ClearBackgroundColor());
}
xlGraphicsContext* xlGLCanvas::PrepareContextForDrawing(const xlColor &bg) {
    if (offscreenCapture) {
        return offscreenSurface->Begin((int)mWindowWidth, (int)mWindowHeight, RequiresDepthBuffer());
    }
    if (s_oglContextInitFailed) {
        return nullptr;
    }
    InitializeGLContext();
    SetCurrentGLContext();
    // InitializeGLContext is what creates the shared context and therefore what
    // sets s_oglContextInitFailed, so the check above is vacuous on the very
    // first canvas to draw. Without this second check a session that fell back
    // to the 1.1 software rasterizer (no ICD, RDP, ...) got a live context with
    // every gl* entry point null and died calling glUseProgram.
    if (s_oglContextInitFailed) {
        return nullptr;
    }

    float r = bg.red;
    float g = bg.green;
    float b = bg.blue;
    float a = bg.alpha;
    r /= 255.0f;
    g /= 255.0f;
    b /= 255.0f;
    a /= 255.0f;
    LOG_GL_ERRORV(glClearColor(r, g, b, a));
    LOG_GL_ERRORV(glDisable(GL_BLEND));
    if (!is3d) {
        LOG_GL_ERRORV(glDisable(GL_DEPTH_TEST));
    } else {
        LOG_GL_ERRORV(glEnable(GL_DEPTH_TEST));
    }
    LOG_GL_ERRORV(glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));
    LOG_GL_ERRORV(glClear(GL_COLOR_BUFFER_BIT | (is3d ? GL_DEPTH_BUFFER_BIT : 0)));

    return new xlOGL3GraphicsContext(this);
}
void xlGLCanvas::FinishDrawing(xlGraphicsContext* ctx, bool display) {
    if (offscreenCapture) {
        offscreenFrameReady = offscreenSurface->End(*offscreenFrame); // deletes ctx
        return;
    }
    if (display) {
        SwapBuffers();
    }
    delete ctx;
}

std::unique_ptr<xlOffscreenSurface> xlGLCanvas::createOffscreenSurface() {
    // Making the context current also creates it, and the shared one, if no
    // canvas has drawn yet.
    if (!MakeGLContextCurrent() || s_oglContextInitFailed) {
        return nullptr;
    }
    return CreateGLOffscreenSurface(this);
}

bool xlGLCanvas::renderOffscreen(int w, int h, const std::function<void()>& draw) {
    if (w <= 0 || h <= 0 || offscreenCapture) {
        return false;
    }
    struct Restore {
        xlGLCanvas* c;
        size_t w, h;
        int resized;
        ~Restore() {
            c->mWindowWidth = w;
            c->mWindowHeight = h;
            c->mWindowResized = resized; // the window's own next frame still has to see it
            c->offscreenCapture = false;
        }
    } restore{ this, mWindowWidth, mWindowHeight, mWindowResized };
    offscreenFrameReady = false;
    offscreenCapture = true;
    if (offscreenSurface == nullptr) {
        offscreenSurface = createOffscreenSurface();
        if (offscreenSurface == nullptr) {
            m_logger->error("{}: no offscreen surface to draw a {}x{} frame in", _name, w, h);
            return false;
        }
        offscreenFrame = std::make_unique<xlImage>();
        m_logger->info("{}: drawing offscreen with {}", _name, offscreenSurface->Name());
    }
    // After creating the surface: realizing the window sends it a size event.
    restore.w = mWindowWidth;
    restore.h = mWindowHeight;
    restore.resized = mWindowResized;
    mWindowWidth = w;
    mWindowHeight = h;
    offscreenSurface->Run(draw);
    return offscreenFrameReady;
}

void xlGLCanvas::releaseCapture() {
    offscreenSurface.reset();
    offscreenFrame.reset();
    offscreenFrameReady = false;
}

bool xlGLCanvas::getFrameForExport(VideoWriterFrame& frame) {
    const int w = frame.width;
    const int h = frame.height;
    if (!offscreenFrameReady || frame.rgbBuffer == nullptr || w != offscreenFrame->GetWidth() || h != offscreenFrame->GetHeight() ||
        (size_t)frame.rgbBufferSize < (size_t)w * h * 3) {
        return false;
    }
    const uint8_t* src = offscreenFrame->GetData();
    uint8_t* dst = frame.rgbBuffer;
    for (size_t i = (size_t)w * h; i > 0; --i, src += 4, dst += 3) {
        dst[0] = src[0];
        dst[1] = src[1];
        dst[2] = src[2];
    }
    return true;
}

bool xlGLCanvas::bindVertexArrayID(uint32_t pid) {
    if (!IsCoreProfile()) {
        return false;
    }
    GLuint vid = vertexArrayIds[pid];
    if (vid == 0) {
        LOG_GL_ERRORV(glGenVertexArrays(1, &vid));
        vertexArrayIds[pid] = vid;
    }
    LOG_GL_ERRORV(glBindVertexArray(vid));
    return true;
}


#ifdef __WXOSX__
#pragma clang diagnostic pop
#endif
