package com.radvxclipse.renderer.data

import android.content.Context
import android.net.Uri
import android.os.Environment
import android.os.SystemClock
import androidx.core.content.edit
import com.radvxclipse.renderer.BuildConfig
import com.radvxclipse.renderer.model.AppLanguage
import com.radvxclipse.renderer.model.BackendMode
import com.radvxclipse.renderer.model.ConfigIoError
import com.radvxclipse.renderer.model.ConfigIoException
import com.radvxclipse.renderer.model.DriverLogLevel
import com.radvxclipse.renderer.model.GlVersionOverride
import com.radvxclipse.renderer.model.HardwareReport
import com.radvxclipse.renderer.model.PbbMode
import com.radvxclipse.renderer.model.PluginConfig
import com.radvxclipse.renderer.model.PresentMode
import com.radvxclipse.renderer.model.SyncStatus
import com.radvxclipse.renderer.model.ThemeMode
import com.radvxclipse.renderer.model.VrsMode
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.RandomAccessFile
import java.time.Instant
import java.time.LocalTime
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import java.util.Locale
import org.json.JSONObject

class ConfigRepository(private val context: Context) {

    private val prefs = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
    private val writeLock = Any()
    @Volatile
    private var lastWrittenPayload: String? = null
    @Volatile
    private var lastSelfWriteTimeMs: Long = 0L
    @Volatile
    private var lastKnownSavedTime: String? = null
    @Volatile
    private var preservedExtraKeys: Map<String, String> = emptyMap()
    @Volatile
    private var extrasSeeded: Boolean = false
    @Volatile
    private var lastParsedHadOnlyAutoTuning: Boolean = false
    @Volatile
    private var cachedResolvedConfig: Pair<Long, Pair<File, Boolean>>? = null

    fun loadThemeMode(): ThemeMode {
        val raw = prefs.getString(KEY_THEME_MODE, ThemeMode.SYSTEM.name) ?: ThemeMode.SYSTEM.name
        return runCatching { ThemeMode.valueOf(raw) }.getOrDefault(ThemeMode.SYSTEM)
    }

    private fun Float.coerceFinite(min: Float, max: Float, fallback: Float): Float =
        if (isFinite()) coerceIn(min, max) else fallback

    fun saveThemeMode(mode: ThemeMode) {
        prefs.edit { putString(KEY_THEME_MODE, mode.name) }
    }

    fun loadUseDynamicColor(): Boolean {
        return prefs.getBoolean(KEY_USE_DYNAMIC_COLOR, true)
    }

    fun saveUseDynamicColor(enabled: Boolean) {
        prefs.edit { putBoolean(KEY_USE_DYNAMIC_COLOR, enabled) }
    }

    fun loadUsePrereleaseUpdates(): Boolean {
        return prefs.getBoolean(KEY_USE_PRERELEASE_UPDATES, false)
    }

    fun saveUsePrereleaseUpdates(enabled: Boolean) {
        prefs.edit { putBoolean(KEY_USE_PRERELEASE_UPDATES, enabled) }
    }

    fun loadAppLanguage(): AppLanguage {
        return AppLanguage.fromTag(prefs.getString(KEY_APP_LANGUAGE, null), context)
    }

    fun hasSavedAppLanguage(): Boolean {
        return !prefs.getString(KEY_APP_LANGUAGE, null).isNullOrBlank()
    }

    fun saveAppLanguage(language: AppLanguage) {
        prefs.edit { putString(KEY_APP_LANGUAGE, language.tag) }
    }

    fun hasUserCustomizedConfig(): Boolean {
        return prefs.getBoolean(KEY_USER_CUSTOMIZED, false)
    }

    fun markUserCustomized() {
        if (!prefs.getBoolean(KEY_USER_CUSTOMIZED, false)) {
            prefs.edit { putBoolean(KEY_USER_CUSTOMIZED, true) }
        }
    }

    fun loadAutoSyncEnabled(): Boolean {
        return prefs.getBoolean(KEY_AUTO_SYNC_ENABLED, true)
    }

    fun saveAutoSyncEnabled(enabled: Boolean) {
        prefs.edit { putBoolean(KEY_AUTO_SYNC_ENABLED, enabled) }
    }

    fun loadHasPendingChanges(): Boolean {
        return prefs.getBoolean(KEY_HAS_PENDING_CHANGES, false)
    }

    fun saveHasPendingChanges(pending: Boolean) {
        prefs.edit { putBoolean(KEY_HAS_PENDING_CHANGES, pending) }
    }

    fun loadCacheClearEpoch(): Long {
        return prefs.getLong(KEY_CACHE_CLEAR_EPOCH, 0L).coerceAtLeast(0L)
    }

    fun syncCacheClearEpochAtLeast(minEpoch: Long): Long {
        val current = loadCacheClearEpoch()
        if (minEpoch > current) {
            prefs.edit { putLong(KEY_CACHE_CLEAR_EPOCH, minEpoch) }
            return minEpoch
        }
        return current
    }

    fun bumpCacheClearEpoch(minAppliedEpoch: Long = 0L): Long {
        val next = maxOf(loadCacheClearEpoch(), minAppliedEpoch.coerceAtLeast(0L)) + 1L
        prefs.edit { putLong(KEY_CACHE_CLEAR_EPOCH, next) }
        return next
    }

