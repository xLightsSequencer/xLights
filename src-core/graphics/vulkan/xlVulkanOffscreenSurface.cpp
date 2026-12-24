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

#include "../xlOffscreenSurface.h"
#include "../../effects/vulkan/VulkanComputeUtilities.h"
#include "../../utils/xlImage.h"
#include "IVulkanCanvas.h"
#include "VulkanPipelineCache.h"
#include "xlVulkanGraphicsContext.h"

#include <cstdlib>
#include <cstring>

namespace {

// Draws into its own images with the render pass and pipelines the on-screen
// canvases use: [MSAA colour, depth, resolve] (or [colour, depth] without
// MSAA), then copies the result to a host buffer.
class VulkanOffscreenSurface : public xlOffscreenSurface, public IVulkanCanvas {
public:
    ~VulkanOffscreenSurface() override {
        if (ctx != nullptr) {
            xlImage scratch;
            End(scratch);
        }
        DestroyTargets();
        VulkanComputeUtilities& vk = VulkanComputeUtilities::INSTANCE;
        if (fence != VK_NULL_HANDLE) vkDestroyFence(vk.device, fence, nullptr);
        if (pool != VK_NULL_HANDLE) vkDestroyCommandPool(vk.device, pool, nullptr);
    }

    bool Init(bool allowSoftware) {
        if (!VulkanPipelineCache::INSTANCE.ensureInit()) return false;
        VulkanComputeUtilities& vk = VulkanComputeUtilities::INSTANCE;
        // A software device (lavapipe) is only used when asked, as for compute.
        const char* allowCpu = std::getenv("XL_VULKAN_ALLOW_CPU");
        if (vk.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU && !allowSoftware && (allowCpu == nullptr || *allowCpu == '\0' || *allowCpu == '0')) return false;
        VkCommandPoolCreateInfo pci = {};
        pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pci.queueFamilyIndex = vk.graphicsQueueFamilyIndex;
        if (vkCreateCommandPool(vk.device, &pci, nullptr, &pool) != VK_SUCCESS) return false;
        VkCommandBufferAllocateInfo cai = {};
        cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        cai.commandPool = pool;
        cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cai.commandBufferCount = 1;
        if (vkAllocateCommandBuffers(vk.device, &cai, &cmd) != VK_SUCCESS) return false;
        VkFenceCreateInfo fci = {};
        fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        return vkCreateFence(vk.device, &fci, nullptr, &fence) == VK_SUCCESS;
    }

    // xlOffscreenSurface
    std::string Name() const override { return "Vulkan"; }

    xlGraphicsContext* Begin(int w, int h, bool is3dFrame) override {
        if (ctx != nullptr) {
            xlImage scratch;
            End(scratch);
        }
        is3d = is3dFrame;
        if (!MakeTargets((uint32_t)w, (uint32_t)h)) return nullptr;
        vkResetCommandBuffer(cmd, 0);
        VkCommandBufferBeginInfo bi = {};
        bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &bi);
        VkClearValue clears[3] = {};
        clears[0].color = { { 0.0f, 0.0f, 0.0f, 1.0f } };
        clears[1].depthStencil = { 1.0f, 0 };
        clears[2].color = { { 0.0f, 0.0f, 0.0f, 1.0f } };
        VkRenderPassBeginInfo rbi = {};
        rbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rbi.renderPass = VulkanPipelineCache::INSTANCE.getRenderPass();
        rbi.framebuffer = framebuffer;
        rbi.renderArea = { { 0, 0 }, extent };
        rbi.clearValueCount = msaa ? 3 : 2;
        rbi.pClearValues = clears;
        vkCmdBeginRenderPass(cmd, &rbi, VK_SUBPASS_CONTENTS_INLINE);
        ctx = new xlVulkanGraphicsContext(this);
        return ctx;
    }

