#pragma once

#include <Metal/Metal.h>
#include <MetalKit/MetalKit.h>

#include <array>
#include <atomic>
#include <functional>

#include "GPURenderUtils.h"
#include "MetalEffectDataTypes.h"
#include "../../render/PixelBuffer.h"

class PixelBufferClass;
class RenderBuffer;

class MetalPixelBufferComputeData {
public:
    MetalPixelBufferComputeData();
    ~MetalPixelBufferComputeData() = default;

    bool doTransitions(PixelBufferClass *pixelBuffer, int layer, RenderBuffer *prevRB);
    bool doBlendLayers(PixelBufferClass *pixelBuffer, int effectPeriod, const std::vector<bool>& validLayers, int saveLayer, bool saveToPixels);

    bool doTransition(id<MTLComputePipelineState> f, TransitionData &data, RenderBuffer *buffer, RenderBuffer *prevRB);
    bool doMap(id<MTLComputePipelineState> f, TransitionData &data, RenderBuffer *buffer);
    bool doTransition(id<MTLComputePipelineState> f, TransitionData &data, RenderBuffer *buffer, id<MTLBuffer> prev);

    id<MTLBuffer> sparkleBuffer;
    size_t sparkleBufferCount = 0;
    // The blend accumulator.  With privateBlendScratch it is GPU-private and
    // each blend ends with a blit of it into blendReadback, the shared array
    // the CPU reads (node SetColor loop, DeferNodeColors); otherwise the CPU
    // reads it directly and blendReadback stays nil.  Either stays valid until
    // the next blend that writes it: a canvas pre-load of a layer above 0 leaves
    // blendReadback alone.
    id<MTLBuffer> tmpBufferBlend;
    id<MTLBuffer> blendReadback;
    // A blend with no valid input layers publishes the accumulator unwritten,
    // so a new one must read as zero.  A private one cannot be memset: the next
    // blend encodes a fill, and the flag clears once that blend has completed.
    bool blendAccumNeedsZero = false;
};

class MetalRenderBufferComputeData {
public:
    enum CurrentDataLocation {
        BUFFER,
        TEXTURE
    };
    
    MetalRenderBufferComputeData(RenderBuffer *rb, MetalPixelBufferComputeData *pixelBufferData, int l);
    ~MetalRenderBufferComputeData();
    
    void bufferResized();

    MetalPixelBufferComputeData *pixelBufferData;


    static MetalRenderBufferComputeData *getMetalRenderBufferComputeData(RenderBuffer *);

    id<MTLCommandBuffer> getCommandBuffer(const std::string &postfix = "");
    void abortCommandBuffer();

    // An effect's compute pass on `commandBuffer` (from getCommandBuffer()):
    // opens an encoder labelled `label` with `fn` bound, lets `encode` set the
    // arguments and dispatch (it may bind another pipeline for a later pass),
    // ends it and counts a GPU effect render in GPURenderUtils::stats. False,
    // with the command buffer aborted, when no encoder can be had; the effect
    // then renders on the CPU.
    bool encodeEffect(id<MTLCommandBuffer> commandBuffer, id<MTLComputePipelineState> fn, NSString *label,
                      const std::function<void(id<MTLComputeCommandEncoder>)> &encode);
    // One thread per element, in threadgroups as large as `fn` allows.
    static void dispatch1D(id<MTLComputeCommandEncoder> encoder, id<MTLComputePipelineState> fn, NSInteger count);
    // width x height threads, threadExecutionWidth wide threadgroups.
    static void dispatch2D(id<MTLComputeCommandEncoder> encoder, id<MTLComputePipelineState> fn, NSInteger width, NSInteger height);
    
    id<MTLBuffer> getPixelBuffer(bool sendToGPU = true);
    id<MTLTexture> getPixelTexture();
    id<MTLBuffer> getPixelBufferCopy();
    id<MTLBuffer> getIndexBuffer();
    id<MTLBuffer> getBlendBuffer();
    id<MTLBuffer> getOwnerBuffer();
    id<MTLBuffer> getCPUMaskBuffer(int sz);


    void commit();
    bool isCommitted() { return committed; }
    // True when this frame's effect left GPU work queued (an open, uncommitted
    // command buffer).  The render cache uses this to avoid draining that queue
    // (a pipeline-breaking download) just to store a cheap-to-recompute effect.
    bool hasOpenCommandBuffer() { return commandBuffer != nil && !committed; }
    // True when this layer has un-waited GPU work queued this frame (open OR
    // committed-but-not-yet-fenced) -- i.e. a CPU read of its pixels would have
    // to waitForCompletion.  Used to decide whether a small-node blend is still
    // worth doing on the GPU (the sync is unavoidable, so append instead).
    bool hasQueuedGpuWork() { return commandBuffer != nil; }
    // Commits any encoded work and waits for it.  False when that work ended
    // in an error (a GPU fault or timeout): nothing it was meant to write can
    // be trusted.  True when it completed, or when there was nothing to run.
    bool waitForCompletion();

    void setDataLocation(CurrentDataLocation dl) { currentDataLocation = dl; }
    bool blur(int radius);
    // Integer box blur (small-blur case). Only worthwhile when the buffer is
    // already GPU-resident (no upload) -- the caller gates on that.
    bool boxBlur(int d, int innerWeight);
    bool rotoZoom(GPURenderUtils::RotoZoomSettings &settings);

    // True once any Metal allocation for this buffer has come back nil. The
    // accessor above stops handing this object out when it is set, so every
    // effect takes its existing CPU path instead of encoding work against
    // buffers that do not exist.
    bool allocationFailed() const { return allocFailed; }

