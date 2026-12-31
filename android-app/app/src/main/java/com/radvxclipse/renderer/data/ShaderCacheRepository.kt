package com.radvxclipse.renderer.data

import android.content.Context
import com.radvxclipse.renderer.model.ShaderCacheInfo
import java.io.File
import java.io.FileOutputStream
import java.nio.file.Files

class ShaderCacheRepository(private val context: Context) {

    private val stateLock = Any()

    fun readAppliedClearEpoch(cfgFile: File): Long = synchronized(stateLock) {
        val cfgDir = cfgFile.parentFile ?: return 0L
        val stateFile = File(cfgDir, STATE_FILE_NAME)
        if (!stateFile.isFile) return 0L
        val telemetry = parseTelemetry(stateFile)
        return telemetry["CLEAR_EPOCH_APPLIED"]?.toLongOrNull()?.coerceAtLeast(0L) ?: 0L
    }

    fun inspectCache(
        cfgFile: File,
        requestedClearEpoch: Long,
        isActive: () -> Boolean = { true }
    ): ShaderCacheInfo {
        val cfgDir = cfgFile.parentFile
        val defaultSharedDir = if (cfgDir != null) File(cfgDir, SHARED_CACHE_DIR_NAME) else null
        val stateFile = if (cfgDir != null) File(cfgDir, STATE_FILE_NAME) else null
        val telemetry = synchronized(stateLock) {
            if (stateFile != null && stateFile.isFile) parseTelemetry(stateFile) else emptyMap()
        }

        val telemetryDir = telemetry["ACTIVE_CACHE_DIR"].orEmpty().trim()
        val limitBytes = telemetry["CACHE_LIMIT_BYTES"]?.toLongOrNull()?.takeIf { it > 0L } ?: DEFAULT_LIMIT_BYTES
        val clearEpochApplied = telemetry["CLEAR_EPOCH_APPLIED"]?.toLongOrNull()?.coerceAtLeast(0L) ?: 0L

        val activeDirPath = telemetryDir.ifBlank { defaultSharedDir?.absolutePath.orEmpty() }
        val activeDirFile = if (activeDirPath.isNotBlank()) File(activeDirPath) else null
        val isDefaultShared = defaultSharedDir != null &&
            activeDirFile != null &&
            samePath(activeDirFile, defaultSharedDir)

        val readableActiveDir: File? = if (activeDirFile != null &&
            isSafeCacheDir(activeDirFile, cfgDir) && (
                (activeDirFile.isDirectory && activeDirFile.canRead()) ||
                    (isDefaultShared && cfgDir != null && cfgDir.isDirectory && cfgDir.canRead())
                )
        ) {
            activeDirFile
        } else {
            null
        }

        return if (readableActiveDir != null) {
            val stats = if (readableActiveDir.isDirectory) {
                measureDir(readableActiveDir, depth = 0, isActive = isActive)
            } else {
                DirStats()
            }
            if (!isActive() || Thread.currentThread().isInterrupted) {
                throw kotlinx.coroutines.CancellationException("Shader cache inspection cancelled")
            }
            val markerEpoch = readClearEpochMarker(readableActiveDir)
            val effectiveApplied = maxOf(clearEpochApplied, markerEpoch)
            val deferred = requestedClearEpoch > effectiveApplied && stats.totalFiles > 0
            ShaderCacheInfo(
                activeCacheDir = runCatching { readableActiveDir.canonicalPath }
                    .getOrDefault(readableActiveDir.absolutePath),
                totalSizeBytes = stats.totalBytes,
                limitBytes = limitBytes,
                totalFileCount = stats.totalFiles,
                isDirectlyAccessible = true,
                pendingDeferredClear = deferred,
                isScanning = false,
                isClearing = false
            )
        } else {
            val deferred = requestedClearEpoch > clearEpochApplied
            val totalBytes = if (deferred) 0L else telemetry["TOTAL_SIZE_BYTES"]?.toLongOrNull()?.coerceAtLeast(0L) ?: 0L
            val totalFiles = if (deferred) 0 else telemetry["TOTAL_FILE_COUNT"]?.toIntOrNull()?.coerceAtLeast(0) ?: 0
            ShaderCacheInfo(
                activeCacheDir = activeDirPath,
                totalSizeBytes = totalBytes,
                limitBytes = limitBytes,
                totalFileCount = totalFiles,
                isDirectlyAccessible = false,
                pendingDeferredClear = deferred,
                isScanning = false,
                isClearing = false
            )
        }
    }

