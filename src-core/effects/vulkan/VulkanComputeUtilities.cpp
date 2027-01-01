/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/
#ifdef HAVE_VULKAN

#include "VulkanComputeUtilities.h"
#include "VulkanGraphicsUtilities.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

#include <spdlog/spdlog.h>

#include "../../graphics/xlGraphicsCapability.h"
#include "../../render/PixelBuffer.h"
#include "../../render/RenderBuffer.h"
#include "VulkanEffectDataTypes.h"

#include "shaders/compiled/TentBlurH.spv.h"
#include "shaders/compiled/TentBlurV.spv.h"
#include "shaders/compiled/BoxBlur.spv.h"
#include "shaders/compiled/RotoZoomBlank.spv.h"
#include "shaders/compiled/RotoZoomRotateX.spv.h"
#include "shaders/compiled/RotoZoomRotateXClaim.spv.h"
#include "shaders/compiled/RotoZoomRotateY.spv.h"
#include "shaders/compiled/RotoZoomRotateYClaim.spv.h"
#include "shaders/compiled/RotoZoomRotateZ.spv.h"
#include "shaders/compiled/RotoZoomRotateZClaim.spv.h"

#include "shaders/compiled/FireAdvanceEffect.spv.h"
#include "shaders/compiled/FireDrawEffect.spv.h"
#include "shaders/compiled/GetColorsForNodes.spv.h"
#include "shaders/compiled/PutColorsForNodes.spv.h"
#include "shaders/compiled/AdjustHSV.spv.h"
#include "shaders/compiled/ApplySparkles.spv.h"
#include "shaders/compiled/AdjustBrightnessContrast.spv.h"
#include "shaders/compiled/AdjustBrightnessLevel.spv.h"
#include "shaders/compiled/FirstLayerFade.spv.h"
#include "shaders/compiled/NonAlphaFade.spv.h"
#include "shaders/compiled/Blend_Normal.spv.h"
#include "shaders/compiled/Blend_Effect1_2.spv.h"
#include "shaders/compiled/Blend_Mask1.spv.h"
#include "shaders/compiled/Blend_Mask2.spv.h"
#include "shaders/compiled/Blend_Unmask1.spv.h"
#include "shaders/compiled/Blend_Unmask2.spv.h"
#include "shaders/compiled/Blend_TrueUnmask1.spv.h"
#include "shaders/compiled/Blend_TrueUnmask2.spv.h"
#include "shaders/compiled/Blend_Shadow_1on2.spv.h"
#include "shaders/compiled/Blend_Shadow_2on1.spv.h"
#include "shaders/compiled/Blend_Layered.spv.h"
#include "shaders/compiled/Blend_Averaged.spv.h"
#include "shaders/compiled/Blend_Reveal12.spv.h"
#include "shaders/compiled/Blend_Reveal21.spv.h"
#include "shaders/compiled/Blend_Additive.spv.h"
#include "shaders/compiled/Blend_AdditiveNormalized.spv.h"
#include "shaders/compiled/Blend_Subtractive.spv.h"
#include "shaders/compiled/Blend_Max.spv.h"
#include "shaders/compiled/Blend_Min.spv.h"
#include "shaders/compiled/Blend_AsBrightness.spv.h"
#include "shaders/compiled/Blend_Highlight.spv.h"
#include "shaders/compiled/Blend_HighlightVibrant.spv.h"
#include "shaders/compiled/Blend_BottomTop.spv.h"
#include "shaders/compiled/Blend_LeftRight.spv.h"

#include "shaders/compiled/Transition_wipe.spv.h"
#include "shaders/compiled/Transition_clock.spv.h"
#include "shaders/compiled/Transition_fromMiddle.spv.h"
#include "shaders/compiled/Transition_squareExplode.spv.h"
#include "shaders/compiled/Transition_circleExplode.spv.h"
#include "shaders/compiled/Transition_blinds.spv.h"
#include "shaders/compiled/Transition_blend.spv.h"
#include "shaders/compiled/Transition_slideChecks.spv.h"
#include "shaders/compiled/Transition_slideBars.spv.h"
#include "shaders/compiled/Transition_shatter.spv.h"
#include "shaders/compiled/Transition_star.spv.h"
#include "shaders/compiled/Transition_pinwheel.spv.h"
#include "shaders/compiled/Transition_bowTie.spv.h"
#include "shaders/compiled/Transition_blobs.spv.h"
#include "shaders/compiled/Transition_fold.spv.h"
#include "shaders/compiled/Transition_zoom.spv.h"
#include "shaders/compiled/Transition_circularSwirl.spv.h"
#include "shaders/compiled/Transition_doorway.spv.h"
#include "shaders/compiled/Transition_swap.spv.h"
#include "shaders/compiled/Transition_circles.spv.h"
#include "shaders/compiled/Transition_dissolve.spv.h"

#include "shaders/compiled/BarsEffect.spv.h"
#include "shaders/compiled/ColorWashEffect.spv.h"
#include "shaders/compiled/ShockwaveEffect.spv.h"
#include "shaders/compiled/FanEffect.spv.h"
#include "shaders/compiled/SpiralsEffect.spv.h"
#include "shaders/compiled/GalaxyEffect.spv.h"
#include "shaders/compiled/CirclesEffect.spv.h"
#include "shaders/compiled/PlasmaEffect.spv.h"
#include "shaders/compiled/ButterflyEffect.spv.h"
#include "shaders/compiled/PinwheelEffect.spv.h"
#include "shaders/compiled/KaleidoscopeEffect.spv.h"
#include "shaders/compiled/WarpEffect.spv.h"
#include "shaders/compiled/TreeEffect.spv.h"
#include "shaders/compiled/ShimmerEffect.spv.h"
#include "shaders/compiled/CandleEffect.spv.h"
#include "shaders/compiled/WaveEffect.spv.h"
#include "shaders/compiled/GarlandsEffect.spv.h"
#include "shaders/compiled/FillEffect.spv.h"
#include "shaders/compiled/MeteorsEffect.spv.h"
#include "shaders/compiled/MeteorsRadialScatter.spv.h"
#include "shaders/compiled/MeteorsRadialResolve.spv.h"
#include "shaders/compiled/TwinkleEffect.spv.h"
#include "shaders/compiled/LifeEffect.spv.h"

#include "../../render/DissolveTransitionPattern.h"

static xlvk::uchar4 toUchar4(const xlColor& c) {
    return { c.red, c.green, c.blue, c.alpha };
}

VulkanComputeUtilities VulkanComputeUtilities::INSTANCE;

static bool envSet(const char* name) {
    return getenv(name) != nullptr;
}
static long envLong(const char* name, long def) {
    const char* v = getenv(name);
    if (v == nullptr) {
        return def;
    }
    char* end = nullptr;
    long r = strtol(v, &end, 10);
    return end == v ? def : r;
}

VulkanComputeUtilities::VulkanComputeUtilities() {
}

VulkanComputeUtilities::~VulkanComputeUtilities() {
    // Deliberately no teardown (matches the Metal backend): the process is
    // exiting and render threads may still hold command buffers.  Validation
    // runs get a clean shutdown via the atexit hook installed in doInit.
}

void VulkanComputeUtilities::ensureInit() {
    std::call_once(initFlag, [this]() { doInit(); });
}

static VKAPI_ATTR VkBool32 VKAPI_CALL vulkanDebugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT types,
    const VkDebugUtilsMessengerCallbackDataEXT* data,
    void* userData) {
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
        spdlog::error("Vulkan validation: {}", data->pMessage);
    } else if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        spdlog::warn("Vulkan validation: {}", data->pMessage);
    } else {
        spdlog::info("Vulkan validation: {}", data->pMessage);
    }
    return VK_FALSE;
}

bool VulkanComputeUtilities::createInstance(bool wantValidation) {
    uint32_t loaderVersion = volkGetInstanceVersion();
    if (loaderVersion < VK_API_VERSION_1_1) {
        status = "Vulkan: loader/ICD only supports 1.0";
        spdlog::info("Vulkan compute disabled: loader/ICD only supports 1.0");
        return false;
    }

    std::vector<const char*> layers;
    std::vector<const char*> extensions;
    // XL_VULKAN_GPUAV enables GPU-Assisted Validation, which instruments the
    // compute shaders to bounds-check every buffer access at runtime (catches
    // out-of-bounds scatter that standard validation cannot see).  Slow — only
    // for diagnosing shader memory bugs.
    const bool wantGpuAv = envSet("XL_VULKAN_GPUAV");
    if (wantValidation) {
        uint32_t count = 0;
        vkEnumerateInstanceLayerProperties(&count, nullptr);
        std::vector<VkLayerProperties> props(count);
        vkEnumerateInstanceLayerProperties(&count, props.data());
        for (auto& p : props) {
            if (strcmp(p.layerName, "VK_LAYER_KHRONOS_validation") == 0) {
                layers.push_back("VK_LAYER_KHRONOS_validation");
                extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
                validation = true;
                break;
            }
        }
        if (!validation) {
            spdlog::warn("XL_VULKAN_VALIDATE set but VK_LAYER_KHRONOS_validation not available");
        }
    }

    // Surface extensions for the on-screen Vulkan graphics backend.  Optional:
    // a headless/compute-only ICD still works, the graphics canvas just stays
    // on its OpenGL fallback.
    {
        uint32_t count = 0;
        vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr);
        std::vector<VkExtensionProperties> props(count);
        vkEnumerateInstanceExtensionProperties(nullptr, &count, props.data());
        auto hasExt = [&props](const char* name) {
            for (auto& p : props) {
                if (strcmp(p.extensionName, name) == 0) {
                    return true;
                }
            }
            return false;
        };
        if (hasExt(VK_KHR_SURFACE_EXTENSION_NAME)) {
            bool platformSurface = false;
#if defined(_WIN32)
            for (const char* ext : { "VK_KHR_win32_surface" }) {
#else
            for (const char* ext : { "VK_KHR_xlib_surface", "VK_KHR_xcb_surface", "VK_KHR_wayland_surface" }) {
#endif
                if (hasExt(ext)) {
                    extensions.push_back(ext);
                    platformSurface = true;
                }
            }
            if (platformSurface) {
                extensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
                surfaceExtensionsEnabled = true;
            }
        }
    }

    VkApplicationInfo appInfo = {};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "xLights";
    appInfo.pEngineName = "xLightsEffectCompute";
    appInfo.apiVersion = VK_API_VERSION_1_1;

    VkInstanceCreateInfo ci = {};
    ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ci.pApplicationInfo = &appInfo;
    ci.enabledLayerCount = (uint32_t)layers.size();
    ci.ppEnabledLayerNames = layers.data();

    VkValidationFeatureEnableEXT enables[] = { VK_VALIDATION_FEATURE_ENABLE_GPU_ASSISTED_EXT };
    VkValidationFeaturesEXT valFeatures = {};
    if (validation && wantGpuAv) {
        extensions.push_back(VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
        valFeatures.sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT;
        valFeatures.enabledValidationFeatureCount = 1;
        valFeatures.pEnabledValidationFeatures = enables;
        ci.pNext = &valFeatures;
    }
    ci.enabledExtensionCount = (uint32_t)extensions.size();
    ci.ppEnabledExtensionNames = extensions.data();

    VkResult res = vkCreateInstance(&ci, nullptr, &instance);
    if (res != VK_SUCCESS) {
        status = fmt::format("Vulkan: vkCreateInstance failed ({})", (int)res);
        spdlog::info("Vulkan compute disabled: vkCreateInstance failed ({})", (int)res);
        return false;
    }
    volkLoadInstanceOnly(instance);

    if (validation) {
        VkDebugUtilsMessengerCreateInfoEXT mi = {};
        mi.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
        mi.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                             VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        mi.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                         VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                         VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        mi.pfnUserCallback = vulkanDebugCallback;
        vkCreateDebugUtilsMessengerEXT(instance, &mi, nullptr, &debugMessenger);
    }
    return true;
}

bool VulkanComputeUtilities::pickPhysicalDevice() {
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(instance, &count, nullptr);
    if (count == 0) {
        status = "Vulkan: no physical devices";
        spdlog::info("Vulkan compute disabled: no physical devices");
        return false;
    }
    std::vector<VkPhysicalDevice> devices(count);
    vkEnumeratePhysicalDevices(instance, &count, devices.data());

    const char* wanted = getenv("XL_VULKAN_DEVICE");
    // Use a software device for COMPUTE too.  Only useful for exercising the
    // Vulkan compute kernels on a machine with no GPU - it is much slower than
    // the ISPC path those effects otherwise take.
    const bool allowCpuCompute = envSet("XL_VULKAN_ALLOW_CPU");

    auto computeQueueFamily = [](VkPhysicalDevice d) -> int {
        uint32_t qc = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(d, &qc, nullptr);
        std::vector<VkQueueFamilyProperties> qf(qc);
        vkGetPhysicalDeviceQueueFamilyProperties(d, &qc, qf.data());
        int anyCompute = -1;
        for (uint32_t i = 0; i < qc; i++) {
            if (qf[i].queueFlags & VK_QUEUE_COMPUTE_BIT) {
                // Prefer an async-compute family (no graphics) so effect
                // rendering doesn't contend with the compositor's queue.
                if (!(qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
                    return (int)i;
                }
                if (anyCompute < 0) {
                    anyCompute = (int)i;
                }
            }
        }
        return anyCompute;
    };

    // For the graphics backend: any graphics-capable family (present support
    // is verified per-surface at swapchain creation).  Compute-only devices
    // stay usable for effects; graphics just remains disabled on them.
    auto graphicsQueueFamily = [](VkPhysicalDevice d) -> int {
        uint32_t qc = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(d, &qc, nullptr);
        std::vector<VkQueueFamilyProperties> qf(qc);
        vkGetPhysicalDeviceQueueFamilyProperties(d, &qc, qf.data());
        for (uint32_t i = 0; i < qc; i++) {
            if (qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                return (int)i;
            }
        }
        return -1;
    };

    int bestScore = -1;
    for (uint32_t idx = 0; idx < count; idx++) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(devices[idx], &props);
        if (props.apiVersion < VK_API_VERSION_1_1) {
            continue;
        }
        int qfi = computeQueueFamily(devices[idx]);
        if (qfi < 0) {
            continue;
        }
        // A CPU implementation (lavapipe/llvmpipe) is ranked last but NOT
        // rejected.  Rejecting it used to mean that on a machine whose only
        // Vulkan device is software, the whole Vulkan stack stayed down - and
        // because the graphics path is brought up through this same device
        // selection, the Shader effect lost its only renderer and painted cyan
        // (it has no CPU implementation, unlike every compute effect here).
        // The scoring below still prefers any real GPU, so a software device is
        // only ever chosen when there is nothing else; whether to use the GPU at
        // all is the user's call via the GPU-rendering preference.
        int score;
        switch (props.deviceType) {
        case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:   score = 4; break;
        case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: score = 3; break;
        case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:    score = 2; break;
        case VK_PHYSICAL_DEVICE_TYPE_CPU:            score = 1; break;
        default:                                     score = 2; break;
        }
        if (wanted != nullptr) {
            // XL_VULKAN_DEVICE: numeric index or device-name substring.
            char* end = nullptr;
            long widx = strtol(wanted, &end, 10);
            bool match = (end != wanted && *end == '\0') ? (widx == (long)idx)
                                                         : (strstr(props.deviceName, wanted) != nullptr);
            if (!match) {
                continue;
            }
            score += 100;
        }
        if (score > bestScore) {
            bestScore = score;
            physicalDevice = devices[idx];
            queueFamilyIndex = (uint32_t)qfi;
            deviceType = props.deviceType;
            deviceName = props.deviceName;
            graphicsFamilyCandidate = graphicsQueueFamily(devices[idx]);
        }
    }
    if (physicalDevice == VK_NULL_HANDLE) {
        status = "Vulkan: no usable device";
        spdlog::info("Vulkan compute disabled: no usable device");
        xlGraphicsCapability::Instance().RecordNoVulkanDevice();
        return false;
    }
    computeWorthwhile = (deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU) || allowCpuCompute;
    status = "Vulkan: '" + deviceName + "'";
    if (!computeWorthwhile) {
        status += " is a CPU implementation; compute stays on the CPU (XL_VULKAN_ALLOW_CPU=1 to use it)";
        spdlog::info("Vulkan: '{}' is a CPU implementation - using it for shaders only, compute effects stay on the CPU/ISPC path (XL_VULKAN_ALLOW_CPU=1 to use it for compute as well)",
                     deviceName);
    }
    VkPhysicalDeviceProperties chosen;
    vkGetPhysicalDeviceProperties(physicalDevice, &chosen);
    storageBufferAlignment = std::max((VkDeviceSize)1, chosen.limits.minStorageBufferOffsetAlignment);
    maxImageDimension2D = std::min({ chosen.limits.maxImageDimension2D, chosen.limits.maxFramebufferWidth, chosen.limits.maxFramebufferHeight });
    // Per-effect GPU attribution (XL_RENDER_PROFILE) needs queue timestamps.
    // Left at 0 when the queue family cannot timestamp, which disables the
    // attribution rather than reporting a wrong number.
    {
        uint32_t qc = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &qc, nullptr);
        std::vector<VkQueueFamilyProperties> qf(qc);
        vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &qc, qf.data());
        if (queueFamilyIndex < qc && qf[queueFamilyIndex].timestampValidBits > 0 && chosen.limits.timestampPeriod > 0.0f) {
            timestampPeriod = chosen.limits.timestampPeriod;
        }
    }
    return true;
}

