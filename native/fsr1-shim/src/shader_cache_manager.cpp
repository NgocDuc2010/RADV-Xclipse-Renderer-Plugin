#include "shader_cache_manager.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <vector>

namespace radv_fsr {

namespace {

constexpr uint64_t kDefaultCacheLimitBytes = 1024ULL * 1024ULL * 1024ULL;
constexpr const char* kProbePrefix = ".radv_write_probe";
constexpr size_t kProbePrefixLen = 17;

std::string_view TrimSimple(std::string_view sv) {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
        sv.remove_suffix(1);
    }
    return sv;
}

bool EndsWithIgnoreCase(std::string_view text, std::string_view suffix) {
    if (text.size() < suffix.size()) {
        return false;
    }
    const size_t offset = text.size() - suffix.size();
    for (size_t i = 0; i < suffix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(text[offset + i])) !=
            std::tolower(static_cast<unsigned char>(suffix[i]))) {
            return false;
        }
    }
    return true;
}

std::string ParentDirOf(const std::string& filePath) {
    const size_t slash = filePath.find_last_of('/');
    if (slash == std::string::npos || slash == 0) {
        return "";
    }
    return filePath.substr(0, slash);
}

std::string LeafNameOf(std::string_view dirPath) {
    while (dirPath.size() > 1 && dirPath.back() == '/') {
        dirPath.remove_suffix(1);
    }
    const size_t slash = dirPath.find_last_of('/');
    if (slash == std::string_view::npos) {
        return std::string(dirPath);
    }
    return std::string(dirPath.substr(slash + 1));
}

}  // namespace

uint64_t ParseUint64Strict(std::string_view sv) {
    std::string_view t = TrimSimple(sv);
    if (t.empty() || t.size() > 20) {
        return 0;
    }
    uint64_t out = 0;
    for (char ch : t) {
        if (ch < '0' || ch > '9') {
            return 0;
        }
        const uint64_t d = static_cast<uint64_t>(ch - '0');
        if (out > (UINT64_MAX - d) / 10ULL) {
            return 0;
        }
        out = out * 10ULL + d;
    }
    return out;
}

uint64_t ParseCacheLimitBytes(std::string_view maxSizeEnv) {
    std::string_view t = TrimSimple(maxSizeEnv);
    if (t.empty()) {
        return kDefaultCacheLimitBytes;
    }
    uint64_t mult = 1ULL;
    const char last = static_cast<char>(std::tolower(static_cast<unsigned char>(t.back())));
    if (last == 'k') {
        mult = 1024ULL;
        t.remove_suffix(1);
    } else if (last == 'm') {
        mult = 1024ULL * 1024ULL;
        t.remove_suffix(1);
    } else if (last == 'g') {
        mult = 1024ULL * 1024ULL * 1024ULL;
        t.remove_suffix(1);
    }
    const uint64_t val = ParseUint64Strict(t);
    if (val == 0 || val > (UINT64_MAX / mult)) {
        return kDefaultCacheLimitBytes;
    }
    return val * mult;
}

bool IsSafeCacheDirPath(std::string_view dirPath) {
    if (dirPath.empty() || dirPath.front() != '/' || dirPath.find("..") != std::string_view::npos) {
        return false;
    }
    while (dirPath.size() > 1 && dirPath.back() == '/') {
        dirPath.remove_suffix(1);
    }
    if (dirPath == "/" || dirPath == "/sdcard" || dirPath == "/storage/emulated/0") {
        return false;
    }
    const std::string leaf = LeafNameOf(dirPath);
    return leaf == "shader_cache" || leaf == "radv_xclipse_cache";
}

