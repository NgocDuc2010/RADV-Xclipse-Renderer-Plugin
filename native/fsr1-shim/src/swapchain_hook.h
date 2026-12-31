#pragma once

#include "android_native_buffer.h"
#include "fsr1_pipeline.h"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <vector>

namespace radv_fsr {

struct DeviceState;

struct SwapchainImageSlot {
    VkImage realImage = VK_NULL_HANDLE;
    VkImageView realStorageView = VK_NULL_HANDLE;

    VkImage virtualImage = VK_NULL_HANDLE;
    VkImageView virtualSampleView = VK_NULL_HANDLE;

    VkDescriptorSet easuDescSet = VK_NULL_HANDLE;
    VkDescriptorSet rcasDescSet = VK_NULL_HANDLE;

    VkCommandBuffer cmdBuf = VK_NULL_HANDLE;
    VkSemaphore fsrDoneSemaphore = VK_NULL_HANDLE;
    VkFence inFlightFence = VK_NULL_HANDLE;
    std::unique_ptr<std::mutex> fenceMutex;

    bool fencePending = false;
    bool cmdBufRecorded = false;
    bool recordedRunCompute = false;
    float recordedSharpness = -1.0f;
    uint32_t recordedQueueFamily = UINT32_MAX;
};

struct SwapchainState {
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    std::shared_ptr<DeviceState> device;

    VkExtent2D renderExtent{};
    VkExtent2D displayExtent{};

    bool useVirtualImages = false;
    bool upscalingRegistered = false;
    bool isUpscaling = false;
    bool directStorage = false;
    bool useCopyForFallback = false;
    bool supportsTransferDst = false;
    bool supportsBlitVirtualToReal = false;
    bool hasPresented = false;
    VkQueue lastPresentQueue = VK_NULL_HANDLE;

    bool createdEnabled = false;
    bool needsSuboptimalRecovery = false;
    float createdScale = 1.0f;
    uint64_t suboptimalNotifiedGen = 0;
    uint64_t acquireSuboptimalNotifiedGen = 0;

    FsrPushConstants easuPushConstants{};
    VkImage easuOutImage = VK_NULL_HANDLE;
    VkImageView easuOutStorageView = VK_NULL_HANDLE;
    VkImageView easuOutSampleView = VK_NULL_HANDLE;
    VkImage rcasOutImage = VK_NULL_HANDLE;
    VkImageView rcasOutStorageView = VK_NULL_HANDLE;
    std::vector<VkDeviceMemory> ownedMemoryBlocks;

    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    uint32_t commandPoolQueueFamily = UINT32_MAX;

    std::vector<SwapchainImageSlot> slots;
    std::vector<VkImage> virtualImages;
    mutable std::shared_mutex lifecycleMutex;
    std::mutex mutex;
};

struct HalWsiImageState {
    std::shared_ptr<DeviceState> device;
    VkImage realWsiImage = VK_NULL_HANDLE;
    VkImage virtualImage = VK_NULL_HANDLE;

    VkImageView virtualSampleView = VK_NULL_HANDLE;
    VkImageView realStorageView = VK_NULL_HANDLE;

    VkImage easuOutImage = VK_NULL_HANDLE;
    VkImageView easuOutStorageView = VK_NULL_HANDLE;
    VkImageView easuOutSampleView = VK_NULL_HANDLE;

    VkImage rcasOutImage = VK_NULL_HANDLE;
    VkImageView rcasOutStorageView = VK_NULL_HANDLE;

    std::vector<VkDeviceMemory> ownedMemoryBlocks;
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    VkDescriptorSet easuDescSet = VK_NULL_HANDLE;
    VkDescriptorSet rcasDescSet = VK_NULL_HANDLE;

    VkCommandPool commandPool = VK_NULL_HANDLE;
    uint32_t commandPoolQueueFamily = UINT32_MAX;
    VkCommandBuffer cmdBuf = VK_NULL_HANDLE;
    VkSemaphore fsrDoneSemaphore = VK_NULL_HANDLE;
    VkFence inFlightFence = VK_NULL_HANDLE;
    bool fencePending = false;
    bool cmdBufRecorded = false;
    bool recordedRunCompute = false;
    float recordedSharpness = -1.0f;
    uint32_t recordedQueueFamily = UINT32_MAX;
    bool hasPresented = false;
    VkQueue lastPresentQueue = VK_NULL_HANDLE;

