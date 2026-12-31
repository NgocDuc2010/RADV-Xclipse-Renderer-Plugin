#pragma once

#include "xclipse_detect.h"

#include <sys/stat.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace radv_fsr {

void LogInfo(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void LogWarn(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void LogError(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

struct ConfigValues {
    bool enable = true;
    float scale = 0.67f;
    float sharpness = 0.80f;
    bool fp16 = true;
    bool safeRt = false;
};

struct ConfigSnapshot {
    bool enable = true;
    float scale = 0.67f;
    float sharpness = 0.80f;
    bool fp16 = true;
    bool safeRt = false;
    uint64_t generation = 1;
};

class ConfigManager {
public:
    static ConfigManager& Instance();

    void Initialize();
    void ApplyDriverEnvFromConfig();
    void PollHotReload();
    void RefreshShaderCacheTelemetry();
    void RefineChipFromVulkan(uint32_t vendorId, uint32_t deviceId, const char* deviceName);

    ConfigSnapshot Snapshot() const;
    bool IsEnabled() const;
    bool Fp16Enabled() const;
    bool SafeRtEnabled() const;
    XclipseChip DetectedChip() const;
    const std::string& ConfigPath() const;

private:
    ConfigManager() = default;

    bool ParseConfigFile(const char* path,
                         const ConfigValues& base,
                         ConfigValues& out,
                         struct stat* outStat = nullptr,
                         uint64_t* outContentHash = nullptr) const;
    void ApplyParsedValues(const ConfigValues& next, bool logChange);
    void PublishSnapshotLocked(const ConfigValues& vals, uint64_t gen);
    void ProcessShaderCacheIfNeeded();
    void WriteTelemetryForActiveCache(uint64_t appliedEpoch, const std::string& activeCacheDir,
                                      const std::string& hostPkg) const;

    std::once_flag initOnce_;
    std::once_flag envOnce_;
    std::once_flag cacheOnce_;
    std::atomic<bool> initialized_{false};
    ConfigValues chipDefaults_;
    ConfigValues envBaseline_;
    bool envHasScale_ = false;
    bool envHasSharpness_ = false;
    bool envHasSafeRt_ = false;
    std::string cfgPath_;
    std::string cachedWritableCacheDir_;
    std::string cachedHostPkg_;
    std::atomic<uint64_t> appliedClearEpoch_{0};
    std::atomic<XclipseChip> detectedChip_{XclipseChip::kUnknown};
    std::atomic<uint64_t> requestedClearEpoch_{0};

    mutable std::mutex configMutex_;
    ConfigValues lockedValues_;
    uint64_t lockedGeneration_ = 1;

    std::atomic<uint64_t> snapshotSeq_{0};
    std::atomic<bool> enable_{true};
    std::atomic<bool> fp16_{true};
    std::atomic<bool> safeRt_{false};
    std::atomic<uint32_t> scaleBits_{0x3f2b851fu};      // 0.67f
    std::atomic<uint32_t> sharpnessBits_{0x3f4ccccdu};  // 0.80f
    std::atomic<uint64_t> generation_{1};

    std::mutex reloadMutex_;
    std::atomic<int64_t> lastPollNs_{0};
    int64_t lastMtimeNs_ = -1;
    int64_t lastCtimeNs_ = -1;
    int64_t lastFileSize_ = -1;
    uint64_t lastInode_ = 0;
    uint64_t lastContentHash_ = 0;
    bool hasLastContentHash_ = false;
    bool postSecondHashVerified_ = false;
};

}  // namespace radv_fsr
