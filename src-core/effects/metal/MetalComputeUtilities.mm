
#include "MetalComputeUtilities.hpp"
#include "../../render/PixelBuffer.h"
#include "../../render/RenderBuffer.h"
#include "../../utils/Parallel.h"
#include "../../utils/UtilFunctions.h"

#include <algorithm>
#include <cstdint>
#include <thread>

#if !TARGET_OS_IPHONE
#include <IOKit/IOKitLib.h>
#endif

#include <log.h>

#include "MetalEffectDataTypes.h"
#include "DissolveTransitionPattern.h"

MetalComputeUtilities MetalComputeUtilities::INSTANCE;


inline void setLabel(id<MTLComputeCommandEncoder> enc, const std::string &s, int layer = -1) {
#ifdef DEBUG
    std::string s2 = s;
    if (layer != -1) {
        s2 += "-";
        s2 += std::to_string(layer);
    }
    NSString* mn = [NSString stringWithUTF8String:s2.c_str()];
    [enc setLabel:mn];
#endif
}
inline void setLabel(id<MTLBuffer> buf, const std::string &s) {
#ifdef DEBUG
    NSString* mn = [NSString stringWithUTF8String:s.c_str()];
    [buf setLabel:mn];
#endif
}

// Metal returns nil when the device cannot satisfy an allocation - a
// small-VRAM GPU asked for a big buffer, or a process near its memory limit.
// The failure itself is survivable; publishing anything derived from it is not.
// `contents` on a nil buffer is 0, so an unchecked allocation leaves a size
// field describing a null pointer (and, worse, a RenderBuffer's `pixels` or a
// layer's `mask` pointing at null), and the write that follows goes through
// address 0 plus an offset - faulting in whatever code was handed the pointer,
// arbitrarily far from the allocation that failed.  So: allocate into a local,
// publish nothing unless it came back non-nil.
static id<MTLBuffer> newMetalBuffer(NSUInteger length, MTLResourceOptions options, const std::string &label) {
    if (length == 0) {
        return nil;
    }
    // XL_METAL_FAIL_ALLOC=<n>: fail every nth allocation (1 = all of them).
    // The fallback this guards is otherwise only reachable on a machine that
    // has actually run out of GPU memory, which is not a state worth waiting
    // for a crash report to reproduce.
    static const int failEvery = []() {
        const char* e = getenv("XL_METAL_FAIL_ALLOC");
        return e != nullptr ? (int)strtol(e, nullptr, 10) : 0;
    }();
    bool forceFail = false;
    if (failEvery > 0) {
        static std::atomic<long> allocs{0};
        forceFail = (++allocs % failEvery) == 0;
    }
    id<MTLBuffer> buf = forceFail ? nil : [MetalComputeUtilities::INSTANCE.device newBufferWithLength:length options:options];
    if (buf == nil) {
        static std::atomic<long> failures{0};
        long n = ++failures;
        if ((n & (n - 1)) == 0) { // powers of two, avoid log spam
            spdlog::error("Metal buffer allocation failed ({} bytes for {}) - falling back to CPU rendering. Failure {}.",
                          (uint64_t)length, label, n);
        }
        return nil;
    }
    setLabel(buf, label);
    return buf;
}

MetalPixelBufferComputeData::MetalPixelBufferComputeData() {
    sparkleBuffer = nil;
    tmpBufferBlend = nil;
    blendReadback = nil;
}

