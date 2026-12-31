#include "config_manager.h"

#include "shader_cache_manager.h"

#include <android/log.h>
#include <sys/stat.h>
#include <time.h>

#include <algorithm>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace radv_fsr {

namespace {

constexpr const char* kLogTag = "RADV_FSR";
constexpr const char* kDefaultCfgPath =
    "/sdcard/Android/media/com.radvxclipse.renderer/radv_fsr.cfg";
constexpr int64_t kHotReloadIntervalNs = 8'000'000'000LL;
constexpr int64_t kHotReloadEmptyRetryNs = 200'000'000LL;

uint64_t Fnv1aUpdate(uint64_t h, std::string_view bytes) {
    for (unsigned char b : bytes) {
        h ^= static_cast<uint64_t>(b);
        h *= 1099511628211ULL;
    }
    return h;
}

uint64_t Fnv1aInit() {
    return 14695981039346656037ULL;
}

bool ComputeSmallFileHash(const char* path, uint64_t& outHash) {
    FILE* f = std::fopen(path, "re");
    if (!f) {
        return false;
    }
    uint64_t h = Fnv1aInit();
    char buf[1024];
    size_t total = 0;
    while (total < 16384u) {
        const size_t n = std::fread(buf, 1, sizeof(buf), f);
        if (n == 0) {
            break;
        }
        h = Fnv1aUpdate(h, std::string_view(buf, n));
        total += n;
    }
    std::fclose(f);
    outHash = h;
    return total > 0;
}

int64_t MonotonicNowNs() {
    struct timespec ts {};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<int64_t>(ts.tv_sec) * 1'000'000'000LL + static_cast<int64_t>(ts.tv_nsec);
}

std::string_view TrimWhitespace(std::string_view sv) {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
        sv.remove_suffix(1);
    }
    return sv;
}

std::string_view TrimView(std::string_view sv) {
    sv = TrimWhitespace(sv);
    if (sv.size() >= 2 &&
        ((sv.front() == '"' && sv.back() == '"') || (sv.front() == '\'' && sv.back() == '\''))) {
        sv.remove_prefix(1);
        sv.remove_suffix(1);
        sv = TrimWhitespace(sv);
    }
    return sv;
}

std::string ToUpperAscii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (char c : sv) {
        out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    }
    return out;
}

bool EqualsIgnoreCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

bool StartsWithIgnoreCase(std::string_view text, std::string_view prefix) {
    if (prefix.size() > text.size()) {
        return false;
    }
    return EqualsIgnoreCase(text.substr(0, prefix.size()), prefix);
}

bool ContainsIgnoreCase(std::string_view text, std::string_view needle) {
    if (needle.empty()) {
        return true;
    }
    if (needle.size() > text.size()) {
        return false;
    }
    for (size_t i = 0; i + needle.size() <= text.size(); ++i) {
        if (EqualsIgnoreCase(text.substr(i, needle.size()), needle)) {
            return true;
        }
    }
    return false;
}

bool ParseBoolStrict(std::string_view val, bool& out) {
    std::string_view t = TrimView(val);
    if (t == "1" || EqualsIgnoreCase(t, "true") || EqualsIgnoreCase(t, "yes") ||
        EqualsIgnoreCase(t, "on")) {
        out = true;
        return true;
    }
    if (t == "0" || EqualsIgnoreCase(t, "false") || EqualsIgnoreCase(t, "no") ||
        EqualsIgnoreCase(t, "off")) {
        out = false;
        return true;
    }
    return false;
}

bool ParseBool(std::string_view val, bool fallback) {
    bool parsed = fallback;
    return ParseBoolStrict(val, parsed) ? parsed : fallback;
}

bool ParseClampedFloatStrict(std::string_view val, float minVal, float maxVal, float& out) {
    std::string_view t = TrimView(val);
    if (t.empty() || t.size() >= 64) {
        return false;
    }

    size_t i = 0;
    bool negative = false;
    if (t[i] == '+' || t[i] == '-') {
        negative = (t[i] == '-');
        ++i;
    }

    double intPart = 0.0;
    double fracPart = 0.0;
    double fracScale = 0.1;
    bool hasDigit = false;
    bool inFrac = false;

    for (; i < t.size(); ++i) {
        const char ch = t[i];
        if (ch >= '0' && ch <= '9') {
            hasDigit = true;
            const int d = ch - '0';
            if (!inFrac) {
                intPart = intPart * 10.0 + static_cast<double>(d);
            } else {
                fracPart += static_cast<double>(d) * fracScale;
                fracScale *= 0.1;
            }
        } else if ((ch == '.' || ch == ',') && !inFrac) {
            inFrac = true;
        } else if (ch == 'e' || ch == 'E') {
            if (!hasDigit) {
                return false;
            }
            ++i;
            bool expNeg = false;
            if (i < t.size() && (t[i] == '+' || t[i] == '-')) {
                expNeg = (t[i] == '-');
                ++i;
            }
            if (i >= t.size()) {
                return false;
            }
            int expVal = 0;
            bool hasExpDigit = false;
            for (; i < t.size(); ++i) {
                const char ech = t[i];
                if (ech < '0' || ech > '9') {
                    return false;
                }
                hasExpDigit = true;
                if (expVal < 1000) {
                    expVal = expVal * 10 + (ech - '0');
                }
            }
            if (!hasExpDigit) {
                return false;
            }
            double mantissa = intPart + fracPart;
            if (negative) {
                mantissa = -mantissa;
            }
            const double scaled = mantissa * std::pow(10.0, expNeg ? -expVal : expVal);
            if (!std::isfinite(scaled)) {
                return false;
            }
            out = std::clamp(static_cast<float>(scaled), minVal, maxVal);
            return true;
        } else {
            return false;
        }
    }

    if (!hasDigit) {
        return false;
    }
    double parsed = intPart + fracPart;
    if (negative) {
        parsed = -parsed;
    }
    if (!std::isfinite(parsed)) {
        return false;
    }
    out = std::clamp(static_cast<float>(parsed), minVal, maxVal);
    return true;
}

float ParseClampedFloat(std::string_view val, float minVal, float maxVal, float fallback) {
    float parsed = fallback;
    return ParseClampedFloatStrict(val, minVal, maxVal, parsed) ? parsed : fallback;
}

std::string_view StripUnquotedComment(std::string_view sv) {
    bool inSingle = false;
    bool inDouble = false;
    for (size_t i = 0; i < sv.size(); ++i) {
        const char c = sv[i];
        if (c == '\'' && !inDouble) {
            inSingle = !inSingle;
        } else if (c == '"' && !inSingle) {
            inDouble = !inDouble;
        } else if (!inSingle && !inDouble && (c == '#' || c == ';')) {
            return sv.substr(0, i);
        }
    }
    return sv;
}

bool ReadCompleteLine(FILE* f, std::string& out) {
    out.clear();
    char buf[512];
    bool readAny = false;
    while (std::fgets(buf, sizeof(buf), f) != nullptr) {
        readAny = true;
        const size_t len = std::strlen(buf);
        const bool hasNewline = (len > 0 && buf[len - 1] == '\n');
        if (out.size() < 4096) {
            const size_t avail = 4096 - out.size();
            out.append(buf, std::min(len, avail));
        }
        if (hasNewline) {
            break;
        }
    }
    return readAny;
}

template <typename Callback>
bool ForEachConfigEntry(const char* path,
                        struct stat* outStat,
                        Callback&& cb,
                        uint64_t* outContentHash = nullptr) {
    FILE* f = std::fopen(path, "re");
    if (!f) {
        return false;
    }
    if (outStat != nullptr) {
        if (fstat(fileno(f), outStat) != 0 || !S_ISREG(outStat->st_mode)) {
            std::fclose(f);
            return false;
        }
    }
    uint64_t hash = Fnv1aInit();
    std::string line;
    bool firstLine = true;
    while (ReadCompleteLine(f, line)) {
        if (outContentHash != nullptr) {
            hash = Fnv1aUpdate(hash, line);
        }
        std::string_view sv(line);
        if (firstLine) {
            firstLine = false;
            if (sv.size() >= 3 && sv[0] == '\xEF' && sv[1] == '\xBB' && sv[2] == '\xBF') {
                sv.remove_prefix(3);
            }
        }
        sv = TrimWhitespace(StripUnquotedComment(sv));
        if (sv.empty()) {
            continue;
        }
        const size_t eqPos = sv.find('=');
        if (eqPos == std::string_view::npos) {
            continue;
        }
        std::string_view key = TrimView(sv.substr(0, eqPos));
        std::string_view val = TrimView(sv.substr(eqPos + 1));
        if (!key.empty()) {
            cb(key, val);
        }
    }
    std::fclose(f);
    if (outContentHash != nullptr) {
        *outContentHash = hash;
    }
    return true;
}

