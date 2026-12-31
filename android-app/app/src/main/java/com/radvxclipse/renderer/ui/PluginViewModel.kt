package com.radvxclipse.renderer.ui

import android.app.Application
import android.content.res.Configuration
import android.content.res.Resources
import android.net.Uri
import android.os.SystemClock
import androidx.compose.runtime.Immutable
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import com.radvxclipse.renderer.R
import com.radvxclipse.renderer.data.ConfigFileWatcher
import com.radvxclipse.renderer.data.ConfigFlagUtils
import com.radvxclipse.renderer.data.ConfigRepository
import com.radvxclipse.renderer.data.DiagnosticsRepository
import com.radvxclipse.renderer.data.ShaderCacheRepository
import com.radvxclipse.renderer.data.UpdateCheckResult
import com.radvxclipse.renderer.data.UpdateRepository
import com.radvxclipse.renderer.model.AppLanguage
import com.radvxclipse.renderer.model.BackendMode
import com.radvxclipse.renderer.model.ConfigIoError
import com.radvxclipse.renderer.model.ConfigIoException
import com.radvxclipse.renderer.model.DriverLogLevel
import com.radvxclipse.renderer.model.FsrPreset
import com.radvxclipse.renderer.model.GlVersionOverride
import com.radvxclipse.renderer.model.HardwareReport
import com.radvxclipse.renderer.model.MinecraftProfile
import com.radvxclipse.renderer.model.PbbMode
import com.radvxclipse.renderer.model.PluginConfig
import com.radvxclipse.renderer.model.PresentMode
import com.radvxclipse.renderer.model.ShaderCacheInfo
import com.radvxclipse.renderer.model.StatusNotice
import com.radvxclipse.renderer.model.SyncStatus
import com.radvxclipse.renderer.model.ThemeMode
import com.radvxclipse.renderer.model.UpdateReleaseInfo
import com.radvxclipse.renderer.model.VrsMode
import com.radvxclipse.renderer.model.formatByteSize
import com.radvxclipse.renderer.model.normalizeVersionTag
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.concurrent.atomic.AtomicLong
import kotlin.math.roundToInt
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext

@Immutable
data class PluginUiState(
    val themeMode: ThemeMode = ThemeMode.SYSTEM,
    val useDynamicColor: Boolean = true,
    val usePrereleaseUpdates: Boolean = false,
    val appLanguage: AppLanguage = AppLanguage.defaultForSystem(),
    val config: PluginConfig = PluginConfig(),
    val hardware: HardwareReport = HardwareReport(),
    val syncStatus: SyncStatus = SyncStatus(),
    val shaderCache: ShaderCacheInfo = ShaderCacheInfo(),
    val isProbing: Boolean = true,
    val isRefreshing: Boolean = false,
    val isCheckingUpdate: Boolean = false,
    val pendingUpdate: UpdateReleaseInfo? = null,
    val statusNotice: StatusNotice? = null
)

class PluginViewModel(application: Application) : AndroidViewModel(application) {

    private val configRepo = ConfigRepository(application)
    private val shaderCacheRepo = ShaderCacheRepository(application)
    private val diagnosticsRepo = DiagnosticsRepository(application)
    private val updateRepo = UpdateRepository()

    private val persistJob = SupervisorJob()
    private val persistScope = CoroutineScope(persistJob + Dispatchers.IO)
    private val writeMutex = Mutex()
    private val writeSeq = AtomicLong(0L)
    private val diskSyncSeq = AtomicLong(0L)
    private val noticeSeq = AtomicLong(0L)
    @Volatile
    private var debounceJob: Job? = null
    @Volatile
    private var cacheScanJob: Job? = null
    @Volatile
    private var watcherStartJob: Job? = null
    private val cacheScanGen = AtomicLong(0L)

    @Volatile
    private var isForeground: Boolean = false
    @Volatile
    private var userModifiedDuringBoot: Boolean = false
    @Volatile
    private var initialLoadDone: Boolean = false

    private val fileWatcher = ConfigFileWatcher(
        scope = viewModelScope,
        onConfigDeleted = {
            if (!isForeground) return@ConfigFileWatcher
            viewModelScope.launch {
                val shouldHeal = withContext(Dispatchers.IO) {
                    _uiState.value.syncStatus.autoSyncEnabled && !configRepo.resolveConfigFile().isFile
                }
                if (shouldHeal) {
                    syncConfigNow()
                }
            }
        },
        onConfigWritten = {
            if (!isForeground) return@ConfigFileWatcher
            reloadExternalConfigIfChanged()
        },
        onCacheStateChanged = {
            if (isForeground && !_uiState.value.shaderCache.isClearing) refreshShaderCache()
        }
    )

