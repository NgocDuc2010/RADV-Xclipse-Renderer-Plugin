package com.radvxclipse.renderer.data

import com.radvxclipse.renderer.BuildConfig
import com.radvxclipse.renderer.model.UpdateReleaseInfo
import com.radvxclipse.renderer.model.formatByteSize
import com.radvxclipse.renderer.model.normalizeGitHubRepoSlug
import java.io.ByteArrayOutputStream
import java.net.HttpURLConnection
import java.net.URL
import java.util.Locale
import org.json.JSONArray
import org.json.JSONObject

sealed interface UpdateCheckResult {
    data class UpdateAvailable(val release: UpdateReleaseInfo) : UpdateCheckResult
    data class UpToDate(val currentVersion: String) : UpdateCheckResult
    data object RepoNotConfigured : UpdateCheckResult
    data class RateLimited(val httpCode: Int) : UpdateCheckResult
    data class ResponseTooLarge(val maxMb: Int) : UpdateCheckResult
    data class Error(val message: String) : UpdateCheckResult
}

private class ResponseTooLargeException(val maxMb: Int) : RuntimeException("Response too large")

class UpdateRepository {

    fun checkForUpdates(
        includePrerelease: Boolean,
        locale: Locale = Locale.getDefault()
    ): UpdateCheckResult {
        val repo = normalizeGitHubRepoSlug(BuildConfig.GITHUB_REPO)
        if (repo.isEmpty()) {
            return UpdateCheckResult.RepoNotConfigured
        }

        return runCatching {
            val candidates = mutableListOf<UpdateReleaseInfo>()
            if (!includePrerelease) {
                val (code, body, rateRemaining, retryAfter) = fetchGitHub("https://api.github.com/repos/$repo/releases/latest")
                if (code in 200..299 && body.isNotBlank()) {
                    parseReleaseObject(JSONObject(body), repo, false, locale)?.let { candidates.add(it) }
                } else if (code == 403 || code == 429) {
                    return if (isRateLimited(code, body, rateRemaining, retryAfter)) {
                        UpdateCheckResult.RateLimited(code)
                    } else {
                        UpdateCheckResult.Error("HTTP $code")
                    }
                } else if (code != 404) {
                    return UpdateCheckResult.Error("HTTP $code")
                }
            }

            if (candidates.isEmpty()) {
                val (code, body, rateRemaining, retryAfter) = fetchGitHub("https://api.github.com/repos/$repo/releases?per_page=30")
                if (code == 404) {
                    return UpdateCheckResult.UpToDate(BuildConfig.VERSION_NAME)
                }
                if (code == 403 || code == 429) {
                    return if (isRateLimited(code, body, rateRemaining, retryAfter)) {
                        UpdateCheckResult.RateLimited(code)
                    } else {
                        UpdateCheckResult.Error("HTTP $code")
                    }
                }
                if (code !in 200..299) {
                    return UpdateCheckResult.Error("HTTP $code")
                }
                val releases = JSONArray(body)
                for (i in 0 until releases.length()) {
                    val obj = releases.optJSONObject(i) ?: continue
                    parseReleaseObject(obj, repo, includePrerelease, locale)?.let { candidates.add(it) }
                }
            }

            var picked: UpdateReleaseInfo? = null
            for (cand in candidates) {
                if (picked == null || compareVersions(cand.versionName, picked.versionName) > 0) {
                    picked = cand
                }
            }

            if (picked == null) {
                return UpdateCheckResult.UpToDate(BuildConfig.VERSION_NAME)
            }
            if (compareVersions(picked.versionName, BuildConfig.VERSION_NAME) > 0) {
                UpdateCheckResult.UpdateAvailable(picked)
            } else {
                UpdateCheckResult.UpToDate(BuildConfig.VERSION_NAME)
            }
        }.getOrElse { exc ->
            if (exc is ResponseTooLargeException) {
                UpdateCheckResult.ResponseTooLarge(exc.maxMb)
            } else {
                UpdateCheckResult.Error(exc.message ?: exc.javaClass.simpleName)
            }
        }
    }

    private data class HttpResponseData(
        val code: Int,
        val body: String,
        val rateRemaining: String?,
        val retryAfter: String?
    )

    private fun isRateLimited(
        code: Int,
        body: String,
        rateRemaining: String?,
        retryAfter: String?
    ): Boolean {
        return code == 429 ||
            rateRemaining == "0" ||
            !retryAfter.isNullOrBlank() ||
            body.contains("rate limit", ignoreCase = true)
    }

    private fun JSONObject.optCleanString(key: String, fallback: String = ""): String {
        return if (isNull(key)) fallback else optString(key, fallback)
    }

