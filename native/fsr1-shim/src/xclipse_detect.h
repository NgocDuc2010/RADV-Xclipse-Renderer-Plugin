#pragma once

#include <cstdint>

namespace radv_fsr {

enum class XclipseChip {
    kUnknown,
    k530,
    k540,
    k550,
    k920,
    k940,
    k950,
    k960,
};

struct ChipDefaultTuning {
    float scale = 0.67f;
    float sharpness = 0.80f;
    bool safeRt = false;
    bool nopf = false;
    bool pace = false;
    bool mesh = false;
    const char* perftest = "";
};

XclipseChip DetectXclipseSoCModel();
XclipseChip ClassifyXclipseFromVulkan(uint32_t vendorId, uint32_t deviceId, const char* deviceName);
const char* XclipseChipName(XclipseChip chip);
ChipDefaultTuning GetChipDefaultTuning(XclipseChip chip);

}  // namespace radv_fsr