    private val _uiState = MutableStateFlow(
        PluginUiState(
            themeMode = configRepo.loadThemeMode(),
            useDynamicColor = configRepo.loadUseDynamicColor(),
            usePrereleaseUpdates = configRepo.loadUsePrereleaseUpdates(),
            appLanguage = configRepo.loadAppLanguage(),
            config = configRepo.loadPrefsConfigOnly(),
            syncStatus = SyncStatus(autoSyncEnabled = configRepo.loadAutoSyncEnabled()),
            isProbing = true
        )
    )
    val uiState: StateFlow<PluginUiState> = _uiState.asStateFlow()

    init {
        viewModelScope.launch {
            val (loadedCfg, initSync, shouldAutoTune) = withContext(Dispatchers.IO) {
                val cfg = configRepo.loadConfig()
                val sync = configRepo.resolveInitialSyncStatus()
                val autoTune = !configRepo.hasUserCustomizedConfig() &&
                    (!configRepo.resolveConfigFile().isFile || configRepo.isAutoPlaceholderConfig())
                Triple(cfg, sync, autoTune)
            }
            _uiState.update { state ->
                if (userModifiedDuringBoot) {
                    state.copy(
                        syncStatus = state.syncStatus.copy(
                            filePath = initSync.filePath,
                            lastSavedTime = state.syncStatus.lastSavedTime ?: initSync.lastSavedTime,
                            usingPrivateFallback = initSync.usingPrivateFallback
                        )
                    )
                } else {
                    state.copy(config = loadedCfg, syncStatus = initSync)
                }
            }
            initialLoadDone = true
            probeAndMaybeAutoTune(autoTune = shouldAutoTune)
            refreshShaderCache()
        }
    }

    override fun onCleared() {
        watcherStartJob?.cancel()
        fileWatcher.stop()
        debounceJob?.cancel()
        cacheScanJob?.cancel()
        persistJob.complete()
        super.onCleared()
    }

    fun syncSystemLanguageIfUnset() {
        if (!configRepo.hasSavedAppLanguage()) {
            val systemLang = configRepo.loadAppLanguage()
            if (_uiState.value.appLanguage != systemLang) {
                _uiState.update { it.copy(appLanguage = systemLang) }
            }
        }
    }

    private fun emitNotice(message: String): StatusNotice =
        StatusNotice(id = noticeSeq.incrementAndGet(), message = message)

    private fun startFileWatcherAsync() {
        watcherStartJob?.cancel()
        watcherStartJob = viewModelScope.launch {
            withContext(Dispatchers.IO) {
                val cfgFile = configRepo.resolveConfigFile()
                fileWatcher.start(cfgFile) { isForeground }
            }
        }
    }

    fun onAppResumed() {
        isForeground = true
        configRepo.invalidateResolvedConfigCache()
        syncSystemLanguageIfUnset()
        startFileWatcherAsync()
        if (initialLoadDone) {
            reconcileConfigOnResume()
            refreshShaderCache()
        }
    }

    fun onAppPaused() {
        isForeground = false
        watcherStartJob?.cancel()
        watcherStartJob = null
        fileWatcher.stop()
        val state = _uiState.value
        val hadDebounce = debounceJob?.isActive == true
        if (hadDebounce || (state.syncStatus.autoSyncEnabled && state.syncStatus.hasPendingChanges)) {
            debounceJob?.cancel()
            val editSeq = writeSeq.incrementAndGet()
            if (!state.syncStatus.autoSyncEnabled) {
                configRepo.saveHasPendingChanges(true)
            }
            configRepo.savePrefsOnly(state.config, allowNirCacheFallback = allowNirCacheFallback())
            persistSerialized(
                config = state.config,
                syncToDisk = state.syncStatus.autoSyncEnabled,
                notifyUser = false,
                seqOverride = editSeq
            )
        }
    }

    private fun reloadExternalConfigIfChanged() {
        val preState = _uiState.value
        if (!preState.syncStatus.autoSyncEnabled ||
            preState.syncStatus.hasPendingChanges ||
            preState.syncStatus.isSyncing ||
            debounceJob?.isActive == true
        ) {
            return
        }
        val expectedSeq = writeSeq.get()
        viewModelScope.launch {
            val pair = withContext(Dispatchers.IO) {
                writeMutex.withLock {
                    val cur = _uiState.value
                    if (expectedSeq != writeSeq.get() ||
                        !cur.syncStatus.autoSyncEnabled ||
                        cur.syncStatus.hasPendingChanges ||
                        cur.syncStatus.isSyncing ||
                        debounceJob?.isActive == true
                    ) {
                        return@withLock null
                    }
                    val allowNir = allowNirCacheFallback()
                    val reloaded = configRepo.readExternalConfigIfChanged(
                        cur.config,
                        allowNirCacheFallback = allowNir
                    )
                        ?: return@withLock null
                    if (expectedSeq != writeSeq.get()) {
                        return@withLock null
                    }
                    configRepo.markUserCustomized()
                    configRepo.savePrefsOnly(reloaded, allowNirCacheFallback = allowNir)
                    reloaded to configRepo.resolveInitialSyncStatus()
                }
            } ?: return@launch
            val res = localizedResources()
            _uiState.update { state ->
                if (expectedSeq != writeSeq.get() || state.syncStatus.hasPendingChanges) {
                    state
                } else {
                    state.copy(
                        config = pair.first,
                        syncStatus = pair.second.copy(autoSyncEnabled = state.syncStatus.autoSyncEnabled),
                        statusNotice = emitNotice(res.getString(R.string.msg_config_reloaded_external))
                    )
                }
            }
        }
    }

