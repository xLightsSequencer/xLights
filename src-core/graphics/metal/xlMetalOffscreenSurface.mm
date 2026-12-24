/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#import <Metal/Metal.h>

#include "../xlOffscreenSurface.h"
#include "../../utils/xlImage.h"
#include "IMetalCanvas.h"
#include "xlMetalGraphicsContext.h"
#include "osxUtils/MetalDeviceManager.h"

#include <cstring>

namespace {

// A canvas with no layer: the context draws into our texture. Like the
// on-screen canvases, a 3D frame gets MSAA and a depth buffer and a 2D one
// neither, so the shared pipeline-state cache keys line up.
class OffscreenMetalCanvas : public IMetalCanvas, public IMetalCanvasDelegate {
public:
    OffscreenMetalCanvas() { MetalDeviceManager::instance().retain(); }
    ~OffscreenMetalCanvas() override {
        msaa = nil;
        depth = nil;
        MetalDeviceManager::instance().release();
    }

    bool is3d = false;

    // IMetalCanvas
    std::string getName() const override { return "OffscreenPreview"; }
    xlColor ClearBackgroundColor() const override { return xlBLACK; }
    bool usesMSAA() override { return is3d && getMSAASampleCount() > 1; }
    bool RequiresDepthBuffer() const override { return is3d; }
    bool drawingUsingLogicalSize() const override { return false; }
    double translateToBacking(double x) const override { return x; }
    void* getMetalDelegate() override { return static_cast<IMetalCanvasDelegate*>(this); }

    // IMetalCanvasDelegate
    id<MTLDevice> getMTLDevice() override { return MetalDeviceManager::instance().getMTLDevice(); }
    id<MTLCommandQueue> getMTLCommandQueue() override { return MetalDeviceManager::instance().getMTLCommandQueue(); }
    id<MTLCommandQueue> getBltCommandQueue() override { return MetalDeviceManager::instance().getBltCommandQueue(); }
    id<MTLLibrary> getMTLLibrary() override { return MetalDeviceManager::instance().getMTLLibrary(); }
    int getMSAASampleCount() override { return MetalDeviceManager::instance().getMSAASampleCount(); }
    id<MTLDepthStencilState> getDepthStencilStateLE() override { return MetalDeviceManager::instance().getDepthStencilStateLE(); }
    id<MTLDepthStencilState> getDepthStencilStateL() override { return MetalDeviceManager::instance().getDepthStencilStateL(); }
    id<MTLRenderPipelineState> getPipelineState(const std::string& name, const char* vShader, const char* fShader, bool blending) override {
        return MetalDeviceManager::instance().getPipelineState(name, vShader, fShader, blending, RequiresDepthBuffer(), usesMSAA(),
                                                               MTLPixelFormatBGRA8Unorm);
    }
    void addToSyncPoint(id<MTLCommandBuffer> buffer, id<CAMetalDrawable> drawable) override { [buffer commit]; }
    id<CAMetalDrawable> getNextDrawable() override { return nil; }

    id<MTLTexture> getMSAATexture(int w, int h) override {
        if (msaa == nil || (int)msaa.width != w || (int)msaa.height != h) {
            msaa = MakeTexture(MTLPixelFormatBGRA8Unorm, w, h, true);
        }
        return msaa;
    }
    id<MTLTexture> getDepthTexture(int w, int h) override {
        const bool multi = usesMSAA();
        if (depth == nil || (int)depth.width != w || (int)depth.height != h || (depth.sampleCount > 1) != multi) {
            depth = MakeTexture(MTLPixelFormatDepth32Float, w, h, multi);
        }
        return depth;
    }

    id<MTLTexture> MakeTexture(MTLPixelFormat format, int w, int h, bool multi) {
        MTLTextureDescriptor* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format width:w height:h mipmapped:NO];
        d.usage = MTLTextureUsageRenderTarget;
        d.storageMode = MTLStorageModePrivate;
        if (multi) {
            d.textureType = MTLTextureType2DMultisample;
            d.sampleCount = getMSAASampleCount();
        }
        return [getMTLDevice() newTextureWithDescriptor:d];
    }

private:
    id<MTLTexture> msaa = nil;
    id<MTLTexture> depth = nil;
};

class MetalOffscreenSurface : public xlOffscreenSurface {
public:
    std::string Name() const override { return "Metal"; }

    bool Usable() {
        id<MTLDevice> device = canvas.getMTLDevice();
        if (device == nil) return false;
        // The preview shaders come from the app's UIMetalShaders.metallib; a
        // program without it (a test runner) can't draw.
        return MetalDeviceManager::instance().getPipelineState("singleColorProgram", "singleColorVertexShader", "colorFragmentShader", false, false, false,
                                                               MTLPixelFormatBGRA8Unorm) != nil;
    }

    xlGraphicsContext* Begin(int w, int h, bool is3d) override {
        End(scratch);
        @autoreleasepool {
            canvas.is3d = is3d;
            if (target == nil || (int)target.width != w || (int)target.height != h) {
                MTLTextureDescriptor* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:w height:h mipmapped:NO];
                d.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
                d.storageMode = MTLStorageModePrivate;
                target = [canvas.getMTLDevice() newTextureWithDescriptor:d];
                capture = [canvas.getMTLDevice() newBufferWithLength:(NSUInteger)w * h * 4 options:MTLResourceStorageModeShared];
            }
            if (target == nil || capture == nil) return nullptr;
            ctx = new xlMetalGraphicsContext(&canvas, target, false);
            if (!ctx->isValid()) {
                delete ctx;
                ctx = nullptr;
            }
        }
        return ctx;
    }

    bool End(xlImage& out) override {
        if (ctx == nullptr) return false;
        @autoreleasepool {
            ctx->Commit(false, capture);
            delete ctx;
            ctx = nullptr;
        }
        const int w = (int)target.width, h = (int)target.height;
        out = xlImage(w, h);
        const uint8_t* src = (const uint8_t*)[capture contents];
        uint8_t* dst = out.GetData();
        for (size_t i = 0; i < (size_t)w * h; ++i) {
            dst[i * 4 + 0] = src[i * 4 + 2];
            dst[i * 4 + 1] = src[i * 4 + 1];
            dst[i * 4 + 2] = src[i * 4 + 0];
            dst[i * 4 + 3] = 255;
        }
        return true;
    }

    ~MetalOffscreenSurface() override {
        if (ctx != nullptr) End(scratch);
    }

private:
    OffscreenMetalCanvas canvas;
    id<MTLTexture> target = nil;
    id<MTLBuffer> capture = nil;
    xlMetalGraphicsContext* ctx = nullptr;
    xlImage scratch;
};

} // namespace

std::unique_ptr<xlOffscreenSurface> xlCreateMetalOffscreenSurface() {
    auto s = std::make_unique<MetalOffscreenSurface>();
    if (!s->Usable()) return nullptr;
    return s;
}