bool MetalPixelBufferComputeData::doBlendLayers(PixelBufferClass *pixelBuffer, int effectPeriod, const std::vector<bool>& validLayers, int saveLayer, bool saveToPixels) {
    if (pixelBuffer->layers[saveLayer]->buffer.GetNodeCount() < MetalComputeUtilities::INSTANCE.metalBufferSizeThreshold) {
        // Few nodes: a tiny GPU dispatch normally isn't worth it, so CPU-blend.
        // BUT if the layers we're about to blend already have un-waited GPU work
        // queued (their effects rendered on the GPU), a CPU blend must
        // waitForCompletion on each of them anyway -- so append the blend to the
        // GPU instead: no upload, and we skip the CPU-side sync.  Gate on a
        // MAJORITY being GPU-resident: on a discrete GPU that is the break-even
        // (GPU blend saves N readbacks while paying at most N-1 uploads), and it
        // keeps CPU-rendered layers from being dragged onto the GPU.  On
        // unified/mapped memory this is ~neutral; the win is on discrete GPUs.
        int gpuLayers = 0, totLayers = 0;
        for (int l = (int)validLayers.size() - 1; l >= 0; --l) {
            if (validLayers[l]) {
                ++totLayers;
                MetalRenderBufferComputeData *cd = MetalRenderBufferComputeData::getMetalRenderBufferComputeData(&pixelBuffer->layers[l]->buffer);
                if (cd && cd->hasQueuedGpuWork()) {
                    ++gpuLayers;
                }
            }
        }
        if (totLayers == 0 || gpuLayers * 2 < totLayers) {
            return false;
        }
    }
    for (int l = validLayers.size() - 1; l >= 0; --l) {
        if (validLayers[l]) {
            if (MetalComputeUtilities::INSTANCE.blendFunctions.find(pixelBuffer->layers[l]->mixType) == MetalComputeUtilities::INSTANCE.blendFunctions.end()) {
                return false;
            }
        }
    }
        
    if (!pixelBuffer->sparklesVector.empty()) {
        // sparklesVector only ever grows (PixelBuffer::CalcOutput) and holds the
        // stable per-node sparkle phase (the kernel no longer mutates it - it
        // adds the frame in-kernel), so keep the buffer and only reallocate when
        // the node count outgrows it.  Keying on element count (rather than the
        // vector's data pointer) avoids a per-frame realloc.
        if (sparkleBuffer == nil || sparkleBufferCount < pixelBuffer->sparklesVector.size()) {
            id<MTLBuffer> newBuffer = [MetalComputeUtilities::INSTANCE.device newBufferWithBytes:&pixelBuffer->sparklesVector[0]
                                             length:pixelBuffer->sparklesVector.size() * sizeof(uint16_t)
                                            options:MTLResourceStorageModeShared];
            if (newBuffer == nil) {
                // pixelBuffer->sparkles would otherwise be repointed at null
                // and every later sparkle write on any path would go through
                // it.  The CPU blend keeps using sparklesVector.
                return false;
            }
            sparkleBuffer = newBuffer;
            std::string name = pixelBuffer->GetModelName() + "SparkleBuffer";
            setLabel(sparkleBuffer, name);
            sparkleBufferCount = pixelBuffer->sparklesVector.size();
            pixelBuffer->sparkles = static_cast<uint16_t*>(sparkleBuffer.contents);
        }
    }
    const bool privateScratch = MetalComputeUtilities::INSTANCE.privateBlendScratch;
    if (tmpBufferBlend == nil) {
        int len = pixelBuffer->layers[saveLayer]->buffer.GetNodeCount() * sizeof(uint32_t);
        if (privateScratch) {
            // No blend has completed on this pixel buffer yet, so nothing (no
            // deferred node colours) points into an older readback buffer.
            blendReadback = newMetalBuffer(len, MTLResourceStorageModeShared,
                                           pixelBuffer->GetModelName() + "-BlendReadback");
            if (blendReadback == nil) {
                return false;
            }
            memset(blendReadback.contents, 0, len);
        }
        tmpBufferBlend = newMetalBuffer(len, privateScratch ? MTLResourceStorageModePrivate : MTLResourceStorageModeShared,
                                        pixelBuffer->GetModelName() + "-BlendBuffer");
        if (tmpBufferBlend == nil) {
            blendReadback = nil;
            return false;
        }
        // Must start zeroed, matching the CPU path's std::vector scratch: a
        // blend with NO valid input layers (a canvas layer whose below-layers
        // are all empty) writes nothing into this buffer yet still publishes
        // it via the saveToPixels scatter and the node copy-back.
        // newBufferWithLength: does not guarantee zeroed contents.
        if (privateScratch) {
            blendAccumNeedsZero = true;
        } else {
            memset(tmpBufferBlend.contents, 0, len);
        }
    }
    MetalRenderBufferComputeData *slRMRB = MetalRenderBufferComputeData::getMetalRenderBufferComputeData(&pixelBuffer->layers[saveLayer]->buffer);
    if (!slRMRB) {
        return false;
    }
    if (slRMRB->isCommitted()) {
        slRMRB->waitForCompletion();
    }
    id<MTLCommandBuffer> commandBuffer = slRMRB->getCommandBuffer("-Blend");
    if (commandBuffer == nil) {
        return false;
    }
    // A canvas pre-load of a layer other than 0 reads only the pixels
    // PutColors writes, so a private accumulator is not copied back for it.
    const bool readback = privateScratch && !(saveToPixels && saveLayer != 0);
    const bool zeroAccum = blendAccumNeedsZero;
    if (!privateScratch) {
        // Deferred node colours may point into the accumulator this blend
        // writes; a private one never holds them, only blendReadback does.
        pixelBuffer->FlushDeferredNodeColors();
    }

    @autoreleasepool {
        if (zeroAccum) {
            id<MTLBlitCommandEncoder> blit = [commandBuffer blitCommandEncoder];
            [blit setLabel:@"BlendAccumZero"];
            [blit fillBuffer:tmpBufferBlend range:NSMakeRange(0, tmpBufferBlend.length) value:0];
            [blit endEncoding];
        }
        // first load the pixel data into the buffers for blending on each layer
        for (int l = validLayers.size() - 1; l >= 0; --l) {
            if (validLayers[l]) {
                auto layer = pixelBuffer->layers[l];
                MetalRenderBufferComputeData *layerCD = MetalRenderBufferComputeData::getMetalRenderBufferComputeData(&layer->buffer);
                if (layerCD == nullptr) {
                    return false;
                }
                id<MTLBuffer> tmpBufferLayer = layerCD->getBlendBuffer();
                if (tmpBufferLayer == nil) {
                    return false;
                }
                
                LayerBlendingData data;
                data.nodeCount = layer->buffer.GetNodeCount();
                data.bufferHi = layer->buffer.BufferHt;
                data.bufferWi = layer->buffer.BufferWi;
                data.useMask = layer->maskSize > 0;
                data.hueAdjust = layer->outputHueAdjust;
                data.valueAdjust = layer->outputValueAdjust;
                data.saturationAdjust = layer->outputSaturationAdjust;
                data.outputSparkleCount = layer->outputSparkleCount;
                data.contrast = layer->contrast;
                data.brightness = layer->outputBrightnessAdjust;
                data.isChromaKey = layer->isChromaKey;
                data.chromaSensitivity = layer->chromaSensitivity;
                data.chromaColor = layer->chromaKeyColour.asChar4();
                data.effectMixThreshold = layer->outputEffectMixThreshold;
                data.effectMixVaries = layer->effectMixVaries;
                data.brightnessLevel = layer->brightnessLevel;
                data.fadeFactor = layer->fadeFactor;
                
                // first, we grab the color for the node from the buffer for the layer
                id<MTLBuffer> lcdPixelBuffer = layerCD->getPixelBuffer();
                id<MTLBuffer> lcdIndexBuffer = layerCD->getIndexBuffer();
                if (lcdPixelBuffer == nil || lcdIndexBuffer == nil) {
                    return false;
                }
                id<MTLComputeCommandEncoder> computeEncoder = [commandBuffer computeCommandEncoder];
                [computeEncoder setComputePipelineState:MetalComputeUtilities::INSTANCE.getColorsFunction];
                setLabel(computeEncoder, "GetColors", l);
                int dataSize = sizeof(data);
                [computeEncoder setBytes:&data length:dataSize atIndex:0];
                [computeEncoder setBuffer:tmpBufferLayer offset:0 atIndex:1];
                [computeEncoder setBuffer:lcdPixelBuffer offset:0 atIndex:2];
                if (data.useMask) {
                    // the transition mask may have been built by the CPU
                    // fallback (small/sub-buffer transitions) rather than
                    // the Metal transition path — maskBuffer is nil or
                    // stale then, and binding the 4-byte dummy while
                    // useMask is set makes the kernel read out of bounds
                    // (garbage, and non-deterministic).  Upload it.
                    id<MTLBuffer> mb = layerCD->maskBuffer;
                    if (mb == nil || layer->mask != static_cast<uint8_t*>(mb.contents)) {
                        // CPU-built transition mask: copy it into a cached
                        // grow-only staging buffer rather than allocating a
                        // fresh MTLBuffer every blend.
                        mb = layerCD->getCPUMaskBuffer(layer->maskSize);
                        if (mb == nil) {
                            [computeEncoder endEncoding];
                            return false;
                        }
                        memcpy(mb.contents, layer->mask, layer->maskSize);
                    }
                    [computeEncoder setBuffer:mb offset:0 atIndex:3];
                } else {
                    uint8_t tmp[4] = {0, 0, 0, 0};
                    [computeEncoder setBytes:tmp length:sizeof(tmp) atIndex:3];
                }
                [computeEncoder setBuffer:lcdIndexBuffer offset:0 atIndex:4];
                NSInteger maxThreads = MetalComputeUtilities::INSTANCE.getColorsFunction.maxTotalThreadsPerThreadgroup;
                NSInteger threads = std::min((NSInteger)data.nodeCount, maxThreads);
                MTLSize gridSize = MTLSizeMake(data.nodeCount, 1, 1);
                MTLSize threadsPerThreadgroup = MTLSizeMake(threads, 1, 1);
                [computeEncoder dispatchThreads:gridSize
                          threadsPerThreadgroup:threadsPerThreadgroup];
                [computeEncoder endEncoding];
                
                if (layer->needsHSVAdjust) {
                    id<MTLComputeCommandEncoder> computeEncoder = [commandBuffer computeCommandEncoder];
                    [computeEncoder setComputePipelineState:MetalComputeUtilities::INSTANCE.adjustHSVFunction];
                    setLabel(computeEncoder, "AdjustHSV", l);
                    int dataSize = sizeof(data);
                    [computeEncoder setBytes:&data length:dataSize atIndex:0];
                    [computeEncoder setBuffer:tmpBufferLayer offset:0 atIndex:1];
                    NSInteger maxThreads = MetalComputeUtilities::INSTANCE.adjustHSVFunction.maxTotalThreadsPerThreadgroup;
                    NSInteger threads = std::min((NSInteger)data.nodeCount, maxThreads);
                    MTLSize gridSize = MTLSizeMake(data.nodeCount, 1, 1);
                    MTLSize threadsPerThreadgroup = MTLSizeMake(threads, 1, 1);
                    [computeEncoder dispatchThreads:gridSize
                              threadsPerThreadgroup:threadsPerThreadgroup];
                    [computeEncoder endEncoding];
                }
                static const bool noGpuSparkles = (getenv("XL_NO_GPU_SPARKLES") != nullptr);
                if (!noGpuSparkles &&
                    (layer->use_music_sparkle_count ||
                     layer->sparkle_count > 0 ||
                     layer->outputSparkleCount > 0)) {

                    data.sparkleColor = layer->sparklesColour.asChar4();
                    data.sparkleFrame = effectPeriod - layer->buffer.curEffStartPer;

                    id<MTLComputeCommandEncoder> computeEncoder = [commandBuffer computeCommandEncoder];
                    [computeEncoder setComputePipelineState:MetalComputeUtilities::INSTANCE.applySparklesFunction];
                    setLabel(computeEncoder, "ApplySparkles", l);
                    int dataSize = sizeof(data);
                    [computeEncoder setBytes:&data length:dataSize atIndex:0];
                    [computeEncoder setBuffer:tmpBufferLayer offset:0 atIndex:1];
                    [computeEncoder setBuffer:sparkleBuffer offset:0 atIndex:2];
                    NSInteger maxThreads = MetalComputeUtilities::INSTANCE.applySparklesFunction.maxTotalThreadsPerThreadgroup;
                    NSInteger threads = std::min((NSInteger)data.nodeCount, maxThreads);
                    MTLSize gridSize = MTLSizeMake(data.nodeCount, 1, 1);
                    MTLSize threadsPerThreadgroup = MTLSizeMake(threads, 1, 1);
                    [computeEncoder dispatchThreads:gridSize
                              threadsPerThreadgroup:threadsPerThreadgroup];
                    [computeEncoder endEncoding];
                }
                if (layer->contrast != 0 || layer->outputBrightnessAdjust != 100) {
                    id<MTLComputeCommandEncoder> computeEncoder = [commandBuffer computeCommandEncoder];
                    [computeEncoder setComputePipelineState:MetalComputeUtilities::INSTANCE.brightnessContrastFunction];
                    setLabel(computeEncoder, "ApplyBrightnessContrast", l);
                    int dataSize = sizeof(data);
                    [computeEncoder setBytes:&data length:dataSize atIndex:0];
                    [computeEncoder setBuffer:tmpBufferLayer offset:0 atIndex:1];
                    NSInteger maxThreads = MetalComputeUtilities::INSTANCE.brightnessContrastFunction.maxTotalThreadsPerThreadgroup;
                    NSInteger threads = std::min((NSInteger)data.nodeCount, maxThreads);
                    MTLSize gridSize = MTLSizeMake(data.nodeCount, 1, 1);
                    MTLSize threadsPerThreadgroup = MTLSizeMake(threads, 1, 1);
                    [computeEncoder dispatchThreads:gridSize
                              threadsPerThreadgroup:threadsPerThreadgroup];
                    [computeEncoder endEncoding];
                }
                if (layer->brightnessLevel) {
                    id<MTLComputeCommandEncoder> computeEncoder = [commandBuffer computeCommandEncoder];
                    [computeEncoder setComputePipelineState:MetalComputeUtilities::INSTANCE.brightnessLevelFunction];
                    setLabel(computeEncoder, "ApplyBrightnessLevel", l);
                    int dataSize = sizeof(data);
                    [computeEncoder setBytes:&data length:dataSize atIndex:0];
                    [computeEncoder setBuffer:tmpBufferLayer offset:0 atIndex:1];
                    NSInteger maxThreads = MetalComputeUtilities::INSTANCE.brightnessLevelFunction.maxTotalThreadsPerThreadgroup;
                    NSInteger threads = std::min((NSInteger)data.nodeCount, maxThreads);
                    MTLSize gridSize = MTLSizeMake(data.nodeCount, 1, 1);
                    MTLSize threadsPerThreadgroup = MTLSizeMake(threads, 1, 1);
                    [computeEncoder dispatchThreads:gridSize
                              threadsPerThreadgroup:threadsPerThreadgroup];
                    [computeEncoder endEncoding];
                }
            }
        }
        
        // now all the pixels are loaded and adjusted, now start the blending
        bool first = true;
        for (int l = validLayers.size() - 1; l >= 0; --l) {
            if (validLayers[l]) {
                auto layer = pixelBuffer->layers[l];
                MetalRenderBufferComputeData *layerCD = MetalRenderBufferComputeData::getMetalRenderBufferComputeData(&layer->buffer);
                if (layerCD == nullptr) {
                    return false;
                }
                id<MTLBuffer> tmpBufferLayer = layerCD->getBlendBuffer();
                if (tmpBufferLayer == nil) {
                    return false;
                }
    
                LayerBlendingData data;
                data.nodeCount = layer->buffer.GetNodeCount();
                data.bufferHi = layer->buffer.BufferHt;
                data.bufferWi = layer->buffer.BufferWi;
                data.useMask = layer->maskSize > 0;
                data.hueAdjust = layer->outputHueAdjust;
                data.valueAdjust = layer->outputValueAdjust;
                data.saturationAdjust = layer->outputSaturationAdjust;
                data.outputSparkleCount = layer->outputSparkleCount;
                data.contrast = layer->contrast;
                data.brightness = layer->outputBrightnessAdjust;
                data.isChromaKey = layer->isChromaKey;
                data.chromaSensitivity = layer->chromaSensitivity;
                data.chromaColor = layer->chromaKeyColour.asChar4();
                data.effectMixThreshold = layer->outputEffectMixThreshold;
                data.effectMixVaries = layer->effectMixVaries;
                data.fadeFactor = layer->fadeFactor;
    
                if (first) {
                    first = false;
                    id<MTLComputeCommandEncoder> computeEncoder = [commandBuffer computeCommandEncoder];
                    [computeEncoder setComputePipelineState:MetalComputeUtilities::INSTANCE.firstLayerFadeFunction];
                    setLabel(computeEncoder, "ApplyFadeBottomLayer", l);
                    int dataSize = sizeof(data);
                    [computeEncoder setBytes:&data length:dataSize atIndex:0];
                    [computeEncoder setBuffer:tmpBufferBlend offset:0 atIndex:1];
                    [computeEncoder setBuffer:tmpBufferLayer offset:0 atIndex:2];
                    NSInteger maxThreads = MetalComputeUtilities::INSTANCE.firstLayerFadeFunction.maxTotalThreadsPerThreadgroup;
                    NSInteger threads = std::min((NSInteger)data.nodeCount, maxThreads);
                    MTLSize gridSize = MTLSizeMake(data.nodeCount, 1, 1);
                    MTLSize threadsPerThreadgroup = MTLSizeMake(threads, 1, 1);
                    [computeEncoder dispatchThreads:gridSize
                              threadsPerThreadgroup:threadsPerThreadgroup];
                    [computeEncoder endEncoding];
                } else {
                    // Average applies the fade itself, as the layer's weight in the mix
                    if (!layer->buffer.allowAlpha && layer->fadeFactor != 1.0 && layer->mixType != MixTypes::Mix_Average) {
                        // need to fade the first here as we're not mixing anything
                        id<MTLComputeCommandEncoder> computeEncoder = [commandBuffer computeCommandEncoder];
                        [computeEncoder setComputePipelineState:MetalComputeUtilities::INSTANCE.nonAlphaFadeFunction];
                        setLabel(computeEncoder, "ApplyNonAlphaFade", l);
                        int dataSize = sizeof(data);
                        [computeEncoder setBytes:&data length:dataSize atIndex:0];
                        [computeEncoder setBuffer:tmpBufferLayer offset:0 atIndex:1];
                        NSInteger maxThreads = MetalComputeUtilities::INSTANCE.nonAlphaFadeFunction.maxTotalThreadsPerThreadgroup;
                        NSInteger threads = std::min((NSInteger)data.nodeCount, maxThreads);
                        MTLSize gridSize = MTLSizeMake(data.nodeCount, 1, 1);
                        MTLSize threadsPerThreadgroup = MTLSizeMake(threads, 1, 1);
                        [computeEncoder dispatchThreads:gridSize
                                  threadsPerThreadgroup:threadsPerThreadgroup];
                        [computeEncoder endEncoding];
                    }
                    
                    id<MTLComputeCommandEncoder> computeEncoder = [commandBuffer computeCommandEncoder];
                    if (layer->mixType == MixTypes::Mix_Average && layer->buffer.allowAlpha) {
                        // Average does not fade a layer drawn with its own alpha channel
                        data.fadeFactor = 1.0;
                    }
                    auto &f = MetalComputeUtilities::INSTANCE.blendFunctions[layer->mixType];
                    data.mixTypeData = f->mixTypeData;
    
                    [computeEncoder setComputePipelineState:f->function];
                    setLabel(computeEncoder, f->name, l);
                    int dataSize = sizeof(data);
                    [computeEncoder setBytes:&data length:dataSize atIndex:0];
                    [computeEncoder setBuffer:tmpBufferBlend offset:0 atIndex:1];
                    [computeEncoder setBuffer:tmpBufferLayer offset:0 atIndex:2];
                    if (f->needIndexes) {
                        id<MTLBuffer> ib = layerCD->getIndexBuffer();
                        if (ib == nil) {
                            [computeEncoder endEncoding];
                            return false;
                        }
                        [computeEncoder setBuffer:ib offset:0 atIndex:3];
                    }
                    NSInteger maxThreads = f->function.maxTotalThreadsPerThreadgroup;
                    NSInteger threads = std::min((NSInteger)data.nodeCount, maxThreads);
                    MTLSize gridSize = MTLSizeMake(data.nodeCount, 1, 1);
                    MTLSize threadsPerThreadgroup = MTLSizeMake(threads, 1, 1);
                    [computeEncoder dispatchThreads:gridSize
                              threadsPerThreadgroup:threadsPerThreadgroup];
                    [computeEncoder endEncoding];
                }
            }
        }
        if (saveToPixels) {
            auto layer = pixelBuffer->layers[saveLayer];
            MetalRenderBufferComputeData *layerCD = MetalRenderBufferComputeData::getMetalRenderBufferComputeData(&layer->buffer);
            if (layerCD == nullptr) {
                return false;
            }
            LayerBlendingData data;
            data.nodeCount = layer->buffer.GetNodeCount();
            data.bufferHi = layer->buffer.BufferHt;
            data.bufferWi = layer->buffer.BufferWi;
            data.useMask = false;
            data.hueAdjust = layer->outputHueAdjust;
            data.valueAdjust = layer->outputValueAdjust;
            data.saturationAdjust = layer->outputSaturationAdjust;
            data.outputSparkleCount = layer->outputSparkleCount;
            data.contrast = layer->contrast;
            data.brightness = layer->outputBrightnessAdjust;
            data.isChromaKey = layer->isChromaKey;
            data.chromaSensitivity = layer->chromaSensitivity;
            data.chromaColor = layer->chromaKeyColour.asChar4();
            data.effectMixThreshold = layer->outputEffectMixThreshold;
            data.effectMixVaries = layer->effectMixVaries;
            data.fadeFactor = layer->fadeFactor;
            
            id<MTLBuffer> savePixelBuffer = layerCD->getPixelBuffer();
            id<MTLBuffer> saveIndexBuffer = layerCD->getIndexBuffer();
            id<MTLBuffer> saveOwnerBuffer = layerCD->getOwnerBuffer();
            if (savePixelBuffer == nil || saveIndexBuffer == nil || saveOwnerBuffer == nil) {
                return false;
            }
            id<MTLComputeCommandEncoder> computeEncoder = [commandBuffer computeCommandEncoder];
            [computeEncoder setComputePipelineState:MetalComputeUtilities::INSTANCE.putColorsFunction];
            setLabel(computeEncoder, "PutColors", saveLayer);
            int dataSize = sizeof(data);
            [computeEncoder setBytes:&data length:dataSize atIndex:0];
            [computeEncoder setBuffer:savePixelBuffer offset:0 atIndex:1];
            [computeEncoder setBuffer:tmpBufferBlend offset:0 atIndex:2];
            uint8_t tmp[4] = {0, 0, 0, 0};
            [computeEncoder setBytes:tmp length:sizeof(tmp) atIndex:3];
            [computeEncoder setBuffer:saveIndexBuffer offset:0 atIndex:4];
            [computeEncoder setBuffer:saveOwnerBuffer offset:0 atIndex:5];

            NSInteger maxThreads = MetalComputeUtilities::INSTANCE.putColorsFunction.maxTotalThreadsPerThreadgroup;
            NSInteger threads = std::min((NSInteger)data.nodeCount, maxThreads);
            MTLSize gridSize = MTLSizeMake(data.nodeCount, 1, 1);
            MTLSize threadsPerThreadgroup = MTLSizeMake(threads, 1, 1);
            [computeEncoder dispatchThreads:gridSize
                      threadsPerThreadgroup:threadsPerThreadgroup];
            [computeEncoder endEncoding];
        }
        if (readback) {
            id<MTLBlitCommandEncoder> blit = [commandBuffer blitCommandEncoder];
            [blit setLabel:@"BlendReadback"];
            [blit copyFromBuffer:tmpBufferBlend sourceOffset:0 toBuffer:blendReadback destinationOffset:0
                            size:std::min(tmpBufferBlend.length, blendReadback.length)];
            [blit endEncoding];
        }
    }
    slRMRB->commit();
    
    for (int ii = (pixelBuffer->numLayers - 1); ii >= 0; --ii) {
        if (!validLayers[ii]) {
            continue;
        }
        if (ii != saveLayer) {
            GPURenderUtils::waitForRenderCompletion(&pixelBuffer->layers[ii]->buffer);
        }
    }
    // A command buffer that ended in an error (GPU fault, timeout) left the
    // accumulator partly written or holding the previous blend.  Let the CPU
    // blend this frame; a zero fill it carried is still owed.
    if (!slRMRB->waitForCompletion()) {
        return false;
    }
    if (zeroAccum) {
        blendAccumNeedsZero = false;
    }

    // XL_BLENDSUM=1: dump per-layer node-color and final blend checksums to
    // stderr so two runs can be diffed to the first divergent blend stage.
    static const bool blendSum = (getenv("XL_BLENDSUM") != nullptr);
    if (blendSum) {
        auto fnv = [](const uint8_t* d, size_t n) {
            uint64_t h = 1469598103934665603ULL;
            for (size_t i = 0; i < n; i++) { h ^= d[i]; h *= 1099511628211ULL; }
            return h;
        };
        // Private buffers have no CPU mapping: copy them to a shared one first.
        auto hostBytes = [privateScratch](id<MTLBuffer> b) -> id<MTLBuffer> {
            if (!privateScratch) {
                return b;
            }
            id<MTLBuffer> staging = newMetalBuffer(b.length, MTLResourceStorageModeShared, "BlendSumStaging");
            id<MTLCommandBuffer> scb = [MetalComputeUtilities::INSTANCE.commandQueue commandBuffer];
            if (staging == nil || scb == nil) {
                return nil;
            }
            id<MTLBlitCommandEncoder> blit = [scb blitCommandEncoder];
            [blit copyFromBuffer:b sourceOffset:0 toBuffer:staging destinationOffset:0 size:b.length];
            [blit endEncoding];
            [scb commit];
            [scb waitUntilCompleted];
            return scb.status == MTLCommandBufferStatusCompleted ? staging : nil;
        };
        @autoreleasepool {
            for (int l = validLayers.size() - 1; l >= 0; --l) {
                if (!validLayers[l]) continue;
                MetalRenderBufferComputeData *layerCD = MetalRenderBufferComputeData::getMetalRenderBufferComputeData(&pixelBuffer->layers[l]->buffer);
                id<MTLBuffer> bb = (layerCD != nullptr) ? layerCD->getBlendBuffer() : nil;
                if (bb == nil) continue;
                id<MTLBuffer> hb = hostBytes(bb);
                if (hb == nil) {
                    fprintf(stderr, "BSUM f=%d m=%s l=%d h=unavailable\n", effectPeriod, pixelBuffer->GetModelName().c_str(), l);
                    continue;
                }
                fprintf(stderr, "BSUM f=%d m=%s l=%d h=%016llx\n", effectPeriod, pixelBuffer->GetModelName().c_str(), l,
                        (unsigned long long)fnv((const uint8_t*)hb.contents, pixelBuffer->layers[l]->buffer.GetNodeCount() * 4));
            }
            id<MTLBuffer> fb = readback ? blendReadback : hostBytes(tmpBufferBlend);
            if (fb == nil) {
                fprintf(stderr, "BSUM f=%d m=%s l=FINAL h=unavailable\n", effectPeriod, pixelBuffer->GetModelName().c_str());
            } else {
                fprintf(stderr, "BSUM f=%d m=%s l=FINAL h=%016llx\n", effectPeriod, pixelBuffer->GetModelName().c_str(),
                        (unsigned long long)fnv((const uint8_t*)fb.contents, pixelBuffer->layers[saveLayer]->buffer.GetNodeCount() * 4));
            }
        }
    }

    // A canvas pre-load of a layer other than 0 only needs the pixels written
    // above; nothing reads that layer's node colours (see RenderBuffer::Nodes).
    if (saveToPixels && saveLayer != 0) {
        return true;
    }
    xlColor *colors = (xlColor*)(privateScratch ? blendReadback.contents : tmpBufferBlend.contents);
    int nc = pixelBuffer->layers[saveLayer]->buffer.GetNodeCount();
    auto &nodes = pixelBuffer->layers[saveLayer]->buffer.Nodes;
    // Output map: hand the final colours to GetColors instead of copying them
    // through the node objects (see PixelBufferClass::DeferNodeColors).
    if (saveLayer == 0 && !saveToPixels && pixelBuffer->DeferNodeColors(colors, (size_t)nc)) {
        return true;
    }
    // Deliberately serial.  SetColor is a few byte writes, so a parallel_for
    // here costs more in pool dispatch (job alloc, queue lock, CV wait) than
    // the copy itself - measured 2-7% slower across sequences on the GPU path,
    // where this runs for every model of every frame.
    for (int x = 0; x < nc; ++x) {
        nodes[x]->SetColor(colors[x]);
    }
    return true;
}

