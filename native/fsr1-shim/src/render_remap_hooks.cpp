#include "fsr_wsi_common.h"

namespace radv_fsr {

namespace {

VkRect2D RemapRenderArea(const VkRect2D& inArea,
                         VkExtent2D renderExt,
                         VkExtent2D displayExt,
                         bool forceDisplaySpace,
                         bool& outUsesDisplaySpace) {
    const int64_t endX = static_cast<int64_t>(inArea.offset.x) + static_cast<int64_t>(inArea.extent.width);
    const int64_t endY = static_cast<int64_t>(inArea.offset.y) + static_cast<int64_t>(inArea.extent.height);
    outUsesDisplaySpace =
        forceDisplaySpace ||
        (endX > static_cast<int64_t>(renderExt.width)) ||
        (endY > static_cast<int64_t>(renderExt.height));
    if (!outUsesDisplaySpace) {
        return inArea;
    }
    const int32_t rw = static_cast<int32_t>(renderExt.width);
    const int32_t rh = static_cast<int32_t>(renderExt.height);
    int32_t x1 = ScaleCoordClamped(inArea.offset.x, displayExt.width, renderExt.width, rw);
    int32_t y1 = ScaleCoordClamped(inArea.offset.y, displayExt.height, renderExt.height, rh);
    int32_t x2 = std::max(x1, ScaleCoordClamped(endX, displayExt.width, renderExt.width, rw));
    int32_t y2 = std::max(y1, ScaleCoordClamped(endY, displayExt.height, renderExt.height, rh));
    if (inArea.extent.width > 0 && x2 == x1) {
        if (x1 < rw) {
            x2 = x1 + 1;
        } else if (x1 > 0) {
            x1 = rw - 1;
        }
    }
    if (inArea.extent.height > 0 && y2 == y1) {
        if (y1 < rh) {
            y2 = y1 + 1;
        } else if (y1 > 0) {
            y1 = rh - 1;
        }
    }
    return VkRect2D{
        VkOffset2D{x1, y1},
        VkExtent2D{static_cast<uint32_t>(x2 - x1), static_cast<uint32_t>(y2 - y1)},
    };
}

VkViewport RemapViewport(const VkViewport& vp,
                         VkExtent2D renderExt,
                         VkExtent2D displayExt,
                         bool forceDisplaySpace,
                         bool& outChanged) {
    // Only remap when the pass is known to operate in display space; avoids shrinking
    // legitimate render-space oversized/scrolling UI viewports on KHR swapchains.
    if (!forceDisplaySpace || displayExt.width == 0u || displayExt.height == 0u) {
        outChanged = false;
        return vp;
    }
    const float sx = static_cast<float>(renderExt.width) / static_cast<float>(displayExt.width);
    const float sy = static_cast<float>(renderExt.height) / static_cast<float>(displayExt.height);
    VkViewport out = vp;
    out.x = vp.x * sx;
    out.width = vp.width * sx;
    out.y = vp.y * sy;
    out.height = vp.height * sy;  // Preserves negative height for VK_KHR_maintenance1 Y-flip.
    outChanged = true;
    return out;
}

VkRect2D RemapScissor(const VkRect2D& sc,
                      VkExtent2D renderExt,
                      VkExtent2D displayExt,
                      bool forceDisplaySpace,
                      bool& outChanged) {
    // Fast-path full-plane sentinel scissor (e.g. Zink with GL_SCISSOR_TEST disabled).
    if (sc.offset.x == 0 && sc.offset.y == 0 &&
        sc.extent.width >= 16384u && sc.extent.height >= 16384u) {
        outChanged = false;
        return sc;
    }
    if (!forceDisplaySpace) {
        outChanged = false;
        return sc;
    }
    const int64_t endX = static_cast<int64_t>(sc.offset.x) + static_cast<int64_t>(sc.extent.width);
    const int64_t endY = static_cast<int64_t>(sc.offset.y) + static_cast<int64_t>(sc.extent.height);
    const int32_t rw = static_cast<int32_t>(renderExt.width);
    const int32_t rh = static_cast<int32_t>(renderExt.height);
    const bool xSentinel = (sc.extent.width >= 16384u);
    const bool ySentinel = (sc.extent.height >= 16384u);

    int32_t x1 = sc.offset.x;
    uint32_t w = sc.extent.width;
    if (xSentinel) {
        x1 = (displayExt.width > 0u)
                 ? ScaleCoordClamped(sc.offset.x, displayExt.width, renderExt.width, rw)
                 : std::clamp(sc.offset.x, 0, rw);
        w = static_cast<uint32_t>(std::max(0, rw - x1));
    } else if (displayExt.width > 0u) {
        if (sc.offset.x >= static_cast<int32_t>(displayExt.width)) {
            x1 = rw;
            w = 0u;
        } else {
            x1 = ScaleCoordClamped(sc.offset.x, displayExt.width, renderExt.width, rw);
            int32_t x2 = std::max(x1, ScaleCoordClamped(endX, displayExt.width, renderExt.width, rw));
            if (sc.extent.width > 0 && x2 == x1 && x1 < rw) {
                x2 = x1 + 1;
            }
            w = static_cast<uint32_t>(x2 - x1);
        }
    }

    int32_t y1 = sc.offset.y;
    uint32_t h = sc.extent.height;
    if (ySentinel) {
        y1 = (displayExt.height > 0u)
                 ? ScaleCoordClamped(sc.offset.y, displayExt.height, renderExt.height, rh)
                 : std::clamp(sc.offset.y, 0, rh);
        h = static_cast<uint32_t>(std::max(0, rh - y1));
    } else if (displayExt.height > 0u) {
        if (sc.offset.y >= static_cast<int32_t>(displayExt.height)) {
            y1 = rh;
            h = 0u;
        } else {
            y1 = ScaleCoordClamped(sc.offset.y, displayExt.height, renderExt.height, rh);
            int32_t y2 = std::max(y1, ScaleCoordClamped(endY, displayExt.height, renderExt.height, rh));
            if (sc.extent.height > 0 && y2 == y1 && y1 < rh) {
                y2 = y1 + 1;
            }
            h = static_cast<uint32_t>(y2 - y1);
        }
    }

    outChanged = (x1 != sc.offset.x || y1 != sc.offset.y ||
                  w != sc.extent.width || h != sc.extent.height);
    return VkRect2D{VkOffset2D{x1, y1}, VkExtent2D{w, h}};
}

bool FindVirtualRenderPassTarget(const VkRenderPassBeginInfo* pBegin,
                                 VirtualExtentEntry& outVirt,
                                 uint64_t& outVirtualAttMask,
                                 bool& outFromImagelessAttachment,
                                 const VkImageView*& outBoundAttachments,
                                 uint32_t& outBoundAttachmentCount) {
    outVirtualAttMask = 0u;
    outFromImagelessAttachment = false;
    outBoundAttachments = nullptr;
    outBoundAttachmentCount = 0u;
    if (!pBegin || !DispatchTable::Instance().HasActiveUpscalingSwapchains()) {
        return false;
    }
    if (DispatchTable::Instance().FindVirtualFramebuffer(pBegin->framebuffer, outVirt)) {
        return true;
    }
    const auto* attInfo = static_cast<const VkRenderPassAttachmentBeginInfo*>(
        FindPNextStruct(pBegin->pNext, VK_STRUCTURE_TYPE_RENDER_PASS_ATTACHMENT_BEGIN_INFO));
    if (attInfo != nullptr && attInfo->pAttachments != nullptr) {
        bool found = false;
        for (uint32_t i = 0; i < attInfo->attachmentCount; ++i) {
            VirtualExtentEntry candidate{};
            if (DispatchTable::Instance().FindVirtualImageView(attInfo->pAttachments[i], candidate)) {
                if (!found) {
                    outVirt = candidate;
                    found = true;
                }
                if (i < 64u) {
                    outVirtualAttMask |= (1ULL << i);
                }
            }
        }
        if (found) {
            outFromImagelessAttachment = true;
            outBoundAttachments = attInfo->pAttachments;
            outBoundAttachmentCount = attInfo->attachmentCount;
            return true;
        }
    }
    return false;
}

bool FindVirtualRenderingTarget(const VkRenderingInfo* pInfo, VirtualExtentEntry& outVirt);
void BeginVirtualPassOnCmdBuf(CommandBufferState* cmdState,
                              const VirtualExtentEntry& virt,
                              bool usesDisplaySpace,
                              bool allowInlineCmds);

void HandleBeginRenderPass2Common(CommandBufferState* cmdState,
                                  VkCommandBuffer commandBuffer,
                                  const VkRenderPassBeginInfo* pRenderPassBegin,
                                  const VkSubpassBeginInfo* pSubpassBeginInfo,
                                  PFN_vkCmdBeginRenderPass2 fn) {
    VirtualExtentEntry virt{};
    uint64_t virtualAttMask = 0u;
    bool fromImageless = false;
    const VkImageView* boundAtts = nullptr;
    uint32_t boundAttCount = 0u;
    if (FindVirtualRenderPassTarget(
            pRenderPassBegin, virt, virtualAttMask, fromImageless, boundAtts, boundAttCount)) {
        bool usesDisplay = false;
        VkRenderPassBeginInfo patched = *pRenderPassBegin;
        if (fromImageless && virtualAttMask != 0u) {
            VkFramebuffer shadowFb = VK_NULL_HANDLE;
            if (DispatchTable::Instance().GetOrCreateImagelessShadowFramebuffer(
                    *cmdState->device,
                    pRenderPassBegin->framebuffer,
                    virt.renderExtent,
                    virtualAttMask,
                    boundAtts,
                    boundAttCount,
                    shadowFb)) {
                patched.framebuffer = shadowFb;
            }
        }
        patched.renderArea = RemapRenderArea(pRenderPassBegin->renderArea,
                                             virt.renderExtent,
                                             virt.displayExtent,
                                             virt.createdInDisplaySpace,
                                             usesDisplay);
        if (IsDiagLogEnabled()) {
            static std::atomic<bool> sLogged{false};
            if (!sLogged.exchange(true, std::memory_order_relaxed)) {
                LogInfo("FSR swapchain write path: vkCmdBeginRenderPass2 (inArea=%d,%d %ux%u -> %d,%d %ux%u, display=%ux%u, render=%ux%u, imageless=%d, usesDisplay=%d)",
                        pRenderPassBegin->renderArea.offset.x,
                        pRenderPassBegin->renderArea.offset.y,
                        pRenderPassBegin->renderArea.extent.width,
                        pRenderPassBegin->renderArea.extent.height,
                        patched.renderArea.offset.x,
                        patched.renderArea.offset.y,
                        patched.renderArea.extent.width,
                        patched.renderArea.extent.height,
                        virt.displayExtent.width,
                        virt.displayExtent.height,
                        virt.renderExtent.width,
                        virt.renderExtent.height,
                        fromImageless ? 1 : 0,
                        usesDisplay ? 1 : 0);
            }
        }
        fn(commandBuffer, &patched, pSubpassBeginInfo);
        const bool inlineOk =
            (!pSubpassBeginInfo || pSubpassBeginInfo->contents == VK_SUBPASS_CONTENTS_INLINE);
        BeginVirtualPassOnCmdBuf(cmdState, virt, usesDisplay, inlineOk);
        return;
    }
    fn(commandBuffer, pRenderPassBegin, pSubpassBeginInfo);
}

void HandleNextSubpassCommon(CommandBufferState* cmdState, bool inlineOk) {
    if (inlineOk && cmdState->inVirtualPass && cmdState->passUsesDisplaySpace &&
        !cmdState->viewportsRemapped && !cmdState->scissorsRemapped) {
        VirtualExtentEntry virt{};
        virt.renderExtent = cmdState->renderExtent;
        virt.displayExtent = cmdState->displayExtent;
        BeginVirtualPassOnCmdBuf(cmdState, virt, true, true);
    }
}

void HandleBeginRenderingCommon(CommandBufferState* cmdState,
                                VkCommandBuffer commandBuffer,
                                const VkRenderingInfo* pRenderingInfo,
                                PFN_vkCmdBeginRendering fn) {
    VirtualExtentEntry virt{};
    if (FindVirtualRenderingTarget(pRenderingInfo, virt)) {
        bool usesDisplay = false;
        VkRenderingInfo patched = *pRenderingInfo;
        patched.renderArea = RemapRenderArea(pRenderingInfo->renderArea,
                                             virt.renderExtent,
                                             virt.displayExtent,
                                             virt.createdInDisplaySpace,
                                             usesDisplay);
        if (IsDiagLogEnabled()) {
            static std::atomic<bool> sLogged{false};
            if (!sLogged.exchange(true, std::memory_order_relaxed)) {
                LogInfo("FSR swapchain write path: vkCmdBeginRendering (inArea=%d,%d %ux%u -> %d,%d %ux%u, display=%ux%u, render=%ux%u, colorAtts=%u, hasDepth=%d, usesDisplay=%d)",
                        pRenderingInfo->renderArea.offset.x,
                        pRenderingInfo->renderArea.offset.y,
                        pRenderingInfo->renderArea.extent.width,
                        pRenderingInfo->renderArea.extent.height,
                        patched.renderArea.offset.x,
                        patched.renderArea.offset.y,
                        patched.renderArea.extent.width,
                        patched.renderArea.extent.height,
                        virt.displayExtent.width,
                        virt.displayExtent.height,
                        virt.renderExtent.width,
                        virt.renderExtent.height,
                        pRenderingInfo->colorAttachmentCount,
                        pRenderingInfo->pDepthAttachment != nullptr ? 1 : 0,
                        usesDisplay ? 1 : 0);
            }
        }
        fn(commandBuffer, &patched);
        bool inlineOk =
            (pRenderingInfo->flags & VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT) == 0;
#ifdef VK_RENDERING_CONTENTS_INLINE_BIT_KHR
        inlineOk = inlineOk || ((pRenderingInfo->flags & VK_RENDERING_CONTENTS_INLINE_BIT_KHR) != 0);
#elif defined(VK_RENDERING_CONTENTS_INLINE_BIT_EXT)
        inlineOk = inlineOk || ((pRenderingInfo->flags & VK_RENDERING_CONTENTS_INLINE_BIT_EXT) != 0);
#endif
        BeginVirtualPassOnCmdBuf(cmdState, virt, usesDisplay, inlineOk);
        return;
    }
    fn(commandBuffer, pRenderingInfo);
}

void HandleSetViewportWithCountCommon(CommandBufferState* cmdState,
                                      VkCommandBuffer commandBuffer,
                                      uint32_t viewportCount,
                                      const VkViewport* pViewports,
                                      PFN_vkCmdSetViewportWithCount fn) {
    if (!DispatchTable::Instance().HasActiveUpscalingSwapchains() || viewportCount == 0 ||
        !pViewports) {
        fn(commandBuffer, viewportCount, pViewports);
        return;
    }
    cmdState->dynamicStateDirty = true;
    cmdState->viewportValidMask = 0u;
    cmdState->viewportSlotBound = 0u;
    cmdState->hasViewportWithCount = true;
    cmdState->viewportWithCountNum = viewportCount;
    if (viewportCount <= CommandBufferState::kMaxTrackedDynamicSlots) {
        std::memcpy(cmdState->lastViewportsWithCount.data(),
                    pViewports,
                    viewportCount * sizeof(VkViewport));
        cmdState->lastViewportsWithCountOverflow.clear();
    } else {
        cmdState->lastViewportsWithCountOverflow.assign(pViewports, pViewports + viewportCount);
    }
    if (cmdState->inVirtualPass && cmdState->passUsesDisplaySpace) {
        SmallScratchBuffer<VkViewport, 8> remapped(viewportCount);
        bool anyChanged = false;
        for (uint32_t i = 0; i < viewportCount; ++i) {
            bool ch = false;
            remapped.ptr[i] = RemapViewport(
                pViewports[i], cmdState->renderExtent, cmdState->displayExtent, true, ch);
            anyChanged = anyChanged || ch;
        }
        if (anyChanged) {
            cmdState->viewportsRemapped = true;
            fn(commandBuffer, viewportCount, remapped.ptr);
            return;
        }
    }
    cmdState->viewportsRemapped = false;
    fn(commandBuffer, viewportCount, pViewports);
}

void HandleSetScissorWithCountCommon(CommandBufferState* cmdState,
                                     VkCommandBuffer commandBuffer,
                                     uint32_t scissorCount,
                                     const VkRect2D* pScissors,
                                     PFN_vkCmdSetScissorWithCount fn) {
    if (!DispatchTable::Instance().HasActiveUpscalingSwapchains() || scissorCount == 0 ||
        !pScissors) {
        fn(commandBuffer, scissorCount, pScissors);
        return;
    }
    cmdState->dynamicStateDirty = true;
    cmdState->scissorValidMask = 0u;
    cmdState->scissorSlotBound = 0u;
    cmdState->hasScissorWithCount = true;
    cmdState->scissorWithCountNum = scissorCount;
    if (scissorCount <= CommandBufferState::kMaxTrackedDynamicSlots) {
        std::memcpy(cmdState->lastScissorsWithCount.data(),
                    pScissors,
                    scissorCount * sizeof(VkRect2D));
        cmdState->lastScissorsWithCountOverflow.clear();
    } else {
        cmdState->lastScissorsWithCountOverflow.assign(pScissors, pScissors + scissorCount);
    }
    if (cmdState->inVirtualPass && cmdState->passUsesDisplaySpace) {
        SmallScratchBuffer<VkRect2D, 8> remapped(scissorCount);
        bool anyChanged = false;
        for (uint32_t i = 0; i < scissorCount; ++i) {
            bool ch = false;
            remapped.ptr[i] = RemapScissor(
                pScissors[i], cmdState->renderExtent, cmdState->displayExtent, true, ch);
            anyChanged = anyChanged || ch;
        }
        if (anyChanged) {
            cmdState->scissorsRemapped = true;
            fn(commandBuffer, scissorCount, remapped.ptr);
            return;
        }
    }
    cmdState->scissorsRemapped = false;
    fn(commandBuffer, scissorCount, pScissors);
}

bool FindVirtualRenderingTarget(const VkRenderingInfo* pInfo, VirtualExtentEntry& outVirt) {
    if (!pInfo || !DispatchTable::Instance().HasActiveUpscalingSwapchains()) {
        return false;
    }
    if (pInfo->pColorAttachments != nullptr) {
        for (uint32_t i = 0; i < pInfo->colorAttachmentCount; ++i) {
            const auto& att = pInfo->pColorAttachments[i];
            if (DispatchTable::Instance().FindVirtualImageView(att.imageView, outVirt) ||
                DispatchTable::Instance().FindVirtualImageView(att.resolveImageView, outVirt)) {
                return true;
            }
        }
    }
    return false;
}

void BeginVirtualPassOnCmdBuf(CommandBufferState* cmdState,
                              const VirtualExtentEntry& virt,
                              bool usesDisplaySpace,
                              bool allowInlineCmds) {
    if (!cmdState || !cmdState->device) {
        return;
    }
    const DeviceState& dev = *cmdState->device;
    cmdState->dynamicStateDirty = true;
    cmdState->inVirtualPass = true;
    cmdState->passUsesDisplaySpace = usesDisplaySpace;
    cmdState->renderExtent = virt.renderExtent;
    cmdState->displayExtent = virt.displayExtent;
    cmdState->viewportsRemapped = false;
    cmdState->scissorsRemapped = false;

    if (allowInlineCmds && cmdState->viewportValidMask != 0 && dev.cmdSetViewport) {
        const size_t n = std::min<size_t>(cmdState->viewportSlotBound, CommandBufferState::kMaxTrackedDynamicSlots);
        size_t i = 0;
        while (i < n) {
            if ((cmdState->viewportValidMask & (1u << i)) == 0u) {
                ++i;
                continue;
            }
            const size_t runStart = i;
            while (i < n && (cmdState->viewportValidMask & (1u << i)) != 0u) {
                ++i;
            }
            const size_t runLen = i - runStart;
            SmallScratchBuffer<VkViewport, 8> remapped(runLen);
            bool anyChanged = false;
            for (size_t k = 0; k < runLen; ++k) {
                bool ch = false;
                remapped.ptr[k] = RemapViewport(cmdState->lastViewports[runStart + k],
                                                virt.renderExtent,
                                                virt.displayExtent,
                                                usesDisplaySpace,
                                                ch);
                anyChanged = anyChanged || ch;
            }
            if (anyChanged) {
                dev.cmdSetViewport(cmdState->cmdBuf,
                                   static_cast<uint32_t>(runStart),
                                   static_cast<uint32_t>(runLen),
                                   remapped.ptr);
                cmdState->viewportsRemapped = true;
            }
        }
    }
    if (allowInlineCmds && cmdState->hasViewportWithCount && cmdState->viewportWithCountNum > 0u) {
        auto fnSetVp = dev.cmdSetViewportWithCount ? dev.cmdSetViewportWithCount
                                                   : dev.cmdSetViewportWithCountEXT;
        if (fnSetVp) {
            const uint32_t cnt = cmdState->viewportWithCountNum;
            const VkViewport* srcPtr = (cnt <= CommandBufferState::kMaxTrackedDynamicSlots)
                                           ? cmdState->lastViewportsWithCount.data()
                                           : cmdState->lastViewportsWithCountOverflow.data();
            SmallScratchBuffer<VkViewport, 8> remapped(cnt);
            bool anyChanged = false;
            for (uint32_t i = 0; i < cnt; ++i) {
                bool ch = false;
                remapped.ptr[i] = RemapViewport(
                    srcPtr[i], virt.renderExtent, virt.displayExtent, usesDisplaySpace, ch);
                anyChanged = anyChanged || ch;
            }
            if (anyChanged) {
                fnSetVp(cmdState->cmdBuf, cnt, remapped.ptr);
                cmdState->viewportsRemapped = true;
            }
        }
    }
    if (allowInlineCmds && cmdState->scissorValidMask != 0 && dev.cmdSetScissor) {
        const size_t n = std::min<size_t>(cmdState->scissorSlotBound, CommandBufferState::kMaxTrackedDynamicSlots);
        size_t i = 0;
        while (i < n) {
            if ((cmdState->scissorValidMask & (1u << i)) == 0u) {
                ++i;
                continue;
            }
            const size_t runStart = i;
            while (i < n && (cmdState->scissorValidMask & (1u << i)) != 0u) {
                ++i;
            }
            const size_t runLen = i - runStart;
            SmallScratchBuffer<VkRect2D, 8> remapped(runLen);
            bool anyChanged = false;
            for (size_t k = 0; k < runLen; ++k) {
                bool ch = false;
                remapped.ptr[k] = RemapScissor(cmdState->lastScissors[runStart + k],
                                               virt.renderExtent,
                                               virt.displayExtent,
                                               usesDisplaySpace,
                                               ch);
                anyChanged = anyChanged || ch;
            }
            if (anyChanged) {
                dev.cmdSetScissor(cmdState->cmdBuf,
                                  static_cast<uint32_t>(runStart),
                                  static_cast<uint32_t>(runLen),
                                  remapped.ptr);
                cmdState->scissorsRemapped = true;
            }
        }
    }
    if (allowInlineCmds && cmdState->hasScissorWithCount && cmdState->scissorWithCountNum > 0u) {
        auto fnSetSc = dev.cmdSetScissorWithCount ? dev.cmdSetScissorWithCount
                                                  : dev.cmdSetScissorWithCountEXT;
        if (fnSetSc) {
            const uint32_t cnt = cmdState->scissorWithCountNum;
            const VkRect2D* srcPtr = (cnt <= CommandBufferState::kMaxTrackedDynamicSlots)
                                         ? cmdState->lastScissorsWithCount.data()
                                         : cmdState->lastScissorsWithCountOverflow.data();
            SmallScratchBuffer<VkRect2D, 8> remapped(cnt);
            bool anyChanged = false;
            for (uint32_t i = 0; i < cnt; ++i) {
                bool ch = false;
                remapped.ptr[i] = RemapScissor(
                    srcPtr[i], virt.renderExtent, virt.displayExtent, usesDisplaySpace, ch);
                anyChanged = anyChanged || ch;
            }
            if (anyChanged) {
                fnSetSc(cmdState->cmdBuf, cnt, remapped.ptr);
                cmdState->scissorsRemapped = true;
            }
        }
    }
}

void EndVirtualPassOnCmdBuf(CommandBufferState* cmdState) {
    if (!cmdState || !cmdState->device) {
        return;
    }
    const DeviceState& dev = *cmdState->device;
    if (!cmdState->inVirtualPass) {
        return;
    }
    cmdState->inVirtualPass = false;
    cmdState->passUsesDisplaySpace = false;

    if (cmdState->viewportsRemapped) {
        if (cmdState->viewportValidMask != 0 && dev.cmdSetViewport) {
            const size_t n = std::min<size_t>(cmdState->viewportSlotBound, CommandBufferState::kMaxTrackedDynamicSlots);
            size_t i = 0;
            while (i < n) {
                if ((cmdState->viewportValidMask & (1u << i)) == 0u) {
                    ++i;
                    continue;
                }
                const size_t runStart = i;
                while (i < n && (cmdState->viewportValidMask & (1u << i)) != 0u) {
                    ++i;
                }
                dev.cmdSetViewport(cmdState->cmdBuf,
                                   static_cast<uint32_t>(runStart),
                                   static_cast<uint32_t>(i - runStart),
                                   cmdState->lastViewports.data() + runStart);
            }
        }
        if (cmdState->hasViewportWithCount && cmdState->viewportWithCountNum > 0u) {
            auto fnSetVp = dev.cmdSetViewportWithCount ? dev.cmdSetViewportWithCount
                                                       : dev.cmdSetViewportWithCountEXT;
            if (fnSetVp) {
                const uint32_t cnt = cmdState->viewportWithCountNum;
                const VkViewport* srcPtr = (cnt <= CommandBufferState::kMaxTrackedDynamicSlots)
                                               ? cmdState->lastViewportsWithCount.data()
                                               : cmdState->lastViewportsWithCountOverflow.data();
                fnSetVp(cmdState->cmdBuf, cnt, srcPtr);
            }
        }
        cmdState->viewportsRemapped = false;
    }
    if (cmdState->scissorsRemapped) {
        if (cmdState->scissorValidMask != 0 && dev.cmdSetScissor) {
            const size_t n = std::min<size_t>(cmdState->scissorSlotBound, CommandBufferState::kMaxTrackedDynamicSlots);
            size_t i = 0;
            while (i < n) {
                if ((cmdState->scissorValidMask & (1u << i)) == 0u) {
                    ++i;
                    continue;
                }
                const size_t runStart = i;
                while (i < n && (cmdState->scissorValidMask & (1u << i)) != 0u) {
                    ++i;
                }
                dev.cmdSetScissor(cmdState->cmdBuf,
                                  static_cast<uint32_t>(runStart),
                                  static_cast<uint32_t>(i - runStart),
                                  cmdState->lastScissors.data() + runStart);
            }
        }
        if (cmdState->hasScissorWithCount && cmdState->scissorWithCountNum > 0u) {
            auto fnSetSc = dev.cmdSetScissorWithCount ? dev.cmdSetScissorWithCount
                                                      : dev.cmdSetScissorWithCountEXT;
            if (fnSetSc) {
                const uint32_t cnt = cmdState->scissorWithCountNum;
                const VkRect2D* srcPtr = (cnt <= CommandBufferState::kMaxTrackedDynamicSlots)
                                             ? cmdState->lastScissorsWithCount.data()
                                             : cmdState->lastScissorsWithCountOverflow.data();
                fnSetSc(cmdState->cmdBuf, cnt, srcPtr);
            }
        }
        cmdState->scissorsRemapped = false;
    }
}


}  // namespace

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkCreateImageView(
    VkDevice device,
    const VkImageViewCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkImageView* pView) {
    auto* dev = DispatchTable::Instance().GetDeviceRaw(device);
    if (!dev || !dev->createImageView) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    const VkResult res = dev->createImageView(device, pCreateInfo, pAllocator, pView);
    if (res == VK_SUCCESS && pCreateInfo && pView && *pView != VK_NULL_HANDLE &&
        DispatchTable::Instance().HasActiveUpscalingSwapchains()) {
        VirtualExtentEntry virt{};
        if (DispatchTable::Instance().FindVirtualImage(pCreateInfo->image, virt)) {
            DispatchTable::Instance().RegisterVirtualImageView(
                *pView,
                device,
                pCreateInfo->image,
                virt.renderExtent,
                virt.displayExtent,
                virt.createdInDisplaySpace);
        }
    }
    return res;
}

VKAPI_ATTR void VKAPI_CALL Hook_vkDestroyImageView(
    VkDevice device,
    VkImageView imageView,
    const VkAllocationCallbacks* pAllocator) {
    if (imageView != VK_NULL_HANDLE) {
        DispatchTable::Instance().UnregisterVirtualImageView(imageView);
    }
    auto* dev = DispatchTable::Instance().GetDeviceRaw(device);
    if (dev && dev->destroyImageView) {
        dev->destroyImageView(device, imageView, pAllocator);
    }
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkCreateFramebuffer(
    VkDevice device,
    const VkFramebufferCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkFramebuffer* pFramebuffer) {
    auto* dev = DispatchTable::Instance().GetDeviceRaw(device);
    if (!dev || !dev->createFramebuffer) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    bool hasVirtualAttachment = false;
    bool clampedToRender = false;
    VirtualExtentEntry virt{};
    std::vector<VkImageView> virtualAttViews;
    const VkFramebufferCreateInfo* createInfoToUse = pCreateInfo;
    VkFramebufferCreateInfo patched{};

    if (pCreateInfo != nullptr &&
        (pCreateInfo->flags & VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT) == 0 &&
        pCreateInfo->pAttachments != nullptr &&
        DispatchTable::Instance().HasActiveUpscalingSwapchains()) {
        for (uint32_t i = 0; i < pCreateInfo->attachmentCount; ++i) {
            VirtualExtentEntry candidate{};
            if (DispatchTable::Instance().FindVirtualImageView(
                    pCreateInfo->pAttachments[i], candidate)) {
                if (!hasVirtualAttachment) {
                    virt = candidate;
                    hasVirtualAttachment = true;
                }
                virtualAttViews.push_back(pCreateInfo->pAttachments[i]);
            }
        }
        if (hasVirtualAttachment &&
            (pCreateInfo->width > virt.renderExtent.width ||
             pCreateInfo->height > virt.renderExtent.height)) {
            patched = *pCreateInfo;
            patched.width = std::min(patched.width, virt.renderExtent.width);
            patched.height = std::min(patched.height, virt.renderExtent.height);
            createInfoToUse = &patched;
            clampedToRender = true;
        }
    }

    const VkResult res = dev->createFramebuffer(device, createInfoToUse, pAllocator, pFramebuffer);
    if (res == VK_SUCCESS && pCreateInfo && pFramebuffer && *pFramebuffer != VK_NULL_HANDLE) {
        if ((pCreateInfo->flags & VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT) != 0) {
            const auto* attCreate = static_cast<const VkFramebufferAttachmentsCreateInfo*>(
                FindPNextStruct(pCreateInfo->pNext,
                                VK_STRUCTURE_TYPE_FRAMEBUFFER_ATTACHMENTS_CREATE_INFO));
            DispatchTable::Instance().RegisterImagelessFramebuffer(
                *pFramebuffer, device, *pCreateInfo, attCreate);
        } else if (hasVirtualAttachment) {
            DispatchTable::Instance().RegisterVirtualFramebuffer(
                *pFramebuffer,
                device,
                virt.renderExtent,
                virt.displayExtent,
                std::move(virtualAttViews),
                clampedToRender || virt.createdInDisplaySpace);
        }
    }
    return res;
}

VKAPI_ATTR void VKAPI_CALL Hook_vkDestroyFramebuffer(
    VkDevice device,
    VkFramebuffer framebuffer,
    const VkAllocationCallbacks* pAllocator) {
    std::vector<VkFramebuffer> shadowFbs;
    if (framebuffer != VK_NULL_HANDLE) {
        DispatchTable::Instance().UnregisterVirtualFramebuffer(framebuffer);
        DispatchTable::Instance().UnregisterImagelessFramebuffer(framebuffer, shadowFbs);
    }
    auto* dev = DispatchTable::Instance().GetDeviceRaw(device);
    if (dev && dev->destroyFramebuffer) {
        for (VkFramebuffer sfb : shadowFbs) {
            dev->destroyFramebuffer(device, sfb, nullptr);
        }
        dev->destroyFramebuffer(device, framebuffer, pAllocator);
    }
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkCreateCommandPool(
    VkDevice device,
    const VkCommandPoolCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkCommandPool* pCommandPool) {
    auto dev = DispatchTable::Instance().GetDevice(device);
    if (!dev || !dev->createCommandPool || !pCreateInfo || !pCommandPool) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    const VkResult res = dev->createCommandPool(device, pCreateInfo, pAllocator, pCommandPool);
    if (res == VK_SUCCESS && *pCommandPool != VK_NULL_HANDLE) {
        bool supportsGraphics = true;
        if (dev->physicalDevice &&
            pCreateInfo->queueFamilyIndex < dev->physicalDevice->queueFamilies.size()) {
            supportsGraphics =
                (dev->physicalDevice->queueFamilies[pCreateInfo->queueFamilyIndex].queueFlags &
                 VK_QUEUE_GRAPHICS_BIT) != 0;
        }
        DispatchTable::Instance().RegisterCommandPoolQueueFamily(
            device, *pCommandPool, supportsGraphics);
    }
    return res;
}

VKAPI_ATTR void VKAPI_CALL Hook_vkDestroyCommandPool(
    VkDevice device,
    VkCommandPool commandPool,
    const VkAllocationCallbacks* pAllocator) {
    if (commandPool != VK_NULL_HANDLE) {
        DispatchTable::Instance().RemoveCommandPoolBuffers(commandPool);
    }
    auto dev = DispatchTable::Instance().GetDevice(device);
    if (dev && dev->destroyCommandPool) {
        dev->destroyCommandPool(device, commandPool, pAllocator);
    }
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkResetCommandPool(
    VkDevice device,
    VkCommandPool commandPool,
    VkCommandPoolResetFlags flags) {
    auto* dev = DispatchTable::Instance().GetDeviceRaw(device);
    if (!dev || !dev->resetCommandPool) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    const VkResult res = dev->resetCommandPool(device, commandPool, flags);
    if (res == VK_SUCCESS) {
        DispatchTable::Instance().ResetCommandPoolBuffers(commandPool);
    }
    return res;
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkAllocateCommandBuffers(
    VkDevice device,
    const VkCommandBufferAllocateInfo* pAllocateInfo,
    VkCommandBuffer* pCommandBuffers) {
    auto dev = DispatchTable::Instance().GetDevice(device);
    if (!dev || !dev->allocateCommandBuffers) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    const VkResult res = dev->allocateCommandBuffers(device, pAllocateInfo, pCommandBuffers);
    if (res == VK_SUCCESS && pAllocateInfo && pCommandBuffers) {
        const bool isSecondary = (pAllocateInfo->level == VK_COMMAND_BUFFER_LEVEL_SECONDARY);
        DispatchTable::Instance().AddCommandBuffers(
            dev,
            pAllocateInfo->commandPool,
            pAllocateInfo->commandBufferCount,
            pCommandBuffers,
            isSecondary);
    }
    return res;
}

VKAPI_ATTR void VKAPI_CALL Hook_vkFreeCommandBuffers(
    VkDevice device,
    VkCommandPool commandPool,
    uint32_t commandBufferCount,
    const VkCommandBuffer* pCommandBuffers) {
    DispatchTable::Instance().RemoveCommandBuffers(commandBufferCount, pCommandBuffers);
    auto* dev = DispatchTable::Instance().GetDeviceRaw(device);
    if (dev && dev->freeCommandBuffers) {
        dev->freeCommandBuffers(device, commandPool, commandBufferCount, pCommandBuffers);
    }
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkBeginCommandBuffer(
    VkCommandBuffer commandBuffer,
    const VkCommandBufferBeginInfo* pBeginInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->beginCommandBuffer) {
            return fb->beginCommandBuffer(commandBuffer, pBeginInfo);
        }
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    if (!cmdState->device->beginCommandBuffer) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    cmdState->ResetDynamicState();
    if (cmdState->isSecondary && pBeginInfo != nullptr &&
        (pBeginInfo->flags & VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT) != 0 &&
        pBeginInfo->pInheritanceInfo != nullptr &&
        pBeginInfo->pInheritanceInfo->framebuffer != VK_NULL_HANDLE) {
        VirtualExtentEntry virt{};
        if (DispatchTable::Instance().FindVirtualFramebuffer(
                pBeginInfo->pInheritanceInfo->framebuffer, virt)) {
            cmdState->dynamicStateDirty = true;
            cmdState->inVirtualPass = true;
            cmdState->passUsesDisplaySpace = virt.createdInDisplaySpace;
            cmdState->renderExtent = virt.renderExtent;
            cmdState->displayExtent = virt.displayExtent;
        }
    }
    return cmdState->device->beginCommandBuffer(commandBuffer, pBeginInfo);
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkResetCommandBuffer(
    VkCommandBuffer commandBuffer,
    VkCommandBufferResetFlags flags) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->resetCommandBuffer) {
            return fb->resetCommandBuffer(commandBuffer, flags);
        }
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    if (!cmdState->device->resetCommandBuffer) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    cmdState->ResetDynamicState();
    return cmdState->device->resetCommandBuffer(commandBuffer, flags);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdBeginRenderPass(
    VkCommandBuffer commandBuffer,
    const VkRenderPassBeginInfo* pRenderPassBegin,
    VkSubpassContents contents) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdBeginRenderPass) {
            fb->cmdBeginRenderPass(commandBuffer, pRenderPassBegin, contents);
        }
        return;
    }
    if (!cmdState->device->cmdBeginRenderPass) {
        return;
    }
    VirtualExtentEntry virt{};
    uint64_t virtualAttMask = 0u;
    bool fromImageless = false;
    const VkImageView* boundAtts = nullptr;
    uint32_t boundAttCount = 0u;
    if (FindVirtualRenderPassTarget(
            pRenderPassBegin, virt, virtualAttMask, fromImageless, boundAtts, boundAttCount)) {
        bool usesDisplay = false;
        VkRenderPassBeginInfo patched = *pRenderPassBegin;
        if (fromImageless && virtualAttMask != 0u) {
            VkFramebuffer shadowFb = VK_NULL_HANDLE;
            if (DispatchTable::Instance().GetOrCreateImagelessShadowFramebuffer(
                    *cmdState->device,
                    pRenderPassBegin->framebuffer,
                    virt.renderExtent,
                    virtualAttMask,
                    boundAtts,
                    boundAttCount,
                    shadowFb)) {
                patched.framebuffer = shadowFb;
            }
        }
        patched.renderArea = RemapRenderArea(pRenderPassBegin->renderArea,
                                             virt.renderExtent,
                                             virt.displayExtent,
                                             virt.createdInDisplaySpace,
                                             usesDisplay);
        if (IsDiagLogEnabled()) {
            static std::atomic<bool> sLogged{false};
            if (!sLogged.exchange(true, std::memory_order_relaxed)) {
                LogInfo("FSR swapchain write path: vkCmdBeginRenderPass (inArea=%d,%d %ux%u -> %d,%d %ux%u, display=%ux%u, render=%ux%u, imageless=%d, usesDisplay=%d)",
                        pRenderPassBegin->renderArea.offset.x,
                        pRenderPassBegin->renderArea.offset.y,
                        pRenderPassBegin->renderArea.extent.width,
                        pRenderPassBegin->renderArea.extent.height,
                        patched.renderArea.offset.x,
                        patched.renderArea.offset.y,
                        patched.renderArea.extent.width,
                        patched.renderArea.extent.height,
                        virt.displayExtent.width,
                        virt.displayExtent.height,
                        virt.renderExtent.width,
                        virt.renderExtent.height,
                        fromImageless ? 1 : 0,
                        usesDisplay ? 1 : 0);
            }
        }
        cmdState->device->cmdBeginRenderPass(commandBuffer, &patched, contents);
        BeginVirtualPassOnCmdBuf(cmdState, virt, usesDisplay, contents == VK_SUBPASS_CONTENTS_INLINE);
        return;
    }
    cmdState->device->cmdBeginRenderPass(commandBuffer, pRenderPassBegin, contents);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdBeginRenderPass2(
    VkCommandBuffer commandBuffer,
    const VkRenderPassBeginInfo* pRenderPassBegin,
    const VkSubpassBeginInfo* pSubpassBeginInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdBeginRenderPass2) {
            fb->cmdBeginRenderPass2(commandBuffer, pRenderPassBegin, pSubpassBeginInfo);
        }
        return;
    }
    if (!cmdState->device->cmdBeginRenderPass2) {
        return;
    }
    HandleBeginRenderPass2Common(
        cmdState, commandBuffer, pRenderPassBegin, pSubpassBeginInfo,
        cmdState->device->cmdBeginRenderPass2);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdBeginRenderPass2KHR(
    VkCommandBuffer commandBuffer,
    const VkRenderPassBeginInfo* pRenderPassBegin,
    const VkSubpassBeginInfo* pSubpassBeginInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw()) {
            auto fn = fb->cmdBeginRenderPass2KHR ? fb->cmdBeginRenderPass2KHR
                                                 : fb->cmdBeginRenderPass2;
            if (fn) {
                fn(commandBuffer, pRenderPassBegin, pSubpassBeginInfo);
            }
        }
        return;
    }
    auto fn = cmdState->device->cmdBeginRenderPass2KHR ? cmdState->device->cmdBeginRenderPass2KHR
                                                       : cmdState->device->cmdBeginRenderPass2;
    if (!fn) {
        return;
    }
    HandleBeginRenderPass2Common(cmdState, commandBuffer, pRenderPassBegin, pSubpassBeginInfo, fn);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdEndRenderPass(VkCommandBuffer commandBuffer) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdEndRenderPass) {
            fb->cmdEndRenderPass(commandBuffer);
        }
        return;
    }
    if (!cmdState->device->cmdEndRenderPass) {
        return;
    }
    cmdState->device->cmdEndRenderPass(commandBuffer);
    EndVirtualPassOnCmdBuf(cmdState);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdEndRenderPass2(
    VkCommandBuffer commandBuffer,
    const VkSubpassEndInfo* pSubpassEndInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdEndRenderPass2) {
            fb->cmdEndRenderPass2(commandBuffer, pSubpassEndInfo);
        }
        return;
    }
    if (!cmdState->device->cmdEndRenderPass2) {
        return;
    }
    cmdState->device->cmdEndRenderPass2(commandBuffer, pSubpassEndInfo);
    EndVirtualPassOnCmdBuf(cmdState);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdEndRenderPass2KHR(
    VkCommandBuffer commandBuffer,
    const VkSubpassEndInfo* pSubpassEndInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw()) {
            auto fn = fb->cmdEndRenderPass2KHR ? fb->cmdEndRenderPass2KHR
                                               : fb->cmdEndRenderPass2;
            if (fn) {
                fn(commandBuffer, pSubpassEndInfo);
            }
        }
        return;
    }
    auto fn = cmdState->device->cmdEndRenderPass2KHR ? cmdState->device->cmdEndRenderPass2KHR
                                                     : cmdState->device->cmdEndRenderPass2;
    if (!fn) {
        return;
    }
    fn(commandBuffer, pSubpassEndInfo);
    EndVirtualPassOnCmdBuf(cmdState);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdNextSubpass(
    VkCommandBuffer commandBuffer,
    VkSubpassContents contents) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdNextSubpass) {
            fb->cmdNextSubpass(commandBuffer, contents);
        }
        return;
    }
    if (!cmdState->device->cmdNextSubpass) {
        return;
    }
    cmdState->device->cmdNextSubpass(commandBuffer, contents);
    HandleNextSubpassCommon(cmdState, contents == VK_SUBPASS_CONTENTS_INLINE);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdNextSubpass2(
    VkCommandBuffer commandBuffer,
    const VkSubpassBeginInfo* pSubpassBeginInfo,
    const VkSubpassEndInfo* pSubpassEndInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdNextSubpass2) {
            fb->cmdNextSubpass2(commandBuffer, pSubpassBeginInfo, pSubpassEndInfo);
        }
        return;
    }
    if (!cmdState->device->cmdNextSubpass2) {
        return;
    }
    cmdState->device->cmdNextSubpass2(commandBuffer, pSubpassBeginInfo, pSubpassEndInfo);
    const bool inlineOk =
        (!pSubpassBeginInfo || pSubpassBeginInfo->contents == VK_SUBPASS_CONTENTS_INLINE);
    HandleNextSubpassCommon(cmdState, inlineOk);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdNextSubpass2KHR(
    VkCommandBuffer commandBuffer,
    const VkSubpassBeginInfo* pSubpassBeginInfo,
    const VkSubpassEndInfo* pSubpassEndInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw()) {
            auto fn = fb->cmdNextSubpass2KHR ? fb->cmdNextSubpass2KHR
                                             : fb->cmdNextSubpass2;
            if (fn) {
                fn(commandBuffer, pSubpassBeginInfo, pSubpassEndInfo);
            }
        }
        return;
    }
    auto fn = cmdState->device->cmdNextSubpass2KHR ? cmdState->device->cmdNextSubpass2KHR
                                                   : cmdState->device->cmdNextSubpass2;
    if (!fn) {
        return;
    }
    fn(commandBuffer, pSubpassBeginInfo, pSubpassEndInfo);
    const bool inlineOk =
        (!pSubpassBeginInfo || pSubpassBeginInfo->contents == VK_SUBPASS_CONTENTS_INLINE);
    HandleNextSubpassCommon(cmdState, inlineOk);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdBeginRendering(
    VkCommandBuffer commandBuffer,
    const VkRenderingInfo* pRenderingInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdBeginRendering) {
            fb->cmdBeginRendering(commandBuffer, pRenderingInfo);
        }
        return;
    }
    if (!cmdState->device->cmdBeginRendering) {
        return;
    }
    HandleBeginRenderingCommon(
        cmdState, commandBuffer, pRenderingInfo, cmdState->device->cmdBeginRendering);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdBeginRenderingKHR(
    VkCommandBuffer commandBuffer,
    const VkRenderingInfo* pRenderingInfo) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw()) {
            auto fn = fb->cmdBeginRenderingKHR ? fb->cmdBeginRenderingKHR
                                               : fb->cmdBeginRendering;
            if (fn) {
                fn(commandBuffer, pRenderingInfo);
            }
        }
        return;
    }
    auto fn = cmdState->device->cmdBeginRenderingKHR ? cmdState->device->cmdBeginRenderingKHR
                                                     : cmdState->device->cmdBeginRendering;
    if (!fn) {
        return;
    }
    HandleBeginRenderingCommon(cmdState, commandBuffer, pRenderingInfo, fn);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdEndRendering(VkCommandBuffer commandBuffer) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdEndRendering) {
            fb->cmdEndRendering(commandBuffer);
        }
        return;
    }
    if (!cmdState->device->cmdEndRendering) {
        return;
    }
    cmdState->device->cmdEndRendering(commandBuffer);
    EndVirtualPassOnCmdBuf(cmdState);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdEndRenderingKHR(VkCommandBuffer commandBuffer) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw()) {
            auto fn = fb->cmdEndRenderingKHR ? fb->cmdEndRenderingKHR
                                             : fb->cmdEndRendering;
            if (fn) {
                fn(commandBuffer);
            }
        }
        return;
    }
    auto fn = cmdState->device->cmdEndRenderingKHR ? cmdState->device->cmdEndRenderingKHR
                                                   : cmdState->device->cmdEndRendering;
    if (!fn) {
        return;
    }
    fn(commandBuffer);
    EndVirtualPassOnCmdBuf(cmdState);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdSetViewport(
    VkCommandBuffer commandBuffer,
    uint32_t firstViewport,
    uint32_t viewportCount,
    const VkViewport* pViewports) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdSetViewport) {
            fb->cmdSetViewport(commandBuffer, firstViewport, viewportCount, pViewports);
        }
        return;
    }
    if (!cmdState->device->cmdSetViewport) {
        return;
    }
    if (!DispatchTable::Instance().HasActiveUpscalingSwapchains() || viewportCount == 0 ||
        !pViewports) {
        cmdState->device->cmdSetViewport(commandBuffer, firstViewport, viewportCount, pViewports);
        return;
    }
    cmdState->dynamicStateDirty = true;
    cmdState->hasViewportWithCount = false;
    cmdState->viewportWithCountNum = 0u;
    cmdState->lastViewportsWithCountOverflow.clear();
    if (firstViewport < CommandBufferState::kMaxTrackedDynamicSlots) {
        const uint32_t avail = CommandBufferState::kMaxTrackedDynamicSlots - firstViewport;
        const uint32_t trackCount = std::min(viewportCount, avail);
        const uint32_t endSlot = firstViewport + trackCount;
        if (cmdState->viewportSlotBound < endSlot) {
            cmdState->viewportSlotBound = endSlot;
        }
        for (uint32_t i = 0; i < trackCount; ++i) {
            const uint32_t slot = firstViewport + i;
            cmdState->lastViewports[slot] = pViewports[i];
            cmdState->viewportValidMask =
                static_cast<uint16_t>(cmdState->viewportValidMask | (1u << slot));
        }
    }
    if (cmdState->inVirtualPass && cmdState->passUsesDisplaySpace) {
        SmallScratchBuffer<VkViewport, 8> remapped(viewportCount);
        bool anyChanged = false;
        for (uint32_t i = 0; i < viewportCount; ++i) {
            bool ch = false;
            remapped.ptr[i] = RemapViewport(
                pViewports[i], cmdState->renderExtent, cmdState->displayExtent, true, ch);
            anyChanged = anyChanged || ch;
        }
        if (anyChanged) {
            cmdState->viewportsRemapped = true;
            cmdState->device->cmdSetViewport(
                commandBuffer, firstViewport, viewportCount, remapped.ptr);
            return;
        }
    }
    cmdState->device->cmdSetViewport(commandBuffer, firstViewport, viewportCount, pViewports);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdSetViewportWithCount(
    VkCommandBuffer commandBuffer,
    uint32_t viewportCount,
    const VkViewport* pViewports) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdSetViewportWithCount) {
            fb->cmdSetViewportWithCount(commandBuffer, viewportCount, pViewports);
        }
        return;
    }
    if (!cmdState->device->cmdSetViewportWithCount) {
        return;
    }
    HandleSetViewportWithCountCommon(
        cmdState, commandBuffer, viewportCount, pViewports, cmdState->device->cmdSetViewportWithCount);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdSetViewportWithCountEXT(
    VkCommandBuffer commandBuffer,
    uint32_t viewportCount,
    const VkViewport* pViewports) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw()) {
            auto fn = fb->cmdSetViewportWithCountEXT ? fb->cmdSetViewportWithCountEXT
                                                     : fb->cmdSetViewportWithCount;
            if (fn) {
                fn(commandBuffer, viewportCount, pViewports);
            }
        }
        return;
    }
    auto fn = cmdState->device->cmdSetViewportWithCountEXT
                  ? cmdState->device->cmdSetViewportWithCountEXT
                  : cmdState->device->cmdSetViewportWithCount;
    if (!fn) {
        return;
    }
    HandleSetViewportWithCountCommon(cmdState, commandBuffer, viewportCount, pViewports, fn);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdSetScissor(
    VkCommandBuffer commandBuffer,
    uint32_t firstScissor,
    uint32_t scissorCount,
    const VkRect2D* pScissors) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdSetScissor) {
            fb->cmdSetScissor(commandBuffer, firstScissor, scissorCount, pScissors);
        }
        return;
    }
    if (!cmdState->device->cmdSetScissor) {
        return;
    }
    if (!DispatchTable::Instance().HasActiveUpscalingSwapchains() || scissorCount == 0 ||
        !pScissors) {
        cmdState->device->cmdSetScissor(commandBuffer, firstScissor, scissorCount, pScissors);
        return;
    }
    cmdState->dynamicStateDirty = true;
    cmdState->hasScissorWithCount = false;
    cmdState->scissorWithCountNum = 0u;
    cmdState->lastScissorsWithCountOverflow.clear();
    if (firstScissor < CommandBufferState::kMaxTrackedDynamicSlots) {
        const uint32_t avail = CommandBufferState::kMaxTrackedDynamicSlots - firstScissor;
        const uint32_t trackCount = std::min(scissorCount, avail);
        const uint32_t endSlot = firstScissor + trackCount;
        if (cmdState->scissorSlotBound < endSlot) {
            cmdState->scissorSlotBound = endSlot;
        }
        for (uint32_t i = 0; i < trackCount; ++i) {
            const uint32_t slot = firstScissor + i;
            cmdState->lastScissors[slot] = pScissors[i];
            cmdState->scissorValidMask =
                static_cast<uint16_t>(cmdState->scissorValidMask | (1u << slot));
        }
    }
    if (cmdState->inVirtualPass && cmdState->passUsesDisplaySpace) {
        SmallScratchBuffer<VkRect2D, 8> remapped(scissorCount);
        bool anyChanged = false;
        for (uint32_t i = 0; i < scissorCount; ++i) {
            bool ch = false;
            remapped.ptr[i] = RemapScissor(
                pScissors[i], cmdState->renderExtent, cmdState->displayExtent, true, ch);
            anyChanged = anyChanged || ch;
        }
        if (anyChanged) {
            cmdState->scissorsRemapped = true;
            cmdState->device->cmdSetScissor(
                commandBuffer, firstScissor, scissorCount, remapped.ptr);
            return;
        }
    }
    cmdState->device->cmdSetScissor(commandBuffer, firstScissor, scissorCount, pScissors);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdSetScissorWithCount(
    VkCommandBuffer commandBuffer,
    uint32_t scissorCount,
    const VkRect2D* pScissors) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdSetScissorWithCount) {
            fb->cmdSetScissorWithCount(commandBuffer, scissorCount, pScissors);
        }
        return;
    }
    if (!cmdState->device->cmdSetScissorWithCount) {
        return;
    }
    HandleSetScissorWithCountCommon(
        cmdState, commandBuffer, scissorCount, pScissors, cmdState->device->cmdSetScissorWithCount);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdSetScissorWithCountEXT(
    VkCommandBuffer commandBuffer,
    uint32_t scissorCount,
    const VkRect2D* pScissors) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw()) {
            auto fn = fb->cmdSetScissorWithCountEXT ? fb->cmdSetScissorWithCountEXT
                                                    : fb->cmdSetScissorWithCount;
            if (fn) {
                fn(commandBuffer, scissorCount, pScissors);
            }
        }
        return;
    }
    auto fn = cmdState->device->cmdSetScissorWithCountEXT
                  ? cmdState->device->cmdSetScissorWithCountEXT
                  : cmdState->device->cmdSetScissorWithCount;
    if (!fn) {
        return;
    }
    HandleSetScissorWithCountCommon(cmdState, commandBuffer, scissorCount, pScissors, fn);
}

