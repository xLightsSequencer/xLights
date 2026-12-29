#pragma once


#include "osxUtilsUI/wxMetalCanvas.hpp"
#include "graphics/xlGraphicsContext.h"
#include "graphics/metal/IMetalCanvas.h"

#include <functional>

class MSAATextureInfo;
class DepthTextureInfo;
class CaptureBufferInfo;
struct VideoWriterFrame;
class xlMetalCanvas : public wxMetalCanvas, public IMetalCanvas {
public:
    xlMetalCanvas(wxWindow *parent,
                  wxWindowID id = wxID_ANY,
                  const wxPoint& pos = wxDefaultPosition,
                  const wxSize& size = wxDefaultSize,
                  long style = 0,
                  const wxString& name = "",
                  bool only2d = true);
    xlMetalCanvas(wxWindow *parent, const wxString& name) : xlMetalCanvas(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, name) {}

    virtual ~xlMetalCanvas();


    int getWidth() const { return mWindowWidth; }
    int getHeight() const { return mWindowHeight; }
    // In device pixels, which getWidth() / getHeight() already are here but not on xlGLCanvas.
    wxSize GetPixelSize() const { return wxSize(mWindowWidth, mWindowHeight); }

    void Resized(wxSizeEvent& evt);
    void OnEraseBackGround(wxEraseEvent& event) {};

    xlColor ClearBackgroundColor() const override;

    double translateToBacking(double x) const override;
    double mapLogicalToAbsolute(double x) const;

    bool drawingUsingLogicalSize() const override;

    bool Is3D() { return is3d; }

    // IMetalCanvas interface
    std::string getName() const override { return wxMetalCanvas::getName(); }
    bool usesMSAA() override { return wxMetalCanvas::usesMSAA(); }
    bool RequiresDepthBuffer() const override { return wxMetalCanvas::RequiresDepthBuffer(); }
    void* getMetalDelegate() override;

#ifdef __OBJC__
    // Non-virtual ObjC accessors used by the delegate implementation
    id<MTLTexture> getMSAATexture(int w, int h);
    id<MTLTexture> getDepthTexture(int w, int h);
#endif

    void captureNextFrame(int w, int h);
    bool getFrameForExport(VideoWriterFrame& frame);

    // Runs draw() with the canvas acting as a w x h pixel window that draws into
    // the capture texture, whatever the real window's size or visibility. True
    // when a frame was drawn; getFrameForExport() then returns it.
    bool isOffscreenCapture() const { return offscreenCapture; }
    bool renderOffscreen(int w, int h, const std::function<void()>& draw);
    void releaseCapture();
    wxImage *GrabImage(wxSize size = wxSize(0,0));

    virtual void render() {};
protected:
    DECLARE_EVENT_TABLE()

    virtual void PrepareCanvas();
    virtual xlGraphicsContext* PrepareContextForDrawing();
    virtual void FinishDrawing(xlGraphicsContext *ctx, bool display = true);
    wxImage *GrabCapturedImage();



    size_t mWindowWidth;
    size_t mWindowHeight;
    int mWindowResized;
    bool mIsInitialized = false;
    bool firstDraw = true;
    wxString mName;

    MSAATextureInfo *msaaTextures[3] = {nullptr, nullptr, nullptr};
    int curMSAATexture = 0;
    DepthTextureInfo *depthTextures[3] = {nullptr, nullptr, nullptr};
    int curDepthTexture = 0;

    CaptureBufferInfo *captureBuffer = nullptr;
    bool offscreenCapture = false;
    void *metalDelegate_ = nullptr;
};
