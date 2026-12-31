package com.radvxclipse.renderer.model

import android.os.Build
import androidx.compose.runtime.Immutable
import com.radvxclipse.renderer.data.ConfigFlagUtils
import java.util.Locale
import kotlin.math.abs

enum class FsrPreset(
    val scale: Float
) {
    ULTRA_QUALITY(0.77f),
    QUALITY(0.67f),
    BALANCED(0.59f),
    PERFORMANCE(0.50f),
    RCAS_ONLY(1.00f);

    companion object {
        fun exactMatchOrNull(scale: Float): FsrPreset? {
            return entries.firstOrNull { abs(it.scale - scale) < 0.005f }
        }
    }
}

enum class BackendMode(val cfgValue: String) {
    AUTO("auto"),
    NATIVE_VULKAN("vulkan"),
    KOPPER_ZINK("zink");

    companion object {
        fun fromCfg(raw: String?): BackendMode {
            val v = raw?.trim()?.lowercase(Locale.ROOT).orEmpty()
            return when {
                v.isEmpty() || v == "auto" || v.startsWith("auto") -> AUTO
                v == "vulkan" || v.contains("native vulkan") -> NATIVE_VULKAN
                v == "zink" || v.contains("zink") || v.contains("kopper") -> KOPPER_ZINK
                else -> AUTO
            }
        }
    }
}

enum class PresentMode(val cfgValue: String) {
    MAILBOX("mailbox"),
    FIFO("fifo"),
    IMMEDIATE("immediate"),
    RELAXED("relaxed");

    companion object {
        fun fromCfg(raw: String?): PresentMode {
            val v = raw?.trim()?.lowercase(Locale.ROOT).orEmpty()
            return entries.firstOrNull { it.cfgValue == v } ?: MAILBOX
        }
    }
}

enum class GlVersionOverride(val glValue: String, val glslValue: String) {
    GL_46("4.6", "460"),
    GL_45("4.5", "450"),
    GL_43("4.3", "430"),
    GL_33("3.3", "330"),
    AUTO("auto", "");

    companion object {
        fun fromCfg(raw: String?): GlVersionOverride {
            val v = raw?.trim()?.lowercase(Locale.ROOT).orEmpty()
            return entries.firstOrNull { it.glValue == v } ?: AUTO
        }
    }
}

enum class PbbMode(val cfgValue: String) {
    AUTO("auto"),
    UPSTREAM("0"),
    FORCE_ON("1");

    companion object {
        fun fromCfg(raw: String?): PbbMode {
            return when (raw?.trim()?.lowercase(Locale.ROOT).orEmpty()) {
                "1", "true", "yes", "on" -> FORCE_ON
                "0", "false", "no", "off" -> UPSTREAM
                else -> AUTO
            }
        }
    }
}

enum class VrsMode(val cfgValue: String) {
    OFF("off"),
    VRS_2X1("2x1"),
    VRS_2X2("2x2");

    companion object {
        fun fromCfg(raw: String?): VrsMode {
            val v = raw?.trim()?.lowercase(Locale.ROOT).orEmpty()
            return when (v) {
                "2x1" -> VRS_2X1
                "2x2" -> VRS_2X2
                else -> OFF
            }
        }
    }
}

enum class DriverLogLevel(val cfgValue: Int) {
    OFF(0),
    BASIC(1),
    VERBOSE(2);

    companion object {
        fun fromCfg(raw: Int): DriverLogLevel {
            return entries.firstOrNull { it.cfgValue == raw } ?: OFF
        }
    }
}

enum class MinecraftProfile {
    RECOMMENDED,
    MAX_FPS,
    IRIS_SHADERS,
    SAFE_MODE
}

enum class ComponentLoadState {
    LOADED,
    AVAILABLE,
    UNAVAILABLE
}