    id<MTLBuffer> maskBuffer;
private:
    bool callRotoZoomFunction(id<MTLComputePipelineState> f, id<MTLComputePipelineState> claimF, RotoZoomData &data);

    // newBufferWithLength returns nil when the device cannot satisfy the
    // request; every allocation here goes through this so a nil is recorded and
    // returned rather than published into a size field or a raw pointer.
    id<MTLBuffer> allocBuffer(NSUInteger length, MTLResourceOptions options, const std::string &label);

    RenderBuffer *renderBuffer;
    int layer;
    id<MTLCommandBuffer> commandBuffer;
    GpuCommandBufferTag cbTag;  // XL_RENDER_PROFILE; inert (null profile) when off
    id<MTLBuffer> blendBuffer;
    id<MTLBuffer> pixelBuffer;
    id<MTLBuffer> pixelBufferCopy;
    id<MTLTexture> pixelTexture;
    int pixelBufferSize;
    id<MTLBuffer> indexBuffer;
    int32_t *indexes;
    int indexesSize;
    // pixel index -> node index that deterministically owns the pixel (the
    // last node in Nodes order covering it).  PutColorsForNodes gates its
    // scatter on this so concurrent GPU threads never race for a shared
    // pixel; rebuilt lazily after any geometry change (see bufferResized).
    id<MTLBuffer> ownerBuffer;
    int ownerSize = 0;
    bool ownerStale = true;
    // per-dispatch scratch for the rotozoom claim pass (pixel -> winning
    // source index); refilled to -1 before every rotation, so no staleness
    // tracking is needed.
    id<MTLBuffer> rotoOwnerBuffer;
    int rotoOwnerSize = 0;
    // cached grow-only staging buffer for CPU-built transition masks (the GPU
    // transition path uses maskBuffer instead); avoids a per-blend allocation.
    id<MTLBuffer> cpuMaskBuffer = nil;
    int cpuMaskBufferSize = 0;
    std::pair<uint32_t, uint32_t> pixelTextureSize;
    bool allocFailed = false;
    bool committed = false;
    CurrentDataLocation currentDataLocation = BUFFER;

    static std::atomic<uint32_t> commandBufferCount;
};


class MetalComputeUtilities {
public:
    MetalComputeUtilities();
    ~MetalComputeUtilities();
    bool computeEnabled() {
        return enabled;
    }
    bool prioritizeGraphics() {
        return pg;
    }
    void prioritizeGraphics(bool p) {
        pg = p;
    }

    // ~Number of GPU cores, for sizing the render pool (0 if Metal unusable).
    int gpuCoreCount();

    id<MTLComputePipelineState> FindComputeFunction(const char *name);

    bool enabled = true;
    // Which device, and why compute is off when it is (GPURenderUtils::Status).
    std::string status;
    std::atomic<bool> pg = false;

    id<MTLDevice> device;
    id<MTLLibrary> library;
    // One queue for all effect compute.  A pool of queues sharded per
    // PixelBuffer was tried and measured no faster on Metal, and no GPU we can
    // test exposes more than one compute queue on Vulkan, so it was dropped
    // rather than carry untestable command-ordering risk.
    id<MTLCommandQueue> commandQueue;
    NSUInteger maxTextureSize = 16384;
    NSUInteger metalBufferSizeThreshold = 2048;
    // Keep the layer blend scratch and accumulator in GPU-private memory.  On
    // a GPU without unified memory (an Intel Mac's Radeon, an eGPU) a shared
    // buffer lives in system memory, and every blend pass over it crosses PCIe.
    bool privateBlendScratch = false;

    id<MTLComputePipelineState> xrotateFunction;
    id<MTLComputePipelineState> yrotateFunction;
    id<MTLComputePipelineState> zrotateFunction;
    id<MTLComputePipelineState> xrotateClaimFunction;
    id<MTLComputePipelineState> yrotateClaimFunction;
    id<MTLComputePipelineState> zrotateClaimFunction;
    id<MTLComputePipelineState> rotateBlankFunction;
    id<MTLComputePipelineState> tentBlurHFunction;
    id<MTLComputePipelineState> tentBlurVFunction;
    id<MTLComputePipelineState> boxBlurFunction;
    
    id<MTLComputePipelineState> getColorsFunction;
    id<MTLComputePipelineState> putColorsFunction;
    id<MTLComputePipelineState> adjustHSVFunction;
    id<MTLComputePipelineState> applySparklesFunction;
    id<MTLComputePipelineState> brightnessContrastFunction;
    id<MTLComputePipelineState> brightnessLevelFunction;
    id<MTLComputePipelineState> firstLayerFadeFunction;
    id<MTLComputePipelineState> nonAlphaFadeFunction;

    class BlendFunctionInfo {
    public:
        BlendFunctionInfo(const char *fn, int mtd = 0, bool needIndexes = false);
        ~BlendFunctionInfo() = default;
        
        id<MTLComputePipelineState> function;
        std::string name;
        int mixTypeData;
        bool needIndexes;
    };
    std::map<MixTypes, BlendFunctionInfo*> blendFunctions;

    
    
    class TransitionInfo {
    public:
        TransitionInfo(int t);
        TransitionInfo(const char *fn, int t, bool r = false);
        ~TransitionInfo() = default;
        id<MTLComputePipelineState> function;
        int type;
        bool reversed;
    };
    std::map<std::string, TransitionInfo*> transitions;
    id<MTLBuffer> dissolveBuffer;
    
    static MetalComputeUtilities INSTANCE;
};