bool MetalPixelBufferComputeData::doTransitions(PixelBufferClass *pixelBuffer, int layer, RenderBuffer *prevRB) {
    PixelBufferClass::LayerInfo *li = pixelBuffer->layers[layer];
    int ms = li->BufferHt * li->BufferWi;
    if (ms < MetalComputeUtilities::INSTANCE.metalBufferSizeThreshold) {
        li->maskSize = 0; // start with empty mask
        return false;
    }
    if (li->inMaskFactor < 1.0 || li->outMaskFactor < 1.0) {
        if (ms > li->maskMaxSize) {
            MetalRenderBufferComputeData *bd = MetalRenderBufferComputeData::getMetalRenderBufferComputeData(&li->buffer);
            if (bd == nullptr) {
                return false;
            }
            id<MTLBuffer> newBuffer = newMetalBuffer(ms, MTLResourceStorageModeShared,
                                                     li->buffer.GetModelName() + "MaskBuffer-" + std::to_string(layer));
            if (newBuffer == nil) {
                // maskMaxSize and li->mask stay as they were: recording the
                // bigger size while mask points at null (or at the smaller old
                // buffer) is what turns a failed allocation into an
                // out-of-bounds write on the CPU mask path.
                return false;
            }
            bd->maskBuffer = newBuffer;
            li->maskMaxSize = ms;
            li->mask = static_cast<uint8_t*>(bd->maskBuffer.contents);
        }
    }
    li->maskSize = 0; // start with empty mask

    const auto &tiIn = MetalComputeUtilities::INSTANCE.transitions.find(li->inTransitionType);
    if (tiIn == MetalComputeUtilities::INSTANCE.transitions.end()) {
        return false;
    }
    const auto &tiOut = MetalComputeUtilities::INSTANCE.transitions.find(li->outTransitionType);
    if (tiOut == MetalComputeUtilities::INSTANCE.transitions.end()) {
        return false;
    }

    TransitionData data;
    data.width = li->BufferWi;
    data.height = li->BufferHt;
    data.hasPrev = prevRB != nullptr;
    if (prevRB) {
        data.pWidth = prevRB->BufferWi;
        data.pHeight = prevRB->BufferHt;
    }
    if (li->inMaskFactor < 1.0) {
        data.progress = li->inMaskFactor;
        data.adjust = li->inTransitionAdjust;
        data.reverse = li->inTransitionReverse;
        data.out = false;
        if (li->InTransitionAdjustValueCurve.IsActive()) {
            data.adjust = li->InTransitionAdjustValueCurve.GetOutputValueAt(li->inMaskFactor, li->buffer.GetStartTimeMS(), li->buffer.GetEndTimeMS());
        }
        if (tiIn->second->reversed) {
            data.progress =  1.0f - li->inMaskFactor;
        }
        if (tiIn->second->type == 1) {
            li->maskSize = li->BufferHt * li->BufferWi;
            if (!doMap(tiIn->second->function, data, &li->buffer)) {
                return false;
            }
        } else if (tiIn->second->type == 2) {
            if (!doTransition(tiIn->second->function, data, &li->buffer, prevRB)) {
                return false;
            }
        } else if (tiIn->second->type == 3) {
            if (!doTransition(tiIn->second->function, data, &li->buffer, MetalComputeUtilities::INSTANCE.dissolveBuffer)) {
                return false;
            }
        }
    }
    if (li->outMaskFactor < 1.0) {
        data.progress = li->outMaskFactor;
        data.adjust = li->outTransitionAdjust;
        data.reverse = li->outTransitionReverse;
        data.out = true;
        if (li->OutTransitionAdjustValueCurve.IsActive()) {
            data.adjust = li->OutTransitionAdjustValueCurve.GetOutputValueAt(li->outMaskFactor, li->buffer.GetStartTimeMS(), li->buffer.GetEndTimeMS());
        }
        if (tiOut->second->reversed) {
            data.progress =  1.0f - li->outMaskFactor;
        }
        if (tiOut->second->type == 1) {
            li->maskSize = li->BufferHt * li->BufferWi;
            if (!doMap(tiOut->second->function, data, &li->buffer)) {
                return false;
            }
        } else if (tiOut->second->type == 2) {
            if (!doTransition(tiOut->second->function, data, &li->buffer, prevRB)) {
                return false;
            }
        } else if (tiOut->second->type == 3) {
            if (!doTransition(tiOut->second->function, data, &li->buffer, MetalComputeUtilities::INSTANCE.dissolveBuffer)) {
                return false;
            }
        }
    }
    return true;
}
bool MetalPixelBufferComputeData::doMap(id<MTLComputePipelineState> f, TransitionData &data, RenderBuffer *buffer) {
    MetalRenderBufferComputeData *bd = MetalRenderBufferComputeData::getMetalRenderBufferComputeData(buffer);
    if (bd == nullptr) {
        return false;
    }
    id<MTLCommandBuffer> commandBuffer = bd->getCommandBuffer("-Map");
    if (commandBuffer == nil) {
        return false;
    }

    @autoreleasepool {
        id<MTLComputeCommandEncoder> computeEncoder = [commandBuffer computeCommandEncoder];
        [computeEncoder setLabel:f.label];
        [computeEncoder setComputePipelineState:f];
    
        int dataSize = sizeof(data);
        [computeEncoder setBytes:&data length:dataSize atIndex:0];
        [computeEncoder setBuffer:bd->maskBuffer offset:0 atIndex:1];
        int w = f.threadExecutionWidth;
        int h = f.maxTotalThreadsPerThreadgroup / w;
        MTLSize threadsPerThreadgroup = MTLSizeMake(w, h, 1);
        MTLSize threadsPerGrid = MTLSizeMake(data.width, data.height, 1);
        [computeEncoder dispatchThreads:threadsPerGrid
                  threadsPerThreadgroup:threadsPerThreadgroup];
    
        [computeEncoder endEncoding];
    }
    return true;
}

