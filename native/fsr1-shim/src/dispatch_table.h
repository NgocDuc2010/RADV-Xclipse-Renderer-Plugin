#pragma once

#include "android_native_buffer.h"

#include <vulkan/vulkan.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace radv_fsr {

class Fsr1Pipeline;
struct SwapchainState;
struct HalWsiImageState;

struct InstanceState {
    VkInstance instance = VK_NULL_HANDLE;
    uint32_t apiVersion = VK_API_VERSION_1_0;
    bool hasGetPhysicalDeviceProperties2Ext = false;

    PFN_vkDestroyInstance destroyInstance = nullptr;
    PFN_vkEnumeratePhysicalDevices enumeratePhysicalDevices = nullptr;
    PFN_vkEnumeratePhysicalDeviceGroups enumeratePhysicalDeviceGroups = nullptr;
    PFN_vkEnumeratePhysicalDeviceGroupsKHR enumeratePhysicalDeviceGroupsKHR = nullptr;
    PFN_vkEnumerateDeviceExtensionProperties enumerateDeviceExtensionProperties = nullptr;
    PFN_vkCreateDevice createDevice = nullptr;
    PFN_vkGetPhysicalDeviceProperties getPhysicalDeviceProperties = nullptr;
    PFN_vkGetPhysicalDeviceProperties2 getPhysicalDeviceProperties2 = nullptr;
    PFN_vkGetPhysicalDeviceProperties2KHR getPhysicalDeviceProperties2KHR = nullptr;
    PFN_vkGetPhysicalDeviceFeatures getPhysicalDeviceFeatures = nullptr;
    PFN_vkGetPhysicalDeviceFeatures2 getPhysicalDeviceFeatures2 = nullptr;
    PFN_vkGetPhysicalDeviceFeatures2KHR getPhysicalDeviceFeatures2KHR = nullptr;
    PFN_vkGetPhysicalDeviceMemoryProperties getPhysicalDeviceMemoryProperties = nullptr;
    PFN_vkGetPhysicalDeviceFormatProperties getPhysicalDeviceFormatProperties = nullptr;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties getPhysicalDeviceQueueFamilyProperties = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR getPhysicalDeviceSurfaceCapabilitiesKHR = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceCapabilities2KHR getPhysicalDeviceSurfaceCapabilities2KHR =
        nullptr;
    PFN_vkGetDeviceProcAddr getDeviceProcAddr = nullptr;
};

struct PhysicalDeviceState {
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    std::shared_ptr<InstanceState> instance;

    VkPhysicalDeviceProperties properties{};
    VkPhysicalDeviceMemoryProperties memoryProperties{};
    std::vector<VkQueueFamilyProperties> queueFamilies;

    bool supportsShaderFloat16 = false;
    bool supportsShaderInt16 = false;
    bool supportsSwapchainMutableFormat = false;
    bool supportsImageFormatList = false;
    bool supportsShaderFloat16Int8Ext = false;
    bool supportsSubgroupSizeControlExt = false;
    bool supportsWave32Compute = false;

    std::once_flag initOnce;
    void EnsureQueried();
};

struct DeviceState {
    DeviceState();
    ~DeviceState();

    VkDevice device = VK_NULL_HANDLE;
    std::shared_ptr<PhysicalDeviceState> physicalDevice;
    bool mutableSwapchainFormatEnabled = false;
    bool supportsImageFormatList = false;
    bool supportsExtendedUsage = false;
    bool hasSwapchainExt = false;
    bool hasNativeBufferExt = false;
    bool canEverUpscale = false;
    uint32_t defaultComputeQueueFamily = 0;
    std::unique_ptr<Fsr1Pipeline> pipeline;