    fun loadPrefsConfigOnly(): PluginConfig {
        return PluginConfig(
            backendMode = BackendMode.fromCfg(prefs.getString(KEY_BACKEND_MODE, BackendMode.AUTO.cfgValue)),
            presentMode = PresentMode.fromCfg(prefs.getString(KEY_PRESENT_MODE, PresentMode.MAILBOX.cfgValue)),
            glVersionOverride = GlVersionOverride.fromCfg(prefs.getString(KEY_GL_VERSION, GlVersionOverride.GL_46.glValue)),
            shaderCacheEnabled = prefs.getBoolean(KEY_SHADER_CACHE, true),
            fsrEnabled = prefs.getBoolean(KEY_FSR_ENABLE, true),
            fsrScale = prefs.getFloat(KEY_FSR_SCALE, 0.67f).coerceFinite(0.50f, 1.00f, 0.67f),
            rcasSharpness = prefs.getFloat(KEY_RCAS_SHARPNESS, 0.80f).coerceFinite(0.00f, 2.00f, 0.80f),
            fp16Enabled = prefs.getBoolean(KEY_FSR_FP16, true),
            vrsMode = VrsMode.fromCfg(prefs.getString(KEY_VRS_MODE, VrsMode.OFF.cfgValue)),
            safeRtEnabled = prefs.getBoolean(KEY_SAFE_RT, false),
            paceEnabled = prefs.getBoolean(KEY_PACE, false),
            nopfEnabled = prefs.getBoolean(KEY_NOPF, false),
            meshShadersEnabled = prefs.getBoolean(KEY_MESH_SHADERS, false),
            pbbMode = PbbMode.fromCfg(prefs.getString(KEY_PBB_MODE, PbbMode.AUTO.cfgValue)),
            bc6hRgba16fEnabled = prefs.getBoolean(KEY_BC6H_RGBA16F, false),
            radvPerftest = ConfigFlagUtils.migrateLegacyPerftest(prefs.getString(KEY_PERFTEST, "nircache") ?: "nircache"),
            radvDebug = ConfigFlagUtils.sanitizeFlagText(prefs.getString(KEY_RADV_DEBUG, "") ?: ""),
            zinkDebug = ConfigFlagUtils.sanitizeFlagText(prefs.getString(KEY_ZINK_DEBUG, "") ?: ""),
            driverLogLevel = DriverLogLevel.fromCfg(prefs.getInt(KEY_DRIVER_LOG, 0)),
            perfTelemetryEnabled = prefs.getBoolean(KEY_PERF_TELEMETRY, false)
        )
    }

    fun loadConfig(): PluginConfig {
        val base = loadPrefsConfigOnly()
        val cfgFile = resolveConfigFile()
        if (!loadAutoSyncEnabled() && loadHasPendingChanges()) {
            // Preserve unknown/extra keys from disk without discarding pending UI edits.
            if (cfgFile.isFile) {
                runCatching { cfgFile.readLines(Charsets.UTF_8) }.getOrNull()?.let { lines ->
                    val (_, matched, extras) = parseConfigLines(lines, base)
                    if (matched > 0) {
                        synchronized(writeLock) {
                            preservedExtraKeys = extras
                            extrasSeeded = true
                        }
                    }
                }
            }
            return base
        }
        if (!cfgFile.isFile) {
            return base
        }
        return parseConfigFile(cfgFile, base)
    }

    fun savePrefsOnly(config: PluginConfig, allowNirCacheFallback: Boolean = true) {
        prefs.edit {
            putString(KEY_BACKEND_MODE, config.backendMode.cfgValue)
            putString(KEY_PRESENT_MODE, config.presentMode.cfgValue)
            putString(KEY_GL_VERSION, config.glVersionOverride.glValue)
            putBoolean(KEY_SHADER_CACHE, config.shaderCacheEnabled)
            putBoolean(KEY_FSR_ENABLE, config.fsrEnabled)
            putFloat(KEY_FSR_SCALE, config.fsrScale.coerceFinite(0.50f, 1.00f, 0.67f))
            putFloat(KEY_RCAS_SHARPNESS, config.rcasSharpness.coerceFinite(0.00f, 2.00f, 0.80f))
            putBoolean(KEY_FSR_FP16, config.fp16Enabled)
            putString(KEY_VRS_MODE, config.vrsMode.cfgValue)
            putBoolean(KEY_SAFE_RT, config.safeRtEnabled)
            putBoolean(KEY_PACE, config.paceEnabled)
            if (!config.paceEnabled) {
                putBoolean(KEY_PACE_LEVEL_2, false)
            }
            putBoolean(KEY_NOPF, config.nopfEnabled)
            putBoolean(KEY_MESH_SHADERS, config.meshShadersEnabled)
            putString(KEY_PBB_MODE, config.pbbMode.cfgValue)
            putBoolean(KEY_BC6H_RGBA16F, config.bc6hRgba16fEnabled)
            putString(
                KEY_PERFTEST,
                ConfigFlagUtils.migrateLegacyPerftest(config.radvPerftest, allowNirCacheFallback)
            )
            putString(KEY_RADV_DEBUG, ConfigFlagUtils.sanitizeFlagText(config.radvDebug))
            putString(KEY_ZINK_DEBUG, ConfigFlagUtils.sanitizeFlagText(config.zinkDebug))
            putInt(KEY_DRIVER_LOG, config.driverLogLevel.cfgValue)
            putBoolean(KEY_PERF_TELEMETRY, config.perfTelemetryEnabled)
        }
    }

    fun isAutoPlaceholderConfig(): Boolean = lastParsedHadOnlyAutoTuning && !hasUserCustomizedConfig()

    fun invalidateResolvedConfigCache() {
        cachedResolvedConfig = null
    }

    fun clearPreservedExtraKeys(): Boolean = synchronized(writeLock) {
        val hadExtras = preservedExtraKeys.isNotEmpty()
        preservedExtraKeys = emptyMap()
        extrasSeeded = true
        return hadExtras
    }

    fun clearPaceLevel2(): Boolean {
        val hadLevel2 = loadPaceLevel2()
        if (hadLevel2) {
            savePaceLevel2(false)
        }
        return hadLevel2
    }

    fun saveAndSync(config: PluginConfig, allowNirCacheFallback: Boolean = true): SyncStatus =
        synchronized(writeLock) {
            savePrefsOnly(config, allowNirCacheFallback = allowNirCacheFallback)
            return writeConfigFileOnly(
                config,
                clearPendingFlag = true,
                allowNirCacheFallback = allowNirCacheFallback
            )
        }

