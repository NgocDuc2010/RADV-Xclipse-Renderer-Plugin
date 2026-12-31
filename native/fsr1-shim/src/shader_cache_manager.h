#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace radv_fsr {

struct CacheStats {
    uint64_t fozBytes = 0;
    uint64_t totalBytes = 0;
    uint32_t fozFiles = 0;
    uint32_t totalFiles = 0;
};

uint64_t ParseUint64Strict(std::string_view sv);
uint64_t ParseCacheLimitBytes(std::string_view maxSizeEnv);
bool IsSafeCacheDirPath(std::string_view dirPath);
bool EnsureWritableDir(const std::string& dirPath);
std::string DetectAppPackageFromCmdline();
std::string ResolveWritableCacheDir(const std::string& cfgPath, const std::string& pkg);
uint64_t ReadClearEpoch(const std::string& cacheDir);
bool WriteClearEpoch(const std::string& cacheDir, uint64_t epoch);
void ClearDirectoryContentsRecursive(const std::string& dirPath, int depth);
void MeasureCacheDirRecursive(const std::string& dirPath,
                              bool insideFozDir,
                              int depth,
                              CacheStats& stats);
void WriteCacheStateTelemetry(const std::string& cfgPath,
                              const std::string& activeCacheDir,
                              const std::string& hostPkg,
                              uint64_t appliedEpoch,
                              uint64_t cacheLimitBytes,
                              const CacheStats& stats);

}  // namespace radv_fsr