bool EnsureWritableDir(const std::string& dirPath) {
    if (dirPath.empty() || dirPath == "/") {
        return false;
    }
    size_t pos = 1;
    while ((pos = dirPath.find('/', pos)) != std::string::npos) {
        const std::string parent = dirPath.substr(0, pos);
        if (!parent.empty()) {
            mkdir(parent.c_str(), 0700);
        }
        ++pos;
    }
    mkdir(dirPath.c_str(), 0700);
    struct stat st {};
    if (stat(dirPath.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) {
        return false;
    }
    if (access(dirPath.c_str(), R_OK | W_OK | X_OK) != 0) {
        return false;
    }
    const std::string probePath =
        dirPath + "/" + kProbePrefix + "_" + std::to_string(getpid()) + "_" +
        std::to_string(static_cast<long>(syscall(SYS_gettid)));
    const int fd = open(probePath.c_str(), O_CREAT | O_RDWR | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) {
        return false;
    }
    const char byte = '1';
    ssize_t wr = -1;
    do {
        wr = write(fd, &byte, 1);
    } while (wr < 0 && errno == EINTR);
    close(fd);
    unlink(probePath.c_str());
    return wr == 1;
}

uint64_t ReadClearEpoch(const std::string& cacheDir) {
    const std::string path = cacheDir + "/.clear_epoch";
    FILE* f = std::fopen(path.c_str(), "re");
    if (!f) {
        return 0;
    }
    char buf[64]{};
    const bool ok = (std::fgets(buf, sizeof(buf), f) != nullptr);
    std::fclose(f);
    if (!ok) {
        return 0;
    }
    return ParseUint64Strict(buf);
}

bool IsSharedStoragePath(std::string_view path) {
    return path.rfind("/sdcard/", 0) == 0 || path.rfind("/storage/", 0) == 0;
}

bool WriteSmallFileInPlaceSynced(const std::string& targetPath, std::string_view payload) {
    int fd = open(targetPath.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC, 0664);
    if (fd < 0 && (errno == EACCES || errno == EPERM)) {
        unlink(targetPath.c_str());
        fd = open(targetPath.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC, 0664);
    }
    if (fd < 0) {
        return false;
    }
    bool ok = (lseek(fd, 0, SEEK_SET) == 0);
    size_t writtenTotal = 0;
    while (ok && writtenTotal < payload.size()) {
        const ssize_t n = write(fd, payload.data() + writtenTotal, payload.size() - writtenTotal);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            ok = false;
            break;
        }
        writtenTotal += static_cast<size_t>(n);
    }
    if (ok && ftruncate(fd, static_cast<off_t>(payload.size())) != 0) {
        ok = false;
    }
    if (ok) {
        (void)fsync(fd);
    }
    if (close(fd) != 0) {
        ok = false;
    }
    return ok;
}

bool WriteClearEpoch(const std::string& cacheDir, uint64_t epoch) {
    const std::string path = cacheDir + "/.clear_epoch";
    char payloadBuf[32]{};
    const int n = std::snprintf(
        payloadBuf, sizeof(payloadBuf), "%llu\n", static_cast<unsigned long long>(epoch));
    if (n <= 0 || static_cast<size_t>(n) >= sizeof(payloadBuf)) {
        return false;
    }
    const std::string_view payload(payloadBuf, static_cast<size_t>(n));
    if (IsSharedStoragePath(cacheDir)) {
        return WriteSmallFileInPlaceSynced(path, payload);
    }
    const std::string tmpPath =
        path + ".tmp." + std::to_string(getpid()) + "." +
        std::to_string(static_cast<long>(syscall(SYS_gettid)));
    FILE* f = std::fopen(tmpPath.c_str(), "we");
    if (!f) {
        return WriteSmallFileInPlaceSynced(path, payload);
    }
    const size_t written = std::fwrite(payload.data(), 1, payload.size(), f);
    const bool err = (written != payload.size()) || (std::ferror(f) != 0);
    const int fl = std::fflush(f);
    if (!err && fl == 0) {
        (void)fsync(fileno(f));
    }
    const int cl = std::fclose(f);
    if (err || fl != 0 || cl != 0) {
        unlink(tmpPath.c_str());
        return false;
    }
    if (std::rename(tmpPath.c_str(), path.c_str()) != 0) {
        unlink(tmpPath.c_str());
        return WriteSmallFileInPlaceSynced(path, payload);
    }
    return true;
}

