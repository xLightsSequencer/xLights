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

#ifdef _MSC_VER
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include "wx/glcanvas.h"
#include "graphics/xlGraphicsContext.h"
#include "IGLCanvas.h"

#include <log.h>

#include <functional>
#include <memory>

class wxImage;
class xlImage;
class xlOffscreenSurface;

struct VideoWriterFrame;

class xlGLCanvas
    : public wxGLCanvas, public IGLCanvas
{
    public:
        xlGLCanvas(wxWindow* parent,
                   wxWindowID id,
                   const wxPoint &pos=wxDefaultPosition,
                   const wxSize &size=wxDefaultSize,
                   long style=0,
                   const wxString &name=wxPanelNameStr,
                   bool only2d = true);
        xlGLCanvas(wxWindow* parent,
                   const wxGLAttributes& dispAttrs,
                   const wxString &name = wxPanelNameStr);
        virtual ~xlGLCanvas();

        void SetCurrentGLContext();
        // As SetCurrentGLContext; false when the context couldn't be made current
        // (the window isn't shown yet, or has no context).
        bool MakeGLContextCurrent();

        const std::string &getName() const { return _name; }
    
        int getWidth() const { return mWindowWidth; }
        int getHeight() const { return mWindowHeight; }
        // In device pixels, on every platform and canvas.
        wxSize GetPixelSize() const { return wxSize(wxRound(mWindowWidth * GetContentScaleFactor()), wxRound(mWindowHeight * GetContentScaleFactor())); }

        double translateToBacking(double x) const;
        double mapLogicalToAbsolute(double x) const;


        void DisplayWarning(const wxString &msg);

		// Grab a copy of the front buffer (at window dimensions by default); it's the
		// caller's responsibility to delete the image when done with it
		wxImage *GrabImage( wxSize size = wxSize(0,0) );

        // Runs draw() with the canvas acting as a w x h pixel window that draws into
        // an offscreen surface, whatever the real window's size or visibility. True
        // when a frame was drawn; getFrameForExport() then returns it.
        bool renderOffscreen(int w, int h, const std::function<void()>& draw);
        bool isOffscreenCapture() const { return offscreenCapture; }
        bool getFrameForExport(VideoWriterFrame& frame);
        void releaseCapture();

        virtual void render() {};
    
        int GetZDepth() const override { return m_zDepth;}
        bool IsCoreProfile() const override { return isCoreProfile;}
        double GetGLContentScaleFactor() const override { return GetContentScaleFactor(); }
        static wxGLContext *GetSharedContext() { return m_sharedContext; }

        virtual xlColor ClearBackgroundColor() const { return xlBLACK; }
        virtual bool drawingUsingLogicalSize() const { return true; }


        virtual void PrepareCanvas();
        virtual xlGraphicsContext* PrepareContextForDrawing();
        virtual xlGraphicsContext* PrepareContextForDrawing(const xlColor &bg);
        virtual void FinishDrawing(xlGraphicsContext* ctx, bool display = true);
        void Resized(wxSizeEvent& evt);

        virtual bool RequiresDepthBuffer() const override { return false; }

    
        bool bindVertexArrayID(uint32_t pid) override;
    protected:
      	DECLARE_EVENT_TABLE()

        size_t mWindowWidth;
        size_t mWindowHeight;
        int mWindowResized;
        bool mIsInitialized;

        virtual void InitializeGLCanvas() { mIsInitialized = true; };
        virtual void InitializeGLContext() {}
        void OnEraseBackGround(wxEraseEvent& event) {};

        void CreateGLContext();

        // The surface renderOffscreen draws into; nullptr when there is none.
        virtual std::unique_ptr<xlOffscreenSurface> createOffscreenSurface();

        bool is3d = false;
    private:
        std::string _name;
        wxGLContext* m_context = nullptr;
        int  m_zDepth = 0;
        bool isCoreProfile = false;
        std::map<GLuint, GLuint> vertexArrayIds;
    
        static wxGLContext *m_sharedContext;

        std::shared_ptr<spdlog::logger> m_logger{ nullptr };

        // True when the context can be used: the window is on screen, or is only
        // lending its context to an offscreen frame.
        bool CanUseGLContext();

        bool offscreenCapture = false;
        bool offscreenFrameReady = false;
        std::unique_ptr<xlOffscreenSurface> offscreenSurface;
        std::unique_ptr<xlImage> offscreenFrame;
};
