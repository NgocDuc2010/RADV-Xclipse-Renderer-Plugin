#include "android_hal_abi.h"
#include "config_manager.h"
#include "dispatch_table.h"
#include "swapchain_hook.h"

#include <dlfcn.h>
#include <vulkan/vulkan.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#ifndef SHIM_EXPORT
#define SHIM_EXPORT __attribute__((visibility("default")))
#endif

namespace {

using radv_fsr::hw_device_t;
using radv_fsr::hw_module_methods_t;
using radv_fsr::hw_module_t;
using radv_fsr::hwvulkan_device_t;
using radv_fsr::hwvulkan_module_t;

int RadvFsrHalClose(hw_device_t* dev);
int RadvFsrHalOpen(const hw_module_t* mod, const char* id, hw_device_t** dev);

hw_module_methods_t gHalModuleMethods = {
    .open = &RadvFsrHalOpen,
};

}  // namespace

extern "C" {
SHIM_EXPORT hwvulkan_module_t HMI = {
    .common =
        {
            .tag = radv_fsr::kHardwareModuleTag,
            .module_api_version = radv_fsr::kHwVulkanModuleApiVersion01,
            .hal_api_version = radv_fsr::kHardwareHalApiVersion10,
            .id = radv_fsr::kHwVulkanModuleId,
            .name = "RADV-Xclipse FSR 1.0 Vulkan HAL",
            .author = "RADV-Xclipse Renderer Plugin",
            .methods = &gHalModuleMethods,
            .dso = nullptr,
            .reserved = {},
        },
};

SHIM_EXPORT VKAPI_ATTR VkResult VKAPI_CALL
vk_icdNegotiateLoaderICDInterfaceVersion(uint32_t* pSupportedVersion);
SHIM_EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL
vk_icdGetInstanceProcAddr(VkInstance instance, const char* pName);
SHIM_EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL
vk_icdGetPhysicalDeviceProcAddr(VkInstance instance, const char* pName);
SHIM_EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL
vkGetInstanceProcAddr(VkInstance instance, const char* pName);
SHIM_EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL
vkGetDeviceProcAddr(VkDevice device, const char* pName);
SHIM_EXPORT VKAPI_ATTR VkResult VKAPI_CALL vkCreateInstance(
    const VkInstanceCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkInstance* pInstance);
SHIM_EXPORT VKAPI_ATTR VkResult VKAPI_CALL vkEnumerateInstanceExtensionProperties(
    const char* pLayerName,
    uint32_t* pPropertyCount,
    VkExtensionProperties* pProperties);
SHIM_EXPORT VKAPI_ATTR VkResult VKAPI_CALL vkEnumerateInstanceLayerProperties(
    uint32_t* pPropertyCount,
    VkLayerProperties* pProperties);
SHIM_EXPORT VKAPI_ATTR VkResult VKAPI_CALL
vkEnumerateInstanceVersion(uint32_t* pApiVersion);
}  // extern "C"

namespace {

using PFN_vk_icdGetInstanceProcAddr = PFN_vkVoidFunction(VKAPI_PTR*)(VkInstance, const char*);
using PFN_vk_icdNegotiateLoaderICDInterfaceVersion = VkResult(VKAPI_PTR*)(uint32_t*);
using PFN_vk_icdGetPhysicalDeviceProcAddr = PFN_vkVoidFunction(VKAPI_PTR*)(VkInstance, const char*);

struct BackendSymbols {
    void* handle = nullptr;
    std::string loadedPath;
    PFN_vk_icdGetInstanceProcAddr icdGetInstanceProcAddr = nullptr;
    PFN_vk_icdNegotiateLoaderICDInterfaceVersion icdNegotiateVersion = nullptr;
    PFN_vk_icdGetPhysicalDeviceProcAddr icdGetPhysicalDeviceProcAddr = nullptr;
    PFN_vkGetInstanceProcAddr getInstanceProcAddr = nullptr;