    private fun reconcileConfigOnResume() {
        val state = _uiState.value
        if (state.isProbing || !state.syncStatus.autoSyncEnabled || state.syncStatus.hasPendingChanges) {
            return
        }
        viewModelScope.launch {
            val exists = withContext(Dispatchers.IO) { configRepo.resolveConfigFile().isFile }
            if (!exists) {
                if (_uiState.value.syncStatus.autoSyncEnabled && !_uiState.value.isProbing) {
                    syncConfigNow()
                }
                return@launch
            }
            if (!_uiState.value.isProbing) {
                reloadExternalConfigIfChanged()
            }
        }
    }

    fun setThemeMode(mode: ThemeMode) {
        configRepo.saveThemeMode(mode)
        _uiState.update { it.copy(themeMode = mode) }
    }

    fun setUseDynamicColor(enabled: Boolean) {
        configRepo.saveUseDynamicColor(enabled)
        _uiState.update { it.copy(useDynamicColor = enabled) }
    }

    fun setUsePrereleaseUpdates(enabled: Boolean) {
        configRepo.saveUsePrereleaseUpdates(enabled)
        _uiState.update { it.copy(usePrereleaseUpdates = enabled) }
    }

    fun setAppLanguage(language: AppLanguage) {
        if (_uiState.value.appLanguage == language) return
        configRepo.saveAppLanguage(language)
        _uiState.update { it.copy(appLanguage = language) }
    }

    private fun localizedResources(): Resources {
        val app = getApplication<Application>()
        val cfg = Configuration(app.resources.configuration)
        cfg.setLocale(Locale.forLanguageTag(_uiState.value.appLanguage.tag))
        return app.createConfigurationContext(cfg).resources
    }

    fun refreshHardwareProbe() {
        if (_uiState.value.isRefreshing || _uiState.value.isProbing) return
        probeAndMaybeAutoTune(autoTune = false, isManualRefresh = true)
        refreshShaderCache()
    }

    private fun probeAndMaybeAutoTune(
        autoTune: Boolean,
        isManualRefresh: Boolean = false
    ) {
        if (isManualRefresh) {
            _uiState.update { it.copy(isRefreshing = true) }
        } else {
            _uiState.update { it.copy(isProbing = true) }
        }
        viewModelScope.launch {
            val startedAt = SystemClock.elapsedRealtime()
            val report = withContext(Dispatchers.IO) { diagnosticsRepo.probeHardware() }
            if (isManualRefresh) {
                val remaining = 600L - (SystemClock.elapsedRealtime() - startedAt)
                if (remaining > 0L) delay(remaining)
                _uiState.update { it.copy(hardware = report, isRefreshing = false) }
                return@launch
            }

            if (autoTune && !userModifiedDuringBoot && !configRepo.hasUserCustomizedConfig()) {
                val seq = writeSeq.incrementAndGet()
                val tuned = report.detectedModel.recommendedPreset()
                val status = withContext(Dispatchers.IO) {
                    writeMutex.withLock {
                        if (userModifiedDuringBoot || configRepo.hasUserCustomizedConfig() || seq != writeSeq.get()) {
                            null
                        } else if (_uiState.value.syncStatus.autoSyncEnabled) {
                            configRepo.saveAndSync(tuned).also { st ->
                                if (st.error == null && isForeground) {
                                    fileWatcher.start(configRepo.resolveConfigFile()) { isForeground }
                                }
                            }
                        } else {
                            configRepo.savePrefsOnly(tuned)
                            null
                        }
                    }
                }
                _uiState.update { state ->
                    if (userModifiedDuringBoot || seq != writeSeq.get()) {
                        state.copy(hardware = report, isProbing = false)
                    } else {
                        state.copy(
                            hardware = report,
                            config = tuned,
                            syncStatus = status?.copy(autoSyncEnabled = state.syncStatus.autoSyncEnabled)
                                ?: state.syncStatus,
                            isProbing = false
                        )
                    }
                }
            } else {
                _uiState.update { it.copy(hardware = report, isProbing = false) }
                val fileMissing = withContext(Dispatchers.IO) {
                    !configRepo.resolveConfigFile().isFile
                }
                if (_uiState.value.syncStatus.autoSyncEnabled && fileMissing) {
                    syncConfigNow()
                }
            }
        }
    }