bool MetalPixelBufferComputeData::doTransition(id<MTLComputePipelineState> f, TransitionData &data, RenderBuffer *buffer, RenderBuffer *prevRB) {
    id<MTLBuffer> bufferPrev = nil;
    if (prevRB) {
        MetalRenderBufferComputeData *prevBD = MetalRenderBufferComputeData::getMetalRenderBufferComputeData(prevRB);
        if (prevBD == nullptr) {
            return false;
        }
        bufferPrev = prevBD->getPixelBuffer();
    }
    return doTransition(f, data, buffer, bufferPrev);
}
bool MetalPixelBufferComputeData::doTransition(id<MTLComputePipelineState> f, TransitionData &data, RenderBuffer *buffer, id<MTLBuffer> prev) {
    MetalRenderBufferComputeData *bd = MetalRenderBufferComputeData::getMetalRenderBufferComputeData(buffer);
    if (bd == nullptr) {
        return false;
    }
    id<MTLCommandBuffer> commandBuffer = bd->getCommandBuffer("-Transition");
    if (commandBuffer == nil) {
        return false;
    }
    id<MTLBuffer> bufferResult = bd->getPixelBuffer();
    id<MTLBuffer> bufferCopy = bd->getPixelBufferCopy();
    if (bufferResult == nil || bufferCopy == nil) {
        return false;
    }
    if (prev == nil) {
        prev = bufferCopy;
    }
    @autoreleasepool {
        id<MTLBlitCommandEncoder> blitCommandEncoder = [commandBuffer blitCommandEncoder];
        [blitCommandEncoder setLabel:@"CopyDataToCopyBuffer"];
        [blitCommandEncoder copyFromBuffer:bufferResult
                              sourceOffset:0
                                  toBuffer:bufferCopy
                         destinationOffset:0
                                      size:(data.width*data.height*4)];
        [blitCommandEncoder endEncoding];
    
        id<MTLComputeCommandEncoder> computeEncoder = [commandBuffer computeCommandEncoder];
        [computeEncoder setLabel:f.label];
        [computeEncoder setComputePipelineState:f];
    
        int dataSize = sizeof(data);
        [computeEncoder setBytes:&data length:dataSize atIndex:0];
        [computeEncoder setBuffer:bufferResult offset:0 atIndex:1];
        [computeEncoder setBuffer:bufferCopy offset:0 atIndex:2];
        [computeEncoder setBuffer:prev offset:0 atIndex:3];
        int w = f.threadExecutionWidth;
        int h = f.maxTotalThreadsPerThreadgroup / w;
        MTLSize threadsPerThreadgroup = MTLSizeMake(w, h, 1);
        MTLSize threadsPerGrid = MTLSizeMake(data.width, data.height, 1);
        [computeEncoder dispatchThreads:threadsPerGrid
                  threadsPerThreadgroup:threadsPerThreadgroup];
    
        [computeEncoder endEncoding];
    }
    return true;
}


std::atomic<uint32_t> MetalRenderBufferComputeData::commandBufferCount(0);
#define MAX_COMMANDBUFFER_COUNT 256

MetalRenderBufferComputeData::MetalRenderBufferComputeData(RenderBuffer *rb, MetalPixelBufferComputeData *pbd, int l) : renderBuffer(rb), pixelBufferData(pbd), layer(l) {
    commandBuffer = nil;
    pixelBuffer = nil;
    pixelBufferCopy = nil;
    pixelTexture = nil;
    maskBuffer = nil;
    blendBuffer = nil;
    pixelBufferSize = 0;
    pixelTextureSize = {0, 0};
    indexBuffer = nil;
    indexes = nullptr;
    indexesSize = 0;
    ownerBuffer = nil;
    ownerSize = 0;
    ownerStale = true;
    rotoOwnerBuffer = nil;
    rotoOwnerSize = 0;
}
MetalRenderBufferComputeData::~MetalRenderBufferComputeData() {
    pixelBufferData = nullptr;
    if (commandBuffer != nil) {
        --commandBufferCount;
    }
}

id<MTLCommandBuffer> MetalRenderBufferComputeData::getCommandBuffer(const std::string &postfix) {
    if (allocFailed) {
        // Second half of the chokepoint: the accessor hides this object from
        // anything that looks it up fresh, and this catches callers holding a
        // pointer from before the allocation failed.  Every Metal effect
        // already treats a nil command buffer as "render this on the CPU".
        return nil;
    }
    if (commandBuffer != nil && committed) {
        // This should not happen.  If we get here, some work was sent
        // to the GPU, but then nothing asked for the result so the
        // work was irrelevant.   That would need to be tracked down.
        waitForCompletion();
    }
    if (commandBuffer == nil) {
        int max = MAX_COMMANDBUFFER_COUNT - 4;
        if (MetalComputeUtilities::INSTANCE.prioritizeGraphics()) {
            // use a lower command buffer count if the GPU is needed for frontend
            // 64 is the "default" in macOS, we'll try it
            max = 64;
        }

        if (commandBufferCount.fetch_add(1) > max) {
            --commandBufferCount;
            static std::atomic<long> s_cbNil{0};
            long n = ++s_cbNil;
            if ((n & (n - 1)) == 0) { // powers of two, avoid log spam
                fprintf(stderr, "XLDBG: getCommandBuffer over-limit fallback count=%ld\n", n);
            }
            return nil;
        }
#ifdef DEBUG
        if (@available(macOS 11.0, *)) {
            MTLCommandBufferDescriptor *descriptor = [MTLCommandBufferDescriptor new];
            descriptor.errorOptions = MTLCommandBufferErrorOptionEncoderExecutionStatus;
            commandBuffer = [MetalComputeUtilities::INSTANCE.commandQueue commandBufferWithDescriptor:descriptor];
        } else {
            commandBuffer = [MetalComputeUtilities::INSTANCE.commandQueue commandBuffer];
        }
#else
        commandBuffer = [MetalComputeUtilities::INSTANCE.commandQueue commandBuffer];
#endif
        std::string modelName = renderBuffer->GetModelName() + "-" + std::to_string(layer);
        if (!postfix.empty()) {
            modelName += postfix;
        }
        NSString* mn = [NSString stringWithUTF8String:modelName.c_str()];
        [commandBuffer setLabel:mn];
    }
    cbTag.note(postfix);
    return commandBuffer;
}
bool MetalRenderBufferComputeData::encodeEffect(id<MTLCommandBuffer> cb, id<MTLComputePipelineState> fn, NSString *label,
                                                const std::function<void(id<MTLComputeCommandEncoder>)> &encode) {
    id<MTLComputeCommandEncoder> encoder = [cb computeCommandEncoder];
    if (encoder == nil) {
        abortCommandBuffer();
        return false;
    }
    [encoder setLabel:label];
    [encoder setComputePipelineState:fn];
    encode(encoder);
    [encoder endEncoding];
    GPURenderUtils::NoteEffect();
    return true;
}
void MetalRenderBufferComputeData::dispatch1D(id<MTLComputeCommandEncoder> encoder, id<MTLComputePipelineState> fn, NSInteger count) {
    NSInteger threads = std::min(count, (NSInteger)fn.maxTotalThreadsPerThreadgroup);
    [encoder dispatchThreads:MTLSizeMake(count, 1, 1)
       threadsPerThreadgroup:MTLSizeMake(threads, 1, 1)];
}
void MetalRenderBufferComputeData::dispatch2D(id<MTLComputeCommandEncoder> encoder, id<MTLComputePipelineState> fn, NSInteger width, NSInteger height) {
    int w = fn.threadExecutionWidth;
    int h = fn.maxTotalThreadsPerThreadgroup / w;
    [encoder dispatchThreads:MTLSizeMake(width, height, 1)
       threadsPerThreadgroup:MTLSizeMake(w, h, 1)];
}
void MetalRenderBufferComputeData::abortCommandBuffer() {
    @autoreleasepool {
        cbTag.reset();
        commandBuffer = nil;
        --commandBufferCount;
    }
}
id<MTLBuffer> MetalRenderBufferComputeData::allocBuffer(NSUInteger length, MTLResourceOptions options, const std::string &label) {
    id<MTLBuffer> buf = newMetalBuffer(length, options, label);
    if (buf == nil) {
        // Sticky: one failed allocation makes the whole layer unusable on the
        // GPU, and getMetalRenderBufferComputeData stops handing this object
        // out, so effects take the CPU path they already have for a machine
        // with no Metal at all.
        allocFailed = true;
    }
    return buf;
}

