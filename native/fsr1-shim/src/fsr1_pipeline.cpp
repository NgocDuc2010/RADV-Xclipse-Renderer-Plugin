#include "fsr1_pipeline.h"

#include "config_manager.h"
#include "dispatch_table.h"
#include "fsr1_shaders_spv.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace radv_fsr {

namespace {

uint32_t FloatToBits(float v) {
    return std::bit_cast<uint32_t>(v);
}

uint16_t FloatToHalfBits(float f) {
    const uint32_t u = FloatToBits(f);
    const uint16_t sign = static_cast<uint16_t>((u >> 16u) & 0x8000u);
    const uint32_t exp = (u >> 23u) & 0xFFu;
    const uint32_t mant = u & 0x007FFFFFu;

    if (exp >= 143u) {
        return static_cast<uint16_t>(sign | 0x7BFFu);
    }
    if (exp >= 113u) {
        uint32_t halfExp = exp - 112u;
        uint32_t halfMant = mant >> 13u;
        const uint32_t roundBits = mant & 0x1FFFu;
        if (roundBits > 0x1000u || (roundBits == 0x1000u && (halfMant & 1u) != 0u)) {
            ++halfMant;
            if (halfMant >= 0x400u) {
                halfMant = 0u;
                ++halfExp;
            }
        }
        if (halfExp >= 31u) {
            return static_cast<uint16_t>(sign | 0x7BFFu);
        }
        return static_cast<uint16_t>(sign | (halfExp << 10u) | halfMant);
    }
    if (exp >= 102u) {
        const uint32_t shift = 126u - exp;
        const uint32_t fullMant = 0x00800000u | mant;
        uint32_t subnormal = fullMant >> shift;
        const uint32_t rem = fullMant & ((1u << shift) - 1u);
        const uint32_t halfway = 1u << (shift - 1u);
        if (rem > halfway || (rem == halfway && (subnormal & 1u) != 0u)) {
            ++subnormal;
        }
        return static_cast<uint16_t>(sign | subnormal);
    }
    return sign;
}

}  // namespace

void ComputeFsrEasuConstants(FsrPushConstants& out,
                             float inputViewportX,
                             float inputViewportY,
                             float inputSizeX,
                             float inputSizeY,
                             float outputSizeX,
                             float outputSizeY) {
    const float safeInX = std::max(1.0f, inputSizeX);
    const float safeInY = std::max(1.0f, inputSizeY);
    const float safeOutX = std::max(1.0f, outputSizeX);
    const float safeOutY = std::max(1.0f, outputSizeY);
    const float rcpOutX = 1.0f / safeOutX;
    const float rcpOutY = 1.0f / safeOutY;
    const float rcpInX = 1.0f / safeInX;
    const float rcpInY = 1.0f / safeInY;

    out.con0[0] = FloatToBits(inputViewportX * rcpOutX);
    out.con0[1] = FloatToBits(inputViewportY * rcpOutY);
    out.con0[2] = FloatToBits(0.5f * inputViewportX * rcpOutX - 0.5f);
    out.con0[3] = FloatToBits(0.5f * inputViewportY * rcpOutY - 0.5f);

    out.con1[0] = FloatToBits(rcpInX);
    out.con1[1] = FloatToBits(rcpInY);
    out.con1[2] = FloatToBits(1.0f * rcpInX);
    out.con1[3] = FloatToBits(-1.0f * rcpInY);

    out.con2[0] = FloatToBits(-1.0f * rcpInX);
    out.con2[1] = FloatToBits(2.0f * rcpInY);
    out.con2[2] = FloatToBits(1.0f * rcpInX);
    out.con2[3] = FloatToBits(2.0f * rcpInY);

    out.con3[0] = FloatToBits(0.0f);
    out.con3[1] = FloatToBits(4.0f * rcpInY);
    out.con3[2] = static_cast<uint32_t>(safeOutX);
    out.con3[3] = static_cast<uint32_t>(safeOutY);
}