void ClearDirectoryContentsRecursive(const std::string& dirPath, int depth) {
    if (depth > 8 || dirPath.empty() || dirPath == "/") {
        return;
    }
    if (depth == 0) {
        if (!IsSafeCacheDirPath(dirPath)) {
            return;
        }
        struct stat rootSt {};
        if (lstat(dirPath.c_str(), &rootSt) != 0 || S_ISLNK(rootSt.st_mode) ||
            !S_ISDIR(rootSt.st_mode)) {
            return;
        }
    }
    DIR* dir = opendir(dirPath.c_str());
    if (!dir) {
        return;
    }
    const std::string ownProbePrefix =
        std::string(kProbePrefix) + "_" + std::to_string(getpid()) + "_";
    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        const char* name = ent->d_name;
        if (std::strcmp(name, ".") == 0 || std::strcmp(name, "..") == 0 ||
            (depth == 0 && std::strcmp(name, ".clear_epoch") == 0) ||
            std::strncmp(name, ownProbePrefix.c_str(), ownProbePrefix.size()) == 0) {
            continue;
        }
        const std::string child = dirPath + "/" + name;
        struct stat st {};
        if (lstat(child.c_str(), &st) != 0) {
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            ClearDirectoryContentsRecursive(child, depth + 1);
            rmdir(child.c_str());
        } else {
            unlink(child.c_str());
        }
    }
    closedir(dir);
}

void MeasureCacheDirRecursive(const std::string& dirPath,
                              bool insideFozDir,
                              int depth,
                              CacheStats& stats) {
    if (depth > 8 || dirPath.empty()) {
        return;
    }
    DIR* dir = opendir(dirPath.c_str());
    if (!dir) {
        return;
    }
    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        const char* name = ent->d_name;
        if (std::strcmp(name, ".") == 0 || std::strcmp(name, "..") == 0 ||
            std::strncmp(name, ".clear_epoch", 12) == 0 ||
            std::strncmp(name, kProbePrefix, kProbePrefixLen) == 0) {
            continue;
        }
        const std::string child = dirPath + "/" + name;
        struct stat st {};
        if (lstat(child.c_str(), &st) != 0) {
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            const bool childIsFoz = insideFozDir ||
                                    std::strcmp(name, "mesa_shader_cache_sf") == 0 ||
                                    std::strcmp(name, "mesa_shader_cache_db") == 0;
            MeasureCacheDirRecursive(child, childIsFoz, depth + 1, stats);
        } else if (S_ISREG(st.st_mode)) {
            const uint64_t sz = (st.st_size > 0) ? static_cast<uint64_t>(st.st_size) : 0ULL;
            stats.totalBytes += sz;
            stats.totalFiles += 1u;
            const std::string_view nameSv(name);
            const bool isFozFile = insideFozDir ||
                                   EndsWithIgnoreCase(nameSv, ".foz") ||
                                   EndsWithIgnoreCase(nameSv, ".idx") ||
                                   EndsWithIgnoreCase(nameSv, ".db") ||
                                   (nameSv.find("foz_cache") != std::string_view::npos);
            if (isFozFile) {
                stats.fozBytes += sz;
                stats.fozFiles += 1u;
            }
        }
    }
    closedir(dir);
}