    PFN_vkCreateInstance createInstance = nullptr;
    PFN_vkEnumerateInstanceExtensionProperties enumInstanceExtensionProperties = nullptr;
    PFN_vkEnumerateInstanceLayerProperties enumInstanceLayerProperties = nullptr;
    PFN_vkEnumerateInstanceVersion enumInstanceVersion = nullptr;
};

struct ProcEntry {
    const char* name;
    PFN_vkVoidFunction fn;
};

std::once_flag gBackendOnce;
BackendSymbols gBackend;

void shim_anchor_fn() {}

std::string DirOfPath(const std::string& p) {
    const size_t slash = p.find_last_of('/');
    return (slash != std::string::npos) ? p.substr(0, slash) : std::string();
}

std::string NormalizeDir(std::string d) {
    while (d.size() > 1 && d.back() == '/') {
        d.pop_back();
    }
    return d;
}

std::string SelfDirectory() {
    Dl_info info{};
    if (dladdr(reinterpret_cast<const void*>(&shim_anchor_fn), &info) != 0 &&
        info.dli_fname != nullptr) {
        std::string selfPath(info.dli_fname);
        if (selfPath.rfind("/proc/", 0) != 0) {
            return DirOfPath(selfPath);
        }
    }
    return {};
}

PFN_vkVoidFunction QueryBackendInstanceProc(VkInstance instance, const char* name) {
    if (gBackend.getInstanceProcAddr) {
        return gBackend.getInstanceProcAddr(instance, name);
    }
    if (gBackend.icdGetInstanceProcAddr) {
        return gBackend.icdGetInstanceProcAddr(instance, name);
    }
    return nullptr;
}

void* TryDlopen(const char* path) {
    if (!path || path[0] == '\0') {
        return nullptr;
    }
    return dlopen(path, RTLD_NOW | RTLD_LOCAL);
}

void EnsureHardwareLibAvailable(const std::vector<std::string>& fallbackDirs) {
    static std::once_flag hwOnce;
    std::call_once(hwOnce, [&fallbackDirs]() {
        if (void* sysHw = dlopen("libhardware.so", RTLD_NOW | RTLD_LOCAL)) {
            radv_fsr::LogInfo("Using libhardware.so from default/driver namespace (%p)", sysHw);
            return;
        }
        std::vector<std::string> tried;
        for (const std::string& dir : fallbackDirs) {
            if (dir.empty()) {
                continue;
            }
            if (std::find(tried.begin(), tried.end(), dir) != tried.end()) {
                continue;
            }
            tried.push_back(dir);
            const std::string hwPath = dir + "/libhardware.so";
            if (void* hwHandle = dlopen(hwPath.c_str(), RTLD_NOW | RTLD_GLOBAL)) {
                radv_fsr::LogInfo(
                    "Loaded fallback hardware stub (%p): %s", hwHandle, hwPath.c_str());
                return;
            }
        }
    });
}

void EnsureBackendLoaded() {
    std::call_once(gBackendOnce, []() {
        // Initialize env vars and shader cache outside Bionic's dlopen constructor lock,
        // BEFORE dlopen("libvulkan_radeon.so") so RADV observes every env override on load.
        radv_fsr::ConfigManager::Instance().Initialize();

        const char* envOverride = std::getenv("RADV_FSR_BACKEND_LIB");
        const bool envHasSlash =
            (envOverride != nullptr && envOverride[0] != '\0' &&
             std::strchr(envOverride, '/') != nullptr);
        const char* rawDriverPath = std::getenv("DRIVER_PATH");
        const char* driverPath =
            (rawDriverPath != nullptr && rawDriverPath[0] != '\0' &&
             std::strncmp(rawDriverPath, "**|", 3) != 0)
                ? rawDriverPath
                : nullptr;
        const std::string selfDir = SelfDirectory();

        std::vector<std::string> fallbackHwDirs;
        if (envHasSlash) {
            fallbackHwDirs.push_back(DirOfPath(envOverride));
        }
        if (driverPath && driverPath[0] != '\0') {
            fallbackHwDirs.push_back(NormalizeDir(driverPath));
        }
        fallbackHwDirs.push_back(selfDir);

        EnsureHardwareLibAvailable(fallbackHwDirs);

        // 1. Explicit full-path backend override.
        if (envHasSlash) {
            gBackend.handle = TryDlopen(envOverride);
            if (gBackend.handle) {
                gBackend.loadedPath = envOverride;
            }
        }
        // 2. DRIVER_PATH/libvulkan_radeon.so.
        if (!gBackend.handle && driverPath && driverPath[0] != '\0') {
            std::string cand = NormalizeDir(driverPath) + "/libvulkan_radeon.so";
            gBackend.handle = TryDlopen(cand.c_str());
            if (gBackend.handle) {
                gBackend.loadedPath = std::move(cand);
            }
        }
        // 3. Sibling of self path (skips /proc/self/fd/ fd-mapped paths).
        if (!gBackend.handle && !selfDir.empty()) {
            std::string sibling = selfDir + "/libvulkan_radeon.so";
            gBackend.handle = TryDlopen(sibling.c_str());
            if (gBackend.handle) {
                gBackend.loadedPath = std::move(sibling);
            }
        }
        // 4. Bare filename override (legacy boatEnv/pojavEnv).
        if (!gBackend.handle && envOverride && envOverride[0] != '\0' && !envHasSlash) {
            gBackend.handle = TryDlopen(envOverride);
            if (gBackend.handle) {
                gBackend.loadedPath = envOverride;
            }
        }
        // 5. Bare soname resolved via driver namespace.
        if (!gBackend.handle) {
            gBackend.handle = TryDlopen("libvulkan_radeon.so");
            if (gBackend.handle) {
                gBackend.loadedPath = "libvulkan_radeon.so";
            }
        }

        if (!gBackend.handle) {
            const char* err = dlerror();
            radv_fsr::LogError("Failed to dlopen backend libvulkan_radeon.so: %s",
                               err ? err : "unknown error");
            return;
        }

        gBackend.icdGetInstanceProcAddr = reinterpret_cast<PFN_vk_icdGetInstanceProcAddr>(
            dlsym(gBackend.handle, "vk_icdGetInstanceProcAddr"));
        gBackend.icdNegotiateVersion =
            reinterpret_cast<PFN_vk_icdNegotiateLoaderICDInterfaceVersion>(
                dlsym(gBackend.handle, "vk_icdNegotiateLoaderICDInterfaceVersion"));
        gBackend.icdGetPhysicalDeviceProcAddr =
            reinterpret_cast<PFN_vk_icdGetPhysicalDeviceProcAddr>(
                dlsym(gBackend.handle, "vk_icdGetPhysicalDeviceProcAddr"));
        gBackend.getInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
            dlsym(gBackend.handle, "vkGetInstanceProcAddr"));

        // Reject accidental self-dlopen to prevent infinite dispatch recursion.
        if (gBackend.getInstanceProcAddr == &vkGetInstanceProcAddr ||
            gBackend.icdGetInstanceProcAddr == &vk_icdGetInstanceProcAddr) {
            radv_fsr::LogError("Refusing self-referential backend handle '%s'",
                               gBackend.loadedPath.c_str());
            gBackend.icdGetInstanceProcAddr = nullptr;
            gBackend.icdNegotiateVersion = nullptr;
            gBackend.icdGetPhysicalDeviceProcAddr = nullptr;
            gBackend.getInstanceProcAddr = nullptr;
            dlclose(gBackend.handle);
            gBackend.handle = nullptr;
            gBackend.loadedPath.clear();
            return;
        }

        auto loadGlobal = [](const char* sym) -> PFN_vkVoidFunction {
            PFN_vkVoidFunction fn = QueryBackendInstanceProc(VK_NULL_HANDLE, sym);
            if (!fn) {
                fn = reinterpret_cast<PFN_vkVoidFunction>(dlsym(gBackend.handle, sym));
            }
            return fn;
        };

        gBackend.createInstance =
            reinterpret_cast<PFN_vkCreateInstance>(loadGlobal("vkCreateInstance"));
        gBackend.enumInstanceExtensionProperties =
            reinterpret_cast<PFN_vkEnumerateInstanceExtensionProperties>(
                loadGlobal("vkEnumerateInstanceExtensionProperties"));
        gBackend.enumInstanceLayerProperties =
            reinterpret_cast<PFN_vkEnumerateInstanceLayerProperties>(
                loadGlobal("vkEnumerateInstanceLayerProperties"));
        gBackend.enumInstanceVersion = reinterpret_cast<PFN_vkEnumerateInstanceVersion>(
            loadGlobal("vkEnumerateInstanceVersion"));

        const radv_fsr::ConfigSnapshot cfg = radv_fsr::ConfigManager::Instance().Snapshot();
        radv_fsr::LogInfo(
            "Loaded backend '%s' (chip=%s enable=%d scale=%.2f sharpness=%.2f fp16=%d safe_rt=%d cfg='%s')",
            gBackend.loadedPath.c_str(),
            radv_fsr::XclipseChipName(radv_fsr::ConfigManager::Instance().DetectedChip()),
            cfg.enable ? 1 : 0,
            static_cast<double>(cfg.scale),
            static_cast<double>(cfg.sharpness),
            cfg.fp16 ? 1 : 0,
            cfg.safeRt ? 1 : 0,
            radv_fsr::ConfigManager::Instance().ConfigPath().c_str());
    });
}

