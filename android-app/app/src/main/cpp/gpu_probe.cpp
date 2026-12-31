#include <dirent.h>
#include <dlfcn.h>
#include <jni.h>
#include <sys/stat.h>
#include <sys/system_properties.h>
#include <unistd.h>
#include <vulkan/vulkan.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

using PFN_vk_icdNegotiateLoaderICDInterfaceVersion = VkResult(VKAPI_PTR*)(uint32_t*);
using PFN_vk_icdGetInstanceProcAddr = PFN_vkVoidFunction(VKAPI_PTR*)(VkInstance, const char*);

constexpr uint32_t kProbeHwModuleTag = 0x48574D54u;          // 'HWMT'
constexpr uint32_t kProbeHwDeviceTag = 0x48574454u;          // 'HWDT'
constexpr uint32_t kProbeHwVulkanDeviceApi01 = 0x00010000u;  // HARDWARE_DEVICE_API_VERSION_2(0,1,0)

struct ProbeHwModule;
struct ProbeHwDevice;

struct ProbeHwModuleMethods {
    int (*open)(const ProbeHwModule* module, const char* id, ProbeHwDevice** device);
};

struct ProbeHwModule {
    uint32_t tag;
    uint16_t module_api_version;
    uint16_t hal_api_version;
    const char* id;
    const char* name;
    const char* author;
    ProbeHwModuleMethods* methods;
    void* dso;
#ifdef __LP64__
    uint64_t reserved[32 - 7];
#else
    uint32_t reserved[32 - 7];
#endif
};

struct ProbeHwDevice {
    uint32_t tag;
    uint32_t version;
    ProbeHwModule* module;
#ifdef __LP64__
    uint64_t reserved[12];
#else
    uint32_t reserved[12];
#endif
    int (*close)(ProbeHwDevice* device);
};

struct ProbeHwVulkanDevice {
    ProbeHwDevice common;
    PFN_vkEnumerateInstanceExtensionProperties EnumerateInstanceExtensionProperties;
    PFN_vkCreateInstance CreateInstance;
    PFN_vkGetInstanceProcAddr GetInstanceProcAddr;
};

#ifdef __LP64__
static_assert(sizeof(ProbeHwModule) == 248, "ProbeHwModule LP64 ABI mismatch");
static_assert(sizeof(ProbeHwDevice) == 120, "ProbeHwDevice LP64 ABI mismatch");
static_assert(sizeof(ProbeHwVulkanDevice) == 144, "ProbeHwVulkanDevice LP64 ABI mismatch");
#endif

struct NativeLibStatus {
    std::string name;
    bool present = false;
    uint64_t sizeBytes = 0;
    bool elfValid = false;
    bool aligned16Kb = false;
    bool exportsVerified = false;
    bool loaded = false;
};

struct VulkanProbeData {
    bool available = false;
    std::string error;
    std::string instanceApiVersion;
    std::string deviceApiVersion;
    std::string deviceName;
    std::string driverName;
    std::string driverInfo;
    uint32_t vendorId = 0;
    uint32_t deviceId = 0;
    bool shaderFloat16 = false;
    bool hasFp16Int8Ext = false;
    bool hasRayTracingPipeline = false;
    bool hasAccelStruct = false;
};

