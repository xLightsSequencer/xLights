#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include "RenderProfile.h"

class PixelBufferClass;
class RenderBuffer;

struct GPURenderStats {
    std::atomic<uint64_t> effect{ 0 }; // effect dispatches (the backends call GPURenderUtils::NoteEffect)
    std::atomic<uint64_t> blur{ 0 };
    std::atomic<uint64_t> boxBlur{ 0 };
    std::atomic<uint64_t> rotoZoom{ 0 };
    std::atomic<uint64_t> transition{ 0 };
    std::atomic<uint64_t> blend{ 0 };
};

class GPURenderUtils {
public:


    static bool IsEnabled() { return INSTANCE != nullptr && INSTANCE->enabled(); }
    // The user's GPU-rendering preference ALONE, without "and the compute
    // backend is usable" folded in.  For the one caller that needs the
    // distinction: the Shader effect renders through the graphics pipeline and
    // touches no compute, so a backend that declined compute (a software
    // device - see VulkanComputeUtilities::computeWorthwhile) can still serve
    // it, and IsEnabled() would wrongly send it to a solid-colour fill.
    static bool IsPreferenceEnabled() { return INSTANCE != nullptr && INSTANCE->preferenceEnabled(); }
    // The backend and device, and why compute is off when it is - for a log,
    // a report or a skipped test.
    static std::string Status() {
        return INSTANCE == nullptr ? std::string("no GPU backend in this build") : INSTANCE->backendStatus();
    }
    static void SetEnabled(bool b) {
        if (INSTANCE) {
            INSTANCE->enable(b);
        }
    }

    static void cleanUp(PixelBufferClass *c) {
        if (INSTANCE) {
            INSTANCE->doCleanUp(c);
        }
    }
    static void cleanUp(RenderBuffer *c) {
        if (INSTANCE) {
            INSTANCE->doCleanUp(c);
        }
    }
    // False if cleanUp only queues a render buffer's GPU memory, to be freed
    // when the whole GPU is next idle.
    static bool FreesPromptly() { return INSTANCE == nullptr || INSTANCE->freesPromptly(); }
    static void setupRenderBuffer(PixelBufferClass *parent, RenderBuffer *buffer, int layer) {
        if (INSTANCE) {
            INSTANCE->doSetupRenderBuffer(parent, buffer, layer);
        }
    }

    static void commitRenderBuffer(RenderBuffer *buffer) {
        if (INSTANCE) {
            INSTANCE->doCommitRenderBuffer(buffer);
        }
    };

    // True when the buffer has GPU work queued this frame (an open, uncommitted
    // command buffer) -- i.e. its effect just rendered on the GPU.  Used by the
    // render cache to decide whether storing this frame would force a
    // pipeline-breaking GPU->CPU download.  False on backends without an
    // override (they keep their existing caching behavior).
    static bool HasPendingGPUWork(RenderBuffer *buffer) {
        if (INSTANCE) {
            return INSTANCE->doHasPendingGPUWork(buffer);
        }
        return false;
    }
    static void waitForRenderCompletion(RenderBuffer *buffer) {
        if (INSTANCE) {
            RenderJobProfile* prof = tlsRenderProfile;
            if (prof != nullptr) {
                auto t0 = std::chrono::steady_clock::now();
                INSTANCE->doWaitForRenderCompletion(buffer);
                prof->gpuWaitNs += xlProfNs(t0, std::chrono::steady_clock::now());
            } else {
                INSTANCE->doWaitForRenderCompletion(buffer);
            }
        }
    };
    static bool Blur(RenderBuffer *buffer, int radius) {
        if (INSTANCE && INSTANCE->doBlur(buffer, radius)) {
            ++stats.blur;
            return true;
        }
        return false;
    };
    // Integer box blur for the small-blur case (b<=2 / narrow buffers). Runs on
    // the GPU only when the buffer is already GPU-resident, so a large matrix
    // that rendered its effects on the GPU doesn't bounce out to the CPU just to
    // apply a small blur. Falls back (returns false) otherwise; the CPU path is
    // bit-identical.
    static bool BoxBlur(RenderBuffer *buffer, int d, int innerWeight) {
        if (INSTANCE && INSTANCE->doBoxBlur(buffer, d, innerWeight)) {
            ++stats.boxBlur;
            return true;
        }
        return false;
    };
    static void prioritizeGraphics(bool p) {
        if (INSTANCE) {
            return INSTANCE->setPrioritizeGraphics(p);
        }
    }