    fun setBackendMode(mode: BackendMode) = updateAndSync { it.copy(backendMode = mode) }
    fun setPresentMode(mode: PresentMode) = updateAndSync { it.copy(presentMode = mode) }
    fun setGlVersionOverride(version: GlVersionOverride) = updateAndSync { it.copy(glVersionOverride = version) }
    fun setShaderCacheEnabled(enabled: Boolean) = updateAndSync { it.copy(shaderCacheEnabled = enabled) }
    fun setFsrEnabled(enabled: Boolean) = updateAndSync { it.copy(fsrEnabled = enabled) }
    fun selectFsrPreset(preset: FsrPreset) = updateAndSync { it.copy(fsrEnabled = true, fsrScale = preset.scale) }

    fun setFsrScaleCustom(rawValue: Float) {
        val snapped = ((rawValue * 100f).roundToInt() / 100f).coerceIn(0.50f, 1.00f)
        updateAndSync(debounced = true) { it.copy(fsrEnabled = true, fsrScale = snapped) }
    }

    fun setRcasSharpness(rawValue: Float) {
        val snapped = ((rawValue * 20f).roundToInt() / 20f).coerceIn(0.00f, 2.00f)
        updateAndSync(debounced = true) { it.copy(rcasSharpness = snapped) }
    }

    fun setFp16Enabled(enabled: Boolean) = updateAndSync { it.copy(fp16Enabled = enabled) }
    fun setVrsMode(mode: VrsMode) = updateAndSync { it.copy(vrsMode = mode) }

    fun setAutoSyncEnabled(enabled: Boolean) {
        configRepo.saveAutoSyncEnabled(enabled)
        if (!enabled) {
            val hadDebounced = debounceJob?.isActive == true
            debounceJob?.cancel()
            if (hadDebounced) {
                configRepo.saveHasPendingChanges(true)
            }
            _uiState.update { state ->
                state.copy(
                    syncStatus = state.syncStatus.copy(
                        autoSyncEnabled = false,
                        isSyncing = false,
                        hasPendingChanges = state.syncStatus.hasPendingChanges || hadDebounced
                    )
                )
            }
            if (hadDebounced) {
                persistSerialized(_uiState.value.config, syncToDisk = false, notifyUser = false)
            }
            return
        }
        _uiState.update { state ->
            state.copy(syncStatus = state.syncStatus.copy(autoSyncEnabled = true))
        }
        viewModelScope.launch {
            val shouldSync = withContext(Dispatchers.IO) {
                _uiState.value.syncStatus.hasPendingChanges || !configRepo.resolveConfigFile().isFile
            }
            if (shouldSync && _uiState.value.syncStatus.autoSyncEnabled) {
                syncConfigNow(notifyUser = true)
            }
        }
    }

    fun refreshShaderCache() {
        val gen = cacheScanGen.incrementAndGet()
        cacheScanJob?.cancel()
        _uiState.update { it.copy(shaderCache = it.shaderCache.copy(isScanning = true)) }
        cacheScanJob = viewModelScope.launch {
            val info = withContext(Dispatchers.IO) {
                shaderCacheRepo.inspectCache(
                    cfgFile = configRepo.resolveConfigFile(),
                    requestedClearEpoch = configRepo.loadCacheClearEpoch(),
                    isActive = { coroutineContext.isActive }
                )
            }
            if (gen != cacheScanGen.get()) return@launch
            _uiState.update { state ->
                state.copy(shaderCache = info.copy(isClearing = state.shaderCache.isClearing))
            }
        }
    }

