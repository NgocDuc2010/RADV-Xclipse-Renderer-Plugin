#include "fsr_wsi_common.h"

#include "fsr1_shaders_spv.h"

namespace radv_fsr {

bool HasExtension(const std::vector<const char*>& exts, const char* target) {
    for (const char* ext : exts) {
        if (ext && std::strcmp(ext, target) == 0) {
            return true;
        }
    }
    return false;
}

const void* FindPNextStruct(const void* pNext, VkStructureType sType) {
    const auto* cur = static_cast<const VkBaseInStructure*>(pNext);
    while (cur != nullptr) {
        if (cur->sType == sType) {
            return cur;
        }
        cur = cur->pNext;
    }
    return nullptr;
}

VkExtent2D ComputeScaledExtent(VkExtent2D real, float scale) {
    uint32_t w = static_cast<uint32_t>(std::floor(static_cast<double>(real.width) * scale));
    uint32_t h = static_cast<uint32_t>(std::floor(static_cast<double>(real.height) * scale));
    w &= ~1u;
    h &= ~1u;
    const uint32_t minW = std::min(64u, real.width);
    const uint32_t minH = std::min(64u, real.height);
    w = std::clamp(w, minW, real.width);
    h = std::clamp(h, minH, real.height);
    return VkExtent2D{w, h};
}

bool IsSupportedFsrFormat(VkFormat fmt) {
    return fmt == VK_FORMAT_R8G8B8A8_UNORM || fmt == VK_FORMAT_R8G8B8A8_SRGB ||
           fmt == VK_FORMAT_B8G8R8A8_UNORM || fmt == VK_FORMAT_B8G8R8A8_SRGB;
}

bool IsSrgbFormat(VkFormat fmt) {
    return fmt == VK_FORMAT_R8G8B8A8_SRGB || fmt == VK_FORMAT_B8G8R8A8_SRGB;
}

VkFormat MatchingUnormFormat(VkFormat fmt) {
    if (fmt == VK_FORMAT_R8G8B8A8_SRGB) {
        return VK_FORMAT_R8G8B8A8_UNORM;
    }
    if (fmt == VK_FORMAT_B8G8R8A8_SRGB) {
        return VK_FORMAT_B8G8R8A8_UNORM;
    }
    return fmt;
}

VkFormat CompanionSrgbOrUnormFormat(VkFormat fmt) {
    switch (fmt) {
        case VK_FORMAT_R8G8B8A8_UNORM:
            return VK_FORMAT_R8G8B8A8_SRGB;
        case VK_FORMAT_R8G8B8A8_SRGB:
            return VK_FORMAT_R8G8B8A8_UNORM;
        case VK_FORMAT_B8G8R8A8_UNORM:
            return VK_FORMAT_B8G8R8A8_SRGB;
        case VK_FORMAT_B8G8R8A8_SRGB:
            return VK_FORMAT_B8G8R8A8_UNORM;
        default:
            return fmt;
    }
}

bool CreateMutableVirtualImage(const DeviceState& dev,
                               VkFormat fmt,
                               VkExtent2D extent,
                               VkImageUsageFlags usage,
                               bool callerMutable,
                               VkSharingMode sharingMode,
                               uint32_t queueFamilyIndexCount,
                               const uint32_t* pQueueFamilyIndices,
                               const VkImageFormatListCreateInfo* callerFmtList,
                               VkImage& outImage,
                               VkImageCreateFlags* outActualFlags) {
    std::vector<VkFormat> formats;
    auto pushUniqueFmt = [&](VkFormat f) {
        if (f != VK_FORMAT_UNDEFINED &&
            std::find(formats.begin(), formats.end(), f) == formats.end()) {
            formats.push_back(f);
        }
    };

    const bool needsMutable = IsSrgbFormat(fmt) || callerMutable;

    pushUniqueFmt(fmt);
    pushUniqueFmt(MatchingUnormFormat(fmt));
    if (needsMutable) {
        pushUniqueFmt(CompanionSrgbOrUnormFormat(fmt));
        if (callerFmtList != nullptr) {
            for (uint32_t i = 0; i < callerFmtList->viewFormatCount; ++i) {
                pushUniqueFmt(callerFmtList->pViewFormats[i]);
            }
        }
    }

    VkImageFormatListCreateInfo fmtListInfo{};
    fmtListInfo.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO;
    fmtListInfo.viewFormatCount = static_cast<uint32_t>(formats.size());
    fmtListInfo.pViewFormats = formats.data();

    VkImageCreateInfo imgInfo{};
    imgInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imgInfo.imageType = VK_IMAGE_TYPE_2D;
    imgInfo.format = fmt;
    imgInfo.extent = VkExtent3D{extent.width, extent.height, 1};
    imgInfo.mipLevels = 1;
    imgInfo.arrayLayers = 1;
    imgInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imgInfo.usage = usage;
    imgInfo.sharingMode = sharingMode;
    if (sharingMode == VK_SHARING_MODE_CONCURRENT && queueFamilyIndexCount > 1 &&
        pQueueFamilyIndices != nullptr) {
        imgInfo.queueFamilyIndexCount = queueFamilyIndexCount;
        imgInfo.pQueueFamilyIndices = pQueueFamilyIndices;
    } else {
        imgInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    }
    imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    if (needsMutable && formats.size() > 1) {
        imgInfo.flags |= VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
        if (dev.supportsExtendedUsage) {
            imgInfo.flags |= VK_IMAGE_CREATE_EXTENDED_USAGE_BIT;
        }
        if (dev.supportsImageFormatList) {
            imgInfo.pNext = &fmtListInfo;
        }
    }

    if (!dev.createImage) {
        return false;
    }
    const bool ok = dev.createImage(dev.device, &imgInfo, nullptr, &outImage) == VK_SUCCESS;
    if (ok && outActualFlags != nullptr) {
        *outActualFlags = imgInfo.flags;
    }
    return ok;
}

bool CreateVirtualSwapchainImage(const DeviceState& dev,
                                 const VkSwapchainCreateInfoKHR& createInfo,
                                 const VkImageFormatListCreateInfo* callerFmtList,
                                 VkImageUsageFlags usage,
                                 VkImage& outImage,
                                 VkImageCreateFlags* outActualFlags) {
    return CreateMutableVirtualImage(
        dev,
        createInfo.imageFormat,
        createInfo.imageExtent,
        usage,
        (createInfo.flags & VK_SWAPCHAIN_CREATE_MUTABLE_FORMAT_BIT_KHR) != 0,
        createInfo.imageSharingMode,
        createInfo.queueFamilyIndexCount,
        createInfo.pQueueFamilyIndices,
        callerFmtList,
        outImage,
        outActualFlags);
}

FsrFormatCaps EvaluateFsrFormatCaps(const DeviceState& dev,
                                    VkFormat fmt,
                                    bool singleLayer,
                                    bool isProtected,
                                    bool supportsStorageUsageFlag,
                                    const VkImageFormatListCreateInfo* callerFmtList,
                                    bool isHalAnb) {
    FsrFormatCaps out{};
    out.sampleViewFmt = MatchingUnormFormat(fmt);
    out.useCopyForFallback = (fmt == VK_FORMAT_R8G8B8A8_UNORM || fmt == VK_FORMAT_R8G8B8A8_SRGB);
    out.fsrFormatValid = IsSupportedFsrFormat(fmt) && singleLayer && !isProtected;
    out.canBlitFallbackFormat = out.useCopyForFallback;

    if (out.fsrFormatValid && dev.physicalDevice && dev.physicalDevice->instance &&
        dev.physicalDevice->instance->getPhysicalDeviceFormatProperties) {
        auto getFmtProps = dev.physicalDevice->instance->getPhysicalDeviceFormatProperties;
        const VkPhysicalDevice physDev = dev.physicalDevice->physicalDevice;

        VkFormatProperties sampleFp{};
        getFmtProps(physDev, out.sampleViewFmt, &sampleFp);
        const VkFormatFeatureFlags reqSampleFlags =
            VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        if ((sampleFp.optimalTilingFeatures & reqSampleFlags) != reqSampleFlags) {
            out.fsrFormatValid = false;
        }

        VkFormatProperties storageFp{};
        getFmtProps(physDev, VK_FORMAT_R8G8B8A8_UNORM, &storageFp);
        if ((storageFp.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) == 0) {
            out.fsrFormatValid = false;
        }

        VkFormatProperties dstFp{};
        getFmtProps(physDev, fmt, &dstFp);
        const VkFormatFeatureFlags reqBlitSelfFlags =
            VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT;
        out.supportsBlitVirtualToReal =
            ((dstFp.optimalTilingFeatures & reqBlitSelfFlags) == reqBlitSelfFlags);

        if (out.fsrFormatValid && !out.useCopyForFallback) {
            const VkFormat rcasFmt = (fmt == VK_FORMAT_B8G8R8A8_SRGB) ? VK_FORMAT_R8G8B8A8_SRGB
                                                                      : VK_FORMAT_R8G8B8A8_UNORM;
            VkFormatProperties rcasFp{};
            getFmtProps(physDev, rcasFmt, &rcasFp);
            out.canBlitFallbackFormat =
                ((rcasFp.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_SRC_BIT) != 0) &&
                ((dstFp.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT) != 0);
        }
    }

    out.bgrSrgbExtendedOk =
        (fmt != VK_FORMAT_B8G8R8A8_SRGB) || dev.supportsExtendedUsage;

    const bool srgbDirectOk = isHalAnb
                                  ? dev.supportsExtendedUsage
                                  : (dev.mutableSwapchainFormatEnabled && dev.supportsImageFormatList);
    out.directStorage =
        out.fsrFormatValid && supportsStorageUsageFlag &&
        (fmt == VK_FORMAT_R8G8B8A8_UNORM || (fmt == VK_FORMAT_R8G8B8A8_SRGB && srgbDirectOk));

    if (out.directStorage && fmt == VK_FORMAT_R8G8B8A8_SRGB && callerFmtList != nullptr) {
        bool hasUnorm = false;
        for (uint32_t i = 0; i < callerFmtList->viewFormatCount; ++i) {
            if (callerFmtList->pViewFormats[i] == VK_FORMAT_R8G8B8A8_UNORM) {
                hasUnorm = true;
                break;
            }
        }
        if (!hasUnorm) {
            out.directStorage = false;
        }
    }
    return out;
}

bool CreateImageOnly(const DeviceState& dev,
                     VkExtent2D extent,
                     VkFormat format,
                     VkImageUsageFlags usage,
                     bool mutableSrgbUnorm,
                     VkImage& outImage) {
    std::array<VkFormat, 2> formatList = {format, MatchingUnormFormat(format)};
    VkImageFormatListCreateInfo fmtListInfo{};
    fmtListInfo.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO;
    fmtListInfo.viewFormatCount = 2;
    fmtListInfo.pViewFormats = formatList.data();

    VkImageCreateInfo imgInfo{};
    imgInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imgInfo.imageType = VK_IMAGE_TYPE_2D;
    imgInfo.format = format;
    imgInfo.extent = VkExtent3D{extent.width, extent.height, 1};
    imgInfo.mipLevels = 1;
    imgInfo.arrayLayers = 1;
    imgInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imgInfo.usage = usage;
    imgInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    if (mutableSrgbUnorm && formatList[0] != formatList[1]) {
        imgInfo.flags |= VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
        if ((usage & VK_IMAGE_USAGE_STORAGE_BIT) != 0 && dev.supportsExtendedUsage) {
            imgInfo.flags |= VK_IMAGE_CREATE_EXTENDED_USAGE_BIT;
        }
        if (dev.supportsImageFormatList) {
            imgInfo.pNext = &fmtListInfo;
        }
    }

    if (!dev.createImage) {
        return false;
    }
    return dev.createImage(dev.device, &imgInfo, nullptr, &outImage) == VK_SUCCESS;
}

bool AllocateAndBindImageBatch(const DeviceState& dev,
                               const std::vector<VkImage>& images,
                               std::vector<VkDeviceMemory>& outMemBlocks) {
    if (!dev.getImageMemoryRequirements || !dev.allocateMemory || !dev.bindImageMemory) {
        return false;
    }
    struct BindingEntry {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceSize size = 0;
        VkDeviceSize offset = 0;
    };
    struct MemoryGroup {
        uint32_t memTypeIndex = UINT32_MAX;
        VkDeviceSize totalSize = 0;
        std::vector<BindingEntry> entries;
    };

    std::vector<MemoryGroup> groups;
    for (VkImage img : images) {
        if (img == VK_NULL_HANDLE) {
            continue;
        }
        VkMemoryRequirements memReq{};
        dev.getImageMemoryRequirements(dev.device, img, &memReq);
        const uint32_t memType =
            dev.FindMemoryType(memReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0);
        if (memType == UINT32_MAX) {
            return false;
        }

        MemoryGroup* target = nullptr;
        for (auto& g : groups) {
            if (g.memTypeIndex == memType) {
                target = &g;
                break;
            }
        }
        if (target == nullptr) {
            groups.push_back(MemoryGroup{memType, 0u, {}});
            target = &groups.back();
        }

        const VkDeviceSize align = (memReq.alignment > 0) ? memReq.alignment : 1u;
        if (target->totalSize > UINT64_MAX - (align - 1u)) {
            return false;
        }
        const VkDeviceSize offset = ((target->totalSize + align - 1u) / align) * align;
        if (offset > UINT64_MAX - memReq.size) {
            return false;
        }
        target->totalSize = offset + memReq.size;
        target->entries.push_back(BindingEntry{img, memReq.size, offset});
    }

    for (const auto& group : groups) {
        if (group.entries.empty()) {
            continue;
        }
        VkMemoryAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = group.totalSize;
        allocInfo.memoryTypeIndex = group.memTypeIndex;

        VkDeviceMemory pooledMem = VK_NULL_HANDLE;
        if (dev.allocateMemory(dev.device, &allocInfo, nullptr, &pooledMem) == VK_SUCCESS &&
            pooledMem != VK_NULL_HANDLE) {
            outMemBlocks.push_back(pooledMem);
            for (const auto& entry : group.entries) {
                if (dev.bindImageMemory(dev.device, entry.image, pooledMem, entry.offset) !=
                    VK_SUCCESS) {
                    return false;
                }
            }
        } else {
            for (const auto& entry : group.entries) {
                VkMemoryAllocateInfo singleInfo{};
                singleInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
                singleInfo.allocationSize = entry.size;
                singleInfo.memoryTypeIndex = group.memTypeIndex;

                VkDeviceMemory singleMem = VK_NULL_HANDLE;
                if (dev.allocateMemory(dev.device, &singleInfo, nullptr, &singleMem) != VK_SUCCESS ||
                    singleMem == VK_NULL_HANDLE) {
                    return false;
                }
                outMemBlocks.push_back(singleMem);
                if (dev.bindImageMemory(dev.device, entry.image, singleMem, 0) != VK_SUCCESS) {
                    return false;
                }
            }
        }
    }
    return true;
}

bool CreateImageView2D(const DeviceState& dev,
                       VkImage image,
                       VkFormat format,
                       VkImageView& outView) {
    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.components = {VK_COMPONENT_SWIZZLE_IDENTITY,
                           VK_COMPONENT_SWIZZLE_IDENTITY,
                           VK_COMPONENT_SWIZZLE_IDENTITY,
                           VK_COMPONENT_SWIZZLE_IDENTITY};
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;
    if (!dev.createImageView) {
        return false;
    }
    return dev.createImageView(dev.device, &viewInfo, nullptr, &outView) == VK_SUCCESS;
}

void UpdateFsrDescriptorSet(const DeviceState& dev,
                            VkDescriptorSet set,
                            VkSampler sampler,
                            VkImageView inputSampleView,
                            VkImageView outputStorageView) {
    VkDescriptorImageInfo inInfo{};
    inInfo.sampler = sampler;
    inInfo.imageView = inputSampleView;
    inInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkDescriptorImageInfo outInfo{};
    outInfo.sampler = VK_NULL_HANDLE;
    outInfo.imageView = outputStorageView;
    outInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkWriteDescriptorSet writes[2]{};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = set;
    writes[0].dstBinding = shaders::kBindingInputSampler;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[0].pImageInfo = &inInfo;

    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = set;
    writes[1].dstBinding = shaders::kBindingOutputImage;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[1].pImageInfo = &outInfo;

    if (!dev.updateDescriptorSets) {
        return;
    }
    dev.updateDescriptorSets(dev.device, 2, writes, 0, nullptr);
}

VkImageMemoryBarrier MakeImageBarrier(VkImage image,
                                      VkImageLayout oldLayout,
                                      VkImageLayout newLayout,
                                      VkAccessFlags srcAccess,
                                      VkAccessFlags dstAccess) {
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcAccessMask = srcAccess;
    barrier.dstAccessMask = dstAccess;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    return barrier;
}

void CmdImageBarriers(const DeviceState& dev,
                      VkCommandBuffer cmd,
                      VkPipelineStageFlags srcStage,
                      VkPipelineStageFlags dstStage,
                      uint32_t count,
                      const VkImageMemoryBarrier* barriers) {
    if (!dev.cmdPipelineBarrier) {
        return;
    }
    dev.cmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, count, barriers);
}