id<MTLBuffer> MetalRenderBufferComputeData::getBlendBuffer() {
    if (blendBuffer == nil) {
        int len = renderBuffer->GetNodeCount() * sizeof(uint32_t);
        // Written and read only by the blend kernels.
        blendBuffer = allocBuffer(len, MetalComputeUtilities::INSTANCE.privateBlendScratch ? MTLResourceStorageModePrivate : MTLResourceStorageModeShared,
                                  renderBuffer->GetModelName() + "-WorkBuffer" + std::to_string(layer));
    }
    return blendBuffer;
}

id<MTLBuffer> MetalRenderBufferComputeData::getCPUMaskBuffer(int sz) {
    if (cpuMaskBuffer == nil || cpuMaskBufferSize < sz) {
        id<MTLBuffer> newBuffer = allocBuffer(sz, MTLResourceStorageModeShared,
                                              renderBuffer->GetModelName() + "-CPUMaskUpload");
        if (newBuffer == nil) {
            // nil, not the buffer we already have: the caller memcpy's sz
            // bytes into whatever comes back, so handing out the smaller old
            // buffer would turn a failed allocation into a heap overflow. The
            // size field stays honest too - recording sz here would tell the
            // next caller a buffer that big exists.
            return nil;
        }
        cpuMaskBuffer = newBuffer;
        cpuMaskBufferSize = sz;
    }
    return cpuMaskBuffer;
}

id<MTLBuffer> MetalRenderBufferComputeData::getIndexBuffer() {
    return indexBuffer;
}

// pixel -> owning node table for PutColorsForNodes.  Multiple nodes can map
// to the same buffer pixel (group buffers especially); an ungated GPU scatter
// lets whichever thread lands last win, which made canvas-preload output
// non-deterministic run to run.  The owner is the last node in Nodes order
// covering the pixel, matching the serial CPU loop's last-node-wins result.
id<MTLBuffer> MetalRenderBufferComputeData::getOwnerBuffer() {
    int pixelCount = renderBuffer->GetPixelCount();
    if (ownerBuffer == nil || ownerSize < pixelCount) {
        id<MTLBuffer> newBuffer = allocBuffer(pixelCount * sizeof(int32_t), MTLResourceStorageModeShared,
                                              renderBuffer->GetModelName() + "OwnerBuffer");
        if (newBuffer == nil) {
            return nil;
        }
        ownerBuffer = newBuffer;
        ownerSize = pixelCount;
        ownerStale = true;
    }
    if (ownerStale) {
        int32_t *owner = static_cast<int32_t*>(ownerBuffer.contents);
        std::fill(owner, owner + pixelCount, -1);
        int32_t idx = 0;
        for (auto &n : renderBuffer->Nodes) {
            for (auto &c : n->Coords) {
                if (c.bufY >= 0 && c.bufY < renderBuffer->BufferHt &&
                    c.bufX >= 0 && c.bufX < renderBuffer->BufferWi) {
                    int32_t pidx = c.bufY * renderBuffer->BufferWi + c.bufX;
                    if (pidx < pixelCount) {
                        owner[pidx] = idx;
                    }
                }
            }
            ++idx;
        }
        ownerStale = false;
    }
    return ownerBuffer;
}

id<MTLBuffer> MetalRenderBufferComputeData::getPixelBufferCopy() {
    if (pixelBufferCopy == nil) {
        size_t bufferSize = std::max((size_t)renderBuffer->GetPixelCount(), (size_t)pixelBufferSize) * 4;
        pixelBufferCopy = allocBuffer(bufferSize, MTLResourceStorageModePrivate,
                                      renderBuffer->GetModelName() + "PixelBufferCopy");
    }
    return pixelBufferCopy;
}



void MetalRenderBufferComputeData::bufferResized() {
    if (pixelBuffer && pixelBufferSize < renderBuffer->GetPixelCount()) {
        //buffer needs to get bigger
        getPixelBuffer(false);
    }
    ownerStale = true;
    int indexCount = renderBuffer->Nodes.size();
    for (auto &n : renderBuffer->Nodes) {
        // Nodes can be null here for the same reason PixelBufferClass::GetColors
        // skips them: the model's node list is rebuilt while render workers hold
        // the buffer, so a slot can be empty mid-walk.
        if (n == nullptr) continue;
        if (n->Coords.size() > 1) {
            indexCount += n->Coords.size() + 1;
        }
    }
    if (indexesSize < indexCount) {
        id<MTLBuffer> newBuffer = allocBuffer(indexCount * sizeof(int32_t), MTLResourceStorageModeShared,
                                              renderBuffer->GetModelName() + "IndexBuffer");
        if (newBuffer == nil) {
            // `indexes` and `indexesSize` stay as they were, so nothing below
            // writes and the next call retries the allocation.  Setting the
            // size from a failed allocation was the bug: it made `indexes`
            // (nil.contents == nullptr) look like a buffer of indexCount
            // int32s, and every later call skipped the retry because the size
            // already looked big enough.
            return;
        }
        indexBuffer = newBuffer;
        indexes = static_cast<int32_t*>(indexBuffer.contents);
        indexesSize = indexCount;
    }
    if (indexes == nullptr) {
        // No index table means no GPU geometry; the accessor reports the
        // failure and the effects take their CPU path.
        return;
    }
    int idx = 0;
    int extraIdx = renderBuffer->Nodes.size();
    for (auto &n : renderBuffer->Nodes) {
        if (n == nullptr) {
            indexes[idx] = -1;
            ++idx;
            continue;
        }
        if (n->Coords.size() > 1) {
            indexes[idx] = extraIdx | 0x80000000;
            int countIdx = extraIdx++;
            indexes[countIdx] = n->Coords.size();
            for (auto &c : n->Coords) {
                if (c.bufY < 0 || c.bufY >= renderBuffer->BufferHt ||
                    c.bufX < 0 || c.bufX >= renderBuffer->BufferWi ) {
                    indexes[countIdx] -= 1;
                } else {
                    int32_t pidx = c.bufY * renderBuffer->BufferWi + c.bufX;
                    indexes[extraIdx++] = pidx;
                }
            }
        } else if (n->Coords.empty()) {
            // Node with zero coords — treat the same as a node whose
            // single coord is out-of-bounds (sentinel -1). Without
            // this guard the `else if` below dereferences Coords[0]
            // on an empty vector. Observed in a TestFlight crash
            // when adding an effect to a row mid-state-update.
            indexes[idx] = -1;
        } else if (n->Coords[0].bufY < 0 || n->Coords[0].bufY >= renderBuffer->BufferHt ||
                   n->Coords[0].bufX < 0 || n->Coords[0].bufX >= renderBuffer->BufferWi ) {
            indexes[idx] = -1;
        } else {
            int32_t pidx = n->Coords[0].bufY * renderBuffer->BufferWi + n->Coords[0].bufX;
            indexes[idx] = pidx;
        }
        ++idx;
    }
}

id<MTLBuffer> MetalRenderBufferComputeData::getPixelBuffer(bool sendToGPU) {
    if (pixelBufferSize < renderBuffer->GetPixelCount()) {
        size_t bufferSize = (size_t)renderBuffer->GetPixelCount() * 4;
        id<MTLBuffer> newBuffer = allocBuffer(bufferSize, MTLResourceStorageModeShared,
                                              renderBuffer->GetModelName() + "PixelBuffer");
        if (newBuffer == nil) {
            // pixels may still point into the old, smaller MTLBuffer while
            // pixelVector has already grown, so leaving it there lets the next
            // CPU write (e.g. RenderBuffer::Clear) run off the end of that
            // buffer. Fall back to the CPU vector, as the Vulkan path does,
            // and report no GPU buffer so effects take their CPU path.
            if (pixelBuffer != nil) {
                waitForCompletion();
                memcpy(renderBuffer->pixelVector.data(), renderBuffer->pixels,
                       std::min((size_t)pixelBufferSize, renderBuffer->pixelVector.size()) * 4);
            }
            renderBuffer->pixels = renderBuffer->pixelVector.data();
            pixelBuffer = nil;
            pixelBufferCopy = nil;
            pixelBufferSize = 0;
            currentDataLocation = BUFFER;
            return nil;
        }
        // copy from the old buffer (which renderBuffer->pixels points into) before reassigning it
        memcpy(newBuffer.contents, renderBuffer->pixels, pixelBufferSize == 0 ? bufferSize : pixelBufferSize * 4);
        if (pixelBufferCopy) {
            pixelBufferCopy = nil;
        }
        pixelBufferSize = renderBuffer->pixelVector.size();
        pixelBuffer = newBuffer;
        renderBuffer->pixels = static_cast<xlColor*>(pixelBuffer.contents);
        currentDataLocation = BUFFER;
    }
    if (currentDataLocation == TEXTURE) {
        //use GPU to copy over to Buffer
        NSUInteger bytesPerRow = 4 * renderBuffer->BufferWi;
        NSUInteger bytesPerImage = bytesPerRow * renderBuffer->BufferHt;
        MTLSize size = MTLSizeMake(renderBuffer->BufferWi, renderBuffer->BufferHt, 1);
        id <MTLBlitCommandEncoder> blitCommandEncoder = [commandBuffer blitCommandEncoder];
        [blitCommandEncoder setLabel:@"CopyTextureToBuffer"];
        [blitCommandEncoder copyFromTexture:pixelTexture
                                sourceSlice:0
                                sourceLevel:0
                               sourceOrigin:{0,0,0}
                                 sourceSize:size
                                   toBuffer:pixelBuffer
                          destinationOffset:0
                     destinationBytesPerRow:bytesPerRow
                   destinationBytesPerImage:bytesPerImage];
        [blitCommandEncoder endEncoding];
        currentDataLocation = BUFFER;
    }
    return pixelBuffer;
}
id<MTLTexture> MetalRenderBufferComputeData::getPixelTexture() {
    getPixelBuffer(true);
    
    if (pixelTexture != nil &&
        (renderBuffer->BufferWi != pixelTextureSize.first
        || renderBuffer->BufferHt != pixelTextureSize.second)) {
     
        @autoreleasepool {
            pixelTexture = nil;
        }
        pixelTextureSize = { 0, 0 };
    }
    
    if (pixelTexture == nil) {
        @autoreleasepool {
            MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat: MTLPixelFormatRGBA8Unorm
                                                                                         width: renderBuffer->BufferWi
                                                                                        height: renderBuffer->BufferHt
                                                                                     mipmapped: NO];
            d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
            d.storageMode = MTLStorageModePrivate;
            // Create the texture from the device by using the descriptor
            pixelTexture = [MetalComputeUtilities::INSTANCE.device newTextureWithDescriptor:d];
            if (pixelTexture == nil) {
                // Same rule as the buffers: leave pixelTextureSize at 0,0 so
                // nothing downstream believes a texture of that size exists.
                allocFailed = true;
                return nil;
            }

            std::string name = renderBuffer->GetModelName() + "PixelTexture";
            NSString* mn = [NSString stringWithUTF8String:name.c_str()];
            [pixelTexture setLabel:mn];
            pixelTextureSize = { renderBuffer->BufferWi, renderBuffer->BufferHt };
        }
    }
    if (currentDataLocation == BUFFER) {
        NSUInteger bytesPerRow = 4 * renderBuffer->BufferWi;
        NSUInteger bytesPerImage = bytesPerRow * renderBuffer->BufferHt;
        MTLSize size = MTLSizeMake(renderBuffer->BufferWi, renderBuffer->BufferHt, 1);
        id <MTLBlitCommandEncoder> blitCommandEncoder = [commandBuffer blitCommandEncoder];
        [blitCommandEncoder setLabel:@"CopyBufferToTexture"];
        [blitCommandEncoder copyFromBuffer:pixelBuffer
                              sourceOffset:0
                         sourceBytesPerRow:bytesPerRow
                       sourceBytesPerImage:bytesPerImage
                                sourceSize:size
                                 toTexture:pixelTexture
                          destinationSlice:0
                          destinationLevel:0
                         destinationOrigin:{0,0,0}];
        [blitCommandEncoder endEncoding];
        currentDataLocation = TEXTURE;
    }
    return pixelTexture;
}