    fun writeConfigFileOnly(
        config: PluginConfig,
        clearPendingFlag: Boolean,
        allowNirCacheFallback: Boolean = true
    ): SyncStatus = synchronized(writeLock) {
        val autoSync = loadAutoSyncEnabled()
        val (cfgFile, isFallback) = resolveConfigFileWithSource()
        if (!extrasSeeded && cfgFile.isFile) {
            runCatching { parseConfigFile(cfgFile, config) }
        }
        val payload = formatConfigContent(config, allowNirCacheFallback = allowNirCacheFallback)

        return runCatching {
            val parent = cfgFile.parentFile
            if (parent != null && !parent.exists()) {
                parent.mkdirs()
            }
            val prevPayload = lastWrittenPayload
            val prevTime = lastSelfWriteTimeMs
            lastWrittenPayload = payload
            lastSelfWriteTimeMs = SystemClock.elapsedRealtime()
            try {
                writeUtf8InPlaceSynced(cfgFile, payload)
                lastSelfWriteTimeMs = SystemClock.elapsedRealtime()
            } catch (t: Throwable) {
                lastWrittenPayload = prevPayload
                lastSelfWriteTimeMs = prevTime
                throw t
            }
            lastParsedHadOnlyAutoTuning = false
            if (clearPendingFlag) {
                saveHasPendingChanges(false)
            }
            val timestamp = TIME_FMT.format(LocalTime.now())
            lastKnownSavedTime = timestamp
            SyncStatus(
                filePath = cfgFile.absolutePath,
                lastSavedTime = timestamp,
                error = null,
                autoSyncEnabled = autoSync,
                isSyncing = false,
                hasPendingChanges = if (clearPendingFlag) false else loadHasPendingChanges(),
                usingPrivateFallback = isFallback
            )
        }.getOrElse { exc ->
            invalidateResolvedConfigCache()
            saveHasPendingChanges(true)
            SyncStatus(
                filePath = cfgFile.absolutePath,
                lastSavedTime = lastKnownSavedTime,
                error = exc.message ?: exc.javaClass.simpleName,
                autoSyncEnabled = autoSync,
                isSyncing = false,
                hasPendingChanges = true,
                usingPrivateFallback = isFallback
            )
        }
    }

    fun readExternalConfigIfChanged(
        current: PluginConfig,
        allowNirCacheFallback: Boolean = true
    ): PluginConfig? = synchronized(writeLock) {
        if (!loadAutoSyncEnabled() || loadHasPendingChanges()) return null
        val cfgFile = resolveConfigFile()
        if (!cfgFile.isFile) return null
        val text = runCatching { cfgFile.readText(Charsets.UTF_8) }.getOrNull() ?: return null
        val now = SystemClock.elapsedRealtime()
        if (text == lastWrittenPayload && (now - lastSelfWriteTimeMs) < 3000L) {
            return null
        }
        val (parsed, matched, extras, _, paceLevel2) = parseConfigLines(
            text.lines(),
            current,
            syncClearEpoch = true,
            allowNirCacheFallback = allowNirCacheFallback
        )
        if (matched <= 0) {
            return null
        }
        paceLevel2?.let { savePaceLevel2(it) }
        extrasSeeded = true
        if (parsed.matchesProfile(current)) {
            if (extras != preservedExtraKeys) {
                preservedExtraKeys = extras
            }
            return null
        }
        preservedExtraKeys = extras
        return parsed
    }

    fun resolveInitialSyncStatus(): SyncStatus {
        val (cfgFile, isFallback) = resolveConfigFileWithSource()
        val lastMod = if (cfgFile.isFile) cfgFile.lastModified() else 0L
        val timestamp = if (lastMod > 0L) {
            TIME_FMT.format(Instant.ofEpochMilli(lastMod).atZone(ZoneId.systemDefault()).toLocalTime()).also {
                lastKnownSavedTime = it
            }
        } else {
            null
        }
        return SyncStatus(
            filePath = cfgFile.absolutePath,
            lastSavedTime = timestamp,
            error = null,
            autoSyncEnabled = loadAutoSyncEnabled(),
            isSyncing = false,
            hasPendingChanges = loadHasPendingChanges(),
            usingPrivateFallback = isFallback
        )
    }

    fun resolveConfigFile(): File = resolveConfigFileWithSource().first

    private fun resolveConfigFileWithSource(): Pair<File, Boolean> {
        val now = SystemClock.elapsedRealtime()
        val cached = cachedResolvedConfig
        if (cached != null && !cached.second.second && (now - cached.first) < 5_000L) {
            return cached.second
        }
        @Suppress("DEPRECATION")
        val mediaDir = context.externalMediaDirs?.firstOrNull { dir ->
            dir != null &&
                Environment.getExternalStorageState(dir) == Environment.MEDIA_MOUNTED &&
                (dir.exists() || dir.mkdirs()) &&
                dir.canWrite()
        }
        if (mediaDir != null) {
            val resolved = File(mediaDir, CFG_FILE_NAME) to false
            cachedResolvedConfig = now to resolved
            return resolved
        }
        if (Environment.getExternalStorageState() == Environment.MEDIA_MOUNTED) {
            @Suppress("DEPRECATION")
            val publicMedia = File(
                Environment.getExternalStorageDirectory(),
                "Android/media/${context.packageName}"
            )
            if ((publicMedia.exists() || publicMedia.mkdirs()) && publicMedia.canWrite()) {
                val resolved = File(publicMedia, CFG_FILE_NAME) to false
                cachedResolvedConfig = now to resolved
                return resolved
            }
        }
        val appExternal = context.getExternalFilesDir(null) ?: context.filesDir
        return File(appExternal, CFG_FILE_NAME) to true
    }

