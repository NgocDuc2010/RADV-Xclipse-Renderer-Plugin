#include "xclipse_detect.h"

#include <sys/system_properties.h>

#include <cctype>
#include <cstdio>
#include <string>
#include <string_view>

namespace radv_fsr {

namespace {

std::string NormalizeForMatch(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    bool lastSpace = true;
    for (char raw : input) {
        const unsigned char c = static_cast<unsigned char>(raw);
        if (c == '_' || c == '-' || std::isspace(c)) {
            if (!lastSpace) {
                out.push_back(' ');
                lastSpace = true;
            }
        } else {
            out.push_back(static_cast<char>(std::tolower(c)));
            lastSpace = false;
        }
    }
    if (!out.empty() && out.back() == ' ') {
        out.pop_back();
    }
    return out;
}

bool ContainsToken(std::string_view hay, std::string_view needle) {
    size_t pos = 0;
    while ((pos = hay.find(needle, pos)) != std::string_view::npos) {
        const size_t after = pos + needle.size();
        const bool okBefore =
            (pos == 0) || !std::isalnum(static_cast<unsigned char>(hay[pos - 1]));
        const bool okAfter =
            (after >= hay.size()) || !std::isdigit(static_cast<unsigned char>(hay[after]));
        if (okBefore && okAfter) {
            return true;
        }
        pos += 1;
    }
    return false;
}

XclipseChip ClassifyNormalized(std::string_view hay) {
    if (hay.empty()) {
        return XclipseChip::kUnknown;
    }
    if (ContainsToken(hay, "s5e9965") || ContainsToken(hay, "xclipse 960") ||
        ContainsToken(hay, "xclipse960") || ContainsToken(hay, "exynos 2600") ||
        ContainsToken(hay, "exynos2600") || ContainsToken(hay, "exynos9965") ||
        ContainsToken(hay, "erd9965") || ContainsToken(hay, "universal9965") ||
        ContainsToken(hay, "radv juno")) {
        return XclipseChip::k960;
    }
    if (ContainsToken(hay, "s5e9955") || ContainsToken(hay, "xclipse 950") ||
        ContainsToken(hay, "xclipse950") || ContainsToken(hay, "exynos 2500") ||
        ContainsToken(hay, "exynos2500") || ContainsToken(hay, "exynos9955") ||
        ContainsToken(hay, "erd9955") || ContainsToken(hay, "universal9955") ||
        ContainsToken(hay, "radv galileo")) {
        return XclipseChip::k950;
    }
    if (ContainsToken(hay, "s5e9945") || ContainsToken(hay, "xclipse 940") ||
        ContainsToken(hay, "xclipse940") || ContainsToken(hay, "exynos 2400") ||
        ContainsToken(hay, "exynos2400") || ContainsToken(hay, "exynos9945") ||
        ContainsToken(hay, "erd9945") || ContainsToken(hay, "universal9945") ||
        ContainsToken(hay, "radv magellan") || ContainsToken(hay, "magellan carl") ||
        ContainsToken(hay, "radv calypso")) {
        return XclipseChip::k940;
    }
    if (ContainsToken(hay, "s5e9925") || ContainsToken(hay, "s5e9935") ||
        ContainsToken(hay, "xclipse 920") || ContainsToken(hay, "xclipse920") ||
        ContainsToken(hay, "exynos 2200") || ContainsToken(hay, "exynos2200") ||
        ContainsToken(hay, "exynos9925") || ContainsToken(hay, "exynos9935") ||
        ContainsToken(hay, "erd9925") || ContainsToken(hay, "erd9935") ||
        ContainsToken(hay, "universal9925") || ContainsToken(hay, "universal9935") ||
        ContainsToken(hay, "radv vangoghlite") || ContainsToken(hay, "vangoghlite") ||
        ContainsToken(hay, "vangogh lite")) {
        return XclipseChip::k920;
    }
    if (ContainsToken(hay, "s5e8865") || ContainsToken(hay, "xclipse 550") ||
        ContainsToken(hay, "xclipse550") || ContainsToken(hay, "exynos 1680") ||
        ContainsToken(hay, "exynos1680") || ContainsToken(hay, "exynos8865") ||
        ContainsToken(hay, "erd8865") || ContainsToken(hay, "universal8865") ||
        ContainsToken(hay, "radv triton")) {
        return XclipseChip::k550;
    }
    if (ContainsToken(hay, "s5e8855") || ContainsToken(hay, "xclipse 540") ||
        ContainsToken(hay, "xclipse540") || ContainsToken(hay, "exynos 1580") ||
        ContainsToken(hay, "exynos1580") || ContainsToken(hay, "exynos8855") ||
        ContainsToken(hay, "erd8855") || ContainsToken(hay, "universal8855") ||
        ContainsToken(hay, "radv ariel")) {
        return XclipseChip::k540;
    }
    if (ContainsToken(hay, "s5e8845") || ContainsToken(hay, "xclipse 530") ||
        ContainsToken(hay, "xclipse530") || ContainsToken(hay, "exynos 1480") ||
        ContainsToken(hay, "exynos1480") || ContainsToken(hay, "exynos8845") ||
        ContainsToken(hay, "erd8845") || ContainsToken(hay, "universal8845") ||
        ContainsToken(hay, "radv titan")) {
        return XclipseChip::k530;
    }
    return XclipseChip::kUnknown;
}

std::string ReadPropNormalized(const char* name) {
    char buf[PROP_VALUE_MAX]{};
    const int len = __system_property_get(name, buf);
    if (len <= 0) {
        return {};
    }
    return NormalizeForMatch(std::string_view(buf, static_cast<size_t>(len)));
}

}  // namespace

XclipseChip DetectXclipseSoCModel() {
    static const XclipseChip kCached = []() -> XclipseChip {
        std::string combined = ReadPropNormalized("ro.soc.model") + " " +
                               ReadPropNormalized("ro.hardware.vulkan") + " " +
                               ReadPropNormalized("ro.hardware") + " " +
                               ReadPropNormalized("ro.boot.hardware") + " " +
                               ReadPropNormalized("ro.hardware.chipname") + " " +
                               ReadPropNormalized("ro.board.platform") + " " +
                               ReadPropNormalized("ro.product.board");
        XclipseChip chip = ClassifyNormalized(combined);
        if (chip != XclipseChip::kUnknown) {
            return chip;
        }
        if (FILE* f = std::fopen("/sys/kernel/gpu/gpu_model", "r")) {
            char buf[128]{};
            if (std::fgets(buf, sizeof(buf), f) != nullptr) {
                combined += ' ';
                combined += NormalizeForMatch(buf);
            }
            std::fclose(f);
            chip = ClassifyNormalized(combined);
        }
        return chip;
    }();
    return kCached;
}

XclipseChip ClassifyXclipseFromVulkan(uint32_t vendorId,
                                      uint32_t deviceId,
                                      const char* deviceName) {
    // Classify by deviceName first because PCI device ID 0x73a0 is shared across Xclipse parts.
    if (deviceName != nullptr && deviceName[0] != '\0') {
        const XclipseChip byName = ClassifyNormalized(NormalizeForMatch(deviceName));
        if (byName != XclipseChip::kUnknown) {
            return byName;
        }
    }
    if (vendorId == 0x144du || vendorId == 0x1002u) {
        const uint32_t hi = deviceId >> 16;
        switch (hi) {
            case 0x0460u:
                return XclipseChip::k960;
            case 0x0360u:
                return XclipseChip::k950;
            case 0x0330u:
                return XclipseChip::k550;
            case 0x0260u:
                return XclipseChip::k940;
            case 0x0230u:
                return XclipseChip::k540;
            case 0x0130u:
                return XclipseChip::k530;
            case 0x0060u:
                return XclipseChip::k920;
            default:
                break;
        }
        // Only Samsung's proprietary driver uniquely identifies Xclipse 920 via 0x144d:0x73a0;
        // radv-xclipse (0x1002) reuses 0x73a0 across multiple Xclipse parts.
        if (vendorId == 0x144du && deviceId == 0x73a0u) {
            return XclipseChip::k920;
        }
    }
    return XclipseChip::kUnknown;
}

const char* XclipseChipName(XclipseChip chip) {
    switch (chip) {
        case XclipseChip::k530:
            return "Xclipse 530";
        case XclipseChip::k540:
            return "Xclipse 540";
        case XclipseChip::k550:
            return "Xclipse 550";
        case XclipseChip::k920:
            return "Xclipse 920";
        case XclipseChip::k940:
            return "Xclipse 940";
        case XclipseChip::k950:
            return "Xclipse 950";
        case XclipseChip::k960:
            return "Xclipse 960";
        default:
            return "Unknown";
    }
}

ChipDefaultTuning GetChipDefaultTuning(XclipseChip chip) {
    switch (chip) {
        case XclipseChip::k530:
            return {0.59f, 0.80f, false, false, false, true, "nircache"};
        case XclipseChip::k540:
        case XclipseChip::k550:
            return {0.67f, 0.80f, false, true, false, true, "nircache"};
        case XclipseChip::k920:
            return {0.67f, 0.80f, false, false, true, true, "nircache"};
        case XclipseChip::k940:
            return {0.77f, 0.90f, false, true, false, true, "nircache"};
        case XclipseChip::k950:
        case XclipseChip::k960:
            return {0.77f, 0.90f, true, true, false, true, "nircache"};
        case XclipseChip::kUnknown:
        default:
            return {0.67f, 0.80f, false, false, false, false, ""};
    }
}

}  // namespace radv_fsr