    PFN_vkGetDeviceProcAddr getDeviceProcAddr = nullptr;
    PFN_vkDestroyDevice destroyDevice = nullptr;
    PFN_vkGetDeviceQueue getDeviceQueue = nullptr;
    PFN_vkGetDeviceQueue2 getDeviceQueue2 = nullptr;
    PFN_vkQueueSubmit queueSubmit = nullptr;
    PFN_vkQueueWaitIdle queueWaitIdle = nullptr;
    PFN_vkDeviceWaitIdle deviceWaitIdle = nullptr;
    PFN_vkWaitForFences waitForFences = nullptr;
    PFN_vkResetFences resetFences = nullptr;
    PFN_vkCreateSemaphore createSemaphore = nullptr;
    PFN_vkDestroySemaphore destroySemaphore = nullptr;
    PFN_vkCreateFence createFence = nullptr;
    PFN_vkDestroyFence destroyFence = nullptr;

    PFN_vkCreateSwapchainKHR createSwapchainKHR = nullptr;
    PFN_vkDestroySwapchainKHR destroySwapchainKHR = nullptr;
    PFN_vkGetSwapchainImagesKHR getSwapchainImagesKHR = nullptr;
    PFN_vkAcquireNextImageKHR acquireNextImageKHR = nullptr;
    PFN_vkAcquireNextImage2KHR acquireNextImage2KHR = nullptr;
    PFN_vkQueuePresentKHR queuePresentKHR = nullptr;

    PFN_vkGetSwapchainGrallocUsageANDROID getSwapchainGrallocUsageANDROID = nullptr;
    PFN_vkGetSwapchainGrallocUsage2ANDROID getSwapchainGrallocUsage2ANDROID = nullptr;
    PFN_vkAcquireImageANDROID acquireImageANDROID = nullptr;
    PFN_vkQueueSignalReleaseImageANDROID queueSignalReleaseImageANDROID = nullptr;

    PFN_vkCreateImage createImage = nullptr;
    PFN_vkDestroyImage destroyImage = nullptr;
    PFN_vkGetImageMemoryRequirements getImageMemoryRequirements = nullptr;
    PFN_vkAllocateMemory allocateMemory = nullptr;
    PFN_vkFreeMemory freeMemory = nullptr;
    PFN_vkBindImageMemory bindImageMemory = nullptr;
    PFN_vkCreateImageView createImageView = nullptr;
    PFN_vkDestroyImageView destroyImageView = nullptr;
    PFN_vkCreateFramebuffer createFramebuffer = nullptr;
    PFN_vkDestroyFramebuffer destroyFramebuffer = nullptr;

    PFN_vkCreateShaderModule createShaderModule = nullptr;
    PFN_vkDestroyShaderModule destroyShaderModule = nullptr;
    PFN_vkCreateSampler createSampler = nullptr;
    PFN_vkDestroySampler destroySampler = nullptr;
    PFN_vkCreateDescriptorSetLayout createDescriptorSetLayout = nullptr;
    PFN_vkDestroyDescriptorSetLayout destroyDescriptorSetLayout = nullptr;
    PFN_vkCreatePipelineLayout createPipelineLayout = nullptr;
    PFN_vkDestroyPipelineLayout destroyPipelineLayout = nullptr;
    PFN_vkCreatePipelineCache createPipelineCache = nullptr;
    PFN_vkDestroyPipelineCache destroyPipelineCache = nullptr;
    PFN_vkCreateComputePipelines createComputePipelines = nullptr;
    PFN_vkDestroyPipeline destroyPipeline = nullptr;
    PFN_vkCreateDescriptorPool createDescriptorPool = nullptr;
    PFN_vkDestroyDescriptorPool destroyDescriptorPool = nullptr;
    PFN_vkAllocateDescriptorSets allocateDescriptorSets = nullptr;
    PFN_vkUpdateDescriptorSets updateDescriptorSets = nullptr;

