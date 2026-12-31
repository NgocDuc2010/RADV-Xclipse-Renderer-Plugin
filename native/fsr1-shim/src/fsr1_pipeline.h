#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>

namespace radv_fsr {

struct DeviceState;

struct alignas(16) FsrPushConstants {
    uint32_t con0[4] = {0u, 0u, 0u, 0u};
    uint32_t con1[4] = {0u, 0u, 0u, 0u};
    uint32_t con2[4] = {0u, 0u, 0u, 0u};
    uint32_t con3[4] = {0u, 0u, 0u, 0u};
};
static_assert(sizeof(FsrPushConstants) == 64, "FsrPushConstants must be 64 bytes");

void ComputeFsrEasuConstants(FsrPushConstants& out,
                             float inputViewportX,
                             float inputViewportY,
                             float inputSizeX,
                             float inputSizeY,
                             float outputSizeX,
                             float outputSizeY);

void ComputeFsrRcasConstants(FsrPushConstants& out,
                             float sharpnessStops,
                             uint32_t inputWidth,
                             uint32_t inputHeight,
                             uint32_t outputWidth,
                             uint32_t outputHeight);

class Fsr1Pipeline {
public:
    Fsr1Pipeline() = default;
    ~Fsr1Pipeline() = default;

    Fsr1Pipeline(const Fsr1Pipeline&) = delete;
    Fsr1Pipeline& operator=(const Fsr1Pipeline&) = delete;

    bool Initialize(const DeviceState& dev, bool preferFp16, bool requestWave32 = false);
    void Destroy(const DeviceState& dev);

    bool IsReady() const { return ready_; }
    bool IsUsingFp16() const { return usingFp16_; }
    bool IsUsingWave32() const { return usingWave32_; }
    VkSampler Sampler() const { return sampler_; }
    VkDescriptorSetLayout DescriptorSetLayout() const { return descriptorSetLayout_; }
    VkPipelineLayout PipelineLayout() const { return pipelineLayout_; }
    VkPipeline EasuPipeline() const { return easuPipeline_; }
    VkPipeline RcasPipeline() const { return rcasPipeline_; }

private:
    bool CreateShaderModule(const DeviceState& dev,
                            const uint32_t* code,
                            size_t sizeBytes,
                            VkShaderModule& outModule) const;
    bool CreateComputePipelinePair(const DeviceState& dev, bool fp16, bool requestWave32);

    bool ready_ = false;
    bool usingFp16_ = false;
    bool usingWave32_ = false;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptorSetLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkPipelineCache pipelineCache_ = VK_NULL_HANDLE;
    VkPipeline easuPipeline_ = VK_NULL_HANDLE;
    VkPipeline rcasPipeline_ = VK_NULL_HANDLE;
};

}  // namespace radv_fsr
