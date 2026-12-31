#include <android/log.h>

#include <atomic>
#include <cerrno>

struct hw_module_t;

namespace {

std::atomic<bool> gLoggedOnce{false};

void LogHardwareFallbackOnce(const char* id) {
    if (!gLoggedOnce.exchange(true, std::memory_order_relaxed)) {
        __android_log_print(
            ANDROID_LOG_INFO,
            "RADV_FSR",
            "libhardware stub invoked for '%s'; returning -ENOENT for Mesa AHB fallback",
            id ? id : "(null)");
    }
}

}  // namespace

extern "C" {

__attribute__((visibility("default"))) int hw_get_module_by_class(
    const char* class_id,
    const char* /* inst */,
    const struct hw_module_t** module) {
    if (module != nullptr) {
        *module = nullptr;
    }
    LogHardwareFallbackOnce(class_id);
    return -ENOENT;
}

__attribute__((visibility("default"))) int hw_get_module(
    const char* id,
    const struct hw_module_t** module) {
    return hw_get_module_by_class(id, nullptr, module);
}

}  // extern "C"