    PFN_vkCreateCommandPool createCommandPool = nullptr;
    PFN_vkDestroyCommandPool destroyCommandPool = nullptr;
    PFN_vkResetCommandPool resetCommandPool = nullptr;
    PFN_vkAllocateCommandBuffers allocateCommandBuffers = nullptr;
    PFN_vkFreeCommandBuffers freeCommandBuffers = nullptr;
    PFN_vkResetCommandBuffer resetCommandBuffer = nullptr;
    PFN_vkBeginCommandBuffer beginCommandBuffer = nullptr;
    PFN_vkEndCommandBuffer endCommandBuffer = nullptr;
    PFN_vkCmdBindPipeline cmdBindPipeline = nullptr;
    PFN_vkCmdBindDescriptorSets cmdBindDescriptorSets = nullptr;
    PFN_vkCmdPushConstants cmdPushConstants = nullptr;
    PFN_vkCmdDispatch cmdDispatch = nullptr;
    PFN_vkCmdPipelineBarrier cmdPipelineBarrier = nullptr;
    PFN_vkCmdCopyBufferToImage cmdCopyBufferToImage = nullptr;
    PFN_vkCmdCopyBufferToImage2 cmdCopyBufferToImage2 = nullptr;
    PFN_vkCmdCopyBufferToImage2KHR cmdCopyBufferToImage2KHR = nullptr;
    PFN_vkCmdCopyImage cmdCopyImage = nullptr;
    PFN_vkCmdCopyImage2 cmdCopyImage2 = nullptr;
    PFN_vkCmdCopyImage2KHR cmdCopyImage2KHR = nullptr;
    PFN_vkCmdCopyImageToBuffer cmdCopyImageToBuffer = nullptr;
    PFN_vkCmdCopyImageToBuffer2 cmdCopyImageToBuffer2 = nullptr;
    PFN_vkCmdCopyImageToBuffer2KHR cmdCopyImageToBuffer2KHR = nullptr;
    PFN_vkCmdResolveImage cmdResolveImage = nullptr;
    PFN_vkCmdResolveImage2 cmdResolveImage2 = nullptr;
    PFN_vkCmdResolveImage2KHR cmdResolveImage2KHR = nullptr;
    PFN_vkCmdBlitImage cmdBlitImage = nullptr;
    PFN_vkCmdBlitImage2 cmdBlitImage2 = nullptr;
    PFN_vkCmdBlitImage2KHR cmdBlitImage2KHR = nullptr;
    PFN_vkCmdBeginRenderPass cmdBeginRenderPass = nullptr;
    PFN_vkCmdBeginRenderPass2 cmdBeginRenderPass2 = nullptr;
    PFN_vkCmdBeginRenderPass2KHR cmdBeginRenderPass2KHR = nullptr;
    PFN_vkCmdEndRenderPass cmdEndRenderPass = nullptr;
    PFN_vkCmdEndRenderPass2 cmdEndRenderPass2 = nullptr;
    PFN_vkCmdEndRenderPass2KHR cmdEndRenderPass2KHR = nullptr;
    PFN_vkCmdNextSubpass cmdNextSubpass = nullptr;
    PFN_vkCmdNextSubpass2 cmdNextSubpass2 = nullptr;
    PFN_vkCmdNextSubpass2KHR cmdNextSubpass2KHR = nullptr;
    PFN_vkCmdBeginRendering cmdBeginRendering = nullptr;
    PFN_vkCmdBeginRenderingKHR cmdBeginRenderingKHR = nullptr;
    PFN_vkCmdEndRendering cmdEndRendering = nullptr;
    PFN_vkCmdEndRenderingKHR cmdEndRenderingKHR = nullptr;
    PFN_vkCmdClearAttachments cmdClearAttachments = nullptr;
    PFN_vkCmdSetViewport cmdSetViewport = nullptr;
    PFN_vkCmdSetViewportWithCount cmdSetViewportWithCount = nullptr;
    PFN_vkCmdSetViewportWithCountEXT cmdSetViewportWithCountEXT = nullptr;
    PFN_vkCmdSetScissor cmdSetScissor = nullptr;
    PFN_vkCmdSetScissorWithCount cmdSetScissorWithCount = nullptr;
    PFN_vkCmdSetScissorWithCountEXT cmdSetScissorWithCountEXT = nullptr;