    fun clearShaderCache() {
        if (_uiState.value.shaderCache.isClearing) return
        cacheScanGen.incrementAndGet()
        cacheScanJob?.cancel()
        val hadDebounced = debounceJob?.isActive == true
        debounceJob?.cancel()
        val seq = writeSeq.incrementAndGet()
        val autoSync = _uiState.value.syncStatus.autoSyncEnabled
        val currentCache = _uiState.value.shaderCache
        if (hadDebounced && !autoSync) {
            configRepo.saveHasPendingChanges(true)
            configRepo.savePrefsOnly(
                _uiState.value.config,
                allowNirCacheFallback = allowNirCacheFallback()
            )
        }
        val dSeq = if (autoSync) diskSyncSeq.incrementAndGet() else diskSyncSeq.get()
        _uiState.update { it.copy(shaderCache = it.shaderCache.copy(isClearing = true)) }
        viewModelScope.launch {
            val (freedBytes, updatedInfo, syncStatus) = withContext(NonCancellable + Dispatchers.IO) {
                writeMutex.withLock {
                    val cfgFile = configRepo.resolveConfigFile()
                    val appliedEpoch = shaderCacheRepo.readAppliedClearEpoch(cfgFile)
                    val newEpoch = configRepo.bumpCacheClearEpoch(minAppliedEpoch = appliedEpoch)
                    val (freed, info) = shaderCacheRepo.clearCache(
                        cfgFile = cfgFile,
                        currentInfo = currentCache,
                        newClearEpoch = newEpoch
                    )
                    val liveAutoSync = _uiState.value.syncStatus.autoSyncEnabled
                    val st = if (autoSync && liveAutoSync) {
                        val allowNir = allowNirCacheFallback()
                        val latestCfg = _uiState.value.config
                        val resStatus = if (seq == writeSeq.get()) {
                            configRepo.saveAndSync(latestCfg, allowNirCacheFallback = allowNir)
                        } else {
                            configRepo.writeConfigFileOnly(
                                latestCfg,
                                clearPendingFlag = false,
                                allowNirCacheFallback = allowNir
                            )
                        }
                        if (resStatus.error == null && isForeground) {
                            fileWatcher.start(cfgFile) { isForeground }
                        }
                        resStatus
                    } else if (!liveAutoSync && (info.pendingDeferredClear || info.totalFileCount > 0 || !info.isDirectlyAccessible)) {
                        // Do not flush unsaved pending config edits when auto-sync is off.
                        configRepo.updateClearEpochOnly(newEpoch)
                    } else {
                        null
                    }
                    Triple(freed, info, st)
                }
            }
            val res = localizedResources()
            val notice = when {
                syncStatus?.error != null -> res.getString(R.string.label_cfg_error, syncStatus.error)
                updatedInfo.pendingDeferredClear -> res.getString(R.string.msg_shader_cache_clear_scheduled)
                else -> {
                    val locale = Locale.forLanguageTag(_uiState.value.appLanguage.tag)
                    val freedLabel = formatByteSize(freedBytes, locale)
                    res.getString(R.string.msg_shader_cache_cleared, freedLabel)
                }
            }
            _uiState.update { state ->
                val nextSync = if (syncStatus != null && (!autoSync || dSeq == diskSyncSeq.get())) {
                    mergeDiskStatus(
                        current = state.syncStatus,
                        disk = syncStatus,
                        isLatestEdit = (seq == writeSeq.get()),
                        isLatestDiskSync = (!autoSync || dSeq == diskSyncSeq.get())
                    )
                } else {
                    state.syncStatus
                }
                state.copy(
                    shaderCache = updatedInfo.copy(isClearing = false, isScanning = false),
                    syncStatus = nextSync,
                    statusNotice = emitNotice(notice)
                )
            }
        }
    }

    fun suggestedExportFileName(): String {
        val stamp = SimpleDateFormat("yyyyMMdd_HHmm", Locale.US).format(Date())
        return "radv_xclipse_config_$stamp.json"
    }

    private fun formatConfigIoError(res: Resources, exc: Throwable?): String {
        return when (exc) {
            is ConfigIoException -> when (exc.error) {
                ConfigIoError.EXPORT_OPEN -> res.getString(R.string.error_export_open)
                ConfigIoError.IMPORT_OPEN -> res.getString(R.string.error_import_open)
                ConfigIoError.IMPORT_TOO_LARGE -> res.getString(R.string.error_import_too_large)
                ConfigIoError.IMPORT_EMPTY -> res.getString(R.string.error_import_empty)
                ConfigIoError.IMPORT_NO_KEYS -> res.getString(R.string.error_import_no_keys)
            }
            else -> exc?.message ?: res.getString(R.string.error_io_generic)
        }
    }

    fun exportConfigToUri(uri: Uri) {
        val snapshot = _uiState.value
        viewModelScope.launch {
            val result = withContext(Dispatchers.IO) {
                val json = configRepo.exportConfigToJson(snapshot.config, snapshot.hardware)
                configRepo.writeExportToUri(uri, json)
            }
            val res = localizedResources()
            val notice = if (result.isSuccess) {
                res.getString(R.string.msg_config_exported)
            } else {
                val err = formatConfigIoError(res, result.exceptionOrNull())
                res.getString(R.string.msg_export_failed, err)
            }
            _uiState.update { it.copy(statusNotice = emitNotice(notice)) }
        }
    }