    fun formatConfigContent(config: PluginConfig, allowNirCacheFallback: Boolean = true): String {
        val scaleStr = String.format(Locale.US, "%.2f", config.fsrScale.coerceFinite(0.50f, 1.00f, 0.67f))
        val sharpStr = String.format(Locale.US, "%.2f", config.rcasSharpness.coerceFinite(0.00f, 2.00f, 0.80f))
        val perftestClean = ConfigFlagUtils.migrateLegacyPerftest(config.radvPerftest, allowNirCacheFallback)
        val radvDebugClean = ConfigFlagUtils.sanitizeFlagText(config.radvDebug)
        val zinkDebugClean = ConfigFlagUtils.sanitizeFlagText(config.zinkDebug)
        return buildString {
            appendLine("# RADV-Xclipse FSR 1.0 & Driver Hot-Reload Configuration")
            appendLine("RADV_BACKEND_MODE=${config.backendMode.cfgValue}")
            appendLine("MESA_VK_WSI_PRESENT_MODE=${config.presentMode.cfgValue}")
            appendLine("MESA_GL_VERSION_OVERRIDE=${config.glVersionOverride.glValue}")
            appendLine("MESA_GLSL_VERSION_OVERRIDE=${config.glVersionOverride.glslValue}")
            appendLine("MESA_SHADER_CACHE_DISABLE=${if (config.shaderCacheEnabled) 0 else 1}")
            appendLine("RADV_FSR_ENABLE=${if (config.fsrEnabled) 1 else 0}")
            appendLine("RADV_FSR_SCALE=$scaleStr")
            appendLine("RADV_FSR_SHARPNESS=$sharpStr")
            appendLine("RADV_FSR_FP16=${if (config.fp16Enabled) 1 else 0}")
            appendLine("RADV_XCLIPSE_VRS=${config.vrsMode.cfgValue}")
            appendLine("RADV_XCLIPSE_SAFE_RT=${if (config.safeRtEnabled) 1 else 0}")
            appendLine("RADV_XCLIPSE_PACE=${if (!config.paceEnabled) 0 else if (loadPaceLevel2()) 2 else 1}")
            appendLine("RADV_XCLIPSE_NOPF=${if (config.nopfEnabled) 1 else 0}")
            appendLine("RADV_XCLIPSE_MESH=${if (config.meshShadersEnabled) 1 else 0}")
            appendLine("RADV_XCLIPSE_PBB=${config.pbbMode.cfgValue}")
            appendLine("RADV_XCLIPSE_BC6H_RGBA16F=${if (config.bc6hRgba16fEnabled) 1 else 0}")
            appendLine("RADV_XCLIPSE_LOG=${config.driverLogLevel.cfgValue}")
            appendLine("RADV_XCLIPSE_PERF=${if (config.perfTelemetryEnabled) 1 else 0}")
            appendLine("RADV_PERFTEST=$perftestClean")
            appendLine("RADV_DEBUG=$radvDebugClean")
            appendLine("ZINK_DEBUG=$zinkDebugClean")
            val extras = preservedExtraKeys
            for ((k, v) in extras) {
                appendLine("$k=$v")
            }
            val clearEpoch = loadCacheClearEpoch()
            if (clearEpoch > 0L) {
                appendLine("RADV_SHADER_CACHE_CLEAR_EPOCH=$clearEpoch")
            }
        }
    }

    fun exportConfigToJson(config: PluginConfig, hardware: HardwareReport): String {
        val cfgObj = JSONObject().apply {
            put("RADV_BACKEND_MODE", config.backendMode.cfgValue)
            put("MESA_VK_WSI_PRESENT_MODE", config.presentMode.cfgValue)
            put("MESA_GL_VERSION_OVERRIDE", config.glVersionOverride.glValue)
            put("MESA_GLSL_VERSION_OVERRIDE", config.glVersionOverride.glslValue)
            put("MESA_SHADER_CACHE_DISABLE", if (config.shaderCacheEnabled) 0 else 1)
            put("RADV_FSR_ENABLE", if (config.fsrEnabled) 1 else 0)
            put("RADV_FSR_SCALE", String.format(Locale.US, "%.2f", config.fsrScale.coerceFinite(0.50f, 1.00f, 0.67f)).toDouble())
            put("RADV_FSR_SHARPNESS", String.format(Locale.US, "%.2f", config.rcasSharpness.coerceFinite(0.00f, 2.00f, 0.80f)).toDouble())
            put("RADV_FSR_FP16", if (config.fp16Enabled) 1 else 0)
            put("RADV_XCLIPSE_VRS", config.vrsMode.cfgValue)
            put("RADV_XCLIPSE_SAFE_RT", if (config.safeRtEnabled) 1 else 0)
            put("RADV_XCLIPSE_PACE", if (!config.paceEnabled) 0 else if (loadPaceLevel2()) 2 else 1)
            put("RADV_XCLIPSE_NOPF", if (config.nopfEnabled) 1 else 0)
            put("RADV_XCLIPSE_MESH", if (config.meshShadersEnabled) 1 else 0)
            put("RADV_XCLIPSE_PBB", config.pbbMode.cfgValue)
            put("RADV_XCLIPSE_BC6H_RGBA16F", if (config.bc6hRgba16fEnabled) 1 else 0)
            put("RADV_XCLIPSE_LOG", config.driverLogLevel.cfgValue)
            put("RADV_XCLIPSE_PERF", if (config.perfTelemetryEnabled) 1 else 0)
            put("RADV_PERFTEST", ConfigFlagUtils.migrateLegacyPerftest(config.radvPerftest, hardware.detectedModel.isXclipse))
            put("RADV_DEBUG", ConfigFlagUtils.sanitizeFlagText(config.radvDebug))
            put("ZINK_DEBUG", ConfigFlagUtils.sanitizeFlagText(config.zinkDebug))
            val extraSnapshot = synchronized(writeLock) { preservedExtraKeys.toMap() }
            extraSnapshot.forEach { (k, v) ->
                if (v.isNotEmpty() && !has(k)) {
                    put(k, v)
                }
            }
        }
        val exportedAt = ISO_UTC_FMT.format(Instant.now())
        return JSONObject().apply {
            put("format", EXPORT_FORMAT_ID)
            put("schemaVersion", EXPORT_SCHEMA_VERSION)
            put("appVersion", BuildConfig.VERSION_NAME)
            put("exportedAt", exportedAt)
            put("device", "${android.os.Build.MANUFACTURER} ${android.os.Build.MODEL}".trim())
            put("gpuModel", hardware.primaryGpuName.ifBlank { hardware.detectedModel.displayName })
            put("config", cfgObj)
        }.toString(2)
    }

    fun writeExportToUri(uri: Uri, jsonText: String): Result<Unit> = runCatching {
        val resolver = context.contentResolver
        val stream = runCatching { resolver.openOutputStream(uri, "wt") }.getOrNull()
            ?: resolver.openOutputStream(uri, "w")
            ?: throw ConfigIoException(ConfigIoError.EXPORT_OPEN)
        stream.use { out ->
            out.write(jsonText.toByteArray(Charsets.UTF_8))
            out.flush()
        }
    }