    uint32_t FindMemoryType(uint32_t typeBits,
                            VkMemoryPropertyFlags preferred,
                            VkMemoryPropertyFlags fallback = 0) const;
};

struct QueueState {
    VkQueue queue = VK_NULL_HANDLE;
    std::shared_ptr<DeviceState> device;
    uint32_t queueFamilyIndex = 0;
    bool supportsGraphics = false;
    bool supportsCompute = false;
    bool supportsTransfer = false;
};

struct VirtualExtentEntry {
    VkDevice device = VK_NULL_HANDLE;
    VkExtent2D renderExtent{};
    VkExtent2D displayExtent{};
    bool createdInDisplaySpace = false;
    VkImageCreateFlags flags = 0;
    VkImageUsageFlags usage = 0;
    uint64_t generation = 0;
};

struct VirtualImageViewEntry {
    VkDevice device = VK_NULL_HANDLE;
    VkImage image = VK_NULL_HANDLE;
    VkExtent2D renderExtent{};
    VkExtent2D displayExtent{};
    bool createdInDisplaySpace = false;
    VkImageCreateFlags flags = 0;
    VkImageUsageFlags usage = 0;
    uint64_t generation = 0;
};

struct CopyBlitEligibility {
    VkFormat srcFormat = VK_FORMAT_UNDEFINED;
    VkFormat dstFormat = VK_FORMAT_UNDEFINED;
};

struct ImagelessAttachmentMeta {
    VkImageCreateFlags flags = 0;
    VkImageUsageFlags usage = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t layerCount = 1;
    std::vector<VkFormat> viewFormats;
};

struct ImagelessShadowKey {
    uint32_t width = 0;
    uint32_t height = 0;
    uint64_t virtualAttMask = 0;
    uint64_t slotOverridesHash = 0;

    bool operator==(const ImagelessShadowKey& o) const {
        return width == o.width && height == o.height &&
               virtualAttMask == o.virtualAttMask && slotOverridesHash == o.slotOverridesHash;
    }
};

struct ImagelessFramebufferEntry {
    VkDevice device = VK_NULL_HANDLE;
    VkFramebufferCreateFlags flags = 0;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t layers = 1;
    std::vector<ImagelessAttachmentMeta> attachments;
    std::vector<std::pair<ImagelessShadowKey, VkFramebuffer>> shadows;
    std::vector<VkFramebuffer> retiredShadows;
};

struct VirtualFramebufferEntry {
    VkDevice device = VK_NULL_HANDLE;
    VkExtent2D renderExtent{};
    VkExtent2D displayExtent{};
    bool createdInDisplaySpace = false;
    std::vector<VkImageView> attachments;
};

struct CommandBufferState {
    static constexpr uint32_t kMaxTrackedDynamicSlots = 16;

    std::shared_ptr<DeviceState> device;
    VkCommandBuffer cmdBuf = VK_NULL_HANDLE;
    VkCommandPool pool = VK_NULL_HANDLE;
    bool supportsGraphics = true;
    bool isSecondary = false;
    bool inVirtualPass = false;
    bool passUsesDisplaySpace = false;
    bool viewportsRemapped = false;
    bool scissorsRemapped = false;
    bool dynamicStateDirty = false;
    VkExtent2D renderExtent{};
    VkExtent2D displayExtent{};
    std::atomic<bool> dead{false};
    std::array<VkViewport, kMaxTrackedDynamicSlots> lastViewports{};
    uint16_t viewportValidMask = 0;
    uint32_t viewportSlotBound = 0;
    bool hasViewportWithCount = false;
    std::array<VkViewport, kMaxTrackedDynamicSlots> lastViewportsWithCount{};
    uint32_t viewportWithCountNum = 0;
    std::vector<VkViewport> lastViewportsWithCountOverflow;
    std::array<VkRect2D, kMaxTrackedDynamicSlots> lastScissors{};
    uint16_t scissorValidMask = 0;
    uint32_t scissorSlotBound = 0;
    bool hasScissorWithCount = false;
    std::array<VkRect2D, kMaxTrackedDynamicSlots> lastScissorsWithCount{};
    uint32_t scissorWithCountNum = 0;
    std::vector<VkRect2D> lastScissorsWithCountOverflow;