    fun importConfigFromUri(uri: Uri) {
        viewModelScope.launch {
            val base = _uiState.value.config
            val result = withContext(Dispatchers.IO) {
                configRepo.parseImportFromUri(
                    uri,
                    base,
                    allowNirCacheFallback = allowNirCacheFallback()
                )
            }
            val res = localizedResources()
            result.fold(
                onSuccess = { imported ->
                    val importedConfig = imported.config
                    userModifiedDuringBoot = true
                    configRepo.markUserCustomized()
                    debounceJob?.cancel()
                    val autoSync = _uiState.value.syncStatus.autoSyncEnabled
                    val seq = writeSeq.incrementAndGet()
                    val dSeq = if (autoSync) diskSyncSeq.incrementAndGet() else diskSyncSeq.get()
                    _uiState.update { state ->
                        state.copy(
                            config = importedConfig,
                            syncStatus = if (autoSync) {
                                state.syncStatus.copy(isSyncing = true)
                            } else {
                                state.syncStatus.copy(isSyncing = false, hasPendingChanges = true)
                            }
                        )
                    }
                    val (status, effectiveAutoSync) = withContext(NonCancellable + Dispatchers.IO) {
                        writeMutex.withLock {
                            val allowNir = allowNirCacheFallback()
                            val liveAutoSync = _uiState.value.syncStatus.autoSyncEnabled
                            val shouldWriteDisk = autoSync && liveAutoSync
                            if (!shouldWriteDisk) {
                                if (seq == writeSeq.get()) {
                                    configRepo.commitImportedMetadata(imported)
                                    if (!liveAutoSync) {
                                        configRepo.saveHasPendingChanges(true)
                                    }
                                    configRepo.savePrefsOnly(importedConfig, allowNirCacheFallback = allowNir)
                                }
                                null to false
                            } else if (dSeq != diskSyncSeq.get()) {
                                null to true
                            } else {
                                if (seq == writeSeq.get()) {
                                    configRepo.commitImportedMetadata(imported)
                                }
                                val resStatus = if (seq != writeSeq.get()) {
                                    configRepo.writeConfigFileOnly(
                                        importedConfig,
                                        clearPendingFlag = false,
                                        allowNirCacheFallback = allowNir
                                    )
                                } else {
                                    configRepo.saveAndSync(
                                        importedConfig,
                                        allowNirCacheFallback = allowNir
                                    )
                                }
                                if (resStatus.error == null && isForeground) {
                                    fileWatcher.start(configRepo.resolveConfigFile()) { isForeground }
                                }
                                resStatus to true
                            }
                        }
                    }
                    val postRes = localizedResources()
                    _uiState.update { state ->
                        val nextSync = if (status != null && (!autoSync || dSeq == diskSyncSeq.get())) {
                            mergeDiskStatus(
                                current = state.syncStatus,
                                disk = status,
                                isLatestEdit = (seq == writeSeq.get()),
                                isLatestDiskSync = true
                            )
                        } else if (!effectiveAutoSync && seq == writeSeq.get() && !state.syncStatus.autoSyncEnabled) {
                            state.syncStatus.copy(isSyncing = false, hasPendingChanges = true)
                        } else {
                            state.syncStatus
                        }
                        val noticeMsg = when {
                            status?.error != null -> postRes.getString(R.string.label_cfg_error, status.error)
                            !effectiveAutoSync -> postRes.getString(R.string.msg_config_imported_pending)
                            else -> postRes.getString(R.string.msg_config_imported)
                        }
                        state.copy(
                            syncStatus = nextSync,
                            statusNotice = emitNotice(noticeMsg)
                        )
                    }
                },
                onFailure = { exc ->
                    val err = formatConfigIoError(res, exc)
                    _uiState.update { state ->
                        state.copy(statusNotice = emitNotice(res.getString(R.string.msg_import_failed, err)))
                    }
                }
            )
        }
    }

    fun setSafeRtEnabled(enabled: Boolean) = updateAndSync { it.copy(safeRtEnabled = enabled) }
    fun setPaceEnabled(enabled: Boolean) = updateAndSync { it.copy(paceEnabled = enabled) }
    fun setNopfEnabled(enabled: Boolean) = updateAndSync { it.copy(nopfEnabled = enabled) }
    fun setMeshShadersEnabled(enabled: Boolean) = updateAndSync { it.copy(meshShadersEnabled = enabled) }
    fun setPbbMode(mode: PbbMode) = updateAndSync { it.copy(pbbMode = mode) }
    fun setBc6hRgba16fEnabled(enabled: Boolean) = updateAndSync { it.copy(bc6hRgba16fEnabled = enabled) }
    fun setDriverLogLevel(level: DriverLogLevel) = updateAndSync { it.copy(driverLogLevel = level) }
    fun setPerfTelemetryEnabled(enabled: Boolean) = updateAndSync { it.copy(perfTelemetryEnabled = enabled) }

    fun setRadvPerftest(flags: String) {
        val draft = ConfigFlagUtils.sanitizeFlagDraft(flags)
        updateAndSync(debounced = true) { it.copy(radvPerftest = draft) }
    }

    fun toggleRadvPerftestFlag(flag: String) {
        updateAndSync { current ->
            current.copy(radvPerftest = ConfigFlagUtils.toggleCommaFlag(current.radvPerftest, flag))
        }
    }

    fun setRadvDebug(flags: String) {
        val draft = ConfigFlagUtils.sanitizeFlagDraft(flags)
        updateAndSync(debounced = true) { it.copy(radvDebug = draft) }
    }