std::string SanitizeRadvPerftest(std::string_view val,
                                 bool& outSawObsolete,
                                 bool allowNirCacheFallback) {
    outSawObsolete = false;
    std::vector<std::string> tokens;
    size_t start = 0;
    while (start <= val.size()) {
        const size_t comma = val.find(',', start);
        const size_t len =
            (comma == std::string_view::npos) ? (val.size() - start) : (comma - start);
        std::string_view tok = TrimView(val.substr(start, len));
        if (!tok.empty()) {
            if (EqualsIgnoreCase(tok, "gpl") || EqualsIgnoreCase(tok, "bolist") ||
                EqualsIgnoreCase(tok, "transfer_queue")) {
                if (EqualsIgnoreCase(tok, "transfer_queue")) {
                    LogInfo("Stripped RADV_PERFTEST=transfer_queue (moved to RADV_EXPERIMENTAL in Mesa 27)");
                }
                outSawObsolete = true;
            } else {
                const bool isSam = EqualsIgnoreCase(tok, "sam");
                const bool isNosam = EqualsIgnoreCase(tok, "nosam");
                for (auto it = tokens.begin(); it != tokens.end();) {
                    const bool same = EqualsIgnoreCase(*it, tok);
                    const bool conflict = (isSam && EqualsIgnoreCase(*it, "nosam")) ||
                                          (isNosam && EqualsIgnoreCase(*it, "sam"));
                    if (same || conflict) {
                        it = tokens.erase(it);
                    } else {
                        ++it;
                    }
                }
                tokens.emplace_back(tok);
            }
        }
        if (comma == std::string_view::npos) {
            break;
        }
        start = comma + 1;
    }

    std::string filtered;
    for (size_t i = 0; i < tokens.size(); ++i) {
        if (i > 0) {
            filtered += ',';
        }
        filtered += tokens[i];
    }
    if (filtered.empty() && outSawObsolete && allowNirCacheFallback) {
        filtered = "nircache";
    }
    return filtered;
}

bool IsSafeFlagToken(std::string_view v) {
    if (v.empty() || v.size() > 128) {
        return false;
    }
    for (unsigned char c : v) {
        if (c < 0x20 || c == '\x7f') {
            return false;
        }
    }
    return true;
}

const char* NormalizeBackendMode(std::string_view val) {
    if (StartsWithIgnoreCase(val, "auto") || ContainsIgnoreCase(val, "dual")) {
        return "auto";
    }
    if (StartsWithIgnoreCase(val, "vulkan") || ContainsIgnoreCase(val, "native vulkan")) {
        return "vulkan";
    }
    if (StartsWithIgnoreCase(val, "zink") || ContainsIgnoreCase(val, "kopper") ||
        ContainsIgnoreCase(val, "opengl")) {
        return "zink";
    }
    return nullptr;
}

void ApplyKeyValue(std::string_view key,
                   std::string_view value,
                   const ConfigValues& autoDefaults,
                   ConfigValues& target) {
    if (EqualsIgnoreCase(key, "RADV_FSR_ENABLE") || EqualsIgnoreCase(key, "fsr_enable") ||
        EqualsIgnoreCase(key, "fsr_enabled") || EqualsIgnoreCase(key, "enable")) {
        target.enable = ParseBool(value, target.enable);
    } else if (EqualsIgnoreCase(key, "RADV_FSR_SCALE") || EqualsIgnoreCase(key, "fsr_scale") ||
               EqualsIgnoreCase(key, "scale")) {
        std::string_view trimmed = TrimView(value);
        if (EqualsIgnoreCase(trimmed, "auto")) {
            target.scale = autoDefaults.scale;
        } else {
            target.scale = ParseClampedFloat(trimmed, 0.50f, 1.00f, target.scale);
        }
    } else if (EqualsIgnoreCase(key, "RADV_FSR_SHARPNESS") ||
               EqualsIgnoreCase(key, "fsr_sharpness") ||
               EqualsIgnoreCase(key, "rcas_sharpness") || EqualsIgnoreCase(key, "sharpness")) {
        std::string_view trimmed = TrimView(value);
        if (EqualsIgnoreCase(trimmed, "auto")) {
            target.sharpness = autoDefaults.sharpness;
        } else {
            target.sharpness = ParseClampedFloat(trimmed, 0.0f, 2.0f, target.sharpness);
        }
    } else if (EqualsIgnoreCase(key, "RADV_FSR_FP16") || EqualsIgnoreCase(key, "fsr_fp16") ||
               EqualsIgnoreCase(key, "fp16")) {
        target.fp16 = ParseBool(value, target.fp16);
    } else if (EqualsIgnoreCase(key, "RADV_XCLIPSE_SAFE_RT") ||
               EqualsIgnoreCase(key, "xclipse_safe_rt") ||
               EqualsIgnoreCase(key, "hide_rt_xclipse950") || EqualsIgnoreCase(key, "safe_rt")) {
        std::string_view trimmed = TrimView(value);
        if (EqualsIgnoreCase(trimmed, "auto")) {
            target.safeRt = autoDefaults.safeRt;
        } else {
            target.safeRt = ParseBool(trimmed, target.safeRt);
        }
    }
}

bool ValuesDiffer(const ConfigValues& a, const ConfigValues& b) {
    return a.enable != b.enable || a.fp16 != b.fp16 || a.safeRt != b.safeRt ||
           std::fabs(a.scale - b.scale) > 0.0005f ||
           std::fabs(a.sharpness - b.sharpness) > 0.0005f;
}

}  // namespace

void LogInfo(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    __android_log_vprint(ANDROID_LOG_INFO, kLogTag, fmt, args);
    va_end(args);
}

void LogWarn(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    __android_log_vprint(ANDROID_LOG_WARN, kLogTag, fmt, args);
    va_end(args);
}

void LogError(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    __android_log_vprint(ANDROID_LOG_ERROR, kLogTag, fmt, args);
    va_end(args);
}

ConfigManager& ConfigManager::Instance() {
    static ConfigManager instance;
    return instance;
}