    void ResetDynamicState() {
        if (!dynamicStateDirty) {
            return;
        }
        dynamicStateDirty = false;
        inVirtualPass = false;
        passUsesDisplaySpace = false;
        viewportsRemapped = false;
        scissorsRemapped = false;
        renderExtent = {};
        displayExtent = {};
        viewportValidMask = 0;
        viewportSlotBound = 0;
        hasViewportWithCount = false;
        viewportWithCountNum = 0;
        lastViewportsWithCountOverflow.clear();
        scissorValidMask = 0;
        scissorSlotBound = 0;
        hasScissorWithCount = false;
        scissorWithCountNum = 0;
        lastScissorsWithCountOverflow.clear();
    }
};

class DispatchTable {
public:
    static DispatchTable& Instance();

    void AddInstance(std::shared_ptr<InstanceState> state);
    std::shared_ptr<InstanceState> GetInstance(VkInstance instance) const;
    std::shared_ptr<InstanceState> RemoveByInstance(VkInstance instance);

    void AddPhysicalDevice(std::shared_ptr<PhysicalDeviceState> state);
    std::shared_ptr<PhysicalDeviceState> GetPhysicalDevice(VkPhysicalDevice physDev) const;
    std::shared_ptr<PhysicalDeviceState> GetOrRegisterPhysicalDevice(VkPhysicalDevice physDev);

    void AddDevice(std::shared_ptr<DeviceState> state);
    std::shared_ptr<DeviceState> GetDevice(VkDevice device) const;
    DeviceState* GetDeviceRaw(VkDevice device) const;
    DeviceState* GetAnyDeviceRaw() const;
    std::shared_ptr<DeviceState> RemoveByDevice(
        VkDevice device,
        std::vector<std::shared_ptr<SwapchainState>>& outSwapchains,
        std::vector<std::shared_ptr<HalWsiImageState>>& outHalImages,
        std::vector<VkFramebuffer>& outShadowFramebuffers);

    void AddQueue(std::shared_ptr<QueueState> state);
    std::shared_ptr<QueueState> GetQueue(VkQueue queue) const;

    void AddSwapchain(std::shared_ptr<SwapchainState> state);
    std::shared_ptr<SwapchainState> GetSwapchain(VkSwapchainKHR swapchain) const;
    std::shared_ptr<SwapchainState> RemoveSwapchain(VkSwapchainKHR swapchain);

    void AddHalWsiImage(VkImage virtualImg, std::shared_ptr<HalWsiImageState> state);
    std::shared_ptr<HalWsiImageState> GetHalWsiImage(VkImage virtualImg) const;
    std::shared_ptr<HalWsiImageState> RemoveHalWsiImage(VkImage virtualImg);

    void IncrementUpscalingSwapchains();
    void DecrementUpscalingSwapchains();
    bool HasActiveUpscalingSwapchains() const {
        return activeUpscalingSwapchains_.load(std::memory_order_acquire) > 0u;
    }

    void RegisterVirtualImages(VkDevice device,
                               const std::vector<VkImage>& images,
                               VkExtent2D renderExtent,
                               VkExtent2D displayExtent,
                               bool createdInDisplaySpace = false,
                               VkImageCreateFlags flags = 0,
                               VkImageUsageFlags usage = 0);
    void UnregisterVirtualImages(const std::vector<VkImage>& images);
    bool FindVirtualImage(VkImage image, VirtualExtentEntry& outEntry) const;