std::string EscapeJson(const std::string& input) {
    auto appendUtf16Escape = [](std::string& dst, uint32_t cp) {
        char buf[16];
        if (cp <= 0xFFFFu) {
            std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(cp));
            dst += buf;
        } else {
            const uint32_t adj = cp - 0x10000u;
            const uint32_t hi = 0xD800u + (adj >> 10);
            const uint32_t lo = 0xDC00u + (adj & 0x3FFu);
            std::snprintf(
                buf, sizeof(buf), "\\u%04x\\u%04x", static_cast<unsigned int>(hi), static_cast<unsigned int>(lo));
            dst += buf;
        }
    };

    std::string out;
    out.reserve(input.size() + 16);
    size_t i = 0;
    const size_t n = input.size();
    while (i < n) {
        const unsigned char c = static_cast<unsigned char>(input[i]);
        switch (c) {
            case '"':
                out += "\\\"";
                ++i;
                break;
            case '\\':
                out += "\\\\";
                ++i;
                break;
            case '\b':
                out += "\\b";
                ++i;
                break;
            case '\f':
                out += "\\f";
                ++i;
                break;
            case '\n':
                out += "\\n";
                ++i;
                break;
            case '\r':
                out += "\\r";
                ++i;
                break;
            case '\t':
                out += "\\t";
                ++i;
                break;
            default:
                if (c < 0x20u || c == 0x7Fu) {
                    appendUtf16Escape(out, c);
                    ++i;
                } else if (c < 0x80u) {
                    out.push_back(static_cast<char>(c));
                    ++i;
                } else {
                    // Decode UTF-8 into ASCII \uXXXX escapes so JNI NewStringUTF (MUTF-8) never aborts.
                    uint32_t cp = 0xFFFDu;
                    size_t step = 1;
                    if ((c & 0xE0u) == 0xC0u && i + 1 < n) {
                        const unsigned char c1 = static_cast<unsigned char>(input[i + 1]);
                        if ((c1 & 0xC0u) == 0x80u) {
                            const uint32_t v = ((static_cast<uint32_t>(c) & 0x1Fu) << 6) |
                                               (static_cast<uint32_t>(c1) & 0x3Fu);
                            if (v >= 0x80u) {
                                cp = v;
                                step = 2;
                            }
                        }
                    } else if ((c & 0xF0u) == 0xE0u && i + 2 < n) {
                        const unsigned char c1 = static_cast<unsigned char>(input[i + 1]);
                        const unsigned char c2 = static_cast<unsigned char>(input[i + 2]);
                        if ((c1 & 0xC0u) == 0x80u && (c2 & 0xC0u) == 0x80u) {
                            const uint32_t v = ((static_cast<uint32_t>(c) & 0x0Fu) << 12) |
                                               ((static_cast<uint32_t>(c1) & 0x3Fu) << 6) |
                                               (static_cast<uint32_t>(c2) & 0x3Fu);
                            if (v >= 0x800u && !(v >= 0xD800u && v <= 0xDFFFu)) {
                                cp = v;
                                step = 3;
                            }
                        }
                    } else if ((c & 0xF8u) == 0xF0u && i + 3 < n) {
                        const unsigned char c1 = static_cast<unsigned char>(input[i + 1]);
                        const unsigned char c2 = static_cast<unsigned char>(input[i + 2]);
                        const unsigned char c3 = static_cast<unsigned char>(input[i + 3]);
                        if ((c1 & 0xC0u) == 0x80u && (c2 & 0xC0u) == 0x80u &&
                            (c3 & 0xC0u) == 0x80u) {
                            const uint32_t v = ((static_cast<uint32_t>(c) & 0x07u) << 18) |
                                               ((static_cast<uint32_t>(c1) & 0x3Fu) << 12) |
                                               ((static_cast<uint32_t>(c2) & 0x3Fu) << 6) |
                                               (static_cast<uint32_t>(c3) & 0x3Fu);
                            if (v >= 0x10000u && v <= 0x10FFFFu) {
                                cp = v;
                                step = 4;
                            }
                        }
                    }
                    appendUtf16Escape(out, cp);
                    i += step;
                }
                break;
        }
    }
    return out;
}

std::string FormatApiVersion(uint32_t v) {
    char buf[32];
    std::snprintf(
        buf,
        sizeof(buf),
        "%u.%u.%u",
        VK_API_VERSION_MAJOR(v),
        VK_API_VERSION_MINOR(v),
        VK_API_VERSION_PATCH(v));
    return std::string(buf);
}

std::string FormatHex32(uint32_t v) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "0x%04X", v);
    return std::string(buf);
}

uint16_t ReadLe16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t ReadLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

uint64_t ReadLe64(const uint8_t* p) {
    return static_cast<uint64_t>(ReadLe32(p)) | (static_cast<uint64_t>(ReadLe32(p + 4)) << 32);
}

