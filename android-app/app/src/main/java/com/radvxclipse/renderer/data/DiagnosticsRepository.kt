package com.radvxclipse.renderer.data

import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import com.radvxclipse.renderer.BuildConfig
import com.radvxclipse.renderer.model.HardwareReport
import com.radvxclipse.renderer.model.LauncherStatus
import com.radvxclipse.renderer.model.NativeLibInfo
import com.radvxclipse.renderer.model.ShaderCacheInfo
import com.radvxclipse.renderer.model.VulkanProbeResult
import com.radvxclipse.renderer.model.XclipseModel
import com.radvxclipse.renderer.model.formatByteSize
import com.radvxclipse.renderer.model.normalizeVersionTag
import com.radvxclipse.renderer.nativeprobe.GpuProbeNative
import java.util.Locale
import org.json.JSONArray
import org.json.JSONObject

class DiagnosticsRepository(private val context: Context) {

    fun probeHardware(): HardwareReport {
        val libDir = context.applicationInfo.nativeLibraryDir.orEmpty()
        val launchers = detectLaunchers()

        return runCatching {
            val rawJson = GpuProbeNative.nativeProbe(libDir)
            val root = JSONObject(rawJson)
            val sysVk = parseVulkanProbe(root.optJSONObject("systemVulkan"))
            val radvVk = parseVulkanProbe(root.optJSONObject("radvVulkan"))
            val libs = parseNativeLibs(root.optJSONArray("nativeLibs"))
            val cpuHardware = root.optString("cpuHardware", "")
            val cpuCores = root.optInt("cpuCores", Runtime.getRuntime().availableProcessors())
            val allAligned = root.optBoolean("allLibs16KbAligned", true)
            val sysfsGpuModel = root.optString("sysfsGpuModel", "")
            val socProps = root.optString("socProps", "")
            val radvIdsValid = radvVk.available &&
                radvVk.vendorId.isNotBlank() &&
                !radvVk.vendorId.equals("0x0000", ignoreCase = true)
            val model = XclipseModel.detect(
                radvDeviceName = radvVk.deviceName,
                systemDeviceName = sysVk.deviceName,
                driverInfo = radvVk.driverInfo.ifBlank { sysVk.driverInfo },
                sysfsGpuModel = sysfsGpuModel,
                socProps = socProps,
                vendorId = if (radvIdsValid) radvVk.vendorId else sysVk.vendorId,
                deviceId = if (radvIdsValid) radvVk.deviceId else sysVk.deviceId,
                fallbackVendorId = if (radvIdsValid) sysVk.vendorId else "",
                fallbackDeviceId = if (radvIdsValid) sysVk.deviceId else ""
            )
            val cpuName = resolveCpuDisplayName(model, cpuHardware)
            HardwareReport(
                nativeLibDir = root.optString("nativeLibDir", libDir),
                detectedModel = model,
                cpuDisplayName = cpuName,
                cpuCores = cpuCores,
                allLibs16KbAligned = allAligned,
                systemVulkan = sysVk,
                radvVulkan = radvVk,
                nativeLibs = libs,
                launchers = launchers
            )
        }.getOrElse { exc ->
            val fallbackModel = XclipseModel.detect("", "", "")
            HardwareReport(
                nativeLibDir = libDir,
                detectedModel = fallbackModel,
                cpuDisplayName = resolveCpuDisplayName(fallbackModel, ""),
                cpuCores = Runtime.getRuntime().availableProcessors(),
                allLibs16KbAligned = false,
                launchers = launchers,
                probeError = exc.message ?: exc.javaClass.simpleName
            )
        }
    }

    private fun cleanField(raw: String?): String {
        val trimmed = raw?.trim().orEmpty()
        if (trimmed.isEmpty()) return ""
        return when (trimmed.lowercase(Locale.ROOT)) {
            "unknown", "default", "n/a", "none", "generic" -> ""
            else -> trimmed
        }
    }