    VkExtent2D renderExtent{};
    VkExtent2D displayExtent{};
    bool isUpscaling = false;
    bool directStorage = false;
    bool useCopyForFallback = false;
    bool supportsTransferDst = false;
    bool supportsBlitVirtualToReal = false;
    bool upscalingRegistered = false;
    bool hasCustomAllocator = false;
    VkAllocationCallbacks customAllocator{};
    FsrPushConstants easuPushConstants{};

    mutable std::shared_mutex lifecycleMutex;
    std::mutex mutex;
    std::mutex fenceMutex;
};

void DestroySwapchainResources(SwapchainState& state);
void DestroyHalWsiImageResources(HalWsiImageState& state,
                                 const VkAllocationCallbacks* pAllocator);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkEnumerateDeviceExtensionProperties(
    VkPhysicalDevice physicalDevice,
    const char* pLayerName,
    uint32_t* pPropertyCount,
    VkExtensionProperties* pProperties);

VKAPI_ATTR void VKAPI_CALL Hook_vkGetPhysicalDeviceFeatures2(
    VkPhysicalDevice physicalDevice,
    VkPhysicalDeviceFeatures2* pFeatures);

VKAPI_ATTR void VKAPI_CALL Hook_vkGetPhysicalDeviceFeatures2KHR(
    VkPhysicalDevice physicalDevice,
    VkPhysicalDeviceFeatures2* pFeatures);

VKAPI_ATTR void VKAPI_CALL Hook_vkGetPhysicalDeviceProperties2(
    VkPhysicalDevice physicalDevice,
    VkPhysicalDeviceProperties2* pProperties);

VKAPI_ATTR void VKAPI_CALL Hook_vkGetPhysicalDeviceProperties2KHR(
    VkPhysicalDevice physicalDevice,
    VkPhysicalDeviceProperties2* pProperties);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkCreateDevice(
    VkPhysicalDevice physicalDevice,
    const VkDeviceCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkDevice* pDevice);

VKAPI_ATTR void VKAPI_CALL Hook_vkDestroyDevice(
    VkDevice device,
    const VkAllocationCallbacks* pAllocator);

VKAPI_ATTR void VKAPI_CALL Hook_vkGetDeviceQueue(
    VkDevice device,
    uint32_t queueFamilyIndex,
    uint32_t queueIndex,
    VkQueue* pQueue);

VKAPI_ATTR void VKAPI_CALL Hook_vkGetDeviceQueue2(
    VkDevice device,
    const VkDeviceQueueInfo2* pQueueInfo,
    VkQueue* pQueue);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
    VkPhysicalDevice physicalDevice,
    VkSurfaceKHR surface,
    VkSurfaceCapabilitiesKHR* pSurfaceCapabilities);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkGetPhysicalDeviceSurfaceCapabilities2KHR(
    VkPhysicalDevice physicalDevice,
    const VkPhysicalDeviceSurfaceInfo2KHR* pSurfaceInfo,
    VkSurfaceCapabilities2KHR* pSurfaceCapabilities);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkCreateSwapchainKHR(
    VkDevice device,
    const VkSwapchainCreateInfoKHR* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkSwapchainKHR* pSwapchain);

VKAPI_ATTR void VKAPI_CALL Hook_vkDestroySwapchainKHR(
    VkDevice device,
    VkSwapchainKHR swapchain,
    const VkAllocationCallbacks* pAllocator);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkGetSwapchainImagesKHR(
    VkDevice device,
    VkSwapchainKHR swapchain,
    uint32_t* pSwapchainImageCount,
    VkImage* pSwapchainImages);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkAcquireNextImageKHR(
    VkDevice device,
    VkSwapchainKHR swapchain,
    uint64_t timeout,
    VkSemaphore semaphore,
    VkFence fence,
    uint32_t* pImageIndex);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkAcquireNextImage2KHR(
    VkDevice device,
    const VkAcquireNextImageInfoKHR* pAcquireInfo,
    uint32_t* pImageIndex);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkQueuePresentKHR(
    VkQueue queue,
    const VkPresentInfoKHR* pPresentInfo);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkCreateImageView(
    VkDevice device,
    const VkImageViewCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkImageView* pView);