template <typename Fn>
void LoadInstanceFn(VkInstance instance, const char* name, Fn& outFn) {
    outFn = reinterpret_cast<Fn>(QueryBackendInstanceProc(instance, name));
}

void RegisterPhysicalDevice(const std::shared_ptr<radv_fsr::InstanceState>& instState,
                            VkPhysicalDevice physDev) {
    if (!instState || physDev == VK_NULL_HANDLE) {
        return;
    }
    if (radv_fsr::DispatchTable::Instance().GetPhysicalDevice(physDev)) {
        return;
    }
    auto pdState = std::make_shared<radv_fsr::PhysicalDeviceState>();
    pdState->physicalDevice = physDev;
    pdState->instance = instState;
    radv_fsr::DispatchTable::Instance().AddPhysicalDevice(std::move(pdState));
}

VKAPI_ATTR void VKAPI_CALL Hook_vkDestroyInstance(
    VkInstance instance,
    const VkAllocationCallbacks* pAllocator) {
    if (instance == VK_NULL_HANDLE) {
        return;
    }
    auto instState = radv_fsr::DispatchTable::Instance().RemoveByInstance(instance);
    if (instState && instState->destroyInstance) {
        instState->destroyInstance(instance, pAllocator);
    }
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkEnumeratePhysicalDevices(
    VkInstance instance,
    uint32_t* pPhysicalDeviceCount,
    VkPhysicalDevice* pPhysicalDevices) {
    auto instState = radv_fsr::DispatchTable::Instance().GetInstance(instance);
    if (!instState || !instState->enumeratePhysicalDevices) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    const VkResult res =
        instState->enumeratePhysicalDevices(instance, pPhysicalDeviceCount, pPhysicalDevices);
    if ((res == VK_SUCCESS || res == VK_INCOMPLETE) && pPhysicalDevices != nullptr &&
        pPhysicalDeviceCount != nullptr) {
        for (uint32_t i = 0; i < *pPhysicalDeviceCount; ++i) {
            RegisterPhysicalDevice(instState, pPhysicalDevices[i]);
        }
    }
    return res;
}

VkResult EnumeratePhysicalDeviceGroupsCommon(
    VkInstance instance,
    uint32_t* pPhysicalDeviceGroupCount,
    VkPhysicalDeviceGroupProperties* pPhysicalDeviceGroupProperties,
    bool khr) {
    auto instState = radv_fsr::DispatchTable::Instance().GetInstance(instance);
    auto fn = instState ? (khr ? instState->enumeratePhysicalDeviceGroupsKHR
                               : instState->enumeratePhysicalDeviceGroups)
                        : nullptr;
    if (!instState || !fn) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    const VkResult res =
        fn(instance, pPhysicalDeviceGroupCount, pPhysicalDeviceGroupProperties);
    if ((res == VK_SUCCESS || res == VK_INCOMPLETE) &&
        pPhysicalDeviceGroupProperties != nullptr && pPhysicalDeviceGroupCount != nullptr) {
        for (uint32_t g = 0; g < *pPhysicalDeviceGroupCount; ++g) {
            const uint32_t devCount = pPhysicalDeviceGroupProperties[g].physicalDeviceCount;
            for (uint32_t d = 0; d < devCount && d < VK_MAX_DEVICE_GROUP_SIZE; ++d) {
                RegisterPhysicalDevice(instState,
                                       pPhysicalDeviceGroupProperties[g].physicalDevices[d]);
            }
        }
    }
    return res;
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkEnumeratePhysicalDeviceGroups(
    VkInstance instance,
    uint32_t* pPhysicalDeviceGroupCount,
    VkPhysicalDeviceGroupProperties* pPhysicalDeviceGroupProperties) {
    return EnumeratePhysicalDeviceGroupsCommon(
        instance, pPhysicalDeviceGroupCount, pPhysicalDeviceGroupProperties, false);
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkEnumeratePhysicalDeviceGroupsKHR(
    VkInstance instance,
    uint32_t* pPhysicalDeviceGroupCount,
    VkPhysicalDeviceGroupProperties* pPhysicalDeviceGroupProperties) {
    return EnumeratePhysicalDeviceGroupsCommon(
        instance, pPhysicalDeviceGroupCount, pPhysicalDeviceGroupProperties, true);
}

constexpr bool StrLessConstexpr(const char* a, const char* b) {
    while (*a != '\0' && *b != '\0' && *a == *b) {
        ++a;
        ++b;
    }
    return static_cast<unsigned char>(*a) < static_cast<unsigned char>(*b);
}

template <size_t N>
constexpr bool IsNameTableSorted(const std::array<const char*, N>& table) {
    for (size_t i = 1; i < N; ++i) {
        if (!StrLessConstexpr(table[i - 1], table[i])) {
            return false;
        }
    }
    return true;
}

template <size_t N>
PFN_vkVoidFunction FindSortedProc(const std::array<ProcEntry, N>& table, const char* name) {
    auto it = std::lower_bound(
        table.begin(), table.end(), name, [](const ProcEntry& entry, const char* key) {
            return std::strcmp(entry.name, key) < 0;
        });
    if (it != table.end() && std::strcmp(it->name, name) == 0) {
        return it->fn;
    }
    return nullptr;
}

#define PROC_ENTRY(fn) ProcEntry{#fn, reinterpret_cast<PFN_vkVoidFunction>(&radv_fsr::Hook_##fn)}
#define LOCAL_PROC_ENTRY(fn) ProcEntry{#fn, reinterpret_cast<PFN_vkVoidFunction>(&fn)}

enum class DeviceHookKind : uint8_t {
    kAlways,
    kSwapchainKhr,
    kHalAnb,
    kImageLifecycle,
    kUpscaleOnly,
};

struct DeviceProcEntry {
    const char* name;
    PFN_vkVoidFunction fn;
    DeviceHookKind kind;
};

#define DEV_PROC_ENTRY(fn, kind) \
    DeviceProcEntry{#fn, reinterpret_cast<PFN_vkVoidFunction>(&radv_fsr::Hook_##fn), DeviceHookKind::kind}

PFN_vkVoidFunction LookupDeviceHook(const char* name, const radv_fsr::DeviceState* dev = nullptr) {
    static constexpr std::array<const char*, 61> kDeviceHookNames = {{
        "vkAcquireImageANDROID",
        "vkAcquireNextImage2KHR",
        "vkAcquireNextImageKHR",
        "vkAllocateCommandBuffers",
        "vkBeginCommandBuffer",
        "vkCmdBeginRenderPass",
        "vkCmdBeginRenderPass2",
        "vkCmdBeginRenderPass2KHR",
        "vkCmdBeginRendering",
        "vkCmdBeginRenderingKHR",
        "vkCmdBlitImage",
        "vkCmdBlitImage2",
        "vkCmdBlitImage2KHR",
        "vkCmdClearAttachments",
        "vkCmdCopyBufferToImage",
        "vkCmdCopyBufferToImage2",
        "vkCmdCopyBufferToImage2KHR",
        "vkCmdCopyImage",
        "vkCmdCopyImage2",
        "vkCmdCopyImage2KHR",
        "vkCmdCopyImageToBuffer",
        "vkCmdCopyImageToBuffer2",
        "vkCmdCopyImageToBuffer2KHR",
        "vkCmdEndRenderPass",
        "vkCmdEndRenderPass2",
        "vkCmdEndRenderPass2KHR",
        "vkCmdEndRendering",
        "vkCmdEndRenderingKHR",
        "vkCmdNextSubpass",
        "vkCmdNextSubpass2",
        "vkCmdNextSubpass2KHR",
        "vkCmdResolveImage",
        "vkCmdResolveImage2",
        "vkCmdResolveImage2KHR",
        "vkCmdSetScissor",
        "vkCmdSetScissorWithCount",
        "vkCmdSetScissorWithCountEXT",
        "vkCmdSetViewport",
        "vkCmdSetViewportWithCount",
        "vkCmdSetViewportWithCountEXT",
        "vkCreateCommandPool",
        "vkCreateFramebuffer",
        "vkCreateImage",
        "vkCreateImageView",
        "vkCreateSwapchainKHR",
        "vkDestroyCommandPool",
        "vkDestroyDevice",
        "vkDestroyFramebuffer",
        "vkDestroyImage",
        "vkDestroyImageView",
        "vkDestroySwapchainKHR",
        "vkFreeCommandBuffers",
        "vkGetDeviceQueue",
        "vkGetDeviceQueue2",
        "vkGetSwapchainGrallocUsage2ANDROID",
        "vkGetSwapchainGrallocUsageANDROID",
        "vkGetSwapchainImagesKHR",
        "vkQueuePresentKHR",
        "vkQueueSignalReleaseImageANDROID",
        "vkResetCommandBuffer",
        "vkResetCommandPool",
    }};
    static_assert(IsNameTableSorted(kDeviceHookNames), "kDeviceHooks must stay sorted");
    static const std::array<DeviceProcEntry, 61> kDeviceHooks = {{
        DEV_PROC_ENTRY(vkAcquireImageANDROID, kHalAnb),
        DEV_PROC_ENTRY(vkAcquireNextImage2KHR, kSwapchainKhr),
        DEV_PROC_ENTRY(vkAcquireNextImageKHR, kSwapchainKhr),
        DEV_PROC_ENTRY(vkAllocateCommandBuffers, kUpscaleOnly),
        DEV_PROC_ENTRY(vkBeginCommandBuffer, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdBeginRenderPass, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdBeginRenderPass2, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdBeginRenderPass2KHR, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdBeginRendering, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdBeginRenderingKHR, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdBlitImage, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdBlitImage2, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdBlitImage2KHR, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdClearAttachments, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdCopyBufferToImage, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdCopyBufferToImage2, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdCopyBufferToImage2KHR, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdCopyImage, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdCopyImage2, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdCopyImage2KHR, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdCopyImageToBuffer, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdCopyImageToBuffer2, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdCopyImageToBuffer2KHR, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdEndRenderPass, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdEndRenderPass2, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdEndRenderPass2KHR, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdEndRendering, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdEndRenderingKHR, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdNextSubpass, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdNextSubpass2, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdNextSubpass2KHR, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdResolveImage, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdResolveImage2, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdResolveImage2KHR, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdSetScissor, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdSetScissorWithCount, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdSetScissorWithCountEXT, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdSetViewport, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdSetViewportWithCount, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCmdSetViewportWithCountEXT, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCreateCommandPool, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCreateFramebuffer, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCreateImage, kImageLifecycle),
        DEV_PROC_ENTRY(vkCreateImageView, kUpscaleOnly),
        DEV_PROC_ENTRY(vkCreateSwapchainKHR, kSwapchainKhr),
        DEV_PROC_ENTRY(vkDestroyCommandPool, kUpscaleOnly),
        DEV_PROC_ENTRY(vkDestroyDevice, kAlways),
        DEV_PROC_ENTRY(vkDestroyFramebuffer, kUpscaleOnly),
        DEV_PROC_ENTRY(vkDestroyImage, kImageLifecycle),
        DEV_PROC_ENTRY(vkDestroyImageView, kUpscaleOnly),
        DEV_PROC_ENTRY(vkDestroySwapchainKHR, kSwapchainKhr),
        DEV_PROC_ENTRY(vkFreeCommandBuffers, kUpscaleOnly),
        DEV_PROC_ENTRY(vkGetDeviceQueue, kAlways),
        DEV_PROC_ENTRY(vkGetDeviceQueue2, kAlways),
        DEV_PROC_ENTRY(vkGetSwapchainGrallocUsage2ANDROID, kHalAnb),
        DEV_PROC_ENTRY(vkGetSwapchainGrallocUsageANDROID, kHalAnb),
        DEV_PROC_ENTRY(vkGetSwapchainImagesKHR, kSwapchainKhr),
        DEV_PROC_ENTRY(vkQueuePresentKHR, kSwapchainKhr),
        DEV_PROC_ENTRY(vkQueueSignalReleaseImageANDROID, kHalAnb),
        DEV_PROC_ENTRY(vkResetCommandBuffer, kUpscaleOnly),
        DEV_PROC_ENTRY(vkResetCommandPool, kUpscaleOnly),
    }};
    auto it = std::lower_bound(
        kDeviceHooks.begin(),
        kDeviceHooks.end(),
        name,
        [](const DeviceProcEntry& entry, const char* key) {
            return std::strcmp(entry.name, key) < 0;
        });
    if (it == kDeviceHooks.end() || std::strcmp(it->name, name) != 0) {
        return nullptr;
    }
    if (dev != nullptr) {
        switch (it->kind) {
            case DeviceHookKind::kAlways:
                return it->fn;
            case DeviceHookKind::kSwapchainKhr:
                return dev->hasSwapchainExt ? it->fn : nullptr;
            case DeviceHookKind::kHalAnb:
                return dev->hasNativeBufferExt ? it->fn : nullptr;
            case DeviceHookKind::kImageLifecycle:
                return (dev->hasNativeBufferExt || dev->canEverUpscale) ? it->fn : nullptr;
            case DeviceHookKind::kUpscaleOnly:
                return dev->canEverUpscale ? it->fn : nullptr;
        }
    }
    return it->fn;
}

PFN_vkVoidFunction LookupPhysicalDeviceHook(const char* name) {
    static constexpr std::array<const char*, 8> kPhysHookNames = {{
        "vkCreateDevice",
        "vkEnumerateDeviceExtensionProperties",
        "vkGetPhysicalDeviceFeatures2",
        "vkGetPhysicalDeviceFeatures2KHR",
        "vkGetPhysicalDeviceProperties2",
        "vkGetPhysicalDeviceProperties2KHR",
        "vkGetPhysicalDeviceSurfaceCapabilities2KHR",
        "vkGetPhysicalDeviceSurfaceCapabilitiesKHR",
    }};
    static_assert(IsNameTableSorted(kPhysHookNames), "kPhysHooks must stay sorted");
    static const std::array<ProcEntry, 8> kPhysHooks = {{
        PROC_ENTRY(vkCreateDevice),
        PROC_ENTRY(vkEnumerateDeviceExtensionProperties),
        PROC_ENTRY(vkGetPhysicalDeviceFeatures2),
        PROC_ENTRY(vkGetPhysicalDeviceFeatures2KHR),
        PROC_ENTRY(vkGetPhysicalDeviceProperties2),
        PROC_ENTRY(vkGetPhysicalDeviceProperties2KHR),
        PROC_ENTRY(vkGetPhysicalDeviceSurfaceCapabilities2KHR),
        PROC_ENTRY(vkGetPhysicalDeviceSurfaceCapabilitiesKHR),
    }};
    return FindSortedProc(kPhysHooks, name);
}

PFN_vkVoidFunction LookupGlobalOnlyEntry(const char* name) {
    static constexpr std::array<const char*, 7> kGlobalNames = {{
        "vkCreateInstance",
        "vkEnumerateInstanceExtensionProperties",
        "vkEnumerateInstanceLayerProperties",
        "vkEnumerateInstanceVersion",
        "vk_icdGetInstanceProcAddr",
        "vk_icdGetPhysicalDeviceProcAddr",
        "vk_icdNegotiateLoaderICDInterfaceVersion",
    }};
    static_assert(IsNameTableSorted(kGlobalNames), "kGlobalEntries must stay sorted");
    static const std::array<ProcEntry, 7> kGlobalEntries = {{
        LOCAL_PROC_ENTRY(vkCreateInstance),
        LOCAL_PROC_ENTRY(vkEnumerateInstanceExtensionProperties),
        LOCAL_PROC_ENTRY(vkEnumerateInstanceLayerProperties),
        LOCAL_PROC_ENTRY(vkEnumerateInstanceVersion),
        LOCAL_PROC_ENTRY(vk_icdGetInstanceProcAddr),
        LOCAL_PROC_ENTRY(vk_icdGetPhysicalDeviceProcAddr),
        LOCAL_PROC_ENTRY(vk_icdNegotiateLoaderICDInterfaceVersion),
    }};
    return FindSortedProc(kGlobalEntries, name);
}

#undef PROC_ENTRY
#undef LOCAL_PROC_ENTRY

PFN_vkVoidFunction DispatchGetInstanceProcAddr(VkInstance instance, const char* pName) {
    EnsureBackendLoaded();
    if (!pName) {
        return nullptr;
    }

    if (std::strcmp(pName, "vkGetInstanceProcAddr") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(&vkGetInstanceProcAddr);
    }

    if (PFN_vkVoidFunction globalFn = LookupGlobalOnlyEntry(pName)) {
        // Per Vulkan spec, global-only commands return NULL when instance != VK_NULL_HANDLE.
        if (instance != VK_NULL_HANDLE) {
            return nullptr;
        }
        if (std::strcmp(pName, "vkEnumerateInstanceVersion") == 0 &&
            !gBackend.enumInstanceVersion) {
            return nullptr;
        }
        return globalFn;
    }

    const PFN_vkVoidFunction realFn = QueryBackendInstanceProc(instance, pName);
    if (!realFn) {
        return nullptr;
    }

    if (std::strcmp(pName, "vkGetDeviceProcAddr") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(&vkGetDeviceProcAddr);
    }
    if (std::strcmp(pName, "vkDestroyInstance") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(&Hook_vkDestroyInstance);
    }
    if (std::strcmp(pName, "vkEnumeratePhysicalDevices") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(&Hook_vkEnumeratePhysicalDevices);
    }
    if (std::strcmp(pName, "vkEnumeratePhysicalDeviceGroups") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(&Hook_vkEnumeratePhysicalDeviceGroups);
    }
    if (std::strcmp(pName, "vkEnumeratePhysicalDeviceGroupsKHR") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(&Hook_vkEnumeratePhysicalDeviceGroupsKHR);
    }

    if (PFN_vkVoidFunction pdHook = LookupPhysicalDeviceHook(pName)) {
        return pdHook;
    }
    if (PFN_vkVoidFunction devHook = LookupDeviceHook(pName, nullptr)) {
        return devHook;
    }

    return realFn;
}

int RadvFsrHalClose(hw_device_t* dev) {
    if (!dev) {
        return -EINVAL;
    }
    auto* halDev = reinterpret_cast<hwvulkan_device_t*>(dev);
    std::free(halDev);
    return 0;
}

int RadvFsrHalOpen(const hw_module_t* mod, const char* id, hw_device_t** dev) {
    if (mod != &HMI.common || !id || std::strcmp(id, radv_fsr::kHwVulkanDevice0) != 0 || !dev) {
        return -EINVAL;
    }
    *dev = nullptr;

    EnsureBackendLoaded();
    if (!gBackend.handle || !gBackend.createInstance ||
        (!gBackend.getInstanceProcAddr && !gBackend.icdGetInstanceProcAddr)) {
        radv_fsr::LogError("HAL open failed: backend libvulkan_radeon.so unavailable");
        return -ENODEV;
    }

    auto* halDev = static_cast<hwvulkan_device_t*>(std::calloc(1, sizeof(hwvulkan_device_t)));
    if (!halDev) {
        return -ENOMEM;
    }

    halDev->common.tag = radv_fsr::kHardwareDeviceTag;
    halDev->common.version = radv_fsr::kHwVulkanDeviceApiVersion01;
    halDev->common.module = &HMI.common;
    halDev->common.close = &RadvFsrHalClose;
    halDev->EnumerateInstanceExtensionProperties = &vkEnumerateInstanceExtensionProperties;
    halDev->CreateInstance = &vkCreateInstance;
    halDev->GetInstanceProcAddr = &vkGetInstanceProcAddr;

    *dev = &halDev->common;
    radv_fsr::LogInfo("HAL open('vk0') succeeded using backend '%s'", gBackend.loadedPath.c_str());
    return 0;
}

}  // namespace

extern "C" {

SHIM_EXPORT VKAPI_ATTR VkResult VKAPI_CALL
vk_icdNegotiateLoaderICDInterfaceVersion(uint32_t* pSupportedVersion) {
    EnsureBackendLoaded();
    if (!pSupportedVersion) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    if (gBackend.icdNegotiateVersion) {
        return gBackend.icdNegotiateVersion(pSupportedVersion);
    }
    *pSupportedVersion = std::min(*pSupportedVersion, 5u);
    return VK_SUCCESS;
}

SHIM_EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL
vk_icdGetInstanceProcAddr(VkInstance instance, const char* pName) {
    return DispatchGetInstanceProcAddr(instance, pName);
}

SHIM_EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL
vk_icdGetPhysicalDeviceProcAddr(VkInstance instance, const char* pName) {
    EnsureBackendLoaded();
    if (!pName) {
        return nullptr;
    }
    PFN_vkVoidFunction realFn = nullptr;
    if (gBackend.icdGetPhysicalDeviceProcAddr) {
        realFn = gBackend.icdGetPhysicalDeviceProcAddr(instance, pName);
    } else {
        realFn = QueryBackendInstanceProc(instance, pName);
    }
    if (!realFn) {
        return nullptr;
    }
    if (PFN_vkVoidFunction pdHook = LookupPhysicalDeviceHook(pName)) {
        return pdHook;
    }
    return realFn;
}

SHIM_EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL
vkGetInstanceProcAddr(VkInstance instance, const char* pName) {
    return DispatchGetInstanceProcAddr(instance, pName);
}

SHIM_EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL
vkGetDeviceProcAddr(VkDevice device, const char* pName) {
    if (device == VK_NULL_HANDLE || !pName) {
        return nullptr;
    }
    auto devState = radv_fsr::DispatchTable::Instance().GetDevice(device);
    if (!devState || !devState->getDeviceProcAddr) {
        return nullptr;
    }
    const PFN_vkVoidFunction realFn = devState->getDeviceProcAddr(device, pName);
    if (!realFn) {
        return nullptr;
    }
    if (std::strcmp(pName, "vkGetDeviceProcAddr") == 0) {
        return reinterpret_cast<PFN_vkVoidFunction>(&vkGetDeviceProcAddr);
    }
    if (PFN_vkVoidFunction devHook = LookupDeviceHook(pName, devState.get())) {
        return devHook;
    }
    return realFn;
}

SHIM_EXPORT VKAPI_ATTR VkResult VKAPI_CALL vkCreateInstance(
    const VkInstanceCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkInstance* pInstance) {
    EnsureBackendLoaded();
    if (!gBackend.createInstance || !pCreateInfo || !pInstance) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    const VkResult res = gBackend.createInstance(pCreateInfo, pAllocator, pInstance);
    if (res != VK_SUCCESS || *pInstance == VK_NULL_HANDLE) {
        return res;
    }

    auto instState = std::make_shared<radv_fsr::InstanceState>();
    instState->instance = *pInstance;
    instState->apiVersion = (pCreateInfo->pApplicationInfo &&
                             pCreateInfo->pApplicationInfo->apiVersion != 0)
                                ? pCreateInfo->pApplicationInfo->apiVersion
                                : VK_API_VERSION_1_0;
    if (pCreateInfo->ppEnabledExtensionNames != nullptr) {
        for (uint32_t i = 0; i < pCreateInfo->enabledExtensionCount; ++i) {
            const char* ext = pCreateInfo->ppEnabledExtensionNames[i];
            if (ext != nullptr &&
                std::strcmp(ext, VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME) == 0) {
                instState->hasGetPhysicalDeviceProperties2Ext = true;
                break;
            }
        }
    }

    LoadInstanceFn(*pInstance, "vkDestroyInstance", instState->destroyInstance);
    LoadInstanceFn(*pInstance, "vkEnumeratePhysicalDevices", instState->enumeratePhysicalDevices);
    LoadInstanceFn(*pInstance,
                   "vkEnumeratePhysicalDeviceGroups",
                   instState->enumeratePhysicalDeviceGroups);
    LoadInstanceFn(*pInstance,
                   "vkEnumeratePhysicalDeviceGroupsKHR",
                   instState->enumeratePhysicalDeviceGroupsKHR);
    LoadInstanceFn(*pInstance,
                   "vkEnumerateDeviceExtensionProperties",
                   instState->enumerateDeviceExtensionProperties);
    LoadInstanceFn(*pInstance, "vkCreateDevice", instState->createDevice);
    LoadInstanceFn(
        *pInstance, "vkGetPhysicalDeviceProperties", instState->getPhysicalDeviceProperties);
    LoadInstanceFn(
        *pInstance, "vkGetPhysicalDeviceProperties2", instState->getPhysicalDeviceProperties2);
    LoadInstanceFn(
        *pInstance, "vkGetPhysicalDeviceProperties2KHR", instState->getPhysicalDeviceProperties2KHR);
    LoadInstanceFn(
        *pInstance, "vkGetPhysicalDeviceFeatures", instState->getPhysicalDeviceFeatures);
    LoadInstanceFn(
        *pInstance, "vkGetPhysicalDeviceFeatures2", instState->getPhysicalDeviceFeatures2);
    LoadInstanceFn(
        *pInstance, "vkGetPhysicalDeviceFeatures2KHR", instState->getPhysicalDeviceFeatures2KHR);
    LoadInstanceFn(*pInstance,
                   "vkGetPhysicalDeviceMemoryProperties",
                   instState->getPhysicalDeviceMemoryProperties);
    LoadInstanceFn(*pInstance,
                   "vkGetPhysicalDeviceFormatProperties",
                   instState->getPhysicalDeviceFormatProperties);
    LoadInstanceFn(*pInstance,
                   "vkGetPhysicalDeviceQueueFamilyProperties",
                   instState->getPhysicalDeviceQueueFamilyProperties);
    LoadInstanceFn(*pInstance,
                   "vkGetPhysicalDeviceSurfaceCapabilitiesKHR",
                   instState->getPhysicalDeviceSurfaceCapabilitiesKHR);
    LoadInstanceFn(*pInstance,
                   "vkGetPhysicalDeviceSurfaceCapabilities2KHR",
                   instState->getPhysicalDeviceSurfaceCapabilities2KHR);
    LoadInstanceFn(*pInstance, "vkGetDeviceProcAddr", instState->getDeviceProcAddr);

    radv_fsr::DispatchTable::Instance().AddInstance(std::move(instState));
    return VK_SUCCESS;
}

SHIM_EXPORT VKAPI_ATTR VkResult VKAPI_CALL vkEnumerateInstanceExtensionProperties(
    const char* pLayerName,
    uint32_t* pPropertyCount,
    VkExtensionProperties* pProperties) {
    EnsureBackendLoaded();
    if (!gBackend.enumInstanceExtensionProperties) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    return gBackend.enumInstanceExtensionProperties(pLayerName, pPropertyCount, pProperties);
}

SHIM_EXPORT VKAPI_ATTR VkResult VKAPI_CALL vkEnumerateInstanceLayerProperties(
    uint32_t* pPropertyCount,
    VkLayerProperties* pProperties) {
    EnsureBackendLoaded();
    if (gBackend.enumInstanceLayerProperties) {
        return gBackend.enumInstanceLayerProperties(pPropertyCount, pProperties);
    }
    if (!pPropertyCount) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    *pPropertyCount = 0;
    return VK_SUCCESS;
}

SHIM_EXPORT VKAPI_ATTR VkResult VKAPI_CALL
vkEnumerateInstanceVersion(uint32_t* pApiVersion) {
    EnsureBackendLoaded();
    if (!pApiVersion) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    if (gBackend.enumInstanceVersion) {
        return gBackend.enumInstanceVersion(pApiVersion);
    }
    *pApiVersion = VK_API_VERSION_1_0;
    return VK_SUCCESS;
}

}  // extern "C"