    void RegisterVirtualImageView(VkImageView view,
                                  VkDevice device,
                                  VkImage image,
                                  VkExtent2D renderExtent,
                                  VkExtent2D displayExtent,
                                  bool createdInDisplaySpace = false,
                                  VkImageCreateFlags flags = 0,
                                  VkImageUsageFlags usage = 0);
    void UnregisterVirtualImageView(VkImageView view);
    bool FindVirtualImageView(VkImageView view, VirtualExtentEntry& outEntry) const;

    void RegisterVirtualFramebuffer(VkFramebuffer fb,
                                    VkDevice device,
                                    VkExtent2D renderExtent,
                                    VkExtent2D displayExtent,
                                    std::vector<VkImageView> attachments = {},
                                    bool createdInDisplaySpace = false);
    void UnregisterVirtualFramebuffer(VkFramebuffer fb);
    bool FindVirtualFramebuffer(VkFramebuffer fb, VirtualExtentEntry& outEntry) const;

    void RegisterImagelessFramebuffer(VkFramebuffer fb,
                                      VkDevice device,
                                      const VkFramebufferCreateInfo& ci,
                                      const VkFramebufferAttachmentsCreateInfo* attInfo);
    bool GetOrCreateImagelessShadowFramebuffer(const DeviceState& dev,
                                               VkFramebuffer fb,
                                               VkExtent2D renderExtent,
                                               uint64_t virtualAttMask,
                                               const VkImageView* boundAttachments,
                                               uint32_t boundAttachmentCount,
                                               VkFramebuffer& outShadowFb);
    void UnregisterImagelessFramebuffer(VkFramebuffer fb,
                                        std::vector<VkFramebuffer>& outShadowFbs);

    void RegisterImageMeta(VkImage image, VkDevice device, VkFormat format);
    void UnregisterImageMeta(VkImage image);
    CopyBlitEligibility GetCopyBlitEligibility(VkImage src, VkImage dst) const;

    void RegisterCommandPoolQueueFamily(VkDevice device,
                                        VkCommandPool pool,
                                        bool supportsGraphics);

    void AddCommandBuffers(const std::shared_ptr<DeviceState>& device,
                           VkCommandPool pool,
                           uint32_t count,
                           const VkCommandBuffer* cmdBufs,
                           bool isSecondary = false);
    std::shared_ptr<CommandBufferState> GetCommandBuffer(VkCommandBuffer cmdBuf) const;
    CommandBufferState* GetCommandBufferRaw(VkCommandBuffer cmdBuf) const;
    void RemoveCommandBuffers(uint32_t count, const VkCommandBuffer* cmdBufs);
    void ResetCommandPoolBuffers(VkCommandPool pool);
    void RemoveCommandPoolBuffers(VkCommandPool pool);

private:
    DispatchTable() = default;

    void EraseVirtualStateForDeviceLocked(VkDevice device,
                                          std::vector<VkFramebuffer>* outShadowFramebuffers = nullptr);
    void EraseImageMetaForDevice(VkDevice device);
    void EraseCmdBuffersForDeviceLocked(VkDevice device);