VKAPI_ATTR void VKAPI_CALL Hook_vkDestroyImageView(
    VkDevice device,
    VkImageView imageView,
    const VkAllocationCallbacks* pAllocator);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkCreateFramebuffer(
    VkDevice device,
    const VkFramebufferCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkFramebuffer* pFramebuffer);

VKAPI_ATTR void VKAPI_CALL Hook_vkDestroyFramebuffer(
    VkDevice device,
    VkFramebuffer framebuffer,
    const VkAllocationCallbacks* pAllocator);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkCreateCommandPool(
    VkDevice device,
    const VkCommandPoolCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkCommandPool* pCommandPool);

VKAPI_ATTR void VKAPI_CALL Hook_vkDestroyCommandPool(
    VkDevice device,
    VkCommandPool commandPool,
    const VkAllocationCallbacks* pAllocator);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkResetCommandPool(
    VkDevice device,
    VkCommandPool commandPool,
    VkCommandPoolResetFlags flags);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkAllocateCommandBuffers(
    VkDevice device,
    const VkCommandBufferAllocateInfo* pAllocateInfo,
    VkCommandBuffer* pCommandBuffers);

VKAPI_ATTR void VKAPI_CALL Hook_vkFreeCommandBuffers(
    VkDevice device,
    VkCommandPool commandPool,
    uint32_t commandBufferCount,
    const VkCommandBuffer* pCommandBuffers);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkBeginCommandBuffer(
    VkCommandBuffer commandBuffer,
    const VkCommandBufferBeginInfo* pBeginInfo);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkResetCommandBuffer(
    VkCommandBuffer commandBuffer,
    VkCommandBufferResetFlags flags);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdBeginRenderPass(
    VkCommandBuffer commandBuffer,
    const VkRenderPassBeginInfo* pRenderPassBegin,
    VkSubpassContents contents);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdBeginRenderPass2(
    VkCommandBuffer commandBuffer,
    const VkRenderPassBeginInfo* pRenderPassBegin,
    const VkSubpassBeginInfo* pSubpassBeginInfo);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdBeginRenderPass2KHR(
    VkCommandBuffer commandBuffer,
    const VkRenderPassBeginInfo* pRenderPassBegin,
    const VkSubpassBeginInfo* pSubpassBeginInfo);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdEndRenderPass(VkCommandBuffer commandBuffer);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdEndRenderPass2(
    VkCommandBuffer commandBuffer,
    const VkSubpassEndInfo* pSubpassEndInfo);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdEndRenderPass2KHR(
    VkCommandBuffer commandBuffer,
    const VkSubpassEndInfo* pSubpassEndInfo);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdNextSubpass(
    VkCommandBuffer commandBuffer,
    VkSubpassContents contents);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdNextSubpass2(
    VkCommandBuffer commandBuffer,
    const VkSubpassBeginInfo* pSubpassBeginInfo,
    const VkSubpassEndInfo* pSubpassEndInfo);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdNextSubpass2KHR(
    VkCommandBuffer commandBuffer,
    const VkSubpassBeginInfo* pSubpassBeginInfo,
    const VkSubpassEndInfo* pSubpassEndInfo);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdBeginRendering(
    VkCommandBuffer commandBuffer,
    const VkRenderingInfo* pRenderingInfo);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdBeginRenderingKHR(
    VkCommandBuffer commandBuffer,
    const VkRenderingInfo* pRenderingInfo);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdEndRendering(VkCommandBuffer commandBuffer);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdEndRenderingKHR(VkCommandBuffer commandBuffer);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdSetViewport(
    VkCommandBuffer commandBuffer,
    uint32_t firstViewport,
    uint32_t viewportCount,
    const VkViewport* pViewports);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdSetViewportWithCount(
    VkCommandBuffer commandBuffer,
    uint32_t viewportCount,
    const VkViewport* pViewports);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdSetViewportWithCountEXT(
    VkCommandBuffer commandBuffer,
    uint32_t viewportCount,
    const VkViewport* pViewports);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdSetScissor(
    VkCommandBuffer commandBuffer,
    uint32_t firstScissor,
    uint32_t scissorCount,
    const VkRect2D* pScissors);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdSetScissorWithCount(
    VkCommandBuffer commandBuffer,
    uint32_t scissorCount,
    const VkRect2D* pScissors);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdSetScissorWithCountEXT(
    VkCommandBuffer commandBuffer,
    uint32_t scissorCount,
    const VkRect2D* pScissors);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdBlitImage(
    VkCommandBuffer commandBuffer,
    VkImage srcImage,
    VkImageLayout srcImageLayout,
    VkImage dstImage,
    VkImageLayout dstImageLayout,
    uint32_t regionCount,
    const VkImageBlit* pRegions,
    VkFilter filter);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdBlitImage2(
    VkCommandBuffer commandBuffer,
    const VkBlitImageInfo2* pBlitImageInfo);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdBlitImage2KHR(
    VkCommandBuffer commandBuffer,
    const VkBlitImageInfo2* pBlitImageInfo);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyImage(
    VkCommandBuffer commandBuffer,
    VkImage srcImage,
    VkImageLayout srcImageLayout,
    VkImage dstImage,
    VkImageLayout dstImageLayout,
    uint32_t regionCount,
    const VkImageCopy* pRegions);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyImage2(
    VkCommandBuffer commandBuffer,
    const VkCopyImageInfo2* pCopyImageInfo);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkGetSwapchainGrallocUsageANDROID(
    VkDevice device,
    VkFormat format,
    VkImageUsageFlags imageUsage,
    int* grallocUsage);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkGetSwapchainGrallocUsage2ANDROID(
    VkDevice device,
    VkFormat format,
    VkImageUsageFlags imageUsage,
    VkSwapchainImageUsageFlagsANDROID swapchainImageUsage,
    uint64_t* grallocConsumerUsage,
    uint64_t* grallocProducerUsage);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkCreateImage(
    VkDevice device,
    const VkImageCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkImage* pImage);