    // Estimated number of effect renders the GPU can process concurrently
    // (~GPU core count); 0 when there is no GPU render backend.  Used to size
    // the render pool: a thread parked in waitForRenderCompletion leaves its
    // CPU core free for another job, so the pool wants cpu + gpu headroom.
    static int GetGPUEffectConcurrency() {
        if (INSTANCE) {
            return INSTANCE->gpuEffectConcurrency();
        }
        return 0;
    }

    
    class RotoZoomSettings {
    public:
        RotoZoomSettings() {}
        
        std::string rotationorder;

        float offset = 0.0;        
        float xrotation;
        int xpivot;
        float yrotation;
        int ypivot;
        
        float zrotation;
        float zoom;
        float zoomquality;
        int pivotpointx;
        int pivotpointy;

        // Derived from the above for one buffer size by PixelBufferClass, so the
        // CPU and GPU rotations work from identical bits (GPU sin/cos and float
        // division are not the CPU's).
        float xsine = 0;    // sin((xrotation + 90) deg)
        float xpivotPx = 0; // xpivot * width / 100, integer division
        float ysine = 0;
        float ypivotPx = 0;
        float zcos = 1;     // cos/sin of the z rotation angle
        float zsin = 0;
        float zxoff = 0;    // pivotpointx * width / 100.0
        float zyoff = 0;
        float zinc = 1;     // 1 / zoomquality
    };
    
    static bool RotoZoom(RenderBuffer *buffer, RotoZoomSettings &settings) {
        if (INSTANCE && INSTANCE->doRotoZoom(buffer, settings)) {
            ++stats.rotoZoom;
            return true;
        }
        return false;
    };
    
    static bool Transitions(PixelBufferClass *pixelBuffer, int layer, RenderBuffer *prevRB) {
        if (INSTANCE && INSTANCE->doTransitions(pixelBuffer, layer, prevRB)) {
            ++stats.transition;
            return true;
        }
        return false;
    }
    
    static bool BlendLayers(PixelBufferClass *pixelBuffer, int effectPeriod, const std::vector<bool>& validLayers, int saveLayer, bool saveToPixels) {
        if (INSTANCE && INSTANCE->doBlendLayers(pixelBuffer, effectPeriod, validLayers, saveLayer, saveToPixels)) {
            ++stats.blend;
            return true;
        }
        return false;
    }

    // How much work the GPU backend took, whichever backend it is. Lets a test
    // tell a GPU render from a quiet fallback to the CPU.
    static inline GPURenderStats stats;
    static void NoteEffect() { ++stats.effect; }
protected:
    GPURenderUtils() { INSTANCE = this; }
    virtual ~GPURenderUtils() { INSTANCE = nullptr; };
    virtual bool enabled() = 0;
    // Default: same answer as enabled().  A backend whose enabled() folds in
    // more than the preference overrides this (see VulkanRenderUtils).
    virtual bool preferenceEnabled() { return enabled(); }
    virtual std::string backendStatus() { return "unknown"; }
    virtual void enable(bool b) = 0;
    virtual void doCleanUp(PixelBufferClass *c) = 0;
    virtual void doCleanUp(RenderBuffer *c) = 0;
    virtual bool freesPromptly() { return true; }
    virtual void doSetupRenderBuffer(PixelBufferClass *parent, RenderBuffer *buffer, int layer) = 0;
    virtual void doCommitRenderBuffer(RenderBuffer *buffer) = 0;
    virtual void doWaitForRenderCompletion(RenderBuffer *buffer) = 0;
    // Default: report no pending GPU work, so backends that don't override keep
    // their existing render-cache behavior.
    virtual bool doHasPendingGPUWork(RenderBuffer *buffer) { return false; }

    virtual bool doBlur(RenderBuffer *buffer, int radius) = 0;
    // Default: no GPU box blur (Vulkan backend can override later); callers fall
    // back to the CPU box blur.
    virtual bool doBoxBlur(RenderBuffer *buffer, int d, int innerWeight) { return false; }
    virtual bool doRotoZoom(RenderBuffer *buffer, RotoZoomSettings &settings) = 0;
    virtual bool doTransitions(PixelBufferClass *pixelBuffer, int layer, RenderBuffer *prevRB) = 0;
    virtual bool doBlendLayers(PixelBufferClass *pixelBuffer, int effectPeriod, const std::vector<bool>& validLayers, int saveLayer, bool saveToPixels) = 0;

    virtual void setPrioritizeGraphics(bool p) = 0;

    virtual int gpuEffectConcurrency() { return 0; }

    static GPURenderUtils *INSTANCE;
};