void WriteCacheStateTelemetry(const std::string& cfgPath,
                              const std::string& activeCacheDir,
                              const std::string& hostPkg,
                              uint64_t appliedEpoch,
                              uint64_t cacheLimitBytes,
                              const CacheStats& stats) {
    const std::string cfgDir = ParentDirOf(cfgPath);
    if (cfgDir.empty()) {
        return;
    }
    const std::string statePath = cfgDir + "/shader_cache_state.cfg";
    const long long nowSec = static_cast<long long>(time(nullptr));
    const uint64_t limit = (cacheLimitBytes > 0) ? cacheLimitBytes : kDefaultCacheLimitBytes;
    char buf[1024]{};
    const int written = std::snprintf(buf,
                                      sizeof(buf),
                                      "ACTIVE_CACHE_DIR=%s\n"
                                      "CACHE_LIMIT_BYTES=%llu\n"
                                      "FOZ_SIZE_BYTES=%llu\n"
                                      "TOTAL_SIZE_BYTES=%llu\n"
                                      "FOZ_FILE_COUNT=%u\n"
                                      "TOTAL_FILE_COUNT=%u\n"
                                      "HOST_PACKAGE=%s\n"
                                      "CLEAR_EPOCH_APPLIED=%llu\n"
                                      "UPDATED_AT_SEC=%lld\n",
                                      activeCacheDir.c_str(),
                                      static_cast<unsigned long long>(limit),
                                      static_cast<unsigned long long>(stats.fozBytes),
                                      static_cast<unsigned long long>(stats.totalBytes),
                                      stats.fozFiles,
                                      stats.totalFiles,
                                      hostPkg.c_str(),
                                      static_cast<unsigned long long>(appliedEpoch),
                                      nowSec);
    if (written <= 0 || static_cast<size_t>(written) >= sizeof(buf)) {
        return;
    }
    // Write in-place without .tmp + rename to avoid Android 11-17 MediaProvider FUSE
    // SQLiteConstraintException warnings on /sdcard/Android/media/.
    (void)WriteSmallFileInPlaceSynced(statePath, std::string_view(buf, static_cast<size_t>(written)));
}

std::string DetectAppPackageFromCmdline() {
    FILE* f = std::fopen("/proc/self/cmdline", "re");
    if (!f) {
        return "";
    }
    char buf[256]{};
    const size_t n = std::fread(buf, 1, sizeof(buf) - 1, f);
    std::fclose(f);
    if (n == 0) {
        return "";
    }
    buf[sizeof(buf) - 1] = '\0';
    std::string proc(buf);
    const size_t colon = proc.find(':');
    if (colon != std::string::npos) {
        proc.resize(colon);
    }
    if (proc.empty() || proc.size() > 128 || proc.find('.') == std::string::npos ||
        proc.find('/') != std::string::npos) {
        return "";
    }
    for (unsigned char c : proc) {
        if (!std::isalnum(c) && c != '.' && c != '_') {
            return "";
        }
    }
    return proc;
}

std::string ResolveWritableCacheDir(const std::string& cfgPath, const std::string& pkg) {
    std::vector<std::string> candidates;
    // Prefer native ext4/f2fs app cache first to avoid Android FUSE flock/mmap stalls on Fossilize.
    if (!pkg.empty()) {
        const unsigned long userId = static_cast<unsigned long>(getuid() / 100000u);
        candidates.push_back("/data/user/" + std::to_string(userId) + "/" + pkg +
                             "/cache/radv_xclipse_cache");
    }
    auto isAbsSafeBase = [](const char* p) -> bool {
        if (!p || p[0] != '/' || std::strcmp(p, "/") == 0) {
            return false;
        }
        const std::string_view sv(p);
        return sv.size() < 480 && sv.find("..") == std::string_view::npos;
    };
    if (const char* xdg = std::getenv("XDG_CACHE_HOME"); isAbsSafeBase(xdg)) {
        candidates.push_back(std::string(xdg) + "/radv_xclipse_cache");
    }
    if (const char* tmp = std::getenv("TMPDIR");
        isAbsSafeBase(tmp) && std::strcmp(tmp, "/tmp") != 0) {
        candidates.push_back(std::string(tmp) + "/radv_xclipse_cache");
    }
    if (const char* home = std::getenv("HOME"); isAbsSafeBase(home)) {
        candidates.push_back(std::string(home) + "/.cache/radv_xclipse_cache");
    }
    const std::string cfgDir = ParentDirOf(cfgPath);
    if (!cfgDir.empty()) {
        candidates.push_back(cfgDir + "/shader_cache");
    }
    for (const std::string& cand : candidates) {
        if (EnsureWritableDir(cand)) {
            return cand;
        }
    }
    return "";
}

}  // namespace radv_fsr
