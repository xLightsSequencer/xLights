/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "xlOffscreenSurface.h"

#include <atomic>
#include <cstdlib>
#include <mutex>

namespace {
std::mutex factoryLock;
xlOffscreenSurfaceFactory hostFactory;
} // namespace

void xlSetOffscreenSurfaceFactory(xlOffscreenSurfaceFactory factory) {
    std::lock_guard<std::mutex> lock(factoryLock);
    hostFactory = std::move(factory);
}

std::unique_ptr<xlOffscreenSurface> xlCreateOffscreenSurface() {
    if (const char* off = std::getenv("XL_NO_GPU_PREVIEW"); off != nullptr && *off != '\0' && *off != '0') {
        return nullptr;
    }
    xlOffscreenSurfaceFactory factory;
    {
        std::lock_guard<std::mutex> lock(factoryLock);
        factory = hostFactory;
    }
    if (factory) {
        if (auto s = factory()) return s;
    }
    // The host's backend can become usable later (OpenGL once a window has
    // drawn), so it's asked each time; a built-in one that fails won't work
    // later either, and trying again only repeats its errors in the log.
    static std::atomic<bool> builtinFailed{ false };
    if (builtinFailed) return nullptr;
#ifdef __APPLE__
    if (auto s = xlCreateMetalOffscreenSurface()) return s;
#endif
#ifdef HAVE_VULKAN
    if (auto s = xlCreateVulkanOffscreenSurface()) return s;
#endif
    builtinFailed = true;
    return nullptr;
}