    fun clearCache(
        cfgFile: File,
        currentInfo: ShaderCacheInfo,
        newClearEpoch: Long
    ): Pair<Long, ShaderCacheInfo> {
        val cfgDir = cfgFile.parentFile
        val stateFile = if (cfgDir != null) File(cfgDir, STATE_FILE_NAME) else null
        val telemetry = synchronized(stateLock) {
            if (stateFile != null && stateFile.isFile) parseTelemetry(stateFile) else emptyMap()
        }
        val telemetryDir = telemetry["ACTIVE_CACHE_DIR"].orEmpty().trim()

        val targetsByCanonical = linkedMapOf<String, File>()
        fun addTarget(dir: File) {
            val key = runCatching { dir.canonicalPath }.getOrDefault(dir.absolutePath)
            targetsByCanonical.putIfAbsent(key, dir)
        }
        if (cfgDir != null) {
            addTarget(File(cfgDir, SHARED_CACHE_DIR_NAME))
        }
        if (telemetryDir.isNotBlank()) {
            addTarget(File(telemetryDir))
        }
        if (currentInfo.activeCacheDir.isNotBlank()) {
            addTarget(File(currentInfo.activeCacheDir))
        }
        addTarget(File(context.cacheDir, PRIVATE_CACHE_DIR_NAME))
        val targets = targetsByCanonical.values

        var freedBytes = 0L
        var totalFailedDeletes = 0
        var anyTruncated = false
        var clearedTelemetryDir = false
        var markerWriteFailed = false
        for (target in targets) {
            if (!isSafeCacheDir(target, cfgDir)) continue
            if (target.isDirectory && target.canWrite()) {
                val res = deleteChildrenRecursive(target, depth = 0)
                freedBytes += res.freedBytes
                totalFailedDeletes += res.failedDeletes
                if (res.truncated) {
                    anyTruncated = true
                }
                val targetComplete = (res.failedDeletes == 0 && !res.truncated)
                if (targetComplete) {
                    if (!writeEpochMarker(target, newClearEpoch)) {
                        markerWriteFailed = true
                    }
                }
                if (telemetryDir.isNotBlank() && samePath(target, File(telemetryDir))) {
                    clearedTelemetryDir = targetComplete && !markerWriteFailed
                }
            } else if (!target.exists() && target.parentFile?.canWrite() == true &&
                target.name == SHARED_CACHE_DIR_NAME
            ) {
                if (target.mkdirs()) {
                    val markerOk = writeEpochMarker(target, newClearEpoch)
                    if (!markerOk) {
                        markerWriteFailed = true
                    }
                    if (telemetryDir.isNotBlank() && samePath(target, File(telemetryDir))) {
                        clearedTelemetryDir = markerOk
                    }
                }
            }
        }

        if (stateFile != null && stateFile.isFile && clearedTelemetryDir &&
            totalFailedDeletes == 0 && !anyTruncated && !markerWriteFailed
        ) {
            synchronized(stateLock) {
                runCatching {
                    val latest = if (stateFile.isFile) parseTelemetry(stateFile) else telemetry
                    val updated = latest.toMutableMap().apply {
                        put("FOZ_SIZE_BYTES", "0")
                        put("TOTAL_SIZE_BYTES", "0")
                        put("FOZ_FILE_COUNT", "0")
                        put("TOTAL_FILE_COUNT", "0")
                        put("CLEAR_EPOCH_APPLIED", newClearEpoch.toString())
                        put("UPDATED_AT_SEC", (System.currentTimeMillis() / 1000L).toString())
                    }
                    val content = updated.entries.joinToString("\n", postfix = "\n") { (k, v) -> "$k=$v" }
                    writeUtf8InPlaceSynced(stateFile, content)
                }
            }
        }

        return freedBytes to inspectCache(cfgFile, newClearEpoch)
    }

    private fun isSafeCacheDir(dir: File, cfgDir: File?): Boolean {
        if (isSymlink(dir)) return false
        val canonical = runCatching { dir.canonicalPath }.getOrNull() ?: return false
        val allowedShared = cfgDir?.let {
            runCatching { File(it, SHARED_CACHE_DIR_NAME).canonicalPath }.getOrNull()
        }
        val allowedPrivate = runCatching {
            File(context.cacheDir, PRIVATE_CACHE_DIR_NAME).canonicalPath
        }.getOrNull()
        return (allowedShared != null && canonical == allowedShared) ||
            (allowedPrivate != null && canonical == allowedPrivate)
    }

    private fun samePath(a: File, b: File): Boolean {
        val ca = runCatching { a.canonicalPath }.getOrDefault(a.absolutePath)
        val cb = runCatching { b.canonicalPath }.getOrDefault(b.absolutePath)
        return ca == cb
    }

    private fun isSharedStoragePath(path: String): Boolean =
        path.startsWith("/sdcard/") || path.startsWith("/storage/")

    private fun writeEpochMarker(dir: File, epoch: Long): Boolean {
        return runCatching {
            val file = File(dir, EPOCH_MARKER_FILE)
            val content = "$epoch\n"
            if (isSharedStoragePath(dir.absolutePath)) {
                writeUtf8InPlaceSynced(file, content)
                return@runCatching true
            }
            val tmp = File(dir, "$EPOCH_MARKER_FILE.${android.os.Process.myPid()}.${System.nanoTime()}.tmp")
            try {
                FileOutputStream(tmp, false).use { fos ->
                    fos.write(content.toByteArray(Charsets.UTF_8))
                    fos.flush()
                    runCatching { fos.fd.sync() }
                }
                if (!tmp.renameTo(file)) {
                    writeUtf8InPlaceSynced(file, content)
                    tmp.delete()
                }
                true
            } finally {
                if (tmp.exists()) runCatching { tmp.delete() }
            }
        }.getOrDefault(false)
    }