    private fun resolveCpuDisplayName(
        model: XclipseModel,
        cpuHardware: String
    ): String {
        if (model.isXclipse && model.marketingSoc.isNotBlank()) {
            return model.marketingSoc
        }
        val socManuf = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            cleanField(Build.SOC_MANUFACTURER)
        } else {
            ""
        }
        val socModel = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            cleanField(Build.SOC_MODEL)
        } else {
            ""
        }
        val cleanCpuHw = cleanField(cpuHardware)
        val cleanBuildHw = cleanField(Build.HARDWARE)
        return when {
            socModel.isNotBlank() && socManuf.isNotBlank() &&
                !socModel.contains(socManuf, ignoreCase = true) -> "$socManuf $socModel"
            socModel.isNotBlank() -> socModel
            cleanCpuHw.isNotBlank() -> cleanCpuHw
            cleanBuildHw.isNotBlank() -> cleanBuildHw
            else -> "ARM64 SoC"
        }
    }

    private fun detectLaunchers(): List<LauncherStatus> {
        val pm = context.packageManager
        val groups = listOf(
            "Fold Craft Launcher (FCL)" to listOf(
                "com.tungsten.fcl",
                "com.tungsten.fcl.debug",
                "com.tungsten.fcl.dev",
                "com.tungsten.fcl.canary"
            ),
            "Zalith Launcher" to listOf(
                "com.movtery.zalithlauncher",
                "com.movtery.zalithlauncher.debug"
            ),
            "Zalith Launcher 2" to listOf(
                "com.movtery.zalithlauncher.v2",
                "com.movtery.zalithlauncher.v2.debug",
                "com.movtery.zalithlauncher.v2.canary",
                "com.movtery.zalithlauncher2",
                "com.movtery.zalithlauncher2.debug",
                "com.movtery.zalithlauncher2.canary"
            )
        )

        return groups.flatMap { (title, packages) ->
            val installedMatches = packages.mapNotNull { pkg ->
                queryPackageInfo(pm, pkg)?.let { info ->
                    val label = when {
                        pkg.contains("canary") -> "$title (Canary)"
                        pkg.endsWith(".dev") -> "$title (Dev)"
                        pkg.endsWith(".debug") -> "$title (Debug)"
                        else -> title
                    }
                    LauncherStatus(
                        displayName = label,
                        packageName = pkg,
                        installed = true,
                        versionName = info.versionName.orEmpty()
                    )
                }
            }
            if (installedMatches.isNotEmpty()) {
                installedMatches
            } else {
                listOf(
                    LauncherStatus(
                        displayName = title,
                        packageName = packages.first(),
                        installed = false,
                        versionName = null
                    )
                )
            }
        }
    }

    @Suppress("DEPRECATION")
    private fun queryPackageInfo(pm: PackageManager, packageName: String) = runCatching {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            pm.getPackageInfo(packageName, PackageManager.PackageInfoFlags.of(0))
        } else {
            pm.getPackageInfo(packageName, 0)
        }
    }.getOrNull()

    private fun parseVulkanProbe(obj: JSONObject?): VulkanProbeResult {
        if (obj == null) return VulkanProbeResult()
        return VulkanProbeResult(
            available = obj.optBoolean("available", false),
            error = obj.optString("error", ""),
            instanceApiVersion = obj.optString("instanceApiVersion", ""),
            deviceApiVersion = obj.optString("deviceApiVersion", ""),
            deviceName = obj.optString("deviceName", ""),
            driverName = obj.optString("driverName", ""),
            driverInfo = obj.optString("driverInfo", ""),
            vendorId = obj.optString("vendorId", ""),
            deviceId = obj.optString("deviceId", ""),
            shaderFloat16 = obj.optBoolean("shaderFloat16", false),
            hasFp16Int8Ext = obj.optBoolean("hasFp16Int8Ext", false),
            hasRayTracingPipeline = obj.optBoolean("hasRayTracingPipeline", false),
            hasAccelStruct = obj.optBoolean("hasAccelStruct", false)
        )
    }

    private fun parseNativeLibs(arr: JSONArray?): List<NativeLibInfo> {
        if (arr == null) return emptyList()
        return buildList(arr.length()) {
            for (i in 0 until arr.length()) {
                val item = arr.optJSONObject(i) ?: continue
                add(
                    NativeLibInfo(
                        name = item.optString("name", ""),
                        present = item.optBoolean("present", false),
                        sizeBytes = item.optLong("sizeBytes", 0L),
                        elfValid = item.optBoolean("elfValid", false),
                        aligned16Kb = item.optBoolean("aligned16Kb", false),
                        exportsVerified = item.optBoolean("exportsVerified", false),
                        loaded = item.optBoolean("loaded", false)
                    )
                )
            }
        }
    }

    fun buildDiagnosticReport(
        report: HardwareReport,
        formattedConfig: String,
        cfgPath: String,
        shaderCache: ShaderCacheInfo = ShaderCacheInfo()
    ): String {
        val soc = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            cleanField(Build.SOC_MODEL)
        } else {
            ""
        }
        return buildString {
            appendLine("### RADV-Xclipse Renderer Diagnostic Report")
            appendLine("- **App**: `${BuildConfig.APPLICATION_ID}` v${BuildConfig.VERSION_NAME}")
            appendLine("- **Device**: ${Build.MANUFACTURER} ${Build.MODEL} (Android ${Build.VERSION.RELEASE}, API ${Build.VERSION.SDK_INT})")
            val cpuBase = report.cpuDisplayName.ifBlank { soc.ifBlank { cleanField(Build.HARDWARE).ifBlank { "ARM64 SoC" } } }
            val cpuLine = if (report.cpuCores > 0) "$cpuBase (${report.cpuCores}-core ARM64)" else cpuBase
            appendLine("- **CPU / SoC**: $cpuLine (${Build.SUPPORTED_ABIS.joinToString()})")
            appendLine("- **Detected GPU**: ${report.primaryGpuName.ifBlank { "Unknown GPU" }} (${report.detectedModel.architecture}, isXclipse=${report.detectedModel.isXclipse})")
            appendLine("- **16 KB Page Alignment**: ${if (report.allLibs16KbAligned) "PASS" else "FAIL"}")
            appendLine("- **nativeLibraryDir**: `${report.nativeLibDir}`")
            if (report.probeError != null) {
                appendLine("- **JNI Probe Error**: `${report.probeError}`")
            }
            appendLine()
            appendLine("#### Bundled RADV-Xclipse Vulkan")
            if (report.radvVulkan.available) {
                appendLine("- **Device**: `${report.radvVulkan.deviceName}` (${report.radvVulkan.vendorId}:${report.radvVulkan.deviceId})")
                appendLine("- **API**: ${report.radvVulkan.deviceApiVersion} (instance ${report.radvVulkan.instanceApiVersion})")
                appendLine("- **Driver**: `${report.radvVulkan.driverName}` — `${report.radvVulkan.driverInfo}`")
                appendLine("- **FP16**: shaderFloat16=${report.radvVulkan.shaderFloat16}, ext=${report.radvVulkan.hasFp16Int8Ext}")
                appendLine("- **RT Extensions**: pipeline=${report.radvVulkan.hasRayTracingPipeline}, accel=${report.radvVulkan.hasAccelStruct}")
            } else {
                appendLine("- **Status**: Unavailable (`${report.radvVulkan.error}`)")
            }
            appendLine()
            appendLine("#### System Vulkan")
            if (report.systemVulkan.available) {
                appendLine("- **Device**: `${report.systemVulkan.deviceName}` (${report.systemVulkan.vendorId}:${report.systemVulkan.deviceId})")
                appendLine("- **API**: ${report.systemVulkan.deviceApiVersion} (instance ${report.systemVulkan.instanceApiVersion})")
                appendLine("- **Driver**: `${report.systemVulkan.driverName}` — `${report.systemVulkan.driverInfo}`")
                appendLine("- **FP16**: shaderFloat16=${report.systemVulkan.shaderFloat16}, ext=${report.systemVulkan.hasFp16Int8Ext}")
                appendLine("- **RT Extensions**: pipeline=${report.systemVulkan.hasRayTracingPipeline}, accel=${report.systemVulkan.hasAccelStruct}")
            } else {
                appendLine("- **Status**: Unavailable (`${report.systemVulkan.error}`)")
            }
            appendLine()
            appendLine("#### Packaged `.so` Integrity (16 KB ELF)")
            report.nativeLibs.forEach { lib ->
                val state = when {
                    lib.loaded -> "Loaded"
                    lib.present && lib.elfValid -> "Available"
                    lib.present -> "Invalid ELF"
                    else -> "Missing"
                }
                appendLine("- `${lib.name}`: state=$state, size=${lib.sizeBytes}B, elf64Arm64=${lib.elfValid}, aligned16Kb=${lib.aligned16Kb}, exportsOk=${lib.exportsVerified}")
            }
            appendLine()
            appendLine("#### Launchers")
            report.launchers.forEach { launcher ->
                val rawVer = launcher.versionName?.trim().orEmpty()
                val state = if (launcher.installed) {
                    if (rawVer.isNotEmpty()) {
                        "INSTALLED (${normalizeVersionTag(rawVer)})"
                    } else {
                        "INSTALLED"
                    }
                } else {
                    "not installed"
                }
                appendLine("- ${launcher.displayName} (`${launcher.packageName}`): $state")
            }
            appendLine()
            appendLine("#### Active FSR 1.0 & RADV Config (`$cfgPath`)")
            appendLine("```ini")
            appendLine(formattedConfig.trimEnd())
            appendLine("```")
            appendLine()
            appendLine("#### Shader Cache")
            appendLine("- **Directory**: `${shaderCache.activeCacheDir.ifBlank { "unknown" }}`")
            val totalLabel = formatByteSize(shaderCache.totalSizeBytes, Locale.US)
            val limitLabel = formatByteSize(shaderCache.limitBytes, Locale.US)
            appendLine("- **Cache Size**: $totalLabel / $limitLabel (${shaderCache.totalFileCount} files)")
            appendLine("- **Direct Access**: ${shaderCache.isDirectlyAccessible}, pendingDeferredClear=${shaderCache.pendingDeferredClear}")
        }
    }
}