void ConfigManager::ApplyDriverEnvFromConfig() {
    std::call_once(envOnce_, [this]() {
        const char* inProbe = std::getenv("RADV_FSR_IN_PROBE_APP");
        if (inProbe && std::strcmp(inProbe, "1") == 0) {
            return;
        }

        const XclipseChip chip = DetectXclipseSoCModel();
        detectedChip_.store(chip, std::memory_order_release);
        const ChipDefaultTuning tuning = GetChipDefaultTuning(chip);

        const char* cfgEnv = std::getenv("RADV_FSR_CFG_PATH");
        const std::string path =
            (cfgEnv && cfgEnv[0] != '\0') ? std::string(cfgEnv) : std::string(kDefaultCfgPath);
        cfgPath_ = path;

        std::string appliedSummary;
        std::unordered_set<std::string> seenKeys;
        uint64_t clearEpoch = 0;
        std::string backendMode = "auto";
        std::string glVerOverride;
        std::string glslVerOverride;
        bool sawGlVer = false;
        bool sawGlslVer = false;
        bool sawXclipseVrs = false;
        std::string legacyForceVrs;

        auto recordEnv = [&](const char* key, const char* value) {
            const char* cur = std::getenv(key);
            if (cur != nullptr && std::strcmp(cur, value) == 0) {
                if (!appliedSummary.empty()) {
                    appliedSummary += ' ';
                }
                appliedSummary += key;
                appliedSummary += '=';
                appliedSummary += value;
                return;
            }
            if (setenv(key, value, 1) == 0) {
                if (!appliedSummary.empty()) {
                    appliedSummary += ' ';
                }
                appliedSummary += key;
                appliedSummary += '=';
                appliedSummary += value;
            }
        };

        auto recordUnsetEnv = [&](const char* key) {
            if (std::getenv(key) == nullptr) {
                return;
            }
            if (unsetenv(key) == 0) {
                if (!appliedSummary.empty()) {
                    appliedSummary += ' ';
                }
                appliedSummary += key;
                appliedSummary += "=<unset>";
            }
        };

        struct stat st {};
        const bool loadedCfg = ForEachConfigEntry(path.c_str(), &st, [&](std::string_view rawKey,
                                                                         std::string_view val) {
            const std::string key = ToUpperAscii(rawKey);

            if (key == "RADV_XCLIPSE_BC6H_RGBA16F" || key == "RADV_XCLIPSE_PERF" ||
                key == "MESA_SHADER_CACHE_DISABLE" || key == "RADV_XCLIPSE_LLC" ||
                key == "RADV_XCLIPSE_TFQ" || key == "RADV_XCLIPSE_DCC" ||
                key == "RADV_XCLIPSE_DBFLUSH" || key == "RADV_XCLIPSE_BC7_ASTC" ||
                key == "RADV_XCLIPSE_FILTER3D" || key == "RADV_XCLIPSE_DCC_SMALL" ||
                key == "RADV_XCLIPSE_NO_BC_EMU" || key == "MESA_GRALLOC_LINEAR" ||
                key == "RADV_XCLIPSE_RBCLEAN" || key == "RADV_XCLIPSE_BC5_ALIAS" ||
                key == "RADV_XCLIPSE_BC7_ALIAS" || key == "RADV_XCLIPSE_BC7SRGB_RGBA8" ||
                key == "RADV_XCLIPSE_BCSNORM_EXACT" || key == "RADV_XCLIPSE_BC4_BC3" ||
                key == "RADV_XCLIPSE_ANTILAG" || key == "RADV_XCLIPSE_FG" ||
                key == "RADV_XCLIPSE_FILTER16" || key == "RADV_XCLIPSE_DLC" ||
                key == "RADV_XCLIPSE_BC_CACHE" || key == "RADV_XCLIPSE_UF" ||
                key == "RADV_XCLIPSE_PAL_HEAPS" || key == "RADV_XCLIPSE_LDS128" ||
                key == "RADV_XCLIPSE_LICM" || key == "RADV_XCLIPSE_RUNROLL" ||
                key == "RADV_XCLIPSE_CSATOMW32" || key == "RADV_XCLIPSE_BVH8" ||
                key == "RADV_FSR_HAL_FORCE_SCALE") {
                if (EqualsIgnoreCase(val, "auto")) {
                    recordUnsetEnv(key.c_str());
                    seenKeys.insert(key);
                } else {
                    bool b = false;
                    if (ParseBoolStrict(val, b)) {
                        recordEnv(key.c_str(), b ? "1" : "0");
                        seenKeys.insert(key);
                    }
                }
            } else if (key == "RADV_XCLIPSE_MESH") {
                if (EqualsIgnoreCase(val, "auto")) {
                    if (chip == XclipseChip::kUnknown) {
                        recordUnsetEnv("RADV_XCLIPSE_MESH");
                    } else {
                        recordEnv("RADV_XCLIPSE_MESH", tuning.mesh ? "1" : "0");
                    }
                    seenKeys.insert(key);
                } else {
                    bool b = false;
                    if (ParseBoolStrict(val, b)) {
                        recordEnv("RADV_XCLIPSE_MESH", b ? "1" : "0");
                        seenKeys.insert(key);
                    }
                }
            } else if (key == "RADV_XCLIPSE_NOPF") {
                if (EqualsIgnoreCase(val, "auto")) {
                    if (chip == XclipseChip::kUnknown) {
                        recordUnsetEnv("RADV_XCLIPSE_NOPF");
                    } else {
                        recordEnv("RADV_XCLIPSE_NOPF", tuning.nopf ? "1" : "0");
                    }
                    seenKeys.insert(key);
                } else {
                    bool b = false;
                    if (ParseBoolStrict(val, b)) {
                        recordEnv("RADV_XCLIPSE_NOPF", b ? "1" : "0");
                        seenKeys.insert(key);
                    }
                }
            } else if (key == "RADV_XCLIPSE_PACE") {
                if (val == "2") {
                    recordEnv("RADV_XCLIPSE_PACE", "2");
                    seenKeys.insert(key);
                } else if (EqualsIgnoreCase(val, "auto")) {
                    if (chip == XclipseChip::kUnknown) {
                        recordUnsetEnv("RADV_XCLIPSE_PACE");
                    } else {
                        recordEnv("RADV_XCLIPSE_PACE", tuning.pace ? "1" : "0");
                    }
                    seenKeys.insert(key);
                } else {
                    bool b = false;
                    if (ParseBoolStrict(val, b)) {
                        recordEnv("RADV_XCLIPSE_PACE", b ? "1" : "0");
                        seenKeys.insert(key);
                    }
                }
            } else if (key == "RADV_XCLIPSE_PBB") {
                if (EqualsIgnoreCase(val, "auto") || val.empty()) {
                    recordUnsetEnv("RADV_XCLIPSE_PBB");
                    seenKeys.insert(key);
                } else {
                    bool b = false;
                    if (ParseBoolStrict(val, b)) {
                        recordEnv("RADV_XCLIPSE_PBB", b ? "1" : "0");
                        seenKeys.insert(key);
                    }
                }
            } else if (key == "RADV_XCLIPSE_LOG") {
                if (EqualsIgnoreCase(val, "auto") || val.empty()) {
                    recordUnsetEnv("RADV_XCLIPSE_LOG");
                    seenKeys.insert(key);
                } else if (val == "0" || val == "1" || val == "2") {
                    std::string vStr(val);
                    recordEnv("RADV_XCLIPSE_LOG", vStr.c_str());
                    seenKeys.insert(key);
                }
            } else if (key == "MESA_VK_WSI_PRESENT_MODE") {
                if (EqualsIgnoreCase(val, "auto") || val.empty()) {
                    recordUnsetEnv("MESA_VK_WSI_PRESENT_MODE");
                    seenKeys.insert(key);
                } else if (EqualsIgnoreCase(val, "mailbox")) {
                    recordEnv("MESA_VK_WSI_PRESENT_MODE", "mailbox");
                    seenKeys.insert(key);
                } else if (EqualsIgnoreCase(val, "fifo")) {
                    recordEnv("MESA_VK_WSI_PRESENT_MODE", "fifo");
                    seenKeys.insert(key);
                } else if (EqualsIgnoreCase(val, "immediate")) {
                    recordEnv("MESA_VK_WSI_PRESENT_MODE", "immediate");
                    seenKeys.insert(key);
                } else if (EqualsIgnoreCase(val, "relaxed")) {
                    recordEnv("MESA_VK_WSI_PRESENT_MODE", "relaxed");
                    seenKeys.insert(key);
                }
            } else if (key == "MESA_GL_VERSION_OVERRIDE") {
                sawGlVer = true;
                if (EqualsIgnoreCase(val, "auto") || val.empty()) {
                    glVerOverride.clear();
                    seenKeys.insert(key);
                } else if (IsSafeFlagToken(val)) {
                    glVerOverride.assign(val);
                    seenKeys.insert(key);
                }
            } else if (key == "MESA_GLSL_VERSION_OVERRIDE") {
                sawGlslVer = true;
                if (EqualsIgnoreCase(val, "auto") || val.empty()) {
                    glslVerOverride.clear();
                    seenKeys.insert(key);
                } else if (IsSafeFlagToken(val)) {
                    glslVerOverride.assign(val);
                    seenKeys.insert(key);
                }
            } else if (key == "RADV_PERFTEST") {
                if (val.empty()) {
                    recordUnsetEnv("RADV_PERFTEST");
                    seenKeys.insert(key);
                } else if (EqualsIgnoreCase(val, "auto")) {
                    if (tuning.perftest[0] != '\0') {
                        recordEnv("RADV_PERFTEST", tuning.perftest);
                    } else {
                        recordUnsetEnv("RADV_PERFTEST");
                    }
                    seenKeys.insert(key);
                } else if (IsSafeFlagToken(val)) {
                    bool sawObsolete = false;
                    const std::string filtered =
                        SanitizeRadvPerftest(val, sawObsolete, chip != XclipseChip::kUnknown);
                    if (filtered.empty()) {
                        recordUnsetEnv("RADV_PERFTEST");
                    } else {
                        recordEnv("RADV_PERFTEST", filtered.c_str());
                    }
                    seenKeys.insert(key);
                }
            } else if (key == "RADV_XCLIPSE_VRS") {
                if (EqualsIgnoreCase(val, "2x1")) {
                    recordEnv("RADV_XCLIPSE_VRS", "2x1");
                    sawXclipseVrs = true;
                    seenKeys.insert(key);
                } else if (EqualsIgnoreCase(val, "2x2")) {
                    recordEnv("RADV_XCLIPSE_VRS", "2x2");
                    sawXclipseVrs = true;
                    seenKeys.insert(key);
                } else if (EqualsIgnoreCase(val, "1x2")) {
                    LogWarn("Ignoring unsupported RADV_XCLIPSE_VRS=1x2 (upstream refuses 1x2 on Xclipse)");
                    recordUnsetEnv("RADV_XCLIPSE_VRS");
                    sawXclipseVrs = true;
                    seenKeys.insert(key);
                } else if (val.empty() || EqualsIgnoreCase(val, "auto") ||
                           EqualsIgnoreCase(val, "off") || EqualsIgnoreCase(val, "1x1") ||
                           val == "0" || EqualsIgnoreCase(val, "false")) {
                    recordUnsetEnv("RADV_XCLIPSE_VRS");
                    sawXclipseVrs = true;
                    seenKeys.insert(key);
                } else {
                    LogWarn("Ignoring unrecognized RADV_XCLIPSE_VRS value: %.*s",
                            static_cast<int>(val.size()), val.data());
                }
            } else if (key == "RADV_FORCE_VRS") {
                if (chip != XclipseChip::kUnknown) {
                    legacyForceVrs.assign(val);
                    recordUnsetEnv("RADV_FORCE_VRS");
                    seenKeys.insert(key);
                } else if (EqualsIgnoreCase(val, "2x1")) {
                    recordEnv("RADV_FORCE_VRS", "2x1");
                    seenKeys.insert(key);
                } else if (EqualsIgnoreCase(val, "2x2")) {
                    recordEnv("RADV_FORCE_VRS", "2x2");
                    seenKeys.insert(key);
                } else if (EqualsIgnoreCase(val, "1x2")) {
                    recordEnv("RADV_FORCE_VRS", "1x2");
                    seenKeys.insert(key);
                } else if (val.empty() || EqualsIgnoreCase(val, "auto") ||
                           EqualsIgnoreCase(val, "off") || EqualsIgnoreCase(val, "1x1") ||
                           val == "0" || EqualsIgnoreCase(val, "false")) {
                    recordUnsetEnv("RADV_FORCE_VRS");
                    seenKeys.insert(key);
                } else {
                    LogWarn("Ignoring unrecognized RADV_FORCE_VRS value: %.*s",
                            static_cast<int>(val.size()), val.data());
                }
            } else if (key == "RADV_SHADER_CACHE_CLEAR_EPOCH") {
                clearEpoch = ParseUint64Strict(val);
                seenKeys.insert(key);
            } else if (key == "RADV_BACKEND_MODE") {
                if (val.empty()) {
                    backendMode = "auto";
                    recordUnsetEnv("RADV_BACKEND_MODE");
                    seenKeys.insert(key);
                } else if (const char* normalized = NormalizeBackendMode(val)) {
                    backendMode = normalized;
                    recordEnv("RADV_BACKEND_MODE", normalized);
                    seenKeys.insert(key);
                } else {
                    LogWarn("Ignoring unrecognized RADV_BACKEND_MODE value: %.*s",
                            static_cast<int>(val.size()), val.data());
                }
            } else if (key == "MESA_GLTHREAD" || key == "ALLOW_GLSL_COMPAT_SHADERS") {
                const char* envKey = (key == "MESA_GLTHREAD") ? "mesa_glthread"
                                                              : "allow_glsl_compat_shaders";
                if (val.empty() || EqualsIgnoreCase(val, "auto")) {
                    recordUnsetEnv(envKey);
                    seenKeys.insert(key);
                } else {
                    bool b = false;
                    if (ParseBoolStrict(val, b)) {
                        recordEnv(envKey, b ? "true" : "false");
                        seenKeys.insert(key);
                    }
                }
            } else if (key == "RADV_DEBUG" || key == "ZINK_DEBUG" ||
                       key == "RADV_EXPERIMENTAL" ||
                       key == "RADV_XCLIPSE_ZPP" || key == "RADV_XCLIPSE_PERFMOD" ||
                       key == "RADV_XCLIPSE_KILL" ||
                       key == "RADV_XCLIPSE_FG_TARGET" ||
                       key == "RADV_XCLIPSE_MTYPE" ||
                       key == "MESA_VK_WSI_FORMAT_FILTER" ||
                       key == "MESA_SHADER_CACHE_MAX_SIZE" ||
                       key == "MESA_DISK_CACHE_SINGLE_FILE" ||
                       key == "MESA_DISK_CACHE_COMBINE_RW_WITH_RO_FOZ" ||
                       key == "MESA_DISK_CACHE_DATABASE") {
                const bool autoUnsets =
                    (key == "RADV_XCLIPSE_ZPP" || key == "RADV_XCLIPSE_PERFMOD" ||
                     key == "RADV_XCLIPSE_KILL" || key == "RADV_XCLIPSE_FG_TARGET" ||
                     key == "RADV_XCLIPSE_MTYPE" || key == "MESA_VK_WSI_FORMAT_FILTER");
                if (val.empty() || (autoUnsets && EqualsIgnoreCase(val, "auto"))) {
                    recordUnsetEnv(key.c_str());
                    seenKeys.insert(key);
                } else if (IsSafeFlagToken(val)) {
                    std::string vStr(val);
                    recordEnv(key.c_str(), vStr.c_str());
                    seenKeys.insert(key);
                }
            } else if (key == "MESA_SHADER_CACHE_DIR") {
                if (val.empty()) {
                    recordUnsetEnv("MESA_SHADER_CACHE_DIR");
                    seenKeys.insert(key);
                } else if (val.size() < 512 && val.front() == '/' &&
                           val.find("..") == std::string_view::npos) {
                    std::string vStr(val);
                    if (EnsureWritableDir(vStr)) {
                        recordEnv("MESA_SHADER_CACHE_DIR", vStr.c_str());
                        seenKeys.insert(key);
                    }
                }
            }
        });

        if (seenKeys.find("RADV_SHADER_CACHE_CLEAR_EPOCH") == seenKeys.end()) {
            if (const char* envEpoch = std::getenv("RADV_SHADER_CACHE_CLEAR_EPOCH");
                envEpoch != nullptr && envEpoch[0] != '\0') {
                clearEpoch = ParseUint64Strict(envEpoch);
            }
        }
        requestedClearEpoch_.store(clearEpoch, std::memory_order_release);

        if (seenKeys.find("RADV_BACKEND_MODE") == seenKeys.end()) {
            if (const char* envMode = std::getenv("RADV_BACKEND_MODE");
                envMode != nullptr && envMode[0] != '\0') {
                if (const char* normalized = NormalizeBackendMode(TrimView(envMode))) {
                    backendMode = normalized;
                    if (std::strcmp(envMode, normalized) != 0) {
                        recordEnv("RADV_BACKEND_MODE", normalized);
                    }
                }
            }
        }

        // Apply RADV_BACKEND_MODE semantics:
        // - "zink": ensure Kopper Zink overrides and configured GL/GLSL overrides are exported.
        // - "vulkan": leave GL/GLSL overrides untouched so native Vulkan stays clean.
        // - "auto": preserve launcher defaults + any explicitly configured GL/GLSL overrides.
        if (backendMode == "zink") {
            recordEnv("MESA_LOADER_DRIVER_OVERRIDE", "zink");
            recordEnv("GALLIUM_DRIVER", "zink");
            recordEnv("LIBGL_KOPPER_DRI2", "1");
            if (sawGlVer) {
                if (glVerOverride.empty()) {
                    recordUnsetEnv("MESA_GL_VERSION_OVERRIDE");
                    if (!sawGlslVer) {
                        recordUnsetEnv("MESA_GLSL_VERSION_OVERRIDE");
                    }
                } else {
                    recordEnv("MESA_GL_VERSION_OVERRIDE", glVerOverride.c_str());
                }
            }
            if (sawGlslVer) {
                if (glslVerOverride.empty()) {
                    recordUnsetEnv("MESA_GLSL_VERSION_OVERRIDE");
                } else {
                    recordEnv("MESA_GLSL_VERSION_OVERRIDE", glslVerOverride.c_str());
                }
            }
        } else if (backendMode == "vulkan") {
            if (sawGlVer && glVerOverride.empty()) {
                recordUnsetEnv("MESA_GL_VERSION_OVERRIDE");
                if (!sawGlslVer || glslVerOverride.empty()) {
                    recordUnsetEnv("MESA_GLSL_VERSION_OVERRIDE");
                }
            } else if (sawGlslVer && glslVerOverride.empty()) {
                recordUnsetEnv("MESA_GLSL_VERSION_OVERRIDE");
            }
            if (const char* envGl = std::getenv("MESA_GL_VERSION_OVERRIDE");
                envGl != nullptr && EqualsIgnoreCase(TrimView(envGl), "auto")) {
                recordUnsetEnv("MESA_GL_VERSION_OVERRIDE");
            }
            if (const char* envGlsl = std::getenv("MESA_GLSL_VERSION_OVERRIDE");
                envGlsl != nullptr && EqualsIgnoreCase(TrimView(envGlsl), "auto")) {
                recordUnsetEnv("MESA_GLSL_VERSION_OVERRIDE");
            }
        } else {
            if (sawGlVer) {
                if (glVerOverride.empty()) {
                    recordUnsetEnv("MESA_GL_VERSION_OVERRIDE");
                    if (!sawGlslVer) {
                        recordUnsetEnv("MESA_GLSL_VERSION_OVERRIDE");
                    }
                } else {
                    recordEnv("MESA_GL_VERSION_OVERRIDE", glVerOverride.c_str());
                }
            }
            if (sawGlslVer) {
                if (glslVerOverride.empty()) {
                    recordUnsetEnv("MESA_GLSL_VERSION_OVERRIDE");
                } else {
                    recordEnv("MESA_GLSL_VERSION_OVERRIDE", glslVerOverride.c_str());
                }
            }
        }

        auto resolveAutoEnvOrDefault = [&](const char* key, const char* autoVal, bool setWhenAbsent) {
            if (seenKeys.find(key) != seenKeys.end()) {
                return;
            }
            const char* existing = std::getenv(key);
            if (existing != nullptr && existing[0] != '\0') {
                if (EqualsIgnoreCase(TrimView(existing), "auto")) {
                    if (autoVal != nullptr && autoVal[0] != '\0') {
                        recordEnv(key, autoVal);
                    } else {
                        recordUnsetEnv(key);
                    }
                }
                return;
            }
            if (setWhenAbsent && autoVal != nullptr && autoVal[0] != '\0') {
                recordEnv(key, autoVal);
            }
        };

        if (seenKeys.find("RADV_PERFTEST") == seenKeys.end()) {
            if (const char* envPerftest = std::getenv("RADV_PERFTEST");
                envPerftest != nullptr && envPerftest[0] != '\0') {
                if (EqualsIgnoreCase(TrimView(envPerftest), "auto")) {
                    if (tuning.perftest[0] != '\0') {
                        recordEnv("RADV_PERFTEST", tuning.perftest);
                    } else {
                        recordUnsetEnv("RADV_PERFTEST");
                    }
                } else {
                    bool sawObsolete = false;
                    const std::string filtered = SanitizeRadvPerftest(
                        envPerftest, sawObsolete, chip != XclipseChip::kUnknown);
                    if (filtered.empty()) {
                        recordUnsetEnv("RADV_PERFTEST");
                    } else if (filtered != envPerftest) {
                        recordEnv("RADV_PERFTEST", filtered.c_str());
                    }
                }
                seenKeys.insert("RADV_PERFTEST");
            }
        }

        // Apply per-GPU defaults when radv_fsr.cfg did not specify a key, and ALWAYS resolve
        // literal "auto" values exported by ZL2 / FCL so "auto" never leaks into libvulkan_radeon.so.
        auto applyDefaultIfAbsent = [&](const char* key, const char* value) {
            if (seenKeys.find(key) != seenKeys.end()) {
                return;
            }
            const char* existing = std::getenv(key);
            if (existing != nullptr && existing[0] != '\0') {
                return;
            }
            recordEnv(key, value);
        };

        resolveAutoEnvOrDefault("RADV_XCLIPSE_NOPF",
                                chip != XclipseChip::kUnknown ? (tuning.nopf ? "1" : "0") : "",
                                chip != XclipseChip::kUnknown);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_PACE",
                                chip != XclipseChip::kUnknown ? (tuning.pace ? "1" : "0") : "",
                                chip != XclipseChip::kUnknown);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_MESH",
                                chip != XclipseChip::kUnknown ? (tuning.mesh ? "1" : "0") : "",
                                chip != XclipseChip::kUnknown);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_PBB", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_BC6H_RGBA16F", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_BC7_ASTC", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_FILTER3D", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_DCC_SMALL", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_NO_BC_EMU", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_LLC", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_TFQ", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_DCC", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_DBFLUSH", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_RBCLEAN", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_BC5_ALIAS", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_BC7_ALIAS", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_BC7SRGB_RGBA8", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_BCSNORM_EXACT", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_BC4_BC3", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_ANTILAG", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_FG", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_FG_TARGET", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_FILTER16", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_DLC", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_BC_CACHE", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_UF", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_PAL_HEAPS", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_MTYPE", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_LDS128", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_LICM", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_RUNROLL", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_CSATOMW32", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_BVH8", "", false);
        resolveAutoEnvOrDefault("MESA_VK_WSI_FORMAT_FILTER", "", false);
        resolveAutoEnvOrDefault("MESA_SHADER_CACHE_DISABLE", "", false);
        resolveAutoEnvOrDefault("RADV_FSR_HAL_FORCE_SCALE", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_ZPP", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_PERFMOD", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_KILL", "", false);
        auto normalizeDriconfBoolEnv = [&](const char* lowerKey, const char* upperKey) {
            if (seenKeys.find(upperKey) != seenKeys.end()) {
                return;
            }
            const char* rawUpper = std::getenv(upperKey);
            const char* rawLower = std::getenv(lowerKey);
            const char* chosen = (rawLower != nullptr && rawLower[0] != '\0') ? rawLower : rawUpper;
            if (chosen == nullptr) {
                return;
            }
            if (rawUpper != nullptr && rawLower == nullptr) {
                recordUnsetEnv(upperKey);
            }
            const std::string_view v = TrimView(chosen);
            if (v.empty() || EqualsIgnoreCase(v, "auto")) {
                recordUnsetEnv(lowerKey);
            } else {
                bool b = false;
                if (ParseBoolStrict(v, b)) {
                    recordEnv(lowerKey, b ? "true" : "false");
                }
            }
        };
        normalizeDriconfBoolEnv("mesa_glthread", "MESA_GLTHREAD");
        normalizeDriconfBoolEnv("allow_glsl_compat_shaders", "ALLOW_GLSL_COMPAT_SHADERS");
        if (seenKeys.find("RADV_XCLIPSE_VRS") == seenKeys.end()) {
            if (const char* envVrs = std::getenv("RADV_XCLIPSE_VRS"); envVrs != nullptr) {
                const std::string_view vrs = TrimView(envVrs);
                if (EqualsIgnoreCase(vrs, "2x1")) {
                    recordEnv("RADV_XCLIPSE_VRS", "2x1");
                    sawXclipseVrs = true;
                } else if (EqualsIgnoreCase(vrs, "2x2")) {
                    recordEnv("RADV_XCLIPSE_VRS", "2x2");
                    sawXclipseVrs = true;
                } else if (EqualsIgnoreCase(vrs, "1x2")) {
                    LogWarn("Ignoring unsupported RADV_XCLIPSE_VRS=1x2 (upstream refuses 1x2 on Xclipse)");
                    recordUnsetEnv("RADV_XCLIPSE_VRS");
                    sawXclipseVrs = true;
                } else if (EqualsIgnoreCase(vrs, "off") || EqualsIgnoreCase(vrs, "1x1") ||
                           vrs == "0" || EqualsIgnoreCase(vrs, "false")) {
                    recordUnsetEnv("RADV_XCLIPSE_VRS");
                    sawXclipseVrs = true;
                } else {
                    recordUnsetEnv("RADV_XCLIPSE_VRS");
                }
            }
        }
        resolveAutoEnvOrDefault("RADV_XCLIPSE_PERF", "", false);
        resolveAutoEnvOrDefault("RADV_XCLIPSE_LOG", "", false);
        resolveAutoEnvOrDefault("MESA_VK_WSI_PRESENT_MODE", "", false);
        resolveAutoEnvOrDefault("MESA_GRALLOC_LINEAR", "", false);
        resolveAutoEnvOrDefault("MESA_GL_VERSION_OVERRIDE", "", false);
        resolveAutoEnvOrDefault("MESA_GLSL_VERSION_OVERRIDE", "", false);
        resolveAutoEnvOrDefault("RADV_PERFTEST", tuning.perftest, tuning.perftest[0] != '\0');

        if (chip != XclipseChip::kUnknown) {
            if (legacyForceVrs.empty() && seenKeys.find("RADV_FORCE_VRS") == seenKeys.end()) {
                if (const char* envVrs = std::getenv("RADV_FORCE_VRS"); envVrs != nullptr) {
                    legacyForceVrs.assign(TrimView(envVrs));
                }
            }
            if (std::getenv("RADV_FORCE_VRS") != nullptr) {
                recordUnsetEnv("RADV_FORCE_VRS");
            }
            if (!sawXclipseVrs && !legacyForceVrs.empty()) {
                if (EqualsIgnoreCase(legacyForceVrs, "2x1") ||
                    EqualsIgnoreCase(legacyForceVrs, "2x2")) {
                    const char* norm = EqualsIgnoreCase(legacyForceVrs, "2x2") ? "2x2" : "2x1";
                    recordEnv("RADV_XCLIPSE_VRS", norm);
                    LogInfo("Translated legacy RADV_FORCE_VRS=%s -> RADV_XCLIPSE_VRS=%s",
                            legacyForceVrs.c_str(), norm);
                } else if (EqualsIgnoreCase(legacyForceVrs, "1x2")) {
                    LogWarn("Ignoring unsupported RADV_FORCE_VRS=1x2 (upstream refuses 1x2 on Xclipse)");
                    recordUnsetEnv("RADV_XCLIPSE_VRS");
                } else if (EqualsIgnoreCase(legacyForceVrs, "auto") ||
                           EqualsIgnoreCase(legacyForceVrs, "off") ||
                           EqualsIgnoreCase(legacyForceVrs, "1x1") ||
                           legacyForceVrs == "0" ||
                           EqualsIgnoreCase(legacyForceVrs, "false")) {
                    recordUnsetEnv("RADV_XCLIPSE_VRS");
                }
            }
        } else if (seenKeys.find("RADV_FORCE_VRS") == seenKeys.end()) {
            if (const char* envVrs = std::getenv("RADV_FORCE_VRS"); envVrs != nullptr) {
                const std::string_view vrs = TrimView(envVrs);
                if (vrs.empty() || EqualsIgnoreCase(vrs, "auto") || EqualsIgnoreCase(vrs, "off") ||
                    EqualsIgnoreCase(vrs, "1x1") || vrs == "0" || EqualsIgnoreCase(vrs, "false")) {
                    recordUnsetEnv("RADV_FORCE_VRS");
                }
            }
        }

        // Set lightweight shader cache defaults without walking/clearing cache under dlopen locks.
        const char* cacheDisabledEnv = std::getenv("MESA_SHADER_CACHE_DISABLE");
        const bool cacheDisabled =
            (cacheDisabledEnv && (std::strcmp(cacheDisabledEnv, "1") == 0 ||
                                  EqualsIgnoreCase(cacheDisabledEnv, "true")));
        if (!cacheDisabled) {
            applyDefaultIfAbsent("MESA_SHADER_CACHE_MAX_SIZE", "1G");
            const char* dbModeEnv = std::getenv("MESA_DISK_CACHE_DATABASE");
            const bool useDbCache =
                (dbModeEnv != nullptr && (std::strcmp(dbModeEnv, "1") == 0 ||
                                          EqualsIgnoreCase(dbModeEnv, "true")));
            if (useDbCache) {
                recordUnsetEnv("MESA_DISK_CACHE_SINGLE_FILE");
                recordUnsetEnv("MESA_DISK_CACHE_COMBINE_RW_WITH_RO_FOZ");
            } else {
                applyDefaultIfAbsent("MESA_DISK_CACHE_SINGLE_FILE", "1");
                applyDefaultIfAbsent("MESA_DISK_CACHE_COMBINE_RW_WITH_RO_FOZ", "1");
            }
            if (seenKeys.find("MESA_SHADER_CACHE_DIR") == seenKeys.end()) {
                const char* existingCacheDir = std::getenv("MESA_SHADER_CACHE_DIR");
                const bool isFusePath =
                    (existingCacheDir != nullptr) &&
                    (StartsWithIgnoreCase(existingCacheDir, "/sdcard/") ||
                     StartsWithIgnoreCase(existingCacheDir, "/storage/"));
                if (existingCacheDir == nullptr || existingCacheDir[0] == '\0' || isFusePath) {
                    const std::string hostPkg = DetectAppPackageFromCmdline();
                    const std::string activeDir = ResolveWritableCacheDir(path, hostPkg);
                    if (!activeDir.empty()) {
                        if (isFusePath) {
                            LogWarn("Overriding FUSE MESA_SHADER_CACHE_DIR='%s' with internal cache '%s'",
                                    existingCacheDir, activeDir.c_str());
                        }
                        cachedHostPkg_ = hostPkg;
                        cachedWritableCacheDir_ = activeDir;
                        recordEnv("MESA_SHADER_CACHE_DIR", activeDir.c_str());
                    }
                }
            }
        }

        const char* sourceLabel = loadedCfg ? path.c_str() : "launcher-env";
        if (!appliedSummary.empty()) {
            LogInfo("Applied driver env [%s] (chip=%s): %s",
                    sourceLabel,
                    XclipseChipName(chip),
                    appliedSummary.c_str());
        } else {
            LogInfo("Driver env initialized [%s] (chip=%s)", sourceLabel, XclipseChipName(chip));
        }
    });
}

