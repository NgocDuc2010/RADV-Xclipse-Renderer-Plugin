#pragma once

#include <vulkan/vulkan.h>

#include <cstddef>
#include <cstdint>

namespace radv_fsr {

constexpr uint32_t kHardwareModuleTag = 0x48574D54u;           // 'HWMT'
constexpr uint32_t kHardwareDeviceTag = 0x48574454u;           // 'HWDT'
constexpr uint16_t kHardwareHalApiVersion10 = 0x0100u;         // (1 << 8) | 0
constexpr uint16_t kHwVulkanModuleApiVersion01 = 0x0001u;      // (0 << 8) | 1
constexpr uint32_t kHwVulkanDeviceApiVersion01 = 0x00010000u;  // (0 << 24)|(1 << 16)
constexpr const char* kHwVulkanDevice0 = "vk0";
constexpr const char* kHwVulkanModuleId = "vulkan";

struct hw_module_t;
struct hw_module_methods_t;
struct hw_device_t;

struct hw_module_t {
    uint32_t tag;
    uint16_t module_api_version;
    uint16_t hal_api_version;
    const char* id;
    const char* name;
    const char* author;
    hw_module_methods_t* methods;
    void* dso;
#ifdef __LP64__
    uint64_t reserved[32 - 7];
#else
    uint32_t reserved[32 - 7];
#endif
};

struct hw_module_methods_t {
    int (*open)(const hw_module_t* module, const char* id, hw_device_t** device);
};

struct hw_device_t {
    uint32_t tag;
    uint32_t version;
    hw_module_t* module;
#ifdef __LP64__
    uint64_t reserved[12];
#else
    uint32_t reserved[12];
#endif
    int (*close)(hw_device_t* device);
};

struct hwvulkan_module_t {
    hw_module_t common;
};

struct hwvulkan_device_t {
    hw_device_t common;
    PFN_vkEnumerateInstanceExtensionProperties EnumerateInstanceExtensionProperties;
    PFN_vkCreateInstance CreateInstance;
    PFN_vkGetInstanceProcAddr GetInstanceProcAddr;
};

#ifdef __LP64__
static_assert(sizeof(hw_module_t) == 248, "hw_module_t LP64 ABI size mismatch");
static_assert(sizeof(hw_device_t) == 120, "hw_device_t LP64 ABI size mismatch");
static_assert(sizeof(hwvulkan_device_t) == 144, "hwvulkan_device_t LP64 ABI size mismatch");
static_assert(offsetof(hwvulkan_device_t, EnumerateInstanceExtensionProperties) == 120,
              "hwvulkan_device_t EnumerateInstanceExtensionProperties offset mismatch");
static_assert(offsetof(hwvulkan_device_t, CreateInstance) == 128,
              "hwvulkan_device_t CreateInstance offset mismatch");
static_assert(offsetof(hwvulkan_device_t, GetInstanceProcAddr) == 136,
              "hwvulkan_device_t GetInstanceProcAddr offset mismatch");
#endif

}  // namespace radv_fsr
