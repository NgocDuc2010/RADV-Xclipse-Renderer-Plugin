package com.radvxclipse.renderer.model

import android.content.Context
import android.content.res.Resources
import androidx.compose.runtime.Immutable
import java.util.Locale

internal fun formatByteSize(bytes: Long, locale: Locale = Locale.getDefault()): String {
    val safe = bytes.coerceAtLeast(0L)
    return when {
        safe < 1024L -> "$safe B"
        safe < 10L * 1024L -> String.format(locale, "%.1f KB", safe / 1024.0)
        safe < 1024L * 1024L -> String.format(locale, "%.0f KB", safe / 1024.0)
        safe < 1024L * 1024L * 1024L -> String.format(locale, "%.1f MB", safe / (1024.0 * 1024.0))
        else -> String.format(locale, "%.2f GB", safe / (1024.0 * 1024.0 * 1024.0))
    }
}

enum class ThemeMode {
    SYSTEM,
    LIGHT,
    DARK
}

enum class AppLanguage(
    val tag: String,
    val nativeName: String,
    val codeLabel: String
) {
    VIETNAMESE("vi", "Tiếng Việt", "VI"),
    ENGLISH("en", "English", "EN"),
    SIMPLIFIED_CHINESE("zh-CN", "简体中文", "ZH");

    companion object {
        fun defaultForSystem(context: Context? = null): AppLanguage {
            val sysLocale = runCatching {
                val appLocales = context?.resources?.configuration?.locales
                if (appLocales != null && !appLocales.isEmpty) {
                    appLocales[0]
                } else {
                    val locales = Resources.getSystem().configuration.locales
                    if (!locales.isEmpty) locales[0] else null
                }
            }.getOrNull() ?: Locale.getDefault()
            val lang = sysLocale.language.lowercase(Locale.ROOT)
            return when {
                lang == "vi" -> VIETNAMESE
                lang == "zh" -> SIMPLIFIED_CHINESE
                else -> ENGLISH
            }
        }

        fun fromTag(raw: String?, context: Context? = null): AppLanguage {
            val clean = raw?.trim().orEmpty()
            if (clean.isEmpty()) return defaultForSystem(context)
            entries.firstOrNull { it.tag.equals(clean, ignoreCase = true) }?.let { return it }
            val lower = clean.lowercase(Locale.ROOT)
            return when {
                lower.startsWith("zh") -> SIMPLIFIED_CHINESE
                lower.startsWith("vi") -> VIETNAMESE
                lower.startsWith("en") -> ENGLISH
                else -> defaultForSystem(context)
            }
        }
    }
}

@Immutable
data class StatusNotice(
    val id: Long,
    val message: String
)

@Immutable
data class OpenSourceCredit(
    val name: String,
    val projectResId: Int,
    val url: String
)

@Immutable
data class UpdateReleaseInfo(
    val versionName: String,
    val currentVersion: String,
    val changelog: String,
    val downloadUrl: String,
    val releasePageUrl: String = "",
    val isPrerelease: Boolean = false,
    val publishedDate: String = "",
    val assetSizeLabel: String = ""
)

enum class ConfigIoError {
    EXPORT_OPEN,
    IMPORT_OPEN,
    IMPORT_TOO_LARGE,
    IMPORT_EMPTY,
    IMPORT_NO_KEYS
}

class ConfigIoException(val error: ConfigIoError) : RuntimeException(error.name)

internal fun normalizeVersionTag(raw: String): String {
    val trimmed = raw.trim()
    if (trimmed.isEmpty()) return ""
    return if (trimmed.startsWith("v", ignoreCase = true)) {
        "v${trimmed.drop(1)}"
    } else {
        "v$trimmed"
    }
}

internal fun normalizeGitHubRepoSlug(raw: String): String {
    return raw.trim()
        .removePrefix("https://github.com/")
        .removePrefix("http://github.com/")
        .trim('/')
}