enum class XclipseModel(
    val displayName: String,
    val isXclipse: Boolean,
    val architecture: String,
    val marketingSoc: String
) {
    XCLIPSE_530("Xclipse 530", true, "RDNA 2 (GFX10.3)", "Samsung Exynos 1480"),
    XCLIPSE_540("Xclipse 540", true, "RDNA 3 (GFX11)", "Samsung Exynos 1580"),
    XCLIPSE_550("Xclipse 550", true, "RDNA 3.5 (GFX11.5)", "Samsung Exynos 1680"),
    XCLIPSE_920("Xclipse 920", true, "RDNA 2 (GFX10.3)", "Samsung Exynos 2200"),
    XCLIPSE_940("Xclipse 940", true, "RDNA 3 (GFX11)", "Samsung Exynos 2400"),
    XCLIPSE_950("Xclipse 950", true, "RDNA 3.5 (GFX11.5)", "Samsung Exynos 2500"),
    XCLIPSE_960("Xclipse 960", true, "RDNA 4 (GFX12)", "Samsung Exynos 2600"),
    NON_XCLIPSE("Non-Xclipse", false, "ARM64 (arm64-v8a)", "");

    fun recommendedPreset(): PluginConfig {
        val base = PluginConfig(
            backendMode = BackendMode.AUTO,
            presentMode = PresentMode.MAILBOX,
            glVersionOverride = GlVersionOverride.GL_46,
            shaderCacheEnabled = true,
            fsrEnabled = true,
            fp16Enabled = true,
            vrsMode = VrsMode.OFF,
            pbbMode = PbbMode.AUTO,
            bc6hRgba16fEnabled = false,
            radvPerftest = if (isXclipse) "nircache" else "",
            radvDebug = "",
            zinkDebug = "",
            driverLogLevel = DriverLogLevel.OFF,
            perfTelemetryEnabled = false
        )
        return when (this) {
            XCLIPSE_530 -> base.copy(
                fsrScale = FsrPreset.BALANCED.scale,
                rcasSharpness = 0.80f,
                safeRtEnabled = false,
                paceEnabled = false,
                nopfEnabled = false,
                meshShadersEnabled = true
            )
            XCLIPSE_540, XCLIPSE_550 -> base.copy(
                fsrScale = FsrPreset.QUALITY.scale,
                rcasSharpness = 0.80f,
                safeRtEnabled = false,
                paceEnabled = false,
                nopfEnabled = true,
                meshShadersEnabled = true
            )
            XCLIPSE_920 -> base.copy(
                fsrScale = FsrPreset.QUALITY.scale,
                rcasSharpness = 0.80f,
                safeRtEnabled = false,
                paceEnabled = true,
                nopfEnabled = false,
                meshShadersEnabled = true
            )
            XCLIPSE_940 -> base.copy(
                fsrScale = FsrPreset.ULTRA_QUALITY.scale,
                rcasSharpness = 0.90f,
                safeRtEnabled = false,
                paceEnabled = false,
                nopfEnabled = true,
                meshShadersEnabled = true
            )
            XCLIPSE_950, XCLIPSE_960 -> base.copy(
                fsrScale = FsrPreset.ULTRA_QUALITY.scale,
                rcasSharpness = 0.90f,
                safeRtEnabled = true,
                paceEnabled = false,
                nopfEnabled = true,
                meshShadersEnabled = true
            )
            NON_XCLIPSE -> base.copy(
                fsrScale = FsrPreset.QUALITY.scale,
                rcasSharpness = 0.80f,
                safeRtEnabled = false,
                paceEnabled = false,
                nopfEnabled = false,
                meshShadersEnabled = false,
                radvPerftest = ""
            )
        }
    }

    fun minecraftProfileConfig(
        profile: MinecraftProfile,
        current: PluginConfig = PluginConfig()
    ): PluginConfig {
        val rec = recommendedPreset()
        return when (profile) {
            MinecraftProfile.RECOMMENDED -> rec
            MinecraftProfile.MAX_FPS -> {
                val keepNativeVulkan = (current.backendMode == BackendMode.NATIVE_VULKAN)
                rec.copy(
                    backendMode = if (keepNativeVulkan) BackendMode.NATIVE_VULKAN else rec.backendMode,
                    shaderCacheEnabled = true,
                    presentMode = PresentMode.MAILBOX,
                    paceEnabled = (this == XCLIPSE_920),
                    fsrEnabled = !keepNativeVulkan,
                    fsrScale = when (this) {
                        XCLIPSE_530 -> FsrPreset.PERFORMANCE.scale
                        XCLIPSE_960 -> FsrPreset.QUALITY.scale
                        else -> FsrPreset.BALANCED.scale
                    },
                    rcasSharpness = when (this) {
                        XCLIPSE_940, XCLIPSE_950, XCLIPSE_960 -> 0.85f
                        else -> 0.80f
                    },
                    fp16Enabled = true,
                    vrsMode = if (isXclipse) VrsMode.VRS_2X1 else VrsMode.OFF,
                    pbbMode = PbbMode.AUTO,
                    bc6hRgba16fEnabled = false,
                    radvPerftest = if (isXclipse) "nircache" else ""
                )
            }
            MinecraftProfile.IRIS_SHADERS -> rec.copy(
                shaderCacheEnabled = true,
                backendMode = BackendMode.KOPPER_ZINK,
                presentMode = PresentMode.MAILBOX,
                glVersionOverride = GlVersionOverride.GL_46,
                fsrEnabled = true,
                fsrScale = when (this) {
                    XCLIPSE_530 -> FsrPreset.PERFORMANCE.scale
                    XCLIPSE_540, XCLIPSE_550, XCLIPSE_920, NON_XCLIPSE -> FsrPreset.BALANCED.scale
                    XCLIPSE_940, XCLIPSE_950 -> FsrPreset.QUALITY.scale
                    XCLIPSE_960 -> FsrPreset.ULTRA_QUALITY.scale
                },
                rcasSharpness = 0.80f,
                fp16Enabled = true,
                vrsMode = VrsMode.OFF,
                bc6hRgba16fEnabled = false,
                radvPerftest = if (isXclipse) "nircache" else ""
            )
            MinecraftProfile.SAFE_MODE -> PluginConfig(
                backendMode = BackendMode.AUTO,
                presentMode = PresentMode.FIFO,
                glVersionOverride = GlVersionOverride.AUTO,
                shaderCacheEnabled = current.shaderCacheEnabled,
                fsrEnabled = false,
                fsrScale = FsrPreset.RCAS_ONLY.scale,
                rcasSharpness = 0.80f,
                fp16Enabled = false,
                vrsMode = VrsMode.OFF,
                safeRtEnabled = (this == XCLIPSE_950 || this == XCLIPSE_960),
                paceEnabled = (this == XCLIPSE_920),
                nopfEnabled = when (this) {
                    XCLIPSE_540,
                    XCLIPSE_550,
                    XCLIPSE_940,
                    XCLIPSE_950,
                    XCLIPSE_960 -> true
                    else -> false
                },
                meshShadersEnabled = false,
                pbbMode = PbbMode.AUTO,
                bc6hRgba16fEnabled = false,
                radvPerftest = "",
                radvDebug = "",
                zinkDebug = "",
                driverLogLevel = DriverLogLevel.BASIC,
                perfTelemetryEnabled = false
            )
        }
    }

    companion object {
        private val RE_960 = Regex(
            """xclipse[\s_-]*960|exynos[\s_-]*(?:2600|9965)|erd9965|universal9965|radv[\s_-]*juno|(?<![a-z0-9])s5e9965(?![0-9])"""
        )
        private val RE_950 = Regex(
            """xclipse[\s_-]*950|exynos[\s_-]*(?:2500|9955)|erd9955|universal9955|radv[\s_-]*galileo|(?<![a-z0-9])s5e9955(?![0-9])"""
        )
        private val RE_940 = Regex(
            """xclipse[\s_-]*940|exynos[\s_-]*(?:2400|9945)|erd9945|universal9945|radv[\s_-]*magellan(?:[\s_-]*carl)?|magellan[\s_-]*carl|radv[\s_-]*calypso|(?<![a-z0-9])s5e9945(?![0-9])"""
        )
        private val RE_920 = Regex(
            """xclipse[\s_-]*920|exynos[\s_-]*(?:2200|99[23]5)|erd9925|erd9935|universal9925|universal9935|radv[\s_-]*vangogh[\s_-]*lite|vangogh[\s_-]*lite|(?<![a-z0-9])s5e99[23]5(?![0-9])"""
        )
        private val RE_550 = Regex(
            """xclipse[\s_-]*550|exynos[\s_-]*(?:1680|8865)|erd8865|universal8865|radv[\s_-]*triton|(?<![a-z0-9])s5e8865(?![0-9])"""
        )
        private val RE_540 = Regex(
            """xclipse[\s_-]*540|exynos[\s_-]*(?:1580|8855)|erd8855|universal8855|radv[\s_-]*ariel|(?<![a-z0-9])s5e8855(?![0-9])"""
        )
        private val RE_530 = Regex(
            """xclipse[\s_-]*530|exynos[\s_-]*(?:1480|8845)|erd8845|universal8845|radv[\s_-]*titan|(?<![a-z0-9])s5e8845(?![0-9])"""
        )

        private fun classifyFromPciIds(vendorId: String, deviceId: String): XclipseModel? {
            if (!vendorId.equals("0x144d", ignoreCase = true) &&
                !vendorId.equals("0x1002", ignoreCase = true)
            ) {
                return null
            }
            val parsed = deviceId.trim().removePrefix("0x").removePrefix("0X").toLongOrNull(16)
                ?: return null
            return when ((parsed ushr 16).toInt()) {
                0x0460 -> XCLIPSE_960
                0x0360 -> XCLIPSE_950
                0x0330 -> XCLIPSE_550
                0x0260 -> XCLIPSE_940
                0x0230 -> XCLIPSE_540
                0x0130 -> XCLIPSE_530
                0x0060 -> XCLIPSE_920
                else -> if (vendorId.equals("0x144d", ignoreCase = true) && parsed == 0x73a0L) XCLIPSE_920 else null
            }
        }

        fun detect(
            radvDeviceName: String,
            systemDeviceName: String,
            driverInfo: String,
            sysfsGpuModel: String = "",
            socProps: String = "",
            vendorId: String = "",
            deviceId: String = "",
            fallbackVendorId: String = "",
            fallbackDeviceId: String = ""
        ): XclipseModel {
            val socModel = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                Build.SOC_MODEL.orEmpty()
            } else {
                ""
            }
            val combined = listOf(
                radvDeviceName,
                systemDeviceName,
                driverInfo,
                sysfsGpuModel,
                socProps,
                socModel,
                Build.HARDWARE.orEmpty(),
                Build.BOARD.orEmpty()
            ).joinToString(" ").lowercase(Locale.ROOT)

            return when {
                RE_960.containsMatchIn(combined) -> XCLIPSE_960
                RE_950.containsMatchIn(combined) -> XCLIPSE_950
                RE_940.containsMatchIn(combined) -> XCLIPSE_940
                RE_920.containsMatchIn(combined) -> XCLIPSE_920
                RE_550.containsMatchIn(combined) -> XCLIPSE_550
                RE_540.containsMatchIn(combined) -> XCLIPSE_540
                RE_530.containsMatchIn(combined) -> XCLIPSE_530
                else -> classifyFromPciIds(vendorId, deviceId)
                    ?: classifyFromPciIds(fallbackVendorId, fallbackDeviceId)
                    ?: NON_XCLIPSE
            }
        }
    }
}

