#include "fsr_wsi_common.h"

#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <unistd.h>

namespace radv_fsr {

namespace {

bool EnsureHalWsiCommandBufferLocked(HalWsiImageState& hal,
                                     const DeviceState& dev,
                                     uint32_t queueFamilyIndex) {
    if (hal.commandPool != VK_NULL_HANDLE && hal.commandPoolQueueFamily == queueFamilyIndex &&
        hal.cmdBuf != VK_NULL_HANDLE) {
        return true;
    }

    if (hal.commandPool != VK_NULL_HANDLE) {
        if (dev.destroyCommandPool) {
            dev.destroyCommandPool(dev.device, hal.commandPool, nullptr);
        }
        hal.commandPool = VK_NULL_HANDLE;
        hal.commandPoolQueueFamily = UINT32_MAX;
        hal.cmdBuf = VK_NULL_HANDLE;
        hal.cmdBufRecorded = false;
        hal.recordedSharpness = -1.0f;
        hal.recordedQueueFamily = UINT32_MAX;
    }

    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = queueFamilyIndex;
    if (!dev.createCommandPool ||
        dev.createCommandPool(dev.device, &poolInfo, nullptr, &hal.commandPool) != VK_SUCCESS) {
        LogError("vkCreateCommandPool failed for HAL WSI image");
        return false;
    }
    hal.commandPoolQueueFamily = queueFamilyIndex;

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = hal.commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;
    if (!dev.allocateCommandBuffers ||
        dev.allocateCommandBuffers(dev.device, &allocInfo, &hal.cmdBuf) != VK_SUCCESS) {
        LogError("vkAllocateCommandBuffers failed for HAL WSI image");
        dev.destroyCommandPool(dev.device, hal.commandPool, nullptr);
        hal.commandPool = VK_NULL_HANDLE;
        hal.commandPoolQueueFamily = UINT32_MAX;
        hal.cmdBuf = VK_NULL_HANDLE;
        hal.cmdBufRecorded = false;
        hal.recordedSharpness = -1.0f;
        hal.recordedQueueFamily = UINT32_MAX;
        return false;
    }
    return true;
}


}  // namespace

void DestroyHalWsiImageResources(HalWsiImageState& state,
                                 const VkAllocationCallbacks* pAllocator) {
    if (!state.device || state.device->device == VK_NULL_HANDLE) {
        return;
    }
    const DeviceState& dev = *state.device;
    std::unique_lock<std::shared_mutex> lifeLock(state.lifecycleMutex);
    std::lock_guard<std::mutex> lock(state.mutex);

    if (state.inFlightFence != VK_NULL_HANDLE && state.fencePending) {
        if (dev.waitForFences &&
            dev.waitForFences(
                dev.device, 1, &state.inFlightFence, VK_TRUE, kFenceWaitTimeoutNs) != VK_SUCCESS) {
            if (state.lastPresentQueue != VK_NULL_HANDLE && dev.queueWaitIdle) {
                dev.queueWaitIdle(state.lastPresentQueue);
            } else if (dev.deviceWaitIdle) {
                dev.deviceWaitIdle(dev.device);
            }
        }
        state.fencePending = false;
    }

    if (state.hasPresented) {
        if (state.lastPresentQueue != VK_NULL_HANDLE && dev.queueWaitIdle) {
            dev.queueWaitIdle(state.lastPresentQueue);
        } else if (dev.deviceWaitIdle) {
            dev.deviceWaitIdle(dev.device);
        }
        state.hasPresented = false;
        state.lastPresentQueue = VK_NULL_HANDLE;
    }

    if (state.inFlightFence != VK_NULL_HANDLE && dev.destroyFence) {
        dev.destroyFence(dev.device, state.inFlightFence, nullptr);
        state.inFlightFence = VK_NULL_HANDLE;
    }
    if (state.fsrDoneSemaphore != VK_NULL_HANDLE && dev.destroySemaphore) {
        dev.destroySemaphore(dev.device, state.fsrDoneSemaphore, nullptr);
        state.fsrDoneSemaphore = VK_NULL_HANDLE;
    }
    if (state.realStorageView != VK_NULL_HANDLE && dev.destroyImageView) {
        dev.destroyImageView(dev.device, state.realStorageView, nullptr);
        state.realStorageView = VK_NULL_HANDLE;
    }
    if (state.virtualSampleView != VK_NULL_HANDLE && dev.destroyImageView) {
        dev.destroyImageView(dev.device, state.virtualSampleView, nullptr);
        state.virtualSampleView = VK_NULL_HANDLE;
    }
    if (state.virtualImage != VK_NULL_HANDLE && dev.destroyImage) {
        DispatchTable::Instance().UnregisterImageMeta(state.virtualImage);
        DispatchTable::Instance().UnregisterVirtualImages({state.virtualImage});
        dev.destroyImage(dev.device, state.virtualImage, nullptr);
        state.virtualImage = VK_NULL_HANDLE;
    }
    if (state.upscalingRegistered) {
        state.upscalingRegistered = false;
        DispatchTable::Instance().DecrementUpscalingSwapchains();
    }

    DestroyFsrPoolAndViewsCommon(dev,
                                 state.commandPool,
                                 state.commandPoolQueueFamily,
                                 state.descriptorPool,
                                 state.rcasOutStorageView,
                                 state.rcasOutImage,
                                 state.easuOutSampleView,
                                 state.easuOutStorageView,
                                 state.easuOutImage,
                                 state.ownedMemoryBlocks);
    state.easuDescSet = VK_NULL_HANDLE;
    state.rcasDescSet = VK_NULL_HANDLE;
    state.cmdBuf = VK_NULL_HANDLE;

    if (state.realWsiImage != VK_NULL_HANDLE && dev.destroyImage) {
        const VkAllocationCallbacks* imgAlloc =
            state.hasCustomAllocator ? &state.customAllocator : pAllocator;
        dev.destroyImage(dev.device, state.realWsiImage, imgAlloc);
        state.realWsiImage = VK_NULL_HANDLE;
    }
}

namespace {

constexpr VkStructureType kVkStructureTypeSwapchainImageCreateInfoAndroid =
    static_cast<VkStructureType>(1000010001);
constexpr VkSwapchainImageUsageFlagsANDROID kVkSwapchainImageUsageSharedBitAndroid = 0x1u;

struct LocalSwapchainImageCreateInfoAndroid {
    VkStructureType sType;
    const void* pNext;
    VkSwapchainImageUsageFlagsANDROID usage;
};

template <typename QueryFn>
VkResult QueryGrallocUsageWithFsrFallback(const DeviceState& dev,
                                          VkFormat format,
                                          VkImageUsageFlags imageUsage,
                                          bool skipFsr,
                                          QueryFn&& queryFn) {
    if (!skipFsr && ConfigManager::Instance().IsEnabled() && dev.pipeline &&
        dev.pipeline->IsReady() && IsSupportedFsrFormat(format)) {
        const VkImageUsageFlags desired = imageUsage | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        if (format == VK_FORMAT_R8G8B8A8_UNORM ||
            (format == VK_FORMAT_R8G8B8A8_SRGB && dev.supportsExtendedUsage)) {
            const VkResult withStorage = queryFn(desired | VK_IMAGE_USAGE_STORAGE_BIT);
            if (withStorage == VK_SUCCESS) {
                return VK_SUCCESS;
            }
        }
        if ((imageUsage & VK_IMAGE_USAGE_TRANSFER_DST_BIT) == 0) {
            const VkResult withDst = queryFn(desired);
            if (withDst == VK_SUCCESS) {
                return VK_SUCCESS;
            }
        }
    }
    return queryFn(imageUsage);
}

}  // namespace

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkGetSwapchainGrallocUsageANDROID(
    VkDevice device,
    VkFormat format,
    VkImageUsageFlags imageUsage,
    int* grallocUsage) {
    ConfigManager::Instance().PollHotReload();
    auto dev = DispatchTable::Instance().GetDevice(device);
    if (!dev || !dev->getSwapchainGrallocUsageANDROID) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    return QueryGrallocUsageWithFsrFallback(
        *dev, format, imageUsage, false, [&](VkImageUsageFlags usage) {
            return dev->getSwapchainGrallocUsageANDROID(device, format, usage, grallocUsage);
        });
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkGetSwapchainGrallocUsage2ANDROID(
    VkDevice device,
    VkFormat format,
    VkImageUsageFlags imageUsage,
    VkSwapchainImageUsageFlagsANDROID swapchainImageUsage,
    uint64_t* grallocConsumerUsage,
    uint64_t* grallocProducerUsage) {
    ConfigManager::Instance().PollHotReload();
    auto dev = DispatchTable::Instance().GetDevice(device);
    if (!dev || !dev->getSwapchainGrallocUsage2ANDROID) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    const bool isSharedPresent =
        (swapchainImageUsage & kVkSwapchainImageUsageSharedBitAndroid) != 0u;
    return QueryGrallocUsageWithFsrFallback(
        *dev, format, imageUsage, isSharedPresent, [&](VkImageUsageFlags usage) {
            return dev->getSwapchainGrallocUsage2ANDROID(
                device, format, usage, swapchainImageUsage, grallocConsumerUsage,
                grallocProducerUsage);
        });
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkCreateImage(
    VkDevice device,
    const VkImageCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkImage* pImage) {
    DeviceState* dev = DispatchTable::Instance().GetDeviceRaw(device);
    if (!dev || !dev->createImage) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    if (!pCreateInfo || pCreateInfo->pNext == nullptr || !pImage) {
        const VkResult res = dev->createImage(device, pCreateInfo, pAllocator, pImage);
        if (dev->canEverUpscale && res == VK_SUCCESS && pCreateInfo && pImage &&
            *pImage != VK_NULL_HANDLE) {
            constexpr VkImageUsageFlags kCopyRelevantUsage =
                VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            if (pCreateInfo->tiling == VK_IMAGE_TILING_OPTIMAL &&
                pCreateInfo->imageType == VK_IMAGE_TYPE_2D &&
                pCreateInfo->samples == VK_SAMPLE_COUNT_1_BIT &&
                (pCreateInfo->usage & kCopyRelevantUsage) != 0u &&
                IsSupportedFsrFormat(pCreateInfo->format)) {
                DispatchTable::Instance().RegisterImageMeta(*pImage, device, pCreateInfo->format);
            }
        }
        return res;
    }
    auto recordCreatedImageMeta = [&](VkResult res) {
        if (dev->canEverUpscale && res == VK_SUCCESS && pCreateInfo && pImage &&
            *pImage != VK_NULL_HANDLE) {
            constexpr VkImageUsageFlags kCopyRelevantUsage =
                VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            const bool isFsr2dOptimal =
                (pCreateInfo->tiling == VK_IMAGE_TILING_OPTIMAL &&
                 pCreateInfo->imageType == VK_IMAGE_TYPE_2D &&
                 pCreateInfo->samples == VK_SAMPLE_COUNT_1_BIT &&
                 (pCreateInfo->usage & kCopyRelevantUsage) != 0u &&
                 IsSupportedFsrFormat(pCreateInfo->format));
            if (isFsr2dOptimal) {
                DispatchTable::Instance().RegisterImageMeta(*pImage, device, pCreateInfo->format);
            }
        }
    };
    if (FindPNextStruct(pCreateInfo->pNext, kVkStructureTypeNativeBufferAndroid) == nullptr) {
        const VkResult res = dev->createImage(device, pCreateInfo, pAllocator, pImage);
        recordCreatedImageMeta(res);
        return res;
    }

    const auto* scImgInfo = static_cast<const LocalSwapchainImageCreateInfoAndroid*>(
        FindPNextStruct(pCreateInfo->pNext, kVkStructureTypeSwapchainImageCreateInfoAndroid));
    const bool isSharedPresent =
        (scImgInfo != nullptr &&
         (scImgInfo->usage & kVkSwapchainImageUsageSharedBitAndroid) != 0u);

    ConfigManager::Instance().PollHotReload();
    const ConfigSnapshot cfg = ConfigManager::Instance().Snapshot();
    const bool pipelineReady = (dev->pipeline && dev->pipeline->IsReady());
    if (isSharedPresent || !cfg.enable || !pipelineReady || !dev->queueSignalReleaseImageANDROID ||
        !dev->acquireImageANDROID || pCreateInfo->imageType != VK_IMAGE_TYPE_2D ||
        pCreateInfo->mipLevels != 1u || pCreateInfo->arrayLayers != 1u ||
        pCreateInfo->samples != VK_SAMPLE_COUNT_1_BIT ||
        pCreateInfo->tiling != VK_IMAGE_TILING_OPTIMAL ||
        (pCreateInfo->flags & VK_IMAGE_CREATE_PROTECTED_BIT) != 0 ||
        pCreateInfo->extent.width < 64u || pCreateInfo->extent.height < 64u ||
        !IsSupportedFsrFormat(pCreateInfo->format)) {
        const VkResult res = dev->createImage(device, pCreateInfo, pAllocator, pImage);
        recordCreatedImageMeta(res);
        return res;
    }

    const auto* callerFmtList = static_cast<const VkImageFormatListCreateInfo*>(FindPNextStruct(
        pCreateInfo->pNext, VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO));
    const VkFormat fmt = pCreateInfo->format;
    const FsrFormatCaps capsInfo =
        EvaluateFsrFormatCaps(*dev, fmt, true, false, true, callerFmtList, true);
    const bool fallbackPathValid =
        capsInfo.useCopyForFallback || (capsInfo.canBlitFallbackFormat && capsInfo.bgrSrgbExtendedOk);
    if (!capsInfo.fsrFormatValid || (!capsInfo.directStorage && !fallbackPathValid)) {
        const VkResult res = dev->createImage(device, pCreateInfo, pAllocator, pImage);
        recordCreatedImageMeta(res);
        return res;
    }

    const bool halForceScale = IsHalForceScaleEnabled();
    const bool skippedVirtualDownscale = (cfg.scale < 0.99f && !halForceScale);
    const VkExtent2D displayExtent{pCreateInfo->extent.width, pCreateInfo->extent.height};
    const VkExtent2D renderExtent =
        (cfg.scale < 0.99f && halForceScale) ? ComputeScaledExtent(displayExtent, cfg.scale)
                                             : displayExtent;
    const bool isUpscaling =
        (renderExtent.width < displayExtent.width || renderExtent.height < displayExtent.height);

    bool directStorage = capsInfo.directStorage;
    VkImage realWsiImage = VK_NULL_HANDLE;
    VkImageView realStorageView = VK_NULL_HANDLE;
    VkResult realRes = VK_ERROR_INITIALIZATION_FAILED;

    std::array<VkFormat, 2> swapchainMutableFormats = {
        VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_R8G8B8A8_UNORM};
    VkImageFormatListCreateInfo realFmtListInfo{};
    realFmtListInfo.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO;
    realFmtListInfo.viewFormatCount = 2;
    realFmtListInfo.pViewFormats = swapchainMutableFormats.data();

    if (directStorage) {
        VkImageCreateInfo realInfo = *pCreateInfo;
        realInfo.usage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT;
        if (fmt == VK_FORMAT_R8G8B8A8_SRGB) {
            realInfo.flags |= VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
            if (dev->supportsExtendedUsage) {
                realInfo.flags |= VK_IMAGE_CREATE_EXTENDED_USAGE_BIT;
            }
            if (callerFmtList == nullptr && dev->supportsImageFormatList) {
                realFmtListInfo.pNext = const_cast<void*>(realInfo.pNext);
                realInfo.pNext = &realFmtListInfo;
            }
        }
        realRes = dev->createImage(device, &realInfo, pAllocator, &realWsiImage);
        if (realRes == VK_SUCCESS && realWsiImage != VK_NULL_HANDLE) {
            if (!CreateImageView2D(*dev, realWsiImage, VK_FORMAT_R8G8B8A8_UNORM, realStorageView)) {
                if (dev->destroyImage) {
                    dev->destroyImage(device, realWsiImage, pAllocator);
                }
                realWsiImage = VK_NULL_HANDLE;
                realStorageView = VK_NULL_HANDLE;
                realRes = VK_ERROR_FORMAT_NOT_SUPPORTED;
            }
        }
    }

    if (realRes != VK_SUCCESS && fallbackPathValid) {
        directStorage = false;
        VkImageCreateInfo realInfo = *pCreateInfo;
        realInfo.usage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        realRes = dev->createImage(device, &realInfo, pAllocator, &realWsiImage);
    }

    if (realRes != VK_SUCCESS || realWsiImage == VK_NULL_HANDLE) {
        const VkResult res = dev->createImage(device, pCreateInfo, pAllocator, pImage);
        recordCreatedImageMeta(res);
        return res;
    }

    auto devShared = DispatchTable::Instance().GetDevice(device);
    if (!devShared) {
        if (realStorageView != VK_NULL_HANDLE && dev->destroyImageView) {
            dev->destroyImageView(device, realStorageView, nullptr);
        }
        if (dev->destroyImage) {
            dev->destroyImage(device, realWsiImage, pAllocator);
        }
        return VK_ERROR_DEVICE_LOST;
    }

    auto hal = std::make_shared<HalWsiImageState>();
    hal->device = std::move(devShared);
    hal->realWsiImage = realWsiImage;
    hal->realStorageView = realStorageView;
    if (pAllocator != nullptr) {
        hal->hasCustomAllocator = true;
        hal->customAllocator = *pAllocator;
    }
    hal->renderExtent = renderExtent;
    hal->displayExtent = displayExtent;
    hal->isUpscaling = isUpscaling;
    hal->directStorage = directStorage;
    hal->useCopyForFallback = capsInfo.useCopyForFallback;
    hal->supportsTransferDst = true;
    hal->supportsBlitVirtualToReal = capsInfo.supportsBlitVirtualToReal;

    if (isUpscaling) {
        ComputeFsrEasuConstants(hal->easuPushConstants,
                                static_cast<float>(renderExtent.width),
                                static_cast<float>(renderExtent.height),
                                static_cast<float>(renderExtent.width),
                                static_cast<float>(renderExtent.height),
                                static_cast<float>(displayExtent.width),
                                static_cast<float>(displayExtent.height));
    }

    const VkImageUsageFlags virtualUsage =
        pCreateInfo->usage | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
        (isUpscaling ? VK_IMAGE_USAGE_TRANSFER_DST_BIT : 0u);
    const bool callerMutable = (pCreateInfo->flags & VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT) != 0;

    std::vector<VkImage> ownedImages;
    ownedImages.reserve(3);

    VkImageCreateFlags actualVirtualFlags = 0u;
    bool setupOk = CreateMutableVirtualImage(*dev,
                                             fmt,
                                             renderExtent,
                                             virtualUsage,
                                             callerMutable,
                                             pCreateInfo->sharingMode,
                                             pCreateInfo->queueFamilyIndexCount,
                                             pCreateInfo->pQueueFamilyIndices,
                                             callerFmtList,
                                             hal->virtualImage,
                                             &actualVirtualFlags);
    if (setupOk) {
        ownedImages.push_back(hal->virtualImage);
    }

    if (setupOk && isUpscaling) {
        if (!CreateImageOnly(*dev,
                             displayExtent,
                             VK_FORMAT_R8G8B8A8_UNORM,
                             VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                             false,
                             hal->easuOutImage)) {
            setupOk = false;
        } else {
            ownedImages.push_back(hal->easuOutImage);
        }
    }

    if (setupOk && !directStorage) {
        const VkFormat rcasFmt =
            (fmt == VK_FORMAT_B8G8R8A8_SRGB) ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
        if (!CreateImageOnly(*dev,
                             displayExtent,
                             rcasFmt,
                             VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                             (fmt == VK_FORMAT_B8G8R8A8_SRGB),
                             hal->rcasOutImage)) {
            setupOk = false;
        } else {
            ownedImages.push_back(hal->rcasOutImage);
        }
    }

    if (setupOk && !AllocateAndBindImageBatch(*dev, ownedImages, hal->ownedMemoryBlocks)) {
        setupOk = false;
    }

    if (setupOk &&
        !CreateImageView2D(*dev, hal->virtualImage, capsInfo.sampleViewFmt, hal->virtualSampleView)) {
        setupOk = false;
    }
    if (setupOk && isUpscaling) {
        if (!CreateImageView2D(
                *dev, hal->easuOutImage, VK_FORMAT_R8G8B8A8_UNORM, hal->easuOutStorageView) ||
            !CreateImageView2D(
                *dev, hal->easuOutImage, VK_FORMAT_R8G8B8A8_UNORM, hal->easuOutSampleView)) {
            setupOk = false;
        }
    }
    if (setupOk && !directStorage) {
        if (!CreateImageView2D(
                *dev, hal->rcasOutImage, VK_FORMAT_R8G8B8A8_UNORM, hal->rcasOutStorageView)) {
            setupOk = false;
        }
    }

    const uint32_t setsNeeded = isUpscaling ? 2u : 1u;
    if (setupOk) {
        VkDescriptorPoolSize poolSizes[2]{};
        poolSizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        poolSizes[0].descriptorCount = setsNeeded;
        poolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        poolSizes[1].descriptorCount = setsNeeded;

        VkDescriptorPoolCreateInfo dpInfo{};
        dpInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        dpInfo.maxSets = setsNeeded;
        dpInfo.poolSizeCount = 2;
        dpInfo.pPoolSizes = poolSizes;
        if (!dev->createDescriptorPool ||
            dev->createDescriptorPool(device, &dpInfo, nullptr, &hal->descriptorPool) != VK_SUCCESS) {
            setupOk = false;
        }
    }

    if (setupOk) {
        std::array<VkDescriptorSetLayout, 2> layouts = {
            dev->pipeline->DescriptorSetLayout(), dev->pipeline->DescriptorSetLayout()};
        std::array<VkDescriptorSet, 2> descSets = {VK_NULL_HANDLE, VK_NULL_HANDLE};
        VkDescriptorSetAllocateInfo dsAlloc{};
        dsAlloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dsAlloc.descriptorPool = hal->descriptorPool;
        dsAlloc.descriptorSetCount = setsNeeded;
        dsAlloc.pSetLayouts = layouts.data();
        if (!dev->allocateDescriptorSets ||
            dev->allocateDescriptorSets(device, &dsAlloc, descSets.data()) != VK_SUCCESS) {
            setupOk = false;
        } else if (isUpscaling) {
            hal->easuDescSet = descSets[0];
            hal->rcasDescSet = descSets[1];
        } else {
            hal->rcasDescSet = descSets[0];
        }
    }

    if (setupOk) {
        const VkImageView rcasOutView =
            directStorage ? hal->realStorageView : hal->rcasOutStorageView;
        if (isUpscaling) {
            UpdateFsrDescriptorSet(*dev,
                                   hal->easuDescSet,
                                   dev->pipeline->Sampler(),
                                   hal->virtualSampleView,
                                   hal->easuOutStorageView);
            UpdateFsrDescriptorSet(*dev,
                                   hal->rcasDescSet,
                                   dev->pipeline->Sampler(),
                                   hal->easuOutSampleView,
                                   rcasOutView);
        } else {
            UpdateFsrDescriptorSet(*dev,
                                   hal->rcasDescSet,
                                   dev->pipeline->Sampler(),
                                   hal->virtualSampleView,
                                   rcasOutView);
        }

        VkSemaphoreCreateInfo semInfo{};
        semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        VkFenceCreateInfo fenceInfo{};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        if (!dev->createSemaphore || !dev->createFence ||
            dev->createSemaphore(device, &semInfo, nullptr, &hal->fsrDoneSemaphore) != VK_SUCCESS ||
            dev->createFence(device, &fenceInfo, nullptr, &hal->inFlightFence) != VK_SUCCESS) {
            setupOk = false;
        }
    }

    if (!setupOk) {
        LogWarn("HAL WSI virtual image setup failed; returning real ANB image as Passthrough");
        const VkImage passthroughImg = hal->realWsiImage;
        hal->realWsiImage = VK_NULL_HANDLE;
        DestroyHalWsiImageResources(*hal, pAllocator);
        *pImage = passthroughImg;
        recordCreatedImageMeta(VK_SUCCESS);
        return VK_SUCCESS;
    }

    DispatchTable::Instance().AddHalWsiImage(hal->virtualImage, hal);
    if (isUpscaling) {
        DispatchTable::Instance().RegisterImageMeta(hal->virtualImage, device, fmt);
        hal->upscalingRegistered = true;
        DispatchTable::Instance().IncrementUpscalingSwapchains();
        DispatchTable::Instance().RegisterVirtualImages(
            device, {hal->virtualImage}, renderExtent, displayExtent, true,
            actualVirtualFlags, virtualUsage);
    }

    if (skippedVirtualDownscale) {
        LogInfo("HAL WSI FSR image created: RCAS-Only %ux%u (HAL_ANB skips virtual downscale "
                "from %.2f to avoid offscreen downscale->upscale penalty; use launcher "
                "resolution scaling or set RADV_FSR_HAL_FORCE_SCALE=1, fmt=%d, "
                "directStorage=%d, %s/%s)",
                displayExtent.width,
                displayExtent.height,
                cfg.scale,
                static_cast<int>(fmt),
                directStorage ? 1 : 0,
                dev->pipeline->IsUsingFp16() ? "FP16" : "FP32",
                dev->pipeline->IsUsingWave32() ? "Wave32" : "DefaultWave");
    } else {
        LogInfo("HAL WSI FSR image created: %s %ux%u -> %ux%u (fmt=%d, directStorage=%d, %s/%s)",
                isUpscaling ? "EASU+RCAS" : "RCAS-Only",
                renderExtent.width,
                renderExtent.height,
                displayExtent.width,
                displayExtent.height,
                static_cast<int>(fmt),
                directStorage ? 1 : 0,
                dev->pipeline->IsUsingFp16() ? "FP16" : "FP32",
                dev->pipeline->IsUsingWave32() ? "Wave32" : "DefaultWave");
    }
    *pImage = hal->virtualImage;
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL Hook_vkDestroyImage(
    VkDevice device,
    VkImage image,
    const VkAllocationCallbacks* pAllocator) {
    if (image == VK_NULL_HANDLE) {
        return;
    }
    DispatchTable::Instance().UnregisterImageMeta(image);
    if (auto hal = DispatchTable::Instance().RemoveHalWsiImage(image)) {
        DestroyHalWsiImageResources(*hal, pAllocator);
        return;
    }
    DeviceState* dev = DispatchTable::Instance().GetDeviceRaw(device);
    if (dev && dev->destroyImage) {
        dev->destroyImage(device, image, pAllocator);
    }
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkAcquireImageANDROID(
    VkDevice device,
    VkImage image,
    int nativeFenceFd,
    VkSemaphore semaphore,
    VkFence fence) {
    auto closeNativeFd = [&]() {
        if (nativeFenceFd >= 0) {
            close(nativeFenceFd);
            nativeFenceFd = -1;
        }
    };
    DeviceState* dev = DispatchTable::Instance().GetDeviceRaw(device);
    if (!dev || !dev->acquireImageANDROID) {
        closeNativeFd();
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    VkImage targetImage = image;
    auto hal = DispatchTable::Instance().GetHalWsiImage(image);
    std::shared_lock<std::shared_mutex> lifeLock;
    std::unique_lock<std::mutex> fenceLock;
    if (hal) {
        lifeLock = std::shared_lock<std::shared_mutex>(hal->lifecycleMutex);
        // Strict lock order: lifecycleMutex -> fenceMutex -> mutex.
        fenceLock = std::unique_lock<std::mutex>(hal->fenceMutex);
        VkFence slotFence = VK_NULL_HANDLE;
        {
            std::lock_guard<std::mutex> lock(hal->mutex);
            if (hal->realWsiImage == VK_NULL_HANDLE) {
                closeNativeFd();
                return VK_ERROR_OUT_OF_DATE_KHR;
            }
            targetImage = hal->realWsiImage;
            if (hal->fencePending && hal->inFlightFence != VK_NULL_HANDLE && dev->waitForFences) {
                slotFence = hal->inFlightFence;
            }
        }
        if (slotFence != VK_NULL_HANDLE) {
            // Bounded wait ensures virtualImage is idle before the next frame renders into it
            // (prevents WAR/layout races under IMMEDIATE present mode).
            VkResult waitRes =
                dev->waitForFences(dev->device, 1, &slotFence, VK_TRUE, kFenceWaitTimeoutNs);
            if (waitRes == VK_TIMEOUT) {
                waitRes =
                    dev->waitForFences(dev->device, 1, &slotFence, VK_TRUE, kFenceWaitTimeoutNs);
            }
            if (waitRes == VK_SUCCESS) {
                std::lock_guard<std::mutex> lock(hal->mutex);
                if (hal->fencePending && hal->inFlightFence == slotFence) {
                    if (dev->resetFences) {
                        dev->resetFences(dev->device, 1, &slotFence);
                    }
                    hal->fencePending = false;
                }
            } else {
                LogError("vkWaitForFences failed (%d) in HAL acquire hook",
                         static_cast<int>(waitRes));
                closeNativeFd();
                return (waitRes == VK_TIMEOUT) ? VK_ERROR_DEVICE_LOST : waitRes;
            }
        }
        fenceLock.unlock();
    }
    return dev->acquireImageANDROID(device, targetImage, nativeFenceFd, semaphore, fence);
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkQueueSignalReleaseImageANDROID(
    VkQueue queue,
    uint32_t waitSemaphoreCount,
    const VkSemaphore* pWaitSemaphores,
    VkImage image,
    int* pNativeFenceFd) {
    auto hal = DispatchTable::Instance().GetHalWsiImage(image);
    auto qState = DispatchTable::Instance().GetQueue(queue);

    if (!hal) {
        if (!qState || !qState->device || !qState->device->queueSignalReleaseImageANDROID) {
            if (pNativeFenceFd != nullptr) {
                *pNativeFenceFd = -1;
            }
            return VK_ERROR_INITIALIZATION_FAILED;
        }
        return qState->device->queueSignalReleaseImageANDROID(
            queue, waitSemaphoreCount, pWaitSemaphores, image, pNativeFenceFd);
    }

    if (!hal->device || !hal->device->queueSignalReleaseImageANDROID) {
        if (pNativeFenceFd != nullptr) {
            *pNativeFenceFd = -1;
        }
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    ConfigManager::Instance().PollHotReload();
    const ConfigSnapshot cfg = ConfigManager::Instance().Snapshot();
    const DeviceState& dev = *hal->device;

    uint32_t qFamilyIndex = dev.defaultComputeQueueFamily;
    VkQueueFlags qFlags = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT | VK_QUEUE_TRANSFER_BIT;
    if (qState) {
        qFamilyIndex = qState->queueFamilyIndex;
        qFlags = 0;
        if (qState->supportsGraphics) {
            qFlags |= VK_QUEUE_GRAPHICS_BIT;
        }
        if (qState->supportsCompute) {
            qFlags |= VK_QUEUE_COMPUTE_BIT;
        }
        if (qState->supportsTransfer) {
            qFlags |= VK_QUEUE_TRANSFER_BIT;
        }
    } else if (dev.physicalDevice && qFamilyIndex < dev.physicalDevice->queueFamilies.size()) {
        qFlags = dev.physicalDevice->queueFamilies[qFamilyIndex].queueFlags;
    }

    // Strict lock order: lifecycleMutex -> fenceMutex -> mutex.
    std::shared_lock<std::shared_mutex> lifeLock(hal->lifecycleMutex);
    std::unique_lock<std::mutex> fLock(hal->fenceMutex);

    VkFence pendingFence = VK_NULL_HANDLE;
    VkImage realWsiImg = VK_NULL_HANDLE;
    VkSemaphore doneSem = VK_NULL_HANDLE;
    VkFence submittedFence = VK_NULL_HANDLE;
    {
        std::unique_lock<std::mutex> lock(hal->mutex);
        if (hal->realWsiImage == VK_NULL_HANDLE || hal->virtualImage == VK_NULL_HANDLE) {
            if (pNativeFenceFd != nullptr) {
                *pNativeFenceFd = -1;
            }
            return VK_ERROR_OUT_OF_DATE_KHR;
        }
        if (hal->inFlightFence != VK_NULL_HANDLE && hal->fencePending) {
            pendingFence = hal->inFlightFence;
            if (dev.waitForFences) {
                lock.unlock();
                VkResult waitRes =
                    dev.waitForFences(dev.device, 1, &pendingFence, VK_TRUE, kFenceWaitTimeoutNs);
                if (waitRes == VK_TIMEOUT) {
                    waitRes = dev.waitForFences(
                        dev.device, 1, &pendingFence, VK_TRUE, kFenceWaitTimeoutNs);
                }
                if (waitRes != VK_SUCCESS) {
                    LogError("vkWaitForFences failed (%d) in HAL release hook",
                             static_cast<int>(waitRes));
                    if (pNativeFenceFd != nullptr) {
                        *pNativeFenceFd = -1;
                    }
                    return (waitRes == VK_TIMEOUT) ? VK_ERROR_DEVICE_LOST : waitRes;
                }
                lock.lock();
                if (hal->realWsiImage == VK_NULL_HANDLE || hal->virtualImage == VK_NULL_HANDLE) {
                    if (pNativeFenceFd != nullptr) {
                        *pNativeFenceFd = -1;
                    }
                    return VK_ERROR_OUT_OF_DATE_KHR;
                }
            }
        }
        if (pendingFence != VK_NULL_HANDLE && hal->fencePending &&
            hal->inFlightFence == pendingFence) {
            if (dev.resetFences) {
                dev.resetFences(dev.device, 1, &pendingFence);
            }
            hal->fencePending = false;
        }

        const Fsr1Pipeline* pipe = dev.pipeline.get();
        const bool sameExtent = (hal->renderExtent.width == hal->displayExtent.width &&
                                 hal->renderExtent.height == hal->displayExtent.height);
        const bool canCopyFallback =
            sameExtent && hal->supportsTransferDst &&
            ((qFlags & (VK_QUEUE_TRANSFER_BIT | VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) !=
             0);
        const bool canBlitFallback =
            hal->supportsTransferDst && hal->supportsBlitVirtualToReal &&
            ((qFlags & VK_QUEUE_GRAPHICS_BIT) != 0);
        const bool canTransferFallback = canCopyFallback || canBlitFallback;
        const bool runCompute =
            (cfg.enable || !canTransferFallback) && ((qFlags & VK_QUEUE_COMPUTE_BIT) != 0) &&
            (hal->directStorage || hal->useCopyForFallback ||
             ((qFlags & VK_QUEUE_GRAPHICS_BIT) != 0)) &&
            pipe != nullptr && pipe->IsReady();

        if (!runCompute && !canTransferFallback) {
            LogError("HAL WSI release failed: no valid FSR compute or transfer fallback on queue family %u",
                     qFamilyIndex);
            if (pNativeFenceFd != nullptr) {
                *pNativeFenceFd = -1;
            }
            return VK_ERROR_OUT_OF_DATE_KHR;
        }
        if (!EnsureHalWsiCommandBufferLocked(*hal, dev, qFamilyIndex) ||
            (hal->fsrDoneSemaphore == VK_NULL_HANDLE &&
             !RecreateSemaphoreChecked(dev, hal->fsrDoneSemaphore))) {
            LogError("HAL WSI release failed: command buffer or semaphore unavailable");
            if (pNativeFenceFd != nullptr) {
                *pNativeFenceFd = -1;
            }
            return VK_ERROR_OUT_OF_DATE_KHR;
        }

        const bool needRecord =
            !hal->cmdBufRecorded || hal->recordedRunCompute != runCompute ||
            hal->recordedQueueFamily != qFamilyIndex ||
            std::fabs(hal->recordedSharpness - cfg.sharpness) > 0.0005f;
        if (needRecord) {
            VkCommandBufferBeginInfo beginInfo{};
            beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
            if (dev.beginCommandBuffer(hal->cmdBuf, &beginInfo) != VK_SUCCESS) {
                hal->cmdBufRecorded = false;
                LogError("HAL WSI release failed: vkBeginCommandBuffer failed");
                if (pNativeFenceFd != nullptr) {
                    *pNativeFenceFd = -1;
                }
                return VK_ERROR_OUT_OF_DATE_KHR;
            }

            FsrPresentExecParams exec{};
            exec.cmdBuf = hal->cmdBuf;
            exec.virtualImage = hal->virtualImage;
            exec.realImage = hal->realWsiImage;
            exec.easuOutImage = hal->easuOutImage;
            exec.rcasOutImage = hal->rcasOutImage;
            exec.easuDescSet = hal->easuDescSet;
            exec.rcasDescSet = hal->rcasDescSet;
            exec.renderExtent = hal->renderExtent;
            exec.displayExtent = hal->displayExtent;
            exec.isUpscaling = hal->isUpscaling;
            exec.directStorage = hal->directStorage;
            exec.useCopyForFallback = hal->useCopyForFallback;
            exec.canCopyFallback = canCopyFallback;
            exec.runCompute = runCompute;
            exec.easuPushConstants = &hal->easuPushConstants;
            exec.sharpness = cfg.sharpness;
            exec.queueFlags = qFlags;
            RecordFsrPresentCommands(dev, pipe, exec);

            if (dev.endCommandBuffer(hal->cmdBuf) != VK_SUCCESS) {
                hal->cmdBufRecorded = false;
                LogError("HAL WSI release failed: vkEndCommandBuffer failed");
                if (pNativeFenceFd != nullptr) {
                    *pNativeFenceFd = -1;
                }
                return VK_ERROR_OUT_OF_DATE_KHR;
            }
            hal->cmdBufRecorded = true;
            hal->recordedRunCompute = runCompute;
            hal->recordedSharpness = cfg.sharpness;
            hal->recordedQueueFamily = qFamilyIndex;
        }

        VkPipelineStageFlags halWaitStage = 0;
        if ((qFlags & VK_QUEUE_GRAPHICS_BIT) != 0u) {
            halWaitStage |= VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        }
        if ((qFlags & VK_QUEUE_COMPUTE_BIT) != 0u) {
            halWaitStage |= VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        }
        if ((qFlags & (VK_QUEUE_TRANSFER_BIT | VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) !=
            0u) {
            halWaitStage |= VK_PIPELINE_STAGE_TRANSFER_BIT;
        }
        if (halWaitStage == 0u) {
            halWaitStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        }
        const uint32_t safeWaitCount = (pWaitSemaphores != nullptr) ? waitSemaphoreCount : 0u;
        SmallScratchBuffer<VkPipelineStageFlags, 8> waitStages(safeWaitCount);
        for (uint32_t i = 0; i < safeWaitCount; ++i) {
            waitStages.ptr[i] = halWaitStage;
        }

        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.waitSemaphoreCount = safeWaitCount;
        submitInfo.pWaitSemaphores = (safeWaitCount > 0) ? pWaitSemaphores : nullptr;
        submitInfo.pWaitDstStageMask = (safeWaitCount > 0) ? waitStages.ptr : nullptr;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &hal->cmdBuf;
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = &hal->fsrDoneSemaphore;

        const VkResult submitRes = dev.queueSubmit(queue, 1, &submitInfo, hal->inFlightFence);
        if (submitRes != VK_SUCCESS) {
            LogError("vkQueueSubmit failed (%d) in HAL release hook", static_cast<int>(submitRes));
            if (pNativeFenceFd != nullptr) {
                *pNativeFenceFd = -1;
            }
            return (submitRes == VK_ERROR_DEVICE_LOST) ? VK_ERROR_DEVICE_LOST
                                                       : VK_ERROR_OUT_OF_DATE_KHR;
        }

        hal->fencePending = (hal->inFlightFence != VK_NULL_HANDLE);
        hal->lastPresentQueue = queue;
        hal->hasPresented = true;
        realWsiImg = hal->realWsiImage;
        doneSem = hal->fsrDoneSemaphore;
        submittedFence = hal->inFlightFence;
    }

    // Release hal->mutex before blocking HAL release / fence wait / queueWaitIdle calls.
    const VkResult relRes = dev.queueSignalReleaseImageANDROID(
        queue, 1, &doneSem, realWsiImg, pNativeFenceFd);
    if (relRes != VK_SUCCESS) {
        bool waitedOk = false;
        if (submittedFence != VK_NULL_HANDLE && dev.waitForFences) {
            waitedOk = (dev.waitForFences(
                            dev.device, 1, &submittedFence, VK_TRUE, kFenceWaitTimeoutNs) ==
                        VK_SUCCESS);
        }
        bool idleOk = false;
        if (!waitedOk) {
            if (queue != VK_NULL_HANDLE && dev.queueWaitIdle) {
                idleOk = (dev.queueWaitIdle(queue) == VK_SUCCESS);
            } else if (dev.deviceWaitIdle) {
                idleOk = (dev.deviceWaitIdle(dev.device) == VK_SUCCESS);
            }
        }
        // Wait outside hal->mutex so concurrent teardown/acquire paths are never blocked.
        if (waitedOk) {
            if (queue != VK_NULL_HANDLE && dev.queueWaitIdle) {
                dev.queueWaitIdle(queue);
            } else if (dev.deviceWaitIdle) {
                dev.deviceWaitIdle(dev.device);
            }
        }
        std::lock_guard<std::mutex> lock(hal->mutex);
        if ((waitedOk || idleOk) && hal->fencePending && hal->inFlightFence == submittedFence) {
            if (dev.resetFences && submittedFence != VK_NULL_HANDLE) {
                dev.resetFences(dev.device, 1, &submittedFence);
            }
            hal->fencePending = false;
        }
        if (!hal->fencePending && hal->fsrDoneSemaphore == doneSem &&
            doneSem != VK_NULL_HANDLE && dev.destroySemaphore && dev.createSemaphore) {
            if (!RecreateSemaphoreChecked(dev, hal->fsrDoneSemaphore)) {
                dev.destroySemaphore(dev.device, hal->fsrDoneSemaphore, nullptr);
                hal->fsrDoneSemaphore = VK_NULL_HANDLE;
            }
        }
    }
    return relRes;
}


}  // namespace radv_fsr