    private fun fetchGitHub(urlStr: String): HttpResponseData {
        val url = URL(urlStr)
        val conn = (url.openConnection() as HttpURLConnection).apply {
            requestMethod = "GET"
            connectTimeout = 10_000
            readTimeout = 10_000
            setRequestProperty("Accept", "application/vnd.github+json")
            setRequestProperty("User-Agent", "RADV-Xclipse-Renderer/${BuildConfig.VERSION_NAME}")
        }
        return try {
            val statusCode = conn.responseCode
            val remaining = conn.getHeaderField("X-RateLimit-Remaining")
            val retryAfter = conn.getHeaderField("Retry-After")
            val stream = if (statusCode in 200..299) conn.inputStream else conn.errorStream
            val body = stream?.use { input ->
                val buf = ByteArray(4096)
                val out = ByteArrayOutputStream()
                var total = 0
                while (true) {
                    val n = input.read(buf)
                    if (n < 0) break
                    total += n
                    if (total > MAX_RESPONSE_BYTES) {
                        throw ResponseTooLargeException(MAX_RESPONSE_BYTES / (1024 * 1024))
                    }
                    out.write(buf, 0, n)
                }
                out.toString(Charsets.UTF_8.name())
            }.orEmpty()
            HttpResponseData(statusCode, body, remaining, retryAfter)
        } finally {
            conn.disconnect()
        }
    }

    private fun parseReleaseObject(
        obj: JSONObject,
        repo: String,
        includePrerelease: Boolean,
        locale: Locale
    ): UpdateReleaseInfo? {
        if (obj.optBoolean("draft", false)) return null
        val tag = obj.optCleanString("tag_name", "").trim()
        if (tag.isEmpty()) return null
        val (parsedNums, parsedPre) = parseSemVer(tag)
        if (parsedNums.isEmpty()) return null
        val isPre = obj.optBoolean("prerelease", false) || parsedPre.isNotEmpty()
        if (isPre && !includePrerelease) return null

        val notes = obj.optCleanString("body", "").trim()
            .ifBlank { obj.optCleanString("name", "").trim() }
        val fallbackPage = "https://github.com/$repo/releases"
        val rawHtmlUrl = obj.optCleanString("html_url", fallbackPage)
        val htmlUrl = if (isAllowedGitHubHttpsUrl(rawHtmlUrl)) {
            rawHtmlUrl
        } else {
            fallbackPage
        }
        val assets = obj.optJSONArray("assets")
        var apkUrl = htmlUrl
        var sizeLabel = ""
        var bestScore = -1
        if (assets != null) {
            for (j in 0 until assets.length()) {
                val asset = assets.optJSONObject(j) ?: continue
                val name = asset.optCleanString("name", "")
                if (!name.endsWith(".apk", ignoreCase = true)) continue
                val candUrl = asset.optCleanString("browser_download_url", "")
                if (!isAllowedGitHubHttpsUrl(candUrl)) continue
                val score = selectBestApkScore(name, allowDebug = BuildConfig.DEBUG)
                if (score < 0) continue
                if (score > bestScore) {
                    bestScore = score
                    apkUrl = candUrl
                    val bytes = asset.optLong("size", 0L)
                    sizeLabel = if (bytes > 0L) formatByteSize(bytes, locale) else ""
                }
            }
        }
        val published = obj.optCleanString("published_at", "").take(10)
        return UpdateReleaseInfo(
            versionName = tag,
            currentVersion = BuildConfig.VERSION_NAME,
            changelog = notes,
            downloadUrl = apkUrl,
            releasePageUrl = htmlUrl,
            isPrerelease = isPre,
            publishedDate = published,
            assetSizeLabel = sizeLabel
        )
    }