void ConfigManager::WriteTelemetryForActiveCache(uint64_t appliedEpoch,
                                                 const std::string& activeCacheDir,
                                                 const std::string& hostPkg) const {
    if (cfgPath_.empty() || activeCacheDir.empty()) {
        return;
    }
    const char* maxSizeEnv = std::getenv("MESA_SHADER_CACHE_MAX_SIZE");
    const uint64_t limitBytes = ParseCacheLimitBytes(maxSizeEnv ? maxSizeEnv : "1G");
    CacheStats stats{};
    MeasureCacheDirRecursive(activeCacheDir, false, 0, stats);
    WriteCacheStateTelemetry(cfgPath_, activeCacheDir, hostPkg, appliedEpoch, limitBytes, stats);
}

void ConfigManager::RefreshShaderCacheTelemetry() {
    const char* inProbe = std::getenv("RADV_FSR_IN_PROBE_APP");
    if (inProbe && std::strcmp(inProbe, "1") == 0) {
        return;
    }
    std::string activeDir;
    std::string hostPkg;
    {
        std::lock_guard<std::mutex> reloadLock(reloadMutex_);
        activeDir = cachedWritableCacheDir_;
        hostPkg = cachedHostPkg_;
    }
    if (activeDir.empty()) {
        return;
    }
    WriteTelemetryForActiveCache(
        appliedClearEpoch_.load(std::memory_order_acquire), activeDir, hostPkg);
}

