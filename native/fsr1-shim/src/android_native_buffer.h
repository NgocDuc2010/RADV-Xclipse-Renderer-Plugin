#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>

namespace radv_fsr {

// Standard AOSP VK_ANDROID_native_buffer constants and ABI prototypes.
// Note: We never dereference VkNativeBufferANDROID fields past VkBaseInStructure::sType
// so the shim remains binary-compatible across Android 10-17 gralloc revisions.
constexpr const char* kVkAndroidNativeBufferExtName = "VK_ANDROID_native_buffer";

constexpr VkStructureType kVkStructureTypeNativeBufferAndroid =
    static_cast<VkStructureType>(1000010000);

using VkSwapchainImageUsageFlagsANDROID = VkFlags;

using PFN_vkGetSwapchainGrallocUsageANDROID = VkResult(VKAPI_PTR*)(
    VkDevice device,
    VkFormat format,
    VkImageUsageFlags imageUsage,
    int* grallocUsage);

using PFN_vkGetSwapchainGrallocUsage2ANDROID = VkResult(VKAPI_PTR*)(
    VkDevice device,
    VkFormat format,
    VkImageUsageFlags imageUsage,
    VkSwapchainImageUsageFlagsANDROID swapchainImageUsage,
    uint64_t* grallocConsumerUsage,
    uint64_t* grallocProducerUsage);

using PFN_vkAcquireImageANDROID = VkResult(VKAPI_PTR*)(
    VkDevice device,
    VkImage image,
    int nativeFenceFd,
    VkSemaphore semaphore,
    VkFence fence);

using PFN_vkQueueSignalReleaseImageANDROID = VkResult(VKAPI_PTR*)(
    VkQueue queue,
    uint32_t waitSemaphoreCount,
    const VkSemaphore* pWaitSemaphores,
    VkImage image,
    int* pNativeFenceFd);

}  // namespace radv_fsr
