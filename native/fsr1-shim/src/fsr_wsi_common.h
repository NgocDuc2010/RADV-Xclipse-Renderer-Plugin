#pragma once

#include "swapchain_hook.h"
#include "config_manager.h"
#include "dispatch_table.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <memory>
#include <vector>

namespace radv_fsr {

constexpr uint64_t kFenceWaitTimeoutNs = 5'000'000'000ULL;

inline bool IsDiagLogEnabled() {
    static const bool enabled = []() {
        const char* e = std::getenv("RADV_XCLIPSE_LOG");
        return e != nullptr && (e[0] == '1' || e[0] == '2') && e[1] == '\0';
    }();
    return enabled;
}

inline bool IsHalForceScaleEnabled() {
    const char* e = std::getenv("RADV_FSR_HAL_FORCE_SCALE");
    return e != nullptr &&
           (std::strcmp(e, "1") == 0 || strcasecmp(e, "true") == 0 ||
            strcasecmp(e, "yes") == 0 || strcasecmp(e, "on") == 0);
}

template <typename T, size_t InlineCap = 8>
struct SmallScratchBuffer {
    T inlineBuf[InlineCap]{};
    std::vector<T> heapBuf;
    T* ptr = inlineBuf;

    explicit SmallScratchBuffer(size_t count) {
        if (count > InlineCap) {
            heapBuf.resize(count);
            ptr = heapBuf.data();
        }
    }
};

struct FsrFormatCaps {
    VkFormat sampleViewFmt = VK_FORMAT_UNDEFINED;
    bool fsrFormatValid = false;
    bool directStorage = false;
    bool useCopyForFallback = false;
    bool canBlitFallbackFormat = false;
    bool supportsBlitVirtualToReal = false;
    bool bgrSrgbExtendedOk = false;
};

struct FsrPresentExecParams {
    VkCommandBuffer cmdBuf = VK_NULL_HANDLE;
    VkImage virtualImage = VK_NULL_HANDLE;
    VkImage realImage = VK_NULL_HANDLE;
    VkImage easuOutImage = VK_NULL_HANDLE;
    VkImage rcasOutImage = VK_NULL_HANDLE;
    VkDescriptorSet easuDescSet = VK_NULL_HANDLE;
    VkDescriptorSet rcasDescSet = VK_NULL_HANDLE;
    VkExtent2D renderExtent{};
    VkExtent2D displayExtent{};
    bool isUpscaling = false;
    bool directStorage = false;
    bool useCopyForFallback = false;
    bool canCopyFallback = false;
    bool runCompute = false;
    const FsrPushConstants* easuPushConstants = nullptr;
    float sharpness = 0.80f;
    VkQueueFlags queueFlags = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT | VK_QUEUE_TRANSFER_BIT;
};

const void* FindPNextStruct(const void* pNext, VkStructureType sType);
bool HasExtension(const std::vector<const char*>& exts, const char* target);

VkExtent2D ComputeScaledExtent(VkExtent2D real, float scale);
bool IsSupportedFsrFormat(VkFormat fmt);
bool IsSrgbFormat(VkFormat fmt);
VkFormat MatchingUnormFormat(VkFormat fmt);
VkFormat CompanionSrgbOrUnormFormat(VkFormat fmt);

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
                               VkImageCreateFlags* outActualFlags = nullptr);

bool CreateVirtualSwapchainImage(const DeviceState& dev,
                                 const VkSwapchainCreateInfoKHR& createInfo,
                                 const VkImageFormatListCreateInfo* callerFmtList,
                                 VkImageUsageFlags usage,
                                 VkImage& outImage,
                                 VkImageCreateFlags* outActualFlags = nullptr);

FsrFormatCaps EvaluateFsrFormatCaps(const DeviceState& dev,
                                    VkFormat fmt,
                                    bool singleLayer,
                                    bool isProtected,
                                    bool supportsStorageUsageFlag,
                                    const VkImageFormatListCreateInfo* callerFmtList,
                                    bool isHalAnb = false);

bool CreateImageOnly(const DeviceState& dev,
                     VkExtent2D extent,
                     VkFormat format,
                     VkImageUsageFlags usage,
                     bool mutableSrgbUnorm,
                     VkImage& outImage);