    bool End(xlImage& out) override {
        if (ctx == nullptr) return false;
        VulkanComputeUtilities& vk = VulkanComputeUtilities::INSTANCE;
        vkCmdEndRenderPass(cmd);

        // The render pass leaves the final image ready to present; move it
        // to a copy source and read it back.
        VkImageMemoryBarrier toSrc = {};
        toSrc.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toSrc.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        toSrc.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        toSrc.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toSrc.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toSrc.image = colour.image;
        toSrc.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        toSrc.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        toSrc.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &toSrc);
        VkBufferImageCopy region = {};
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = { extent.width, extent.height, 1 };
        vkCmdCopyImageToBuffer(cmd, colour.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback, 1, &region);
        VkBufferMemoryBarrier toHost = {};
        toHost.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
        toHost.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toHost.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        toHost.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toHost.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toHost.buffer = readback;
        toHost.size = VK_WHOLE_SIZE;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &toHost, 0, nullptr);
        vkEndCommandBuffer(cmd);

        VkSubmitInfo si = {};
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd;
        VkResult res;
        {
            std::lock_guard<std::mutex> lock(vk.graphicsSubmitMutex());
            res = vkQueueSubmit(vk.graphicsQueue, 1, &si, fence);
        }
        if (res == VK_SUCCESS) {
            vkWaitForFences(vk.device, 1, &fence, VK_TRUE, UINT64_MAX);
            vkResetFences(vk.device, 1, &fence);
        }
        // The context's buffers are freed once the frame is done with them.
        delete ctx;
        ctx = nullptr;
        VulkanPipelineCache::INSTANCE.flushDeferredDestroy();
        if (res != VK_SUCCESS) return false;

        vmaInvalidateAllocation(vk.allocator, readbackAlloc, 0, VK_WHOLE_SIZE);
        out = xlImage((int)extent.width, (int)extent.height);
        const uint8_t* src = (const uint8_t*)readbackMapped;
        uint8_t* dst = out.GetData();
        const bool bgr = VulkanPipelineCache::INSTANCE.getColorFormat() == VK_FORMAT_B8G8R8A8_UNORM;
        for (size_t i = 0; i < (size_t)extent.width * extent.height; ++i) {
            dst[i * 4 + 0] = src[i * 4 + (bgr ? 2 : 0)];
            dst[i * 4 + 1] = src[i * 4 + 1];
            dst[i * 4 + 2] = src[i * 4 + (bgr ? 0 : 2)];
            dst[i * 4 + 3] = 255;
        }
        return true;
    }

    // IVulkanCanvas
    std::string getName() const override { return "OffscreenPreview"; }
    xlColor ClearBackgroundColor() const override { return xlBLACK; }
    bool RequiresDepthBuffer() const override { return is3d; }
    bool drawingUsingLogicalSize() const override { return false; }
    double translateToBacking(double x) const override { return x; }
    VkCommandBuffer getFrameCommandBuffer() override { return cmd; }
    VkExtent2D getFrameExtent() override { return extent; }
    VulkanPipelineCache* getPipelineCache() override { return &VulkanPipelineCache::INSTANCE; }

