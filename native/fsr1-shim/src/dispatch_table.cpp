#include "dispatch_table.h"

#include "config_manager.h"
#include "fsr1_pipeline.h"
#include "swapchain_hook.h"

#include <algorithm>
#include <cstring>
#include <unordered_set>

namespace radv_fsr {

DeviceState::DeviceState() = default;
DeviceState::~DeviceState() = default;

void PhysicalDeviceState::EnsureQueried() {
    std::call_once(initOnce, [this]() {
        if (!instance || physicalDevice == VK_NULL_HANDLE) {
            return;
        }

        if (instance->getPhysicalDeviceProperties) {
            instance->getPhysicalDeviceProperties(physicalDevice, &properties);
            ConfigManager::Instance().RefineChipFromVulkan(
                properties.vendorID, properties.deviceID, properties.deviceName);
        }
        if (instance->getPhysicalDeviceMemoryProperties) {
            instance->getPhysicalDeviceMemoryProperties(physicalDevice, &memoryProperties);
        }

        if (instance->getPhysicalDeviceQueueFamilyProperties) {
            uint32_t qfCount = 0;
            instance->getPhysicalDeviceQueueFamilyProperties(physicalDevice, &qfCount, nullptr);
            if (qfCount > 0) {
                queueFamilies.resize(qfCount);
                instance->getPhysicalDeviceQueueFamilyProperties(
                    physicalDevice, &qfCount, queueFamilies.data());
            }
        }

        const bool hasGetProps2Ext = instance->hasGetPhysicalDeviceProperties2Ext;
        bool supportsSubgroupSizeControl = false;
        if (instance->enumerateDeviceExtensionProperties) {
            uint32_t extCount = 0;
            if (instance->enumerateDeviceExtensionProperties(
                    physicalDevice, nullptr, &extCount, nullptr) == VK_SUCCESS &&
                extCount > 0) {
                std::vector<VkExtensionProperties> exts(extCount);
                if (instance->enumerateDeviceExtensionProperties(
                        physicalDevice, nullptr, &extCount, exts.data()) == VK_SUCCESS) {
                    for (uint32_t i = 0; i < extCount; ++i) {
                        const char* name = exts[i].extensionName;
                        if (std::strcmp(name, VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME) ==
                            0) {
                            supportsSwapchainMutableFormat = true;
                        } else if (std::strcmp(name, VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME) ==
                                   0) {
                            supportsImageFormatList = true;
                        } else if (std::strcmp(name, VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME) ==
                                   0) {
                            supportsShaderFloat16Int8Ext = true;
                        } else if (std::strcmp(name, VK_EXT_SUBGROUP_SIZE_CONTROL_EXTENSION_NAME) ==
                                   0) {
                            supportsSubgroupSizeControlExt = true;
                        }
                    }
                }
            }
        }

        const uint32_t effectiveApi = std::min(properties.apiVersion, instance->apiVersion);
        if (effectiveApi >= VK_API_VERSION_1_2) {
            supportsImageFormatList = true;
        }

        const bool canUseFeatures2 =
            (effectiveApi >= VK_API_VERSION_1_1 && instance->getPhysicalDeviceFeatures2 != nullptr) ||
            (hasGetProps2Ext && instance->getPhysicalDeviceFeatures2KHR != nullptr);
        PFN_vkGetPhysicalDeviceFeatures2 fnFeatures2 =
            (effectiveApi >= VK_API_VERSION_1_1 && instance->getPhysicalDeviceFeatures2 != nullptr)
                ? instance->getPhysicalDeviceFeatures2
                : instance->getPhysicalDeviceFeatures2KHR;

        const bool canQueryFp16 =
            (effectiveApi >= VK_API_VERSION_1_2) || supportsShaderFloat16Int8Ext;

        if (canUseFeatures2 && fnFeatures2) {
            VkPhysicalDeviceShaderFloat16Int8Features fp16Features{};
            fp16Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES;
            fp16Features.pNext = nullptr;

            void* chainHead = canQueryFp16 ? static_cast<void*>(&fp16Features) : nullptr;
#ifdef VK_VERSION_1_3
            VkPhysicalDeviceSubgroupSizeControlFeatures subgroupFeatures{};
            subgroupFeatures.sType =
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES;
            subgroupFeatures.pNext = chainHead;
            const bool canQuerySubgroup =
                (effectiveApi >= VK_API_VERSION_1_3) ||
                (effectiveApi >= VK_API_VERSION_1_1 && supportsSubgroupSizeControlExt);
            if (canQuerySubgroup) {
                chainHead = static_cast<void*>(&subgroupFeatures);
            }
#endif

            VkPhysicalDeviceFeatures2 features2{};
            features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
            features2.pNext = chainHead;

            fnFeatures2(physicalDevice, &features2);
            supportsShaderInt16 = (features2.features.shaderInt16 == VK_TRUE);
            if (canQueryFp16) {
                supportsShaderFloat16 = (fp16Features.shaderFloat16 == VK_TRUE);
            }
#ifdef VK_VERSION_1_3
            if (canQuerySubgroup) {
                supportsSubgroupSizeControl = (subgroupFeatures.subgroupSizeControl == VK_TRUE);
            }
#endif
        } else if (instance->getPhysicalDeviceFeatures) {
            VkPhysicalDeviceFeatures features{};
            instance->getPhysicalDeviceFeatures(physicalDevice, &features);
            supportsShaderInt16 = (features.shaderInt16 == VK_TRUE);
        }

#ifdef VK_VERSION_1_3
        const bool canUseProps2 =
            (effectiveApi >= VK_API_VERSION_1_1 &&
             instance->getPhysicalDeviceProperties2 != nullptr) ||
            (hasGetProps2Ext && instance->getPhysicalDeviceProperties2KHR != nullptr);
        PFN_vkGetPhysicalDeviceProperties2 fnProps2 =
            (effectiveApi >= VK_API_VERSION_1_1 &&
             instance->getPhysicalDeviceProperties2 != nullptr)
                ? instance->getPhysicalDeviceProperties2
                : instance->getPhysicalDeviceProperties2KHR;
        if (supportsSubgroupSizeControl && canUseProps2 && fnProps2) {
            VkPhysicalDeviceSubgroupSizeControlProperties subgroupProps{};
            subgroupProps.sType =
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_PROPERTIES;
            subgroupProps.pNext = nullptr;

            VkPhysicalDeviceProperties2 props2{};
            props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
            props2.pNext = &subgroupProps;

            fnProps2(physicalDevice, &props2);
            supportsWave32Compute =
                (subgroupProps.minSubgroupSize <= 32u && subgroupProps.maxSubgroupSize >= 32u &&
                 subgroupProps.maxComputeWorkgroupSubgroups >= 2u &&
                 (subgroupProps.requiredSubgroupSizeStages & VK_SHADER_STAGE_COMPUTE_BIT) != 0);
        }
#endif
    });
}

uint32_t DeviceState::FindMemoryType(uint32_t typeBits,
                                     VkMemoryPropertyFlags preferred,
                                     VkMemoryPropertyFlags fallback) const {
    if (!physicalDevice) {
        return UINT32_MAX;
    }
    const auto& memProps = physicalDevice->memoryProperties;
    const uint32_t typeCount = std::min(memProps.memoryTypeCount, 32u);
    for (uint32_t i = 0; i < typeCount; ++i) {
        if ((typeBits & (1u << i)) != 0 &&
            (memProps.memoryTypes[i].propertyFlags & preferred) == preferred) {
            return i;
        }
    }
    if (fallback != preferred) {
        for (uint32_t i = 0; i < typeCount; ++i) {
            if ((typeBits & (1u << i)) != 0 &&
                (memProps.memoryTypes[i].propertyFlags & fallback) == fallback) {
                return i;
            }
        }
    }
    for (uint32_t i = 0; i < typeCount; ++i) {
        if ((typeBits & (1u << i)) != 0) {
            return i;
        }
    }
    return UINT32_MAX;
}

DispatchTable& DispatchTable::Instance() {
    static DispatchTable instance;
    return instance;
}

void DispatchTable::EraseVirtualStateForDeviceLocked(
    VkDevice device,
    std::vector<VkFramebuffer>* outShadowFramebuffers) {
    for (auto itImg = virtualImages_.begin(); itImg != virtualImages_.end();) {
        if (itImg->second.device == device) {
            itImg = virtualImages_.erase(itImg);
        } else {
            ++itImg;
        }
    }
    for (auto itView = virtualImageViews_.begin(); itView != virtualImageViews_.end();) {
        if (itView->second.device == device) {
            itView = virtualImageViews_.erase(itView);
        } else {
            ++itView;
        }
    }
    for (auto itFb = virtualFramebuffers_.begin(); itFb != virtualFramebuffers_.end();) {
        if (itFb->second.device == device) {
            itFb = virtualFramebuffers_.erase(itFb);
        } else {
            ++itFb;
        }
    }
    for (auto itIl = imagelessFramebuffers_.begin(); itIl != imagelessFramebuffers_.end();) {
        if (itIl->second.device == device) {
            if (outShadowFramebuffers != nullptr) {
                for (const auto& kv : itIl->second.shadows) {
                    if (kv.second != VK_NULL_HANDLE) {
                        outShadowFramebuffers->push_back(kv.second);
                    }
                }
                for (VkFramebuffer retired : itIl->second.retiredShadows) {
                    if (retired != VK_NULL_HANDLE) {
                        outShadowFramebuffers->push_back(retired);
                    }
                }
            }
            itIl = imagelessFramebuffers_.erase(itIl);
        } else {
            ++itIl;
        }
    }
    virtualImageFast_.RebuildLocked(virtualImages_);
    virtualImageViewFast_.RebuildLocked(virtualImageViews_);
    virtualFramebufferFast_.RebuildLocked(virtualFramebuffers_);
    virtualImageCount_.store(static_cast<uint32_t>(virtualImages_.size()),
                             std::memory_order_release);
    virtualImageViewCount_.store(static_cast<uint32_t>(virtualImageViews_.size()),
                                 std::memory_order_release);
    virtualFramebufferCount_.store(static_cast<uint32_t>(virtualFramebuffers_.size()),
                                   std::memory_order_release);
    imagelessFramebufferCount_.store(static_cast<uint32_t>(imagelessFramebuffers_.size()),
                                     std::memory_order_release);
}

void DispatchTable::EraseImageMetaForDevice(VkDevice device) {
    uint32_t erased = 0u;
    for (auto& bucket : imageMetaBuckets_) {
        std::unique_lock lock(bucket.mutex);
        for (auto it = bucket.map.begin(); it != bucket.map.end();) {
            if (it->second.device == device) {
                it = bucket.map.erase(it);
                ++erased;
            } else {
                ++it;
            }
        }
    }
    if (erased > 0u) {
        uint32_t cur = imageMetaCount_.load(std::memory_order_acquire);
        while (cur > 0u) {
            const uint32_t next = (cur > erased) ? (cur - erased) : 0u;
            if (imageMetaCount_.compare_exchange_weak(
                    cur, next, std::memory_order_acq_rel, std::memory_order_acquire)) {
                break;
            }
        }
    }
}

void DispatchTable::EraseCmdBuffersForDeviceLocked(VkDevice device) {
    std::unordered_set<VkCommandPool> removedPools;
    for (auto itCmd = cmdBuffers_.begin(); itCmd != cmdBuffers_.end();) {
        if (!itCmd->second || !itCmd->second->device || itCmd->second->device->device == device) {
            if (itCmd->second) {
                itCmd->second->dead.store(true, std::memory_order_release);
                removedPools.insert(itCmd->second->pool);
            }
            itCmd = cmdBuffers_.erase(itCmd);
        } else {
            ++itCmd;
        }
    }
    for (auto itMeta = poolMeta_.begin(); itMeta != poolMeta_.end();) {
        if (itMeta->second.device == device || removedPools.count(itMeta->first) > 0) {
            removedPools.insert(itMeta->first);
            itMeta = poolMeta_.erase(itMeta);
        } else {
            ++itMeta;
        }
    }
    for (VkCommandPool pool : removedPools) {
        poolCmdBuffers_.erase(pool);
    }
    cmdBufferGen_.fetch_add(1u, std::memory_order_release);
}

void DispatchTable::AddInstance(std::shared_ptr<InstanceState> state) {
    if (!state || state->instance == VK_NULL_HANDLE) {
        return;
    }
    std::unique_lock lock(mutex_);
    instances_[state->instance] = std::move(state);
}

std::shared_ptr<InstanceState> DispatchTable::GetInstance(VkInstance instance) const {
    std::shared_lock lock(mutex_);
    auto it = instances_.find(instance);
    return (it != instances_.end()) ? it->second : nullptr;
}

std::shared_ptr<InstanceState> DispatchTable::RemoveByInstance(VkInstance instance) {
    std::unique_lock lock(mutex_);
    auto it = instances_.find(instance);
    if (it == instances_.end()) {
        return nullptr;
    }
    std::shared_ptr<InstanceState> removed = std::move(it->second);
    instances_.erase(it);

    std::vector<VkDevice> removedDevices;
    for (auto scIt = swapchains_.begin(); scIt != swapchains_.end();) {
        const auto* dev = scIt->second ? scIt->second->device.get() : nullptr;
        const auto* pd = (dev && dev->physicalDevice) ? dev->physicalDevice.get() : nullptr;
        if (!scIt->second || !pd || pd->instance.get() == removed.get()) {
            if (scIt->second && scIt->second->upscalingRegistered) {
                scIt->second->upscalingRegistered = false;
                DecrementUpscalingSwapchains();
            }
            scIt = swapchains_.erase(scIt);
        } else {
            ++scIt;
        }
    }

    for (auto halIt = halWsiImages_.begin(); halIt != halWsiImages_.end();) {
        const auto* dev = halIt->second ? halIt->second->device.get() : nullptr;
        const auto* pd = (dev && dev->physicalDevice) ? dev->physicalDevice.get() : nullptr;
        if (!halIt->second || !pd || pd->instance.get() == removed.get()) {
            if (halIt->second && halIt->second->upscalingRegistered) {
                halIt->second->upscalingRegistered = false;
                DecrementUpscalingSwapchains();
            }
            halIt = halWsiImages_.erase(halIt);
        } else {
            ++halIt;
        }
    }
    halWsiImageCount_.store(static_cast<uint32_t>(halWsiImages_.size()), std::memory_order_release);
    halWsiImageFast_.RebuildLocked(halWsiImages_);

    for (auto qIt = queues_.begin(); qIt != queues_.end();) {
        const auto* dev = qIt->second ? qIt->second->device.get() : nullptr;
        const auto* pd = (dev && dev->physicalDevice) ? dev->physicalDevice.get() : nullptr;
        if (!qIt->second || !pd || pd->instance.get() == removed.get()) {
            qIt = queues_.erase(qIt);
        } else {
            ++qIt;
        }
    }

    for (auto devIt = devices_.begin(); devIt != devices_.end();) {
        const auto* pd = (devIt->second && devIt->second->physicalDevice)
                             ? devIt->second->physicalDevice.get()
                             : nullptr;
        if (!devIt->second || !pd || pd->instance.get() == removed.get()) {
            if (devIt->second) {
                removedDevices.push_back(devIt->first);
            }
            devIt = devices_.erase(devIt);
        } else {
            ++devIt;
        }
    }

    for (auto pdIt = physicalDevices_.begin(); pdIt != physicalDevices_.end();) {
        if (!pdIt->second || pdIt->second->instance.get() == removed.get()) {
            pdIt = physicalDevices_.erase(pdIt);
        } else {
            ++pdIt;
        }
    }
    deviceFast_.RebuildLocked(devices_);
    lock.unlock();

    if (!removedDevices.empty()) {
        {
            std::unique_lock vLock(virtualMutex_);
            for (VkDevice d : removedDevices) {
                EraseVirtualStateForDeviceLocked(d);
            }
        }
        for (VkDevice d : removedDevices) {
            EraseImageMetaForDevice(d);
        }
        {
            std::unique_lock cLock(cmdBufferMutex_);
            for (VkDevice d : removedDevices) {
                EraseCmdBuffersForDeviceLocked(d);
            }
        }
    }
    return removed;
}

void DispatchTable::AddPhysicalDevice(std::shared_ptr<PhysicalDeviceState> state) {
    if (!state || state->physicalDevice == VK_NULL_HANDLE) {
        return;
    }
    std::unique_lock lock(mutex_);
    auto [it, inserted] = physicalDevices_.try_emplace(state->physicalDevice, state);
    if (!inserted && (!it->second || it->second->instance != state->instance)) {
        it->second = std::move(state);
    }
}

std::shared_ptr<PhysicalDeviceState> DispatchTable::GetPhysicalDevice(
    VkPhysicalDevice physDev) const {
    std::shared_lock lock(mutex_);
    auto it = physicalDevices_.find(physDev);
    return (it != physicalDevices_.end()) ? it->second : nullptr;
}

std::shared_ptr<PhysicalDeviceState> DispatchTable::GetOrRegisterPhysicalDevice(
    VkPhysicalDevice physDev) {
    if (physDev == VK_NULL_HANDLE) {
        return nullptr;
    }
    if (auto existing = GetPhysicalDevice(physDev)) {
        return existing;
    }

    std::vector<std::shared_ptr<InstanceState>> instancesCopy;
    {
        std::shared_lock lock(mutex_);
        instancesCopy.reserve(instances_.size());
        for (const auto& [_, inst] : instances_) {
            if (inst && inst->enumeratePhysicalDevices) {
                instancesCopy.push_back(inst);
            }
        }
    }

    for (const auto& inst : instancesCopy) {
        uint32_t count = 0;
        if (inst->enumeratePhysicalDevices(inst->instance, &count, nullptr) != VK_SUCCESS ||
            count == 0) {
            continue;
        }
        std::vector<VkPhysicalDevice> devs(count);
        const VkResult res = inst->enumeratePhysicalDevices(inst->instance, &count, devs.data());
        if (res != VK_SUCCESS && res != VK_INCOMPLETE) {
            continue;
        }
        for (uint32_t i = 0; i < count; ++i) {
            if (devs[i] == physDev) {
                auto pdState = std::make_shared<PhysicalDeviceState>();
                pdState->physicalDevice = physDev;
                pdState->instance = inst;
                AddPhysicalDevice(pdState);
                return pdState;
            }
        }
    }
    return nullptr;
}

void DispatchTable::AddDevice(std::shared_ptr<DeviceState> state) {
    if (!state || state->device == VK_NULL_HANDLE) {
        return;
    }
    std::unique_lock lock(mutex_);
    devices_[state->device] = std::move(state);
    deviceFast_.RebuildLocked(devices_);
}

std::shared_ptr<DeviceState> DispatchTable::GetDevice(VkDevice device) const {
    std::shared_lock lock(mutex_);
    auto it = devices_.find(device);
    return (it != devices_.end()) ? it->second : nullptr;
}

DeviceState* DispatchTable::GetDeviceRaw(VkDevice device) const {
    if (device == VK_NULL_HANDLE) {
        return nullptr;
    }
    bool overflow = false;
    DeviceState* fast = deviceFast_.Find(RawHandleBits(device), overflow);
    if (!overflow) {
        return fast;
    }
    return GetDevice(device).get();
}

DeviceState* DispatchTable::GetAnyDeviceRaw() const {
    if (DeviceState* fast = deviceFast_.FirstLive()) {
        return fast;
    }
    std::shared_lock lock(mutex_);
    return devices_.empty() ? nullptr : devices_.begin()->second.get();
}

std::shared_ptr<DeviceState> DispatchTable::RemoveByDevice(
    VkDevice device,
    std::vector<std::shared_ptr<SwapchainState>>& outSwapchains,
    std::vector<std::shared_ptr<HalWsiImageState>>& outHalImages,
    std::vector<VkFramebuffer>& outShadowFramebuffers) {
    outSwapchains.clear();
    outHalImages.clear();
    outShadowFramebuffers.clear();
    std::unique_lock lock(mutex_);
    auto it = devices_.find(device);
    if (it == devices_.end()) {
        return nullptr;
    }
    std::shared_ptr<DeviceState> removed = std::move(it->second);
    devices_.erase(it);

    for (auto qIt = queues_.begin(); qIt != queues_.end();) {
        if (!qIt->second || qIt->second->device.get() == removed.get()) {
            qIt = queues_.erase(qIt);
        } else {
            ++qIt;
        }
    }

    for (auto scIt = swapchains_.begin(); scIt != swapchains_.end();) {
        if (!scIt->second || scIt->second->device.get() == removed.get()) {
            if (scIt->second) {
                outSwapchains.push_back(scIt->second);
            }
            scIt = swapchains_.erase(scIt);
        } else {
            ++scIt;
        }
    }

    for (auto halIt = halWsiImages_.begin(); halIt != halWsiImages_.end();) {
        if (!halIt->second || halIt->second->device.get() == removed.get()) {
            if (halIt->second) {
                outHalImages.push_back(halIt->second);
            }
            halIt = halWsiImages_.erase(halIt);
        } else {
            ++halIt;
        }
    }
    halWsiImageCount_.store(static_cast<uint32_t>(halWsiImages_.size()), std::memory_order_release);
    halWsiImageFast_.RebuildLocked(halWsiImages_);
    deviceFast_.RebuildLocked(devices_);
    lock.unlock();

    {
        std::unique_lock vLock(virtualMutex_);
        EraseVirtualStateForDeviceLocked(device, &outShadowFramebuffers);
    }
    EraseImageMetaForDevice(device);
    {
        std::unique_lock cLock(cmdBufferMutex_);
        EraseCmdBuffersForDeviceLocked(device);
    }
    return removed;
}

void DispatchTable::AddQueue(std::shared_ptr<QueueState> state) {
    if (!state || state->queue == VK_NULL_HANDLE) {
        return;
    }
    std::unique_lock lock(mutex_);
    queues_[state->queue] = std::move(state);
}

std::shared_ptr<QueueState> DispatchTable::GetQueue(VkQueue queue) const {
    std::shared_lock lock(mutex_);
    auto it = queues_.find(queue);
    return (it != queues_.end()) ? it->second : nullptr;
}

void DispatchTable::AddSwapchain(std::shared_ptr<SwapchainState> state) {
    if (!state || state->swapchain == VK_NULL_HANDLE) {
        return;
    }
    std::unique_lock lock(mutex_);
    swapchains_[state->swapchain] = std::move(state);
}

std::shared_ptr<SwapchainState> DispatchTable::GetSwapchain(VkSwapchainKHR swapchain) const {
    std::shared_lock lock(mutex_);
    auto it = swapchains_.find(swapchain);
    return (it != swapchains_.end()) ? it->second : nullptr;
}

std::shared_ptr<SwapchainState> DispatchTable::RemoveSwapchain(VkSwapchainKHR swapchain) {
    std::unique_lock lock(mutex_);
    auto it = swapchains_.find(swapchain);
    if (it == swapchains_.end()) {
        return nullptr;
    }
    std::shared_ptr<SwapchainState> removed = std::move(it->second);
    swapchains_.erase(it);
    return removed;
}

void DispatchTable::AddHalWsiImage(VkImage virtualImg, std::shared_ptr<HalWsiImageState> state) {
    if (virtualImg == VK_NULL_HANDLE || !state) {
        return;
    }
    std::unique_lock lock(mutex_);
    halWsiImages_[virtualImg] = std::move(state);
    halWsiImageCount_.store(static_cast<uint32_t>(halWsiImages_.size()), std::memory_order_release);
    halWsiImageFast_.RebuildLocked(halWsiImages_);
}

std::shared_ptr<HalWsiImageState> DispatchTable::GetHalWsiImage(VkImage virtualImg) const {
    if (virtualImg == VK_NULL_HANDLE ||
        halWsiImageCount_.load(std::memory_order_acquire) == 0u ||
        halWsiImageFast_.DefinitelyMissing(RawHandleBits(virtualImg))) {
        return nullptr;
    }
    std::shared_lock lock(mutex_);
    auto it = halWsiImages_.find(virtualImg);
    return (it != halWsiImages_.end()) ? it->second : nullptr;
}

std::shared_ptr<HalWsiImageState> DispatchTable::RemoveHalWsiImage(VkImage virtualImg) {
    if (virtualImg == VK_NULL_HANDLE ||
        halWsiImageCount_.load(std::memory_order_acquire) == 0u ||
        halWsiImageFast_.DefinitelyMissing(RawHandleBits(virtualImg))) {
        return nullptr;
    }
    {
        std::shared_lock lock(mutex_);
        if (halWsiImages_.find(virtualImg) == halWsiImages_.end()) {
            return nullptr;
        }
    }
    std::unique_lock lock(mutex_);
    auto it = halWsiImages_.find(virtualImg);
    if (it == halWsiImages_.end()) {
        return nullptr;
    }
    std::shared_ptr<HalWsiImageState> removed = std::move(it->second);
    halWsiImages_.erase(it);
    halWsiImageCount_.store(static_cast<uint32_t>(halWsiImages_.size()), std::memory_order_release);
    halWsiImageFast_.RebuildLocked(halWsiImages_);
    return removed;
}

void DispatchTable::IncrementUpscalingSwapchains() {
    activeUpscalingSwapchains_.fetch_add(1u, std::memory_order_acq_rel);
}

void DispatchTable::DecrementUpscalingSwapchains() {
    uint32_t cur = activeUpscalingSwapchains_.load(std::memory_order_acquire);
    while (cur > 0u &&
           !activeUpscalingSwapchains_.compare_exchange_weak(
               cur, cur - 1u, std::memory_order_acq_rel, std::memory_order_acquire)) {
    }
}

void DispatchTable::RegisterVirtualImages(VkDevice device,
                                          const std::vector<VkImage>& images,
                                          VkExtent2D renderExtent,
                                          VkExtent2D displayExtent,
                                          bool createdInDisplaySpace,
                                          VkImageCreateFlags flags,
                                          VkImageUsageFlags usage) {
    if (device == VK_NULL_HANDLE || images.empty()) {
        return;
    }
    std::unique_lock lock(virtualMutex_);
    const uint64_t gen = ++virtualGenerationCounter_;
    for (VkImage img : images) {
        if (img != VK_NULL_HANDLE) {
            virtualImages_[img] = VirtualExtentEntry{
                device, renderExtent, displayExtent, createdInDisplaySpace, flags, usage, gen};
        }
    }
    virtualImageFast_.RebuildLocked(virtualImages_);
    virtualImageCount_.store(static_cast<uint32_t>(virtualImages_.size()),
                             std::memory_order_release);
}

void DispatchTable::UnregisterVirtualImages(const std::vector<VkImage>& images) {
    if (images.empty() || virtualImageCount_.load(std::memory_order_acquire) == 0u) {
        return;
    }
    std::unique_lock lock(virtualMutex_);
    std::unordered_set<VkImageView> removedViews;
    for (VkImage img : images) {
        if (img == VK_NULL_HANDLE) {
            continue;
        }
        virtualImages_.erase(img);
        for (auto it = virtualImageViews_.begin(); it != virtualImageViews_.end();) {
            if (it->second.image == img) {
                removedViews.insert(it->first);
                it = virtualImageViews_.erase(it);
            } else {
                ++it;
            }
        }
    }
    if (!removedViews.empty()) {
        for (auto itFb = virtualFramebuffers_.begin(); itFb != virtualFramebuffers_.end();) {
            bool matches = false;
            for (VkImageView v : itFb->second.attachments) {
                if (removedViews.count(v) != 0) {
                    matches = true;
                    break;
                }
            }
            if (matches) {
                itFb = virtualFramebuffers_.erase(itFb);
            } else {
                ++itFb;
            }
        }
    }
    virtualImageFast_.RebuildLocked(virtualImages_);
    virtualImageViewFast_.RebuildLocked(virtualImageViews_);
    virtualFramebufferFast_.RebuildLocked(virtualFramebuffers_);
    virtualImageCount_.store(static_cast<uint32_t>(virtualImages_.size()),
                             std::memory_order_release);
    virtualImageViewCount_.store(static_cast<uint32_t>(virtualImageViews_.size()),
                                 std::memory_order_release);
    virtualFramebufferCount_.store(static_cast<uint32_t>(virtualFramebuffers_.size()),
                                   std::memory_order_release);
}

bool DispatchTable::FindVirtualImage(VkImage image, VirtualExtentEntry& outEntry) const {
    if (image == VK_NULL_HANDLE || virtualImageCount_.load(std::memory_order_acquire) == 0u ||
        virtualImageFast_.DefinitelyMissing(RawHandleBits(image))) {
        return false;
    }
    std::shared_lock lock(virtualMutex_);
    auto it = virtualImages_.find(image);
    if (it == virtualImages_.end()) {
        return false;
    }
    outEntry = it->second;
    return true;
}

void DispatchTable::RegisterVirtualImageView(VkImageView view,
                                             VkDevice device,
                                             VkImage image,
                                             VkExtent2D renderExtent,
                                             VkExtent2D displayExtent,
                                             bool createdInDisplaySpace,
                                             VkImageCreateFlags flags,
                                             VkImageUsageFlags usage) {
    if (view == VK_NULL_HANDLE || device == VK_NULL_HANDLE || image == VK_NULL_HANDLE) {
        return;
    }
    std::unique_lock lock(virtualMutex_);
    uint64_t gen = 0;
    auto imgIt = virtualImages_.find(image);
    if (imgIt != virtualImages_.end()) {
        if (flags == 0) {
            flags = imgIt->second.flags;
        }
        if (usage == 0) {
            usage = imgIt->second.usage;
        }
        gen = imgIt->second.generation;
    }
    virtualImageViews_[view] = VirtualImageViewEntry{
        device, image, renderExtent, displayExtent, createdInDisplaySpace, flags, usage, gen};
    virtualImageViewFast_.RebuildLocked(virtualImageViews_);
    virtualImageViewCount_.store(static_cast<uint32_t>(virtualImageViews_.size()),
                                 std::memory_order_release);
}

void DispatchTable::UnregisterVirtualImageView(VkImageView view) {
    if (view == VK_NULL_HANDLE || virtualImageViewCount_.load(std::memory_order_acquire) == 0u ||
        virtualImageViewFast_.DefinitelyMissing(RawHandleBits(view))) {
        return;
    }
    std::unique_lock lock(virtualMutex_);
    if (virtualImageViews_.erase(view) == 0u) {
        return;
    }
    virtualImageViewFast_.RebuildLocked(virtualImageViews_);
    virtualImageViewCount_.store(static_cast<uint32_t>(virtualImageViews_.size()),
                                 std::memory_order_release);
    bool fbErased = false;
    for (auto it = virtualFramebuffers_.begin(); it != virtualFramebuffers_.end();) {
        const auto& atts = it->second.attachments;
        if (std::find(atts.begin(), atts.end(), view) != atts.end()) {
            it = virtualFramebuffers_.erase(it);
            fbErased = true;
        } else {
            ++it;
        }
    }
    if (fbErased) {
        virtualFramebufferFast_.RebuildLocked(virtualFramebuffers_);
        virtualFramebufferCount_.store(static_cast<uint32_t>(virtualFramebuffers_.size()),
                                       std::memory_order_release);
    }
}

bool DispatchTable::FindVirtualImageView(VkImageView view, VirtualExtentEntry& outEntry) const {
    if (view == VK_NULL_HANDLE || virtualImageViewCount_.load(std::memory_order_acquire) == 0u ||
        virtualImageViewFast_.DefinitelyMissing(RawHandleBits(view))) {
        return false;
    }
    std::shared_lock lock(virtualMutex_);
    auto it = virtualImageViews_.find(view);
    if (it == virtualImageViews_.end()) {
        return false;
    }
    outEntry = VirtualExtentEntry{
        it->second.device,
        it->second.renderExtent,
        it->second.displayExtent,
        it->second.createdInDisplaySpace,
        it->second.flags,
        it->second.usage,
        it->second.generation};
    return true;
}

void DispatchTable::RegisterImagelessFramebuffer(
    VkFramebuffer fb,
    VkDevice device,
    const VkFramebufferCreateInfo& ci,
    const VkFramebufferAttachmentsCreateInfo* attInfo) {
    if (fb == VK_NULL_HANDLE || device == VK_NULL_HANDLE || attInfo == nullptr ||
        attInfo->pAttachmentImageInfos == nullptr || attInfo->attachmentImageInfoCount == 0u) {
        return;
    }
    ImagelessFramebufferEntry entry{};
    entry.device = device;
    entry.flags = ci.flags;
    entry.renderPass = ci.renderPass;
    entry.width = ci.width;
    entry.height = ci.height;
    entry.layers = ci.layers;
    entry.attachments.reserve(attInfo->attachmentImageInfoCount);
    for (uint32_t i = 0; i < attInfo->attachmentImageInfoCount; ++i) {
        const auto& info = attInfo->pAttachmentImageInfos[i];
        ImagelessAttachmentMeta meta{};
        meta.flags = info.flags;
        meta.usage = info.usage;
        meta.width = info.width;
        meta.height = info.height;
        meta.layerCount = info.layerCount;
        if (info.pViewFormats != nullptr && info.viewFormatCount > 0u) {
            meta.viewFormats.assign(info.pViewFormats, info.pViewFormats + info.viewFormatCount);
        }
        entry.attachments.push_back(std::move(meta));
    }
    std::unique_lock lock(virtualMutex_);
    imagelessFramebuffers_[fb] = std::move(entry);
    imagelessFramebufferCount_.store(static_cast<uint32_t>(imagelessFramebuffers_.size()),
                                     std::memory_order_release);
}

bool DispatchTable::GetOrCreateImagelessShadowFramebuffer(const DeviceState& dev,
                                                          VkFramebuffer fb,
                                                          VkExtent2D renderExtent,
                                                          uint64_t virtualAttMask,
                                                          const VkImageView* boundAttachments,
                                                          uint32_t boundAttachmentCount,
                                                          VkFramebuffer& outShadowFb) {
    outShadowFb = VK_NULL_HANDLE;
    if (fb == VK_NULL_HANDLE || virtualAttMask == 0u || !dev.createFramebuffer ||
        imagelessFramebufferCount_.load(std::memory_order_acquire) == 0u) {
        return false;
    }
    ImagelessShadowKey key{renderExtent.width, renderExtent.height, virtualAttMask, 0u};
    ImagelessFramebufferEntry entryCopy{};
    constexpr size_t kInlineAttCap = 16;
    std::pair<VkImageCreateFlags, VkImageUsageFlags> inlineOverrides[kInlineAttCap]{};
    uint8_t inlineHasOverride[kInlineAttCap]{};
    std::vector<std::pair<VkImageCreateFlags, VkImageUsageFlags>> heapOverrides;
    std::vector<uint8_t> heapHasOverride;
    std::pair<VkImageCreateFlags, VkImageUsageFlags>* slotOverrides = inlineOverrides;
    uint8_t* hasSlotOverride = inlineHasOverride;
    {
        std::shared_lock rlock(virtualMutex_);
        auto it = imagelessFramebuffers_.find(fb);
        if (it == imagelessFramebuffers_.end()) {
            return false;
        }
        const size_t attCountLocked = it->second.attachments.size();
        if (attCountLocked > kInlineAttCap) {
            heapOverrides.resize(attCountLocked, {0u, 0u});
            heapHasOverride.resize(attCountLocked, 0u);
            slotOverrides = heapOverrides.data();
            hasSlotOverride = heapHasOverride.data();
        }
        uint64_t overridesHash = 14695981039346656037ULL;
        auto mixU64 = [&](uint64_t v) {
            overridesHash ^= v;
            overridesHash *= 1099511628211ULL;
        };
        bool attrMismatch = false;
        bool dimNeedsShrink =
            (it->second.width > renderExtent.width || it->second.height > renderExtent.height);
        if (boundAttachments != nullptr) {
            for (size_t i = 0; i < attCountLocked && i < boundAttachmentCount; ++i) {
                if (i >= 64u || (virtualAttMask & (1ULL << i)) == 0u) {
                    continue;
                }
                const auto& meta = it->second.attachments[i];
                if (meta.width > renderExtent.width || meta.height > renderExtent.height) {
                    dimNeedsShrink = true;
                }
                auto vIt = virtualImageViews_.find(boundAttachments[i]);
                if (vIt != virtualImageViews_.end()) {
                    slotOverrides[i] = {vIt->second.flags, vIt->second.usage};
                    hasSlotOverride[i] = 1u;
                    if (meta.flags != vIt->second.flags || meta.usage != vIt->second.usage) {
                        attrMismatch = true;
                    }
                    mixU64(static_cast<uint64_t>(i) + 1u);
                    mixU64(static_cast<uint64_t>(vIt->second.flags));
                    mixU64(static_cast<uint64_t>(vIt->second.usage));
                }
            }
        }
        if (!dimNeedsShrink && !attrMismatch) {
            return false;
        }
        key.slotOverridesHash = overridesHash;
        for (const auto& kv : it->second.shadows) {
            if (kv.first == key) {
                outShadowFb = kv.second;
                return outShadowFb != VK_NULL_HANDLE;
            }
        }
        entryCopy = it->second;
        entryCopy.shadows.clear();
        entryCopy.retiredShadows.clear();
    }

    const uint32_t attCount = static_cast<uint32_t>(entryCopy.attachments.size());
    std::vector<VkFramebufferAttachmentImageInfo> attInfos(attCount);
    for (uint32_t i = 0; i < attCount; ++i) {
        const auto& meta = entryCopy.attachments[i];
        auto& dst = attInfos[i];
        dst = {};
        dst.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_ATTACHMENT_IMAGE_INFO;
        const bool isVirtSlot = (i < 64u) && ((virtualAttMask & (1ULL << i)) != 0u);
        if (isVirtSlot && hasSlotOverride[i]) {
            dst.flags = slotOverrides[i].first;
            dst.usage = slotOverrides[i].second;
        } else {
            dst.flags = meta.flags;
            dst.usage = meta.usage;
        }
        dst.width = isVirtSlot ? std::min(meta.width, renderExtent.width) : meta.width;
        dst.height = isVirtSlot ? std::min(meta.height, renderExtent.height) : meta.height;
        dst.layerCount = meta.layerCount;
        dst.viewFormatCount = static_cast<uint32_t>(meta.viewFormats.size());
        dst.pViewFormats = meta.viewFormats.empty() ? nullptr : meta.viewFormats.data();
    }

    VkFramebufferAttachmentsCreateInfo attCreate{};
    attCreate.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_ATTACHMENTS_CREATE_INFO;
    attCreate.attachmentImageInfoCount = attCount;
    attCreate.pAttachmentImageInfos = attInfos.data();

    VkFramebufferCreateInfo fbCreate{};
    fbCreate.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fbCreate.pNext = &attCreate;
    fbCreate.flags = entryCopy.flags | VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT;
    fbCreate.renderPass = entryCopy.renderPass;
    fbCreate.attachmentCount = attCount;
    fbCreate.pAttachments = nullptr;
    fbCreate.width = std::min(entryCopy.width, renderExtent.width);
    fbCreate.height = std::min(entryCopy.height, renderExtent.height);
    fbCreate.layers = entryCopy.layers;

    VkFramebuffer created = VK_NULL_HANDLE;
    if (dev.createFramebuffer(dev.device, &fbCreate, nullptr, &created) != VK_SUCCESS ||
        created == VK_NULL_HANDLE) {
        return false;
    }

    bool duplicate = false;
    {
        std::unique_lock wlock(virtualMutex_);
        auto it = imagelessFramebuffers_.find(fb);
        if (it == imagelessFramebuffers_.end()) {
            duplicate = true;
        } else {
            for (const auto& kv : it->second.shadows) {
                if (kv.first == key) {
                    outShadowFb = kv.second;
                    duplicate = true;
                    break;
                }
            }
            if (!duplicate) {
                // Defer destroying evicted shadow FBs until parent FB/device teardown to avoid
                // GPU use-after-free on in-flight or reusable command buffers.
                if (it->second.shadows.size() >= 64u) {
                    const VkFramebuffer evicted = it->second.shadows.front().second;
                    if (evicted != VK_NULL_HANDLE) {
                        it->second.retiredShadows.push_back(evicted);
                    }
                    it->second.shadows.erase(it->second.shadows.begin());
                }
                it->second.shadows.emplace_back(key, created);
                outShadowFb = created;
            }
        }
    }
    if (duplicate && dev.destroyFramebuffer) {
        dev.destroyFramebuffer(dev.device, created, nullptr);
    }
    return outShadowFb != VK_NULL_HANDLE;
}

void DispatchTable::UnregisterImagelessFramebuffer(VkFramebuffer fb,
                                                   std::vector<VkFramebuffer>& outShadowFbs) {
    outShadowFbs.clear();
    if (fb == VK_NULL_HANDLE || imagelessFramebufferCount_.load(std::memory_order_acquire) == 0u) {
        return;
    }
    {
        std::shared_lock rlock(virtualMutex_);
        if (imagelessFramebuffers_.find(fb) == imagelessFramebuffers_.end()) {
            return;
        }
    }
    std::unique_lock wlock(virtualMutex_);
    auto it = imagelessFramebuffers_.find(fb);
    if (it == imagelessFramebuffers_.end()) {
        return;
    }
    outShadowFbs.reserve(it->second.shadows.size() + it->second.retiredShadows.size());
    for (const auto& kv : it->second.shadows) {
        if (kv.second != VK_NULL_HANDLE) {
            outShadowFbs.push_back(kv.second);
        }
    }
    for (VkFramebuffer retired : it->second.retiredShadows) {
        if (retired != VK_NULL_HANDLE) {
            outShadowFbs.push_back(retired);
        }
    }
    imagelessFramebuffers_.erase(it);
    imagelessFramebufferCount_.store(static_cast<uint32_t>(imagelessFramebuffers_.size()),
                                     std::memory_order_release);
}

void DispatchTable::RegisterImageMeta(VkImage image, VkDevice device, VkFormat format) {
    if (image == VK_NULL_HANDLE || device == VK_NULL_HANDLE) {
        return;
    }
    auto& bucket = imageMetaBuckets_[ImageMetaShardIndex(image)];
    bool inserted = false;
    {
        std::unique_lock lock(bucket.mutex);
        auto [it, isNew] = bucket.map.insert_or_assign(image, ImageMeta{device, format});
        (void)it;
        inserted = isNew;
    }
    if (inserted) {
        imageMetaCount_.fetch_add(1u, std::memory_order_release);
    }
}

void DispatchTable::UnregisterImageMeta(VkImage image) {
    if (image == VK_NULL_HANDLE || imageMetaCount_.load(std::memory_order_acquire) == 0u) {
        return;
    }
    auto& bucket = imageMetaBuckets_[ImageMetaShardIndex(image)];
    bool erased = false;
    {
        std::unique_lock lock(bucket.mutex);
        erased = (bucket.map.erase(image) > 0u);
    }
    if (erased) {
        uint32_t cur = imageMetaCount_.load(std::memory_order_acquire);
        while (cur > 0u &&
               !imageMetaCount_.compare_exchange_weak(
                   cur, cur - 1u, std::memory_order_acq_rel, std::memory_order_acquire)) {
        }
    }
}

CopyBlitEligibility DispatchTable::GetCopyBlitEligibility(VkImage src, VkImage dst) const {
    CopyBlitEligibility out{};
    if (imageMetaCount_.load(std::memory_order_acquire) == 0u) {
        return out;
    }
    const size_t srcShard = (src != VK_NULL_HANDLE) ? ImageMetaShardIndex(src) : kImageMetaShards;
    const size_t dstShard = (dst != VK_NULL_HANDLE) ? ImageMetaShardIndex(dst) : kImageMetaShards;
    if (srcShard < kImageMetaShards && srcShard == dstShard) {
        std::shared_lock lock(imageMetaBuckets_[srcShard].mutex);
        auto itS = imageMetaBuckets_[srcShard].map.find(src);
        if (itS != imageMetaBuckets_[srcShard].map.end()) {
            out.srcFormat = itS->second.format;
        }
        auto itD = imageMetaBuckets_[srcShard].map.find(dst);
        if (itD != imageMetaBuckets_[srcShard].map.end()) {
            out.dstFormat = itD->second.format;
        }
        return out;
    }
    if (srcShard < kImageMetaShards) {
        std::shared_lock lock(imageMetaBuckets_[srcShard].mutex);
        auto it = imageMetaBuckets_[srcShard].map.find(src);
        if (it != imageMetaBuckets_[srcShard].map.end()) {
            out.srcFormat = it->second.format;
        }
    }
    if (dstShard < kImageMetaShards) {
        std::shared_lock lock(imageMetaBuckets_[dstShard].mutex);
        auto it = imageMetaBuckets_[dstShard].map.find(dst);
        if (it != imageMetaBuckets_[dstShard].map.end()) {
            out.dstFormat = it->second.format;
        }
    }
    return out;
}

void DispatchTable::RegisterVirtualFramebuffer(VkFramebuffer fb,
                                               VkDevice device,
                                               VkExtent2D renderExtent,
                                               VkExtent2D displayExtent,
                                               std::vector<VkImageView> attachments,
                                               bool createdInDisplaySpace) {
    if (fb == VK_NULL_HANDLE || device == VK_NULL_HANDLE) {
        return;
    }
    std::unique_lock lock(virtualMutex_);
    virtualFramebuffers_[fb] = VirtualFramebufferEntry{
        device, renderExtent, displayExtent, createdInDisplaySpace, std::move(attachments)};
    virtualFramebufferFast_.RebuildLocked(virtualFramebuffers_);
    virtualFramebufferCount_.store(static_cast<uint32_t>(virtualFramebuffers_.size()),
                                   std::memory_order_release);
}

void DispatchTable::UnregisterVirtualFramebuffer(VkFramebuffer fb) {
    if (fb == VK_NULL_HANDLE || virtualFramebufferCount_.load(std::memory_order_acquire) == 0u ||
        virtualFramebufferFast_.DefinitelyMissing(RawHandleBits(fb))) {
        return;
    }
    std::unique_lock lock(virtualMutex_);
    if (virtualFramebuffers_.erase(fb) > 0u) {
        virtualFramebufferFast_.RebuildLocked(virtualFramebuffers_);
        virtualFramebufferCount_.store(static_cast<uint32_t>(virtualFramebuffers_.size()),
                                       std::memory_order_release);
    }
}

bool DispatchTable::FindVirtualFramebuffer(VkFramebuffer fb, VirtualExtentEntry& outEntry) const {
    if (fb == VK_NULL_HANDLE ||
        virtualFramebufferCount_.load(std::memory_order_acquire) == 0u ||
        virtualFramebufferFast_.DefinitelyMissing(RawHandleBits(fb))) {
        return false;
    }
    std::shared_lock lock(virtualMutex_);
    auto it = virtualFramebuffers_.find(fb);
    if (it == virtualFramebuffers_.end()) {
        return false;
    }
    outEntry = VirtualExtentEntry{
        it->second.device,
        it->second.renderExtent,
        it->second.displayExtent,
        it->second.createdInDisplaySpace,
        0,
        0,
        0};
    return true;
}

void DispatchTable::RegisterCommandPoolQueueFamily(VkDevice device,
                                                   VkCommandPool pool,
                                                   bool supportsGraphics) {
    if (pool == VK_NULL_HANDLE) {
        return;
    }
    std::unique_lock lock(cmdBufferMutex_);
    poolMeta_[pool] = PoolMeta{device, supportsGraphics};
}

void DispatchTable::AddCommandBuffers(const std::shared_ptr<DeviceState>& device,
                                      VkCommandPool pool,
                                      uint32_t count,
                                      const VkCommandBuffer* cmdBufs,
                                      bool isSecondary) {
    if (!device || pool == VK_NULL_HANDLE || count == 0 || cmdBufs == nullptr) {
        return;
    }
    std::unique_lock lock(cmdBufferMutex_);
    auto& poolList = poolCmdBuffers_[pool];
    PoolMeta meta{};
    auto metaIt = poolMeta_.find(pool);
    if (metaIt != poolMeta_.end()) {
        meta = metaIt->second;
    }
    bool overwroteExisting = false;
    for (uint32_t i = 0; i < count; ++i) {
        if (cmdBufs[i] == VK_NULL_HANDLE) {
            continue;
        }
        auto st = std::make_shared<CommandBufferState>();
        st->device = device;
        st->cmdBuf = cmdBufs[i];
        st->pool = pool;
        st->supportsGraphics = meta.supportsGraphics;
        st->isSecondary = isSecondary;
        poolList.emplace_back(cmdBufs[i], st);
        auto [it, inserted] = cmdBuffers_.insert_or_assign(cmdBufs[i], std::move(st));
        (void)it;
        if (!inserted) {
            overwroteExisting = true;
        }
    }
    if (overwroteExisting) {
        cmdBufferGen_.fetch_add(1u, std::memory_order_release);
    }
}

CommandBufferState* DispatchTable::GetCommandBufferRaw(VkCommandBuffer cmdBuf) const {
    if (cmdBuf == VK_NULL_HANDLE) {
        return nullptr;
    }
    struct TlsRawCbEntry {
        VkCommandBuffer handle = VK_NULL_HANDLE;
        uint64_t gen = 0;
        CommandBufferState* raw = nullptr;
    };
    static constexpr size_t kTlsSlots = 32;
    thread_local std::array<TlsRawCbEntry, kTlsSlots> tRawCache{};

    const uintptr_t addr = reinterpret_cast<uintptr_t>(cmdBuf);
    const size_t slotIdx = ((addr >> 4) ^ (addr >> 11)) & (kTlsSlots - 1u);
    auto& slot = tRawCache[slotIdx];

    const uint64_t quickGen = cmdBufferGen_.load(std::memory_order_acquire);
    if (slot.gen == quickGen && slot.handle == cmdBuf) {
        return slot.raw;
    }

    std::shared_lock lock(cmdBufferMutex_);
    const uint64_t lockedGen = cmdBufferGen_.load(std::memory_order_acquire);
    auto it = cmdBuffers_.find(cmdBuf);
    if (it == cmdBuffers_.end() || !it->second) {
        if (slot.handle == cmdBuf) {
            slot.handle = VK_NULL_HANDLE;
            slot.gen = 0;
            slot.raw = nullptr;
        }
        return nullptr;
    }
    CommandBufferState* raw = it->second.get();
    slot.handle = cmdBuf;
    slot.gen = lockedGen;
    slot.raw = raw;
    return raw;
}

std::shared_ptr<CommandBufferState> DispatchTable::GetCommandBuffer(VkCommandBuffer cmdBuf) const {
    if (cmdBuf == VK_NULL_HANDLE) {
        return nullptr;
    }
    struct TlsCbEntry {
        VkCommandBuffer handle = VK_NULL_HANDLE;
        uint64_t gen = 0;
        std::weak_ptr<CommandBufferState> state;
    };
    static constexpr size_t kTlsSlots = 32;
    thread_local std::array<TlsCbEntry, kTlsSlots> tCache{};

    const uintptr_t addr = reinterpret_cast<uintptr_t>(cmdBuf);
    const size_t slotIdx = ((addr >> 4) ^ (addr >> 11)) & (kTlsSlots - 1u);
    auto& slot = tCache[slotIdx];

    const uint64_t quickGen = cmdBufferGen_.load(std::memory_order_acquire);
    if (slot.gen == quickGen && slot.handle == cmdBuf) {
        if (auto cached = slot.state.lock()) {
            if (!cached->dead.load(std::memory_order_acquire)) {
                return cached;
            }
        }
    }

    std::shared_lock lock(cmdBufferMutex_);
    const uint64_t lockedGen = cmdBufferGen_.load(std::memory_order_acquire);
    auto it = cmdBuffers_.find(cmdBuf);
    if (it == cmdBuffers_.end()) {
        if (slot.handle == cmdBuf) {
            slot.handle = VK_NULL_HANDLE;
            slot.gen = 0;
            slot.state.reset();
        }
        return nullptr;
    }
    slot.handle = cmdBuf;
    slot.gen = lockedGen;
    slot.state = it->second;
    return it->second;
}

void DispatchTable::RemoveCommandBuffers(uint32_t count, const VkCommandBuffer* cmdBufs) {
    if (count == 0 || cmdBufs == nullptr) {
        return;
    }
    std::unique_lock lock(cmdBufferMutex_);
    if (count <= 8u) {
        struct RemovedPair {
            VkCommandPool pool = VK_NULL_HANDLE;
            VkCommandBuffer cb = VK_NULL_HANDLE;
        };
        RemovedPair removed[8]{};
        uint32_t removedCount = 0u;
        for (uint32_t i = 0; i < count; ++i) {
            const VkCommandBuffer cb = cmdBufs[i];
            if (cb == VK_NULL_HANDLE) {
                continue;
            }
            auto it = cmdBuffers_.find(cb);
            if (it == cmdBuffers_.end()) {
                continue;
            }
            VkCommandPool pool = VK_NULL_HANDLE;
            if (it->second) {
                it->second->dead.store(true, std::memory_order_release);
                pool = it->second->pool;
            }
            cmdBuffers_.erase(it);
            if (pool != VK_NULL_HANDLE) {
                removed[removedCount++] = RemovedPair{pool, cb};
            }
        }
        for (uint32_t i = 0; i < removedCount; ++i) {
            auto pIt = poolCmdBuffers_.find(removed[i].pool);
            if (pIt == poolCmdBuffers_.end()) {
                continue;
            }
            auto& vec = pIt->second;
            for (auto vIt = vec.begin(); vIt != vec.end(); ++vIt) {
                if (vIt->first == removed[i].cb) {
                    *vIt = std::move(vec.back());
                    vec.pop_back();
                    break;
                }
            }
            if (vec.empty()) {
                poolCmdBuffers_.erase(pIt);
            }
        }
        if (removedCount > 0u) {
            cmdBufferGen_.fetch_add(1u, std::memory_order_release);
        }
        return;
    }

    std::unordered_map<VkCommandPool, std::unordered_set<VkCommandBuffer>> removedByPool;
    bool anyRemoved = false;
    for (uint32_t i = 0; i < count; ++i) {
        const VkCommandBuffer cb = cmdBufs[i];
        if (cb == VK_NULL_HANDLE) {
            continue;
        }
        auto it = cmdBuffers_.find(cb);
        if (it == cmdBuffers_.end()) {
            continue;
        }
        VkCommandPool pool = VK_NULL_HANDLE;
        if (it->second) {
            it->second->dead.store(true, std::memory_order_release);
            pool = it->second->pool;
        }
        cmdBuffers_.erase(it);
        anyRemoved = true;
        if (pool != VK_NULL_HANDLE) {
            removedByPool[pool].insert(cb);
        }
    }
    for (const auto& kv : removedByPool) {
        auto pIt = poolCmdBuffers_.find(kv.first);
        if (pIt == poolCmdBuffers_.end()) {
            continue;
        }
        auto& vec = pIt->second;
        vec.erase(std::remove_if(vec.begin(), vec.end(),
                                 [&](const auto& entry) { return kv.second.count(entry.first) != 0u; }),
                  vec.end());
        if (vec.empty()) {
            poolCmdBuffers_.erase(pIt);
        }
    }
    if (anyRemoved) {
        cmdBufferGen_.fetch_add(1u, std::memory_order_release);
    }
}

void DispatchTable::ResetCommandPoolBuffers(VkCommandPool pool) {
    if (pool == VK_NULL_HANDLE) {
        return;
    }
    std::shared_lock lock(cmdBufferMutex_);
    auto pIt = poolCmdBuffers_.find(pool);
    if (pIt == poolCmdBuffers_.end()) {
        return;
    }
    for (const auto& entry : pIt->second) {
        if (entry.second) {
            entry.second->ResetDynamicState();
        }
    }
}

void DispatchTable::RemoveCommandPoolBuffers(VkCommandPool pool) {
    if (pool == VK_NULL_HANDLE) {
        return;
    }
    std::unique_lock lock(cmdBufferMutex_);
    auto pIt = poolCmdBuffers_.find(pool);
    bool anyRemoved = false;
    if (pIt != poolCmdBuffers_.end()) {
        for (const auto& entry : pIt->second) {
            auto it = cmdBuffers_.find(entry.first);
            if (it != cmdBuffers_.end()) {
                if (it->second) {
                    it->second->dead.store(true, std::memory_order_release);
                }
                cmdBuffers_.erase(it);
                anyRemoved = true;
            }
        }
        poolCmdBuffers_.erase(pIt);
    }
    poolMeta_.erase(pool);
    if (anyRemoved) {
        cmdBufferGen_.fetch_add(1u, std::memory_order_release);
    }
}

}  // namespace radv_fsr