    private fun parseTelemetry(file: File): Map<String, String> {
        val map = linkedMapOf<String, String>()
        runCatching {
            file.readLines(Charsets.UTF_8).forEach { raw ->
                val line = raw.trim()
                if (line.isEmpty() || line.startsWith('#')) return@forEach
                val eq = line.indexOf('=')
                if (eq > 0) {
                    map[line.substring(0, eq).trim()] = line.substring(eq + 1).trim()
                }
            }
        }
        return map
    }

    private fun measureDir(
        dir: File,
        depth: Int,
        visited: IntArray = intArrayOf(0),
        isActive: () -> Boolean = { true }
    ): DirStats {
        if (depth > MAX_WALK_DEPTH || !isActive() || Thread.currentThread().isInterrupted || visited[0] >= MAX_WALK_ENTRIES) {
            return DirStats()
        }
        var totalBytes = 0L
        var totalFiles = 0
        runCatching {
            Files.newDirectoryStream(dir.toPath()).use { stream ->
                for (path in stream) {
                    if (!isActive() || Thread.currentThread().isInterrupted || visited[0] >= MAX_WALK_ENTRIES) break
                    visited[0]++
                    val child = path.toFile()
                    val name = child.name
                    if (name == EPOCH_MARKER_FILE || name.startsWith(PROBE_FILE_PREFIX)) continue
                    if (isSymlink(child)) continue
                    if (child.isDirectory) {
                        val sub = measureDir(child, depth + 1, visited, isActive)
                        totalBytes += sub.totalBytes
                        totalFiles += sub.totalFiles
                    } else if (child.isFile) {
                        totalBytes += child.length().coerceAtLeast(0L)
                        totalFiles += 1
                    }
                }
            }
        }
        return DirStats(totalBytes, totalFiles)
    }

    private fun deleteChildrenRecursive(
        dir: File,
        depth: Int,
        visited: IntArray = intArrayOf(0)
    ): DeleteResult {
        if (depth > MAX_WALK_DEPTH || Thread.currentThread().isInterrupted || visited[0] >= MAX_WALK_ENTRIES) {
            return DeleteResult(truncated = true)
        }
        var freed = 0L
        var failed = 0
        var truncated = false
        runCatching {
            Files.newDirectoryStream(dir.toPath()).use { stream ->
                for (path in stream) {
                    if (Thread.currentThread().isInterrupted || visited[0] >= MAX_WALK_ENTRIES) {
                        truncated = true
                        break
                    }
                    visited[0]++
                    val child = path.toFile()
                    if (depth == 0 && child.name == EPOCH_MARKER_FILE) continue
                    if (child.name.startsWith(PROBE_FILE_PREFIX)) continue
                    if (isSymlink(child)) {
                        if (!child.delete()) failed++
                        continue
                    }
                    if (child.isDirectory) {
                        val sub = deleteChildrenRecursive(child, depth + 1, visited)
                        freed += sub.freedBytes
                        failed += sub.failedDeletes
                        if (sub.truncated) truncated = true
                        if (!child.delete()) failed++
                    } else {
                        val len = child.length().coerceAtLeast(0L)
                        if (child.delete()) {
                            freed += len
                        } else {
                            failed++
                        }
                    }
                }
            }
        }.onFailure { failed++ }
        return DeleteResult(freed, failed, truncated)
    }

    private fun readClearEpochMarker(dir: File): Long {
        val marker = File(dir, EPOCH_MARKER_FILE)
        if (!marker.isFile || isSymlink(marker)) return 0L
        return runCatching { marker.readText(Charsets.UTF_8).trim().toLongOrNull() }
            .getOrNull()
            ?.coerceAtLeast(0L)
            ?: 0L
    }

    private fun isSymlink(file: File): Boolean {
        return runCatching { Files.isSymbolicLink(file.toPath()) }.getOrDefault(false)
    }

    private data class DirStats(
        val totalBytes: Long = 0L,
        val totalFiles: Int = 0
    )

    private data class DeleteResult(
        val freedBytes: Long = 0L,
        val failedDeletes: Int = 0,
        val truncated: Boolean = false
    )

    companion object {
        const val DEFAULT_LIMIT_BYTES = 1024L * 1024L * 1024L
        private const val MAX_WALK_ENTRIES = 100_000
        private const val SHARED_CACHE_DIR_NAME = "shader_cache"
        private const val PRIVATE_CACHE_DIR_NAME = "radv_xclipse_cache"
        private const val STATE_FILE_NAME = "shader_cache_state.cfg"
        private const val EPOCH_MARKER_FILE = ".clear_epoch"
        private const val PROBE_FILE_PREFIX = ".radv_write_probe"
        private const val MAX_WALK_DEPTH = 8
    }
}