bool VulkanComputeUtilities::createDeviceAndQueue() {
    float priority = 1.0f;
    std::vector<VkDeviceQueueCreateInfo> queueInfos;
    VkDeviceQueueCreateInfo qi = {};
    qi.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qi.queueFamilyIndex = queueFamilyIndex;
    qi.queueCount = 1;
    qi.pQueuePriorities = &priority;
    queueInfos.push_back(qi);
    if (graphicsFamilyCandidate >= 0 && (uint32_t)graphicsFamilyCandidate != queueFamilyIndex) {
        qi.queueFamilyIndex = (uint32_t)graphicsFamilyCandidate;
        qi.queueCount = 1;
        queueInfos.push_back(qi);
    }

    // VK_KHR_swapchain for the on-screen graphics backend.  VK_EXT_memory_budget
    // lets VMA report the heap budget the driver actually grants this process
    // (other processes' VRAM included) instead of a fixed share of the heap.
    std::vector<const char*> deviceExtensions;
    {
        uint32_t count = 0;
        vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &count, nullptr);
        std::vector<VkExtensionProperties> props(count);
        vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &count, props.data());
        for (auto& p : props) {
            if (surfaceExtensionsEnabled && graphicsFamilyCandidate >= 0 &&
                strcmp(p.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0) {
                deviceExtensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
                swapchainExtensionEnabled = true;
            } else if (strcmp(p.extensionName, VK_EXT_MEMORY_BUDGET_EXTENSION_NAME) == 0) {
                deviceExtensions.push_back(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
                memoryBudgetExtensionEnabled = true;
            }
        }
    }

    VkPhysicalDeviceFeatures features = {};
    VkDeviceCreateInfo ci = {};
    ci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    ci.queueCreateInfoCount = (uint32_t)queueInfos.size();
    ci.pQueueCreateInfos = queueInfos.data();
    ci.pEnabledFeatures = &features;
    ci.enabledExtensionCount = (uint32_t)deviceExtensions.size();
    ci.ppEnabledExtensionNames = deviceExtensions.data();

    VkResult res = vkCreateDevice(physicalDevice, &ci, nullptr, &device);
    if (res != VK_SUCCESS) {
        status = fmt::format("Vulkan: vkCreateDevice failed ({})", (int)res);
        spdlog::info("Vulkan compute disabled: vkCreateDevice failed ({})", (int)res);
        return false;
    }
    volkLoadDevice(device);
    vkGetDeviceQueue(device, queueFamilyIndex, 0, &queue);
    if (queue == VK_NULL_HANDLE) {
        return false;
    }
    if (graphicsFamilyCandidate >= 0) {
        graphicsQueueFamilyIndex = (uint32_t)graphicsFamilyCandidate;
        vkGetDeviceQueue(device, graphicsQueueFamilyIndex, 0, &graphicsQueue);
    }
    return queue != VK_NULL_HANDLE;
}

bool VulkanComputeUtilities::createAllocator() {
    VmaVulkanFunctions functions = {};
    VmaAllocatorCreateInfo ci = {};
    ci.physicalDevice = physicalDevice;
    ci.device = device;
    ci.instance = instance;
    ci.vulkanApiVersion = VK_API_VERSION_1_1;
    VkResult res = vmaImportVulkanFunctionsFromVolk(&ci, &functions);
    if (res != VK_SUCCESS) {
        return false;
    }
    ci.pVulkanFunctions = &functions;
    if (memoryBudgetExtensionEnabled) {
        ci.flags |= VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT;
    }
    res = vmaCreateAllocator(&ci, &allocator);
    return res == VK_SUCCESS;
}

void VulkanComputeUtilities::doInit() {
    // Must never touch libvulkan when disabled so XL_NO_GPU_COMPUTE gives a
    // pure-CPU run for A/B determinism testing.
    if (envSet("XL_NO_GPU_COMPUTE")) {
        status = "Vulkan: off (XL_NO_GPU_COMPUTE)";
        return;
    }
    if (volkInitialize() != VK_SUCCESS) {
        status = "Vulkan: no Vulkan loader";
        spdlog::info("Vulkan compute disabled: no Vulkan loader");
        return;
    }
    if (!createInstance(envSet("XL_VULKAN_VALIDATE"))) {
        return;
    }
    if (!pickPhysicalDevice() || !createDeviceAndQueue() || !createAllocator()) {
        return;
    }
    enabled = true;
    if (!buildPipelines()) {
        status = "Vulkan: pipeline creation failed";
        spdlog::info("Vulkan compute disabled: pipeline creation failed");
        enabled = false;
        return;
    }
    // The original 2048 default was tuned on Apple unified memory.  Elsewhere the
    // per-dispatch submit/fence cost is much higher, so the break-even buffer
    // size differs per driver; this makes it sweepable without a rebuild.  8192
    // seems to work best on AMD Ryzen 5 with shared memory and is likely closer
    // to what would work best for other discreet cards
    long thr = envLong("XL_GPU_SIZE_THRESHOLD", -1);
    if (thr >= 0) {
        bufferSizeThreshold = (uint32_t)thr;
    }
    spdlog::info("Vulkan compute enabled: {} (type {}, queue family {}, graphics family {}, size threshold {})", deviceName, (int)deviceType, queueFamilyIndex, graphicsFamilyCandidate, bufferSizeThreshold);
    // Into the machine-config banner too - which device was picked, and whether
    // compute actually runs on it, is the first thing a GPU-shaped crash or
    // performance report has to answer.
    xlGraphicsCapability::Instance().RecordVulkan(deviceName, (int)deviceType, computeWorthwhile);
#ifdef HAVE_VULKAN_SHADER
    if (getenv("XL_VULKAN_GFXTEST") != nullptr) {
        // Bring up + self-test the graphics-pipeline foundation for headless
        // verification.  initInline (not ensureInit) since we're inside this
        // object's call_once and must not re-enter it.
        VulkanGraphicsUtilities::INSTANCE.initInline();
    }
#endif

    if (envSet("XL_GPU_STATS")) {
        // Proof that GPU paths actually ran: below-threshold test sequences
        // silently fall back to CPU and would otherwise look like a pass.
        atexit([]() {
            VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
            fprintf(stderr, "XL_GPU_STATS: blur=%llu boxblur=%llu rotozoom=%llu transitions=%llu blend=%llu effect=%llu setup=%llu blurcall=%llu\n",
                    (unsigned long long)u.statBlur.load(), (unsigned long long)u.statBoxBlur.load(), (unsigned long long)u.statRotoZoom.load(),
                    (unsigned long long)u.statTransition.load(), (unsigned long long)u.statBlend.load(),
                    (unsigned long long)u.statEffect.load(),
                    (unsigned long long)u.statSetup.load(), (unsigned long long)u.statBlurCall.load());
            // Fallback probes: any nonzero count here means a GPU path declined
            // for a transient reason and the output is not gated deterministic.
            // deviceFallback is the exception: it counts device-local buffers
            // placed in host memory instead, which run the same kernels.
            fprintf(stderr, "XL_GPU_STATS2: cbOverLimit=%llu cbBeginFail=%llu bufAllocFail=%llu descAllocFail=%llu paramsFail=%llu peakCB=%u peakDeferredMB=%llu activeCBatExit=%u deviceFallback=%llu\n",
                    (unsigned long long)u.statCbOverLimit.load(), (unsigned long long)u.statCbBeginFail.load(),
                    (unsigned long long)u.statBufAllocFail.load(), (unsigned long long)u.statDescAllocFail.load(),
                    (unsigned long long)u.statParamsFail.load(), u.peakCommandBuffers.load(),
                    (unsigned long long)(u.peakDeferredFreeBytes.load() >> 20),
                    VulkanRenderBufferComputeData::activeCommandBufferCount(),
                    (unsigned long long)u.statDeviceFallback.load());
        });
    }

    if (validation) {
        // Give validation runs a clean shutdown so leak checks are meaningful.
        atexit([]() {
            VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
            if (u.enabled) {
                u.enabled = false;
                vkDeviceWaitIdle(u.device);
                for (VkPipeline* p : { &u.tentBlurHFunction, &u.tentBlurVFunction, &u.boxBlurFunction,
                                       &u.xrotateFunction, &u.yrotateFunction, &u.zrotateFunction,
                                       &u.xrotateClaimFunction, &u.yrotateClaimFunction, &u.zrotateClaimFunction,
                                       &u.rotateBlankFunction,
                                       &u.getColorsFunction, &u.putColorsFunction, &u.adjustHSVFunction,
                                       &u.applySparklesFunction, &u.brightnessContrastFunction,
                                       &u.brightnessLevelFunction, &u.firstLayerFadeFunction,
                                       &u.nonAlphaFadeFunction, &u.barsEffectFunction,
                                       &u.colorWashEffectFunction,
                                       &u.shockwaveEffectFunction, &u.fanEffectFunction,
                                       &u.spiralsEffectFunction, &u.galaxyEffectFunction,
                                       &u.circlesEffectFunction, &u.plasmaEffectFunction,
                                       &u.butterflyEffectFunction, &u.pinwheelEffectFunction,
                                       &u.kaleidoscopeEffectFunction, &u.warpEffectFunction,
                                       &u.treeEffectFunction, &u.shimmerEffectFunction,
                                       &u.candleEffectFunction, &u.waveEffectFunction,
                                       &u.garlandsEffectFunction, &u.fillEffectFunction, &u.meteorsEffectFunction,
                                       &u.meteorsRadialScatterFunction, &u.meteorsRadialResolveFunction,
                                       &u.twinkleEffectFunction, &u.lifeEffectFunction,
                                       &u.fireAdvanceEffectFunction, &u.fireDrawEffectFunction }) {
                    if (*p != VK_NULL_HANDLE) {
                        vkDestroyPipeline(u.device, *p, nullptr);
                        *p = VK_NULL_HANDLE;
                    }
                }
                // Mix_Effect2 shares Mix_Effect1's pipeline — destroy each
                // distinct pipeline once.
                for (auto& bf : u.blendFunctions) {
                    if (bf.first != MixTypes::Mix_Effect2 && bf.second->function != VK_NULL_HANDLE) {
                        vkDestroyPipeline(u.device, bf.second->function, nullptr);
                    }
                    bf.second->function = VK_NULL_HANDLE;
                }
                for (auto& tr : u.transitions) {
                    if (tr.second->function != VK_NULL_HANDLE) {
                        vkDestroyPipeline(u.device, tr.second->function, nullptr);
                        tr.second->function = VK_NULL_HANDLE;
                    }
                }
                u.destroyBuffer(u.dissolveBuffer);
                if (u.pipelineLayout != VK_NULL_HANDLE) {
                    vkDestroyPipelineLayout(u.device, u.pipelineLayout, nullptr);
                }
                if (u.dsLayout != VK_NULL_HANDLE) {
                    vkDestroyDescriptorSetLayout(u.device, u.dsLayout, nullptr);
                }
                u.destroyBuffer(u.dummyBuffer);
                // Device/instance/allocator are deliberately NOT destroyed:
                // per-model GPU data can legitimately outlive the render
                // context at process exit (matching Metal's no-teardown
                // policy), and the vkDestroyDevice outstanding-object sweep
                // would flag those as false leaks.  In-run validation is
                // unaffected.
            }
        });
    }
}