void ComputeFsrRcasConstants(FsrPushConstants& out,
                             float sharpnessStops,
                             uint32_t inputWidth,
                             uint32_t inputHeight,
                             uint32_t outputWidth,
                             uint32_t outputHeight) {
    const float clampedStops =
        std::isfinite(sharpnessStops) ? std::clamp(sharpnessStops, 0.0f, 2.0f) : 0.80f;
    thread_local float sLastStops = -1.0f;
    thread_local uint32_t sLastLinearBits = 0u;
    thread_local uint32_t sLastHalfPair = 0u;

    if (clampedStops != sLastStops) {
        const float linear = std::exp2(-clampedStops);
        const uint16_t halfBits = FloatToHalfBits(linear);
        sLastStops = clampedStops;
        sLastLinearBits = FloatToBits(linear);
        sLastHalfPair = static_cast<uint32_t>(halfBits) | (static_cast<uint32_t>(halfBits) << 16u);
    }

    out.con0[0] = sLastLinearBits;
    out.con0[1] = sLastHalfPair;
    out.con0[2] = 0u;
    out.con0[3] = 0u;

    out.con1[0] = (inputWidth > 0u) ? (inputWidth - 1u) : 0u;
    out.con1[1] = (inputHeight > 0u) ? (inputHeight - 1u) : 0u;
    out.con1[2] = outputWidth;
    out.con1[3] = outputHeight;

    out.con2[0] = out.con2[1] = out.con2[2] = out.con2[3] = 0u;
    out.con3[0] = out.con3[1] = out.con3[2] = out.con3[3] = 0u;
}

bool Fsr1Pipeline::CreateShaderModule(const DeviceState& dev,
                                      const uint32_t* code,
                                      size_t sizeBytes,
                                      VkShaderModule& outModule) const {
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = sizeBytes;
    info.pCode = code;
    return dev.createShaderModule(dev.device, &info, nullptr, &outModule) == VK_SUCCESS;
}