void MetalRenderBufferComputeData::commit() {
    if (commandBuffer != nil && !committed) {
        @autoreleasepool {
            if (currentDataLocation == TEXTURE) {
                //use GPU to copy over to Buffer
                NSUInteger bytesPerRow = 4 * renderBuffer->BufferWi;
                NSUInteger bytesPerImage = bytesPerRow * renderBuffer->BufferHt;
                MTLSize size = MTLSizeMake(renderBuffer->BufferWi, renderBuffer->BufferHt, 1);
                id <MTLBlitCommandEncoder> blitCommandEncoder = [commandBuffer blitCommandEncoder];
                [blitCommandEncoder setLabel:@"CopyTextureToBufferForCommit"];

                [blitCommandEncoder copyFromTexture:pixelTexture
                                        sourceSlice:0
                                        sourceLevel:0
                                       sourceOrigin:{0,0,0}
                                         sourceSize:size
                                           toBuffer:pixelBuffer
                                  destinationOffset:0
                             destinationBytesPerRow:bytesPerRow
                           destinationBytesPerImage:bytesPerImage];
                [blitCommandEncoder endEncoding];
                currentDataLocation = BUFFER;
            }
        }
        [commandBuffer commit];
        committed = true;
    }
}


bool MetalRenderBufferComputeData::waitForCompletion() {
    bool ok = true;
    if (commandBuffer != nil) {
        @autoreleasepool {
            commit();
            [commandBuffer waitUntilCompleted];
            if ([commandBuffer status] == MTLCommandBufferStatusError) {
                ok = false;
                // A GPU fault silently corrupts the frame unless the caller
                // falls back, so it has to reach the log in every build.
                static std::atomic<long> failures{0};
                long n = ++failures;
                if ((n & (n - 1)) == 0) { // powers of two, avoid log spam
                    NSError *error = [commandBuffer error];
                    spdlog::error("Metal command buffer failed: code {} ({}). Failure {}.",
                                  error != nil ? (int)error.code : 0,
                                  error != nil && error.localizedDescription ? error.localizedDescription.UTF8String : "no description", n);
                }
            }
            if (cbTag.armed()) {
                // GPUStartTime/GPUEndTime are only meaningful once the buffer has
                // completed, which is exactly here.  This is the GPU's execution
                // window for the work the tagged effect encoded.
                CFTimeInterval gs = [commandBuffer GPUStartTime];
                CFTimeInterval ge = [commandBuffer GPUEndTime];
                cbTag.complete(ge > gs ? (uint64_t)((ge - gs) * 1.0e9) : 0);
            }
            commandBuffer = nil;
            committed = false;
            --commandBufferCount;
        }
    }
    return ok;
}
bool MetalRenderBufferComputeData::blur(int radius) {
    if ((renderBuffer->BufferHt < (radius * 2))
        || (renderBuffer->BufferWi < (radius * 2))
        || ((renderBuffer->BufferWi * renderBuffer->BufferHt) < MetalComputeUtilities::INSTANCE.metalBufferSizeThreshold)) {
        // Smallish buffer, overhead of sending to GPU will be more than the gain
        return false;
    }
    if ((NSUInteger)renderBuffer->BufferHt > MetalComputeUtilities::INSTANCE.maxTextureSize
        || (NSUInteger)renderBuffer->BufferWi > MetalComputeUtilities::INSTANCE.maxTextureSize) {
        return false;
    }
    @autoreleasepool {
        id<MTLCommandBuffer> commandBuffer = getCommandBuffer("-Blur");
        if (commandBuffer == nil) {
            return false;
        }
        // tent blur is closest to what is implemented on the C++/CPU side.
        // This was MPSImageTent, but its output varied run to run; the
        // separable TentBlurH/V kernels are bit-exact on every run with the
        // same kernel width and clamp edge handling.  Ping-pong through
        // pixelBufferCopy so no texture round-trip is needed.
        int kernelWidth = (radius - 1) * 2 - 1;
        if (kernelWidth < 3) {
            // matches MPSImageTent with kernelWidth 1 — an identity filter
            return true;
        }
        id<MTLBuffer> px = getPixelBuffer();
        id<MTLBuffer> tmp = getPixelBufferCopy();
        if (px == nil || tmp == nil) {
            return false;
        }

        TentBlurData data;
        data.width = renderBuffer->BufferWi;
        data.height = renderBuffer->BufferHt;
        data.halfK = (kernelWidth - 1) / 2;

        [commandBuffer pushDebugGroup:@"Blur"];
        id<MTLComputePipelineState> fns[2] = { MetalComputeUtilities::INSTANCE.tentBlurHFunction,
                                               MetalComputeUtilities::INSTANCE.tentBlurVFunction };
        id<MTLBuffer> bufs[2][2] = { { tmp, px }, { px, tmp } }; // {dst, src} per pass
        for (int pass = 0; pass < 2; pass++) {
            id<MTLComputeCommandEncoder> computeEncoder = [commandBuffer computeCommandEncoder];
            [computeEncoder setLabel:(pass == 0 ? @"TentBlurH" : @"TentBlurV")];
            [computeEncoder setComputePipelineState:fns[pass]];
            [computeEncoder setBytes:&data length:sizeof(data) atIndex:0];
            [computeEncoder setBuffer:bufs[pass][0] offset:0 atIndex:1];
            [computeEncoder setBuffer:bufs[pass][1] offset:0 atIndex:2];
            int w = fns[pass].threadExecutionWidth;
            int h = fns[pass].maxTotalThreadsPerThreadgroup / w;
            MTLSize threadsPerThreadgroup = MTLSizeMake(w, h, 1);
            MTLSize threadsPerGrid = MTLSizeMake(data.width, data.height, 1);
            [computeEncoder dispatchThreads:threadsPerGrid
                      threadsPerThreadgroup:threadsPerThreadgroup];
            [computeEncoder endEncoding];
        }
        [commandBuffer popDebugGroup];
        static const bool blurSync = (getenv("XLDBG_BLURSYNC") != nullptr);
        if (blurSync) {
            commit();
            waitForCompletion();
        }
        return true;
    }
}

bool MetalRenderBufferComputeData::boxBlur(int d, int innerWeight) {
    if (renderBuffer->BufferWi < 1 || renderBuffer->BufferHt < 1) {
        return false;
    }
    if (MetalComputeUtilities::INSTANCE.boxBlurFunction == nil) {
        return false;
    }
    // Only stay on the GPU when there is ALREADY an open (uncommitted) command
    // buffer for this layer this frame -- i.e. its effect just rendered on the
    // GPU, so the pixels are GPU-resident and the box blur simply appends to that
    // command buffer for free. If nothing is queued (this frame's effect ran on
    // the CPU), starting a fresh command buffer + upload would be its own bounce,
    // so let the CPU box blur handle it. This is more precise than testing the
    // pixels pointer, which stays GPU-side once any earlier frame used the GPU.
    if (commandBuffer == nil || committed) {
        return false;
    }
    @autoreleasepool {
        id<MTLCommandBuffer> commandBuffer = getCommandBuffer("-BoxBlur");
        if (commandBuffer == nil) {
            return false;
        }
        id<MTLBuffer> px = getPixelBuffer();
        id<MTLBuffer> tmp = getPixelBufferCopy();
        if (px == nil || tmp == nil) {
            return false;
        }
        BoxBlurData data;
        data.width = renderBuffer->BufferWi;
        data.height = renderBuffer->BufferHt;
        data.d = d;
        data.innerWeight = innerWeight;

        [commandBuffer pushDebugGroup:@"BoxBlur"];
        // Snapshot px -> tmp so the kernel reads a stable copy while writing px
        // (the CPU path uses SnapshotTransformScratch for the same reason).
        id<MTLBlitCommandEncoder> blit = [commandBuffer blitCommandEncoder];
        [blit setLabel:@"BoxBlurSnapshot"];
        [blit copyFromBuffer:px sourceOffset:0 toBuffer:tmp destinationOffset:0
                        size:(data.width * data.height * 4)];
        [blit endEncoding];

        id<MTLComputeCommandEncoder> enc = [commandBuffer computeCommandEncoder];
        [enc setLabel:@"BoxBlur"];
        [enc setComputePipelineState:MetalComputeUtilities::INSTANCE.boxBlurFunction];
        [enc setBytes:&data length:sizeof(data) atIndex:0];
        [enc setBuffer:px offset:0 atIndex:1];   // dst
        [enc setBuffer:tmp offset:0 atIndex:2];  // src (snapshot)
        int w = MetalComputeUtilities::INSTANCE.boxBlurFunction.threadExecutionWidth;
        int h = MetalComputeUtilities::INSTANCE.boxBlurFunction.maxTotalThreadsPerThreadgroup / w;
        [enc dispatchThreads:MTLSizeMake(data.width, data.height, 1)
       threadsPerThreadgroup:MTLSizeMake(w, h, 1)];
        [enc endEncoding];
        [commandBuffer popDebugGroup];
        return true;
    }
}