int VulkanComputeUtilities::gpuCoreCount() {
    ensureInit();
    if (!enabled) {
        return 0;
    }
    long override = envLong("XL_VULKAN_CONCURRENCY", -1);
    if (override >= 0) {
        return (int)std::min(override, (long)256);
    }
    switch (deviceType) {
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
        return 16;
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
        return 8;
    case VK_PHYSICAL_DEVICE_TYPE_CPU:
        // lavapipe executes on CPU threads that would fight the render pool.
        return 2;
    default:
        return 4;
    }
}

void VulkanComputeUtilities::setObjectName(uint64_t handle, VkObjectType type, const std::string& name) {
    if (validation && vkSetDebugUtilsObjectNameEXT != nullptr) {
        VkDebugUtilsObjectNameInfoEXT ni = {};
        ni.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT;
        ni.objectType = type;
        ni.objectHandle = handle;
        ni.pObjectName = name.c_str();
        vkSetDebugUtilsObjectNameEXT(device, &ni);
    }
}

bool VulkanComputeUtilities::createSharedBuffer(VulkanBuffer& b, size_t size, const std::string& name) {
    if (!enabled) {
        return false;
    }
    VkBufferCreateInfo bi = {};
    bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bi.size = size;
    // UNIFORM_BUFFER too, so shared buffers can also back the Shader effect's UBO.
    bi.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo ai = {};
    // HOST_CACHED preference matters: the CPU effect code reads these pixels
    // heavily and uncached write-combined memory makes those reads crawl.
    ai.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    ai.requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    ai.preferredFlags = VK_MEMORY_PROPERTY_HOST_CACHED_BIT;

    VmaAllocationInfo info = {};
    if (vmaCreateBuffer(allocator, &bi, &ai, &b.buffer, &b.allocation, &info) != VK_SUCCESS) {
        statBufAllocFail++;
        spdlog::error("Vulkan compute: shared-buffer alloc failed {} size={} deferred={}MB",
                      name, size, deferredFreeBytes >> 20);
        b = VulkanBuffer();
        return false;
    }
    b.mapped = info.pMappedData;
    b.size = size;
    setObjectName((uint64_t)b.buffer, VK_OBJECT_TYPE_BUFFER, name);
    return true;
}

static void deviceBufferCreateInfo(size_t size, VkBufferCreateInfo& bi, VmaAllocationCreateInfo& ai) {
    bi = {};
    bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bi.size = size;
    // UNIFORM_BUFFER too, so shared buffers can also back the Shader effect's UBO.
    bi.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ai = {};
    ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
}

bool VulkanComputeUtilities::allocDeviceBuffer(VulkanBuffer& b, size_t size, const std::string& name) {
    VkBufferCreateInfo bi;
    VmaAllocationCreateInfo ai;
    deviceBufferCreateInfo(size, bi, ai);

    if (vmaCreateBuffer(allocator, &bi, &ai, &b.buffer, &b.allocation, nullptr) != VK_SUCCESS) {
        b = VulkanBuffer();
        return false;
    }
    b.mapped = nullptr;
    b.size = size;
    setObjectName((uint64_t)b.buffer, VK_OBJECT_TYPE_BUFFER, name);
    return true;
}

bool VulkanComputeUtilities::createDeviceBuffer(VulkanBuffer& b, size_t size, const std::string& name) {
    if (!enabled) {
        return false;
    }
    if (allocDeviceBuffer(b, size, name)) {
        return true;
    }
    statBufAllocFail++;
    spdlog::error("Vulkan compute: device-buffer alloc failed {} size={} deferred={}MB",
                  name, size, deferredFreeBytes >> 20);
    return false;
}

bool VulkanComputeUtilities::deviceHeapHasRoomFor(size_t size) {
    VkBufferCreateInfo bi;
    VmaAllocationCreateInfo ai;
    deviceBufferCreateInfo(size, bi, ai);
    uint32_t typeIndex = 0;
    if (vmaFindMemoryTypeIndexForBufferInfo(allocator, &bi, &ai, &typeIndex) != VK_SUCCESS) {
        return false;
    }
    const VkPhysicalDeviceMemoryProperties* mp = nullptr;
    vmaGetMemoryProperties(allocator, &mp);
    const uint32_t heap = mp->memoryTypes[typeIndex].heapIndex;
    VmaBudget budgets[VK_MAX_MEMORY_HEAPS];
    vmaGetHeapBudgets(allocator, budgets);
    return budgets[heap].usage + size <= budgets[heap].budget / 4 * 3;
}

bool VulkanComputeUtilities::createDeviceBufferOrShared(VulkanBuffer& b, size_t size, const std::string& name) {
    if (!enabled) {
        return false;
    }
    // These buffers give way to every other device allocation: past three
    // quarters of the heap budget they go to host memory, so the pixel copies,
    // rotozoom scratch and Shader targets that have no host fallback (they
    // decline to the CPU path, which renders some effects differently) still
    // find room on a small card.
    if (deviceHeapHasRoomFor(size) && allocDeviceBuffer(b, size, name)) {
        return true;
    }
    uint64_t n = ++statDeviceFallback;
    if ((n & (n - 1)) == 0) { // powers of two, avoid log spam
        spdlog::warn("Vulkan compute: no device-local room for {} size={} deferred={}MB, using host-visible memory (count={})",
                     name, size, deferredFreeBytes >> 20, n);
    }
    return createSharedBuffer(b, size, name);
}

void VulkanComputeUtilities::destroyBuffer(VulkanBuffer& b) {
    // Never free immediately: a buffer retired mid-render may still be read by an
    // in-flight command buffer owned by a *different* VulkanRenderBufferComputeData
    // (the blend reads each input layer's buffers), and this method is also called
    // from within a layer's own idle window.  Freeing here let VMA re-hand the
    // memory to another frame-parallel allocation while the GPU was still using it
    // — a cross-clone use-after-free that non-deterministically corrupted output.
    // Queue instead; drainDeferredFreesIfIdle releases only when the GPU is idle.
    if (b.buffer != VK_NULL_HANDLE) {
        std::lock_guard<std::mutex> lock(deferredFreeMutex);
        deferredFree.push_back(b);
        deferredFreeBytes += b.size;
        uint64_t peak = peakDeferredFreeBytes.load();
        while (deferredFreeBytes > peak && !peakDeferredFreeBytes.compare_exchange_weak(peak, deferredFreeBytes)) {
        }
    }
    b = VulkanBuffer();
    drainDeferredFreesIfIdle();
}

void VulkanComputeUtilities::drainDeferredFreesIfIdle() {
    // Safe only when no command buffer is recording or in flight anywhere; a
    // retired buffer is never bound by a later submission, so once the count is
    // zero nothing on the GPU can reference any queued buffer's memory.
    if (VulkanRenderBufferComputeData::anyCommandBuffersActive()) {
        return;
    }
    std::vector<VulkanBuffer> toFree;
    {
        std::lock_guard<std::mutex> lock(deferredFreeMutex);
        toFree.swap(deferredFree);
        deferredFreeBytes = 0;
    }
    for (VulkanBuffer& b : toFree) {
        if (b.buffer != VK_NULL_HANDLE) {
            vmaDestroyBuffer(allocator, b.buffer, b.allocation);
        }
    }
}

VkPipeline VulkanComputeUtilities::createComputePipeline(const uint32_t* spirv, size_t sizeBytes, const char* name) {
    VkShaderModuleCreateInfo smi = {};
    smi.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    smi.codeSize = sizeBytes;
    smi.pCode = spirv;
    VkShaderModule module = VK_NULL_HANDLE;
    if (vkCreateShaderModule(device, &smi, nullptr, &module) != VK_SUCCESS) {
        spdlog::error("Vulkan compute: failed to create shader module {}", name);
        return VK_NULL_HANDLE;
    }
    VkComputePipelineCreateInfo pi = {};
    pi.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pi.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    pi.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pi.stage.module = module;
    pi.stage.pName = "main";
    pi.layout = pipelineLayout;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkResult res = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pi, nullptr, &pipeline);
    vkDestroyShaderModule(device, module, nullptr);
    if (res != VK_SUCCESS) {
        spdlog::error("Vulkan compute: failed to create pipeline {} ({})", name, (int)res);
        return VK_NULL_HANDLE;
    }
    setObjectName((uint64_t)pipeline, VK_OBJECT_TYPE_PIPELINE, name);
    return pipeline;
}