bool ValidateElf64Aarch64And16Kb(const std::string& fullPath,
                                 uint64_t& outSize,
                                 bool& outElfValid,
                                 bool& outAligned16Kb) {
    outElfValid = false;
    outAligned16Kb = false;

    struct stat st {};
    if (stat(fullPath.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
        outSize = 0;
        return false;
    }
    if (st.st_size < 64) {
        outSize = (st.st_size > 0) ? static_cast<uint64_t>(st.st_size) : 0ULL;
        return false;
    }
    outSize = static_cast<uint64_t>(st.st_size);

    FILE* fp = std::fopen(fullPath.c_str(), "rb");
    if (!fp) {
        return false;
    }
    uint8_t hdr[64]{};
    const size_t n = std::fread(hdr, 1, sizeof(hdr), fp);
    if (n < sizeof(hdr)) {
        std::fclose(fp);
        return false;
    }
    if (hdr[0] != 0x7F || hdr[1] != 'E' || hdr[2] != 'L' || hdr[3] != 'F') {
        std::fclose(fp);
        return false;
    }
    if (hdr[4] != 2 || hdr[5] != 1) {  // ELFCLASS64 + ELFDATA2LSB
        std::fclose(fp);
        return false;
    }
    const uint16_t eType = ReadLe16(hdr + 16);
    const uint16_t eMachine = ReadLe16(hdr + 18);
    outElfValid = (eType == 3 && eMachine == 183);  // ET_DYN + EM_AARCH64
    if (!outElfValid) {
        std::fclose(fp);
        return false;
    }

    const uint64_t ePhoff = ReadLe64(hdr + 32);
    const uint16_t ePhentsize = ReadLe16(hdr + 54);
    const uint16_t ePhnum = ReadLe16(hdr + 56);
    const uint64_t tableSize = static_cast<uint64_t>(ePhentsize) * static_cast<uint64_t>(ePhnum);
    if (ePhentsize < 56 || ePhnum == 0 || tableSize > 4ULL * 1024ULL * 1024ULL ||
        ePhoff > outSize || tableSize > outSize - ePhoff) {
        outElfValid = false;
        std::fclose(fp);
        return false;
    }

    int loadCount = 0;
    bool allAligned = true;
    bool readOk = false;
    if (std::fseek(fp, static_cast<long>(ePhoff), SEEK_SET) == 0) {
        std::vector<uint8_t> phTable(static_cast<size_t>(tableSize));
        if (std::fread(phTable.data(), 1, phTable.size(), fp) == phTable.size()) {
            readOk = true;
            constexpr uint64_t kPage16K = 0x4000ULL;
            for (uint16_t i = 0; i < ePhnum; ++i) {
                const uint8_t* ph = phTable.data() + static_cast<size_t>(i) * ePhentsize;
                const uint32_t pType = ReadLe32(ph);
                if (pType == 1) {  // PT_LOAD
                    ++loadCount;
                    const uint64_t pOffset = ReadLe64(ph + 8);
                    const uint64_t pVaddr = ReadLe64(ph + 16);
                    const uint64_t pAlign = ReadLe64(ph + 48);
                    if (pAlign < kPage16K || (pAlign & (kPage16K - 1ULL)) != 0ULL ||
                        (pAlign & (pAlign - 1ULL)) != 0ULL ||
                        (pOffset & (kPage16K - 1ULL)) != (pVaddr & (kPage16K - 1ULL))) {
                        allAligned = false;
                        break;
                    }
                }
            }
        }
    }
    outElfValid = (readOk && loadCount > 0);
    outAligned16Kb = (outElfValid && allAligned);

    std::fclose(fp);
    return outElfValid;
}

std::string TrimAscii(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

bool IsPlaceholderField(const std::string& s) {
    if (s.empty()) {
        return true;
    }
    std::string lower;
    lower.reserve(s.size());
    for (unsigned char c : s) {
        lower.push_back(static_cast<char>(std::tolower(c)));
    }
    return lower == "unknown" || lower == "default" || lower == "n/a" || lower == "none";
}

void ProbeCpuInfo(std::string& outHardware, int& outCores) {
    long cores = sysconf(_SC_NPROCESSORS_CONF);
    outCores = (cores > 0 && cores < 256) ? static_cast<int>(cores) : 0;

    FILE* fp = std::fopen("/proc/cpuinfo", "r");
    if (!fp) {
        return;
    }
    std::string hardware;
    std::string modelName;
    std::string processor;
    char line[256];
    while (std::fgets(line, sizeof(line), fp) != nullptr) {
        std::string s(line);
        const size_t colon = s.find(':');
        if (colon == std::string::npos) {
            continue;
        }
        const std::string key = TrimAscii(s.substr(0, colon));
        const std::string val = TrimAscii(s.substr(colon + 1));
        if (IsPlaceholderField(val)) {
            continue;
        }
        if (key == "Hardware" && hardware.empty()) {
            hardware = val;
        } else if (key == "model name" && modelName.empty()) {
            modelName = val;
        } else if (key == "Processor" && processor.empty()) {
            processor = val;
        }
    }
    std::fclose(fp);
    if (!hardware.empty()) {
        outHardware = std::move(hardware);
    } else if (!modelName.empty()) {
        outHardware = std::move(modelName);
    } else if (!processor.empty()) {
        outHardware = std::move(processor);
    }
}

std::string ReadSysfsGpuModel() {
    FILE* fp = std::fopen("/sys/kernel/gpu/gpu_model", "r");
    if (!fp) {
        return {};
    }
    char buf[160]{};
    std::string out;
    if (std::fgets(buf, sizeof(buf), fp) != nullptr) {
        out = TrimAscii(buf);
    }
    std::fclose(fp);
    return out;
}

std::string ReadSocProps() {
    const char* propNames[] = {
        "ro.soc.model",
        "ro.hardware.vulkan",
        "ro.hardware",
        "ro.boot.hardware",
        "ro.hardware.chipname",
        "ro.board.platform",
        "ro.product.board",
    };
    std::string combined;
    char buf[PROP_VALUE_MAX]{};
    for (const char* name : propNames) {
        const int len = __system_property_get(name, buf);
        if (len > 0) {
            std::string val = TrimAscii(std::string(buf, static_cast<size_t>(len)));
            if (!IsPlaceholderField(val)) {
                if (!combined.empty()) {
                    combined += ' ';
                }
                combined += val;
            }
        }
    }
    return combined;
}

void* OpenLibraryCached(const std::string& path, int flags) {
    static std::mutex cacheMutex;
    static std::unordered_map<std::string, void*> handleCache;
    std::lock_guard<std::mutex> lock(cacheMutex);
    auto it = handleCache.find(path);
    if (it != handleCache.end()) {
        return it->second;
    }
    dlerror();
    void* handle = dlopen(path.c_str(), flags);
    if (handle != nullptr) {
        handleCache.emplace(path, handle);
    }
    return handle;
}

std::vector<NativeLibStatus> ScanNativeLibs(const std::string& libDir) {
    const std::vector<std::string> expected = {
        "libvulkan_radeon.so",
        "libvulkan_radv_fsr.so",
        "libhardware.so",
        "libgpu_probe.so",
    };

    std::vector<std::string> names = expected;
    if (!libDir.empty()) {
        DIR* dir = opendir(libDir.c_str());
        if (dir) {
            while (struct dirent* ent = readdir(dir)) {
                std::string fname(ent->d_name);
                if (fname.size() > 3 && fname.compare(fname.size() - 3, 3, ".so") == 0) {
                    if (std::find(names.begin(), names.end(), fname) == names.end()) {
                        names.push_back(std::move(fname));
                    }
                }
            }
            closedir(dir);
        }
    }

    std::vector<NativeLibStatus> results;
    results.reserve(names.size());
    for (const auto& name : names) {
        NativeLibStatus status;
        status.name = name;
        if (!libDir.empty()) {
            const std::string path = libDir + "/" + name;
            ValidateElf64Aarch64And16Kb(path, status.sizeBytes, status.elfValid, status.aligned16Kb);
            status.present = (status.sizeBytes > 0u);
            if (status.elfValid && name == "libvulkan_radv_fsr.so") {
                // Intentionally kept open without dlclose() to avoid TLS teardown issues.
                void* h = OpenLibraryCached(path, RTLD_NOW | RTLD_LOCAL);
                if (h) {
                    const char* kRequiredShimExports[] = {
                        "HMI",
                        "vk_icdNegotiateLoaderICDInterfaceVersion",
                        "vk_icdGetInstanceProcAddr",
                        "vk_icdGetPhysicalDeviceProcAddr",
                        "vkGetInstanceProcAddr",
                        "vkGetDeviceProcAddr",
                        "vkCreateInstance",
                        "vkEnumerateInstanceExtensionProperties",
                        "vkEnumerateInstanceLayerProperties",
                        "vkEnumerateInstanceVersion",
                    };
                    bool allSymsPresent = true;
                    for (const char* sym : kRequiredShimExports) {
                        if (dlsym(h, sym) == nullptr) {
                            allSymsPresent = false;
                            break;
                        }
                    }
                    auto* hmiMod = reinterpret_cast<const ProbeHwModule*>(dlsym(h, "HMI"));
                    const bool hmiStructValid =
                        (hmiMod != nullptr && hmiMod->tag == kProbeHwModuleTag &&
                         hmiMod->methods != nullptr && hmiMod->methods->open != nullptr);
                    bool halOk = false;
                    if (hmiStructValid) {
                        ProbeHwDevice* dev = nullptr;
                        if (hmiMod->methods->open(hmiMod, "vk0", &dev) == 0 && dev != nullptr) {
                            auto* vkDev = reinterpret_cast<ProbeHwVulkanDevice*>(dev);
                            halOk = (dev->tag == kProbeHwDeviceTag &&
                                     dev->version == kProbeHwVulkanDeviceApi01 &&
                                     vkDev->EnumerateInstanceExtensionProperties != nullptr &&
                                     vkDev->CreateInstance != nullptr &&
                                     vkDev->GetInstanceProcAddr != nullptr);
                            if (dev->close != nullptr) {
                                dev->close(dev);
                            }
                        }
                    }
                    status.exportsVerified = (allSymsPresent && hmiStructValid);
                    status.loaded = (status.exportsVerified && halOk);
                }
            } else if (status.elfValid && name == "libvulkan_radeon.so") {
                void* h = OpenLibraryCached(path, RTLD_NOW | RTLD_LOCAL);
                status.exportsVerified =
                    (h != nullptr && (dlsym(h, "vk_icdGetInstanceProcAddr") != nullptr ||
                                      dlsym(h, "vkGetInstanceProcAddr") != nullptr));
            } else if (status.elfValid && name == "libhardware.so") {
                void* h = OpenLibraryCached(path, RTLD_NOW | RTLD_LOCAL);
                status.exportsVerified =
                    (h != nullptr &&
                     dlsym(h, "hw_get_module") != nullptr &&
                     dlsym(h, "hw_get_module_by_class") != nullptr);
            } else {
                status.exportsVerified = status.elfValid;
                if (name == "libgpu_probe.so" && status.elfValid) {
                    status.loaded = true;
                }
            }
        }
        results.push_back(std::move(status));
    }
    return results;
}

VulkanProbeData ProbeVulkanLibrary(const std::string& path, bool isIcdDirect) {
    VulkanProbeData out;

    void* handle = OpenLibraryCached(path, RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        const char* err = dlerror();
        out.error = err ? err : "dlopen failed";
        return out;
    }

    if (isIcdDirect) {
        auto negotiate = reinterpret_cast<PFN_vk_icdNegotiateLoaderICDInterfaceVersion>(
            dlsym(handle, "vk_icdNegotiateLoaderICDInterfaceVersion"));
        if (negotiate) {
            uint32_t ver = 5;
            if (negotiate(&ver) != VK_SUCCESS) {
                out.error = "ICD interface negotiation failed";
                return out;
            }
        }
    }

    auto getInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
        dlsym(handle, isIcdDirect ? "vk_icdGetInstanceProcAddr" : "vkGetInstanceProcAddr"));
    if (!getInstanceProcAddr && isIcdDirect) {
        getInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
            dlsym(handle, "vkGetInstanceProcAddr"));
    }
    if (!getInstanceProcAddr) {
        out.error = "vkGetInstanceProcAddr symbol missing";
        return out;
    }

    auto enumInstanceVersion = reinterpret_cast<PFN_vkEnumerateInstanceVersion>(
        getInstanceProcAddr(VK_NULL_HANDLE, "vkEnumerateInstanceVersion"));
    uint32_t instanceApi = VK_API_VERSION_1_0;
    if (enumInstanceVersion) {
        if (enumInstanceVersion(&instanceApi) != VK_SUCCESS) {
            instanceApi = VK_API_VERSION_1_0;
        }
    }
    out.instanceApiVersion = FormatApiVersion(instanceApi);

    auto createInstance = reinterpret_cast<PFN_vkCreateInstance>(
        getInstanceProcAddr(VK_NULL_HANDLE, "vkCreateInstance"));
    if (!createInstance) {
        out.error = "vkCreateInstance symbol missing";
        return out;
    }

    const uint32_t tryVersions[] = {
#ifdef VK_API_VERSION_1_4
        VK_API_VERSION_1_4,
#endif
        VK_API_VERSION_1_3,
        VK_API_VERSION_1_2,
        VK_API_VERSION_1_1,
        VK_API_VERSION_1_0,
    };

    VkInstance instance = VK_NULL_HANDLE;
    uint32_t createdApi = VK_API_VERSION_1_0;
    VkResult createRes = VK_ERROR_INITIALIZATION_FAILED;
    for (uint32_t apiVer : tryVersions) {
        VkApplicationInfo appInfo{};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "RADV-Xclipse Probe";
        appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
        appInfo.pEngineName = "RADVProbe";
        appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
        appInfo.apiVersion = apiVer;

        VkInstanceCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        createInfo.pApplicationInfo = &appInfo;

        createRes = createInstance(&createInfo, nullptr, &instance);
        if (createRes == VK_SUCCESS && instance != VK_NULL_HANDLE) {
            createdApi = apiVer;
            break;
        }
        instance = VK_NULL_HANDLE;
    }

    if (instance == VK_NULL_HANDLE) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "vkCreateInstance failed (%d)", static_cast<int>(createRes));
        out.error = buf;
        return out;
    }

    auto destroyInstance = reinterpret_cast<PFN_vkDestroyInstance>(
        getInstanceProcAddr(instance, "vkDestroyInstance"));
    auto enumPhysDevices = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(
        getInstanceProcAddr(instance, "vkEnumeratePhysicalDevices"));
    auto getPhysProps = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(
        getInstanceProcAddr(instance, "vkGetPhysicalDeviceProperties"));
    PFN_vkGetPhysicalDeviceProperties2 getPhysProps2 = nullptr;
    PFN_vkGetPhysicalDeviceFeatures2 getPhysFeatures2 = nullptr;
    if (createdApi >= VK_API_VERSION_1_1) {
        getPhysProps2 = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties2>(
            getInstanceProcAddr(instance, "vkGetPhysicalDeviceProperties2"));
        getPhysFeatures2 = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2>(
            getInstanceProcAddr(instance, "vkGetPhysicalDeviceFeatures2"));
    }
    auto enumDeviceExts = reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(
        getInstanceProcAddr(instance, "vkEnumerateDeviceExtensionProperties"));

    if (!enumPhysDevices || !getPhysProps) {
        out.error = "PhysicalDevice enumeration functions missing";
        if (destroyInstance) {
            destroyInstance(instance, nullptr);
        }
        return out;
    }

    uint32_t devCount = 0;
    VkResult enumRes = enumPhysDevices(instance, &devCount, nullptr);
    if ((enumRes != VK_SUCCESS && enumRes != VK_INCOMPLETE) || devCount == 0) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "No physical devices (%d)", static_cast<int>(enumRes));
        out.error = buf;
        if (destroyInstance) {
            destroyInstance(instance, nullptr);
        }
        return out;
    }

    std::vector<VkPhysicalDevice> devices(devCount);
    const VkResult enumListRes = enumPhysDevices(instance, &devCount, devices.data());
    if ((enumListRes != VK_SUCCESS && enumListRes != VK_INCOMPLETE) || devCount == 0) {
        out.error = "Failed to enumerate physical devices";
        if (destroyInstance) {
            destroyInstance(instance, nullptr);
        }
        return out;
    }

    VkPhysicalDevice chosen = devices[0];
    VkPhysicalDeviceProperties chosenProps{};
    getPhysProps(chosen, &chosenProps);

    if (chosenProps.deviceType != VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU &&
        chosenProps.deviceType != VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
        for (uint32_t i = 1; i < devCount; ++i) {
            VkPhysicalDeviceProperties p{};
            getPhysProps(devices[i], &p);
            if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ||
                p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
                chosen = devices[i];
                chosenProps = p;
                break;
            }
        }
    }

    out.available = true;
    chosenProps.deviceName[sizeof(chosenProps.deviceName) - 1] = '\0';
    out.deviceName = chosenProps.deviceName;
    out.deviceApiVersion = FormatApiVersion(chosenProps.apiVersion);
    out.vendorId = chosenProps.vendorID;
    out.deviceId = chosenProps.deviceID;

    bool hasDriverPropsExt = false;
    if (enumDeviceExts) {
        uint32_t extCount = 0;
        const VkResult extCountRes = enumDeviceExts(chosen, nullptr, &extCount, nullptr);
        if ((extCountRes == VK_SUCCESS || extCountRes == VK_INCOMPLETE) && extCount > 0) {
            std::vector<VkExtensionProperties> exts(extCount);
            const VkResult extListRes = enumDeviceExts(chosen, nullptr, &extCount, exts.data());
            if (extListRes == VK_SUCCESS || extListRes == VK_INCOMPLETE) {
                for (uint32_t i = 0; i < extCount; ++i) {
                    if (std::strcmp(exts[i].extensionName, "VK_KHR_driver_properties") == 0) {
                        hasDriverPropsExt = true;
                    } else if (std::strcmp(exts[i].extensionName, VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME) == 0) {
                        out.hasFp16Int8Ext = true;
                    } else if (std::strcmp(exts[i].extensionName, VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME) == 0 ||
                               std::strcmp(exts[i].extensionName, VK_KHR_RAY_QUERY_EXTENSION_NAME) == 0) {
                        out.hasRayTracingPipeline = true;
                    } else if (std::strcmp(exts[i].extensionName, VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) == 0) {
                        out.hasAccelStruct = true;
                    }
                }
            }
        }
    }

    if ((chosenProps.apiVersion >= VK_API_VERSION_1_2 || hasDriverPropsExt) && getPhysProps2) {
        VkPhysicalDeviceDriverProperties driverProps{};
        driverProps.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;

        VkPhysicalDeviceProperties2 props2{};
        props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        props2.pNext = &driverProps;

        getPhysProps2(chosen, &props2);
        driverProps.driverName[sizeof(driverProps.driverName) - 1] = '\0';
        driverProps.driverInfo[sizeof(driverProps.driverInfo) - 1] = '\0';
        out.driverName = driverProps.driverName;
        out.driverInfo = driverProps.driverInfo;
    }

    if ((chosenProps.apiVersion >= VK_API_VERSION_1_2 || out.hasFp16Int8Ext) && getPhysFeatures2) {
        VkPhysicalDeviceShaderFloat16Int8Features fp16Features{};
        fp16Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES;

        VkPhysicalDeviceFeatures2 features2{};
        features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        features2.pNext = &fp16Features;

        getPhysFeatures2(chosen, &features2);
        out.shaderFloat16 =
            (fp16Features.shaderFloat16 == VK_TRUE && features2.features.shaderInt16 == VK_TRUE);
    }

    if (destroyInstance) {
        destroyInstance(instance, nullptr);
    }
    return out;
}