VKAPI_ATTR void VKAPI_CALL Hook_vkCmdClearAttachments(
    VkCommandBuffer commandBuffer,
    uint32_t attachmentCount,
    const VkClearAttachment* pAttachments,
    uint32_t rectCount,
    const VkClearRect* pRects) {
    auto* cmdState = DispatchTable::Instance().GetCommandBufferRaw(commandBuffer);
    if (!cmdState || !cmdState->device) {
        if (DeviceState* fb = DispatchTable::Instance().GetAnyDeviceRaw();
            fb && fb->cmdClearAttachments) {
            fb->cmdClearAttachments(commandBuffer, attachmentCount, pAttachments, rectCount, pRects);
        }
        return;
    }
    if (!cmdState->device->cmdClearAttachments) {
        return;
    }
    if (cmdState->inVirtualPass && rectCount > 0u && pRects != nullptr) {
        const VkExtent2D rExt = cmdState->renderExtent;
        const VkExtent2D dExt = cmdState->displayExtent;
        const int32_t rw = static_cast<int32_t>(rExt.width);
        const int32_t rh = static_cast<int32_t>(rExt.height);
        SmallScratchBuffer<VkClearRect, 8> remapped(rectCount);
        uint32_t outCount = 0u;
        bool anyChanged = false;
        for (uint32_t i = 0; i < rectCount; ++i) {
            VkRect2D rc = pRects[i].rect;
            const bool isFullSentinel =
                (rc.offset.x == 0 && rc.offset.y == 0 &&
                 rc.extent.width >= 16384u && rc.extent.height >= 16384u);
            if (isFullSentinel) {
                rc.extent = rExt;
                anyChanged = true;
            } else if (cmdState->passUsesDisplaySpace && dExt.width > 0u && dExt.height > 0u) {
                bool ch = false;
                rc = RemapScissor(rc, rExt, dExt, true, ch);
                anyChanged = anyChanged || ch;
            } else {
                const int32_t x1 = std::clamp(rc.offset.x, 0, rw);
                const int32_t y1 = std::clamp(rc.offset.y, 0, rh);
                const int64_t endX = static_cast<int64_t>(rc.offset.x) + rc.extent.width;
                const int64_t endY = static_cast<int64_t>(rc.offset.y) + rc.extent.height;
                const int32_t x2 = static_cast<int32_t>(std::clamp<int64_t>(endX, x1, rw));
                const int32_t y2 = static_cast<int32_t>(std::clamp<int64_t>(endY, y1, rh));
                const VkRect2D clamped{{x1, y1},
                                       {static_cast<uint32_t>(x2 - x1),
                                        static_cast<uint32_t>(y2 - y1)}};
                if (clamped.offset.x != rc.offset.x || clamped.offset.y != rc.offset.y ||
                    clamped.extent.width != rc.extent.width ||
                    clamped.extent.height != rc.extent.height) {
                    anyChanged = true;
                }
                rc = clamped;
            }
            if (rc.extent.width == 0u || rc.extent.height == 0u) {
                anyChanged = true;
                continue;
            }
            remapped.ptr[outCount] = pRects[i];
            remapped.ptr[outCount].rect = rc;
            ++outCount;
        }
        if (anyChanged) {
            if (outCount == 0u) {
                return;
            }
            cmdState->device->cmdClearAttachments(
                commandBuffer, attachmentCount, pAttachments, outCount, remapped.ptr);
            return;
        }
    }
    cmdState->device->cmdClearAttachments(
        commandBuffer, attachmentCount, pAttachments, rectCount, pRects);
}


}  // namespace radv_fsr