uint32_t DispatchGroups(uint32_t pixels) {
    return (pixels + shaders::kTileSize - 1u) / shaders::kTileSize;
}

void RecordCopyOrBlit(const DeviceState& dev,
                      VkCommandBuffer cmd,
                      VkImage srcImage,
                      VkExtent2D srcExtent,
                      VkImage dstImage,
                      VkExtent2D dstExtent,
                      bool useCopy,
                      VkFilter filter) {
    if (useCopy && srcExtent.width == dstExtent.width && srcExtent.height == dstExtent.height) {
        if (!dev.cmdCopyImage) {
            return;
        }
        VkImageCopy region{};
        region.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.extent = {dstExtent.width, dstExtent.height, 1};
        dev.cmdCopyImage(cmd,
                         srcImage,
                         VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         dstImage,
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                         1,
                         &region);
    } else {
        if (!dev.cmdBlitImage) {
            return;
        }
        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[0] = {0, 0, 0};
        blit.srcOffsets[1] = {
            static_cast<int32_t>(srcExtent.width), static_cast<int32_t>(srcExtent.height), 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.dstOffsets[0] = {0, 0, 0};
        blit.dstOffsets[1] = {
            static_cast<int32_t>(dstExtent.width), static_cast<int32_t>(dstExtent.height), 1};
        dev.cmdBlitImage(cmd,
                         srcImage,
                         VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         dstImage,
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                         1,
                         &blit,
                         filter);
    }
}

void DestroyFsrPoolAndViewsCommon(const DeviceState& dev,
                                   VkCommandPool& commandPool,
                                   uint32_t& commandPoolQueueFamily,
                                   VkDescriptorPool& descriptorPool,
                                   VkImageView& rcasOutStorageView,
                                   VkImage& rcasOutImage,
                                   VkImageView& easuOutSampleView,
                                   VkImageView& easuOutStorageView,
                                   VkImage& easuOutImage,
                                   std::vector<VkDeviceMemory>& ownedMemoryBlocks) {
    if (commandPool != VK_NULL_HANDLE && dev.destroyCommandPool) {
        dev.destroyCommandPool(dev.device, commandPool, nullptr);
        commandPool = VK_NULL_HANDLE;
        commandPoolQueueFamily = UINT32_MAX;
    }
    if (descriptorPool != VK_NULL_HANDLE && dev.destroyDescriptorPool) {
        dev.destroyDescriptorPool(dev.device, descriptorPool, nullptr);
        descriptorPool = VK_NULL_HANDLE;
    }
    if (rcasOutStorageView != VK_NULL_HANDLE && dev.destroyImageView) {
        dev.destroyImageView(dev.device, rcasOutStorageView, nullptr);
        rcasOutStorageView = VK_NULL_HANDLE;
    }
    if (rcasOutImage != VK_NULL_HANDLE && dev.destroyImage) {
        dev.destroyImage(dev.device, rcasOutImage, nullptr);
        rcasOutImage = VK_NULL_HANDLE;
    }
    if (easuOutSampleView != VK_NULL_HANDLE && dev.destroyImageView) {
        dev.destroyImageView(dev.device, easuOutSampleView, nullptr);
        easuOutSampleView = VK_NULL_HANDLE;
    }
    if (easuOutStorageView != VK_NULL_HANDLE && dev.destroyImageView) {
        dev.destroyImageView(dev.device, easuOutStorageView, nullptr);
        easuOutStorageView = VK_NULL_HANDLE;
    }
    if (easuOutImage != VK_NULL_HANDLE && dev.destroyImage) {
        dev.destroyImage(dev.device, easuOutImage, nullptr);
        easuOutImage = VK_NULL_HANDLE;
    }
    if (dev.freeMemory) {
        for (VkDeviceMemory mem : ownedMemoryBlocks) {
            if (mem != VK_NULL_HANDLE) {
                dev.freeMemory(dev.device, mem, nullptr);
            }
        }
    }
    ownedMemoryBlocks.clear();
}

void RecordFsrPresentCommands(const DeviceState& dev,
                              const Fsr1Pipeline* pipe,
                              const FsrPresentExecParams& exec) {
    if (!dev.cmdBindPipeline || !dev.cmdBindDescriptorSets || !dev.cmdPushConstants ||
        !dev.cmdDispatch || !dev.cmdPipelineBarrier) {
        return;
    }
    const auto& p = exec;
    VkPipelineStageFlags entrySrcStages = 0;
    VkAccessFlags entrySrcAccess = 0;
    if ((p.queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0u) {
        entrySrcStages |= VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                          VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        entrySrcAccess |= VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    }
    if ((p.queueFlags & VK_QUEUE_COMPUTE_BIT) != 0u) {
        entrySrcStages |= VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        entrySrcAccess |= VK_ACCESS_SHADER_WRITE_BIT;
    }
    if ((p.queueFlags & (VK_QUEUE_TRANSFER_BIT | VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) != 0u) {
        entrySrcStages |= VK_PIPELINE_STAGE_TRANSFER_BIT;
        entrySrcAccess |= VK_ACCESS_TRANSFER_WRITE_BIT;
    }
    if (entrySrcStages == 0u) {
        entrySrcStages = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    }

    auto finalizeRcasOutput = [&]() {
        if (p.directStorage) {
            const VkImageMemoryBarrier exitBarriers[2] = {
                MakeImageBarrier(p.realImage,
                                 VK_IMAGE_LAYOUT_GENERAL,
                                 VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                                 VK_ACCESS_SHADER_WRITE_BIT,
                                 0),
                MakeImageBarrier(p.virtualImage,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                 VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                                 0,
                                 0),
            };
            CmdImageBarriers(dev,
                             p.cmdBuf,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                             2,
                             exitBarriers);
        } else {
            const VkImageMemoryBarrier transferPrepBarriers[2] = {
                MakeImageBarrier(p.rcasOutImage,
                                 VK_IMAGE_LAYOUT_GENERAL,
                                 VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                 VK_ACCESS_SHADER_WRITE_BIT,
                                 VK_ACCESS_TRANSFER_READ_BIT),
                MakeImageBarrier(p.realImage,
                                 VK_IMAGE_LAYOUT_UNDEFINED,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                 0,
                                 VK_ACCESS_TRANSFER_WRITE_BIT),
            };
            CmdImageBarriers(dev,
                             p.cmdBuf,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT,
                             2,
                             transferPrepBarriers);

            RecordCopyOrBlit(dev,
                             p.cmdBuf,
                             p.rcasOutImage,
                             p.displayExtent,
                             p.realImage,
                             p.displayExtent,
                             p.useCopyForFallback,
                             VK_FILTER_NEAREST);

            const VkImageMemoryBarrier exitBarriers[2] = {
                MakeImageBarrier(p.realImage,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                 VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                                 VK_ACCESS_TRANSFER_WRITE_BIT,
                                 0),
                MakeImageBarrier(p.virtualImage,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                 VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                                 0,
                                 0),
            };
            CmdImageBarriers(dev,
                             p.cmdBuf,
                             VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                             2,
                             exitBarriers);
        }
    };

    if (p.runCompute && p.isUpscaling && pipe != nullptr) {
        const VkImage rcasTarget = p.directStorage ? p.realImage : p.rcasOutImage;
        // Batch rcasTarget UNDEFINED->GENERAL into entryBarriers so midBarriers only waits on
        // EASU compute output (eliminates redundant TRANSFER_BIT drain between EASU and RCAS).
        const VkImageMemoryBarrier entryBarriers[3] = {
            MakeImageBarrier(p.virtualImage,
                             VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                             entrySrcAccess,
                             VK_ACCESS_SHADER_READ_BIT),
            MakeImageBarrier(p.easuOutImage,
                             VK_IMAGE_LAYOUT_UNDEFINED,
                             VK_IMAGE_LAYOUT_GENERAL,
                             0,
                             VK_ACCESS_SHADER_WRITE_BIT),
            MakeImageBarrier(rcasTarget,
                             VK_IMAGE_LAYOUT_UNDEFINED,
                             VK_IMAGE_LAYOUT_GENERAL,
                             0,
                             VK_ACCESS_SHADER_WRITE_BIT),
        };
        CmdImageBarriers(
            dev, p.cmdBuf, entrySrcStages, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 3, entryBarriers);

        dev.cmdBindPipeline(p.cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, pipe->EasuPipeline());
        dev.cmdBindDescriptorSets(p.cmdBuf,
                                  VK_PIPELINE_BIND_POINT_COMPUTE,
                                  pipe->PipelineLayout(),
                                  shaders::kDescriptorSet,
                                  1,
                                  &p.easuDescSet,
                                  0,
                                  nullptr);
        dev.cmdPushConstants(p.cmdBuf,
                             pipe->PipelineLayout(),
                             VK_SHADER_STAGE_COMPUTE_BIT,
                             0,
                             sizeof(FsrPushConstants),
                             p.easuPushConstants);
        dev.cmdDispatch(p.cmdBuf,
                        DispatchGroups(p.displayExtent.width),
                        DispatchGroups(p.displayExtent.height),
                        1);

        const VkImageMemoryBarrier midBarrier =
            MakeImageBarrier(p.easuOutImage,
                             VK_IMAGE_LAYOUT_GENERAL,
                             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                             VK_ACCESS_SHADER_WRITE_BIT,
                             VK_ACCESS_SHADER_READ_BIT);
        CmdImageBarriers(dev,
                         p.cmdBuf,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         1,
                         &midBarrier);

        FsrPushConstants rcasPc{};
        ComputeFsrRcasConstants(rcasPc,
                                p.sharpness,
                                p.displayExtent.width,
                                p.displayExtent.height,
                                p.displayExtent.width,
                                p.displayExtent.height);
        dev.cmdBindPipeline(p.cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, pipe->RcasPipeline());
        dev.cmdBindDescriptorSets(p.cmdBuf,
                                  VK_PIPELINE_BIND_POINT_COMPUTE,
                                  pipe->PipelineLayout(),
                                  shaders::kDescriptorSet,
                                  1,
                                  &p.rcasDescSet,
                                  0,
                                  nullptr);
        dev.cmdPushConstants(p.cmdBuf,
                             pipe->PipelineLayout(),
                             VK_SHADER_STAGE_COMPUTE_BIT,
                             0,
                             sizeof(FsrPushConstants),
                             &rcasPc);
        dev.cmdDispatch(p.cmdBuf,
                        DispatchGroups(p.displayExtent.width),
                        DispatchGroups(p.displayExtent.height),
                        1);

        finalizeRcasOutput();
    } else if (p.runCompute && !p.isUpscaling && pipe != nullptr) {
        const VkImage rcasTarget = p.directStorage ? p.realImage : p.rcasOutImage;
        const VkImageMemoryBarrier entryBarriers[2] = {
            MakeImageBarrier(p.virtualImage,
                             VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                             entrySrcAccess,
                             VK_ACCESS_SHADER_READ_BIT),
            MakeImageBarrier(rcasTarget,
                             VK_IMAGE_LAYOUT_UNDEFINED,
                             VK_IMAGE_LAYOUT_GENERAL,
                             0,
                             VK_ACCESS_SHADER_WRITE_BIT),
        };
        CmdImageBarriers(
            dev, p.cmdBuf, entrySrcStages, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 2, entryBarriers);

        FsrPushConstants rcasPc{};
        ComputeFsrRcasConstants(rcasPc,
                                p.sharpness,
                                p.renderExtent.width,
                                p.renderExtent.height,
                                p.displayExtent.width,
                                p.displayExtent.height);
        dev.cmdBindPipeline(p.cmdBuf, VK_PIPELINE_BIND_POINT_COMPUTE, pipe->RcasPipeline());
        dev.cmdBindDescriptorSets(p.cmdBuf,
                                  VK_PIPELINE_BIND_POINT_COMPUTE,
                                  pipe->PipelineLayout(),
                                  shaders::kDescriptorSet,
                                  1,
                                  &p.rcasDescSet,
                                  0,
                                  nullptr);
        dev.cmdPushConstants(p.cmdBuf,
                             pipe->PipelineLayout(),
                             VK_SHADER_STAGE_COMPUTE_BIT,
                             0,
                             sizeof(FsrPushConstants),
                             &rcasPc);
        dev.cmdDispatch(p.cmdBuf,
                        DispatchGroups(p.displayExtent.width),
                        DispatchGroups(p.displayExtent.height),
                        1);

        finalizeRcasOutput();
    } else {
        const VkImageMemoryBarrier entryBarriers[2] = {
            MakeImageBarrier(p.virtualImage,
                             VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                             VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             entrySrcAccess,
                             VK_ACCESS_TRANSFER_READ_BIT),
            MakeImageBarrier(p.realImage,
                             VK_IMAGE_LAYOUT_UNDEFINED,
                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                             0,
                             VK_ACCESS_TRANSFER_WRITE_BIT),
        };
        CmdImageBarriers(
            dev, p.cmdBuf, entrySrcStages, VK_PIPELINE_STAGE_TRANSFER_BIT, 2, entryBarriers);

        RecordCopyOrBlit(dev,
                         p.cmdBuf,
                         p.virtualImage,
                         p.renderExtent,
                         p.realImage,
                         p.displayExtent,
                         p.canCopyFallback,
                         VK_FILTER_LINEAR);

        const VkImageMemoryBarrier exitBarriers[2] = {
            MakeImageBarrier(p.realImage,
                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                             VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                             VK_ACCESS_TRANSFER_WRITE_BIT,
                             0),
            MakeImageBarrier(p.virtualImage,
                             VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                             0,
                             0),
        };
        CmdImageBarriers(dev,
                         p.cmdBuf,
                         VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                         2,
                         exitBarriers);
    }
}

bool RecreateSemaphoreChecked(const DeviceState& dev, VkSemaphore& sem) {
    if (!dev.destroySemaphore || !dev.createSemaphore) {
        return sem != VK_NULL_HANDLE;
    }
    VkSemaphoreCreateInfo semInfo{};
    semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    VkSemaphore newSem = VK_NULL_HANDLE;
    if (dev.createSemaphore(dev.device, &semInfo, nullptr, &newSem) != VK_SUCCESS ||
        newSem == VK_NULL_HANDLE) {
        LogError("vkCreateSemaphore failed while recreating FSR semaphore");
        return false;
    }
    if (sem != VK_NULL_HANDLE) {
        dev.destroySemaphore(dev.device, sem, nullptr);
    }
    sem = newSem;
    return true;
}

}  // namespace radv_fsr