private:
    struct Target {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
    };

    bool MakeTarget(Target& t, VkFormat format, VkSampleCountFlagBits samples, VkImageUsageFlags usage, VkImageAspectFlags aspect) {
        VulkanComputeUtilities& vk = VulkanComputeUtilities::INSTANCE;
        VkImageCreateInfo ici = {};
        ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ici.imageType = VK_IMAGE_TYPE_2D;
        ici.format = format;
        ici.extent = { extent.width, extent.height, 1 };
        ici.mipLevels = 1;
        ici.arrayLayers = 1;
        ici.samples = samples;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage = usage;
        ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VmaAllocationCreateInfo aci = {};
        aci.usage = VMA_MEMORY_USAGE_AUTO;
        aci.flags = VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
        if (vmaCreateImage(vk.allocator, &ici, &aci, &t.image, &t.alloc, nullptr) != VK_SUCCESS) {
            t.image = VK_NULL_HANDLE;
            return false;
        }
        VkImageViewCreateInfo vci = {};
        vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vci.image = t.image;
        vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vci.format = format;
        vci.subresourceRange = { aspect, 0, 1, 0, 1 };
        return vkCreateImageView(vk.device, &vci, nullptr, &t.view) == VK_SUCCESS;
    }

    void DestroyTarget(Target& t) {
        VulkanComputeUtilities& vk = VulkanComputeUtilities::INSTANCE;
        if (t.view != VK_NULL_HANDLE) vkDestroyImageView(vk.device, t.view, nullptr);
        if (t.image != VK_NULL_HANDLE) vmaDestroyImage(vk.allocator, t.image, t.alloc);
        t = Target();
    }

    void DestroyTargets() {
        VulkanComputeUtilities& vk = VulkanComputeUtilities::INSTANCE;
        if (framebuffer != VK_NULL_HANDLE) vkDestroyFramebuffer(vk.device, framebuffer, nullptr);
        framebuffer = VK_NULL_HANDLE;
        DestroyTarget(msaaColour);
        DestroyTarget(depth);
        DestroyTarget(colour);
        if (readback != VK_NULL_HANDLE) vmaDestroyBuffer(vk.allocator, readback, readbackAlloc);
        readback = VK_NULL_HANDLE;
        readbackAlloc = VK_NULL_HANDLE;
        readbackMapped = nullptr;
        extent = { 0, 0 };
    }

    bool MakeTargets(uint32_t w, uint32_t h) {
        if (framebuffer != VK_NULL_HANDLE && extent.width == w && extent.height == h) return true;
        DestroyTargets();
        VulkanComputeUtilities& vk = VulkanComputeUtilities::INSTANCE;
        VulkanPipelineCache& cache = VulkanPipelineCache::INSTANCE;
        extent = { w, h };
        msaa = cache.getSampleCount() != VK_SAMPLE_COUNT_1_BIT;
        if (msaa && !MakeTarget(msaaColour, cache.getColorFormat(), cache.getSampleCount(),
                                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT)) {
            DestroyTargets();
            return false;
        }
        if (!MakeTarget(depth, cache.getDepthFormat(), cache.getSampleCount(),
                        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT) ||
            !MakeTarget(colour, cache.getColorFormat(), VK_SAMPLE_COUNT_1_BIT,
                        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT)) {
            DestroyTargets();
            return false;
        }
        VkImageView atts[3];
        uint32_t count = 0;
        if (msaa) {
            atts[count++] = msaaColour.view;
            atts[count++] = depth.view;
            atts[count++] = colour.view;
        } else {
            atts[count++] = colour.view;
            atts[count++] = depth.view;
        }
        VkFramebufferCreateInfo fci = {};
        fci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fci.renderPass = cache.getRenderPass();
        fci.attachmentCount = count;
        fci.pAttachments = atts;
        fci.width = w;
        fci.height = h;
        fci.layers = 1;
        if (vkCreateFramebuffer(vk.device, &fci, nullptr, &framebuffer) != VK_SUCCESS) {
            framebuffer = VK_NULL_HANDLE;
            DestroyTargets();
            return false;
        }
        VkBufferCreateInfo bci = {};
        bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bci.size = (VkDeviceSize)w * h * 4;
        bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        VmaAllocationCreateInfo aci = {};
        aci.usage = VMA_MEMORY_USAGE_AUTO;
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo info = {};
        if (vmaCreateBuffer(vk.allocator, &bci, &aci, &readback, &readbackAlloc, &info) != VK_SUCCESS) {
            readback = VK_NULL_HANDLE;
            DestroyTargets();
            return false;
        }
        readbackMapped = info.pMappedData;
        return true;
    }

    bool is3d = false;
    bool msaa = false;
    VkExtent2D extent = { 0, 0 };
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    Target msaaColour, depth, colour;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    VkBuffer readback = VK_NULL_HANDLE;
    VmaAllocation readbackAlloc = VK_NULL_HANDLE;
    void* readbackMapped = nullptr;
    xlVulkanGraphicsContext* ctx = nullptr;
};

} // namespace

std::unique_ptr<xlOffscreenSurface> xlCreateVulkanOffscreenSurface(bool allowSoftware) {
    auto s = std::make_unique<VulkanOffscreenSurface>();
    if (!s->Init(allowSoftware)) return nullptr;
    return s;
}

#endif