void AppendProbeJson(std::string& json, const char* key, const VulkanProbeData& d) {
    json += "\"";
    json += key;
    json += "\":{";
    json += "\"available\":";
    json += (d.available ? "true" : "false");
    json += ",\"error\":\"" + EscapeJson(d.error) + "\"";
    json += ",\"instanceApiVersion\":\"" + EscapeJson(d.instanceApiVersion) + "\"";
    json += ",\"deviceApiVersion\":\"" + EscapeJson(d.deviceApiVersion) + "\"";
    json += ",\"deviceName\":\"" + EscapeJson(d.deviceName) + "\"";
    json += ",\"driverName\":\"" + EscapeJson(d.driverName) + "\"";
    json += ",\"driverInfo\":\"" + EscapeJson(d.driverInfo) + "\"";
    json += ",\"vendorId\":\"" + FormatHex32(d.vendorId) + "\"";
    json += ",\"deviceId\":\"" + FormatHex32(d.deviceId) + "\"";
    json += ",\"shaderFloat16\":";
    json += (d.shaderFloat16 ? "true" : "false");
    json += ",\"hasFp16Int8Ext\":";
    json += (d.hasFp16Int8Ext ? "true" : "false");
    json += ",\"hasRayTracingPipeline\":";
    json += (d.hasRayTracingPipeline ? "true" : "false");
    json += ",\"hasAccelStruct\":";
    json += (d.hasAccelStruct ? "true" : "false");
    json += "}";
}

}  // namespace