bool MetalRenderBufferComputeData::rotoZoom(GPURenderUtils::RotoZoomSettings &settings) {
    if ((renderBuffer->BufferWi * renderBuffer->BufferHt) < 256) {
        // Smallish buffer, overhead of sending to GPU will be more than the gain
        return false;
    }
    // The Z claim key orders every (pixel, sub-sample) write, so it must fit an int.
    int q = std::max(1, (int)settings.zoomquality);
    if ((int64_t)renderBuffer->BufferWi * renderBuffer->BufferHt * q * q > INT32_MAX) {
        return false;
    }
    
    RotoZoomData data;
    data.width = renderBuffer->BufferWi;
    data.height = renderBuffer->BufferHt;
    
    data.offset = settings.offset;
    data.xrotation = settings.xrotation;
    data.xpivot = settings.xpivot;
    data.yrotation = settings.yrotation;
    data.ypivot = settings.ypivot;
    data.zrotation = settings.zrotation;
    data.zoom = settings.zoom;
    data.zoomquality = settings.zoomquality;
    data.pivotpointx = settings.pivotpointx;
    data.pivotpointy = settings.pivotpointy;
    data.xsine = settings.xsine;
    data.xpivotPx = settings.xpivotPx;
    data.ysine = settings.ysine;
    data.ypivotPx = settings.ypivotPx;
    data.zcos = settings.zcos;
    data.zsin = settings.zsin;
    data.zxoff = settings.zxoff;
    data.zyoff = settings.zyoff;
    data.zinc = settings.zinc;
    
    id<MTLBuffer> bufferResult = getPixelBuffer();
    if (bufferResult == nil) {
        return false;
    }
    id<MTLBuffer> bufferCopy = getPixelBufferCopy();
    if (bufferCopy == nil) {
        return false;
    }
    bool dbg = false;
    if (commandBuffer != nil) {
        dbg = true;
        [commandBuffer pushDebugGroup:@"RotoZoom"];
    }
    for (auto &c : settings.rotationorder) {
        switch (c) {
            case 'X':
                if (data.xrotation != 0 && data.xrotation != 360) {
                    callRotoZoomFunction(MetalComputeUtilities::INSTANCE.xrotateFunction,
                                         MetalComputeUtilities::INSTANCE.xrotateClaimFunction, data);
                }
                break;
            case 'Y':
                if (data.yrotation != 0 && data.yrotation != 360) {
                    callRotoZoomFunction(MetalComputeUtilities::INSTANCE.yrotateFunction,
                                         MetalComputeUtilities::INSTANCE.yrotateClaimFunction, data);
                }
                break;
            case 'Z':
                if (data.zrotation != 0.0 || data.zoom != 1.0) {
                    callRotoZoomFunction(MetalComputeUtilities::INSTANCE.zrotateFunction,
                                         MetalComputeUtilities::INSTANCE.zrotateClaimFunction, data);
                }
                break;
        }
    }
    if (dbg) {
        [commandBuffer popDebugGroup];
    }
    return true;
}

bool MetalRenderBufferComputeData::callRotoZoomFunction(id<MTLComputePipelineState> function, id<MTLComputePipelineState> claimFunction, RotoZoomData &data) {
    id<MTLCommandBuffer> commandBuffer = getCommandBuffer("-RotoZoom");
    if (commandBuffer == nil) {
        return false;
    }
    id<MTLBuffer> bufferResult = getPixelBuffer();
    id<MTLBuffer> bufferCopy = getPixelBufferCopy();
    int pixelCount = data.width * data.height;
    if (bufferResult == nil || bufferCopy == nil) {
        return false;
    }
    if (rotoOwnerBuffer == nil || rotoOwnerSize < pixelCount) {
        id<MTLBuffer> newBuffer = allocBuffer(pixelCount * sizeof(int32_t), MTLResourceStorageModePrivate,
                                              renderBuffer->GetModelName() + "RotoOwnerBuffer");
        if (newBuffer == nil) {
            return false;
        }
        rotoOwnerBuffer = newBuffer;
        rotoOwnerSize = pixelCount;
    }
    @autoreleasepool {
        id<MTLBlitCommandEncoder> blitCommandEncoder = [commandBuffer blitCommandEncoder];
        [blitCommandEncoder setLabel:@"CopyDataToCopyBuffer"];
        [blitCommandEncoder copyFromBuffer:bufferResult
                              sourceOffset:0
                                  toBuffer:bufferCopy
                         destinationOffset:0
                                      size:(data.width*data.height*4)];
        // several sources can map to one destination; fill the claim buffer
        // with -1 (0xFF bytes) so the claim pass can atomic_max the winning
        // source index into it
        [blitCommandEncoder fillBuffer:rotoOwnerBuffer
                                 range:NSMakeRange(0, pixelCount * sizeof(int32_t))
                                 value:0xFF];
        [blitCommandEncoder endEncoding];

        id<MTLComputeCommandEncoder> computeEncoder = [commandBuffer computeCommandEncoder];
        [computeEncoder setLabel:MetalComputeUtilities::INSTANCE.rotateBlankFunction.label];
        [computeEncoder setComputePipelineState:MetalComputeUtilities::INSTANCE.rotateBlankFunction];

        NSInteger dataSize = sizeof(data);
        [computeEncoder setBytes:&data length:dataSize atIndex:0];
        [computeEncoder setBuffer:bufferResult offset:0 atIndex:1];
        int w = MetalComputeUtilities::INSTANCE.rotateBlankFunction.threadExecutionWidth;
        int h = MetalComputeUtilities::INSTANCE.rotateBlankFunction.maxTotalThreadsPerThreadgroup / w;
        MTLSize threadsPerThreadgroup = MTLSizeMake(w, h, 1);
        MTLSize threadsPerGrid = MTLSizeMake(data.width, data.height, 1);
        [computeEncoder dispatchThreads:threadsPerGrid
                  threadsPerThreadgroup:threadsPerThreadgroup];
        [computeEncoder endEncoding];

        // claim pass: record the highest source index per destination so the
        // write pass has a deterministic winner for colliding pixels
        computeEncoder = [commandBuffer computeCommandEncoder];
        [computeEncoder setLabel:claimFunction.label];
        [computeEncoder setComputePipelineState:claimFunction];
        dataSize = sizeof(data);
        [computeEncoder setBytes:&data length:dataSize atIndex:0];
        [computeEncoder setBuffer:rotoOwnerBuffer offset:0 atIndex:1];
        w = claimFunction.threadExecutionWidth;
        h = claimFunction.maxTotalThreadsPerThreadgroup / w;
        threadsPerThreadgroup = MTLSizeMake(w, h, 1);
        threadsPerGrid = MTLSizeMake(data.width, data.height, 1);
        [computeEncoder dispatchThreads:threadsPerGrid
                  threadsPerThreadgroup:threadsPerThreadgroup];
        [computeEncoder endEncoding];

        computeEncoder = [commandBuffer computeCommandEncoder];
        [computeEncoder setLabel:function.label];
        [computeEncoder setComputePipelineState:function];

        dataSize = sizeof(data);
        [computeEncoder setBytes:&data length:dataSize atIndex:0];
        [computeEncoder setBuffer:bufferResult offset:0 atIndex:1];
        [computeEncoder setBuffer:bufferCopy offset:0 atIndex:2];
        [computeEncoder setBuffer:rotoOwnerBuffer offset:0 atIndex:3];
        w = function.threadExecutionWidth;
        h = function.maxTotalThreadsPerThreadgroup / w;
        threadsPerThreadgroup = MTLSizeMake(w, h, 1);
        threadsPerGrid = MTLSizeMake(data.width, data.height, 1);
        [computeEncoder dispatchThreads:threadsPerGrid
                  threadsPerThreadgroup:threadsPerThreadgroup];

        [computeEncoder endEncoding];
    }
    return true;
}

MetalRenderBufferComputeData *MetalRenderBufferComputeData::getMetalRenderBufferComputeData(RenderBuffer *b) {
    MetalRenderBufferComputeData *d = static_cast<MetalRenderBufferComputeData*>(b->gpuRenderData);
    if (d != nullptr && d->allocationFailed()) {
        // One place decides that a layer whose GPU buffers could not be
        // allocated is not a GPU layer, rather than each caller having to
        // notice a nil buffer coming back from a getter it did not check.
        // Every caller already handles a null here - it is the "no Metal at
        // all" case - so this reuses a fallback that is exercised on every
        // machine without a supported GPU.
        return nullptr;
    }
    return d;
}



int MetalComputeUtilities::gpuCoreCount() {
    if (!enabled || device == nil) {
        return 0;
    }
#if !TARGET_OS_IPHONE
    // Apple Silicon publishes the GPU core count in the IORegistry.
    int count = 0;
    io_iterator_t iterator;
    if (IOServiceGetMatchingServices(MACH_PORT_NULL, IOServiceMatching("AGXAccelerator"), &iterator) == KERN_SUCCESS) {
        io_object_t obj;
        while ((obj = IOIteratorNext(iterator)) != IO_OBJECT_NULL) {
            CFTypeRef v = IORegistryEntryCreateCFProperty(obj, CFSTR("gpu-core-count"), kCFAllocatorDefault, 0);
            if (v != nullptr) {
                if (CFGetTypeID(v) == CFNumberGetTypeID()) {
                    int32_t n = 0;
                    CFNumberGetValue(static_cast<CFNumberRef>(v), kCFNumberSInt32Type, &n);
                    if (n > count) {
                        count = n;
                    }
                }
                CFRelease(v);
            }
            IOObjectRelease(obj);
        }
        IOObjectRelease(iterator);
    }
    if (count > 0) {
        return count;
    }
#endif
    // No public API on iOS (and no IORegistry key for non-Apple-Silicon GPUs);
    // the CPU core count is a close-enough proxy on Apple hardware.
    return (int)std::thread::hardware_concurrency();
}

// Apple ships no GL renderer string (Metal), so the crash log has nothing
// identifying the GPU unless we ask Metal directly.
std::vector<std::string> GetGPUDescriptions() {
    @autoreleasepool {
        id<MTLDevice> d = MetalComputeUtilities::INSTANCE.device;
        if (d == nil) {
            d = MTLCreateSystemDefaultDevice();
        }
        if (d == nil) {
            return {};
        }
        // Same `name=` / `memory=` keys every other platform emits, so the
        // shared fields read identically; the memory class goes under its own
        // key rather than into a trailing parenthetical whose meaning changed
        // from platform to platform.
        std::string desc = std::string("name=") + [[d name] UTF8String];
        uint64_t mb = (uint64_t)[d recommendedMaxWorkingSetSize] / (1024 * 1024);
        if (mb > 0) {
            desc += " | memory=" + std::to_string(mb) + "MB";
        }
        desc += d.hasUnifiedMemory ? " | unified=true" : " | unified=false";
        return { desc };
    }
}