    companion object {
        private const val MAX_RESPONSE_BYTES = 2 * 1024 * 1024

        internal fun compareVersions(candidate: String, current: String): Int {
            val (cNums, cPre) = parseSemVer(candidate)
            val (curNums, curPre) = parseSemVer(current)
            val maxLen = maxOf(cNums.size, curNums.size)
            for (i in 0 until maxLen) {
                val a = cNums.getOrElse(i) { 0L }
                val b = curNums.getOrElse(i) { 0L }
                if (a != b) return a.compareTo(b)
            }
            if (cPre.isEmpty() && curPre.isNotEmpty()) return 1
            if (cPre.isNotEmpty() && curPre.isEmpty()) return -1
            if (cPre.isEmpty() && curPre.isEmpty()) return 0
            val aParts = cPre.split(".")
            val bParts = curPre.split(".")
            val n = maxOf(aParts.size, bParts.size)
            for (i in 0 until n) {
                val ap = aParts.getOrNull(i) ?: return -1
                val bp = bParts.getOrNull(i) ?: return 1
                val cmp = compareNaturalToken(ap, bp)
                if (cmp != 0) return cmp
            }
            return 0
        }

        private val CHUNK_REGEX = Regex("""(\d+|\D+)""")

        private fun compareNaturalToken(a: String, b: String): Int {
            val aChunks = CHUNK_REGEX.findAll(a).map { it.value }.toList()
            val bChunks = CHUNK_REGEX.findAll(b).map { it.value }.toList()
            val count = maxOf(aChunks.size, bChunks.size)
            for (i in 0 until count) {
                val ac = aChunks.getOrNull(i) ?: return -1
                val bc = bChunks.getOrNull(i) ?: return 1
                val ai = ac.toLongOrNull()
                val bi = bc.toLongOrNull()
                val cmp = when {
                    ai != null && bi != null -> ai.compareTo(bi)
                    else -> ac.compareTo(bc, ignoreCase = true)
                }
                if (cmp != 0) return cmp
            }
            return 0
        }

        private val ANCHORED_SEMVER_REGEX = Regex(
            """(?i)^v?(\d+(?:\.\d+)+)(?:-([0-9a-z][0-9a-z._-]*)|[._]([a-z][0-9a-z._-]*))?$"""
        )
        private val TRAILING_SEMVER_REGEX = Regex(
            """(?i)(?:^|[^0-9a-z])v(\d+\.\d+(?:\.\d+)*)(?:[-_.]?([a-z][a-z0-9._-]*))?$"""
        )
        private val CANONICAL_RELEASE_APK_REGEX = Regex(
            """^radv-xclipse-\d+(?:\.\d+)+(?:-(?:alpha|beta|rc|pre|dev|canary|nightly|snapshot)[0-9._-]*)?-arm64-v8a\.apk$"""
        )
        private val FALLBACK_SEMVER_REGEX = Regex(
            """(?i)(?:^|[^0-9])v?(\d+\.\d+(?:\.\d+)*)(?:[-_.]?(alpha|beta|rc|pre|dev|canary|nightly|snapshot)[-_.]?([a-z0-9._-]*))?"""
        )

        internal fun selectBestApkScore(name: String, allowDebug: Boolean = false): Int {
            val low = name.lowercase(Locale.ROOT)
            if (!low.endsWith(".apk")) return -1
            if ("unsigned" in low || "x86" in low || "armeabi" in low || "arm32" in low) return -1
            val isDebug = "debug" in low
            if (isDebug && !allowDebug) return -1
            return when {
                !isDebug && CANONICAL_RELEASE_APK_REGEX.matches(low) -> 5
                !isDebug && "radv-xclipse" in low && "arm64-v8a" in low -> 4
                !isDebug && ("arm64-v8a" in low || "arm64" in low) -> 3
                !isDebug && "universal" in low -> 2
                !isDebug -> 1
                else -> 0
            }
        }

        private fun isAllowedGitHubHttpsUrl(rawUrl: String): Boolean {
            if (!rawUrl.startsWith("https://", ignoreCase = true)) return false
            val parsed = runCatching { URL(rawUrl) }.getOrNull() ?: return false
            if (!parsed.userInfo.isNullOrEmpty() || parsed.port != -1) return false
            val host = parsed.host.lowercase(Locale.ROOT)
            return host == "github.com" || host.endsWith(".githubusercontent.com")
        }

        private fun parseSemVer(raw: String): Pair<List<Long>, String> {
            val clean = raw.trim().substringBefore("+")
            ANCHORED_SEMVER_REGEX.matchEntire(clean)?.let { m ->
                val nums = m.groupValues[1].split(".").mapNotNull { it.toLongOrNull() }
                val pre = m.groupValues[2].ifEmpty { m.groupValues[3] }
                return nums to pre
            }
            TRAILING_SEMVER_REGEX.find(clean)?.let { m ->
                val nums = m.groupValues[1].split(".").mapNotNull { it.toLongOrNull() }
                return nums to m.groupValues[2]
            }
            val match = FALLBACK_SEMVER_REGEX.find(clean) ?: return emptyList<Long>() to ""
            val nums = match.groupValues[1].split(".").mapNotNull { it.toLongOrNull() }
            val preKeyword = match.groupValues[2]
            val preRest = match.groupValues[3]
            val pre = if (preKeyword.isNotEmpty()) {
                if (preRest.isNotEmpty()) "$preKeyword.$preRest" else preKeyword
            } else {
                ""
            }
            return nums to pre
        }
    }
}
