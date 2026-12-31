#include "fsr_wsi_common.h"

namespace radv_fsr {

namespace {

bool EnsureSwapchainCommandBuffersLocked(SwapchainState& sc,
                                         const DeviceState& dev,
                                         uint32_t queueFamilyIndex) {
    if (sc.commandPool != VK_NULL_HANDLE && sc.commandPoolQueueFamily == queueFamilyIndex) {
        return true;
    }

    if (sc.commandPool != VK_NULL_HANDLE) {
        if (dev.destroyCommandPool) {
            dev.destroyCommandPool(dev.device, sc.commandPool, nullptr);
        }
        sc.commandPool = VK_NULL_HANDLE;
        sc.commandPoolQueueFamily = UINT32_MAX;
        for (auto& slot : sc.slots) {
            slot.cmdBuf = VK_NULL_HANDLE;
            slot.cmdBufRecorded = false;
            slot.recordedSharpness = -1.0f;
            slot.recordedQueueFamily = UINT32_MAX;
        }
    }

    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = queueFamilyIndex;

    if (dev.createCommandPool(dev.device, &poolInfo, nullptr, &sc.commandPool) != VK_SUCCESS) {
        LogError("vkCreateCommandPool failed for swapchain");
        return false;
    }
    sc.commandPoolQueueFamily = queueFamilyIndex;

    std::vector<VkCommandBuffer> cmds(sc.slots.size(), VK_NULL_HANDLE);
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = sc.commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = static_cast<uint32_t>(cmds.size());

    if (dev.allocateCommandBuffers(dev.device, &allocInfo, cmds.data()) != VK_SUCCESS) {
        LogError("vkAllocateCommandBuffers failed for swapchain");
        dev.destroyCommandPool(dev.device, sc.commandPool, nullptr);
        sc.commandPool = VK_NULL_HANDLE;
        sc.commandPoolQueueFamily = UINT32_MAX;
        return false;
    }

    for (size_t i = 0; i < sc.slots.size(); ++i) {
        sc.slots[i].cmdBuf = cmds[i];
        sc.slots[i].cmdBufRecorded = false;
        sc.slots[i].recordedSharpness = -1.0f;
        sc.slots[i].recordedQueueFamily = UINT32_MAX;
    }
    return true;
}

VkResult ProcessVirtualSwapchainPresent(SwapchainState& sc,
                                        const DeviceState& dev,
                                        const QueueState* queueState,
                                        VkQueue queue,
                                        uint32_t imageIndex,
                                        const ConfigSnapshot& cfg,
                                        uint32_t appWaitSemCount,
                                        const VkSemaphore* appWaitSems,
                                        VkSemaphore& outSignalSemaphore,
                                        VkFence* outSubmittedFence,
                                        bool& outNotifySuboptimal) {
    outSignalSemaphore = VK_NULL_HANDLE;
    outNotifySuboptimal = false;
    if (outSubmittedFence != nullptr) {
        *outSubmittedFence = VK_NULL_HANDLE;
    }
    if (imageIndex >= sc.slots.size() || !queueState) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    // Strict lock order everywhere: lifecycleMutex (held by caller) -> fenceMutex (ascending index) -> sc.mutex.
    bool needAllSlots = false;
    size_t slotCount = 0;
    std::unique_lock<std::mutex> singleFenceLock;
    std::vector<std::unique_lock<std::mutex>> allFenceLocks;
    std::vector<VkFence> pendingFences;

    for (int attempt = 0; attempt < 4; ++attempt) {
        singleFenceLock = std::unique_lock<std::mutex>();
        allFenceLocks.clear();
        pendingFences.clear();

        {
            std::lock_guard<std::mutex> lock(sc.mutex);
            slotCount = sc.slots.size();
            if (imageIndex >= slotCount) {
                return VK_ERROR_INITIALIZATION_FAILED;
            }
            needAllSlots =
                (attempt > 0) ||
                (sc.lastPresentQueue != VK_NULL_HANDLE && sc.lastPresentQueue != queue) ||
                (sc.commandPool != VK_NULL_HANDLE &&
                 sc.commandPoolQueueFamily != queueState->queueFamilyIndex);
        }

        if (needAllSlots) {
            allFenceLocks.reserve(slotCount);
            for (size_t i = 0; i < slotCount; ++i) {
                if (sc.slots[i].fenceMutex) {
                    allFenceLocks.emplace_back(*sc.slots[i].fenceMutex);
                }
            }
        } else if (sc.slots[imageIndex].fenceMutex) {
            singleFenceLock = std::unique_lock<std::mutex>(*sc.slots[imageIndex].fenceMutex);
        }

        VkFence singlePendingFence = VK_NULL_HANDLE;
        std::unique_lock<std::mutex> lock(sc.mutex);
        const bool queueOrFamilyChanged =
            (sc.lastPresentQueue != VK_NULL_HANDLE && sc.lastPresentQueue != queue) ||
            (sc.commandPool != VK_NULL_HANDLE &&
             sc.commandPoolQueueFamily != queueState->queueFamilyIndex);
        if (!needAllSlots && queueOrFamilyChanged) {
            continue;
        }
        if (needAllSlots) {
            for (const auto& s : sc.slots) {
                if (s.inFlightFence != VK_NULL_HANDLE && s.fencePending) {
                    pendingFences.push_back(s.inFlightFence);
                }
            }
        } else {
            const auto& slot = sc.slots[imageIndex];
            if (slot.inFlightFence != VK_NULL_HANDLE && slot.fencePending) {
                singlePendingFence = slot.inFlightFence;
            }
        }

        const VkFence* waitPtr =
            needAllSlots ? pendingFences.data()
                         : ((singlePendingFence != VK_NULL_HANDLE) ? &singlePendingFence : nullptr);
        const uint32_t waitCount =
            needAllSlots ? static_cast<uint32_t>(pendingFences.size())
                         : ((singlePendingFence != VK_NULL_HANDLE) ? 1u : 0u);
        if (waitCount > 0u && dev.waitForFences) {
            lock.unlock();
            VkResult waitRes =
                dev.waitForFences(dev.device, waitCount, waitPtr, VK_TRUE, kFenceWaitTimeoutNs);
            if (waitRes == VK_TIMEOUT) {
                waitRes =
                    dev.waitForFences(dev.device, waitCount, waitPtr, VK_TRUE, kFenceWaitTimeoutNs);
            }
            if (waitRes != VK_SUCCESS) {
                LogError("vkWaitForFences failed (%d) in FSR present hook",
                         static_cast<int>(waitRes));
                return (waitRes == VK_TIMEOUT) ? VK_ERROR_DEVICE_LOST : waitRes;
            }
            lock.lock();
        }
        if (waitCount > 0u) {
            if (dev.resetFences) {
                dev.resetFences(dev.device, waitCount, waitPtr);
            }
            if (needAllSlots) {
                for (auto& s : sc.slots) {
                    s.fencePending = false;
                }
            } else {
                sc.slots[imageIndex].fencePending = false;
            }
        }

        const bool stillChanged =
            (sc.lastPresentQueue != VK_NULL_HANDLE && sc.lastPresentQueue != queue) ||
            (sc.commandPool != VK_NULL_HANDLE &&
             sc.commandPoolQueueFamily != queueState->queueFamilyIndex);
        if (!needAllSlots && stillChanged) {
            continue;
        }

    if (!EnsureSwapchainCommandBuffersLocked(sc, dev, queueState->queueFamilyIndex)) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    SwapchainImageSlot& slot = sc.slots[imageIndex];
    if (slot.fsrDoneSemaphore == VK_NULL_HANDLE &&
        !RecreateSemaphoreChecked(dev, slot.fsrDoneSemaphore)) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    const Fsr1Pipeline* pipe = dev.pipeline.get();
    const bool sameExtent = (sc.renderExtent.width == sc.displayExtent.width &&
                             sc.renderExtent.height == sc.displayExtent.height);
    const bool canCopyFallback =
        sameExtent && sc.supportsTransferDst &&
        (queueState->supportsTransfer || queueState->supportsGraphics || queueState->supportsCompute);
    const bool canBlitFallback =
        sc.supportsTransferDst && sc.supportsBlitVirtualToReal && queueState->supportsGraphics;
    const bool canTransferFallback = canCopyFallback || canBlitFallback;
    const bool runCompute =
        (cfg.enable || !canTransferFallback) && queueState->supportsCompute &&
        (sc.directStorage || sc.useCopyForFallback || queueState->supportsGraphics) &&
        pipe != nullptr && pipe->IsReady();

    if (!runCompute && !canTransferFallback) {
        LogError("No valid compute or transfer path for virtual swapchain present");
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    const bool needRecord =
        !slot.cmdBufRecorded || slot.recordedRunCompute != runCompute ||
        slot.recordedQueueFamily != queueState->queueFamilyIndex ||
        std::fabs(slot.recordedSharpness - cfg.sharpness) > 0.0005f;
    if (needRecord) {
        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        if (dev.beginCommandBuffer(slot.cmdBuf, &beginInfo) != VK_SUCCESS) {
            slot.cmdBufRecorded = false;
            return VK_ERROR_INITIALIZATION_FAILED;
        }

        FsrPresentExecParams exec{};
        exec.cmdBuf = slot.cmdBuf;
        exec.virtualImage = slot.virtualImage;
        exec.realImage = slot.realImage;
        exec.easuOutImage = sc.easuOutImage;
        exec.rcasOutImage = sc.rcasOutImage;
        exec.easuDescSet = slot.easuDescSet;
        exec.rcasDescSet = slot.rcasDescSet;
        exec.renderExtent = sc.renderExtent;
        exec.displayExtent = sc.displayExtent;
        exec.isUpscaling = sc.isUpscaling;
        exec.directStorage = sc.directStorage;
        exec.useCopyForFallback = sc.useCopyForFallback;
        exec.canCopyFallback = canCopyFallback;
        exec.runCompute = runCompute;
        VkQueueFlags qFlags = 0;
        if (queueState->supportsGraphics) {
            qFlags |= VK_QUEUE_GRAPHICS_BIT;
        }
        if (queueState->supportsCompute) {
            qFlags |= VK_QUEUE_COMPUTE_BIT;
        }
        if (queueState->supportsTransfer) {
            qFlags |= VK_QUEUE_TRANSFER_BIT;
        }
        exec.easuPushConstants = &sc.easuPushConstants;
        exec.sharpness = cfg.sharpness;
        exec.queueFlags = qFlags;
        RecordFsrPresentCommands(dev, pipe, exec);

        if (dev.endCommandBuffer(slot.cmdBuf) != VK_SUCCESS) {
            slot.cmdBufRecorded = false;
            return VK_ERROR_INITIALIZATION_FAILED;
        }
        slot.cmdBufRecorded = true;
        slot.recordedRunCompute = runCompute;
        slot.recordedSharpness = cfg.sharpness;
        slot.recordedQueueFamily = queueState->queueFamilyIndex;
    }

    VkPipelineStageFlags waitStage = 0;
    if (queueState->supportsGraphics) {
        waitStage |= VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                     VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    }
    if (queueState->supportsCompute) {
        waitStage |= VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    }
    if (queueState->supportsTransfer || queueState->supportsGraphics || queueState->supportsCompute) {
        waitStage |= VK_PIPELINE_STAGE_TRANSFER_BIT;
    }
    if (waitStage == 0u) {
        waitStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    }
    SmallScratchBuffer<VkPipelineStageFlags, 8> waitStages(appWaitSemCount);
    for (uint32_t i = 0; i < appWaitSemCount; ++i) {
        waitStages.ptr[i] = waitStage;
    }

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.waitSemaphoreCount = appWaitSemCount;
    submitInfo.pWaitSemaphores = appWaitSems;
    submitInfo.pWaitDstStageMask = (appWaitSemCount > 0) ? waitStages.ptr : nullptr;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &slot.cmdBuf;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &slot.fsrDoneSemaphore;

    const VkResult submitRes = dev.queueSubmit(queue, 1, &submitInfo, slot.inFlightFence);
    if (submitRes != VK_SUCCESS) {
        LogError("vkQueueSubmit failed (%d) in FSR present hook", static_cast<int>(submitRes));
        return submitRes;
    }

    slot.fencePending = (slot.inFlightFence != VK_NULL_HANDLE);
    sc.lastPresentQueue = queue;
    sc.hasPresented = true;
    outSignalSemaphore = slot.fsrDoneSemaphore;
    if (outSubmittedFence != nullptr) {
        *outSubmittedFence = slot.inFlightFence;
    }
    const bool enableChanged = (sc.createdEnabled != cfg.enable);
    const bool scaleChanged =
        (cfg.enable && std::fabs(cfg.scale - sc.createdScale) > 0.01f);
    if ((enableChanged || scaleChanged) && sc.suboptimalNotifiedGen != cfg.generation) {
        sc.suboptimalNotifiedGen = cfg.generation;
        outNotifySuboptimal = true;
    }
    return VK_SUCCESS;
    }
    return VK_ERROR_OUT_OF_DATE_KHR;
}

VkResult WaitAndClearAcquiredSlotFence(const DeviceState& dev, SwapchainState& sc, uint32_t imageIndex) {
    std::shared_lock<std::shared_mutex> lifeLock(sc.lifecycleMutex);
    VkFence slotFence = VK_NULL_HANDLE;
    std::mutex* slotFenceMutex = nullptr;
    {
        std::lock_guard<std::mutex> lock(sc.mutex);
        if (!sc.useVirtualImages || imageIndex >= sc.slots.size()) {
            return VK_SUCCESS;
        }
        if (!sc.slots[imageIndex].fencePending || sc.slots[imageIndex].inFlightFence == VK_NULL_HANDLE) {
            return VK_SUCCESS;
        }
        slotFence = sc.slots[imageIndex].inFlightFence;
        slotFenceMutex = sc.slots[imageIndex].fenceMutex.get();
    }
    if (!dev.waitForFences) {
        return VK_SUCCESS;
    }
    std::unique_lock<std::mutex> fLock;
    if (slotFenceMutex != nullptr) {
        fLock = std::unique_lock<std::mutex>(*slotFenceMutex);
    }
    {
        std::lock_guard<std::mutex> lock(sc.mutex);
        if (!sc.useVirtualImages || imageIndex >= sc.slots.size() ||
            !sc.slots[imageIndex].fencePending || sc.slots[imageIndex].inFlightFence != slotFence) {
            return VK_SUCCESS;
        }
    }
    // Bounded wait ensures the slot's virtual image is idle before reuse.
    VkResult waitRes =
        dev.waitForFences(dev.device, 1, &slotFence, VK_TRUE, kFenceWaitTimeoutNs);
    if (waitRes == VK_TIMEOUT) {
        waitRes = dev.waitForFences(dev.device, 1, &slotFence, VK_TRUE, kFenceWaitTimeoutNs);
    }
    if (waitRes == VK_SUCCESS) {
        std::lock_guard<std::mutex> lock(sc.mutex);
        if (sc.useVirtualImages && imageIndex < sc.slots.size() &&
            sc.slots[imageIndex].fencePending && sc.slots[imageIndex].inFlightFence == slotFence) {
            if (dev.resetFences) {
                dev.resetFences(dev.device, 1, &slotFence);
            }
            sc.slots[imageIndex].fencePending = false;
        }
        return VK_SUCCESS;
    }
    LogError("vkWaitForFences failed (%d) in acquire hook", static_cast<int>(waitRes));
    return (waitRes == VK_TIMEOUT) ? VK_ERROR_DEVICE_LOST : waitRes;
}

bool CheckAcquireSuboptimal(const DeviceState& dev, SwapchainState& sc, const ConfigSnapshot& cfg) {
    std::lock_guard<std::mutex> lock(sc.mutex);
    bool changed = false;
    if (sc.useVirtualImages) {
        const bool enableChanged = (sc.createdEnabled != cfg.enable);
        const bool scaleChanged =
            (cfg.enable && std::fabs(cfg.scale - sc.createdScale) > 0.01f);
        changed = enableChanged || scaleChanged;
    } else {
        changed = sc.needsSuboptimalRecovery ||
                  (!sc.createdEnabled && cfg.enable && dev.pipeline && dev.pipeline->IsReady());
    }
    if (changed && sc.acquireSuboptimalNotifiedGen != cfg.generation) {
        sc.acquireSuboptimalNotifiedGen = cfg.generation;
        return true;
    }
    return false;
}

void ResetFailedSlotSemaphore(const DeviceState& dev, SwapchainState& sc, uint32_t imageIndex, VkQueue queue) {
    std::shared_lock<std::shared_mutex> lifeLock(sc.lifecycleMutex);
    std::mutex* slotFenceMutex = nullptr;
    {
        std::lock_guard<std::mutex> lock(sc.mutex);
        if (!sc.useVirtualImages || imageIndex >= sc.slots.size()) {
            return;
        }
        slotFenceMutex = sc.slots[imageIndex].fenceMutex.get();
    }
    std::unique_lock<std::mutex> fLock;
    if (slotFenceMutex != nullptr) {
        fLock = std::unique_lock<std::mutex>(*slotFenceMutex);
    }
    VkFence slotFence = VK_NULL_HANDLE;
    {
        std::lock_guard<std::mutex> lock(sc.mutex);
        if (!sc.useVirtualImages || imageIndex >= sc.slots.size()) {
            return;
        }
        SwapchainImageSlot& slot = sc.slots[imageIndex];
        if (slot.inFlightFence != VK_NULL_HANDLE && slot.fencePending && dev.waitForFences) {
            slotFence = slot.inFlightFence;
        }
    }
    if (slotFence != VK_NULL_HANDLE) {
        const VkResult wr =
            dev.waitForFences(dev.device, 1, &slotFence, VK_TRUE, kFenceWaitTimeoutNs);
        if (wr == VK_SUCCESS) {
            std::lock_guard<std::mutex> lock(sc.mutex);
            if (sc.useVirtualImages && imageIndex < sc.slots.size() &&
                sc.slots[imageIndex].inFlightFence == slotFence &&
                sc.slots[imageIndex].fencePending) {
                if (dev.resetFences) {
                    dev.resetFences(dev.device, 1, &slotFence);
                }
                sc.slots[imageIndex].fencePending = false;
            }
        }
    }
    bool idleOk = false;
    if (queue != VK_NULL_HANDLE && dev.queueWaitIdle) {
        idleOk = (dev.queueWaitIdle(queue) == VK_SUCCESS);
    } else if (dev.deviceWaitIdle) {
        idleOk = (dev.deviceWaitIdle(dev.device) == VK_SUCCESS);
    }
    std::lock_guard<std::mutex> lock(sc.mutex);
    if (!sc.useVirtualImages || imageIndex >= sc.slots.size()) {
        return;
    }
    SwapchainImageSlot& slot = sc.slots[imageIndex];
    if (idleOk && slot.fencePending && slot.inFlightFence != VK_NULL_HANDLE) {
        if (dev.resetFences) {
            dev.resetFences(dev.device, 1, &slot.inFlightFence);
        }
        slot.fencePending = false;
    }
    if (!slot.fencePending && slot.fsrDoneSemaphore != VK_NULL_HANDLE &&
        dev.destroySemaphore && dev.createSemaphore) {
        if (!RecreateSemaphoreChecked(dev, slot.fsrDoneSemaphore)) {
            dev.destroySemaphore(dev.device, slot.fsrDoneSemaphore, nullptr);
            slot.fsrDoneSemaphore = VK_NULL_HANDLE;
        }
    }
}

}  // namespace

void DestroySwapchainResources(SwapchainState& state) {
    if (!state.device || state.device->device == VK_NULL_HANDLE) {
        return;
    }
    const DeviceState& dev = *state.device;
    std::unique_lock<std::shared_mutex> lifeLock(state.lifecycleMutex);
    std::lock_guard<std::mutex> lock(state.mutex);

    std::vector<VkFence> fences;
    fences.reserve(state.slots.size());
    for (auto& slot : state.slots) {
        if (slot.inFlightFence != VK_NULL_HANDLE && slot.fencePending) {
            fences.push_back(slot.inFlightFence);
        }
        slot.fencePending = false;
    }
    bool needDeviceIdle = false;
    if (!fences.empty() && dev.waitForFences) {
        const VkResult wr = dev.waitForFences(
            dev.device, static_cast<uint32_t>(fences.size()), fences.data(), VK_TRUE, kFenceWaitTimeoutNs);
        if (wr != VK_SUCCESS) {
            needDeviceIdle = true;
        }
    }

    if (needDeviceIdle || state.hasPresented) {
        if (!needDeviceIdle && state.lastPresentQueue != VK_NULL_HANDLE && dev.queueWaitIdle) {
            dev.queueWaitIdle(state.lastPresentQueue);
        } else if (dev.deviceWaitIdle) {
            dev.deviceWaitIdle(dev.device);
        }
        state.hasPresented = false;
        state.lastPresentQueue = VK_NULL_HANDLE;
    }

    // Unregister virtual handles BEFORE destroying VkImages to eliminate handle-reuse races.
    if (state.upscalingRegistered) {
        state.upscalingRegistered = false;
        DispatchTable::Instance().DecrementUpscalingSwapchains();
    }
    for (VkImage vImg : state.virtualImages) {
        DispatchTable::Instance().UnregisterImageMeta(vImg);
    }
    DispatchTable::Instance().UnregisterVirtualImages(state.virtualImages);

    for (auto& slot : state.slots) {
        if (slot.inFlightFence != VK_NULL_HANDLE && dev.destroyFence) {
            dev.destroyFence(dev.device, slot.inFlightFence, nullptr);
        }
        if (slot.fsrDoneSemaphore != VK_NULL_HANDLE && dev.destroySemaphore) {
            dev.destroySemaphore(dev.device, slot.fsrDoneSemaphore, nullptr);
        }
        if (slot.realStorageView != VK_NULL_HANDLE && dev.destroyImageView) {
            dev.destroyImageView(dev.device, slot.realStorageView, nullptr);
        }
        if (slot.virtualSampleView != VK_NULL_HANDLE && dev.destroyImageView) {
            dev.destroyImageView(dev.device, slot.virtualSampleView, nullptr);
        }
        if (slot.virtualImage != VK_NULL_HANDLE && dev.destroyImage) {
            dev.destroyImage(dev.device, slot.virtualImage, nullptr);
        }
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
    state.slots.clear();
    state.virtualImages.clear();
}


void PatchSurfaceCapabilities(VkSurfaceCapabilitiesKHR& caps) {
    ConfigManager::Instance().PollHotReload();
    const ConfigSnapshot cfg = ConfigManager::Instance().Snapshot();
    const VkExtent2D realExt = caps.currentExtent;
    const bool supportsFsrUsage =
        (caps.supportedUsageFlags &
         (VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)) != 0;
    if (!cfg.enable || cfg.scale >= 0.99f || !supportsFsrUsage ||
        realExt.width == 0xFFFFFFFFu || realExt.height == 0xFFFFFFFFu ||
        realExt.width < 64u || realExt.height < 64u) {
        return;
    }
    VkExtent2D scaled = ComputeScaledExtent(realExt, cfg.scale);
    caps.currentExtent = scaled;

    // Keep min/max range wide enough so apps handling preTransform 90/270 rotation can request
    // either (scaled.w, scaled.h) or swapped (scaled.h, scaled.w) without clamping to portrait.
    const uint32_t minDim = std::min(scaled.width, scaled.height);
    const uint32_t maxDim = std::max(scaled.width, scaled.height);
    caps.minImageExtent = {std::min(caps.minImageExtent.width, minDim),
                           std::min(caps.minImageExtent.height, minDim)};
    caps.maxImageExtent = {std::max(caps.maxImageExtent.width, maxDim),
                           std::max(caps.maxImageExtent.height, maxDim)};
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
    VkPhysicalDevice physicalDevice,
    VkSurfaceKHR surface,
    VkSurfaceCapabilitiesKHR* pSurfaceCapabilities) {
    auto phys = DispatchTable::Instance().GetOrRegisterPhysicalDevice(physicalDevice);
    if (!phys || !phys->instance || !phys->instance->getPhysicalDeviceSurfaceCapabilitiesKHR) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    const VkResult res = phys->instance->getPhysicalDeviceSurfaceCapabilitiesKHR(
        physicalDevice, surface, pSurfaceCapabilities);
    if (res == VK_SUCCESS && pSurfaceCapabilities != nullptr) {
        phys->EnsureQueried();
        PatchSurfaceCapabilities(*pSurfaceCapabilities);
    }
    return res;
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkGetPhysicalDeviceSurfaceCapabilities2KHR(
    VkPhysicalDevice physicalDevice,
    const VkPhysicalDeviceSurfaceInfo2KHR* pSurfaceInfo,
    VkSurfaceCapabilities2KHR* pSurfaceCapabilities) {
    auto phys = DispatchTable::Instance().GetOrRegisterPhysicalDevice(physicalDevice);
    if (!phys || !phys->instance || !phys->instance->getPhysicalDeviceSurfaceCapabilities2KHR) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    const VkResult res = phys->instance->getPhysicalDeviceSurfaceCapabilities2KHR(
        physicalDevice, pSurfaceInfo, pSurfaceCapabilities);
    if (res == VK_SUCCESS && pSurfaceCapabilities != nullptr) {
        phys->EnsureQueried();
        PatchSurfaceCapabilities(pSurfaceCapabilities->surfaceCapabilities);
    }
    return res;
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkCreateSwapchainKHR(
    VkDevice device,
    const VkSwapchainCreateInfoKHR* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkSwapchainKHR* pSwapchain) {
    ConfigManager::Instance().PollHotReload();
    auto dev = DispatchTable::Instance().GetDevice(device);
    if (!dev || !dev->createSwapchainKHR || !pCreateInfo || !pSwapchain) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    if (pCreateInfo->imageExtent.width == 0 || pCreateInfo->imageExtent.height == 0) {
        return dev->createSwapchainKHR(device, pCreateInfo, pAllocator, pSwapchain);
    }

    const ConfigSnapshot cfg = ConfigManager::Instance().Snapshot();
    const bool pipelineReady = (dev->pipeline && dev->pipeline->IsReady());

    VkSurfaceCapabilitiesKHR realCaps{};
    bool haveCaps = false;
    if (dev->physicalDevice && dev->physicalDevice->instance &&
        dev->physicalDevice->instance->getPhysicalDeviceSurfaceCapabilitiesKHR) {
        haveCaps = (dev->physicalDevice->instance->getPhysicalDeviceSurfaceCapabilitiesKHR(
                        dev->physicalDevice->physicalDevice, pCreateInfo->surface, &realCaps) ==
                    VK_SUCCESS);
    }

    VkExtent2D displayExtent = pCreateInfo->imageExtent;
    if (haveCaps && realCaps.currentExtent.width != 0xFFFFFFFFu &&
        realCaps.currentExtent.height != 0xFFFFFFFFu &&
        realCaps.currentExtent.width > 0 && realCaps.currentExtent.height > 0) {
        displayExtent = realCaps.currentExtent;

        constexpr VkSurfaceTransformFlagsKHR kRot90Or270 =
            VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR | VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR |
            VK_SURFACE_TRANSFORM_HORIZONTAL_MIRROR_ROTATE_90_BIT_KHR |
            VK_SURFACE_TRANSFORM_HORIZONTAL_MIRROR_ROTATE_270_BIT_KHR;
        const bool reqRot90 = (pCreateInfo->preTransform & kRot90Or270) != 0;
        const bool capRot90 = (realCaps.currentTransform & kRot90Or270) != 0;
        const bool fitsSwapped =
            (pCreateInfo->imageExtent.width <= displayExtent.height &&
             pCreateInfo->imageExtent.height <= displayExtent.width);
        const bool exceedsCurrent =
            (pCreateInfo->imageExtent.width > displayExtent.width ||
             pCreateInfo->imageExtent.height > displayExtent.height);
        const bool reqLandscape = (pCreateInfo->imageExtent.width > pCreateInfo->imageExtent.height);
        const bool dispLandscape = (displayExtent.width > displayExtent.height);
        const bool reqPortrait = (pCreateInfo->imageExtent.height > pCreateInfo->imageExtent.width);
        const bool dispPortrait = (displayExtent.height > displayExtent.width);
        const bool orientationFlipped =
            (reqLandscape && dispPortrait) || (reqPortrait && dispLandscape);
        if ((reqRot90 != capRot90 || (exceedsCurrent && orientationFlipped)) && fitsSwapped) {
            displayExtent = VkExtent2D{displayExtent.height, displayExtent.width};
        }
    }
    if (pCreateInfo->imageExtent.width > displayExtent.width ||
        pCreateInfo->imageExtent.height > displayExtent.height) {
        displayExtent = pCreateInfo->imageExtent;
    }

    const bool isSharedPresent =
        (pCreateInfo->presentMode == VK_PRESENT_MODE_SHARED_DEMAND_REFRESH_KHR ||
         pCreateInfo->presentMode == VK_PRESENT_MODE_SHARED_CONTINUOUS_REFRESH_KHR);
    if (!cfg.enable || !pipelineReady || isSharedPresent) {
        const VkResult res =
            dev->createSwapchainKHR(device, pCreateInfo, pAllocator, pSwapchain);
        if (res != VK_SUCCESS) {
            return res;
        }

        const bool shrunkFromHotDisable =
            (!isSharedPresent && !cfg.enable &&
             (pCreateInfo->imageExtent.width < displayExtent.width ||
              pCreateInfo->imageExtent.height < displayExtent.height));
        auto sc = std::make_shared<SwapchainState>();
        sc->swapchain = *pSwapchain;
        sc->device = dev;
        sc->renderExtent = pCreateInfo->imageExtent;
        sc->displayExtent = displayExtent;
        sc->useVirtualImages = false;
        sc->createdEnabled = isSharedPresent ? cfg.enable : false;
        sc->needsSuboptimalRecovery = shrunkFromHotDisable;
        sc->createdScale = cfg.scale;
        if (isSharedPresent) {
            sc->suboptimalNotifiedGen = cfg.generation;
            sc->acquireSuboptimalNotifiedGen = cfg.generation;
        }
        DispatchTable::Instance().AddSwapchain(std::move(sc));

        LogInfo("Swapchain created: Passthrough %ux%u (fmt=%d%s)",
                pCreateInfo->imageExtent.width,
                pCreateInfo->imageExtent.height,
                static_cast<int>(pCreateInfo->imageFormat),
                shrunkFromHotDisable ? ", notifySuboptimal" : "");
        return VK_SUCCESS;
    }

    const VkExtent2D renderExtent = pCreateInfo->imageExtent;
    const bool isUpscaling =
        (renderExtent.width < displayExtent.width || renderExtent.height < displayExtent.height);
    if (cfg.scale < 0.99f && !isUpscaling) {
        LogWarn(
            "App requested full surface extent %ux%u despite scale=%.2f; running RCAS-Only",
            renderExtent.width,
            renderExtent.height,
            static_cast<double>(cfg.scale));
    }

    const VkFormat fmt = pCreateInfo->imageFormat;
    const bool isProtected = (pCreateInfo->flags & VK_SWAPCHAIN_CREATE_PROTECTED_BIT_KHR) != 0;
    const bool singleLayer = (pCreateInfo->imageArrayLayers == 1);
    const bool supportsTransferDst =
        (!haveCaps || (realCaps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT) != 0);
    const bool capsSupportStorage =
        (!haveCaps || (realCaps.supportedUsageFlags & VK_IMAGE_USAGE_STORAGE_BIT) != 0);
    const auto* callerFmtList = static_cast<const VkImageFormatListCreateInfo*>(FindPNextStruct(
        pCreateInfo->pNext, VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO));

    FsrFormatCaps capsInfo = EvaluateFsrFormatCaps(
        *dev, fmt, singleLayer, isProtected, capsSupportStorage, callerFmtList);
    const VkFormat sampleViewFmt = capsInfo.sampleViewFmt;
    const bool useCopyForFallback = capsInfo.useCopyForFallback;
    const bool fsrFormatValid = capsInfo.fsrFormatValid;
    const bool supportsBlitVirtualToReal = capsInfo.supportsBlitVirtualToReal;
    bool directStorage = capsInfo.directStorage;
    const bool fallbackPathValid =
        supportsTransferDst &&
        (useCopyForFallback || (capsInfo.canBlitFallbackFormat && capsInfo.bgrSrgbExtendedOk));

    if (!fsrFormatValid || (!directStorage && !fallbackPathValid)) {
        LogWarn("Swapchain format/usage unsupported for FSR (fmt=%d, layers=%u, protected=%d, "
                "transferDst=%d, blitFallback=%d, bgrSrgbExt=%d); using Passthrough",
                static_cast<int>(fmt),
                pCreateInfo->imageArrayLayers,
                isProtected ? 1 : 0,
                supportsTransferDst ? 1 : 0,
                capsInfo.canBlitFallbackFormat ? 1 : 0,
                capsInfo.bgrSrgbExtendedOk ? 1 : 0);
        const VkResult passRes =
            dev->createSwapchainKHR(device, pCreateInfo, pAllocator, pSwapchain);
        if (passRes != VK_SUCCESS) {
            return passRes;
        }
        auto sc = std::make_shared<SwapchainState>();
        sc->swapchain = *pSwapchain;
        sc->device = dev;
        sc->renderExtent = pCreateInfo->imageExtent;
        sc->displayExtent = displayExtent;
        sc->useVirtualImages = false;
        sc->createdEnabled = true;
        sc->createdScale = cfg.scale;
        sc->needsSuboptimalRecovery =
            (pCreateInfo->imageExtent.width < displayExtent.width ||
             pCreateInfo->imageExtent.height < displayExtent.height);
        sc->suboptimalNotifiedGen = cfg.generation;
        sc->acquireSuboptimalNotifiedGen = cfg.generation;
        DispatchTable::Instance().AddSwapchain(std::move(sc));
        return VK_SUCCESS;
    }

    std::array<VkFormat, 2> swapchainMutableFormats = {
        VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_R8G8B8A8_UNORM};
    VkImageFormatListCreateInfo swapchainFmtListInfo{};
    swapchainFmtListInfo.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO;
    swapchainFmtListInfo.viewFormatCount = 2;
    swapchainFmtListInfo.pViewFormats = swapchainMutableFormats.data();

    VkSwapchainCreateInfoKHR realCreateInfo = *pCreateInfo;
    realCreateInfo.imageExtent = displayExtent;
    if (supportsTransferDst) {
        realCreateInfo.imageUsage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    }

    if (directStorage) {
        realCreateInfo.imageUsage |= VK_IMAGE_USAGE_STORAGE_BIT;
        if (fmt == VK_FORMAT_R8G8B8A8_SRGB && dev->mutableSwapchainFormatEnabled &&
            dev->supportsImageFormatList) {
            realCreateInfo.flags |= VK_SWAPCHAIN_CREATE_MUTABLE_FORMAT_BIT_KHR;
            if (callerFmtList == nullptr && dev->supportsImageFormatList) {
                swapchainFmtListInfo.pNext = const_cast<void*>(realCreateInfo.pNext);
                realCreateInfo.pNext = &swapchainFmtListInfo;
            }
        }
    }

    VkResult res = dev->createSwapchainKHR(device, &realCreateInfo, pAllocator, pSwapchain);
    if (res != VK_SUCCESS && directStorage && fallbackPathValid) {
        LogWarn("vkCreateSwapchainKHR with STORAGE/MUTABLE failed (%d); retrying fallback copy/blit",
                static_cast<int>(res));
        directStorage = false;
        realCreateInfo = *pCreateInfo;
        realCreateInfo.oldSwapchain = VK_NULL_HANDLE;
        realCreateInfo.imageExtent = displayExtent;
        if (supportsTransferDst) {
            realCreateInfo.imageUsage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        }
        res = dev->createSwapchainKHR(device, &realCreateInfo, pAllocator, pSwapchain);
        if (res == VK_ERROR_NATIVE_WINDOW_IN_USE_KHR && pCreateInfo->oldSwapchain != VK_NULL_HANDLE) {
            realCreateInfo.oldSwapchain = pCreateInfo->oldSwapchain;
            res = dev->createSwapchainKHR(device, &realCreateInfo, pAllocator, pSwapchain);
        }
    }
    if (res != VK_SUCCESS) {
        return res;
    }

    uint32_t realImageCount = 0;
    res = dev->getSwapchainImagesKHR(device, *pSwapchain, &realImageCount, nullptr);
    if (res != VK_SUCCESS || realImageCount == 0) {
        dev->destroySwapchainKHR(device, *pSwapchain, pAllocator);
        *pSwapchain = VK_NULL_HANDLE;
        return (res != VK_SUCCESS) ? res : VK_ERROR_INITIALIZATION_FAILED;
    }

    std::vector<VkImage> realImages(realImageCount);
    res = dev->getSwapchainImagesKHR(device, *pSwapchain, &realImageCount, realImages.data());
    if (res != VK_SUCCESS) {
        dev->destroySwapchainKHR(device, *pSwapchain, pAllocator);
        *pSwapchain = VK_NULL_HANDLE;
        return res;
    }
    realImages.resize(realImageCount);

    auto sc = std::make_shared<SwapchainState>();
    sc->swapchain = *pSwapchain;
    sc->device = dev;
    sc->renderExtent = renderExtent;
    sc->displayExtent = displayExtent;
    sc->useVirtualImages = true;
    sc->isUpscaling = isUpscaling;
    sc->directStorage = directStorage;
    sc->useCopyForFallback = useCopyForFallback;
    sc->supportsTransferDst = supportsTransferDst;
    sc->supportsBlitVirtualToReal = supportsBlitVirtualToReal;
    sc->createdEnabled = true;
    sc->createdScale = cfg.scale;
    sc->slots.resize(realImageCount);
    for (auto& slot : sc->slots) {
        slot.fenceMutex = std::make_unique<std::mutex>();
    }
    sc->virtualImages.resize(realImageCount, VK_NULL_HANDLE);

    if (isUpscaling) {
        ComputeFsrEasuConstants(sc->easuPushConstants,
                                static_cast<float>(renderExtent.width),
                                static_cast<float>(renderExtent.height),
                                static_cast<float>(renderExtent.width),
                                static_cast<float>(renderExtent.height),
                                static_cast<float>(displayExtent.width),
                                static_cast<float>(displayExtent.height));
    }

    const uint32_t setsNeeded = realImageCount * (isUpscaling ? 2u : 1u);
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

    bool setupOk =
        (dev->createDescriptorPool(device, &dpInfo, nullptr, &sc->descriptorPool) == VK_SUCCESS);

    if (setupOk) {
        std::vector<VkDescriptorSetLayout> setLayouts(setsNeeded,
                                                      dev->pipeline->DescriptorSetLayout());
        std::vector<VkDescriptorSet> descSets(setsNeeded, VK_NULL_HANDLE);
        VkDescriptorSetAllocateInfo dsAlloc{};
        dsAlloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dsAlloc.descriptorPool = sc->descriptorPool;
        dsAlloc.descriptorSetCount = setsNeeded;
        dsAlloc.pSetLayouts = setLayouts.data();

        if (dev->allocateDescriptorSets(device, &dsAlloc, descSets.data()) != VK_SUCCESS) {
            setupOk = false;
        } else {
            for (uint32_t i = 0; i < realImageCount; ++i) {
                if (isUpscaling) {
                    sc->slots[i].easuDescSet = descSets[i * 2u];
                    sc->slots[i].rcasDescSet = descSets[i * 2u + 1u];
                } else {
                    sc->slots[i].rcasDescSet = descSets[i];
                }
            }
        }
    }

    const VkImageUsageFlags virtualUsage =
        pCreateInfo->imageUsage | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

    std::vector<VkImage> ownedImages;
    ownedImages.reserve(realImageCount + 2u);
    VkImageCreateFlags actualVirtualFlags = 0u;

    for (uint32_t i = 0; setupOk && i < realImageCount; ++i) {
        SwapchainImageSlot& slot = sc->slots[i];
        slot.realImage = realImages[i];
        VkImageCreateFlags slotFlags = 0u;
        if (!CreateVirtualSwapchainImage(
                *dev, *pCreateInfo, callerFmtList, virtualUsage, slot.virtualImage, &slotFlags)) {
            setupOk = false;
            break;
        }
        if (i == 0u) {
            actualVirtualFlags = slotFlags;
        }
        sc->virtualImages[i] = slot.virtualImage;
        ownedImages.push_back(slot.virtualImage);
    }

    if (setupOk && isUpscaling) {
        if (!CreateImageOnly(*dev,
                             displayExtent,
                             VK_FORMAT_R8G8B8A8_UNORM,
                             VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                             false,
                             sc->easuOutImage)) {
            setupOk = false;
        } else {
            ownedImages.push_back(sc->easuOutImage);
        }
    }

    if (setupOk && !directStorage) {
        const VkFormat rcasFmt = (fmt == VK_FORMAT_B8G8R8A8_SRGB) ? VK_FORMAT_R8G8B8A8_SRGB
                                                                  : VK_FORMAT_R8G8B8A8_UNORM;
        const bool rcasMutable = (fmt == VK_FORMAT_B8G8R8A8_SRGB);
        if (!CreateImageOnly(*dev,
                             displayExtent,
                             rcasFmt,
                             VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                             rcasMutable,
                             sc->rcasOutImage)) {
            setupOk = false;
        } else {
            ownedImages.push_back(sc->rcasOutImage);
        }
    }

    if (setupOk && !AllocateAndBindImageBatch(*dev, ownedImages, sc->ownedMemoryBlocks)) {
        setupOk = false;
    }

    if (setupOk && isUpscaling) {
        if (!CreateImageView2D(
                *dev, sc->easuOutImage, VK_FORMAT_R8G8B8A8_UNORM, sc->easuOutStorageView) ||
            !CreateImageView2D(
                *dev, sc->easuOutImage, VK_FORMAT_R8G8B8A8_UNORM, sc->easuOutSampleView)) {
            setupOk = false;
        }
    }

    if (setupOk && !directStorage) {
        if (!CreateImageView2D(
                *dev, sc->rcasOutImage, VK_FORMAT_R8G8B8A8_UNORM, sc->rcasOutStorageView)) {
            setupOk = false;
        }
    }

    for (uint32_t i = 0; setupOk && i < realImageCount; ++i) {
        SwapchainImageSlot& slot = sc->slots[i];

        if (!CreateImageView2D(*dev, slot.virtualImage, sampleViewFmt, slot.virtualSampleView)) {
            setupOk = false;
            break;
        }

        VkImageView rcasOutView = VK_NULL_HANDLE;
        if (directStorage) {
            if (!CreateImageView2D(
                    *dev, slot.realImage, VK_FORMAT_R8G8B8A8_UNORM, slot.realStorageView)) {
                setupOk = false;
                break;
            }
            rcasOutView = slot.realStorageView;
        } else {
            rcasOutView = sc->rcasOutStorageView;
        }

        if (isUpscaling) {
            UpdateFsrDescriptorSet(*dev,
                                   slot.easuDescSet,
                                   dev->pipeline->Sampler(),
                                   slot.virtualSampleView,
                                   sc->easuOutStorageView);
            UpdateFsrDescriptorSet(*dev,
                                   slot.rcasDescSet,
                                   dev->pipeline->Sampler(),
                                   sc->easuOutSampleView,
                                   rcasOutView);
        } else {
            UpdateFsrDescriptorSet(*dev,
                                   slot.rcasDescSet,
                                   dev->pipeline->Sampler(),
                                   slot.virtualSampleView,
                                   rcasOutView);
        }

        VkSemaphoreCreateInfo semInfo{};
        semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        VkFenceCreateInfo fenceInfo{};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = 0;
        slot.fencePending = false;
        if (dev->createSemaphore(device, &semInfo, nullptr, &slot.fsrDoneSemaphore) != VK_SUCCESS ||
            dev->createFence(device, &fenceInfo, nullptr, &slot.inFlightFence) != VK_SUCCESS) {
            setupOk = false;
            break;
        }
    }

    if (!setupOk) {
        LogError("Virtual FSR swapchain resource setup failed; falling back to Passthrough");
        DestroySwapchainResources(*sc);
        sc->useVirtualImages = false;
        sc->isUpscaling = false;
        sc->directStorage = false;
        sc->createdEnabled = cfg.enable;
        sc->needsSuboptimalRecovery =
            (pCreateInfo->imageExtent.width < displayExtent.width ||
             pCreateInfo->imageExtent.height < displayExtent.height);
        sc->suboptimalNotifiedGen = cfg.generation;
        sc->acquireSuboptimalNotifiedGen = cfg.generation;
        if (realCreateInfo.imageExtent.width != pCreateInfo->imageExtent.width ||
            realCreateInfo.imageExtent.height != pCreateInfo->imageExtent.height) {
            if (dev->destroySwapchainKHR) {
                dev->destroySwapchainKHR(device, *pSwapchain, pAllocator);
            }
            *pSwapchain = VK_NULL_HANDLE;
            VkSwapchainCreateInfoKHR retryInfo = *pCreateInfo;
            retryInfo.oldSwapchain = VK_NULL_HANDLE;
            const VkResult retryRes =
                dev->createSwapchainKHR(device, &retryInfo, pAllocator, pSwapchain);
            if (retryRes != VK_SUCCESS) {
                return retryRes;
            }
            sc->swapchain = *pSwapchain;
            sc->displayExtent = pCreateInfo->imageExtent;
        }
    }

    if (sc->useVirtualImages && sc->isUpscaling) {
        for (VkImage vImg : sc->virtualImages) {
            DispatchTable::Instance().RegisterImageMeta(vImg, device, fmt);
        }
        DispatchTable::Instance().RegisterVirtualImages(
            device, sc->virtualImages, sc->renderExtent, sc->displayExtent, false,
            actualVirtualFlags, virtualUsage);
        sc->upscalingRegistered = true;
        DispatchTable::Instance().IncrementUpscalingSwapchains();
    }

    DispatchTable::Instance().AddSwapchain(sc);
    LogInfo(
        "Swapchain created: %s %ux%u -> %ux%u (fmt=%d, directStorage=%d, %s/%s, images=%u, memBOs=%zu)",
        sc->useVirtualImages ? (sc->isUpscaling ? "EASU+RCAS" : "RCAS-Only") : "Passthrough",
        renderExtent.width,
        renderExtent.height,
        sc->displayExtent.width,
        sc->displayExtent.height,
        static_cast<int>(fmt),
        sc->directStorage ? 1 : 0,
        dev->pipeline->IsUsingFp16() ? "FP16" : "FP32",
        dev->pipeline->IsUsingWave32() ? "Wave32" : "DefaultWave",
        realImageCount,
        sc->ownedMemoryBlocks.size());
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL Hook_vkDestroySwapchainKHR(
    VkDevice device,
    VkSwapchainKHR swapchain,
    const VkAllocationCallbacks* pAllocator) {
    if (swapchain == VK_NULL_HANDLE) {
        return;
    }
    auto dev = DispatchTable::Instance().GetDevice(device);
    auto sc = DispatchTable::Instance().RemoveSwapchain(swapchain);
    if (sc) {
        DestroySwapchainResources(*sc);
    }
    if (dev && dev->destroySwapchainKHR) {
        dev->destroySwapchainKHR(device, swapchain, pAllocator);
    }
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkGetSwapchainImagesKHR(
    VkDevice device,
    VkSwapchainKHR swapchain,
    uint32_t* pSwapchainImageCount,
    VkImage* pSwapchainImages) {
    auto sc = DispatchTable::Instance().GetSwapchain(swapchain);
    if (sc) {
        std::shared_lock<std::shared_mutex> lifeLock(sc->lifecycleMutex);
        if (sc->useVirtualImages) {
            if (!pSwapchainImageCount) {
                return VK_ERROR_INITIALIZATION_FAILED;
            }
            const uint32_t count = static_cast<uint32_t>(sc->virtualImages.size());
            if (pSwapchainImages == nullptr) {
                *pSwapchainImageCount = count;
                return VK_SUCCESS;
            }
            const uint32_t capacity = *pSwapchainImageCount;
            const uint32_t toCopy = std::min(capacity, count);
            if (toCopy > 0) {
                std::memcpy(pSwapchainImages, sc->virtualImages.data(), toCopy * sizeof(VkImage));
            }
            *pSwapchainImageCount = toCopy;
            return (capacity < count) ? VK_INCOMPLETE : VK_SUCCESS;
        }
    }

    auto dev = DispatchTable::Instance().GetDevice(device);
    if (!dev || !dev->getSwapchainImagesKHR) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    return dev->getSwapchainImagesKHR(device, swapchain, pSwapchainImageCount, pSwapchainImages);
}


VKAPI_ATTR VkResult VKAPI_CALL Hook_vkAcquireNextImageKHR(
    VkDevice device,
    VkSwapchainKHR swapchain,
    uint64_t timeout,
    VkSemaphore semaphore,
    VkFence fence,
    uint32_t* pImageIndex) {
    ConfigManager::Instance().PollHotReload();
    DeviceState* dev = DispatchTable::Instance().GetDeviceRaw(device);
    if (!dev || !dev->acquireNextImageKHR) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    VkResult res =
        dev->acquireNextImageKHR(device, swapchain, timeout, semaphore, fence, pImageIndex);
    if ((res == VK_SUCCESS || res == VK_SUBOPTIMAL_KHR) && pImageIndex != nullptr) {
        auto sc = DispatchTable::Instance().GetSwapchain(swapchain);
        if (sc) {
            const VkResult fenceRes = WaitAndClearAcquiredSlotFence(*dev, *sc, *pImageIndex);
            if (fenceRes < 0) {
                return fenceRes;
            }
            if (res == VK_SUCCESS) {
                const ConfigSnapshot cfg = ConfigManager::Instance().Snapshot();
                if (CheckAcquireSuboptimal(*dev, *sc, cfg)) {
                    res = VK_SUBOPTIMAL_KHR;
                }
            }
        }
    }
    return res;
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkAcquireNextImage2KHR(
    VkDevice device,
    const VkAcquireNextImageInfoKHR* pAcquireInfo,
    uint32_t* pImageIndex) {
    ConfigManager::Instance().PollHotReload();
    DeviceState* dev = DispatchTable::Instance().GetDeviceRaw(device);
    if (!dev || !dev->acquireNextImage2KHR) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    VkResult res = dev->acquireNextImage2KHR(device, pAcquireInfo, pImageIndex);
    if ((res == VK_SUCCESS || res == VK_SUBOPTIMAL_KHR) && pAcquireInfo && pImageIndex != nullptr) {
        auto sc = DispatchTable::Instance().GetSwapchain(pAcquireInfo->swapchain);
        if (sc) {
            const VkResult fenceRes = WaitAndClearAcquiredSlotFence(*dev, *sc, *pImageIndex);
            if (fenceRes < 0) {
                return fenceRes;
            }
            if (res == VK_SUCCESS) {
                const ConfigSnapshot cfg = ConfigManager::Instance().Snapshot();
                if (CheckAcquireSuboptimal(*dev, *sc, cfg)) {
                    res = VK_SUBOPTIMAL_KHR;
                }
            }
        }
    }
    return res;
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkQueuePresentKHR(
    VkQueue queue,
    const VkPresentInfoKHR* pPresentInfo) {
    ConfigManager::Instance().PollHotReload();
    const ConfigSnapshot cfg = ConfigManager::Instance().Snapshot();

    auto qState = DispatchTable::Instance().GetQueue(queue);
    if (!qState || !qState->device || !qState->device->queuePresentKHR || !pPresentInfo) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    const DeviceState& dev = *qState->device;
    if (pPresentInfo->swapchainCount == 0) {
        return dev.queuePresentKHR(queue, pPresentInfo);
    }

    struct PresentedSlot {
        uint32_t presentIdx = 0;
        std::shared_ptr<SwapchainState> sc;
        uint32_t imageIndex = 0;
    };
    SmallScratchBuffer<PresentedSlot, 2> presentedSlots(pPresentInfo->swapchainCount);
    uint32_t presentedSlotCount = 0;

    SmallScratchBuffer<VkSemaphore, 8> presentWaitSems(
        pPresentInfo->waitSemaphoreCount + pPresentInfo->swapchainCount);
    uint32_t presentWaitSemCount = 0;
    bool anyVirtual = false;
    bool appWaitsConsumed = false;
    bool notifySuboptimal = false;
    VkFence prevVirtualFence = VK_NULL_HANDLE;

    struct HeldSwapchainLock {
        std::shared_ptr<SwapchainState> sc;
        std::shared_lock<std::shared_mutex> lock;
    };
    SmallScratchBuffer<HeldSwapchainLock, 2> heldLocks(pPresentInfo->swapchainCount);
    uint32_t heldLockCount = 0;

    for (uint32_t i = 0; i < pPresentInfo->swapchainCount; ++i) {
        auto sc = DispatchTable::Instance().GetSwapchain(pPresentInfo->pSwapchains[i]);
        if (!sc) {
            continue;
        }
        heldLocks.ptr[heldLockCount++] =
            HeldSwapchainLock{sc, std::shared_lock<std::shared_mutex>(sc->lifecycleMutex)};
        if (sc->useVirtualImages) {
            anyVirtual = true;
            // For rare multi-swapchain presents, ensure the app wait semaphores were already
            // signaled and completed by the prior virtual FSR submit before starting the next.
            if (appWaitsConsumed && prevVirtualFence != VK_NULL_HANDLE && dev.waitForFences) {
                const VkResult chainRes =
                    dev.waitForFences(dev.device, 1, &prevVirtualFence, VK_TRUE, kFenceWaitTimeoutNs);
                if (chainRes != VK_SUCCESS) {
                    const VkResult retErr =
                        (chainRes == VK_TIMEOUT) ? VK_ERROR_DEVICE_LOST : chainRes;
                    for (uint32_t k = heldLockCount; k > 0u; --k) {
                        heldLocks.ptr[k - 1u].lock.unlock();
                        heldLocks.ptr[k - 1u].sc.reset();
                    }
                    if (pPresentInfo->pResults != nullptr) {
                        for (uint32_t j = 0; j < pPresentInfo->swapchainCount; ++j) {
                            pPresentInfo->pResults[j] = retErr;
                        }
                    }
                    return retErr;
                }
            }
            VkSemaphore doneSem = VK_NULL_HANDLE;
            VkFence submittedFence = VK_NULL_HANDLE;
            bool slotSuboptimal = false;
            const uint32_t waitCount = appWaitsConsumed ? 0u : pPresentInfo->waitSemaphoreCount;
            const VkSemaphore* waitPtr = appWaitsConsumed ? nullptr : pPresentInfo->pWaitSemaphores;
            const VkResult prepRes = ProcessVirtualSwapchainPresent(*sc,
                                                                    dev,
                                                                    qState.get(),
                                                                    queue,
                                                                    pPresentInfo->pImageIndices[i],
                                                                    cfg,
                                                                    waitCount,
                                                                    waitPtr,
                                                                    doneSem,
                                                                    &submittedFence,
                                                                    slotSuboptimal);
            if (prepRes == VK_ERROR_DEVICE_LOST) {
                if (pPresentInfo->pResults != nullptr) {
                    for (uint32_t j = 0; j < pPresentInfo->swapchainCount; ++j) {
                        pPresentInfo->pResults[j] = VK_ERROR_DEVICE_LOST;
                    }
                }
                return VK_ERROR_DEVICE_LOST;
            }
            if (prepRes != VK_SUCCESS) {
                for (uint32_t k = heldLockCount; k > 0u; --k) {
                    heldLocks.ptr[k - 1u].lock.unlock();
                    heldLocks.ptr[k - 1u].sc.reset();
                }
                for (uint32_t s = 0; s < presentedSlotCount; ++s) {
                    const auto& ps = presentedSlots.ptr[s];
                    if (ps.sc) {
                        ResetFailedSlotSemaphore(dev, *ps.sc, ps.imageIndex, queue);
                    }
                }
                if (pPresentInfo->pResults != nullptr) {
                    for (uint32_t j = 0; j < pPresentInfo->swapchainCount; ++j) {
                        pPresentInfo->pResults[j] = prepRes;
                    }
                }
                return prepRes;
            }
            if (prepRes == VK_SUCCESS) {
                appWaitsConsumed = true;
                prevVirtualFence = submittedFence;
                presentedSlots.ptr[presentedSlotCount++] =
                    PresentedSlot{i, sc, pPresentInfo->pImageIndices[i]};
                if (doneSem != VK_NULL_HANDLE) {
                    presentWaitSems.ptr[presentWaitSemCount++] = doneSem;
                }
            }
            if (slotSuboptimal) {
                notifySuboptimal = true;
            }
        } else {
            std::lock_guard<std::mutex> lock(sc->mutex);
            const bool shouldNotify =
                sc->needsSuboptimalRecovery ||
                (!sc->createdEnabled && cfg.enable && dev.pipeline && dev.pipeline->IsReady());
            if (shouldNotify && sc->suboptimalNotifiedGen != cfg.generation) {
                sc->suboptimalNotifiedGen = cfg.generation;
                notifySuboptimal = true;
            }
        }
    }

    VkPresentInfoKHR forwardPresent = *pPresentInfo;
    struct ClonedPNextNode {
        alignas(std::max_align_t) uint8_t bytes[128]{};
    };
    std::vector<std::unique_ptr<ClonedPNextNode>> pNextCopies;
    std::vector<VkPresentRegionKHR> fullRegions;
    if (anyVirtual) {
        if (!appWaitsConsumed && pPresentInfo->pWaitSemaphores != nullptr) {
            for (uint32_t i = 0; i < pPresentInfo->waitSemaphoreCount; ++i) {
                presentWaitSems.ptr[presentWaitSemCount++] = pPresentInfo->pWaitSemaphores[i];
            }
        }
        forwardPresent.waitSemaphoreCount = presentWaitSemCount;
        forwardPresent.pWaitSemaphores =
            (presentWaitSemCount == 0u) ? nullptr : presentWaitSems.ptr;

        // Replace render-space incremental present damage rects anywhere in pNext with
        // full-surface updates, cloning any preceding known present structs.
#ifdef VK_KHR_incremental_present
        if (FindPNextStruct(pPresentInfo->pNext, VK_STRUCTURE_TYPE_PRESENT_REGIONS_KHR) !=
            nullptr) {
            auto knownPresentStructSize = [](VkStructureType st) -> size_t {
                switch (st) {
                    case VK_STRUCTURE_TYPE_PRESENT_REGIONS_KHR:
                        return sizeof(VkPresentRegionsKHR);
#ifdef VK_KHR_present_id
                    case VK_STRUCTURE_TYPE_PRESENT_ID_KHR:
                        return sizeof(VkPresentIdKHR);
#endif
#ifdef VK_KHR_device_group
                    case VK_STRUCTURE_TYPE_DEVICE_GROUP_PRESENT_INFO_KHR:
                        return sizeof(VkDeviceGroupPresentInfoKHR);
#endif
#ifdef VK_GOOGLE_display_timing
                    case VK_STRUCTURE_TYPE_PRESENT_TIMES_INFO_GOOGLE:
                        return sizeof(VkPresentTimesInfoGOOGLE);
#endif
#ifdef VK_EXT_swapchain_maintenance1
                    case VK_STRUCTURE_TYPE_SWAPCHAIN_PRESENT_FENCE_INFO_EXT:
                        return sizeof(VkSwapchainPresentFenceInfoEXT);
                    case VK_STRUCTURE_TYPE_SWAPCHAIN_PRESENT_MODE_INFO_EXT:
                        return sizeof(VkSwapchainPresentModeInfoEXT);
#endif
#ifdef VK_EXT_frame_boundary
                    case VK_STRUCTURE_TYPE_FRAME_BOUNDARY_EXT:
                        return sizeof(VkFrameBoundaryEXT);
#endif
                    default:
                        return 0;
                }
            };

            const auto* cur = static_cast<const VkBaseInStructure*>(pPresentInfo->pNext);
            VkBaseOutStructure* prevOut = nullptr;
            void* newHead = nullptr;
            bool ok = true;
            while (cur != nullptr) {
                const size_t sz = knownPresentStructSize(cur->sType);
                if (sz == 0u || sz > sizeof(ClonedPNextNode::bytes)) {
                    ok = false;
                    break;
                }
                auto node = std::make_unique<ClonedPNextNode>();
                std::memcpy(node->bytes, cur, sz);
                auto* outNode = reinterpret_cast<VkBaseOutStructure*>(node->bytes);
                if (cur->sType == VK_STRUCTURE_TYPE_PRESENT_REGIONS_KHR) {
                    const auto* orig = reinterpret_cast<const VkPresentRegionsKHR*>(cur);
                    auto* copy = reinterpret_cast<VkPresentRegionsKHR*>(node->bytes);
                    fullRegions.assign(orig->swapchainCount, VkPresentRegionKHR{0, nullptr});
                    copy->pRegions = fullRegions.empty() ? nullptr : fullRegions.data();
                    // Keep remaining tail linked after replacing the target node.
                    outNode->pNext = const_cast<VkBaseOutStructure*>(
                        reinterpret_cast<const VkBaseOutStructure*>(cur->pNext));
                    if (newHead == nullptr) {
                        newHead = outNode;
                    } else if (prevOut != nullptr) {
                        prevOut->pNext = outNode;
                    }
                    pNextCopies.push_back(std::move(node));
                    break;
                }
                outNode->pNext = nullptr;
                if (newHead == nullptr) {
                    newHead = outNode;
                } else if (prevOut != nullptr) {
                    prevOut->pNext = outNode;
                }
                prevOut = outNode;
                pNextCopies.push_back(std::move(node));
                cur = cur->pNext;
            }
            if (ok && newHead != nullptr) {
                forwardPresent.pNext = newHead;
            }
        }
#endif
    }

    VkResult res = dev.queuePresentKHR(queue, &forwardPresent);
    for (uint32_t k = heldLockCount; k > 0u; --k) {
        heldLocks.ptr[k - 1u].lock.unlock();
        heldLocks.ptr[k - 1u].sc.reset();
    }
    if (res != VK_ERROR_DEVICE_LOST && presentedSlotCount > 0u) {
        for (uint32_t s = 0; s < presentedSlotCount; ++s) {
            const auto& ps = presentedSlots.ptr[s];
            const bool slotFailed = (forwardPresent.pResults != nullptr)
                                        ? (forwardPresent.pResults[ps.presentIdx] < 0)
                                        : (res < 0);
            if (slotFailed && ps.sc) {
                ResetFailedSlotSemaphore(dev, *ps.sc, ps.imageIndex, queue);
            }
        }
    }
    if (res == VK_SUCCESS && notifySuboptimal) {
        if (forwardPresent.pResults != nullptr) {
            for (uint32_t j = 0; j < forwardPresent.swapchainCount; ++j) {
                if (forwardPresent.pResults[j] == VK_SUCCESS) {
                    forwardPresent.pResults[j] = VK_SUBOPTIMAL_KHR;
                }
            }
        }
        return VK_SUBOPTIMAL_KHR;
    }
    return res;
}


}  // namespace radv_fsr