    fun updateClearEpochOnly(newEpoch: Long): SyncStatus = synchronized(writeLock) {
        val autoSync = loadAutoSyncEnabled()
        val (cfgFile, isFallback) = resolveConfigFileWithSource()
        return runCatching {
            cfgFile.parentFile?.mkdirs()
            val rawLines = if (cfgFile.isFile) {
                cfgFile.readLines(Charsets.UTF_8)
            } else {
                listOf("# RADV-Xclipse FSR 1.0 & Driver Hot-Reload Configuration")
            }
            val keyName = "RADV_SHADER_CACHE_CLEAR_EPOCH"
            val outLines = mutableListOf<String>()
            var replaced = false
            for (raw in rawLines) {
                val clean = stripUnquotedComment(raw.removePrefix("\uFEFF")).trim()
                val eq = clean.indexOf('=')
                val k = if (eq > 0) clean.substring(0, eq).trim() else ""
                if (k.equals(keyName, ignoreCase = true)) {
                    if (!replaced) {
                        outLines.add("$keyName=$newEpoch")
                        replaced = true
                    }
                    // Skip any duplicate epoch lines.
                } else {
                    outLines.add(raw)
                }
            }
            if (!replaced) {
                outLines.add("$keyName=$newEpoch")
            }
            val payload = outLines.joinToString("\n", postfix = "\n")
            val prevPayload = lastWrittenPayload
            val prevTime = lastSelfWriteTimeMs
            lastWrittenPayload = payload
            lastSelfWriteTimeMs = SystemClock.elapsedRealtime()
            try {
                writeUtf8InPlaceSynced(cfgFile, payload)
                lastSelfWriteTimeMs = SystemClock.elapsedRealtime()
            } catch (t: Throwable) {
                lastWrittenPayload = prevPayload
                lastSelfWriteTimeMs = prevTime
                throw t
            }
            SyncStatus(
                filePath = cfgFile.absolutePath,
                lastSavedTime = lastKnownSavedTime,
                error = null,
                autoSyncEnabled = autoSync,
                isSyncing = false,
                hasPendingChanges = loadHasPendingChanges(),
                usingPrivateFallback = isFallback
            )
        }.getOrElse { exc ->
            invalidateResolvedConfigCache()
            saveHasPendingChanges(true)
            SyncStatus(
                filePath = cfgFile.absolutePath,
                lastSavedTime = lastKnownSavedTime,
                error = exc.message ?: exc.javaClass.simpleName,
                autoSyncEnabled = autoSync,
                isSyncing = false,
                hasPendingChanges = true,
                usingPrivateFallback = isFallback
            )
        }
    }

    data class ImportedConfig(
        val config: PluginConfig,
        val extras: Map<String, String>,
        val clearedExtras: Set<String>,
        val replaceAllExtras: Boolean,
        val paceLevel2: Boolean?
    )

    fun parseImportFromUri(
        uri: Uri,
        base: PluginConfig,
        allowNirCacheFallback: Boolean = true
    ): Result<ImportedConfig> = runCatching {
        val input = context.contentResolver.openInputStream(uri)
            ?: throw ConfigIoException(ConfigIoError.IMPORT_OPEN)
        val rawBytes = input.use { stream ->
            val buf = ByteArray(4096)
            val baos = ByteArrayOutputStream()
            var total = 0
            while (true) {
                val read = stream.read(buf)
                if (read < 0) break
                total += read
                if (total > MAX_IMPORT_BYTES) {
                    throw ConfigIoException(ConfigIoError.IMPORT_TOO_LARGE)
                }
                baos.write(buf, 0, read)
            }
            baos.toByteArray()
        }
        parseImportFromText(
            rawBytes.toString(Charsets.UTF_8),
            base,
            allowNirCacheFallback = allowNirCacheFallback
        ).getOrThrow()
    }

    private fun readExistingDiskExtrasLocked(): Map<String, String> {
        val cfgFile = resolveConfigFile()
        if (!cfgFile.isFile) return emptyMap()
        val lines = runCatching { cfgFile.readLines(Charsets.UTF_8) }.getOrNull() ?: return emptyMap()
        val extras = linkedMapOf<String, String>()
        for ((key, value) in extractConfigEntries(lines)) {
            val canonical = PRESERVABLE_EXTRA_KEYS.firstOrNull { it.equals(key, ignoreCase = true) } ?: continue
            val clean = if (canonical == "MESA_SHADER_CACHE_DIR") {
                ConfigFlagUtils.sanitizePathText(value)
            } else {
                ConfigFlagUtils.sanitizeFlagText(value)
            }
            if (clean.isEmpty()) {
                extras.remove(canonical)
            } else {
                extras[canonical] = clean
            }
        }
        return extras
    }

    fun commitImportedMetadata(imported: ImportedConfig) {
        if (imported.paceLevel2 != null) {
            savePaceLevel2(imported.paceLevel2)
        } else if (imported.replaceAllExtras) {
            savePaceLevel2(false)
        }
        synchronized(writeLock) {
            if (imported.replaceAllExtras) {
                preservedExtraKeys = imported.extras
                extrasSeeded = true
            } else {
                val baseExtras = if (extrasSeeded) {
                    preservedExtraKeys
                } else {
                    readExistingDiskExtrasLocked()
                }
                preservedExtraKeys = (baseExtras - imported.clearedExtras) + imported.extras
                extrasSeeded = true
            }
        }
    }

    fun parseImportFromText(
        rawText: String,
        base: PluginConfig,
        allowNirCacheFallback: Boolean = true
    ): Result<ImportedConfig> = runCatching {
        val trimmed = rawText.removePrefix("\uFEFF").trim()
        if (trimmed.isEmpty()) {
            throw ConfigIoException(ConfigIoError.IMPORT_EMPTY)
        }
        var isFullSchemaExport = false
        val parsedResult = if (trimmed.startsWith("{")) {
            val root = try {
                JSONObject(trimmed)
            } catch (_: org.json.JSONException) {
                throw ConfigIoException(ConfigIoError.IMPORT_NO_KEYS)
            }
            isFullSchemaExport = root.has("schemaVersion")
            val cfgObj = root.optJSONObject("config") ?: root
            val entries = buildList {
                val keys = cfgObj.keys()
                while (keys.hasNext()) {
                    val key = keys.next()
                    if (!cfgObj.isNull(key)) {
                        val v = cfgObj.opt(key)
                        if (v != null && v !is JSONObject && v !is org.json.JSONArray) {
                            add(key.trim() to v.toString().trim())
                        }
                    }
                }
            }
            parseConfigEntries(
                entries,
                base,
                syncClearEpoch = false,
                allowNirCacheFallback = allowNirCacheFallback
            )
        } else {
            parseConfigLines(
                trimmed.lines(),
                base,
                syncClearEpoch = false,
                allowNirCacheFallback = allowNirCacheFallback
            )
        }
        if (parsedResult.matchedKeys <= 0) {
            throw ConfigIoException(ConfigIoError.IMPORT_NO_KEYS)
        }
        ImportedConfig(
            config = parsedResult.config,
            extras = parsedResult.extras,
            clearedExtras = parsedResult.clearedExtras,
            replaceAllExtras = isFullSchemaExport,
            paceLevel2 = parsedResult.paceLevel2
        )
    }