bool Fsr1Pipeline::CreateComputePipelinePair(const DeviceState& dev,
                                             bool fp16,
                                             bool requestWave32) {
    const uint32_t* easuCode =
        fp16 ? shaders::kFsr1EasuFp16Spv : shaders::kFsr1EasuFp32Spv;
    const size_t easuSize =
        fp16 ? shaders::kFsr1EasuFp16SpvSizeBytes : shaders::kFsr1EasuFp32SpvSizeBytes;
    const uint32_t* rcasCode =
        fp16 ? shaders::kFsr1RcasFp16Spv : shaders::kFsr1RcasFp32Spv;
    const size_t rcasSize =
        fp16 ? shaders::kFsr1RcasFp16SpvSizeBytes : shaders::kFsr1RcasFp32SpvSizeBytes;

    VkShaderModule easuMod = VK_NULL_HANDLE;
    VkShaderModule rcasMod = VK_NULL_HANDLE;
    if (!CreateShaderModule(dev, easuCode, easuSize, easuMod) ||
        !CreateShaderModule(dev, rcasCode, rcasSize, rcasMod)) {
        if (easuMod != VK_NULL_HANDLE) {
            dev.destroyShaderModule(dev.device, easuMod, nullptr);
        }
        if (rcasMod != VK_NULL_HANDLE) {
            dev.destroyShaderModule(dev.device, rcasMod, nullptr);
        }
        return false;
    }

#ifdef VK_VERSION_1_3
    VkPipelineShaderStageRequiredSubgroupSizeCreateInfo reqSubgroupInfo{};
    reqSubgroupInfo.sType =
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_REQUIRED_SUBGROUP_SIZE_CREATE_INFO;
    reqSubgroupInfo.pNext = nullptr;
    reqSubgroupInfo.requiredSubgroupSize = 32u;
#endif

    VkComputePipelineCreateInfo infos[2]{};
    infos[0].sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    infos[0].stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    infos[0].stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    infos[0].stage.module = easuMod;
    infos[0].stage.pName = "main";
    infos[0].layout = pipelineLayout_;

    infos[1].sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    infos[1].stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    infos[1].stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    infos[1].stage.module = rcasMod;
    infos[1].stage.pName = "main";
    infos[1].layout = pipelineLayout_;

    bool wave32Pinned = false;
#ifdef VK_VERSION_1_3
    if (requestWave32) {
        infos[0].stage.pNext = &reqSubgroupInfo;
        infos[1].stage.pNext = &reqSubgroupInfo;
        wave32Pinned = true;
    }
#else
    (void)requestWave32;
#endif

    VkPipeline pipelines[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkResult res =
        dev.createComputePipelines(dev.device, pipelineCache_, 2, infos, nullptr, pipelines);

    if ((res != VK_SUCCESS || pipelines[0] == VK_NULL_HANDLE || pipelines[1] == VK_NULL_HANDLE) &&
        wave32Pinned) {
        for (VkPipeline p : pipelines) {
            if (p != VK_NULL_HANDLE && dev.destroyPipeline) {
                dev.destroyPipeline(dev.device, p, nullptr);
            }
        }
        pipelines[0] = VK_NULL_HANDLE;
        pipelines[1] = VK_NULL_HANDLE;
        infos[0].stage.pNext = nullptr;
        infos[1].stage.pNext = nullptr;
        wave32Pinned = false;
        LogWarn("Wave32 subgroup size pinning rejected for %s; retrying driver default subgroup",
                fp16 ? "FP16" : "FP32");
        res = dev.createComputePipelines(dev.device, pipelineCache_, 2, infos, nullptr, pipelines);
    }

    dev.destroyShaderModule(dev.device, easuMod, nullptr);
    dev.destroyShaderModule(dev.device, rcasMod, nullptr);

    if (res != VK_SUCCESS || pipelines[0] == VK_NULL_HANDLE || pipelines[1] == VK_NULL_HANDLE) {
        if (pipelines[0] != VK_NULL_HANDLE && dev.destroyPipeline) {
            dev.destroyPipeline(dev.device, pipelines[0], nullptr);
        }
        if (pipelines[1] != VK_NULL_HANDLE && dev.destroyPipeline) {
            dev.destroyPipeline(dev.device, pipelines[1], nullptr);
        }
        return false;
    }

    easuPipeline_ = pipelines[0];
    rcasPipeline_ = pipelines[1];
    usingFp16_ = fp16;
    usingWave32_ = wave32Pinned;
    return true;
}

bool Fsr1Pipeline::Initialize(const DeviceState& dev, bool preferFp16, bool requestWave32) {
    if (ready_) {
        return true;
    }
    if (!dev.createSampler || !dev.createDescriptorSetLayout || !dev.createPipelineLayout ||
        !dev.createShaderModule || !dev.destroyShaderModule || !dev.createComputePipelines) {
        LogError("Device missing core Vulkan functions for FSR 1.0 pipeline");
        return false;
    }

    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.anisotropyEnable = VK_FALSE;
    samplerInfo.maxAnisotropy = 1.0f;
    samplerInfo.minLod = 0.0f;
    samplerInfo.maxLod = 0.0f;
    samplerInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK;
    samplerInfo.unnormalizedCoordinates = VK_FALSE;

    if (dev.createSampler(dev.device, &samplerInfo, nullptr, &sampler_) != VK_SUCCESS) {
        LogError("vkCreateSampler failed for FSR 1.0");
        Destroy(dev);
        return false;
    }

    VkDescriptorSetLayoutBinding bindings[2]{};
    bindings[0].binding = shaders::kBindingInputSampler;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[0].pImmutableSamplers = &sampler_;

    bindings[1].binding = shaders::kBindingOutputImage;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    VkDescriptorSetLayoutCreateInfo dslInfo{};
    dslInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dslInfo.bindingCount = 2;
    dslInfo.pBindings = bindings;

    if (dev.createDescriptorSetLayout(dev.device, &dslInfo, nullptr, &descriptorSetLayout_) !=
        VK_SUCCESS) {
        LogError("vkCreateDescriptorSetLayout failed for FSR 1.0");
        Destroy(dev);
        return false;
    }

    VkPushConstantRange pcRange{};
    pcRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pcRange.offset = 0;
    pcRange.size = shaders::kPushConstantSizeBytes;

    VkPipelineLayoutCreateInfo plInfo{};
    plInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plInfo.setLayoutCount = 1;
    plInfo.pSetLayouts = &descriptorSetLayout_;
    plInfo.pushConstantRangeCount = 1;
    plInfo.pPushConstantRanges = &pcRange;

    if (dev.createPipelineLayout(dev.device, &plInfo, nullptr, &pipelineLayout_) != VK_SUCCESS) {
        LogError("vkCreatePipelineLayout failed for FSR 1.0");
        Destroy(dev);
        return false;
    }

    if (dev.createPipelineCache) {
        VkPipelineCacheCreateInfo cacheInfo{};
        cacheInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
        if (dev.createPipelineCache(dev.device, &cacheInfo, nullptr, &pipelineCache_) !=
            VK_SUCCESS) {
            pipelineCache_ = VK_NULL_HANDLE;
        }
    }

    bool created = false;
    if (preferFp16) {
        created = CreateComputePipelinePair(dev, true, requestWave32);
        if (!created) {
            LogWarn("%s FSR pipeline creation failed; falling back to FP32",
                    requestWave32 ? "FP16 Wave32" : "FP16");
        }
    }
    if (!created) {
        created = CreateComputePipelinePair(dev, false, requestWave32);
    }

    if (!created) {
        LogError("Failed to create FSR 1.0 compute pipelines");
        Destroy(dev);
        return false;
    }

    ready_ = true;
    LogInfo("FSR 1.0 compute pipelines initialized (%s, %s)",
            usingFp16_ ? "FP16" : "FP32 fallback",
            usingWave32_ ? "Wave32 pinned" : "default subgroup");
    return true;
}

void Fsr1Pipeline::Destroy(const DeviceState& dev) {
    if (dev.device == VK_NULL_HANDLE) {
        return;
    }
    if (easuPipeline_ != VK_NULL_HANDLE && dev.destroyPipeline) {
        dev.destroyPipeline(dev.device, easuPipeline_, nullptr);
        easuPipeline_ = VK_NULL_HANDLE;
    }
    if (rcasPipeline_ != VK_NULL_HANDLE && dev.destroyPipeline) {
        dev.destroyPipeline(dev.device, rcasPipeline_, nullptr);
        rcasPipeline_ = VK_NULL_HANDLE;
    }
    if (pipelineCache_ != VK_NULL_HANDLE && dev.destroyPipelineCache) {
        dev.destroyPipelineCache(dev.device, pipelineCache_, nullptr);
        pipelineCache_ = VK_NULL_HANDLE;
    }
    if (pipelineLayout_ != VK_NULL_HANDLE && dev.destroyPipelineLayout) {
        dev.destroyPipelineLayout(dev.device, pipelineLayout_, nullptr);
        pipelineLayout_ = VK_NULL_HANDLE;
    }
    if (descriptorSetLayout_ != VK_NULL_HANDLE && dev.destroyDescriptorSetLayout) {
        dev.destroyDescriptorSetLayout(dev.device, descriptorSetLayout_, nullptr);
        descriptorSetLayout_ = VK_NULL_HANDLE;
    }
    if (sampler_ != VK_NULL_HANDLE && dev.destroySampler) {
        dev.destroySampler(dev.device, sampler_, nullptr);
        sampler_ = VK_NULL_HANDLE;
    }
    ready_ = false;
    usingFp16_ = false;
    usingWave32_ = false;
}

}  // namespace radv_fsr