bool AllocateAndBindImageBatch(const DeviceState& dev,
                               const std::vector<VkImage>& images,
                               std::vector<VkDeviceMemory>& outMemBlocks);

bool CreateImageView2D(const DeviceState& dev,
                       VkImage image,
                       VkFormat format,
                       VkImageView& outView);

void UpdateFsrDescriptorSet(const DeviceState& dev,
                            VkDescriptorSet set,
                            VkSampler sampler,
                            VkImageView inputSampleView,
                            VkImageView outputStorageView);

VkImageMemoryBarrier MakeImageBarrier(VkImage image,
                                      VkImageLayout oldLayout,
                                      VkImageLayout newLayout,
                                      VkAccessFlags srcAccess,
                                      VkAccessFlags dstAccess);

void CmdImageBarriers(const DeviceState& dev,
                      VkCommandBuffer cmd,
                      VkPipelineStageFlags srcStage,
                      VkPipelineStageFlags dstStage,
                      uint32_t count,
                      const VkImageMemoryBarrier* barriers);

uint32_t DispatchGroups(uint32_t pixels);

void RecordCopyOrBlit(const DeviceState& dev,
                      VkCommandBuffer cmd,
                      VkImage srcImage,
                      VkExtent2D srcExtent,
                      VkImage dstImage,
                      VkExtent2D dstExtent,
                      bool useCopy,
                      VkFilter filter = VK_FILTER_LINEAR);

void DestroyFsrPoolAndViewsCommon(const DeviceState& dev,
                                  VkCommandPool& commandPool,
                                  uint32_t& commandPoolQueueFamily,
                                  VkDescriptorPool& descriptorPool,
                                  VkImageView& rcasOutStorageView,
                                  VkImage& rcasOutImage,
                                  VkImageView& easuOutSampleView,
                                  VkImageView& easuOutStorageView,
                                  VkImage& easuOutImage,
                                  std::vector<VkDeviceMemory>& ownedMemoryBlocks);

void RecordFsrPresentCommands(const DeviceState& dev,
                              const Fsr1Pipeline* pipe,
                              const FsrPresentExecParams& exec);

bool RecreateSemaphoreChecked(const DeviceState& dev, VkSemaphore& sem);

inline int32_t ScaleCoordClamped(int64_t val,
                                 uint32_t srcExtent,
                                 uint32_t dstExtent,
                                 int32_t maxDst) {
    if (srcExtent == 0u || maxDst <= 0) {
        return 0;
    }
    const double scaled =
        static_cast<double>(val) * static_cast<double>(dstExtent) / static_cast<double>(srcExtent);
    const int64_t rounded = static_cast<int64_t>(std::llround(scaled));
    return static_cast<int32_t>(std::clamp<int64_t>(rounded, 0, maxDst));
}

inline void ClampCopyCoords2D(int32_t& ox,
                              int32_t& oy,
                              uint32_t& w,
                              uint32_t& h,
                              VkExtent2D limit) {
    if (limit.width == 0 || limit.height == 0) {
        w = 0;
        h = 0;
        return;
    }
    ox = std::clamp<int32_t>(ox, 0, static_cast<int32_t>(limit.width - 1u));
    oy = std::clamp<int32_t>(oy, 0, static_cast<int32_t>(limit.height - 1u));
    const uint32_t availW = limit.width - static_cast<uint32_t>(ox);
    const uint32_t availH = limit.height - static_cast<uint32_t>(oy);
    w = std::clamp<uint32_t>(w, (w > 0 ? 1u : 0u), availW);
    h = std::clamp<uint32_t>(h, (h > 0 ? 1u : 0u), availH);
}

inline bool BlitRegionsNeedPatch(VkImage srcImage,
                                 VkImage dstImage,
                                 bool& outSrcIsVirt,
                                 VirtualExtentEntry& outSrcVirt,
                                 bool& outDstIsVirt,
                                 VirtualExtentEntry& outDstVirt) {
    if (!DispatchTable::Instance().HasActiveUpscalingSwapchains()) {
        return false;
    }
    outSrcIsVirt = DispatchTable::Instance().FindVirtualImage(srcImage, outSrcVirt);
    outDstIsVirt = DispatchTable::Instance().FindVirtualImage(dstImage, outDstVirt);
    return outSrcIsVirt || outDstIsVirt;
}

}  // namespace radv_fsr