    private fun stripOuterQuotes(raw: String): String {
        val t = raw.trim()
        if (t.length >= 2 &&
            ((t.startsWith('"') && t.endsWith('"')) || (t.startsWith('\'') && t.endsWith('\'')))
        ) {
            return t.substring(1, t.length - 1).trim()
        }
        return t
    }

    private fun parseConfigFile(file: File, base: PluginConfig): PluginConfig {
        val lines = runCatching { file.readLines(Charsets.UTF_8) }.getOrNull() ?: return base
        val entries = extractConfigEntries(lines)
        val (parsed, matched, extras, _, paceLevel2) = parseConfigEntries(entries, base, syncClearEpoch = true)
        if (matched > 0) {
            paceLevel2?.let { savePaceLevel2(it) }
        }
        var sawAutoTuning = false
        var sawExplicitTuning = false
        for ((k, v) in entries) {
            if (k.equals("RADV_FSR_SCALE", true) || k.equals("RADV_XCLIPSE_NOPF", true) ||
                k.equals("RADV_XCLIPSE_MESH", true) || k.equals("RADV_PERFTEST", true)
            ) {
                if (v.equals("auto", true)) {
                    sawAutoTuning = true
                } else if (v.isNotEmpty()) {
                    sawExplicitTuning = true
                }
            }
        }
        if (matched > 0) {
            synchronized(writeLock) {
                preservedExtraKeys = extras
                extrasSeeded = true
                lastParsedHadOnlyAutoTuning = sawAutoTuning && !sawExplicitTuning
            }
        }
        return parsed
    }

    private fun stripUnquotedComment(raw: String): String {
        var inSingle = false
        var inDouble = false
        for (i in raw.indices) {
            val c = raw[i]
            if (c == '\'' && !inDouble) {
                inSingle = !inSingle
            } else if (c == '"' && !inSingle) {
                inDouble = !inDouble
            } else if (!inSingle && !inDouble && (c == '#' || c == ';')) {
                return raw.substring(0, i)
            }
        }
        return raw
    }

    private fun extractConfigEntries(lines: List<String>): List<Pair<String, String>> = buildList {
        lines.forEachIndexed { idx, rawLine ->
            val cleanLine = if (idx == 0) rawLine.removePrefix("\uFEFF") else rawLine
            val line = stripUnquotedComment(cleanLine).trim()
            val eq = line.indexOf('=')
            if (eq <= 0) return@forEachIndexed
            val key = line.substring(0, eq).trim()
            val value = stripOuterQuotes(line.substring(eq + 1))
            if (key.isNotEmpty()) {
                add(key to value)
            }
        }
    }

    private data class ParseResult(
        val config: PluginConfig,
        val matchedKeys: Int,
        val extras: Map<String, String>,
        val clearedExtras: Set<String>,
        val paceLevel2: Boolean?
    )

    private fun loadPaceLevel2(): Boolean = prefs.getBoolean(KEY_PACE_LEVEL_2, false)

    private fun savePaceLevel2(isLevel2: Boolean) {
        prefs.edit { putBoolean(KEY_PACE_LEVEL_2, isLevel2) }
    }

    private fun parseConfigLines(
        lines: List<String>,
        base: PluginConfig,
        syncClearEpoch: Boolean = false,
        allowNirCacheFallback: Boolean = true
    ): ParseResult {
        return parseConfigEntries(
            extractConfigEntries(lines),
            base,
            syncClearEpoch = syncClearEpoch,
            allowNirCacheFallback = allowNirCacheFallback
        )
    }

