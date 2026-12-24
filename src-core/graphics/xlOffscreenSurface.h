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

// A GPU render target with no window: a frame is drawn through the same
// xlGraphicsContext the on-screen previews use, then read back to the CPU.
// Metal (Apple) and Vulkan (HAVE_VULKAN) are built into core; a host can
// register another backend (the desktop registers OpenGL, whose context lives
// in the UI layer).

#include <functional>
#include <memory>
#include <string>

class xlGraphicsContext;
class xlImage;

class xlOffscreenSurface {
public:
    virtual ~xlOffscreenSurface() = default;

    virtual std::string Name() const = 0;

    // Runs `fn` where this backend's drawing must happen (OpenGL on Windows
    // keeps all GL work on one thread). Blocks until it returns.
    virtual void Run(const std::function<void()>& fn) { fn(); }

    // Starts a w x h frame cleared to black, with a depth buffer when is3d.
    // The context is valid until End. Nullptr on failure.
    virtual xlGraphicsContext* Begin(int w, int h, bool is3d) = 0;
    // Finishes the frame and reads it back: RGBA, top row first, opaque.
    virtual bool End(xlImage& out) = 0;
};

using xlOffscreenSurfaceFactory = std::function<std::unique_ptr<xlOffscreenSurface>()>;

// The host's backend, tried before the built-in ones. Pass an empty function
// to clear it.
void xlSetOffscreenSurfaceFactory(xlOffscreenSurfaceFactory factory);

// A surface on the first backend that works here, or nullptr (no GPU, or
// XL_NO_GPU_PREVIEW set in the environment).
std::unique_ptr<xlOffscreenSurface> xlCreateOffscreenSurface();

#ifdef __APPLE__
std::unique_ptr<xlOffscreenSurface> xlCreateMetalOffscreenSurface();
#endif
#ifdef HAVE_VULKAN
// A software device (lavapipe) is refused unless allowSoftware, or
// XL_VULKAN_ALLOW_CPU is set in the environment.
std::unique_ptr<xlOffscreenSurface> xlCreateVulkanOffscreenSurface(bool allowSoftware = false);
#endif