@Immutable
data class PluginConfig(
    val backendMode: BackendMode = BackendMode.AUTO,
    val presentMode: PresentMode = PresentMode.MAILBOX,
    val glVersionOverride: GlVersionOverride = GlVersionOverride.GL_46,
    val shaderCacheEnabled: Boolean = true,
    val fsrEnabled: Boolean = true,
    val fsrScale: Float = FsrPreset.QUALITY.scale,
    val rcasSharpness: Float = 0.80f,
    val fp16Enabled: Boolean = true,
    val vrsMode: VrsMode = VrsMode.OFF,
    val safeRtEnabled: Boolean = false,
    val paceEnabled: Boolean = false,
    val nopfEnabled: Boolean = false,
    val meshShadersEnabled: Boolean = false,
    val pbbMode: PbbMode = PbbMode.AUTO,
    val bc6hRgba16fEnabled: Boolean = false,
    val radvPerftest: String = "nircache",
    val radvDebug: String = "",
    val zinkDebug: String = "",
    val driverLogLevel: DriverLogLevel = DriverLogLevel.OFF,
    val perfTelemetryEnabled: Boolean = false
) {
    fun matchesProfile(other: PluginConfig): Boolean {
        return backendMode == other.backendMode &&
            presentMode == other.presentMode &&
            glVersionOverride == other.glVersionOverride &&
            shaderCacheEnabled == other.shaderCacheEnabled &&
            fsrEnabled == other.fsrEnabled &&
            abs(fsrScale - other.fsrScale) < 0.005f &&
            abs(rcasSharpness - other.rcasSharpness) < 0.005f &&
            fp16Enabled == other.fp16Enabled &&
            vrsMode == other.vrsMode &&
            safeRtEnabled == other.safeRtEnabled &&
            paceEnabled == other.paceEnabled &&
            nopfEnabled == other.nopfEnabled &&
            meshShadersEnabled == other.meshShadersEnabled &&
            pbbMode == other.pbbMode &&
            bc6hRgba16fEnabled == other.bc6hRgba16fEnabled &&
            ConfigFlagUtils.migrateLegacyPerftest(radvPerftest).equals(
                ConfigFlagUtils.migrateLegacyPerftest(other.radvPerftest),
                ignoreCase = true
            ) &&
            ConfigFlagUtils.sanitizeFlagText(radvDebug).equals(
                ConfigFlagUtils.sanitizeFlagText(other.radvDebug),
                ignoreCase = true
            ) &&
            ConfigFlagUtils.sanitizeFlagText(zinkDebug).equals(
                ConfigFlagUtils.sanitizeFlagText(other.zinkDebug),
                ignoreCase = true
            ) &&
            driverLogLevel == other.driverLogLevel &&
            perfTelemetryEnabled == other.perfTelemetryEnabled
    }
}