    private fun parseConfigEntries(
        entries: List<Pair<String, String>>,
        base: PluginConfig,
        syncClearEpoch: Boolean = false,
        allowNirCacheFallback: Boolean = true
    ): ParseResult {
        var result = base
        var matchedKeys = 0
        var sawGlVersion = false
        var sawXclipseVrs = false
        var parsedPaceLevel2: Boolean? = null
        var glslVersionRaw: String? = null
        val extras = linkedMapOf<String, String>()
        val clearedExtras = linkedSetOf<String>()
        for ((key, value) in entries) {
            when {
                key.equals("RADV_BACKEND_MODE", ignoreCase = true) -> {
                    result = result.copy(backendMode = BackendMode.fromCfg(value))
                    matchedKeys++
                }
                key.equals("MESA_VK_WSI_PRESENT_MODE", ignoreCase = true) -> {
                    result = result.copy(presentMode = PresentMode.fromCfg(value))
                    matchedKeys++
                }
                key.equals("MESA_GL_VERSION_OVERRIDE", ignoreCase = true) -> {
                    result = result.copy(glVersionOverride = GlVersionOverride.fromCfg(value))
                    sawGlVersion = true
                    matchedKeys++
                }
                key.equals("MESA_GLSL_VERSION_OVERRIDE", ignoreCase = true) -> {
                    glslVersionRaw = value
                }
                key.equals("MESA_SHADER_CACHE_DISABLE", ignoreCase = true) -> {
                    if (value.equals("auto", ignoreCase = true)) {
                        result = result.copy(shaderCacheEnabled = true)
                        matchedKeys++
                    } else {
                        parseBool(value)?.let { disabled ->
                            result = result.copy(shaderCacheEnabled = !disabled)
                            matchedKeys++
                        }
                    }
                }
                key.equals("RADV_FSR_ENABLE", ignoreCase = true) ||
                    key.equals("fsr_enable", ignoreCase = true) ||
                    key.equals("fsr_enabled", ignoreCase = true) -> {
                    parseBool(value)?.let {
                        result = result.copy(fsrEnabled = it)
                        matchedKeys++
                    }
                }
                key.equals("RADV_FSR_SCALE", ignoreCase = true) ||
                    key.equals("fsr_scale", ignoreCase = true) -> {
                    if (value.equals("auto", ignoreCase = true)) {
                        matchedKeys++
                    } else {
                        value.replace(',', '.').toFloatOrNull()?.takeIf { it.isFinite() }?.let {
                            result = result.copy(fsrScale = it.coerceIn(0.50f, 1.00f))
                            matchedKeys++
                        }
                    }
                }
                key.equals("RADV_FSR_SHARPNESS", ignoreCase = true) ||
                    key.equals("fsr_sharpness", ignoreCase = true) ||
                    key.equals("rcas_sharpness", ignoreCase = true) -> {
                    if (value.equals("auto", ignoreCase = true)) {
                        matchedKeys++
                    } else {
                        value.replace(',', '.').toFloatOrNull()?.takeIf { it.isFinite() }?.let {
                            result = result.copy(rcasSharpness = it.coerceIn(0.00f, 2.00f))
                            matchedKeys++
                        }
                    }
                }
                key.equals("RADV_FSR_FP16", ignoreCase = true) ||
                    key.equals("fsr_fp16", ignoreCase = true) -> {
                    parseBool(value)?.let {
                        result = result.copy(fp16Enabled = it)
                        matchedKeys++
                    }
                }
                key.equals("RADV_XCLIPSE_VRS", ignoreCase = true) -> {
                    result = result.copy(vrsMode = VrsMode.fromCfg(value))
                    sawXclipseVrs = true
                    matchedKeys++
                }
                key.equals("RADV_FORCE_VRS", ignoreCase = true) -> {
                    if (!sawXclipseVrs) {
                        result = result.copy(vrsMode = VrsMode.fromCfg(value))
                    }
                    matchedKeys++
                }
                key.equals("RADV_XCLIPSE_SAFE_RT", ignoreCase = true) ||
                    key.equals("xclipse_safe_rt", ignoreCase = true) ||
                    key.equals("hide_rt_xclipse950", ignoreCase = true) -> {
                    if (value.equals("auto", ignoreCase = true)) {
                        matchedKeys++
                    } else {
                        parseBool(value)?.let {
                            result = result.copy(safeRtEnabled = it)
                            matchedKeys++
                        }
                    }
                }
                key.equals("RADV_XCLIPSE_PACE", ignoreCase = true) -> {
                    if (value.equals("auto", ignoreCase = true)) {
                        matchedKeys++
                    } else if (value == "2") {
                        result = result.copy(paceEnabled = true)
                        parsedPaceLevel2 = true
                        matchedKeys++
                    } else {
                        parseBool(value)?.let {
                            result = result.copy(paceEnabled = it)
                            parsedPaceLevel2 = false
                            matchedKeys++
                        }
                    }
                }
                key.equals("RADV_XCLIPSE_NOPF", ignoreCase = true) -> {
                    if (value.equals("auto", ignoreCase = true)) {
                        matchedKeys++
                    } else {
                        parseBool(value)?.let {
                            result = result.copy(nopfEnabled = it)
                            matchedKeys++
                        }
                    }
                }
                key.equals("RADV_XCLIPSE_MESH", ignoreCase = true) -> {
                    if (value.equals("auto", ignoreCase = true)) {
                        matchedKeys++
                    } else {
                        parseBool(value)?.let {
                            result = result.copy(meshShadersEnabled = it)
                            matchedKeys++
                        }
                    }
                }
                key.equals("RADV_XCLIPSE_PBB", ignoreCase = true) -> {
                    result = result.copy(pbbMode = PbbMode.fromCfg(value))
                    matchedKeys++
                }
                key.equals("RADV_XCLIPSE_BC6H_RGBA16F", ignoreCase = true) -> {
                    if (value.equals("auto", ignoreCase = true)) {
                        result = result.copy(bc6hRgba16fEnabled = false)
                        matchedKeys++
                    } else {
                        parseBool(value)?.let {
                            result = result.copy(bc6hRgba16fEnabled = it)
                            matchedKeys++
                        }
                    }
                }
                key.equals("RADV_XCLIPSE_LOG", ignoreCase = true) -> {
                    if (value.equals("auto", ignoreCase = true)) {
                        result = result.copy(driverLogLevel = DriverLogLevel.OFF)
                        matchedKeys++
                    } else {
                        value.toIntOrNull()?.let {
                            result = result.copy(driverLogLevel = DriverLogLevel.fromCfg(it))
                            matchedKeys++
                        }
                    }
                }
                key.equals("RADV_XCLIPSE_PERF", ignoreCase = true) -> {
                    if (value.equals("auto", ignoreCase = true)) {
                        result = result.copy(perfTelemetryEnabled = false)
                        matchedKeys++
                    } else {
                        parseBool(value)?.let {
                            result = result.copy(perfTelemetryEnabled = it)
                            matchedKeys++
                        }
                    }
                }
                key.equals("RADV_PERFTEST", ignoreCase = true) -> {
                    if (value.equals("auto", ignoreCase = true)) {
                        matchedKeys++
                    } else {
                        result = result.copy(
                            radvPerftest = ConfigFlagUtils.migrateLegacyPerftest(value, allowNirCacheFallback)
                        )
                        matchedKeys++
                    }
                }
                key.equals("RADV_DEBUG", ignoreCase = true) -> {
                    result = result.copy(radvDebug = ConfigFlagUtils.sanitizeFlagText(value))
                    matchedKeys++
                }
                key.equals("ZINK_DEBUG", ignoreCase = true) -> {
                    result = result.copy(zinkDebug = ConfigFlagUtils.sanitizeFlagText(value))
                    matchedKeys++
                }
                key.equals("RADV_SHADER_CACHE_CLEAR_EPOCH", ignoreCase = true) -> {
                    value.toLongOrNull()?.takeIf { it >= 0L }?.let { epoch ->
                        if (syncClearEpoch) {
                            syncCacheClearEpochAtLeast(epoch)
                        }
                        matchedKeys++
                    }
                }
                PRESERVABLE_EXTRA_KEYS.any { it.equals(key, ignoreCase = true) } -> {
                    val canonical = PRESERVABLE_EXTRA_KEYS.first { it.equals(key, ignoreCase = true) }
                    val clean = if (canonical == "MESA_SHADER_CACHE_DIR") {
                        ConfigFlagUtils.sanitizePathText(value)
                    } else {
                        ConfigFlagUtils.sanitizeFlagText(value)
                    }
                    if (clean.isEmpty()) {
                        extras.remove(canonical)
                        clearedExtras.add(canonical)
                    } else {
                        extras[canonical] = clean
                        clearedExtras.remove(canonical)
                    }
                    matchedKeys++
                }
            }
        }
        if (!sawGlVersion && !glslVersionRaw.isNullOrBlank()) {
            GlVersionOverride.entries.firstOrNull { it.glslValue == glslVersionRaw }?.let {
                result = result.copy(glVersionOverride = it)
                matchedKeys++
            }
        }
        return ParseResult(result, matchedKeys, extras, clearedExtras, parsedPaceLevel2)
    }