extern "C" JNIEXPORT jstring JNICALL
Java_com_radvxclipse_renderer_nativeprobe_GpuProbeNative_nativeProbe(
    JNIEnv* env,
    jobject /* thiz */,
    jstring jNativeLibDir) {
    // Serialize probes across Activity recreation and avoid background-thread setenv()
    // (MainActivity.attachBaseContext sets RADV_FSR_IN_PROBE_APP / RADV_FSR_BACKEND_LIB).
    static std::mutex gProbeMutex;
    std::lock_guard<std::mutex> probeLock(gProbeMutex);
    std::string libDir;
    if (jNativeLibDir != nullptr) {
        const char* chars = env->GetStringUTFChars(jNativeLibDir, nullptr);
        if (chars == nullptr || env->ExceptionCheck()) {
            if (chars != nullptr) {
                env->ReleaseStringUTFChars(jNativeLibDir, chars);
            }
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
            }
            return env->NewStringUTF("{}");
        }
        libDir = chars;
        env->ReleaseStringUTFChars(jNativeLibDir, chars);
    }

    std::string cpuHardware;
    int cpuCores = 0;
    ProbeCpuInfo(cpuHardware, cpuCores);
    const std::string sysfsGpuModel = ReadSysfsGpuModel();
    const std::string socProps = ReadSocProps();

    // Probe Android system Vulkan before loading bundled HAL/RADV stubs so system libhardware.so cannot be shadowed.
    // Keep system Vulkan loader open to avoid driver teardown issues on repeated Refresh probes.
    const VulkanProbeData systemProbe = ProbeVulkanLibrary("libvulkan.so", false);

    bool hwLoaded = false;
    VulkanProbeData radvProbe;
    if (!libDir.empty()) {
        const std::string hwPath = libDir + "/libhardware.so";
        hwLoaded = (OpenLibraryCached(hwPath, RTLD_NOW | RTLD_LOCAL) != nullptr);
    }

    std::vector<NativeLibStatus> libs = ScanNativeLibs(libDir);

    if (libDir.empty()) {
        radvProbe.error = "nativeLibraryDir empty";
    } else {
        const std::string radvPath = libDir + "/libvulkan_radeon.so";
        // Do not dlclose() Mesa RADV after probing to avoid bionic TLS teardown issues.
        radvProbe = ProbeVulkanLibrary(radvPath, true);
    }

    int presentCount = 0;
    bool anyUnaligned = false;
    for (auto& lib : libs) {
        if (lib.name == "libhardware.so") {
            lib.loaded = hwLoaded;
        } else if (lib.name == "libvulkan_radeon.so") {
            lib.loaded = radvProbe.available;
        }
        if (lib.present) {
            ++presentCount;
            if (!lib.aligned16Kb) {
                anyUnaligned = true;
            }
        }
    }
    const bool allLibs16KbAligned = (presentCount > 0 && !anyUnaligned);

    std::string json = "{";
    json += "\"nativeLibDir\":\"" + EscapeJson(libDir) + "\",";
    json += "\"cpuHardware\":\"" + EscapeJson(cpuHardware) + "\",";
    json += "\"cpuCores\":" + std::to_string(cpuCores) + ",";
    json += "\"sysfsGpuModel\":\"" + EscapeJson(sysfsGpuModel) + "\",";
    json += "\"socProps\":\"" + EscapeJson(socProps) + "\",";
    json += "\"allLibs16KbAligned\":";
    json += (allLibs16KbAligned ? "true," : "false,");
    AppendProbeJson(json, "systemVulkan", systemProbe);
    json += ",";
    AppendProbeJson(json, "radvVulkan", radvProbe);
    json += ",\"nativeLibs\":[";
    for (size_t i = 0; i < libs.size(); ++i) {
        if (i > 0) {
            json += ",";
        }
        const auto& lib = libs[i];
        json += "{";
        json += "\"name\":\"" + EscapeJson(lib.name) + "\"";
        json += ",\"present\":";
        json += (lib.present ? "true" : "false");
        json += ",\"sizeBytes\":" + std::to_string(lib.sizeBytes);
        json += ",\"elfValid\":";
        json += (lib.elfValid ? "true" : "false");
        json += ",\"aligned16Kb\":";
        json += (lib.aligned16Kb ? "true" : "false");
        json += ",\"exportsVerified\":";
        json += (lib.exportsVerified ? "true" : "false");
        json += ",\"loaded\":";
        json += (lib.loaded ? "true" : "false");
        json += "}";
    }
    json += "]}";

    return env->NewStringUTF(json.c_str());
}
