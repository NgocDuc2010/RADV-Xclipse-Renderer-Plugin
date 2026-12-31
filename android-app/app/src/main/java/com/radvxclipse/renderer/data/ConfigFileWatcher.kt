package com.radvxclipse.renderer.data

import android.os.Build
import android.os.FileObserver
import java.io.File
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

class ConfigFileWatcher(
    private val scope: CoroutineScope,
    private val onConfigDeleted: () -> Unit,
    private val onConfigWritten: () -> Unit,
    private val onCacheStateChanged: () -> Unit
) {
    private val lock = Any()
    private var observer: FileObserver? = null
    private var watchedDirPath: String? = null
    private var watchGen: Long = 0L
    private var deleteHealJob: Job? = null
    private var cacheRefreshJob: Job? = null
    private var writeDebounceJob: Job? = null

    fun start(cfgFile: File, isStillActive: () -> Boolean = { true }) {
        val dir = cfgFile.parentFile ?: return
        val dirPath = dir.absolutePath
        var needStopExisting = false
        synchronized(lock) {
            if (!isStillActive()) return
            if (observer != null) {
                if (watchedDirPath == dirPath) return
                needStopExisting = true
            }
            watchGen++
        }
        if (needStopExisting) {
            stop()
            synchronized(lock) {
                if (!isStillActive()) return
            }
        }
        val genForWatch = synchronized(lock) {
            if (observer != null || !isStillActive()) return
            ++watchGen
        }
        if (!dir.exists() && !dir.mkdirs()) return

        val mask = FileObserver.CLOSE_WRITE or FileObserver.MOVED_TO or
            FileObserver.DELETE or FileObserver.MOVED_FROM or
            FileObserver.DELETE_SELF or FileObserver.MOVE_SELF
        val handleEvent: (Int, String?) -> Unit = { event, path ->
            scope.launch(Dispatchers.Main.immediate) {
                val stillActive = synchronized(lock) { observer != null && watchGen == genForWatch }
                if (!stillActive) return@launch
                val masked = event and FileObserver.ALL_EVENTS
                if ((masked and (FileObserver.DELETE_SELF or FileObserver.MOVE_SELF)) != 0) {
                    stop()
                    scheduleDeleteHeal(restartWatcher = true, cfgFile = cfgFile, isStillActive = isStillActive)
                    return@launch
                }
                when (path) {
                    cfgFile.name -> handleConfigEvent(masked, genForWatch)
                    "shader_cache_state.cfg" -> scheduleCacheRefresh(genForWatch)
                }
            }
        }

        val created = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            object : FileObserver(dir, mask) {
                override fun onEvent(event: Int, path: String?) = handleEvent(event, path)
            }
        } else {
            @Suppress("DEPRECATION")
            object : FileObserver(dir.absolutePath, mask) {
                override fun onEvent(event: Int, path: String?) = handleEvent(event, path)
            }
        }

        synchronized(lock) {
            if (observer != null || watchGen != genForWatch || !isStillActive()) {
                return
            }
            observer = created
            watchedDirPath = dirPath
        }
        val started = runCatching {
            created.startWatching()
            true
        }.getOrDefault(false)
        if (!started) {
            synchronized(lock) {
                if (observer === created) {
                    observer = null
                    watchedDirPath = null
                }
            }
        } else {
            val stillValid = synchronized(lock) { observer === created && watchGen == genForWatch }
            if (!stillValid) {
                runCatching { created.stopWatching() }
            }
        }
    }

    fun stop() {
        val toStop: FileObserver?
        val toCancelDelete: Job?
        val toCancelCache: Job?
        val toCancelWrite: Job?
        synchronized(lock) {
            watchGen++
            toStop = observer
            observer = null
            watchedDirPath = null
            toCancelDelete = deleteHealJob
            deleteHealJob = null
            toCancelCache = cacheRefreshJob
            cacheRefreshJob = null
            toCancelWrite = writeDebounceJob
            writeDebounceJob = null
        }
        runCatching { toStop?.stopWatching() }
        toCancelDelete?.cancel()
        toCancelCache?.cancel()
        toCancelWrite?.cancel()
    }

    private fun scheduleDeleteHeal(
        expectedGen: Long? = null,
        restartWatcher: Boolean = false,
        cfgFile: File? = null,
        isStillActive: (() -> Boolean)? = null
    ) {
        synchronized(lock) {
            deleteHealJob?.cancel()
            val gen = expectedGen ?: watchGen
            deleteHealJob = scope.launch {
                delay(350L)
                val active = synchronized(lock) {
                    if (restartWatcher) {
                        watchGen == gen
                    } else {
                        observer != null && watchGen == gen
                    }
                }
                if (!active) return@launch
                onConfigDeleted()
                if (restartWatcher && cfgFile != null && isStillActive != null && isStillActive()) {
                    withContext(Dispatchers.IO) {
                        start(cfgFile, isStillActive)
                    }
                }
            }
        }
    }

    private fun handleConfigEvent(masked: Int, genForWatch: Long) {
        if ((masked and (FileObserver.DELETE or FileObserver.MOVED_FROM)) != 0) {
            scheduleDeleteHeal(expectedGen = genForWatch)
            return
        }
        if ((masked and (FileObserver.CLOSE_WRITE or FileObserver.MOVED_TO)) != 0) {
            synchronized(lock) {
                deleteHealJob?.cancel()
                deleteHealJob = null
                writeDebounceJob?.cancel()
                writeDebounceJob = scope.launch {
                    delay(150L)
                    val active = synchronized(lock) { observer != null && watchGen == genForWatch }
                    if (active) {
                        onConfigWritten()
                    }
                }
            }
        }
    }

    private fun scheduleCacheRefresh(genForWatch: Long) {
        synchronized(lock) {
            cacheRefreshJob?.cancel()
            cacheRefreshJob = scope.launch {
                delay(200L)
                val active = synchronized(lock) { observer != null && watchGen == genForWatch }
                if (active) {
                    onCacheStateChanged()
                }
            }
        }
    }
}