void ConfigManager::ProcessShaderCacheIfNeeded() {
    std::call_once(cacheOnce_, [this]() {
        const char* inProbe = std::getenv("RADV_FSR_IN_PROBE_APP");
        if (inProbe && std::strcmp(inProbe, "1") == 0) {
            return;
        }
        const uint64_t requestedEpoch = requestedClearEpoch_.load(std::memory_order_acquire);
        const char* cacheDisabledEnv = std::getenv("MESA_SHADER_CACHE_DISABLE");
        const bool cacheDisabled =
            (cacheDisabledEnv && (std::strcmp(cacheDisabledEnv, "1") == 0 ||
                                  EqualsIgnoreCase(cacheDisabledEnv, "true")));
        if (cacheDisabled && requestedEpoch == 0) {
            return;
        }

        std::string hostPkg = cachedHostPkg_.empty() ? DetectAppPackageFromCmdline() : cachedHostPkg_;
        std::string activeCacheDir;
        const char* existingCacheDir = std::getenv("MESA_SHADER_CACHE_DIR");
        if (!cachedWritableCacheDir_.empty() &&
            (existingCacheDir == nullptr || cachedWritableCacheDir_ == existingCacheDir)) {
            activeCacheDir = cachedWritableCacheDir_;
        } else if (existingCacheDir != nullptr && existingCacheDir[0] == '/' &&
                   std::strlen(existingCacheDir) < 512 &&
                   std::strstr(existingCacheDir, "..") == nullptr &&
                   EnsureWritableDir(existingCacheDir)) {
            activeCacheDir = existingCacheDir;
        } else {
            activeCacheDir = ResolveWritableCacheDir(cfgPath_, hostPkg);
        }
        if (activeCacheDir.empty()) {
            return;
        }
        {
            std::lock_guard<std::mutex> reloadLock(reloadMutex_);
            cachedHostPkg_ = hostPkg;
            cachedWritableCacheDir_ = activeCacheDir;
        }

        uint64_t appliedEpoch = ReadClearEpoch(activeCacheDir);
        if (requestedEpoch > appliedEpoch) {
            if (IsSafeCacheDirPath(activeCacheDir)) {
                ClearDirectoryContentsRecursive(activeCacheDir, 0);
                if (WriteClearEpoch(activeCacheDir, requestedEpoch)) {
                    appliedEpoch = requestedEpoch;
                    LogInfo("Cleared shader cache in %s (epoch=%llu)",
                            activeCacheDir.c_str(),
                            static_cast<unsigned long long>(appliedEpoch));
                } else {
                    LogWarn("Cleared shader cache in %s but failed to persist epoch=%llu",
                            activeCacheDir.c_str(),
                            static_cast<unsigned long long>(requestedEpoch));
                }
            } else {
                LogWarn("Skipping deferred cache clear on non-standard dir: %s",
                        activeCacheDir.c_str());
            }
        }
        appliedClearEpoch_.store(appliedEpoch, std::memory_order_release);
        if (!cacheDisabled && IsSafeCacheDirPath(activeCacheDir)) {
            const char* maxSizeEnv = std::getenv("MESA_SHADER_CACHE_MAX_SIZE");
            const uint64_t limitBytes = ParseCacheLimitBytes(maxSizeEnv ? maxSizeEnv : "1G");
            CacheStats preStats{};
            MeasureCacheDirRecursive(activeCacheDir, false, 0, preStats);
            if (limitBytes > 0 && preStats.totalBytes > limitBytes) {
                ClearDirectoryContentsRecursive(activeCacheDir, 0);
                if (appliedEpoch > 0) {
                    WriteClearEpoch(activeCacheDir, appliedEpoch);
                }
                LogInfo("Auto-pruned shader cache in %s (%llu > %llu bytes limit)",
                        activeCacheDir.c_str(),
                        static_cast<unsigned long long>(preStats.totalBytes),
                        static_cast<unsigned long long>(limitBytes));
            }
        }
        WriteTelemetryForActiveCache(appliedEpoch, activeCacheDir, hostPkg);
    });
}