bool VulkanComputeUtilities::buildPipelines() {
    VkDescriptorSetLayoutBinding bindings[NUM_BINDINGS] = {};
    for (uint32_t i = 0; i < NUM_BINDINGS; i++) {
        bindings[i].binding = i;
        bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo li = {};
    li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    li.bindingCount = NUM_BINDINGS;
    li.pBindings = bindings;
    if (vkCreateDescriptorSetLayout(device, &li, nullptr, &dsLayout) != VK_SUCCESS) {
        return false;
    }
    VkPushConstantRange pcr = {};
    pcr.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pcr.offset = 0;
    pcr.size = PUSH_CONSTANT_SIZE;
    VkPipelineLayoutCreateInfo pli = {};
    pli.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pli.setLayoutCount = 1;
    pli.pSetLayouts = &dsLayout;
    pli.pushConstantRangeCount = 1;
    pli.pPushConstantRanges = &pcr;
    if (vkCreatePipelineLayout(device, &pli, nullptr, &pipelineLayout) != VK_SUCCESS) {
        return false;
    }
    if (!createDeviceBuffer(dummyBuffer, 16, "DummyBinding")) {
        return false;
    }

#define XLVK_PIPELINE(member, header) \
    member = createComputePipeline(header##_spv, sizeof(header##_spv), #header); \
    if (member == VK_NULL_HANDLE) return false;

    XLVK_PIPELINE(tentBlurHFunction, TentBlurH)
    XLVK_PIPELINE(tentBlurVFunction, TentBlurV)
    XLVK_PIPELINE(boxBlurFunction, BoxBlur)
    XLVK_PIPELINE(rotateBlankFunction, RotoZoomBlank)
    XLVK_PIPELINE(xrotateFunction, RotoZoomRotateX)
    XLVK_PIPELINE(xrotateClaimFunction, RotoZoomRotateXClaim)
    XLVK_PIPELINE(yrotateFunction, RotoZoomRotateY)
    XLVK_PIPELINE(yrotateClaimFunction, RotoZoomRotateYClaim)
    XLVK_PIPELINE(zrotateFunction, RotoZoomRotateZ)
    XLVK_PIPELINE(zrotateClaimFunction, RotoZoomRotateZClaim)

    XLVK_PIPELINE(getColorsFunction, GetColorsForNodes)
    XLVK_PIPELINE(putColorsFunction, PutColorsForNodes)
    XLVK_PIPELINE(adjustHSVFunction, AdjustHSV)
    XLVK_PIPELINE(applySparklesFunction, ApplySparkles)
    XLVK_PIPELINE(brightnessContrastFunction, AdjustBrightnessContrast)
    XLVK_PIPELINE(brightnessLevelFunction, AdjustBrightnessLevel)
    XLVK_PIPELINE(firstLayerFadeFunction, FirstLayerFade)
    XLVK_PIPELINE(nonAlphaFadeFunction, NonAlphaFade)

    XLVK_PIPELINE(barsEffectFunction, BarsEffect)
    XLVK_PIPELINE(colorWashEffectFunction, ColorWashEffect)
    XLVK_PIPELINE(shockwaveEffectFunction, ShockwaveEffect)
    XLVK_PIPELINE(fanEffectFunction, FanEffect)
    XLVK_PIPELINE(spiralsEffectFunction, SpiralsEffect)
    XLVK_PIPELINE(galaxyEffectFunction, GalaxyEffect)
    XLVK_PIPELINE(circlesEffectFunction, CirclesEffect)
    XLVK_PIPELINE(plasmaEffectFunction, PlasmaEffect)
    XLVK_PIPELINE(butterflyEffectFunction, ButterflyEffect)
    XLVK_PIPELINE(pinwheelEffectFunction, PinwheelEffect)
    XLVK_PIPELINE(kaleidoscopeEffectFunction, KaleidoscopeEffect)
    XLVK_PIPELINE(warpEffectFunction, WarpEffect)
    XLVK_PIPELINE(treeEffectFunction, TreeEffect)
    XLVK_PIPELINE(shimmerEffectFunction, ShimmerEffect)
    XLVK_PIPELINE(candleEffectFunction, CandleEffect)
    XLVK_PIPELINE(waveEffectFunction, WaveEffect)
    XLVK_PIPELINE(garlandsEffectFunction, GarlandsEffect)
    XLVK_PIPELINE(fillEffectFunction, FillEffect)
    XLVK_PIPELINE(meteorsEffectFunction, MeteorsEffect)
    XLVK_PIPELINE(meteorsRadialScatterFunction, MeteorsRadialScatter)
    XLVK_PIPELINE(meteorsRadialResolveFunction, MeteorsRadialResolve)
    XLVK_PIPELINE(twinkleEffectFunction, TwinkleEffect)
    XLVK_PIPELINE(lifeEffectFunction, LifeEffect)
    XLVK_PIPELINE(fireAdvanceEffectFunction, FireAdvanceEffect)
    XLVK_PIPELINE(fireDrawEffectFunction, FireDrawEffect)

#define XLVK_BLEND(mix, header, ...) \
    { \
        VkPipeline p = createComputePipeline(header##_spv, sizeof(header##_spv), #header); \
        if (p == VK_NULL_HANDLE) return false; \
        blendFunctions[MixTypes::mix] = new BlendFunctionInfo(p, #header, ##__VA_ARGS__); \
    }

    XLVK_BLEND(Mix_Normal, Blend_Normal)
    XLVK_BLEND(Mix_Effect1, Blend_Effect1_2)
    // Effect1 and Effect2 share the kernel; mixTypeData selects the direction
    blendFunctions[MixTypes::Mix_Effect2] = new BlendFunctionInfo(blendFunctions[MixTypes::Mix_Effect1]->function, "Blend_Effect1_2", 1);
    XLVK_BLEND(Mix_Mask1, Blend_Mask1)
    XLVK_BLEND(Mix_Mask2, Blend_Mask2)
    XLVK_BLEND(Mix_Unmask1, Blend_Unmask1)
    XLVK_BLEND(Mix_Unmask2, Blend_Unmask2)
    XLVK_BLEND(Mix_TrueUnmask1, Blend_TrueUnmask1)
    XLVK_BLEND(Mix_TrueUnmask2, Blend_TrueUnmask2)
    XLVK_BLEND(Mix_Shadow_1on2, Blend_Shadow_1on2)
    XLVK_BLEND(Mix_Shadow_2on1, Blend_Shadow_2on1)
    XLVK_BLEND(Mix_Layered, Blend_Layered)
    XLVK_BLEND(Mix_Average, Blend_Averaged)
    XLVK_BLEND(Mix_1_reveals_2, Blend_Reveal12)
    XLVK_BLEND(Mix_2_reveals_1, Blend_Reveal21)
    XLVK_BLEND(Mix_Additive, Blend_Additive)
    XLVK_BLEND(Mix_Additive_Normalized, Blend_AdditiveNormalized)
    XLVK_BLEND(Mix_Subtractive, Blend_Subtractive)
    XLVK_BLEND(Mix_Max, Blend_Max)
    XLVK_BLEND(Mix_Min, Blend_Min)
    XLVK_BLEND(Mix_AsBrightness, Blend_AsBrightness)
    XLVK_BLEND(Mix_Highlight, Blend_Highlight)
    XLVK_BLEND(Mix_Highlight_Vibrant, Blend_HighlightVibrant)
    XLVK_BLEND(Mix_BottomTop, Blend_BottomTop, 0, true)
    XLVK_BLEND(Mix_LeftRight, Blend_LeftRight, 0, true)
#undef XLVK_BLEND

    transitions[""] = new TransitionInfo(0);
    transitions["None"] = new TransitionInfo(0);
    transitions["Fade"] = new TransitionInfo(0);

#define XLVK_TRANSITION(name, header, type, ...) \
    { \
        VkPipeline p = createComputePipeline(header##_spv, sizeof(header##_spv), #header); \
        if (p == VK_NULL_HANDLE) return false; \
        transitions[name] = new TransitionInfo(p, type, ##__VA_ARGS__); \
    }

    XLVK_TRANSITION("Wipe", Transition_wipe, 1)
    XLVK_TRANSITION("Clock", Transition_clock, 1)
    XLVK_TRANSITION("From Middle", Transition_fromMiddle, 1)
    XLVK_TRANSITION("Circle Explode", Transition_circleExplode, 1)
    XLVK_TRANSITION("Square Explode", Transition_squareExplode, 1)
    XLVK_TRANSITION("Blend", Transition_blend, 1)
    XLVK_TRANSITION("Slide Checks", Transition_slideChecks, 1)
    XLVK_TRANSITION("Slide Bars", Transition_slideBars, 1)
    XLVK_TRANSITION("Blinds", Transition_blinds, 1)

    XLVK_TRANSITION("Shatter", Transition_shatter, 2, true)
    XLVK_TRANSITION("Star", Transition_star, 2)
    XLVK_TRANSITION("Pinwheel", Transition_pinwheel, 2, true)
    XLVK_TRANSITION("Bow Tie", Transition_bowTie, 2)
    XLVK_TRANSITION("Blobs", Transition_blobs, 2)
    XLVK_TRANSITION("Fold", Transition_fold, 2)
    XLVK_TRANSITION("Zoom", Transition_zoom, 2)
    XLVK_TRANSITION("Circular Swirl", Transition_circularSwirl, 2, true)
    XLVK_TRANSITION("Doorway", Transition_doorway, 2)
    XLVK_TRANSITION("Swap", Transition_swap, 2)
    XLVK_TRANSITION("Circles", Transition_circles, 2, true)
    XLVK_TRANSITION("Dissolve", Transition_dissolve, 3, true)
#undef XLVK_TRANSITION
#undef XLVK_PIPELINE

    int bufferSize = DissolvePatternWidth * DissolvePatternHeight;
    if (!createSharedBuffer(dissolveBuffer, bufferSize, "DissolveTransitonPattern")) {
        return false;
    }
    memcpy(dissolveBuffer.mapped, DissolveTransitonPattern, bufferSize);
    return true;
}

void VulkanComputeUtilities::computeBarrier(VkCommandBuffer cb) {
    VkMemoryBarrier mb = {};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT |
                       VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cb,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 1, &mb, 0, nullptr, 0, nullptr);
}

void VulkanComputeUtilities::hostReadBarrier(VkCommandBuffer cb) {
    VkMemoryBarrier mb = {};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                         0, 1, &mb, 0, nullptr, 0, nullptr);
}

// ---------------------------------------------------------------------------
// VulkanPixelBufferComputeData

VulkanPixelBufferComputeData::VulkanPixelBufferComputeData() {
}
VulkanPixelBufferComputeData::~VulkanPixelBufferComputeData() {
    VulkanComputeUtilities::INSTANCE.destroyBuffer(sparkleBuffer);
    VulkanComputeUtilities::INSTANCE.destroyBuffer(tmpBufferBlend);
    VulkanComputeUtilities::INSTANCE.destroyBuffer(blendReadback);
}

bool VulkanPixelBufferComputeData::doTransitions(PixelBufferClass* pixelBuffer, int layer, RenderBuffer* prevRB) {
    VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
    PixelBufferClass::LayerInfo* li = pixelBuffer->layers[layer];
    int ms = li->BufferHt * li->BufferWi;
    if (ms < (int)u.bufferSizeThreshold) {
        li->maskSize = 0; // start with empty mask
        return false;
    }
    if (li->inMaskFactor < 1.0 || li->outMaskFactor < 1.0) {
        VulkanRenderBufferComputeData* bd = VulkanRenderBufferComputeData::getVulkanRenderBufferComputeData(&li->buffer);
        if (!bd) {
            li->maskSize = 0;
            return false;
        }
        if (ms > li->maskMaxSize) {
            bd->retireBuffer(bd->maskBuffer);
            li->maskMaxSize = ms;
            // round up: the kernels write the byte mask through 32-bit words
            if (!u.createSharedBuffer(bd->maskBuffer, ((size_t)ms + 3) & ~(size_t)3,
                                      li->buffer.GetModelName() + "MaskBuffer-" + std::to_string(layer))) {
                li->maskMaxSize = 0;
                li->maskSize = 0;
                return false;
            }
            li->mask = static_cast<uint8_t*>(bd->maskBuffer.mapped);
        }
    }
    li->maskSize = 0; // start with empty mask

    const auto& tiIn = u.transitions.find(li->inTransitionType);
    if (tiIn == u.transitions.end()) {
        return false;
    }
    const auto& tiOut = u.transitions.find(li->outTransitionType);
    if (tiOut == u.transitions.end()) {
        return false;
    }

    TransitionData data;
    data.width = li->BufferWi;
    data.height = li->BufferHt;
    data.hasPrev = prevRB != nullptr ? 1 : 0;
    data.pWidth = 0;
    data.pHeight = 0;
    if (prevRB) {
        data.pWidth = prevRB->BufferWi;
        data.pHeight = prevRB->BufferHt;
    }
    if (li->inMaskFactor < 1.0) {
        data.progress = li->inMaskFactor;
        data.adjust = li->inTransitionAdjust;
        data.reverse = li->inTransitionReverse ? 1 : 0;
        data.isOut = 0;
        if (li->InTransitionAdjustValueCurve.IsActive()) {
            data.adjust = li->InTransitionAdjustValueCurve.GetOutputValueAt(li->inMaskFactor, li->buffer.GetStartTimeMS(), li->buffer.GetEndTimeMS());
        }
        if (tiIn->second->reversed) {
            data.progress = 1.0f - li->inMaskFactor;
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
            if (!doTransition(tiIn->second->function, data, &li->buffer, u.dissolveBuffer.buffer)) {
                return false;
            }
        }
    }
    if (li->outMaskFactor < 1.0) {
        data.progress = li->outMaskFactor;
        data.adjust = li->outTransitionAdjust;
        data.reverse = li->outTransitionReverse ? 1 : 0;
        data.isOut = 1;
        if (li->OutTransitionAdjustValueCurve.IsActive()) {
            data.adjust = li->OutTransitionAdjustValueCurve.GetOutputValueAt(li->outMaskFactor, li->buffer.GetStartTimeMS(), li->buffer.GetEndTimeMS());
        }
        if (tiOut->second->reversed) {
            data.progress = 1.0f - li->outMaskFactor;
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
            if (!doTransition(tiOut->second->function, data, &li->buffer, u.dissolveBuffer.buffer)) {
                return false;
            }
        }
    }
    u.statTransition++;
    return true;
}

bool VulkanPixelBufferComputeData::doMap(VkPipeline f, TransitionData& data, RenderBuffer* buffer) {
    VulkanRenderBufferComputeData* bd = VulkanRenderBufferComputeData::getVulkanRenderBufferComputeData(buffer);
    if (!bd->maskBuffer) {
        return false;
    }
    VkCommandBuffer cb = bd->getCommandBuffer("-Map");
    if (cb == VK_NULL_HANDLE) {
        return false;
    }
    VulkanComputeUtilities::computeBarrier(cb);
    return bd->encodeDispatch(cb, f, "Map", &data, sizeof(data),
                              { bd->maskBuffer.buffer }, data.width, data.height);
}

bool VulkanPixelBufferComputeData::doTransition(VkPipeline f, TransitionData& data, RenderBuffer* buffer, RenderBuffer* prevRB) {
    VkBuffer bufferPrev = VK_NULL_HANDLE;
    if (prevRB) {
        VulkanRenderBufferComputeData* prevCD = VulkanRenderBufferComputeData::getVulkanRenderBufferComputeData(prevRB);
        if (prevCD) {
            // prevRB was written by its own (already-committed) command buffer.
            // Vulkan does not serialize cross-command-buffer execution the way
            // Metal does, so fence-wait it before this transition reads it.
            prevCD->waitForCompletion();
            bufferPrev = prevCD->getPixelBuffer().buffer;
        }
        if (bufferPrev == VK_NULL_HANDLE) {
            return false;
        }
    }
    return doTransition(f, data, buffer, bufferPrev);
}

bool VulkanPixelBufferComputeData::doTransition(VkPipeline f, TransitionData& data, RenderBuffer* buffer, VkBuffer prev) {
    VulkanRenderBufferComputeData* bd = VulkanRenderBufferComputeData::getVulkanRenderBufferComputeData(buffer);
    // Buffers before command buffer — see blur() for why the order matters.
    VulkanBuffer& bufferResult = bd->getPixelBuffer();
    VulkanBuffer& bufferCopy = bd->getPixelBufferCopy();
    if (!bufferResult || !bufferCopy) {
        return false;
    }
    if (prev == VK_NULL_HANDLE) {
        prev = bufferCopy.buffer;
    }
    VkCommandBuffer cb = bd->getCommandBuffer("-Transition");
    if (cb == VK_NULL_HANDLE) {
        return false;
    }
    VulkanComputeUtilities::computeBarrier(cb);
    VkBufferCopy region = { 0, 0, (VkDeviceSize)(data.width * data.height * 4) };
    vkCmdCopyBuffer(cb, bufferResult.buffer, bufferCopy.buffer, 1, &region);
    VulkanComputeUtilities::computeBarrier(cb);
    return bd->encodeDispatch(cb, f, "Transition", &data, sizeof(data),
                              { bufferResult.buffer, bufferCopy.buffer, prev }, data.width, data.height);
}

void VulkanPixelBufferComputeData::fillLayerBlendingData(LayerBlendingData& data, PixelBufferClass::LayerInfo* layer) {
    data.nodeCount = layer->buffer.GetNodeCount();
    data.bufferHi = layer->buffer.BufferHt;
    data.bufferWi = layer->buffer.BufferWi;
    data.useMask = layer->maskSize > 0 ? 1 : 0;
    data.hueAdjust = layer->outputHueAdjust;
    data.valueAdjust = layer->outputValueAdjust;
    data.saturationAdjust = layer->outputSaturationAdjust;
    data.outputSparkleCount = layer->outputSparkleCount;
    data.contrast = layer->contrast;
    data.brightness = layer->outputBrightnessAdjust;
    data.isChromaKey = layer->isChromaKey ? 1 : 0;
    data.chromaSensitivity = layer->chromaSensitivity;
    data.chromaColor = toUchar4(layer->chromaKeyColour);
    data.effectMixThreshold = layer->outputEffectMixThreshold;
    data.effectMixVaries = layer->effectMixVaries ? 1 : 0;
    data.brightnessLevel = layer->brightnessLevel ? 1 : 0;
    data.mixTypeData = 0;
    data.fadeFactor = layer->fadeFactor;
    data.sparkleColor = toUchar4(layer->sparklesColour);
    // Every field must be set: the whole struct is uploaded to the GPU, and an
    // unset field is stack garbage. sparkleFrame is the only field not otherwise
    // assigned here (the sparkle dispatch overrides it when sparkles are active).
    data.sparkleFrame = 0;
}

bool VulkanPixelBufferComputeData::doBlendLayers(PixelBufferClass* pixelBuffer, int effectPeriod, const std::vector<bool>& validLayers, int saveLayer, bool saveToPixels) {
    VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
    if (pixelBuffer->layers[saveLayer]->buffer.GetNodeCount() < (int)u.bufferSizeThreshold) {
        // Few nodes: normally CPU-blend, but if a MAJORITY of the layers already
        // have un-waited GPU work queued (their effects rendered on the GPU), a
        // CPU blend must waitForCompletion on each anyway -- so append the blend
        // to the GPU instead (no upload, skip the sync).  On a discrete GPU that
        // majority is the break-even; on unified/mapped memory it is ~neutral.
        // Mirrors MetalPixelBufferComputeData::doBlendLayers.
        int gpuLayers = 0, totLayers = 0;
        for (int l = (int)validLayers.size() - 1; l >= 0; --l) {
            if (validLayers[l]) {
                ++totLayers;
                VulkanRenderBufferComputeData* cd = VulkanRenderBufferComputeData::getVulkanRenderBufferComputeData(&pixelBuffer->layers[l]->buffer);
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
            if (u.blendFunctions.find(pixelBuffer->layers[l]->mixType) == u.blendFunctions.end()) {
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
        if (sparkleBuffer && sparkleBufferCount < pixelBuffer->sparklesVector.size()) {
            u.destroyBuffer(sparkleBuffer);
        }
        if (!sparkleBuffer) {
            // round up to a whole number of words: the kernel reads uint16
            // pairs through 32-bit words
            size_t len = ((pixelBuffer->sparklesVector.size() * sizeof(uint16_t)) + 3) & ~(size_t)3;
            if (!u.createSharedBuffer(sparkleBuffer, len, pixelBuffer->GetModelName() + "SparkleBuffer")) {
                return false;
            }
            memcpy(sparkleBuffer.mapped, &pixelBuffer->sparklesVector[0], pixelBuffer->sparklesVector.size() * sizeof(uint16_t));
            sparkleBufferCount = pixelBuffer->sparklesVector.size();
            pixelBuffer->sparkles = static_cast<uint16_t*>(sparkleBuffer.mapped);
        }
    }
    if (!tmpBufferBlend) {
        size_t len = pixelBuffer->layers[saveLayer]->buffer.GetNodeCount() * sizeof(uint32_t);
        // No blend has completed on this pixel buffer yet, so nothing (no
        // deferred node colours) points into an older readback buffer.
        u.destroyBuffer(blendReadback);
        if (!u.createSharedBuffer(blendReadback, len, pixelBuffer->GetModelName() + "-BlendReadback")) {
            return false;
        }
        memset(blendReadback.mapped, 0, len);
        if (!u.createDeviceBufferOrShared(tmpBufferBlend, len, pixelBuffer->GetModelName() + "-BlendBuffer")) {
            u.destroyBuffer(blendReadback);
            return false;
        }
        // Must start zeroed, matching the CPU path's std::vector scratch.  A
        // blend with NO valid input layers (a canvas layer whose below-layers
        // are all empty) encodes no dispatch that writes this buffer yet still
        // publishes it — PutColors scatters it into the save layer's pixels and
        // the completion loop copies it into the nodes.  Freshly created VMA
        // memory is arbitrary (often a recycled GPU buffer's old contents), so
        // without this the canvas base was whatever memory happened to hold —
        // different every run.  The fill is recorded into the next blend.
        blendAccumNeedsZero = true;
    }
    VulkanRenderBufferComputeData* slRMRB = VulkanRenderBufferComputeData::getVulkanRenderBufferComputeData(&pixelBuffer->layers[saveLayer]->buffer);
    if (!slRMRB) {
        return false;
    }
    if (slRMRB->isCommitted()) {
        slRMRB->waitForCompletion();
    }

    // Acquire every buffer needed BEFORE the command buffer (grow paths can
    // reset it — see blur()).
    struct LayerBits {
        PixelBufferClass::LayerInfo* layer;
        VulkanRenderBufferComputeData* cd;
        VkBuffer blend;
        VkBuffer pixels;
        VkBuffer indexes;
        VkBuffer mask;
    };
    std::vector<LayerBits> bits;
    for (int l = validLayers.size() - 1; l >= 0; --l) {
        if (!validLayers[l]) {
            continue;
        }
        auto layer = pixelBuffer->layers[l];
        VulkanRenderBufferComputeData* layerCD = VulkanRenderBufferComputeData::getVulkanRenderBufferComputeData(&layer->buffer);
        if (!layerCD) {
            return false;
        }
        VulkanBuffer& blendBuf = layerCD->getBlendBuffer();
        VulkanBuffer& pixels = layerCD->getPixelBuffer();
        VulkanBuffer& indexes = layerCD->getIndexBuffer();
        if (!blendBuf || !pixels || !indexes) {
            return false;
        }
        VkBuffer mask = VK_NULL_HANDLE;
        if (layer->maskSize > 0) {
            // Match the Metal backend (LayerBlendingFunctions blend loop): when a
            // GPU transition built the mask it lives in this layer's GPU
            // maskBuffer and layer->mask aliases its mapped pointer — bind that
            // buffer directly and let the GPU order it, exactly as the pixel and
            // index buffers below are bound directly.  maskBuffer was written by
            // a dispatch in the layer's own command buffer: for input layers the
            // waitForRenderCompletion loop before commit() fences it (same as the
            // pixel read), and for the save layer the -Map write and this
            // GetColors read share one command buffer ordered by the computeBarrier
            // before GetColors.  Only the CPU-fallback transition path (small /
            // sub-threshold transitions build the mask in maskVector) needs a copy.
            //
            // The Vulkan port originally memcpy'd the mask unconditionally, which
            // for GPU-built masks read the maskBuffer on the CPU while its writing
            // dispatch was still in flight — a nondeterministic mask (the wipe edge
            // landed a row or two off).  Host buffer hashing missed it (the GPU
            // eventually settled the correct mask) and Vulkan sync validation does
            // not model a host read of mapped memory.
            if (layerCD->maskBuffer && layer->mask == static_cast<uint8_t*>(layerCD->maskBuffer.mapped)) {
                mask = layerCD->maskBuffer.buffer;
            } else {
                VulkanBuffer& mu = layerCD->cpuMaskUpload;
                size_t len = ((size_t)layer->maskSize + 3) & ~(size_t)3;
                if (mu.size < len) {
                    u.destroyBuffer(layerCD->cpuMaskUpload);
                    if (!u.createSharedBuffer(layerCD->cpuMaskUpload, len, pixelBuffer->GetModelName() + "-CPUMaskUpload")) {
                        return false;
                    }
                }
                memcpy(layerCD->cpuMaskUpload.mapped, layer->mask, layer->maskSize);
                mask = layerCD->cpuMaskUpload.buffer;
            }
        }
        bits.push_back({ layer, layerCD, blendBuf.buffer, pixels.buffer, indexes.buffer, mask });
    }

    // The saveToPixels PutColors pass needs the save layer's owner, pixel and
    // index buffers.  Acquire them BEFORE the command buffer: getOwnerBuffer()
    // and getPixelBuffer() have grow paths that call waitForCompletion(), which
    // would reset the blend command buffer mid-encode (only reachable via
    // canvas mode's nested saveToPixels blend, where the save layer may not be
    // among the blended input layers gathered above).
    VkBuffer saveOwner = VK_NULL_HANDLE;
    VkBuffer savePixels = VK_NULL_HANDLE;
    VkBuffer saveIndexes = VK_NULL_HANDLE;
    if (saveToPixels) {
        VulkanBuffer& o = slRMRB->getOwnerBuffer();
        VulkanBuffer& p = slRMRB->getPixelBuffer();
        VulkanBuffer& ix = slRMRB->getIndexBuffer();
        if (!o || !p || !ix) {
            return false;
        }
        saveOwner = o.buffer;
        savePixels = p.buffer;
        saveIndexes = ix.buffer;
    }

    // The save layer's own effect may have left its command buffer open for
    // the blend to append to.  Only a buffer begun here can be dropped when
    // encoding fails; an inherited one keeps the effect's work, and the blend
    // commands already in it only write blend scratch.
    const bool cbInherited = slRMRB->hasOpenCommandBuffer();
    VkCommandBuffer cb = slRMRB->getCommandBuffer("-Blend");
    if (cb == VK_NULL_HANDLE) {
        return false;
    }
    auto encodeFailed = [&]() {
        if (!cbInherited) {
            slRMRB->abortCommandBuffer();
        }
        return false;
    };

    // Bring the device copies of any rebuilt index/owner tables up to date and
    // zero a new accumulator, ahead of every dispatch that reads them.  The
    // leading barrier orders these writes after anything already recorded in
    // this command buffer; the barrier in front of each dispatch below orders
    // the dispatch after them.
    std::vector<std::pair<VulkanRenderBufferComputeData*, bool>> uploads;
    for (auto& lb : bits) {
        uploads.push_back({ lb.cd, saveToPixels && lb.cd == slRMRB });
    }
    if (saveToPixels && std::find_if(uploads.begin(), uploads.end(), [slRMRB](const auto& up) { return up.first == slRMRB; }) == uploads.end()) {
        uploads.push_back({ slRMRB, true });
    }
    bool barrierDone = false;
    auto leadingBarrier = [&]() {
        if (!barrierDone) {
            VulkanComputeUtilities::computeBarrier(cb);
            barrierDone = true;
        }
    };
    for (auto& up : uploads) {
        if (up.first->needsTableUploads(up.second)) {
            leadingBarrier();
            up.first->recordTableUploads(cb, up.second);
        }
    }
    const bool zeroAccum = blendAccumNeedsZero;
    if (zeroAccum) {
        leadingBarrier();
        vkCmdFillBuffer(cb, tmpBufferBlend.buffer, 0, VK_WHOLE_SIZE, 0);
    }

    static const bool noGpuSparkles = (getenv("XL_NO_GPU_SPARKLES") != nullptr);

    // first load the pixel data into the buffers for blending on each layer
    for (auto& lb : bits) {
        auto layer = lb.layer;
        LayerBlendingData data;
        fillLayerBlendingData(data, layer);

        // first, we grab the color for the node from the buffer for the layer
        VulkanComputeUtilities::computeBarrier(cb);
        if (!slRMRB->encodeDispatch(cb, u.getColorsFunction, "GetColors", &data, sizeof(data),
                                    { lb.blend, lb.pixels, lb.mask, lb.indexes }, data.nodeCount, 0)) {
            return encodeFailed();
        }
        if (layer->needsHSVAdjust) {
            VulkanComputeUtilities::computeBarrier(cb);
            if (!slRMRB->encodeDispatch(cb, u.adjustHSVFunction, "AdjustHSV", &data, sizeof(data),
                                        { lb.blend }, data.nodeCount, 0)) {
                return encodeFailed();
            }
        }
        if (!noGpuSparkles &&
            (layer->use_music_sparkle_count ||
             layer->sparkle_count > 0 ||
             layer->outputSparkleCount > 0)) {
            data.sparkleFrame = effectPeriod - layer->buffer.curEffStartPer;
            VulkanComputeUtilities::computeBarrier(cb);
            if (!slRMRB->encodeDispatch(cb, u.applySparklesFunction, "ApplySparkles", &data, sizeof(data),
                                        { lb.blend, sparkleBuffer.buffer }, data.nodeCount, 0)) {
                return encodeFailed();
            }
        }
        if (layer->contrast != 0 || layer->outputBrightnessAdjust != 100) {
            VulkanComputeUtilities::computeBarrier(cb);
            if (!slRMRB->encodeDispatch(cb, u.brightnessContrastFunction, "ApplyBrightnessContrast", &data, sizeof(data),
                                        { lb.blend }, data.nodeCount, 0)) {
                return encodeFailed();
            }
        }
        if (layer->brightnessLevel) {
            VulkanComputeUtilities::computeBarrier(cb);
            if (!slRMRB->encodeDispatch(cb, u.brightnessLevelFunction, "ApplyBrightnessLevel", &data, sizeof(data),
                                        { lb.blend }, data.nodeCount, 0)) {
                return encodeFailed();
            }
        }
    }

    // now all the pixels are loaded and adjusted, now start the blending
    bool first = true;
    for (auto& lb : bits) {
        auto layer = lb.layer;
        LayerBlendingData data;
        fillLayerBlendingData(data, layer);

        if (first) {
            first = false;
            VulkanComputeUtilities::computeBarrier(cb);
            if (!slRMRB->encodeDispatch(cb, u.firstLayerFadeFunction, "ApplyFadeBottomLayer", &data, sizeof(data),
                                        { tmpBufferBlend.buffer, lb.blend }, data.nodeCount, 0)) {
                return encodeFailed();
            }
        } else {
            // Average applies the fade itself, as the layer's weight in the mix
            if (!layer->buffer.allowAlpha && layer->fadeFactor != 1.0 && layer->mixType != MixTypes::Mix_Average) {
                // need to fade the first here as we're not mixing anything
                VulkanComputeUtilities::computeBarrier(cb);
                if (!slRMRB->encodeDispatch(cb, u.nonAlphaFadeFunction, "ApplyNonAlphaFade", &data, sizeof(data),
                                            { lb.blend }, data.nodeCount, 0)) {
                    return encodeFailed();
                }
            }
            if (layer->mixType == MixTypes::Mix_Average && layer->buffer.allowAlpha) {
                // Average does not fade a layer drawn with its own alpha channel
                data.fadeFactor = 1.0;
            }
            auto& f = u.blendFunctions[layer->mixType];
            data.mixTypeData = f->mixTypeData;
            VulkanComputeUtilities::computeBarrier(cb);
            if (!slRMRB->encodeDispatch(cb, f->function, f->name.c_str(), &data, sizeof(data),
                                        { tmpBufferBlend.buffer, lb.blend, f->needIndexes ? lb.indexes : VK_NULL_HANDLE },
                                        data.nodeCount, 0)) {
                return encodeFailed();
            }
        }
    }
    if (saveToPixels) {
        auto layer = pixelBuffer->layers[saveLayer];
        LayerBlendingData data;
        fillLayerBlendingData(data, layer);
        data.useMask = 0;

        // All save-layer buffers were pre-acquired above (no grow resets cb).
        VulkanComputeUtilities::computeBarrier(cb);
        if (!slRMRB->encodeDispatch(cb, u.putColorsFunction, "PutColors", &data, sizeof(data),
                                    { savePixels, tmpBufferBlend.buffer, VK_NULL_HANDLE,
                                      saveIndexes, saveOwner },
                                    data.nodeCount, 0)) {
            return encodeFailed();
        }
    }
    // The blend ends with the accumulator copied to the host, for the node
    // SetColor loop or DeferNodeColors below.  A canvas pre-load of a layer
    // other than 0 reads only the pixels PutColors wrote, so it skips the copy;
    // blendReadback is still refreshed by every blend whose result is read.
    const bool readback = !(saveToPixels && saveLayer != 0);
    if (readback) {
        VulkanComputeUtilities::computeBarrier(cb);
        VkBufferCopy readbackRegion = { 0, 0, (VkDeviceSize)std::min(tmpBufferBlend.size, blendReadback.size) };
        vkCmdCopyBuffer(cb, tmpBufferBlend.buffer, blendReadback.buffer, 1, &readbackRegion);
    }
    // The blend command buffer (slRMRB) reads every input layer's pixel
    // buffer, which was written by that layer's own separate command buffer.
    // Metal serializes command-buffer execution in commit order, so the
    // already-committed layer work is guaranteed to finish first; Vulkan gives
    // no such ordering guarantee, so we must fence-wait the input layers
    // BEFORE submitting the blend, not after.
    for (int ii = (pixelBuffer->numLayers - 1); ii >= 0; --ii) {
        if (!validLayers[ii]) {
            continue;
        }
        if (ii != saveLayer) {
            GPURenderUtils::waitForRenderCompletion(&pixelBuffer->layers[ii]->buffer);
        }
    }
    // A failed submit drops the command buffer, and a lost device never
    // finishes it: either way the readback buffer does not hold this blend and
    // the table copies and the accumulator fill are still owed.  Let the CPU
    // blend this frame.
    if (!slRMRB->waitForCompletion()) {
        return false;
    }
    for (auto& up : uploads) {
        up.first->tableUploadsDone(up.second);
    }
    if (zeroAccum) {
        blendAccumNeedsZero = false;
    }
    u.statBlend++;

    // XL_BLENDSUM=1: dump per-layer node-color and final blend checksums to
    // stderr so two runs can be diffed to the first divergent blend stage.
    // Any other value filters to that model name only (keeps the stderr volume
    // and timing perturbation off every other row).
    static const char* blendSumEnv = getenv("XL_BLENDSUM");
    static const bool blendSum = (blendSumEnv != nullptr);
    // Prefix match so "Model" also covers "Model/Submodel" rows.
    if (blendSum && (blendSumEnv[0] == '1' && blendSumEnv[1] == '\0' ? true : pixelBuffer->GetModelName().rfind(blendSumEnv, 0) == 0)) {
        auto fnv = [](const uint8_t* d, size_t n) {
            uint64_t h = 1469598103934665603ULL;
            for (size_t i = 0; i < n; i++) {
                h ^= d[i];
                h *= 1099511628211ULL;
            }
            return h;
        };
        // The layer scratch is device-local, so it is copied out by a command
        // buffer of its own once the blend has completed: the blend records the
        // same commands with or without XL_BLENDSUM.
        std::vector<size_t> offsets;
        size_t total = 0;
        for (auto& lb : bits) {
            offsets.push_back(total);
            total += (size_t)lb.layer->buffer.GetNodeCount() * 4;
        }
        // Without a readback the final blend is copied out here as well.
        const size_t finalSize = (size_t)pixelBuffer->layers[saveLayer]->buffer.GetNodeCount() * 4;
        const size_t finalOffset = total;
        if (!readback) {
            total += finalSize;
        }
        VulkanBuffer staging;
        bool copied = false;
        if (total > 0 && u.createSharedBuffer(staging, total, pixelBuffer->GetModelName() + "-BlendSumStaging")) {
            VkCommandBuffer scb = slRMRB->getCommandBuffer("-BlendSum");
            if (scb != VK_NULL_HANDLE) {
                // The fence wait gives no device-side visibility of the blend's
                // shader writes to a later submission's transfer reads.
                VulkanComputeUtilities::computeBarrier(scb);
                for (size_t i = 0; i < bits.size(); i++) {
                    VkBufferCopy r = { 0, (VkDeviceSize)offsets[i], (VkDeviceSize)bits[i].layer->buffer.GetNodeCount() * 4 };
                    if (r.size > 0) {
                        vkCmdCopyBuffer(scb, bits[i].blend, staging.buffer, 1, &r);
                    }
                }
                if (!readback && finalSize > 0) {
                    VkBufferCopy r = { 0, (VkDeviceSize)finalOffset, (VkDeviceSize)std::min(finalSize, tmpBufferBlend.size) };
                    vkCmdCopyBuffer(scb, tmpBufferBlend.buffer, staging.buffer, 1, &r);
                }
                copied = slRMRB->waitForCompletion();
            }
        }
        for (size_t i = 0; i < bits.size(); i++) {
            int l = 0;
            for (int ii = 0; ii < (int)pixelBuffer->layers.size(); ii++) {
                if (pixelBuffer->layers[ii] == bits[i].layer) {
                    l = ii;
                }
            }
            if (copied) {
                fprintf(stderr, "BSUM f=%d m=%s l=%d h=%016llx\n", effectPeriod, pixelBuffer->GetModelName().c_str(), l,
                        (unsigned long long)fnv(static_cast<const uint8_t*>(staging.mapped) + offsets[i], (size_t)bits[i].layer->buffer.GetNodeCount() * 4));
            } else {
                fprintf(stderr, "BSUM f=%d m=%s l=%d h=unavailable\n", effectPeriod, pixelBuffer->GetModelName().c_str(), l);
            }
        }
        if (readback) {
            fprintf(stderr, "BSUM f=%d m=%s l=FINAL h=%016llx\n", effectPeriod, pixelBuffer->GetModelName().c_str(),
                    (unsigned long long)fnv((const uint8_t*)blendReadback.mapped, finalSize));
        } else if (copied) {
            fprintf(stderr, "BSUM f=%d m=%s l=FINAL h=%016llx\n", effectPeriod, pixelBuffer->GetModelName().c_str(),
                    (unsigned long long)fnv(static_cast<const uint8_t*>(staging.mapped) + finalOffset, std::min(finalSize, tmpBufferBlend.size)));
        } else {
            fprintf(stderr, "BSUM f=%d m=%s l=FINAL h=unavailable\n", effectPeriod, pixelBuffer->GetModelName().c_str());
        }
        u.destroyBuffer(staging);
    }

    xlColor* colors = (xlColor*)(blendReadback.mapped);
    int nc = pixelBuffer->layers[saveLayer]->buffer.GetNodeCount();
    auto& nodes = pixelBuffer->layers[saveLayer]->buffer.Nodes;
    // Output map: hand the final colours to GetColors instead of copying them
    // through the node objects (see PixelBufferClass::DeferNodeColors).
    if (saveLayer == 0 && !saveToPixels && pixelBuffer->DeferNodeColors(colors, (size_t)nc)) {
        return true;
    }
    // A canvas pre-load of a layer other than 0 only needs the pixels written
    // above; nothing reads that layer's node colours (see RenderBuffer::Nodes).
    if (!readback) {
        return true;
    }
    // Deliberately serial - see the Metal path: SetColor is a few byte writes,
    // so a parallel_for costs more in pool dispatch than the copy itself.
    for (int x = 0; x < nc; ++x) {
        nodes[x]->SetColor(colors[x]);
    }
    return true;
}

// ---------------------------------------------------------------------------
// VulkanRenderBufferComputeData

std::atomic<uint32_t> VulkanRenderBufferComputeData::commandBufferCount(0);
#define MAX_COMMANDBUFFER_COUNT 256

VulkanRenderBufferComputeData::VulkanRenderBufferComputeData(RenderBuffer* rb, VulkanPixelBufferComputeData* pbd, int l) :
    pixelBufferData(pbd), renderBuffer(rb), layer(l) {
}

VulkanRenderBufferComputeData::~VulkanRenderBufferComputeData() {
    pixelBufferData = nullptr;
    // Discard the pixels: at teardown the RenderBuffer's pixel storage may
    // already be repointed, so the completion memcpy must not run — but the
    // fence must still be waited so the pooled target can be recycled.
    drainPendingShaderFrame(true);
    // Unlike Metal (ARC keeps resources alive until the command buffer
    // drains), Vulkan destruction is immediate — drain first.
    if (recording || committed) {
        waitForCompletion();
    }
    VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
    // waitForCompletion drains pendingFree when it runs; free any that remain
    // (e.g. object destroyed while already idle).
    for (VulkanBuffer& b : pendingFree) {
        u.destroyBuffer(b);
    }
    pendingFree.clear();
    u.destroyBuffer(pixelBuffer);
    u.destroyBuffer(pixelBufferCopy);
    u.destroyBuffer(blendBuffer);
    u.destroyBuffer(indexBuffer);
    u.destroyBuffer(indexDeviceBuffer);
    u.destroyBuffer(ownerBuffer);
    u.destroyBuffer(ownerDeviceBuffer);
    u.destroyBuffer(rotoOwnerBuffer);
    u.destroyBuffer(maskBuffer);
    u.destroyBuffer(cpuMaskUpload);
    u.destroyBuffer(paramArena);
    for (VkDescriptorPool p : descriptorPools) {
        vkDestroyDescriptorPool(u.device, p, nullptr);
    }
    if (timestampPool != VK_NULL_HANDLE) {
        vkDestroyQueryPool(u.device, timestampPool, nullptr);
        timestampPool = VK_NULL_HANDLE;
    }
    if (fence != VK_NULL_HANDLE) {
        vkDestroyFence(u.device, fence, nullptr);
    }
    if (commandPool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(u.device, commandPool, nullptr);
    }
}

VkDescriptorSet VulkanRenderBufferComputeData::allocateDescriptorSet() {
    VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
    for (;;) {
        if (activePool < descriptorPools.size()) {
            VkDescriptorSetAllocateInfo ai = {};
            ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
            ai.descriptorPool = descriptorPools[activePool];
            ai.descriptorSetCount = 1;
            ai.pSetLayouts = &u.dsLayout;
            VkDescriptorSet set = VK_NULL_HANDLE;
            VkResult res = vkAllocateDescriptorSets(u.device, &ai, &set);
            if (res == VK_SUCCESS) {
                return set;
            }
            if (res != VK_ERROR_OUT_OF_POOL_MEMORY && res != VK_ERROR_FRAGMENTED_POOL) {
                u.statDescAllocFail++;
                spdlog::error("Vulkan compute: descriptor-set alloc failed res={} model={}",
                              (int)res, renderBuffer->GetModelName());
                return VK_NULL_HANDLE;
            }
            ++activePool;
            continue;
        }
        VkDescriptorPoolSize ps = {};
        ps.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        ps.descriptorCount = 128 * VulkanComputeUtilities::NUM_BINDINGS;
        VkDescriptorPoolCreateInfo pi = {};
        pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pi.maxSets = 128;
        pi.poolSizeCount = 1;
        pi.pPoolSizes = &ps;
        VkDescriptorPool pool = VK_NULL_HANDLE;
        if (vkCreateDescriptorPool(u.device, &pi, nullptr, &pool) != VK_SUCCESS) {
            u.statDescAllocFail++;
            spdlog::error("Vulkan compute: descriptor-pool create failed model={}",
                          renderBuffer->GetModelName());
            return VK_NULL_HANDLE;
        }
        descriptorPools.push_back(pool);
        activePool = descriptorPools.size() - 1;
    }
}

void VulkanRenderBufferComputeData::resetDescriptorPools() {
    VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
    for (VkDescriptorPool p : descriptorPools) {
        vkResetDescriptorPool(u.device, p, 0);
    }
    activePool = 0;
    paramArenaOffset = 0;
}

bool VulkanRenderBufferComputeData::stageParams(const void* data, size_t size, VkBuffer& outBuf, VkDeviceSize& outOffset) {
    VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
    // Fixed 64KB arena: each effect uploads one param struct (<=~1KB) per
    // command buffer, so this never fills.  Creating the buffer lazily is safe
    // during recording (it doesn't touch the command buffer); growing it would
    // require freeing the old buffer that earlier dispatches in this command
    // buffer still reference, so we never grow mid-recording — an oversized
    // request just falls back to CPU.
    static const VkDeviceSize ARENA_SIZE = 64 * 1024;
    if (!paramArena) {
        if (!u.createSharedBuffer(paramArena, ARENA_SIZE, renderBuffer->GetModelName() + "-ParamArena")) {
            u.statParamsFail++;
            return false;
        }
    }
    VkDeviceSize align = u.storageBufferAlignment;
    VkDeviceSize off = (paramArenaOffset + align - 1) & ~(align - 1);
    if (off + size > paramArena.size) {
        u.statParamsFail++;
        spdlog::warn("Vulkan compute: param-arena overflow model={} off={} size={}",
                     renderBuffer->GetModelName(), (uint64_t)off, size);
        return false;
    }
    memcpy(static_cast<uint8_t*>(paramArena.mapped) + off, data, size);
    outBuf = paramArena.buffer;
    outOffset = off;
    paramArenaOffset = off + size;
    return true;
}

bool VulkanRenderBufferComputeData::encodeEffectDispatch(VkCommandBuffer cb, VkPipeline pipeline, const char* label,
                                                         const void* params, uint32_t paramsSize,
                                                         std::initializer_list<VkBuffer> buffers,
                                                         uint32_t gridW, uint32_t gridH) {
    VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
    VkBuffer paramBuf = VK_NULL_HANDLE;
    VkDeviceSize paramOff = 0;
    if (!stageParams(params, paramsSize, paramBuf, paramOff)) {
        return false;
    }
    VkDescriptorSet set = allocateDescriptorSet();
    if (set == VK_NULL_HANDLE) {
        return false;
    }
    VkDescriptorBufferInfo bufferInfos[VulkanComputeUtilities::NUM_BINDINGS];
    VkWriteDescriptorSet writes[VulkanComputeUtilities::NUM_BINDINGS];
    uint32_t i = 0;
    for (VkBuffer b : buffers) {
        bufferInfos[i] = { b != VK_NULL_HANDLE ? b : u.dummyBuffer.buffer, 0, VK_WHOLE_SIZE };
        ++i;
    }
    for (; i < VulkanComputeUtilities::NUM_BINDINGS - 1; i++) {
        bufferInfos[i] = { u.dummyBuffer.buffer, 0, VK_WHOLE_SIZE };
    }
    // binding 5 = params SSBO at its arena offset
    bufferInfos[VulkanComputeUtilities::NUM_BINDINGS - 1] = { paramBuf, paramOff, paramsSize };
    for (i = 0; i < VulkanComputeUtilities::NUM_BINDINGS; i++) {
        writes[i] = {};
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = set;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[i].pBufferInfo = &bufferInfos[i];
    }
    vkUpdateDescriptorSets(u.device, VulkanComputeUtilities::NUM_BINDINGS, writes, 0, nullptr);

    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, u.pipelineLayout, 0, 1, &set, 0, nullptr);
    if (gridH == 0) {
        vkCmdDispatch(cb, (gridW + 63) / 64, 1, 1);
    } else {
        vkCmdDispatch(cb, (gridW + 7) / 8, (gridH + 7) / 8, 1);
    }
    u.statEffect++;
    GPURenderUtils::NoteEffect();
    return true;
}

bool VulkanRenderBufferComputeData::encodeDispatch(VkCommandBuffer cb, VkPipeline pipeline, const char* label,
                                                   const void* push, uint32_t pushSize,
                                                   std::initializer_list<VkBuffer> buffers,
                                                   uint32_t gridW, uint32_t gridH) {
    VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
    VkDescriptorSet set = allocateDescriptorSet();
    if (set == VK_NULL_HANDLE) {
        return false;
    }
    VkDescriptorBufferInfo bufferInfos[VulkanComputeUtilities::NUM_BINDINGS];
    VkWriteDescriptorSet writes[VulkanComputeUtilities::NUM_BINDINGS];
    uint32_t i = 0;
    for (VkBuffer b : buffers) {
        bufferInfos[i] = { b != VK_NULL_HANDLE ? b : u.dummyBuffer.buffer, 0, VK_WHOLE_SIZE };
        ++i;
    }
    for (; i < VulkanComputeUtilities::NUM_BINDINGS; i++) {
        bufferInfos[i] = { u.dummyBuffer.buffer, 0, VK_WHOLE_SIZE };
    }
    for (i = 0; i < VulkanComputeUtilities::NUM_BINDINGS; i++) {
        writes[i] = {};
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = set;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[i].pBufferInfo = &bufferInfos[i];
    }
    vkUpdateDescriptorSets(u.device, VulkanComputeUtilities::NUM_BINDINGS, writes, 0, nullptr);

    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, u.pipelineLayout, 0, 1, &set, 0, nullptr);
    if (push != nullptr && pushSize > 0) {
        vkCmdPushConstants(cb, u.pipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, pushSize, push);
    }
    // Kernels bounds-check (vkCmdDispatch rounds up; there is no Metal-style
    // exact-grid dispatch).  gridH == 0 selects the 1-D 64-wide form.
    if (gridH == 0) {
        vkCmdDispatch(cb, (gridW + 63) / 64, 1, 1);
    } else {
        vkCmdDispatch(cb, (gridW + 7) / 8, (gridH + 7) / 8, 1);
    }
    return true;
}

VulkanRenderBufferComputeData* VulkanRenderBufferComputeData::getVulkanRenderBufferComputeData(RenderBuffer* b) {
    return static_cast<VulkanRenderBufferComputeData*>(b->gpuRenderData);
}

bool VulkanRenderBufferComputeData::ensureCommandInfra() {
    VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
    if (commandPool != VK_NULL_HANDLE) {
        return true;
    }
    VkCommandPoolCreateInfo pi = {};
    pi.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pi.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pi.queueFamilyIndex = u.queueFamilyIndex;
    if (vkCreateCommandPool(u.device, &pi, nullptr, &commandPool) != VK_SUCCESS) {
        return false;
    }
    VkCommandBufferAllocateInfo ai = {};
    ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.commandPool = commandPool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    if (vkAllocateCommandBuffers(u.device, &ai, &commandBuffer) != VK_SUCCESS) {
        vkDestroyCommandPool(u.device, commandPool, nullptr);
        commandPool = VK_NULL_HANDLE;
        return false;
    }
    VkFenceCreateInfo fi = {};
    fi.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    if (vkCreateFence(u.device, &fi, nullptr, &fence) != VK_SUCCESS) {
        vkDestroyCommandPool(u.device, commandPool, nullptr);
        commandPool = VK_NULL_HANDLE;
        commandBuffer = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

bool VulkanRenderBufferComputeData::ensureTimestampPool() {
    if (timestampPool != VK_NULL_HANDLE) {
        return true;
    }
    VkQueryPoolCreateInfo qi = {};
    qi.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
    qi.queryType = VK_QUERY_TYPE_TIMESTAMP;
    qi.queryCount = 2;
    return vkCreateQueryPool(VulkanComputeUtilities::INSTANCE.device, &qi, nullptr, &timestampPool) == VK_SUCCESS;
}

VkCommandBuffer VulkanRenderBufferComputeData::getCommandBuffer(const std::string& postfix) {
    // Compute work encoded from here on may read this buffer's pixels (blur,
    // rotozoom, blend preload) — a deferred shader frame must land first.
    drainPendingShaderFrame();
    VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
    if (!u.enabled) {
        return VK_NULL_HANDLE;
    }
    if (recording && committed) {
        // This should not happen.  If we get here, some work was sent
        // to the GPU, but then nothing asked for the result so the
        // work was irrelevant.   That would need to be tracked down.
        waitForCompletion();
    }
    bool fresh = false;
    if (!recording) {
        uint32_t max = MAX_COMMANDBUFFER_COUNT - 4;
        if (u.prioritizeGraphics()) {
            // use a lower command buffer count if the GPU is needed for frontend
            max = 64;
        }
        uint32_t prev = commandBufferCount.fetch_add(1);
        if (prev > max) {
            --commandBufferCount;
            u.statCbOverLimit++;
            static std::atomic<long> s_cbNil{0};
            long n = ++s_cbNil;
            if ((n & (n - 1)) == 0) { // powers of two, avoid log spam
                spdlog::warn("Vulkan compute: getCommandBuffer over-limit fallback count={} model={}",
                             n, renderBuffer->GetModelName());
            }
            return VK_NULL_HANDLE;
        }
        uint32_t cnt = prev + 1;
        uint32_t peak = u.peakCommandBuffers.load();
        while (cnt > peak && !u.peakCommandBuffers.compare_exchange_weak(peak, cnt)) {
        }
        if (!ensureCommandInfra()) {
            --commandBufferCount;
            u.statCbBeginFail++;
            return VK_NULL_HANDLE;
        }
        VkCommandBufferBeginInfo bi = {};
        bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        if (vkBeginCommandBuffer(commandBuffer, &bi) != VK_SUCCESS) {
            --commandBufferCount;
            u.statCbBeginFail++;
            return VK_NULL_HANDLE;
        }
        u.setObjectName((uint64_t)commandBuffer, VK_OBJECT_TYPE_COMMAND_BUFFER,
                        renderBuffer->GetModelName() + "-" + std::to_string(layer) + postfix);
        recording = true;
        fresh = true;
    }
    cbTag.note(postfix);
    if (fresh && cbTag.armed() && u.timestampPeriod > 0.0f && ensureTimestampPool()) {
        vkCmdResetQueryPool(commandBuffer, timestampPool, 0, 2);
        vkCmdWriteTimestamp(commandBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, timestampPool, 0);
        timestamped = true;
    }
    return commandBuffer;
}

void VulkanRenderBufferComputeData::abortCommandBuffer() {
    if (recording && !committed) {
        vkEndCommandBuffer(commandBuffer);
        vkResetCommandPool(VulkanComputeUtilities::INSTANCE.device, commandPool, 0);
        resetDescriptorPools();
        recording = false;
        timestamped = false;
        cbTag.reset();
        --commandBufferCount;
        // The recorded commands were discarded (never submitted), so nothing
        // will ever reference the retired buffers — free them now.
        VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
        for (VulkanBuffer& b : pendingFree) {
            u.destroyBuffer(b);
        }
        pendingFree.clear();
        u.drainDeferredFreesIfIdle();
    }
}

void VulkanRenderBufferComputeData::commit() {
    if (recording && !committed) {
        VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
        // The CPU reads what these commands wrote (effect pixels, PutColors,
        // blend readbacks) once the fence has signalled, and a fence wait alone
        // does not make device writes visible to the host.
        VulkanComputeUtilities::hostReadBarrier(commandBuffer);
        if (timestamped) {
            vkCmdWriteTimestamp(commandBuffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, timestampPool, 1);
        }
        vkEndCommandBuffer(commandBuffer);
        VkSubmitInfo si = {};
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &commandBuffer;
        VkResult res;
        {
            std::unique_lock<std::mutex> lock(u.queueMutex);
            res = vkQueueSubmit(u.queue, 1, &si, fence);
        }
        if (res != VK_SUCCESS) {
            if (res == VK_ERROR_DEVICE_LOST) {
                spdlog::error("Vulkan compute: device lost on submit — disabling GPU backend for this session");
                u.enabled = false;
            }
            // Treat as an empty submit: no fence will signal, so mark the
            // fence signaled state by resetting to a clean non-pending pool.
            vkResetCommandPool(u.device, commandPool, 0);
            resetDescriptorPools();
            recording = false;
            timestamped = false;
            cbTag.reset();
            --commandBufferCount;
            u.drainDeferredFreesIfIdle();
            return;
        }
        committed = true;
    }
}

void VulkanRenderBufferComputeData::setPendingShaderFrame(VulkanGraphicsTarget* frame) {
    // The encode path drains before submitting the next frame, so this should
    // never clobber; drain defensively rather than leak an in-flight frame.
    drainPendingShaderFrame();
    pendingShaderFrame.store(frame);
}

void VulkanRenderBufferComputeData::drainPendingShaderFrame(bool discardPixels) {
    VulkanGraphicsTarget* frame = pendingShaderFrame.exchange(nullptr);
    if (frame != nullptr) {
#ifdef HAVE_VULKAN_SHADER
        if (discardPixels) {
            frame->dstPixels = nullptr;
        }
        VulkanGraphicsUtilities::INSTANCE.completeShaderFrame(frame);
#endif
    }
}

bool VulkanRenderBufferComputeData::waitForCompletion() {
    // The shader frame's pixels must land before anything that waits on this
    // buffer reads or re-uploads them.
    drainPendingShaderFrame();
    bool ran = true;
    if (recording || committed) {
        VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
        commit();
        // A failed submit has already dropped the command buffer.
        ran = committed;
        if (committed) {
            VkResult res = vkWaitForFences(u.device, 1, &fence, VK_TRUE, UINT64_MAX);
            if (res == VK_ERROR_DEVICE_LOST) {
                spdlog::error("Vulkan compute: device lost on wait — disabling GPU backend for this session");
                u.enabled = false;
            }
            ran = (res == VK_SUCCESS);
            if (timestamped) {
                uint64_t ts[2] = { 0, 0 };
                if (res == VK_SUCCESS &&
                    vkGetQueryPoolResults(u.device, timestampPool, 0, 2, sizeof(ts), ts, sizeof(uint64_t),
                                          VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT) == VK_SUCCESS &&
                    ts[1] > ts[0]) {
                    cbTag.complete((uint64_t)((double)(ts[1] - ts[0]) * (double)u.timestampPeriod));
                } else {
                    cbTag.reset();
                }
                timestamped = false;
            } else {
                // Nothing measurable (device cannot timestamp): drop the tag rather
                // than book a zero, so the profile's "no GPU time attributed" warning
                // fires instead of a silent under-report.
                cbTag.reset();
            }
            vkResetFences(u.device, 1, &fence);
            vkResetCommandPool(u.device, commandPool, 0);
            resetDescriptorPools();
            recording = false;
            committed = false;
            --commandBufferCount;
            // The fence has signalled: the just-completed command buffer can no
            // longer reference any retired buffer, so free them now.
            for (VulkanBuffer& b : pendingFree) {
                u.destroyBuffer(b);
            }
            pendingFree.clear();
            // This completion may have dropped the global in-flight count to zero;
            // release any cross-object deferred buffers now that the GPU is idle.
            u.drainDeferredFreesIfIdle();
        }
    }
    return ran;
}

void VulkanRenderBufferComputeData::retireBuffer(VulkanBuffer& b) {
    if (!b) {
        return;
    }
    if (recording || committed) {
        // The in-flight/recording command buffer may still reference b; defer.
        pendingFree.push_back(b);
        b = VulkanBuffer();
    } else {
        // Nothing in flight (the last command buffer's fence already signalled),
        // so no GPU work references b — free it right away.
        VulkanComputeUtilities::INSTANCE.destroyBuffer(b);
    }
}

VulkanBuffer& VulkanRenderBufferComputeData::getBlendBuffer() {
    size_t len = renderBuffer->GetNodeCount() * sizeof(uint32_t);
    if (blendBuffer && blendBuffer.size < len) {
        retireBuffer(blendBuffer);
    }
    if (!blendBuffer) {
        VulkanComputeUtilities::INSTANCE.createDeviceBufferOrShared(blendBuffer, len, renderBuffer->GetModelName() + "-WorkBuffer" + std::to_string(layer));
    }
    return blendBuffer;
}

VulkanBuffer& VulkanRenderBufferComputeData::getIndexBuffer() {
    if (!indexBuffer) {
        return indexBuffer;
    }
    if (indexDeviceBuffer && indexDeviceBuffer.size < indexBuffer.size) {
        retireBuffer(indexDeviceBuffer);
    }
    if (!indexDeviceBuffer) {
        if (!VulkanComputeUtilities::INSTANCE.createDeviceBufferOrShared(indexDeviceBuffer, indexBuffer.size, renderBuffer->GetModelName() + "IndexDeviceBuffer")) {
            return indexDeviceBuffer;
        }
        indexDeviceStale = true;
    }
    return indexDeviceBuffer;
}

bool VulkanRenderBufferComputeData::needsTableUploads(bool withOwner) const {
    return (indexDeviceStale && indexBuffer && indexDeviceBuffer) ||
           (withOwner && ownerDeviceStale && ownerBuffer && ownerDeviceBuffer);
}

void VulkanRenderBufferComputeData::recordTableUploads(VkCommandBuffer cb, bool withOwner) {
    if (indexDeviceStale && indexBuffer && indexDeviceBuffer) {
        VkBufferCopy r = { 0, 0, (VkDeviceSize)std::min(indexBuffer.size, indexDeviceBuffer.size) };
        vkCmdCopyBuffer(cb, indexBuffer.buffer, indexDeviceBuffer.buffer, 1, &r);
    }
    if (withOwner && ownerDeviceStale && ownerBuffer && ownerDeviceBuffer) {
        VkBufferCopy r = { 0, 0, (VkDeviceSize)std::min(ownerBuffer.size, ownerDeviceBuffer.size) };
        vkCmdCopyBuffer(cb, ownerBuffer.buffer, ownerDeviceBuffer.buffer, 1, &r);
    }
}

void VulkanRenderBufferComputeData::tableUploadsDone(bool withOwner) {
    indexDeviceStale = false;
    if (withOwner) {
        ownerDeviceStale = false;
    }
}

// pixel -> owning node table for PutColorsForNodes.  Multiple nodes can map
// to the same buffer pixel (group buffers especially); an ungated GPU scatter
// lets whichever thread lands last win, which made canvas-preload output
// non-deterministic run to run.  The owner is the last node in Nodes order
// covering the pixel, matching the serial CPU loop's last-node-wins result.
VulkanBuffer& VulkanRenderBufferComputeData::getOwnerBuffer() {
    int pixelCount = renderBuffer->GetPixelCount();
    if (!ownerBuffer || ownerSize < pixelCount) {
        retireBuffer(ownerBuffer);
        if (!VulkanComputeUtilities::INSTANCE.createSharedBuffer(ownerBuffer, pixelCount * sizeof(int32_t), renderBuffer->GetModelName() + "OwnerBuffer")) {
            ownerSize = 0;
            return ownerBuffer;
        }
        ownerSize = pixelCount;
        ownerStale = true;
    }
    if (ownerDeviceBuffer && ownerDeviceBuffer.size < ownerBuffer.size) {
        retireBuffer(ownerDeviceBuffer);
    }
    if (!ownerDeviceBuffer) {
        if (!VulkanComputeUtilities::INSTANCE.createDeviceBufferOrShared(ownerDeviceBuffer, ownerBuffer.size, renderBuffer->GetModelName() + "OwnerDeviceBuffer")) {
            return ownerDeviceBuffer;
        }
        ownerDeviceStale = true;
    }
    if (ownerStale) {
        int32_t* owner = static_cast<int32_t*>(ownerBuffer.mapped);
        std::fill(owner, owner + pixelCount, -1);
        int32_t idx = 0;
        for (auto& n : renderBuffer->Nodes) {
            for (auto& c : n->Coords) {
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
        ownerDeviceStale = true;
    }
    return ownerDeviceBuffer;
}

VulkanBuffer& VulkanRenderBufferComputeData::getPixelBufferCopy() {
    if (!pixelBufferCopy) {
        size_t bufferSize = std::max((size_t)renderBuffer->GetPixelCount(), pixelBufferSize) * 4;
        VulkanComputeUtilities::INSTANCE.createDeviceBuffer(pixelBufferCopy, bufferSize, renderBuffer->GetModelName() + "PixelBufferCopy");
    }
    return pixelBufferCopy;
}

VulkanBuffer& VulkanRenderBufferComputeData::getRotoOwnerBuffer() {
    int pixelCount = renderBuffer->BufferWi * renderBuffer->BufferHt;
    if (!rotoOwnerBuffer || rotoOwnerSize < pixelCount) {
        retireBuffer(rotoOwnerBuffer);
        if (VulkanComputeUtilities::INSTANCE.createDeviceBuffer(rotoOwnerBuffer, pixelCount * sizeof(int32_t), renderBuffer->GetModelName() + "RotoOwnerBuffer")) {
            rotoOwnerSize = pixelCount;
        } else {
            rotoOwnerSize = 0;
        }
    }
    return rotoOwnerBuffer;
}

void VulkanRenderBufferComputeData::bufferResized() {
    if (pixelBuffer && pixelBufferSize < renderBuffer->GetPixelCount()) {
        //buffer needs to get bigger
        getPixelBuffer(false);
    }
    ownerStale = true;
    int indexCount = renderBuffer->Nodes.size();
    for (auto& n : renderBuffer->Nodes) {
        if (n->Coords.size() > 1) {
            indexCount += n->Coords.size() + 1;
        }
    }
    if (indexesSize < indexCount) {
        if (recording || committed) {
            waitForCompletion();
        }
        VulkanComputeUtilities::INSTANCE.destroyBuffer(indexBuffer);
        indexes = nullptr;
        if (!VulkanComputeUtilities::INSTANCE.createSharedBuffer(indexBuffer, indexCount * sizeof(int32_t), renderBuffer->GetModelName() + "IndexBuffer")) {
            indexesSize = 0;
            return;
        }
        indexes = static_cast<int32_t*>(indexBuffer.mapped);
        indexesSize = indexCount;
    }
    if (indexes == nullptr) {
        return;
    }
    int idx = 0;
    int extraIdx = renderBuffer->Nodes.size();
    for (auto& n : renderBuffer->Nodes) {
        if (n->Coords.size() > 1) {
            indexes[idx] = extraIdx | 0x80000000;
            int countIdx = extraIdx++;
            indexes[countIdx] = n->Coords.size();
            for (auto& c : n->Coords) {
                if (c.bufY < 0 || c.bufY >= renderBuffer->BufferHt ||
                    c.bufX < 0 || c.bufX >= renderBuffer->BufferWi) {
                    indexes[countIdx] -= 1;
                } else {
                    int32_t pidx = c.bufY * renderBuffer->BufferWi + c.bufX;
                    indexes[extraIdx++] = pidx;
                }
            }
        } else if (n->Coords.empty()) {
            // Node with zero coords — treat the same as a node whose single
            // coord is out-of-bounds (sentinel -1); dereferencing Coords[0]
            // on an empty vector crashed on the iPad.
            indexes[idx] = -1;
        } else if (n->Coords[0].bufY < 0 || n->Coords[0].bufY >= renderBuffer->BufferHt ||
                   n->Coords[0].bufX < 0 || n->Coords[0].bufX >= renderBuffer->BufferWi) {
            indexes[idx] = -1;
        } else {
            int32_t pidx = n->Coords[0].bufY * renderBuffer->BufferWi + n->Coords[0].bufX;
            indexes[idx] = pidx;
        }
        ++idx;
    }
    indexDeviceStale = true;
}

VulkanBuffer& VulkanRenderBufferComputeData::getPixelBuffer(bool sendToGPU) {
    // A deferred shader frame memcpys into renderBuffer->pixels at completion;
    // it must land before those pixels are read into (or repointed at) the GPU
    // pixel buffer — especially before the growth path below replaces the
    // mapping its dstPixels points into.
    drainPendingShaderFrame();
    if (pixelBufferSize < renderBuffer->GetPixelCount()) {
        // Never replace a buffer the GPU may still be reading/writing.
        if (recording || committed) {
            waitForCompletion();
        }
        VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
        size_t bufferSize = renderBuffer->GetPixelCount() * 4;
        VulkanBuffer newBuffer;
        if (!u.createSharedBuffer(newBuffer, bufferSize, renderBuffer->GetModelName() + "PixelBuffer")) {
            // Allocation failed: point the render buffer back at its own
            // vector so CPU rendering stays correct, and report no buffer.
            u.destroyBuffer(pixelBuffer);
            u.destroyBuffer(pixelBufferCopy);
            pixelBufferSize = 0;
            renderBuffer->pixels = renderBuffer->pixelVector.data();
            return pixelBuffer;
        }
        // copy from the old buffer (which renderBuffer->pixels points into) before reassigning it
        memcpy(newBuffer.mapped, renderBuffer->pixels, pixelBufferSize == 0 ? bufferSize : pixelBufferSize * 4);
        u.destroyBuffer(pixelBufferCopy);
        u.destroyBuffer(pixelBuffer);
        pixelBufferSize = renderBuffer->pixelVector.size();
        pixelBuffer = newBuffer;
        renderBuffer->pixels = static_cast<xlColor*>(pixelBuffer.mapped);
    }
    return pixelBuffer;
}

bool VulkanRenderBufferComputeData::blur(int radius) {
    VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
    if ((renderBuffer->BufferHt < (radius * 2)) || (renderBuffer->BufferWi < (radius * 2)) ||
        ((uint32_t)(renderBuffer->BufferWi * renderBuffer->BufferHt) < u.bufferSizeThreshold)) {
        // Smallish buffer, overhead of sending to GPU will be more than the gain
        return false;
    }
    // tent blur is closest to what is implemented on the C++/CPU side; the
    // separable TentBlurH/V kernels are bit-exact on every run with the same
    // kernel width and clamp edge handling.  Ping-pong through
    // pixelBufferCopy so only two passes are needed.
    int kernelWidth = (radius - 1) * 2 - 1;
    if (kernelWidth < 3) {
        // matches MPSImageTent with kernelWidth 1 — an identity filter
        return true;
    }
    // Acquire buffers BEFORE the command buffer: a buffer-grow path calls
    // waitForCompletion(), which would end/reset a command buffer handed out
    // just above it (Metal's buffer getters never touch the command buffer,
    // so its ordering is safe — ours is not).
    VulkanBuffer& px = getPixelBuffer();
    VulkanBuffer& tmp = getPixelBufferCopy();
    if (!px || !tmp) {
        return false;
    }
    VkCommandBuffer cb = getCommandBuffer("-Blur");
    if (cb == VK_NULL_HANDLE) {
        return false;
    }

    TentBlurData data;
    data.width = renderBuffer->BufferWi;
    data.height = renderBuffer->BufferHt;
    data.halfK = (kernelWidth - 1) / 2;

    // {dst, src} per pass
    VkBuffer bufs[2][2] = { { tmp.buffer, px.buffer }, { px.buffer, tmp.buffer } };
    VkPipeline fns[2] = { u.tentBlurHFunction, u.tentBlurVFunction };
    for (int pass = 0; pass < 2; pass++) {
        VulkanComputeUtilities::computeBarrier(cb);
        if (!encodeDispatch(cb, fns[pass], pass == 0 ? "TentBlurH" : "TentBlurV",
                            &data, sizeof(data), { bufs[pass][0], bufs[pass][1] },
                            data.width, data.height)) {
            return false;
        }
    }
    u.statBlur++;
    static const bool blurSync = (getenv("XLDBG_BLURSYNC") != nullptr);
    if (blurSync) {
        commit();
        waitForCompletion();
    }
    return true;
}

bool VulkanRenderBufferComputeData::boxBlur(int d, int innerWeight) {
    if (renderBuffer->BufferWi < 1 || renderBuffer->BufferHt < 1) {
        return false;
    }
    VulkanComputeUtilities& vu = VulkanComputeUtilities::INSTANCE;
    if (vu.boxBlurFunction == VK_NULL_HANDLE) {
        return false;
    }
    // Only stay on the GPU when there is ALREADY an open (begun, unsubmitted)
    // command buffer for this layer this frame -- i.e. its effect just rendered
    // on the GPU, so the pixels are GPU-resident and the box blur simply appends
    // to that command buffer for free.  If nothing is queued (this frame's effect
    // ran on the CPU), starting a fresh command buffer + upload would be its own
    // bounce, so let the CPU box blur handle it.  (`recording && !committed`, not
    // the sticky `commandBuffer` handle, which stays non-null once allocated.)
    if (!recording || committed) {
        return false;
    }
    // Buffers before command buffer — see blur() for why the order matters.
    VulkanBuffer& px = getPixelBuffer();
    VulkanBuffer& tmp = getPixelBufferCopy();
    if (!px || !tmp) {
        return false;
    }
    VkCommandBuffer cb = getCommandBuffer("-BoxBlur");
    if (cb == VK_NULL_HANDLE) {
        return false;
    }

    BoxBlurData data;
    data.width = renderBuffer->BufferWi;
    data.height = renderBuffer->BufferHt;
    data.d = d;
    data.innerWeight = innerWeight;

    // Snapshot px -> tmp so the kernel reads a stable copy while writing px
    // (the CPU path uses SnapshotTransformScratch for the same reason).
    VulkanComputeUtilities::computeBarrier(cb);
    VkBufferCopy region = { 0, 0, (VkDeviceSize)(data.width * data.height * 4) };
    vkCmdCopyBuffer(cb, px.buffer, tmp.buffer, 1, &region);
    VulkanComputeUtilities::computeBarrier(cb);
    vu.statBoxBlur++;
    // dst = px, src = tmp (snapshot)
    return encodeDispatch(cb, vu.boxBlurFunction, "BoxBlur", &data, sizeof(data),
                          { px.buffer, tmp.buffer }, data.width, data.height);
}

bool VulkanRenderBufferComputeData::rotoZoom(GPURenderUtils::RotoZoomSettings& settings) {
    if ((renderBuffer->BufferWi * renderBuffer->BufferHt) < 256) {
        // Smallish buffer, overhead of sending to GPU will be more than the gain
        return false;
    }
    // The Z claim key orders every (pixel, sub-sample) write, so it must fit an int.
    int q = std::max(1, (int)settings.zoomquality);
    if ((int64_t)renderBuffer->BufferWi * renderBuffer->BufferHt * q * q > INT32_MAX) {
        return false;
    }
    VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;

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

    if (!getPixelBuffer()) {
        return false;
    }
    if (!getPixelBufferCopy()) {
        return false;
    }
    for (auto& c : settings.rotationorder) {
        switch (c) {
        case 'X':
            if (data.xrotation != 0 && data.xrotation != 360) {
                callRotoZoomFunction(u.xrotateFunction, u.xrotateClaimFunction, data);
            }
            break;
        case 'Y':
            if (data.yrotation != 0 && data.yrotation != 360) {
                callRotoZoomFunction(u.yrotateFunction, u.yrotateClaimFunction, data);
            }
            break;
        case 'Z':
            if (data.zrotation != 0.0 || data.zoom != 1.0) {
                callRotoZoomFunction(u.zrotateFunction, u.zrotateClaimFunction, data);
            }
            break;
        }
    }
    return true;
}

bool VulkanRenderBufferComputeData::callRotoZoomFunction(VkPipeline function, VkPipeline claimFunction, RotoZoomData& data) {
    VulkanComputeUtilities& u = VulkanComputeUtilities::INSTANCE;
    // Buffers before command buffer — see blur() for why the order matters.
    VulkanBuffer& bufferResult = getPixelBuffer();
    VulkanBuffer& bufferCopy = getPixelBufferCopy();
    VulkanBuffer& owner = getRotoOwnerBuffer();
    if (!bufferResult || !bufferCopy || !owner) {
        return false;
    }
    VkCommandBuffer cb = getCommandBuffer("-RotoZoom");
    if (cb == VK_NULL_HANDLE) {
        return false;
    }
    int pixelCount = data.width * data.height;

    // snapshot the current pixels, and fill the claim buffer with -1
    // (0xFF bytes) so the claim pass can atomicMax the winning source
    // index into it
    VulkanComputeUtilities::computeBarrier(cb);
    VkBufferCopy region = { 0, 0, (VkDeviceSize)(data.width * data.height * 4) };
    vkCmdCopyBuffer(cb, bufferResult.buffer, bufferCopy.buffer, 1, &region);
    vkCmdFillBuffer(cb, owner.buffer, 0, pixelCount * sizeof(int32_t), 0xFFFFFFFFu);

    VulkanComputeUtilities::computeBarrier(cb);
    if (!encodeDispatch(cb, u.rotateBlankFunction, "RotoZoomBlank",
                        &data, sizeof(data), { bufferResult.buffer }, data.width, data.height)) {
        return false;
    }

    // claim pass: record the highest source index per destination so the
    // write pass has a deterministic winner for colliding pixels
    VulkanComputeUtilities::computeBarrier(cb);
    if (!encodeDispatch(cb, claimFunction, "RotoZoomClaim",
                        &data, sizeof(data), { owner.buffer }, data.width, data.height)) {
        return false;
    }

    VulkanComputeUtilities::computeBarrier(cb);
    if (!encodeDispatch(cb, function, "RotoZoomWrite",
                        &data, sizeof(data), { bufferResult.buffer, bufferCopy.buffer, owner.buffer },
                        data.width, data.height)) {
        return false;
    }
    u.statRotoZoom++;
    return true;
}

#endif