@Immutable
data class VulkanProbeResult(
    val available: Boolean = false,
    val error: String = "",
    val instanceApiVersion: String = "",
    val deviceApiVersion: String = "",
    val deviceName: String = "",
    val driverName: String = "",
    val driverInfo: String = "",
    val vendorId: String = "",
    val deviceId: String = "",
    val shaderFloat16: Boolean = false,
    val hasFp16Int8Ext: Boolean = false,
    val hasRayTracingPipeline: Boolean = false,
    val hasAccelStruct: Boolean = false
)

@Immutable
data class NativeLibInfo(
    val name: String,
    val present: Boolean,
    val sizeBytes: Long,
    val elfValid: Boolean,
    val aligned16Kb: Boolean = false,
    val exportsVerified: Boolean = false,
    val loaded: Boolean = false
)

@Immutable
data class LauncherStatus(
    val displayName: String,
    val packageName: String,
    val installed: Boolean,
    val versionName: String? = null
)

@Immutable
data class HardwareReport(
    val nativeLibDir: String = "",
    val detectedModel: XclipseModel = XclipseModel.NON_XCLIPSE,
    val cpuDisplayName: String = "",
    val cpuCores: Int = 0,
    val allLibs16KbAligned: Boolean = true,
    val systemVulkan: VulkanProbeResult = VulkanProbeResult(),
    val radvVulkan: VulkanProbeResult = VulkanProbeResult(),
    val nativeLibs: List<NativeLibInfo> = emptyList(),
    val launchers: List<LauncherStatus> = emptyList(),
    val probeError: String? = null
) {
    val primaryGpuName: String
        get() = when {
            detectedModel.isXclipse -> "Samsung ${detectedModel.displayName}"
            systemVulkan.deviceName.isNotBlank() -> systemVulkan.deviceName
            radvVulkan.deviceName.isNotBlank() -> radvVulkan.deviceName
            else -> Build.HARDWARE.orEmpty()
                .trim()
                .takeUnless {
                    val low = it.lowercase(Locale.ROOT)
                    low.isBlank() ||
                        low == "unknown" ||
                        low == "default" ||
                        low == "n/a" ||
                        low == "none" ||
                        low == "generic"
                }
                .orEmpty()
        }

    val fp16Wave32Supported: Boolean
        get() = radvVulkan.shaderFloat16 ||
            (radvVulkan.hasFp16Int8Ext && radvVulkan.deviceApiVersion.startsWith("1.0.")) ||
            systemVulkan.shaderFloat16 ||
            (systemVulkan.hasFp16Int8Ext && systemVulkan.deviceApiVersion.startsWith("1.0.")) ||
            (detectedModel.isXclipse && (radvVulkan.available || systemVulkan.available))

    val rtExtensionsPresent: Boolean
        get() = radvVulkan.hasRayTracingPipeline ||
            radvVulkan.hasAccelStruct ||
            systemVulkan.hasRayTracingPipeline ||
            systemVulkan.hasAccelStruct

    val driverDisplayText: String
        get() = when {
            radvVulkan.available -> buildString {
                append(radvVulkan.driverName.ifBlank { "RADV-Xclipse" })
                if (radvVulkan.driverInfo.isNotBlank()) {
                    append(" • ")
                    append(radvVulkan.driverInfo)
                }
            }
            systemVulkan.available -> buildString {
                append(systemVulkan.driverName)
                if (systemVulkan.driverInfo.isNotBlank()) {
                    if (isNotEmpty()) append(" • ")
                    append(systemVulkan.driverInfo)
                }
            }
            else -> radvVulkan.error.ifBlank { "Mesa RADV-Xclipse" }
        }

    val architectureDisplayText: String
        get() = if (detectedModel.isXclipse) {
            "${detectedModel.architecture} • arm64-v8a"
        } else {
            val activeProbe = if (systemVulkan.available) systemVulkan else radvVulkan
            val vendor = activeProbe.vendorId.lowercase(Locale.ROOT)
            val gpuLower = activeProbe.deviceName.lowercase(Locale.ROOT)
            when {
                vendor == "0x5143" || "adreno" in gpuLower -> "Qualcomm Adreno • arm64-v8a"
                "immortalis" in gpuLower -> "ARM Immortalis • arm64-v8a"
                vendor == "0x13b5" || "mali" in gpuLower -> "ARM Mali • arm64-v8a"
                vendor == "0x1010" || "powervr" in gpuLower -> "PowerVR • arm64-v8a"
                vendor == "0x1002" || vendor == "0x144d" -> "AMD RDNA • arm64-v8a"
                vendor == "0x10de" || "tegra" in gpuLower || "nvidia" in gpuLower -> "NVIDIA • arm64-v8a"
                vendor == "0x8086" || "intel" in gpuLower -> "Intel • arm64-v8a"
                else -> {
                    val ids = listOf(activeProbe.vendorId, activeProbe.deviceId)
                        .filter { it.isNotBlank() && it != "0x0000" }
                        .joinToString(":")
                    if (ids.isNotEmpty()) "${detectedModel.architecture} • $ids" else detectedModel.architecture
                }
            }
        }
}

@Immutable
data class SyncStatus(
    val filePath: String = "",
    val lastSavedTime: String? = null,
    val error: String? = null,
    val autoSyncEnabled: Boolean = true,
    val isSyncing: Boolean = false,
    val hasPendingChanges: Boolean = false,
    val usingPrivateFallback: Boolean = false
)

@Immutable
data class ShaderCacheInfo(
    val activeCacheDir: String = "",
    val totalSizeBytes: Long = 0L,
    val limitBytes: Long = 1024L * 1024L * 1024L,
    val totalFileCount: Int = 0,
    val isDirectlyAccessible: Boolean = true,
    val pendingDeferredClear: Boolean = false,
    val isScanning: Boolean = false,
    val isClearing: Boolean = false
)