    fun toggleRadvDebugFlag(flag: String) {
        updateAndSync { current ->
            current.copy(radvDebug = ConfigFlagUtils.toggleCommaFlag(current.radvDebug, flag))
        }
    }

    fun setZinkDebug(flags: String) {
        val draft = ConfigFlagUtils.sanitizeFlagDraft(flags)
        updateAndSync(debounced = true) { it.copy(zinkDebug = draft) }
    }

    fun toggleZinkDebugFlag(flag: String) {
        updateAndSync { current ->
            current.copy(zinkDebug = ConfigFlagUtils.toggleCommaFlag(current.zinkDebug, flag))
        }
    }

    fun applyRecommendedForDetectedGpu() {
        val clearedPace2 = configRepo.clearPaceLevel2()
        val model = _uiState.value.hardware.detectedModel
        updateAndSync(forceWrite = clearedPace2) { model.recommendedPreset() }
    }

    fun applyMinecraftProfile(profile: MinecraftProfile) {
        val clearedPace2 = configRepo.clearPaceLevel2()
        val model = _uiState.value.hardware.detectedModel
        updateAndSync(forceWrite = clearedPace2) { current -> model.minecraftProfileConfig(profile, current) }
    }

    fun resetToDefaults() {
        val clearedExtras = configRepo.clearPreservedExtraKeys()
        val clearedPace2 = configRepo.clearPaceLevel2()
        val model = _uiState.value.hardware.detectedModel
        updateAndSync(forceWrite = clearedExtras || clearedPace2) { model.recommendedPreset() }
    }

    fun syncConfigNow(notifyUser: Boolean = false) {
        debounceJob?.cancel()
        persistSerialized(
            _uiState.value.config,
            syncToDisk = true,
            notifyUser = notifyUser,
            explicitManualSync = true
        )
    }

    fun buildDiagnosticReport(): String {
        val state = _uiState.value
        return diagnosticsRepo.buildDiagnosticReport(
            report = state.hardware,
            formattedConfig = configRepo.formatConfigContent(
                state.config,
                allowNirCacheFallback = allowNirCacheFallback()
            ),
            cfgPath = state.syncStatus.filePath,
            shaderCache = state.shaderCache
        )
    }

    fun checkForUpdates() {
        if (_uiState.value.isCheckingUpdate) return
        val includePre = _uiState.value.usePrereleaseUpdates
        val locale = Locale.forLanguageTag(_uiState.value.appLanguage.tag)
        _uiState.update { it.copy(isCheckingUpdate = true) }

        viewModelScope.launch {
            val result = withContext(Dispatchers.IO) {
                updateRepo.checkForUpdates(includePre, locale)
            }
            val res = localizedResources()
            when (result) {
                is UpdateCheckResult.UpdateAvailable -> {
                    _uiState.update {
                        it.copy(isCheckingUpdate = false, pendingUpdate = result.release)
                    }
                }
                is UpdateCheckResult.UpToDate -> {
                    _uiState.update {
                        it.copy(
                            isCheckingUpdate = false,
                            statusNotice = emitNotice(
                                res.getString(
                                    R.string.msg_update_up_to_date,
                                    normalizeVersionTag(result.currentVersion)
                                )
                            )
                        )
                    }
                }
                UpdateCheckResult.RepoNotConfigured -> {
                    _uiState.update {
                        it.copy(
                            isCheckingUpdate = false,
                            statusNotice = emitNotice(res.getString(R.string.msg_update_repo_missing))
                        )
                    }
                }
                is UpdateCheckResult.RateLimited -> {
                    _uiState.update {
                        it.copy(
                            isCheckingUpdate = false,
                            statusNotice = emitNotice(
                                res.getString(
                                    R.string.msg_update_error,
                                    res.getString(R.string.error_update_rate_limit, result.httpCode)
                                )
                            )
                        )
                    }
                }
                is UpdateCheckResult.ResponseTooLarge -> {
                    _uiState.update {
                        it.copy(
                            isCheckingUpdate = false,
                            statusNotice = emitNotice(
                                res.getString(
                                    R.string.msg_update_error,
                                    res.getString(R.string.error_update_response_too_large, result.maxMb)
                                )
                            )
                        )
                    }
                }
                is UpdateCheckResult.Error -> {
                    _uiState.update {
                        it.copy(
                            isCheckingUpdate = false,
                            statusNotice = emitNotice(res.getString(R.string.msg_update_error, result.message))
                        )
                    }
                }
            }
        }
    }

    fun dismissUpdateDialog() {
        _uiState.update { it.copy(pendingUpdate = null) }
    }

    fun consumeStatusNotice(id: Long) {
        _uiState.update { state ->
            if (state.statusNotice?.id == id) state.copy(statusNotice = null) else state
        }
    }