VKAPI_ATTR void VKAPI_CALL Hook_vkDestroyImage(
    VkDevice device,
    VkImage image,
    const VkAllocationCallbacks* pAllocator);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkAcquireImageANDROID(
    VkDevice device,
    VkImage image,
    int nativeFenceFd,
    VkSemaphore semaphore,
    VkFence fence);

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkQueueSignalReleaseImageANDROID(
    VkQueue queue,
    uint32_t waitSemaphoreCount,
    const VkSemaphore* pWaitSemaphores,
    VkImage image,
    int* pNativeFenceFd);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdClearAttachments(
    VkCommandBuffer commandBuffer,
    uint32_t attachmentCount,
    const VkClearAttachment* pAttachments,
    uint32_t rectCount,
    const VkClearRect* pRects);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyImage2KHR(
    VkCommandBuffer commandBuffer,
    const VkCopyImageInfo2* pCopyImageInfo);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyBufferToImage(
    VkCommandBuffer commandBuffer,
    VkBuffer srcBuffer,
    VkImage dstImage,
    VkImageLayout dstImageLayout,
    uint32_t regionCount,
    const VkBufferImageCopy* pRegions);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyBufferToImage2(
    VkCommandBuffer commandBuffer,
    const VkCopyBufferToImageInfo2* pCopyBufferToImageInfo);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyBufferToImage2KHR(
    VkCommandBuffer commandBuffer,
    const VkCopyBufferToImageInfo2* pCopyBufferToImageInfo);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyImageToBuffer(
    VkCommandBuffer commandBuffer,
    VkImage srcImage,
    VkImageLayout srcImageLayout,
    VkBuffer dstBuffer,
    uint32_t regionCount,
    const VkBufferImageCopy* pRegions);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyImageToBuffer2(
    VkCommandBuffer commandBuffer,
    const VkCopyImageToBufferInfo2* pCopyImageToBufferInfo);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyImageToBuffer2KHR(
    VkCommandBuffer commandBuffer,
    const VkCopyImageToBufferInfo2* pCopyImageToBufferInfo);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdResolveImage(
    VkCommandBuffer commandBuffer,
    VkImage srcImage,
    VkImageLayout srcImageLayout,
    VkImage dstImage,
    VkImageLayout dstImageLayout,
    uint32_t regionCount,
    const VkImageResolve* pRegions);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdResolveImage2(
    VkCommandBuffer commandBuffer,
    const VkResolveImageInfo2* pResolveImageInfo);

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdResolveImage2KHR(
    VkCommandBuffer commandBuffer,
    const VkResolveImageInfo2* pResolveImageInfo);

}  // namespace radv_fsr