    template <typename HandleT>
    static uint64_t RawHandleBits(HandleT handle) {
        if constexpr (std::is_pointer_v<HandleT>) {
            return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(handle));
        } else {
            return static_cast<uint64_t>(handle);
        }
    }

    template <size_t N>
    struct HandleFastSet {
        std::atomic<uint32_t> seq{0};
        std::atomic<uint32_t> count{0};
        std::atomic<bool> overflow{false};
        std::array<std::atomic<uint64_t>, N> handles{};

        template <typename MapT>
        void RebuildLocked(const MapT& map) {
            const uint32_t s = seq.load(std::memory_order_relaxed);
            seq.store(s + 1u, std::memory_order_release);
            std::atomic_thread_fence(std::memory_order_release);
            if (map.size() > N) {
                overflow.store(true, std::memory_order_relaxed);
                count.store(static_cast<uint32_t>(map.size()), std::memory_order_relaxed);
            } else {
                size_t idx = 0;
                for (const auto& kv : map) {
                    handles[idx++].store(RawHandleBits(kv.first),
                                         std::memory_order_relaxed);
                }
                overflow.store(false, std::memory_order_relaxed);
                count.store(static_cast<uint32_t>(idx), std::memory_order_relaxed);
            }
            std::atomic_thread_fence(std::memory_order_release);
            seq.store(s + 2u, std::memory_order_release);
        }

        bool DefinitelyMissing(uint64_t rawHandle) const {
            const uint32_t s1 = seq.load(std::memory_order_acquire);
            if ((s1 & 1u) != 0u || overflow.load(std::memory_order_relaxed)) {
                return false;
            }
            const uint32_t cnt = count.load(std::memory_order_relaxed);
            bool hit = false;
            for (uint32_t i = 0; i < cnt && i < N; ++i) {
                if (handles[i].load(std::memory_order_relaxed) == rawHandle) {
                    hit = true;
                    break;
                }
            }
            std::atomic_thread_fence(std::memory_order_acquire);
            if (seq.load(std::memory_order_acquire) != s1) {
                return false;
            }
            return !hit;
        }
    };

    static constexpr size_t kDeviceFastSlots = 4;
    struct DeviceFastCache {
        std::atomic<uint32_t> seq{0};
        std::atomic<uint32_t> count{0};
        std::atomic<bool> overflow{false};
        std::array<std::atomic<uint64_t>, kDeviceFastSlots> handles{};
        std::array<std::atomic<DeviceState*>, kDeviceFastSlots> ptrs{};

        void RebuildLocked(const std::unordered_map<VkDevice, std::shared_ptr<DeviceState>>& map) {
            const uint32_t s = seq.load(std::memory_order_relaxed);
            seq.store(s + 1u, std::memory_order_release);
            std::atomic_thread_fence(std::memory_order_release);
            if (map.size() > kDeviceFastSlots) {
                overflow.store(true, std::memory_order_relaxed);
                count.store(static_cast<uint32_t>(map.size()), std::memory_order_relaxed);
                if (!map.empty()) {
                    handles[0].store(RawHandleBits(map.begin()->first), std::memory_order_relaxed);
                    ptrs[0].store(map.begin()->second.get(), std::memory_order_relaxed);
                }
            } else {
                size_t idx = 0;
                for (const auto& kv : map) {
                    handles[idx].store(RawHandleBits(kv.first), std::memory_order_relaxed);
                    ptrs[idx].store(kv.second.get(), std::memory_order_relaxed);
                    ++idx;
                }
                overflow.store(false, std::memory_order_relaxed);
                count.store(static_cast<uint32_t>(idx), std::memory_order_relaxed);
            }
            std::atomic_thread_fence(std::memory_order_release);
            seq.store(s + 2u, std::memory_order_release);
        }

        DeviceState* Find(uint64_t rawHandle, bool& outOverflow) const {
            const uint32_t s1 = seq.load(std::memory_order_acquire);
            if ((s1 & 1u) != 0u) {
                outOverflow = true;
                return nullptr;
            }
            const bool isOverflow = overflow.load(std::memory_order_relaxed);
            const uint32_t cnt = count.load(std::memory_order_relaxed);
            DeviceState* found = nullptr;
            if (!isOverflow) {
                for (uint32_t i = 0; i < cnt && i < kDeviceFastSlots; ++i) {
                    if (handles[i].load(std::memory_order_relaxed) == rawHandle) {
                        found = ptrs[i].load(std::memory_order_relaxed);
                        break;
                    }
                }
            }
            std::atomic_thread_fence(std::memory_order_acquire);
            if (seq.load(std::memory_order_acquire) != s1) {
                outOverflow = true;
                return nullptr;
            }
            outOverflow = isOverflow;
            return found;
        }

        DeviceState* FirstLive() const {
            const uint32_t s1 = seq.load(std::memory_order_acquire);
            if ((s1 & 1u) != 0u) {
                return nullptr;
            }
            const uint32_t cnt = count.load(std::memory_order_relaxed);
            DeviceState* found = (cnt > 0u) ? ptrs[0].load(std::memory_order_relaxed) : nullptr;
            std::atomic_thread_fence(std::memory_order_acquire);
            if (seq.load(std::memory_order_acquire) != s1) {
                return nullptr;
            }
            return found;
        }
    };

    mutable std::shared_mutex mutex_;
    std::unordered_map<VkInstance, std::shared_ptr<InstanceState>> instances_;
    std::unordered_map<VkPhysicalDevice, std::shared_ptr<PhysicalDeviceState>> physicalDevices_;
    std::unordered_map<VkDevice, std::shared_ptr<DeviceState>> devices_;
    DeviceFastCache deviceFast_;
    std::unordered_map<VkQueue, std::shared_ptr<QueueState>> queues_;
    std::unordered_map<VkSwapchainKHR, std::shared_ptr<SwapchainState>> swapchains_;
    std::unordered_map<VkImage, std::shared_ptr<HalWsiImageState>> halWsiImages_;
    HandleFastSet<16> halWsiImageFast_;
    std::atomic<uint32_t> halWsiImageCount_{0};

    std::atomic<uint32_t> activeUpscalingSwapchains_{0};
    mutable std::shared_mutex virtualMutex_;
    std::unordered_map<VkImage, VirtualExtentEntry> virtualImages_;
    std::unordered_map<VkImageView, VirtualImageViewEntry> virtualImageViews_;
    std::unordered_map<VkFramebuffer, VirtualFramebufferEntry> virtualFramebuffers_;
    std::unordered_map<VkFramebuffer, ImagelessFramebufferEntry> imagelessFramebuffers_;
    HandleFastSet<16> virtualImageFast_;
    HandleFastSet<32> virtualImageViewFast_;
    HandleFastSet<32> virtualFramebufferFast_;
    std::atomic<uint32_t> virtualImageCount_{0};
    std::atomic<uint32_t> virtualImageViewCount_{0};
    std::atomic<uint32_t> virtualFramebufferCount_{0};
    std::atomic<uint32_t> imagelessFramebufferCount_{0};
    uint64_t virtualGenerationCounter_{0};

    struct ImageMeta {
        VkDevice device = VK_NULL_HANDLE;
        VkFormat format = VK_FORMAT_UNDEFINED;
    };
    static constexpr size_t kImageMetaShards = 16;
    struct ImageMetaBucket {
        mutable std::shared_mutex mutex;
        std::unordered_map<VkImage, ImageMeta> map;
    };
    static size_t ImageMetaShardIndex(VkImage image) {
        uint64_t h = RawHandleBits(image);
        h ^= h >> 16;
        h *= 0x9e3779b97f4a7c15ULL;
        return static_cast<size_t>(h >> 60);
    }
    std::array<ImageMetaBucket, kImageMetaShards> imageMetaBuckets_{};
    std::atomic<uint32_t> imageMetaCount_{0};

    struct PoolMeta {
        VkDevice device = VK_NULL_HANDLE;
        bool supportsGraphics = true;
    };

    mutable std::shared_mutex cmdBufferMutex_;
    std::unordered_map<VkCommandBuffer, std::shared_ptr<CommandBufferState>> cmdBuffers_;
    std::unordered_map<VkCommandPool, std::vector<std::pair<VkCommandBuffer, std::shared_ptr<CommandBufferState>>>> poolCmdBuffers_;
    std::unordered_map<VkCommandPool, PoolMeta> poolMeta_;
    std::atomic<uint64_t> cmdBufferGen_{1};
};

}  // namespace radv_fsr