    private fun updateAndSync(
        debounced: Boolean = false,
        forceWrite: Boolean = false,
        transform: (PluginConfig) -> PluginConfig
    ) {
        var snapshotConfig: PluginConfig
        var snapshotAutoSync: Boolean
        var editSeq = 0L
        while (true) {
            val current = _uiState.value
            val updated = transform(current.config)
            if (updated == current.config && !forceWrite) {
                return
            }
            val autoSync = current.syncStatus.autoSyncEnabled
            val next = current.copy(
                config = updated,
                syncStatus = if (autoSync) {
                    current.syncStatus.copy(isSyncing = true)
                } else {
                    current.syncStatus.copy(isSyncing = false, hasPendingChanges = true)
                }
            )
            if (_uiState.compareAndSet(current, next)) {
                userModifiedDuringBoot = true
                configRepo.markUserCustomized()
                editSeq = writeSeq.incrementAndGet()
                snapshotConfig = updated
                snapshotAutoSync = autoSync
                break
            }
        }
        debounceJob?.cancel()
        if (debounced) {
            debounceJob = viewModelScope.launch {
                delay(220L)
                persistSerialized(
                    snapshotConfig,
                    syncToDisk = snapshotAutoSync,
                    notifyUser = false,
                    seqOverride = editSeq
                )
            }
        } else {
            persistSerialized(
                snapshotConfig,
                syncToDisk = snapshotAutoSync,
                notifyUser = false,
                seqOverride = editSeq
            )
        }
    }

    private fun mergeDiskStatus(
        current: SyncStatus,
        disk: SyncStatus,
        isLatestEdit: Boolean,
        isLatestDiskSync: Boolean
    ): SyncStatus {
        return if (isLatestEdit) {
            disk.copy(autoSyncEnabled = current.autoSyncEnabled)
        } else {
            current.copy(
                filePath = disk.filePath,
                lastSavedTime = disk.lastSavedTime,
                error = disk.error,
                usingPrivateFallback = disk.usingPrivateFallback,
                isSyncing = if (isLatestDiskSync && !current.autoSyncEnabled) false else current.isSyncing
            )
        }
    }

    private fun allowNirCacheFallback(): Boolean {
        val hw = _uiState.value.hardware
        return (!hw.radvVulkan.available && !hw.systemVulkan.available) || hw.detectedModel.isXclipse
    }

    private fun persistSerialized(
        config: PluginConfig,
        syncToDisk: Boolean,
        notifyUser: Boolean,
        seqOverride: Long? = null,
        explicitManualSync: Boolean = false
    ) {
        val seq = seqOverride ?: writeSeq.incrementAndGet()
        val dSeq = if (syncToDisk) diskSyncSeq.incrementAndGet() else diskSyncSeq.get()
        if (syncToDisk) {
            _uiState.update { it.copy(syncStatus = it.syncStatus.copy(isSyncing = true)) }
        }
        persistScope.launch {
            val status = writeMutex.withLock {
                val allowNir = allowNirCacheFallback()
                val shouldWriteDisk = syncToDisk && (explicitManualSync || _uiState.value.syncStatus.autoSyncEnabled)
                if (shouldWriteDisk) {
                    if (dSeq != diskSyncSeq.get() || (seq != writeSeq.get() && debounceJob?.isActive == true)) {
                        null
                    } else {
                        val resStatus = if (seq != writeSeq.get()) {
                            configRepo.writeConfigFileOnly(
                                config,
                                clearPendingFlag = false,
                                allowNirCacheFallback = allowNir
                            )
                        } else {
                            configRepo.saveAndSync(config, allowNirCacheFallback = allowNir)
                        }
                        if (resStatus.error == null && isForeground) {
                            fileWatcher.start(configRepo.resolveConfigFile()) { isForeground }
                        }
                        resStatus
                    }
                } else {
                    if (seq != writeSeq.get()) {
                        null
                    } else {
                        configRepo.saveHasPendingChanges(true)
                        configRepo.savePrefsOnly(config, allowNirCacheFallback = allowNir)
                        null
                    }
                }
            }
            if (status != null && dSeq == diskSyncSeq.get()) {
                val res = if (notifyUser) localizedResources() else null
                _uiState.update { state ->
                    val notice = if (res != null) {
                        emitNotice(
                            if (status.error == null) {
                                res.getString(R.string.msg_config_synced)
                            } else {
                                res.getString(R.string.label_cfg_error, status.error)
                            }
                        )
                    } else {
                        state.statusNotice
                    }
                    state.copy(
                        syncStatus = mergeDiskStatus(
                            current = state.syncStatus,
                            disk = status,
                            isLatestEdit = (seq == writeSeq.get()),
                            isLatestDiskSync = true
                        ),
                        statusNotice = notice
                    )
                }
            }
        }
    }
}