void ConfigManager::Initialize() {
    ApplyDriverEnvFromConfig();
    std::call_once(initOnce_, [this]() {
        std::lock_guard<std::mutex> reloadLock(reloadMutex_);
        const XclipseChip chip = detectedChip_.load(std::memory_order_acquire) != XclipseChip::kUnknown
                                     ? detectedChip_.load(std::memory_order_acquire)
                                     : DetectXclipseSoCModel();
        detectedChip_.store(chip, std::memory_order_release);
        const ChipDefaultTuning tuning = GetChipDefaultTuning(chip);

        ConfigValues chipDefaults;
        chipDefaults.scale = tuning.scale;
        chipDefaults.sharpness = tuning.sharpness;
        chipDefaults.safeRt = tuning.safeRt;
        chipDefaults_ = chipDefaults;

        ConfigValues baseline = chipDefaults;
        if (const char* v = std::getenv("RADV_FSR_ENABLE")) {
            baseline.enable = ParseBool(v, baseline.enable);
        }
        if (const char* v = std::getenv("RADV_FSR_SCALE")) {
            if (EqualsIgnoreCase(TrimView(v), "auto")) {
                baseline.scale = chipDefaults_.scale;
            } else {
                float parsed = baseline.scale;
                if (ParseClampedFloatStrict(v, 0.50f, 1.00f, parsed)) {
                    baseline.scale = parsed;
                    envHasScale_ = true;
                }
            }
        }
        if (const char* v = std::getenv("RADV_FSR_SHARPNESS")) {
            if (EqualsIgnoreCase(TrimView(v), "auto")) {
                baseline.sharpness = chipDefaults_.sharpness;
            } else {
                float parsed = baseline.sharpness;
                if (ParseClampedFloatStrict(v, 0.0f, 2.0f, parsed)) {
                    baseline.sharpness = parsed;
                    envHasSharpness_ = true;
                }
            }
        }
        if (const char* v = std::getenv("RADV_FSR_FP16")) {
            baseline.fp16 = ParseBool(v, baseline.fp16);
        }
        if (const char* v = std::getenv("RADV_XCLIPSE_SAFE_RT")) {
            if (EqualsIgnoreCase(TrimView(v), "auto")) {
                baseline.safeRt = chipDefaults_.safeRt;
            } else {
                bool parsed = baseline.safeRt;
                if (ParseBoolStrict(v, parsed)) {
                    baseline.safeRt = parsed;
                    envHasSafeRt_ = true;
                }
            }
        }
        envBaseline_ = baseline;

        if (cfgPath_.empty()) {
            const char* cfgEnv = std::getenv("RADV_FSR_CFG_PATH");
            cfgPath_ = (cfgEnv && cfgEnv[0] != '\0') ? cfgEnv : kDefaultCfgPath;
        }

        ConfigValues initial = envBaseline_;
        struct stat st {};
        uint64_t initialHash = 0;
        if (ParseConfigFile(cfgPath_.c_str(), envBaseline_, initial, &st, &initialHash)) {
            lastMtimeNs_ = static_cast<int64_t>(st.st_mtim.tv_sec) * 1'000'000'000LL +
                           static_cast<int64_t>(st.st_mtim.tv_nsec);
            lastCtimeNs_ = static_cast<int64_t>(st.st_ctim.tv_sec) * 1'000'000'000LL +
                           static_cast<int64_t>(st.st_ctim.tv_nsec);
            lastFileSize_ = static_cast<int64_t>(st.st_size);
            lastInode_ = static_cast<uint64_t>(st.st_ino);
            lastContentHash_ = initialHash;
            hasLastContentHash_ = true;
            postSecondHashVerified_ = false;
        }

        {
            std::lock_guard<std::mutex> lock(configMutex_);
            lockedValues_ = initial;
            lockedGeneration_ = 1;
            PublishSnapshotLocked(initial, 1u);
        }
        lastPollNs_.store(MonotonicNowNs(), std::memory_order_release);
        initialized_.store(true, std::memory_order_release);
    });
    ProcessShaderCacheIfNeeded();
}