    private fun parseBool(raw: String): Boolean? = when (raw.lowercase(Locale.US)) {
        "1", "true", "yes", "on" -> true
        "0", "false", "no", "off" -> false
        else -> null
    }

    companion object {
        private const val PREFS_NAME = "radv_xclipse_prefs"
        private const val CFG_FILE_NAME = "radv_fsr.cfg"
        private const val KEY_THEME_MODE = "theme_mode"
        private const val KEY_USE_DYNAMIC_COLOR = "use_dynamic_color"
        private const val KEY_USE_PRERELEASE_UPDATES = "use_prerelease_updates"
        private const val KEY_APP_LANGUAGE = "app_language"
        private const val KEY_USER_CUSTOMIZED = "user_customized"
        private const val KEY_AUTO_SYNC_ENABLED = "auto_sync_enabled"
        private const val KEY_HAS_PENDING_CHANGES = "has_pending_changes"
        private const val KEY_CACHE_CLEAR_EPOCH = "shader_cache_clear_epoch"
        private const val EXPORT_FORMAT_ID = "radv-xclipse-config"
        private const val EXPORT_SCHEMA_VERSION = 1
        private const val MAX_IMPORT_BYTES = 256 * 1024
        private val TIME_FMT: DateTimeFormatter = DateTimeFormatter.ofPattern("HH:mm:ss")
        private val ISO_UTC_FMT: DateTimeFormatter = DateTimeFormatter.ISO_INSTANT
        private val PRESERVABLE_EXTRA_KEYS = setOf(
            "RADV_XCLIPSE_LLC",
            "RADV_XCLIPSE_TFQ",
            "RADV_XCLIPSE_DCC",
            "RADV_XCLIPSE_DCC_SMALL",
            "RADV_XCLIPSE_DBFLUSH",
            "RADV_XCLIPSE_RBCLEAN",
            "RADV_XCLIPSE_ZPP",
            "RADV_XCLIPSE_PERFMOD",
            "RADV_XCLIPSE_BC5_ALIAS",
            "RADV_XCLIPSE_BC7_ALIAS",
            "RADV_XCLIPSE_BC7SRGB_RGBA8",
            "RADV_XCLIPSE_BCSNORM_EXACT",
            "RADV_XCLIPSE_BC4_BC3",
            "RADV_XCLIPSE_BC7_ASTC",
            "RADV_XCLIPSE_FILTER3D",
            "RADV_XCLIPSE_FILTER16",
            "RADV_XCLIPSE_NO_BC_EMU",
            "RADV_XCLIPSE_KILL",
            "RADV_XCLIPSE_ANTILAG",
            "RADV_XCLIPSE_FG",
            "RADV_XCLIPSE_FG_TARGET",
            "RADV_XCLIPSE_DLC",
            "RADV_XCLIPSE_BC_CACHE",
            "RADV_XCLIPSE_UF",
            "RADV_XCLIPSE_PAL_HEAPS",
            "RADV_XCLIPSE_MTYPE",
            "RADV_XCLIPSE_LDS128",
            "RADV_XCLIPSE_LICM",
            "RADV_XCLIPSE_RUNROLL",
            "RADV_XCLIPSE_CSATOMW32",
            "RADV_XCLIPSE_BVH8",
            "RADV_EXPERIMENTAL",
            "RADV_FSR_HAL_FORCE_SCALE",
            "MESA_GRALLOC_LINEAR",
            "MESA_VK_WSI_FORMAT_FILTER",
            "MESA_SHADER_CACHE_DIR",
            "MESA_SHADER_CACHE_MAX_SIZE",
            "MESA_DISK_CACHE_SINGLE_FILE",
            "MESA_DISK_CACHE_COMBINE_RW_WITH_RO_FOZ",
            "MESA_DISK_CACHE_DATABASE",
            "mesa_glthread",
            "allow_glsl_compat_shaders"
        )
        private const val KEY_BACKEND_MODE = "backend_mode"
        private const val KEY_PRESENT_MODE = "present_mode"
        private const val KEY_GL_VERSION = "gl_version"
        private const val KEY_SHADER_CACHE = "shader_cache"
        private const val KEY_FSR_ENABLE = "fsr_enable"
        private const val KEY_FSR_SCALE = "fsr_scale"
        private const val KEY_RCAS_SHARPNESS = "rcas_sharpness"
        private const val KEY_FSR_FP16 = "fsr_fp16"
        // Keep legacy SharedPreferences key name ("force_vrs") for upgrade compatibility.
        private const val KEY_VRS_MODE = "force_vrs"
        private const val KEY_SAFE_RT = "safe_rt"
        private const val KEY_PACE = "xclipse_pace"
        private const val KEY_PACE_LEVEL_2 = "xclipse_pace_level_2"
        private const val KEY_NOPF = "xclipse_nopf"
        private const val KEY_MESH_SHADERS = "xclipse_mesh"
        private const val KEY_PBB_MODE = "xclipse_pbb"
        private const val KEY_BC6H_RGBA16F = "xclipse_bc6h"
        private const val KEY_PERFTEST = "radv_perftest"
        private const val KEY_RADV_DEBUG = "radv_debug"
        private const val KEY_ZINK_DEBUG = "zink_debug"
        private const val KEY_DRIVER_LOG = "xclipse_log"
        private const val KEY_PERF_TELEMETRY = "xclipse_perf"

        fun readSavedLanguageTag(context: Context): String {
            val prefs = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
            return AppLanguage.fromTag(prefs.getString(KEY_APP_LANGUAGE, null), context).tag
        }
    }
}

internal fun writeUtf8InPlaceSynced(file: File, content: String) {
    val bytes = content.toByteArray(Charsets.UTF_8)
    // Write in-place on the existing inode to avoid .tmp + renameTo() MediaProvider FUSE churn.
    // Never delete an existing config file on write failure so valid settings are preserved.
    RandomAccessFile(file, "rw").use { raf ->
        raf.seek(0L)
        raf.write(bytes)
        if (raf.length() != bytes.size.toLong()) {
            raf.setLength(bytes.size.toLong())
        }
        runCatching { raf.fd.sync() }
    }
}
