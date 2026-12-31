package com.radvxclipse.renderer.data

internal object ConfigFlagUtils {
    const val MAX_FLAG_LENGTH = 128

    private fun sanitize(raw: String, maxLength: Int): String {
        val sb = StringBuilder(raw.length.coerceAtMost(maxLength))
        for (ch in raw) {
            if (ch.code < 0x20 || ch.code == 0x7f || ch == '#' || ch == ';' || ch == '"' || ch == '\'') {
                continue
            }
            sb.append(ch)
            if (sb.length >= maxLength) break
        }
        return sb.toString()
    }

    fun sanitizeFlagDraft(raw: String): String = sanitize(raw, MAX_FLAG_LENGTH)

    fun sanitizeFlagText(raw: String): String = sanitizeFlagDraft(raw).trim()

    fun sanitizePathText(raw: String, maxLength: Int = 512): String = sanitize(raw, maxLength).trim()

    fun migrateLegacyPerftest(raw: String, allowNirCacheFallback: Boolean = true): String {
        val trimmed = sanitizeFlagText(raw)
        if (trimmed.isEmpty()) return ""
        val tokens = trimmed.split(",")
            .map { it.trim() }
            .filter { it.isNotEmpty() }
        var sawObsolete = false
        val kept = mutableListOf<String>()
        for (tok in tokens) {
            if (tok.equals("gpl", ignoreCase = true) ||
                tok.equals("bolist", ignoreCase = true) ||
                tok.equals("transfer_queue", ignoreCase = true)
            ) {
                sawObsolete = true
            } else {
                val isSam = tok.equals("sam", ignoreCase = true)
                val isNosam = tok.equals("nosam", ignoreCase = true)
                kept.removeAll { existing ->
                    existing.equals(tok, ignoreCase = true) ||
                        (isSam && existing.equals("nosam", ignoreCase = true)) ||
                        (isNosam && existing.equals("sam", ignoreCase = true))
                }
                kept.add(tok)
            }
        }
        return if (kept.isEmpty() && sawObsolete && allowNirCacheFallback) {
            "nircache"
        } else {
            kept.joinToString(",")
        }
    }

    fun toggleCommaFlag(raw: String, flag: String): String {
        val sanitized = sanitizeFlagText(raw)
        val tokens = mutableListOf<String>()
        for (rawTok in sanitized.split(",")) {
            val tok = rawTok.trim()
            if (tok.isNotEmpty() && tokens.none { it.equals(tok, ignoreCase = true) }) {
                tokens.add(tok)
            }
        }
        val idx = tokens.indexOfFirst { it.equals(flag, ignoreCase = true) }
        if (idx >= 0) {
            tokens.removeAll { it.equals(flag, ignoreCase = true) }
        } else {
            if (flag.equals("sam", ignoreCase = true)) {
                tokens.removeAll { it.equals("nosam", ignoreCase = true) }
            } else if (flag.equals("nosam", ignoreCase = true)) {
                tokens.removeAll { it.equals("sam", ignoreCase = true) }
            }
            val currentJoined = tokens.joinToString(",")
            val projectedLen = if (currentJoined.isEmpty()) flag.length else currentJoined.length + 1 + flag.length
            if (projectedLen <= MAX_FLAG_LENGTH) {
                tokens.add(flag)
            }
        }
        return sanitizeFlagText(tokens.joinToString(","))
    }
}
