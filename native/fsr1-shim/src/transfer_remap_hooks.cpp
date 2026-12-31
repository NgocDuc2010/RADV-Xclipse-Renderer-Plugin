#include "fsr_wsi_common.h"

namespace radv_fsr {

namespace {

void ScaleBlitOffsets(VkOffset3D offsets[2],
                      VkExtent2D renderExt,
                      VkExtent2D displayExt,
                      bool forceDisplaySpace) {
    const int32_t maxX = std::max(offsets[0].x, offsets[1].x);
    const int32_t maxY = std::max(offsets[0].y, offsets[1].y);
    if (!forceDisplaySpace &&
        maxX <= static_cast<int32_t>(renderExt.width) &&
        maxY <= static_cast<int32_t>(renderExt.height)) {
        return;
    }
    const int32_t rw = static_cast<int32_t>(renderExt.width);
    const int32_t rh = static_cast<int32_t>(renderExt.height);
    const int32_t sx0 = offsets[0].x;
    const int32_t sx1 = offsets[1].x;
    const int32_t sy0 = offsets[0].y;
    const int32_t sy1 = offsets[1].y;
    offsets[0].x = ScaleCoordClamped(sx0, displayExt.width, renderExt.width, rw);
    offsets[1].x = ScaleCoordClamped(sx1, displayExt.width, renderExt.width, rw);
    offsets[0].y = ScaleCoordClamped(sy0, displayExt.height, renderExt.height, rh);
    offsets[1].y = ScaleCoordClamped(sy1, displayExt.height, renderExt.height, rh);
    if (sx1 > sx0 && offsets[1].x == offsets[0].x) {
        if (offsets[0].x < rw) {
            offsets[1].x = offsets[0].x + 1;
        } else if (offsets[0].x > 0) {
            offsets[0].x = rw - 1;
        }
    } else if (sx0 > sx1 && offsets[0].x == offsets[1].x) {
        if (offsets[1].x < rw) {
            offsets[0].x = offsets[1].x + 1;
        } else if (offsets[1].x > 0) {
            offsets[1].x = rw - 1;
        }
    }
    if (sy1 > sy0 && offsets[1].y == offsets[0].y) {
        if (offsets[0].y < rh) {
            offsets[1].y = offsets[0].y + 1;
        } else if (offsets[0].y > 0) {
            offsets[0].y = rh - 1;
        }
    } else if (sy0 > sy1 && offsets[0].y == offsets[1].y) {
        if (offsets[1].y < rh) {
            offsets[0].y = offsets[1].y + 1;
        } else if (offsets[1].y > 0) {
            offsets[1].y = rh - 1;
        }
    }
}

template <typename BlitRegionT>
void PatchBlitRegions(BlitRegionT* regions,
                      uint32_t count,
                      bool srcIsVirt,
                      const VirtualExtentEntry& srcVirt,
                      bool dstIsVirt,
                      const VirtualExtentEntry& dstVirt) {
    for (uint32_t i = 0; i < count; ++i) {
        if (srcIsVirt) {
            ScaleBlitOffsets(regions[i].srcOffsets,
                             srcVirt.renderExtent,
                             srcVirt.displayExtent,
                             srcVirt.createdInDisplaySpace);
        }
        if (dstIsVirt) {
            ScaleBlitOffsets(regions[i].dstOffsets,
                             dstVirt.renderExtent,
                             dstVirt.displayExtent,
                             dstVirt.createdInDisplaySpace);
        }
    }
}

template <typename CopyRegionT>
bool HasOversizedCopyRegion(const CopyRegionT* regions,
                            uint32_t count,
                            bool srcIsVirt,
                            const VirtualExtentEntry& srcVirt,
                            bool dstIsVirt,
                            const VirtualExtentEntry& dstVirt) {
    if ((srcIsVirt && srcVirt.createdInDisplaySpace) ||
        (dstIsVirt && dstVirt.createdInDisplaySpace)) {
        return true;
    }
    for (uint32_t i = 0; i < count; ++i) {
        const auto& r = regions[i];
        if (srcIsVirt &&
            (r.srcOffset.x < 0 || r.srcOffset.y < 0 ||
             static_cast<int64_t>(r.srcOffset.x) + r.extent.width > srcVirt.renderExtent.width ||
             static_cast<int64_t>(r.srcOffset.y) + r.extent.height > srcVirt.renderExtent.height)) {
            return true;
        }
        if (dstIsVirt &&
            (r.dstOffset.x < 0 || r.dstOffset.y < 0 ||
             static_cast<int64_t>(r.dstOffset.x) + r.extent.width > dstVirt.renderExtent.width ||
             static_cast<int64_t>(r.dstOffset.y) + r.extent.height > dstVirt.renderExtent.height)) {
            return true;
        }
    }
    return false;
}

template <typename BlitRegionT, typename CopyRegionT>
void FillScaledBlitsFromCopy(const CopyRegionT* srcRegions,
                             BlitRegionT* dstBlits,
                             uint32_t count,
                             bool setStructType,
                             bool srcIsVirt,
                             const VirtualExtentEntry& srcVirt,
                             bool dstIsVirt,
                             const VirtualExtentEntry& dstVirt) {
    bool srcForceDisplay = srcIsVirt && srcVirt.createdInDisplaySpace;
    bool dstForceDisplay = dstIsVirt && dstVirt.createdInDisplaySpace;
    if (srcIsVirt && !srcForceDisplay) {
        for (uint32_t i = 0; i < count; ++i) {
            const auto& r = srcRegions[i];
            if (static_cast<int64_t>(r.srcOffset.x) + r.extent.width > srcVirt.renderExtent.width ||
                static_cast<int64_t>(r.srcOffset.y) + r.extent.height > srcVirt.renderExtent.height) {
                srcForceDisplay = true;
                break;
            }
        }
    }
    if (dstIsVirt && !dstForceDisplay) {
        for (uint32_t i = 0; i < count; ++i) {
            const auto& r = srcRegions[i];
            if (static_cast<int64_t>(r.dstOffset.x) + r.extent.width > dstVirt.renderExtent.width ||
                static_cast<int64_t>(r.dstOffset.y) + r.extent.height > dstVirt.renderExtent.height) {
                dstForceDisplay = true;
                break;
            }
        }
    }
    for (uint32_t i = 0; i < count; ++i) {
        const auto& r = srcRegions[i];
        if constexpr (requires { dstBlits[i].sType; }) {
            if (setStructType) {
                dstBlits[i].sType = VK_STRUCTURE_TYPE_IMAGE_BLIT_2;
                dstBlits[i].pNext = nullptr;
            }
        }
        dstBlits[i].srcSubresource = r.srcSubresource;
        dstBlits[i].srcOffsets[0] = r.srcOffset;
        dstBlits[i].srcOffsets[1] = {
            r.srcOffset.x + static_cast<int32_t>(r.extent.width),
            r.srcOffset.y + static_cast<int32_t>(r.extent.height),
            r.srcOffset.z + static_cast<int32_t>(r.extent.depth),
        };
        dstBlits[i].dstSubresource = r.dstSubresource;
        dstBlits[i].dstOffsets[0] = r.dstOffset;
        dstBlits[i].dstOffsets[1] = {
            r.dstOffset.x + static_cast<int32_t>(r.extent.width),
            r.dstOffset.y + static_cast<int32_t>(r.extent.height),
            r.dstOffset.z + static_cast<int32_t>(r.extent.depth),
        };
        if (srcIsVirt) {
            ScaleBlitOffsets(dstBlits[i].srcOffsets,
                             srcVirt.renderExtent,
                             srcVirt.displayExtent,
                             srcForceDisplay);
        }
        if (dstIsVirt) {
            ScaleBlitOffsets(dstBlits[i].dstOffsets,
                             dstVirt.renderExtent,
                             dstVirt.displayExtent,
                             dstForceDisplay);
        }
    }
}

template <typename BufferImageCopyT>
bool BufferImageCopiesNeedClamp(const BufferImageCopyT* regions,
                                uint32_t regionCount,
                                const VirtualExtentEntry& virt) {
    if (virt.createdInDisplaySpace) {
        return true;
    }
    for (uint32_t i = 0; i < regionCount; ++i) {
        const auto& r = regions[i];
        if (r.imageOffset.x < 0 || r.imageOffset.y < 0 ||
            static_cast<int64_t>(r.imageOffset.x) + r.imageExtent.width >
                virt.renderExtent.width ||
            static_cast<int64_t>(r.imageOffset.y) + r.imageExtent.height >
                virt.renderExtent.height) {
            return true;
        }
    }
    return false;
}

template <typename BufferImageCopyT>
void ScaleAndClampBufferImageCopiesInPlace(BufferImageCopyT* regions,
                                           uint32_t regionCount,
                                           const VirtualExtentEntry& virt) {
    for (uint32_t i = 0; i < regionCount; ++i) {
        const uint32_t origWidth = regions[i].imageExtent.width;
        const uint32_t origHeight = regions[i].imageExtent.height;
        if (virt.createdInDisplaySpace && virt.displayExtent.width > 0u &&
            virt.displayExtent.height > 0u && virt.renderExtent.width > 0u &&
            virt.renderExtent.height > 0u) {
            const int64_t endX =
                static_cast<int64_t>(regions[i].imageOffset.x) + static_cast<int64_t>(origWidth);
            const int64_t endY =
                static_cast<int64_t>(regions[i].imageOffset.y) + static_cast<int64_t>(origHeight);
            const int32_t rw = static_cast<int32_t>(virt.renderExtent.width);
            const int32_t rh = static_cast<int32_t>(virt.renderExtent.height);
            int32_t x1 = ScaleCoordClamped(
                regions[i].imageOffset.x, virt.displayExtent.width, virt.renderExtent.width, rw);
            int32_t y1 = ScaleCoordClamped(
                regions[i].imageOffset.y, virt.displayExtent.height, virt.renderExtent.height, rh);
            int32_t x2 = std::max(
                x1, ScaleCoordClamped(endX, virt.displayExtent.width, virt.renderExtent.width, rw));
            int32_t y2 = std::max(
                y1,
                ScaleCoordClamped(endY, virt.displayExtent.height, virt.renderExtent.height, rh));
            if (origWidth > 0u && x2 == x1) {
                if (x1 < rw) {
                    x2 = x1 + 1;
                } else if (x1 > 0) {
                    x1 = rw - 1;
                }
            }
            if (origHeight > 0u && y2 == y1) {
                if (y1 < rh) {
                    y2 = y1 + 1;
                } else if (y1 > 0) {
                    y1 = rh - 1;
                }
            }
            regions[i].imageOffset.x = x1;
            regions[i].imageOffset.y = y1;
            regions[i].imageExtent.width = static_cast<uint32_t>(std::max(0, x2 - x1));
            regions[i].imageExtent.height = static_cast<uint32_t>(std::max(0, y2 - y1));
        } else {
            if (regions[i].imageOffset.x >= static_cast<int32_t>(virt.renderExtent.width) &&
                virt.displayExtent.width > 0u && virt.renderExtent.width > 0u) {
                regions[i].imageOffset.x =
                    ScaleCoordClamped(regions[i].imageOffset.x,
                                      virt.displayExtent.width,
                                      virt.renderExtent.width,
                                      static_cast<int32_t>(virt.renderExtent.width - 1u));
            }
            if (regions[i].imageOffset.y >= static_cast<int32_t>(virt.renderExtent.height) &&
                virt.displayExtent.height > 0u && virt.renderExtent.height > 0u) {
                regions[i].imageOffset.y =
                    ScaleCoordClamped(regions[i].imageOffset.y,
                                      virt.displayExtent.height,
                                      virt.renderExtent.height,
                                      static_cast<int32_t>(virt.renderExtent.height - 1u));
            }
        }
        ClampCopyCoords2D(regions[i].imageOffset.x,
                          regions[i].imageOffset.y,
                          regions[i].imageExtent.width,
                          regions[i].imageExtent.height,
                          virt.renderExtent);
        if (regions[i].bufferRowLength == 0u && regions[i].imageExtent.width < origWidth) {
            regions[i].bufferRowLength = origWidth;
        }
        if (regions[i].bufferImageHeight == 0u && regions[i].imageExtent.height < origHeight) {
            regions[i].bufferImageHeight = origHeight;
        }
    }
}

template <typename CopyRegionT>
void ClampCopyRegions(CopyRegionT* regions,
                      uint32_t count,
                      bool srcIsVirt,
                      const VirtualExtentEntry& srcVirt,
                      bool dstIsVirt,
                      const VirtualExtentEntry& dstVirt) {
    for (uint32_t i = 0; i < count; ++i) {
        auto& r = regions[i];
        const uint32_t origW = r.extent.width;
        const uint32_t origH = r.extent.height;
        uint32_t outW = origW;
        uint32_t outH = origH;
        if (srcIsVirt) {
            if (srcVirt.createdInDisplaySpace && srcVirt.displayExtent.width > 0u &&
                srcVirt.displayExtent.height > 0u && srcVirt.renderExtent.width > 0u &&
                srcVirt.renderExtent.height > 0u) {
                const int32_t rw = static_cast<int32_t>(srcVirt.renderExtent.width);
                const int32_t rh = static_cast<int32_t>(srcVirt.renderExtent.height);
                const int32_t x1 = ScaleCoordClamped(
                    r.srcOffset.x, srcVirt.displayExtent.width, srcVirt.renderExtent.width, rw);
                const int32_t y1 = ScaleCoordClamped(
                    r.srcOffset.y, srcVirt.displayExtent.height, srcVirt.renderExtent.height, rh);
                const int32_t x2 = ScaleCoordClamped(
                    static_cast<int64_t>(r.srcOffset.x) + origW,
                    srcVirt.displayExtent.width, srcVirt.renderExtent.width, rw);
                const int32_t y2 = ScaleCoordClamped(
                    static_cast<int64_t>(r.srcOffset.y) + origH,
                    srcVirt.displayExtent.height, srcVirt.renderExtent.height, rh);
                r.srcOffset.x = std::clamp(x1, 0, std::max(0, rw - 1));
                r.srcOffset.y = std::clamp(y1, 0, std::max(0, rh - 1));
                const uint32_t sw = (origW == 0u) ? 0u : static_cast<uint32_t>(std::max(1, x2 - r.srcOffset.x));
                const uint32_t sh = (origH == 0u) ? 0u : static_cast<uint32_t>(std::max(1, y2 - r.srcOffset.y));
                outW = std::min(outW, sw);
                outH = std::min(outH, sh);
            }
            uint32_t tmpW = outW;
            uint32_t tmpH = outH;
            ClampCopyCoords2D(r.srcOffset.x, r.srcOffset.y, tmpW, tmpH, srcVirt.renderExtent);
            outW = std::min(outW, tmpW);
            outH = std::min(outH, tmpH);
        }
        if (dstIsVirt) {
            if (dstVirt.createdInDisplaySpace && dstVirt.displayExtent.width > 0u &&
                dstVirt.displayExtent.height > 0u && dstVirt.renderExtent.width > 0u &&
                dstVirt.renderExtent.height > 0u) {
                const int32_t rw = static_cast<int32_t>(dstVirt.renderExtent.width);
                const int32_t rh = static_cast<int32_t>(dstVirt.renderExtent.height);
                const int32_t x1 = ScaleCoordClamped(
                    r.dstOffset.x, dstVirt.displayExtent.width, dstVirt.renderExtent.width, rw);
                const int32_t y1 = ScaleCoordClamped(
                    r.dstOffset.y, dstVirt.displayExtent.height, dstVirt.renderExtent.height, rh);
                const int32_t x2 = ScaleCoordClamped(
                    static_cast<int64_t>(r.dstOffset.x) + origW,
                    dstVirt.displayExtent.width, dstVirt.renderExtent.width, rw);
                const int32_t y2 = ScaleCoordClamped(
                    static_cast<int64_t>(r.dstOffset.y) + origH,
                    dstVirt.displayExtent.height, dstVirt.renderExtent.height, rh);
                r.dstOffset.x = std::clamp(x1, 0, std::max(0, rw - 1));
                r.dstOffset.y = std::clamp(y1, 0, std::max(0, rh - 1));
                const uint32_t dw = (origW == 0u) ? 0u : static_cast<uint32_t>(std::max(1, x2 - r.dstOffset.x));
                const uint32_t dh = (origH == 0u) ? 0u : static_cast<uint32_t>(std::max(1, y2 - r.dstOffset.y));
                outW = std::min(outW, dw);
                outH = std::min(outH, dh);
            }
            uint32_t tmpW = outW;
            uint32_t tmpH = outH;
            ClampCopyCoords2D(r.dstOffset.x, r.dstOffset.y, tmpW, tmpH, dstVirt.renderExtent);
            outW = std::min(outW, tmpW);
            outH = std::min(outH, tmpH);
        }
        r.extent.width = outW;
        r.extent.height = outH;
    }
}

void HandleBlitImage2Common(VkCommandBuffer commandBuffer,
                          const VkBlitImageInfo2* pBlitImageInfo,
                          PFN_vkCmdBlitImage2 fn) {
    bool srcIsVirt = false;
    bool dstIsVirt = false;
    VirtualExtentEntry srcVirt{};
    VirtualExtentEntry dstVirt{};
    if (pBlitImageInfo->regionCount > 0 && pBlitImageInfo->pRegions != nullptr &&
        BlitRegionsNeedPatch(pBlitImageInfo->srcImage,
                             pBlitImageInfo->dstImage,
                             srcIsVirt,
                             srcVirt,
                             dstIsVirt,
                             dstVirt)) {
        SmallScratchBuffer<VkImageBlit2, 8> patched(pBlitImageInfo->regionCount);
        std::memcpy(patched.ptr,
                    pBlitImageInfo->pRegions,
                    pBlitImageInfo->regionCount * sizeof(VkImageBlit2));
        PatchBlitRegions(
            patched.ptr, pBlitImageInfo->regionCount, srcIsVirt, srcVirt, dstIsVirt, dstVirt);
        if (IsDiagLogEnabled()) {
            static std::atomic<bool> sLogged{false};
            if (!sLogged.exchange(true, std::memory_order_relaxed)) {
                const auto& orig = pBlitImageInfo->pRegions[0];
                const auto& out = patched.ptr[0];
                LogInfo("FSR swapchain write path: vkCmdBlitImage2 (srcVirt=%d dstVirt=%d src=%d,%d->%d,%d dst=%d,%d->%d,%d -> src=%d,%d->%d,%d dst=%d,%d->%d,%d)",
                        srcIsVirt ? 1 : 0, dstIsVirt ? 1 : 0,
                        orig.srcOffsets[0].x, orig.srcOffsets[0].y, orig.srcOffsets[1].x, orig.srcOffsets[1].y,
                        orig.dstOffsets[0].x, orig.dstOffsets[0].y, orig.dstOffsets[1].x, orig.dstOffsets[1].y,
                        out.srcOffsets[0].x, out.srcOffsets[0].y, out.srcOffsets[1].x, out.srcOffsets[1].y,
                        out.dstOffsets[0].x, out.dstOffsets[0].y, out.dstOffsets[1].x, out.dstOffsets[1].y);
            }
        }
        VkBlitImageInfo2 info = *pBlitImageInfo;
        info.pRegions = patched.ptr;
        fn(commandBuffer, &info);
        return;
    }
    fn(commandBuffer, pBlitImageInfo);
}

void HandleCopyImage2Common(VkCommandBuffer commandBuffer,
                          bool supportsGraphics,
                          const VkCopyImageInfo2* pCopyImageInfo,
                          PFN_vkCmdCopyImage2 fnCopy2,
                          PFN_vkCmdBlitImage2 fnBlit2) {
    bool srcIsVirt = false;
    bool dstIsVirt = false;
    VirtualExtentEntry srcVirt{};
    VirtualExtentEntry dstVirt{};
    if (pCopyImageInfo->regionCount > 0 && pCopyImageInfo->pRegions != nullptr &&
        BlitRegionsNeedPatch(pCopyImageInfo->srcImage,
                             pCopyImageInfo->dstImage,
                             srcIsVirt,
                             srcVirt,
                             dstIsVirt,
                             dstVirt) &&
        HasOversizedCopyRegion(pCopyImageInfo->pRegions,
                               pCopyImageInfo->regionCount,
                               srcIsVirt,
                               srcVirt,
                               dstIsVirt,
                               dstVirt)) {
        bool anyRegionPNext = false;
        for (uint32_t i = 0; i < pCopyImageInfo->regionCount; ++i) {
            if (pCopyImageInfo->pRegions[i].pNext != nullptr) {
                anyRegionPNext = true;
                break;
            }
        }
        const CopyBlitEligibility elig = DispatchTable::Instance().GetCopyBlitEligibility(
            pCopyImageInfo->srcImage, pCopyImageInfo->dstImage);
        // Blit swizzles logical R/B across RGBA8<->BGRA8 unlike bitwise vkCmdCopyImage.
        const bool compatBlitFormat =
            (elig.srcFormat != VK_FORMAT_UNDEFINED && elig.srcFormat == elig.dstFormat);
        const bool canBlit =
            supportsGraphics && fnBlit2 && pCopyImageInfo->srcImage != pCopyImageInfo->dstImage &&
            pCopyImageInfo->pNext == nullptr && !anyRegionPNext && compatBlitFormat;
        if (IsDiagLogEnabled()) {
            static std::atomic<bool> sLogged{false};
            if (!sLogged.exchange(true, std::memory_order_relaxed)) {
                const auto& r0 = pCopyImageInfo->pRegions[0];
                LogInfo("FSR swapchain write path: vkCmdCopyImage2 (srcVirt=%d dstVirt=%d srcFmt=%d dstFmt=%d canBlit=%d ext=%ux%u)",
                        srcIsVirt ? 1 : 0, dstIsVirt ? 1 : 0,
                        static_cast<int>(elig.srcFormat), static_cast<int>(elig.dstFormat),
                        canBlit ? 1 : 0, r0.extent.width, r0.extent.height);
            }
        }
        if (canBlit) {
            SmallScratchBuffer<VkImageBlit2, 8> blits(pCopyImageInfo->regionCount);
            FillScaledBlitsFromCopy(pCopyImageInfo->pRegions,
                                    blits.ptr,
                                    pCopyImageInfo->regionCount,
                                    true,
                                    srcIsVirt,
                                    srcVirt,
                                    dstIsVirt,
                                    dstVirt);
            VkBlitImageInfo2 blitInfo{};
            blitInfo.sType = VK_STRUCTURE_TYPE_BLIT_IMAGE_INFO_2;
            blitInfo.srcImage = pCopyImageInfo->srcImage;
            blitInfo.srcImageLayout = pCopyImageInfo->srcImageLayout;
            blitInfo.dstImage = pCopyImageInfo->dstImage;
            blitInfo.dstImageLayout = pCopyImageInfo->dstImageLayout;
            blitInfo.regionCount = pCopyImageInfo->regionCount;
            blitInfo.pRegions = blits.ptr;
            blitInfo.filter = VK_FILTER_LINEAR;
            fnBlit2(commandBuffer, &blitInfo);
            return;
        }
        SmallScratchBuffer<VkImageCopy2, 8> clamped(pCopyImageInfo->regionCount);
        std::memcpy(clamped.ptr,
                    pCopyImageInfo->pRegions,
                    pCopyImageInfo->regionCount * sizeof(VkImageCopy2));
        ClampCopyRegions(
            clamped.ptr, pCopyImageInfo->regionCount, srcIsVirt, srcVirt, dstIsVirt, dstVirt);
        VkCopyImageInfo2 copyInfo = *pCopyImageInfo;
        copyInfo.pRegions = clamped.ptr;
        fnCopy2(commandBuffer, &copyInfo);
        return;
    }
    fnCopy2(commandBuffer, pCopyImageInfo);
}

void HandleCopyImageToBuffer2Common(VkCommandBuffer commandBuffer,
                                    const VkCopyImageToBufferInfo2* pInfo,
                                    PFN_vkCmdCopyImageToBuffer2 fn) {
    VirtualExtentEntry srcVirt{};
    if (pInfo->regionCount > 0 && pInfo->pRegions != nullptr &&
        DispatchTable::Instance().FindVirtualImage(pInfo->srcImage, srcVirt) &&
        BufferImageCopiesNeedClamp(pInfo->pRegions, pInfo->regionCount, srcVirt)) {
        SmallScratchBuffer<VkBufferImageCopy2, 8> clamped(pInfo->regionCount);
        std::memcpy(
            clamped.ptr, pInfo->pRegions, pInfo->regionCount * sizeof(VkBufferImageCopy2));
        ScaleAndClampBufferImageCopiesInPlace(clamped.ptr, pInfo->regionCount, srcVirt);
        VkCopyImageToBufferInfo2 info = *pInfo;
        info.pRegions = clamped.ptr;
        fn(commandBuffer, &info);
        return;
    }
    fn(commandBuffer, pInfo);
}


}  // namespace

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdBlitImage(
    VkCommandBuffer commandBuffer,
    VkImage srcImage,
    VkImageLayout srcImageLayout,
    VkImage dstImage,
    VkImageLayout dstImageLayout,
    uint32_t regionCount,
    const VkImageBlit* pRegions,
    VkFilter filter) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdBlitImage) {
            fb->cmdBlitImage(commandBuffer,
                             srcImage,
                             srcImageLayout,
                             dstImage,
                             dstImageLayout,
                             regionCount,
                             pRegions,
                             filter);
        }
        return;
    }
    if (!cmdState->device->cmdBlitImage) {
        return;
    }
    bool srcIsVirt = false;
    bool dstIsVirt = false;
    VirtualExtentEntry srcVirt{};
    VirtualExtentEntry dstVirt{};
    if (regionCount > 0 && pRegions != nullptr &&
        BlitRegionsNeedPatch(srcImage, dstImage, srcIsVirt, srcVirt, dstIsVirt, dstVirt)) {
        SmallScratchBuffer<VkImageBlit, 8> patched(regionCount);
        std::memcpy(patched.ptr, pRegions, regionCount * sizeof(VkImageBlit));
        PatchBlitRegions(patched.ptr, regionCount, srcIsVirt, srcVirt, dstIsVirt, dstVirt);
        if (IsDiagLogEnabled()) {
            static std::atomic<bool> sLogged{false};
            if (!sLogged.exchange(true, std::memory_order_relaxed)) {
                const auto& orig = pRegions[0];
                const auto& out = patched.ptr[0];
                LogInfo("FSR swapchain write path: vkCmdBlitImage (srcVirt=%d dstVirt=%d src=%d,%d->%d,%d dst=%d,%d->%d,%d -> src=%d,%d->%d,%d dst=%d,%d->%d,%d)",
                        srcIsVirt ? 1 : 0, dstIsVirt ? 1 : 0,
                        orig.srcOffsets[0].x, orig.srcOffsets[0].y, orig.srcOffsets[1].x, orig.srcOffsets[1].y,
                        orig.dstOffsets[0].x, orig.dstOffsets[0].y, orig.dstOffsets[1].x, orig.dstOffsets[1].y,
                        out.srcOffsets[0].x, out.srcOffsets[0].y, out.srcOffsets[1].x, out.srcOffsets[1].y,
                        out.dstOffsets[0].x, out.dstOffsets[0].y, out.dstOffsets[1].x, out.dstOffsets[1].y);
            }
        }
        cmdState->device->cmdBlitImage(commandBuffer,
                                       srcImage,
                                       srcImageLayout,
                                       dstImage,
                                       dstImageLayout,
                                       regionCount,
                                       patched.ptr,
                                       filter);
        return;
    }
    cmdState->device->cmdBlitImage(commandBuffer,
                                   srcImage,
                                   srcImageLayout,
                                   dstImage,
                                   dstImageLayout,
                                   regionCount,
                                   pRegions,
                                   filter);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdBlitImage2(
    VkCommandBuffer commandBuffer,
    const VkBlitImageInfo2* pBlitImageInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdBlitImage2 && pBlitImageInfo) {
            fb->cmdBlitImage2(commandBuffer, pBlitImageInfo);
        }
        return;
    }
    if (!cmdState->device->cmdBlitImage2 || !pBlitImageInfo) {
        return;
    }
    HandleBlitImage2Common(commandBuffer, pBlitImageInfo, cmdState->device->cmdBlitImage2);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdBlitImage2KHR(
    VkCommandBuffer commandBuffer,
    const VkBlitImageInfo2* pBlitImageInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw(); fb && pBlitImageInfo) {
            auto fn = fb->cmdBlitImage2KHR ? fb->cmdBlitImage2KHR : fb->cmdBlitImage2;
            if (fn) {
                fn(commandBuffer, pBlitImageInfo);
            }
        }
        return;
    }
    if (!pBlitImageInfo) {
        return;
    }
    auto fn = cmdState->device->cmdBlitImage2KHR ? cmdState->device->cmdBlitImage2KHR
                                                 : cmdState->device->cmdBlitImage2;
    if (!fn) {
        return;
    }
    HandleBlitImage2Common(commandBuffer, pBlitImageInfo, fn);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyImage(
    VkCommandBuffer commandBuffer,
    VkImage srcImage,
    VkImageLayout srcImageLayout,
    VkImage dstImage,
    VkImageLayout dstImageLayout,
    uint32_t regionCount,
    const VkImageCopy* pRegions) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdCopyImage) {
            fb->cmdCopyImage(commandBuffer,
                             srcImage,
                             srcImageLayout,
                             dstImage,
                             dstImageLayout,
                             regionCount,
                             pRegions);
        }
        return;
    }
    if (!cmdState->device->cmdCopyImage) {
        return;
    }
    bool srcIsVirt = false;
    bool dstIsVirt = false;
    VirtualExtentEntry srcVirt{};
    VirtualExtentEntry dstVirt{};
    if (regionCount > 0 && pRegions != nullptr &&
        BlitRegionsNeedPatch(srcImage, dstImage, srcIsVirt, srcVirt, dstIsVirt, dstVirt) &&
        HasOversizedCopyRegion(
            pRegions, regionCount, srcIsVirt, srcVirt, dstIsVirt, dstVirt)) {
        const CopyBlitEligibility elig =
            DispatchTable::Instance().GetCopyBlitEligibility(srcImage, dstImage);
        // Blit swizzles logical R/B across RGBA8<->BGRA8 unlike bitwise vkCmdCopyImage.
        const bool compatBlitFormat =
            (elig.srcFormat != VK_FORMAT_UNDEFINED && elig.srcFormat == elig.dstFormat);
        const bool canBlit =
            cmdState->supportsGraphics && cmdState->device->cmdBlitImage &&
            srcImage != dstImage && compatBlitFormat;
        if (IsDiagLogEnabled()) {
            static std::atomic<bool> sLogged{false};
            if (!sLogged.exchange(true, std::memory_order_relaxed)) {
                LogInfo("FSR swapchain write path: vkCmdCopyImage (srcVirt=%d dstVirt=%d srcFmt=%d dstFmt=%d canBlit=%d ext=%ux%u)",
                        srcIsVirt ? 1 : 0, dstIsVirt ? 1 : 0,
                        static_cast<int>(elig.srcFormat), static_cast<int>(elig.dstFormat),
                        canBlit ? 1 : 0, pRegions[0].extent.width, pRegions[0].extent.height);
            }
        }
        if (canBlit) {
            SmallScratchBuffer<VkImageBlit, 8> blits(regionCount);
            FillScaledBlitsFromCopy(
                pRegions, blits.ptr, regionCount, false, srcIsVirt, srcVirt, dstIsVirt, dstVirt);
            cmdState->device->cmdBlitImage(commandBuffer,
                                           srcImage,
                                           srcImageLayout,
                                           dstImage,
                                           dstImageLayout,
                                           regionCount,
                                           blits.ptr,
                                           VK_FILTER_LINEAR);
            return;
        }
        SmallScratchBuffer<VkImageCopy, 8> clamped(regionCount);
        std::memcpy(clamped.ptr, pRegions, regionCount * sizeof(VkImageCopy));
        ClampCopyRegions(clamped.ptr, regionCount, srcIsVirt, srcVirt, dstIsVirt, dstVirt);
        cmdState->device->cmdCopyImage(commandBuffer,
                                       srcImage,
                                       srcImageLayout,
                                       dstImage,
                                       dstImageLayout,
                                       regionCount,
                                       clamped.ptr);
        return;
    }
    cmdState->device->cmdCopyImage(commandBuffer,
                                   srcImage,
                                   srcImageLayout,
                                   dstImage,
                                   dstImageLayout,
                                   regionCount,
                                   pRegions);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyImage2(
    VkCommandBuffer commandBuffer,
    const VkCopyImageInfo2* pCopyImageInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdCopyImage2 && pCopyImageInfo) {
            fb->cmdCopyImage2(commandBuffer, pCopyImageInfo);
        }
        return;
    }
    if (!cmdState->device->cmdCopyImage2 || !pCopyImageInfo) {
        return;
    }
    auto fnBlit2 = cmdState->device->cmdBlitImage2 ? cmdState->device->cmdBlitImage2
                                                   : cmdState->device->cmdBlitImage2KHR;
    HandleCopyImage2Common(
        commandBuffer, cmdState->supportsGraphics, pCopyImageInfo, cmdState->device->cmdCopyImage2, fnBlit2);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyImage2KHR(
    VkCommandBuffer commandBuffer,
    const VkCopyImageInfo2* pCopyImageInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw(); fb && pCopyImageInfo) {
            auto fn = fb->cmdCopyImage2KHR ? fb->cmdCopyImage2KHR : fb->cmdCopyImage2;
            if (fn) {
                fn(commandBuffer, pCopyImageInfo);
            }
        }
        return;
    }
    if (!pCopyImageInfo) {
        return;
    }
    auto fn = cmdState->device->cmdCopyImage2KHR ? cmdState->device->cmdCopyImage2KHR
                                                 : cmdState->device->cmdCopyImage2;
    if (!fn) {
        return;
    }
    auto fnBlit2 = cmdState->device->cmdBlitImage2KHR ? cmdState->device->cmdBlitImage2KHR
                                                      : cmdState->device->cmdBlitImage2;
    HandleCopyImage2Common(commandBuffer, cmdState->supportsGraphics, pCopyImageInfo, fn, fnBlit2);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyImageToBuffer(
    VkCommandBuffer commandBuffer,
    VkImage srcImage,
    VkImageLayout srcImageLayout,
    VkBuffer dstBuffer,
    uint32_t regionCount,
    const VkBufferImageCopy* pRegions) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdCopyImageToBuffer) {
            fb->cmdCopyImageToBuffer(
                commandBuffer, srcImage, srcImageLayout, dstBuffer, regionCount, pRegions);
        }
        return;
    }
    if (!cmdState->device->cmdCopyImageToBuffer) {
        return;
    }
    VirtualExtentEntry srcVirt{};
    if (regionCount > 0 && pRegions != nullptr &&
        DispatchTable::Instance().FindVirtualImage(srcImage, srcVirt) &&
        BufferImageCopiesNeedClamp(pRegions, regionCount, srcVirt)) {
        SmallScratchBuffer<VkBufferImageCopy, 8> clamped(regionCount);
        std::memcpy(clamped.ptr, pRegions, regionCount * sizeof(VkBufferImageCopy));
        ScaleAndClampBufferImageCopiesInPlace(clamped.ptr, regionCount, srcVirt);
        cmdState->device->cmdCopyImageToBuffer(
            commandBuffer, srcImage, srcImageLayout, dstBuffer, regionCount, clamped.ptr);
        return;
    }
    cmdState->device->cmdCopyImageToBuffer(
        commandBuffer, srcImage, srcImageLayout, dstBuffer, regionCount, pRegions);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyImageToBuffer2(
    VkCommandBuffer commandBuffer,
    const VkCopyImageToBufferInfo2* pCopyImageToBufferInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdCopyImageToBuffer2 && pCopyImageToBufferInfo) {
            fb->cmdCopyImageToBuffer2(commandBuffer, pCopyImageToBufferInfo);
        }
        return;
    }
    if (!cmdState->device->cmdCopyImageToBuffer2 || !pCopyImageToBufferInfo) {
        return;
    }
    HandleCopyImageToBuffer2Common(
        commandBuffer, pCopyImageToBufferInfo, cmdState->device->cmdCopyImageToBuffer2);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyImageToBuffer2KHR(
    VkCommandBuffer commandBuffer,
    const VkCopyImageToBufferInfo2* pCopyImageToBufferInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && pCopyImageToBufferInfo) {
            auto fn = fb->cmdCopyImageToBuffer2KHR ? fb->cmdCopyImageToBuffer2KHR
                                                   : fb->cmdCopyImageToBuffer2;
            if (fn) {
                fn(commandBuffer, pCopyImageToBufferInfo);
            }
        }
        return;
    }
    if (!pCopyImageToBufferInfo) {
        return;
    }
    auto fn = cmdState->device->cmdCopyImageToBuffer2KHR
                  ? cmdState->device->cmdCopyImageToBuffer2KHR
                  : cmdState->device->cmdCopyImageToBuffer2;
    if (!fn) {
        return;
    }
    HandleCopyImageToBuffer2Common(commandBuffer, pCopyImageToBufferInfo, fn);
}