void ConfigManager::RefineChipFromVulkan(uint32_t vendorId,
                                         uint32_t deviceId,
                                         const char* deviceName) {
    Initialize();
    if (detectedChip_.load(std::memory_order_acquire) != XclipseChip::kUnknown) {
        return;
    }
    const XclipseChip refined = ClassifyXclipseFromVulkan(vendorId, deviceId, deviceName);
    if (refined == XclipseChip::kUnknown) {
        return;
    }
    std::lock_guard<std::mutex> reloadLock(reloadMutex_);
    if (detectedChip_.load(std::memory_order_relaxed) != XclipseChip::kUnknown) {
        return;
    }
    detectedChip_.store(refined, std::memory_order_release);
    const ChipDefaultTuning tuning = GetChipDefaultTuning(refined);
    LogInfo("Refined Xclipse GPU from Vulkan device info: %s (vendor=0x%x device=0x%x name=%s)",
            XclipseChipName(refined),
            vendorId,
            deviceId,
            deviceName ? deviceName : "");
    chipDefaults_.scale = tuning.scale;
    chipDefaults_.sharpness = tuning.sharpness;
    chipDefaults_.safeRt = tuning.safeRt;
    if (!envHasScale_) {
        envBaseline_.scale = tuning.scale;
    }
    if (!envHasSharpness_) {
        envBaseline_.sharpness = tuning.sharpness;
    }
    if (!envHasSafeRt_) {
        envBaseline_.safeRt = tuning.safeRt;
    }
    ConfigValues next = envBaseline_;
    struct stat st {};
    uint64_t refinedHash = 0;
    if (!cfgPath_.empty() &&
        ParseConfigFile(cfgPath_.c_str(), envBaseline_, next, &st, &refinedHash)) {
        lastMtimeNs_ = static_cast<int64_t>(st.st_mtim.tv_sec) * 1'000'000'000LL +
                       static_cast<int64_t>(st.st_mtim.tv_nsec);
        lastCtimeNs_ = static_cast<int64_t>(st.st_ctim.tv_sec) * 1'000'000'000LL +
                       static_cast<int64_t>(st.st_ctim.tv_nsec);
        lastFileSize_ = static_cast<int64_t>(st.st_size);
        lastInode_ = static_cast<uint64_t>(st.st_ino);
        lastContentHash_ = refinedHash;
        hasLastContentHash_ = true;
        postSecondHashVerified_ = false;
    }
    ApplyParsedValues(next, true);
}