MetalComputeUtilities::MetalComputeUtilities() {
    enabled = false;
    device = nil;
    dissolveBuffer = nil;

    // Static-init time has no thread autorelease pool, so autoreleased
    // NSStrings/NSURLs created below would leak permanently.
    @autoreleasepool {
#if !TARGET_OS_IPHONE
    NSArray *devices = MTLCopyAllDevices();
    for (id d in devices) {
        if ([d isRemovable]) {
            device = d;
        }
    }
#endif
    if (device == nil) {
        device = MTLCreateSystemDefaultDevice();
    }
    if (device == nil) {
        status = "Metal: no device";
        return;
    }
    std::string name = device.name ? [device.name UTF8String] : "?";
    // The kernels don't use argument buffers; tier 1 is a proxy for older Intel/AMD
    // and A11/A12 GPUs. Every Apple-silicon Mac GPU is tier 2, so on arm64 macOS
    // tier 1 only means a VM's paravirtual device (e.g. Xcode Cloud CI), so allow it there.
#if TARGET_OS_IPHONE || !defined(__arm64__)
    if (device.argumentBuffersSupport == MTLArgumentBuffersTier1) {
        status = "Metal: '" + name + "' only has tier 1 argument buffers; compute disabled";
        device = nil;
        return;
    }
#endif

    // XL_METAL_PRIVATE_BLEND=1 takes the discrete-GPU blend path on unified
    // memory too, so it can be tested on Apple silicon.
    privateBlendScratch = !device.hasUnifiedMemory || getenv("XL_METAL_PRIVATE_BLEND") != nullptr;

    if ([device supportsFamily:MTLGPUFamilyApple10]) {
        maxTextureSize = 32768; // A19/M5 and later (per Metal Feature Set Tables, Feb 2026)
    } else if ([device supportsFamily:MTLGPUFamilyApple3] || [device supportsFamily:MTLGPUFamilyMac2]) {
        maxTextureSize = 16384; // A9/M1 through A18/M4
    } else if ([device supportsFamily:MTLGPUFamilyApple2]) {
        maxTextureSize = 8192;  // A8
    } else {
        maxTextureSize = 4096;  // A7
    }

    NSError *libraryError = NULL;
    NSString *libraryFile = [[NSBundle mainBundle] pathForResource:@"EffectComputeFunctions" ofType:@"metallib"];
    if (!libraryFile) {
        NSLog(@"Library file error");
        status = "Metal: '" + name + "', but EffectComputeFunctions.metallib is not in " +
                 std::string([[[NSBundle mainBundle] bundlePath] UTF8String]) + "; compute disabled";
        return;
    }
    
    NSURL *libraryURL = [NSURL fileURLWithPath:libraryFile];
    library = [device newLibraryWithURL:libraryURL error:&libraryError];
    if (!library) {
        NSLog(@"Library error: %@", libraryError);
        status = "Metal: '" + name + "', but EffectComputeFunctions.metallib did not load (" +
                 std::string(libraryError ? [[libraryError localizedDescription] UTF8String] : "?") + "); compute disabled";
        return;
    }
    [library setLabel:@"EffectComputeFunctionsLibrary"];
    
    commandQueue = [device newCommandQueueWithMaxCommandBufferCount:MAX_COMMANDBUFFER_COUNT];
    if (!commandQueue) {
        status = "Metal: '" + name + "', but no command queue; compute disabled";
        return;
    }
    [commandQueue setLabel:@"MetalEffectCommandQueue"];
#ifdef DEBUG
    printf("CommandQueue: %p\n", (__bridge void*)commandQueue);
#endif
    enabled = true;
    status = "Metal: '" + name + "'";

    // Sweepable without a rebuild so the GPU/CPU break-even can be compared
    // against the other backends (see the Vulkan side).
    if (const char* thr = getenv("XL_GPU_SIZE_THRESHOLD")) {
        char* end = nullptr;
        long v = strtol(thr, &end, 10);
        if (end != thr && v >= 0) {
            metalBufferSizeThreshold = (NSUInteger)v;
        }
    }
    
    xrotateFunction = FindComputeFunction("RotoZoomRotateX");
    yrotateFunction = FindComputeFunction("RotoZoomRotateY");
    zrotateFunction = FindComputeFunction("RotoZoomRotateZ");
    xrotateClaimFunction = FindComputeFunction("RotoZoomRotateXClaim");
    yrotateClaimFunction = FindComputeFunction("RotoZoomRotateYClaim");
    zrotateClaimFunction = FindComputeFunction("RotoZoomRotateZClaim");
    rotateBlankFunction = FindComputeFunction("RotoZoomBlank");
    tentBlurHFunction = FindComputeFunction("TentBlurH");
    tentBlurVFunction = FindComputeFunction("TentBlurV");
    boxBlurFunction = FindComputeFunction("BoxBlur");
    
    getColorsFunction = FindComputeFunction("GetColorsForNodes");
    putColorsFunction = FindComputeFunction("PutColorsForNodes");
    adjustHSVFunction = FindComputeFunction("AdjustHSV");
    applySparklesFunction = FindComputeFunction("ApplySparkles");
    brightnessContrastFunction = FindComputeFunction("AdjustBrightnessContrast");
    brightnessLevelFunction = FindComputeFunction("AdjustBrightnessLevel");
    firstLayerFadeFunction = FindComputeFunction("FirstLayerFade");
    nonAlphaFadeFunction = FindComputeFunction("NonAlphaFade");

    transitions[""] = new TransitionInfo(0);
    transitions["None"] = new TransitionInfo(0);
    transitions["Fade"] = new TransitionInfo(0);
    
    transitions["Wipe"] = new TransitionInfo("wipeTransition", 1);
    transitions["Clock"] = new TransitionInfo("clockTransition", 1);
    transitions["From Middle"] = new TransitionInfo("fromMiddleTransition", 1);
    transitions["Circle Explode"] = new TransitionInfo("circleExplodeTransition", 1);
    transitions["Square Explode"] = new TransitionInfo("squareExplodeTransition", 1);
    transitions["Blend"] = new TransitionInfo("blendTransition", 1);
    transitions["Slide Checks"] = new TransitionInfo("slideChecksTransition", 1);
    transitions["Slide Bars"] = new TransitionInfo("slideBarsTransition", 1);
    transitions["Blinds"] = new TransitionInfo("blindsTransition", 1);
    
    transitions["Shatter"] = new TransitionInfo("shatterTransition", 2, true);
    transitions["Star"] = new TransitionInfo("starTransition", 2);
    transitions["Pinwheel"] = new TransitionInfo("pinwheelTransition", 2, true);
    transitions["Bow Tie"] = new TransitionInfo("bowTieTransition", 2);
    transitions["Blobs"] = new TransitionInfo("blobsTransition", 2);
    transitions["Fold"] = new TransitionInfo("foldTransition", 2);
    transitions["Zoom"] = new TransitionInfo("zoomTransition", 2);
    transitions["Circular Swirl"] = new TransitionInfo("circularSwirlTransition", 2, true);
    transitions["Doorway"] = new TransitionInfo("doorwayTransition", 2);
    transitions["Swap"] = new TransitionInfo("swapTransition", 2);
    transitions["Circles"] = new TransitionInfo("circlesTransition", 2, true);
    transitions["Dissolve"] = new TransitionInfo("dissolveTransition", 3, true);
    
    blendFunctions[MixTypes::Mix_Normal] = new BlendFunctionInfo("NormalBlendFunction");
    blendFunctions[MixTypes::Mix_Effect1] = new BlendFunctionInfo("Effect1_2_Function");
    blendFunctions[MixTypes::Mix_Effect2] = new BlendFunctionInfo("Effect1_2_Function", 1);
    blendFunctions[MixTypes::Mix_Mask1] = new BlendFunctionInfo("Mask1Function");
    blendFunctions[MixTypes::Mix_Mask2] = new BlendFunctionInfo("Mask2Function");
    blendFunctions[MixTypes::Mix_Unmask1] = new BlendFunctionInfo("Unmask1Function");
    blendFunctions[MixTypes::Mix_Unmask2] = new BlendFunctionInfo("Unmask2Function");
    blendFunctions[MixTypes::Mix_TrueUnmask1] = new BlendFunctionInfo("TrueUnmask1Function");
    blendFunctions[MixTypes::Mix_TrueUnmask2] = new BlendFunctionInfo("TrueUnmask2Function");
    blendFunctions[MixTypes::Mix_Shadow_1on2] = new BlendFunctionInfo("Shadow_1on2Function");
    blendFunctions[MixTypes::Mix_Shadow_2on1] = new BlendFunctionInfo("Shadow_2on1Function");
    blendFunctions[MixTypes::Mix_Layered] = new BlendFunctionInfo("LayeredFunction");
    blendFunctions[MixTypes::Mix_Average] = new BlendFunctionInfo("AveragedFunction");
    blendFunctions[MixTypes::Mix_1_reveals_2] = new BlendFunctionInfo("Reveal12Function");
    blendFunctions[MixTypes::Mix_2_reveals_1] = new BlendFunctionInfo("Reveal21Function");
    blendFunctions[MixTypes::Mix_Additive] = new BlendFunctionInfo("AdditiveFunction");
    blendFunctions[MixTypes::Mix_Subtractive] = new BlendFunctionInfo("SubtractiveFunction");
    blendFunctions[MixTypes::Mix_Max] = new BlendFunctionInfo("MaxFunction");
    blendFunctions[MixTypes::Mix_Min] = new BlendFunctionInfo("MinFunction");
    blendFunctions[MixTypes::Mix_AsBrightness] = new BlendFunctionInfo("AsBrightnessFunction");
    blendFunctions[MixTypes::Mix_Highlight] = new BlendFunctionInfo("HighlightFunction");
    blendFunctions[MixTypes::Mix_Highlight_Vibrant] = new BlendFunctionInfo("HighlightVibrantFunction");
    blendFunctions[MixTypes::Mix_BottomTop] = new BlendFunctionInfo("BottomTopFunction",0, true);
    blendFunctions[MixTypes::Mix_LeftRight] = new BlendFunctionInfo("LeftRightFunction",0, true);
    
    int bufferSize = DissolvePatternWidth * DissolvePatternHeight;
    dissolveBuffer = [device newBufferWithBytes:DissolveTransitonPattern
                                         length:bufferSize
                                        options:MTLResourceStorageModeShared];

    [dissolveBuffer setLabel:@"DissolveTransitonPattern"];
    } // @autoreleasepool
}
MetalComputeUtilities::~MetalComputeUtilities() {
    @autoreleasepool {
        for (auto &a : transitions) {
            delete a.second;
            a.second = nullptr;
        }
        transitions.clear();

        for (auto &a : blendFunctions) {
            delete a.second;
            a.second = nullptr;
        }
        blendFunctions.clear();

        dissolveBuffer = nil;

        xrotateFunction = nil;
        yrotateFunction = nil;
        zrotateFunction = nil;
        xrotateClaimFunction = nil;
        yrotateClaimFunction = nil;
        zrotateClaimFunction = nil;
        rotateBlankFunction = nil;
        tentBlurHFunction = nil;
        tentBlurVFunction = nil;
        boxBlurFunction = nil;

        getColorsFunction = nil;
        putColorsFunction = nil;
        adjustHSVFunction = nil;
        applySparklesFunction = nil;
        brightnessContrastFunction = nil;
        brightnessLevelFunction = nil;
        firstLayerFadeFunction = nil;
        nonAlphaFadeFunction = nil;

        commandQueue = nil;
        library = nil;
        device = nil;
    }
}

MetalComputeUtilities::TransitionInfo::TransitionInfo(int t) : type(t), reversed(false), function(nil) {
}
MetalComputeUtilities::TransitionInfo::TransitionInfo(const char *fn, int t, bool r) : type(t), reversed(r) {
    function = MetalComputeUtilities::INSTANCE.FindComputeFunction(fn);
}

MetalComputeUtilities::BlendFunctionInfo::BlendFunctionInfo(const char *fn, int mtd, bool ni) : name(fn), mixTypeData(mtd), needIndexes(ni) {
    function = MetalComputeUtilities::INSTANCE.FindComputeFunction(fn);
}

id<MTLComputePipelineState> MetalComputeUtilities::FindComputeFunction(const char *name) {
    NSString *fname = @(name);
    id<MTLFunction> function = [library newFunctionWithName:fname];
    NSError *error = NULL;
    
    MTLComputePipelineDescriptor *desc = [MTLComputePipelineDescriptor new];
    desc.computeFunction = function;
    desc.label = fname;
    
    //id<MTLComputePipelineState> ps = [device newComputePipelineStateWithFunction:function error:&error];
    id<MTLComputePipelineState> ps = [device newComputePipelineStateWithDescriptor:desc
                                                                           options:MTLPipelineOptionNone
                                                                        reflection:nil
                                                                             error:&error];
    if (!ps) {
        NSLog(@"Library error: %@", error);
    }
    return ps;
}




extern "C" {
bool isMetalComputeSupported() {
    return MetalComputeUtilities::INSTANCE.enabled;
}
}