namespace {

template <typename ResolveRegionT>
uint32_t ScaleAndClampResolveRegions(const ResolveRegionT* srcRegions,
                                     ResolveRegionT* dstRegions,
                                     uint32_t regionCount,
                                     bool srcIsVirt,
                                     const VirtualExtentEntry& srcVirt,
                                     bool dstIsVirt,
                                     const VirtualExtentEntry& dstVirt) {
    uint32_t outCount = 0u;
    for (uint32_t i = 0; i < regionCount; ++i) {
        ResolveRegionT r = srcRegions[i];
        uint32_t srcBoundW = UINT32_MAX;
        uint32_t srcBoundH = UINT32_MAX;
        uint32_t dstBoundW = UINT32_MAX;
        uint32_t dstBoundH = UINT32_MAX;
        uint32_t outW = r.extent.width;
        uint32_t outH = r.extent.height;

        if (srcIsVirt && srcVirt.renderExtent.width > 0u && srcVirt.renderExtent.height > 0u) {
            const int32_t rw = static_cast<int32_t>(srcVirt.renderExtent.width);
            const int32_t rh = static_cast<int32_t>(srcVirt.renderExtent.height);
            srcBoundW = srcVirt.renderExtent.width;
            srcBoundH = srcVirt.renderExtent.height;
            if (srcVirt.createdInDisplaySpace && srcVirt.displayExtent.width > 0u &&
                srcVirt.displayExtent.height > 0u) {
                const int64_t endX =
                    static_cast<int64_t>(r.srcOffset.x) + static_cast<int64_t>(r.extent.width);
                const int64_t endY =
                    static_cast<int64_t>(r.srcOffset.y) + static_cast<int64_t>(r.extent.height);
                int32_t x1 = ScaleCoordClamped(
                    r.srcOffset.x, srcVirt.displayExtent.width, srcVirt.renderExtent.width, rw);
                int32_t y1 = ScaleCoordClamped(
                    r.srcOffset.y, srcVirt.displayExtent.height, srcVirt.renderExtent.height, rh);
                int32_t x2 = std::max(
                    x1,
                    ScaleCoordClamped(
                        endX, srcVirt.displayExtent.width, srcVirt.renderExtent.width, rw));
                int32_t y2 = std::max(
                    y1,
                    ScaleCoordClamped(
                        endY, srcVirt.displayExtent.height, srcVirt.renderExtent.height, rh));
                if (r.extent.width > 0u && x2 == x1) {
                    if (x1 < rw) {
                        x2 = x1 + 1;
                    } else if (x1 > 0) {
                        x1 = rw - 1;
                    }
                }
                if (r.extent.height > 0u && y2 == y1) {
                    if (y1 < rh) {
                        y2 = y1 + 1;
                    } else if (y1 > 0) {
                        y1 = rh - 1;
                    }
                }
                r.srcOffset.x = x1;
                r.srcOffset.y = y1;
                outW = std::min(outW, static_cast<uint32_t>(std::max(0, x2 - x1)));
                outH = std::min(outH, static_cast<uint32_t>(std::max(0, y2 - y1)));
            } else {
                r.srcOffset.x = std::clamp(r.srcOffset.x, 0, rw - 1);
                r.srcOffset.y = std::clamp(r.srcOffset.y, 0, rh - 1);
            }
            const uint32_t maxSrcW = srcBoundW - static_cast<uint32_t>(std::max(0, r.srcOffset.x));
            const uint32_t maxSrcH = srcBoundH - static_cast<uint32_t>(std::max(0, r.srcOffset.y));
            outW = std::min(outW, maxSrcW);
            outH = std::min(outH, maxSrcH);
        }

        if (dstIsVirt && dstVirt.renderExtent.width > 0u && dstVirt.renderExtent.height > 0u) {
            const int32_t rw = static_cast<int32_t>(dstVirt.renderExtent.width);
            const int32_t rh = static_cast<int32_t>(dstVirt.renderExtent.height);
            dstBoundW = dstVirt.renderExtent.width;
            dstBoundH = dstVirt.renderExtent.height;
            if (dstVirt.createdInDisplaySpace && dstVirt.displayExtent.width > 0u &&
                dstVirt.displayExtent.height > 0u) {
                const int64_t endX =
                    static_cast<int64_t>(r.dstOffset.x) + static_cast<int64_t>(r.extent.width);
                const int64_t endY =
                    static_cast<int64_t>(r.dstOffset.y) + static_cast<int64_t>(r.extent.height);
                int32_t x1 = ScaleCoordClamped(
                    r.dstOffset.x, dstVirt.displayExtent.width, dstVirt.renderExtent.width, rw);
                int32_t y1 = ScaleCoordClamped(
                    r.dstOffset.y, dstVirt.displayExtent.height, dstVirt.renderExtent.height, rh);
                int32_t x2 = std::max(
                    x1,
                    ScaleCoordClamped(
                        endX, dstVirt.displayExtent.width, dstVirt.renderExtent.width, rw));
                int32_t y2 = std::max(
                    y1,
                    ScaleCoordClamped(
                        endY, dstVirt.displayExtent.height, dstVirt.renderExtent.height, rh));
                if (r.extent.width > 0u && x2 == x1) {
                    if (x1 < rw) {
                        x2 = x1 + 1;
                    } else if (x1 > 0) {
                        x1 = rw - 1;
                    }
                }
                if (r.extent.height > 0u && y2 == y1) {
                    if (y1 < rh) {
                        y2 = y1 + 1;
                    } else if (y1 > 0) {
                        y1 = rh - 1;
                    }
                }
                r.dstOffset.x = x1;
                r.dstOffset.y = y1;
                outW = std::min(outW, static_cast<uint32_t>(std::max(0, x2 - x1)));
                outH = std::min(outH, static_cast<uint32_t>(std::max(0, y2 - y1)));
            } else {
                r.dstOffset.x = std::clamp(r.dstOffset.x, 0, rw - 1);
                r.dstOffset.y = std::clamp(r.dstOffset.y, 0, rh - 1);
            }
            const uint32_t maxDstW = dstBoundW - static_cast<uint32_t>(std::max(0, r.dstOffset.x));
            const uint32_t maxDstH = dstBoundH - static_cast<uint32_t>(std::max(0, r.dstOffset.y));
            outW = std::min(outW, maxDstW);
            outH = std::min(outH, maxDstH);
        }

        if (outW == 0u || outH == 0u) {
            continue;
        }
        r.extent.width = outW;
        r.extent.height = outH;
        dstRegions[outCount++] = r;
    }
    return outCount;
}

void HandleCopyBufferToImage2Common(VkCommandBuffer commandBuffer,
                                    const VkCopyBufferToImageInfo2* pInfo,
                                    PFN_vkCmdCopyBufferToImage2 fn) {
    VirtualExtentEntry dstVirt{};
    if (pInfo->regionCount > 0 && pInfo->pRegions != nullptr &&
        DispatchTable::Instance().FindVirtualImage(pInfo->dstImage, dstVirt) &&
        BufferImageCopiesNeedClamp(pInfo->pRegions, pInfo->regionCount, dstVirt)) {
        SmallScratchBuffer<VkBufferImageCopy2, 8> clamped(pInfo->regionCount);
        std::memcpy(
            clamped.ptr, pInfo->pRegions, pInfo->regionCount * sizeof(VkBufferImageCopy2));
        ScaleAndClampBufferImageCopiesInPlace(clamped.ptr, pInfo->regionCount, dstVirt);
        VkCopyBufferToImageInfo2 info = *pInfo;
        info.pRegions = clamped.ptr;
        fn(commandBuffer, &info);
        return;
    }
    fn(commandBuffer, pInfo);
}

void HandleResolveImage2Common(VkCommandBuffer commandBuffer,
                               const VkResolveImageInfo2* pInfo,
                               PFN_vkCmdResolveImage2 fn) {
    if (!DispatchTable::Instance().HasActiveUpscalingSwapchains()) {
        fn(commandBuffer, pInfo);
        return;
    }
    VirtualExtentEntry srcVirt{};
    VirtualExtentEntry dstVirt{};
    const bool srcIsVirt =
        (pInfo->regionCount > 0 && pInfo->pRegions != nullptr &&
         DispatchTable::Instance().FindVirtualImage(pInfo->srcImage, srcVirt));
    const bool dstIsVirt =
        (pInfo->regionCount > 0 && pInfo->pRegions != nullptr &&
         DispatchTable::Instance().FindVirtualImage(pInfo->dstImage, dstVirt));
    if (srcIsVirt || dstIsVirt) {
        SmallScratchBuffer<VkImageResolve2, 8> clamped(pInfo->regionCount);
        const uint32_t outCount = ScaleAndClampResolveRegions(
            pInfo->pRegions, clamped.ptr, pInfo->regionCount, srcIsVirt, srcVirt, dstIsVirt, dstVirt);
        if (outCount == 0u) {
            return;
        }
        VkResolveImageInfo2 info = *pInfo;
        info.regionCount = outCount;
        info.pRegions = clamped.ptr;
        fn(commandBuffer, &info);
        return;
    }
    fn(commandBuffer, pInfo);
}

}  // namespace

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyBufferToImage(
    VkCommandBuffer commandBuffer,
    VkBuffer srcBuffer,
    VkImage dstImage,
    VkImageLayout dstImageLayout,
    uint32_t regionCount,
    const VkBufferImageCopy* pRegions) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdCopyBufferToImage) {
            fb->cmdCopyBufferToImage(
                commandBuffer, srcBuffer, dstImage, dstImageLayout, regionCount, pRegions);
        }
        return;
    }
    if (!cmdState->device->cmdCopyBufferToImage) {
        return;
    }
    VirtualExtentEntry dstVirt{};
    if (regionCount > 0 && pRegions != nullptr &&
        DispatchTable::Instance().FindVirtualImage(dstImage, dstVirt) &&
        BufferImageCopiesNeedClamp(pRegions, regionCount, dstVirt)) {
        SmallScratchBuffer<VkBufferImageCopy, 8> clamped(regionCount);
        std::memcpy(clamped.ptr, pRegions, regionCount * sizeof(VkBufferImageCopy));
        ScaleAndClampBufferImageCopiesInPlace(clamped.ptr, regionCount, dstVirt);
        cmdState->device->cmdCopyBufferToImage(
            commandBuffer, srcBuffer, dstImage, dstImageLayout, regionCount, clamped.ptr);
        return;
    }
    cmdState->device->cmdCopyBufferToImage(
        commandBuffer, srcBuffer, dstImage, dstImageLayout, regionCount, pRegions);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyBufferToImage2(
    VkCommandBuffer commandBuffer,
    const VkCopyBufferToImageInfo2* pCopyBufferToImageInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdCopyBufferToImage2 && pCopyBufferToImageInfo) {
            fb->cmdCopyBufferToImage2(commandBuffer, pCopyBufferToImageInfo);
        }
        return;
    }
    if (!cmdState->device->cmdCopyBufferToImage2 || !pCopyBufferToImageInfo) {
        return;
    }
    HandleCopyBufferToImage2Common(
        commandBuffer, pCopyBufferToImageInfo, cmdState->device->cmdCopyBufferToImage2);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdCopyBufferToImage2KHR(
    VkCommandBuffer commandBuffer,
    const VkCopyBufferToImageInfo2* pCopyBufferToImageInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && pCopyBufferToImageInfo) {
            auto fn = fb->cmdCopyBufferToImage2KHR ? fb->cmdCopyBufferToImage2KHR
                                                   : fb->cmdCopyBufferToImage2;
            if (fn) {
                fn(commandBuffer, pCopyBufferToImageInfo);
            }
        }
        return;
    }
    if (!pCopyBufferToImageInfo) {
        return;
    }
    auto fn = cmdState->device->cmdCopyBufferToImage2KHR
                  ? cmdState->device->cmdCopyBufferToImage2KHR
                  : cmdState->device->cmdCopyBufferToImage2;
    if (!fn) {
        return;
    }
    HandleCopyBufferToImage2Common(commandBuffer, pCopyBufferToImageInfo, fn);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdResolveImage(
    VkCommandBuffer commandBuffer,
    VkImage srcImage,
    VkImageLayout srcImageLayout,
    VkImage dstImage,
    VkImageLayout dstImageLayout,
    uint32_t regionCount,
    const VkImageResolve* pRegions) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdResolveImage) {
            fb->cmdResolveImage(commandBuffer,
                                srcImage,
                                srcImageLayout,
                                dstImage,
                                dstImageLayout,
                                regionCount,
                                pRegions);
        }
        return;
    }
    if (!cmdState->device->cmdResolveImage) {
        return;
    }
    if (!DispatchTable::Instance().HasActiveUpscalingSwapchains()) {
        cmdState->device->cmdResolveImage(
            commandBuffer, srcImage, srcImageLayout, dstImage, dstImageLayout, regionCount, pRegions);
        return;
    }
    VirtualExtentEntry srcVirt{};
    VirtualExtentEntry dstVirt{};
    const bool srcIsVirt =
        (regionCount > 0 && pRegions != nullptr &&
         DispatchTable::Instance().FindVirtualImage(srcImage, srcVirt));
    const bool dstIsVirt =
        (regionCount > 0 && pRegions != nullptr &&
         DispatchTable::Instance().FindVirtualImage(dstImage, dstVirt));
    if (srcIsVirt || dstIsVirt) {
        SmallScratchBuffer<VkImageResolve, 8> clamped(regionCount);
        const uint32_t outCount = ScaleAndClampResolveRegions(
            pRegions, clamped.ptr, regionCount, srcIsVirt, srcVirt, dstIsVirt, dstVirt);
        if (outCount == 0u) {
            return;
        }
        cmdState->device->cmdResolveImage(
            commandBuffer, srcImage, srcImageLayout, dstImage, dstImageLayout, outCount, clamped.ptr);
        return;
    }
    cmdState->device->cmdResolveImage(
        commandBuffer, srcImage, srcImageLayout, dstImage, dstImageLayout, regionCount, pRegions);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdResolveImage2(
    VkCommandBuffer commandBuffer,
    const VkResolveImageInfo2* pResolveImageInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdResolveImage2 && pResolveImageInfo) {
            fb->cmdResolveImage2(commandBuffer, pResolveImageInfo);
        }
        return;
    }
    if (!cmdState->device->cmdResolveImage2 || !pResolveImageInfo) {
        return;
    }
    HandleResolveImage2Common(
        commandBuffer, pResolveImageInfo, cmdState->device->cmdResolveImage2);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdResolveImage2KHR(
    VkCommandBuffer commandBuffer,
    const VkResolveImageInfo2* pResolveImageInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw(); fb && pResolveImageInfo) {
            auto fn = fb->cmdResolveImage2KHR ? fb->cmdResolveImage2KHR : fb->cmdResolveImage2;
            if (fn) {
                fn(commandBuffer, pResolveImageInfo);
            }
        }
        return;
    }
    if (!pResolveImageInfo) {
        return;
    }
    auto fn = cmdState->device->cmdResolveImage2KHR
                  ? cmdState->device->cmdResolveImage2KHR
                  : cmdState->device->cmdResolveImage2;
    if (!fn) {
        return;
    }
    HandleResolveImage2Common(commandBuffer, pResolveImageInfo, fn);
}


}  // namespace radv_fsr