void ConfigManager::PollHotReload() {
    if (!initialized_.load(std::memory_order_acquire)) {
        Initialize();
    }
    const int64_t nowNs = MonotonicNowNs();
    int64_t prevPollNs = lastPollNs_.load(std::memory_order_relaxed);
    if (nowNs - prevPollNs < kHotReloadIntervalNs) {
        return;
    }
    if (!lastPollNs_.compare_exchange_strong(
            prevPollNs, nowNs, std::memory_order_acq_rel, std::memory_order_relaxed)) {
        return;
    }

    std::lock_guard<std::mutex> reloadLock(reloadMutex_);
    struct stat st {};
    if (cfgPath_.empty() || stat(cfgPath_.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
        if (lastFileSize_ >= 0) {
            lastMtimeNs_ = -1;
            lastCtimeNs_ = -1;
            lastFileSize_ = -1;
            lastInode_ = 0;
            lastContentHash_ = 0;
            hasLastContentHash_ = false;
            postSecondHashVerified_ = false;
            ApplyParsedValues(envBaseline_, true);
        }
        return;
    }

    const int64_t mtimeNs = static_cast<int64_t>(st.st_mtim.tv_sec) * 1'000'000'000LL +
                            static_cast<int64_t>(st.st_mtim.tv_nsec);
    const int64_t ctimeNs = static_cast<int64_t>(st.st_ctim.tv_sec) * 1'000'000'000LL +
                            static_cast<int64_t>(st.st_ctim.tv_nsec);
    const int64_t fileSize = static_cast<int64_t>(st.st_size);
    const uint64_t inode = static_cast<uint64_t>(st.st_ino);

    if (fileSize == 0) {
        // Retry quickly after catching a transient 0-byte mid-write truncate.
        lastPollNs_.store(nowNs - (kHotReloadIntervalNs - kHotReloadEmptyRetryNs),
                          std::memory_order_release);
        return;
    }

    const bool metadataUnchanged =
        (mtimeNs == lastMtimeNs_ && ctimeNs == lastCtimeNs_ && fileSize == lastFileSize_ &&
         inode == lastInode_);
    if (metadataUnchanged && hasLastContentHash_) {
        if (postSecondHashVerified_) {
            return;
        }
        struct timespec realTs {};
        clock_gettime(CLOCK_REALTIME, &realTs);
        const int64_t ageSec = static_cast<int64_t>(realTs.tv_sec) - static_cast<int64_t>(st.st_mtim.tv_sec);
        // Android FUSE timestamps often have 1s granularity; verify content hash once past the
        // write second so same-second, same-size in-place edits (e.g. 0<->1 or 0.67<->0.77) are
        // always detected regardless of the 8s polling interval.
        if (fileSize > 16384) {
            if (ageSec >= 2) {
                postSecondHashVerified_ = true;
            }
            return;
        }
        uint64_t quickHash = 0;
        if (ComputeSmallFileHash(cfgPath_.c_str(), quickHash) && quickHash == lastContentHash_) {
            if (ageSec >= 2) {
                postSecondHashVerified_ = true;
            }
            return;
        }
    }

    ConfigValues parsed;
    struct stat parsedSt {};
    uint64_t parsedHash = 0;
    if (!ParseConfigFile(cfgPath_.c_str(), envBaseline_, parsed, &parsedSt, &parsedHash)) {
        if (lastFileSize_ >= 0) {
            lastMtimeNs_ = -1;
            lastCtimeNs_ = -1;
            lastFileSize_ = -1;
            lastInode_ = 0;
            lastContentHash_ = 0;
            hasLastContentHash_ = false;
            postSecondHashVerified_ = false;
            ApplyParsedValues(envBaseline_, true);
        }
        return;
    }
    if (parsedSt.st_size == 0) {
        lastPollNs_.store(nowNs - (kHotReloadIntervalNs - kHotReloadEmptyRetryNs),
                          std::memory_order_release);
        return;
    }

    lastMtimeNs_ = static_cast<int64_t>(parsedSt.st_mtim.tv_sec) * 1'000'000'000LL +
                   static_cast<int64_t>(parsedSt.st_mtim.tv_nsec);
    lastCtimeNs_ = static_cast<int64_t>(parsedSt.st_ctim.tv_sec) * 1'000'000'000LL +
                   static_cast<int64_t>(parsedSt.st_ctim.tv_nsec);
    lastFileSize_ = static_cast<int64_t>(parsedSt.st_size);
    lastInode_ = static_cast<uint64_t>(parsedSt.st_ino);
    lastContentHash_ = parsedHash;
    hasLastContentHash_ = true;
    postSecondHashVerified_ = false;
    ApplyParsedValues(parsed, true);
}

bool ConfigManager::ParseConfigFile(const char* path,
                                    const ConfigValues& base,
                                    ConfigValues& out,
                                    struct stat* outStat,
                                    uint64_t* outContentHash) const {
    out = base;
    return ForEachConfigEntry(
        path,
        outStat,
        [&](std::string_view key, std::string_view val) {
            ApplyKeyValue(key, val, chipDefaults_, out);
        },
        outContentHash);
}

void ConfigManager::PublishSnapshotLocked(const ConfigValues& vals, uint64_t gen) {
    const uint64_t seq = snapshotSeq_.load(std::memory_order_relaxed);
    snapshotSeq_.store(seq + 1u, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    enable_.store(vals.enable, std::memory_order_relaxed);
    fp16_.store(vals.fp16, std::memory_order_relaxed);
    safeRt_.store(vals.safeRt, std::memory_order_relaxed);
    scaleBits_.store(std::bit_cast<uint32_t>(vals.scale), std::memory_order_relaxed);
    sharpnessBits_.store(std::bit_cast<uint32_t>(vals.sharpness), std::memory_order_relaxed);
    generation_.store(gen, std::memory_order_relaxed);
    snapshotSeq_.store(seq + 2u, std::memory_order_release);
}

void ConfigManager::ApplyParsedValues(const ConfigValues& next, bool logChange) {
    uint64_t newGen = 0;
    bool fp16Changed = false;
    bool safeRtChanged = false;
    bool runtimeChanged = false;
    {
        std::lock_guard<std::mutex> lock(configMutex_);
        if (!ValuesDiffer(lockedValues_, next)) {
            return;
        }
        runtimeChanged =
            lockedValues_.enable != next.enable ||
            std::fabs(lockedValues_.scale - next.scale) > 0.0005f ||
            std::fabs(lockedValues_.sharpness - next.sharpness) > 0.0005f;
        fp16Changed = (lockedValues_.fp16 != next.fp16);
        safeRtChanged = (lockedValues_.safeRt != next.safeRt);
        lockedValues_ = next;
        if (runtimeChanged) {
            newGen = ++lockedGeneration_;
        } else {
            newGen = lockedGeneration_;
        }
        PublishSnapshotLocked(next, newGen);
    }

    if (logChange) {
        if (!runtimeChanged) {
            if (fp16Changed) {
                LogInfo("Config RADV_FSR_FP16=%d saved (applies on next launch)",
                        next.fp16 ? 1 : 0);
            }
            if (safeRtChanged) {
                LogInfo("Config RADV_XCLIPSE_SAFE_RT=%d saved (applies on next launch)",
                        next.safeRt ? 1 : 0);
            }
        } else {
            LogInfo(
                "Config updated (gen=%llu): enable=%d scale=%.2f sharpness=%.2f fp16=%d safe_rt=%d",
                static_cast<unsigned long long>(newGen),
                next.enable ? 1 : 0,
                static_cast<double>(next.scale),
                static_cast<double>(next.sharpness),
                next.fp16 ? 1 : 0,
                next.safeRt ? 1 : 0);
        }
    }
}

ConfigSnapshot ConfigManager::Snapshot() const {
    ConfigSnapshot snap;
    while (true) {
        const uint64_t s1 = snapshotSeq_.load(std::memory_order_acquire);
        if ((s1 & 1u) != 0u) {
            continue;
        }
        snap.generation = generation_.load(std::memory_order_relaxed);
        snap.enable = enable_.load(std::memory_order_relaxed);
        snap.scale = std::bit_cast<float>(scaleBits_.load(std::memory_order_relaxed));
        snap.sharpness = std::bit_cast<float>(sharpnessBits_.load(std::memory_order_relaxed));
        snap.fp16 = fp16_.load(std::memory_order_relaxed);
        snap.safeRt = safeRt_.load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);
        const uint64_t s2 = snapshotSeq_.load(std::memory_order_relaxed);
        if (s1 == s2) {
            return snap;
        }
    }
}

bool ConfigManager::IsEnabled() const {
    return enable_.load(std::memory_order_relaxed);
}

bool ConfigManager::Fp16Enabled() const {
    return fp16_.load(std::memory_order_relaxed);
}

bool ConfigManager::SafeRtEnabled() const {
    return safeRt_.load(std::memory_order_relaxed);
}

XclipseChip ConfigManager::DetectedChip() const {
    return detectedChip_.load(std::memory_order_acquire);
}

const std::string& ConfigManager::ConfigPath() const {
    return cfgPath_;
}

}  // namespace radv_fsr
