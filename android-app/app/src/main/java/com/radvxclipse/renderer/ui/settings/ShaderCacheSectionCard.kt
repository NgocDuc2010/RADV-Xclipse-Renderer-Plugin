package com.radvxclipse.renderer.ui.settings

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.DeleteSweep
import androidx.compose.material.icons.rounded.Refresh
import androidx.compose.material.icons.rounded.Storage
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.pluralStringResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.radvxclipse.renderer.R
import com.radvxclipse.renderer.model.AppLanguage
import com.radvxclipse.renderer.model.ShaderCacheInfo
import com.radvxclipse.renderer.model.formatByteSize
import com.radvxclipse.renderer.ui.components.ExpressiveSectionCard
import com.radvxclipse.renderer.ui.components.StatusPill
import com.radvxclipse.renderer.ui.components.SwitchSettingRow
import java.util.Locale

@Composable
internal fun ShaderCacheSectionCard(
    shaderCache: ShaderCacheInfo,
    shaderCacheEnabled: Boolean,
    appLanguage: AppLanguage,
    showClearDialog: Boolean,
    onShowClearDialogChange: (Boolean) -> Unit,
    onToggleShaderCache: (Boolean) -> Unit,
    onRefreshShaderCache: () -> Unit,
    onClearShaderCache: () -> Unit,
    modifier: Modifier = Modifier
) {
    val locale = remember(appLanguage) { Locale.forLanguageTag(appLanguage.tag) }
    val usedLabel = remember(shaderCache.totalSizeBytes, locale) {
        formatByteSize(shaderCache.totalSizeBytes, locale)
    }
    val limitLabel = remember(shaderCache.limitBytes, locale) {
        formatByteSize(shaderCache.limitBytes, locale)
    }
    val fraction = if (shaderCache.limitBytes > 0L) {
        (shaderCache.totalSizeBytes.toFloat() / shaderCache.limitBytes.toFloat()).coerceIn(0f, 1f)
    } else {
        0f
    }
    val refreshingDesc = stringResource(R.string.msg_refreshing)

    ExpressiveSectionCard(
        icon = Icons.Rounded.Storage,
        title = stringResource(R.string.label_shader_cache_mgr),
        modifier = modifier
    ) {
        SwitchSettingRow(
            title = stringResource(R.string.label_shader_cache),
            subtitle = stringResource(R.string.label_shader_cache_desc),
            checked = shaderCacheEnabled,
            onCheckedChange = onToggleShaderCache
        )

        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.5f))

        Surface(
            shape = RoundedCornerShape(16.dp),
            color = MaterialTheme.colorScheme.surfaceContainer,
            modifier = Modifier.fillMaxWidth()
        ) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(14.dp),
                verticalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                val fontScale = LocalDensity.current.fontScale
                BoxWithConstraints(modifier = Modifier.fillMaxWidth()) {
                    val stackHeader = fontScale >= 1.25f || maxWidth < 280.dp
                    if (stackHeader) {
                        Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                            Text(
                                text = stringResource(R.string.label_shader_cache_storage),
                                style = MaterialTheme.typography.bodyMedium,
                                fontWeight = FontWeight.SemiBold,
                                color = MaterialTheme.colorScheme.onSurface
                            )
                            StatusPill(
                                text = stringResource(R.string.label_shader_cache_usage, usedLabel, limitLabel),
                                containerColor = MaterialTheme.colorScheme.secondaryContainer,
                                contentColor = MaterialTheme.colorScheme.onSecondaryContainer
                            )
                        }
                    } else {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(8.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Text(
                                text = stringResource(R.string.label_shader_cache_storage),
                                style = MaterialTheme.typography.bodyMedium,
                                fontWeight = FontWeight.SemiBold,
                                color = MaterialTheme.colorScheme.onSurface,
                                maxLines = 2,
                                overflow = TextOverflow.Ellipsis,
                                modifier = Modifier.weight(1f)
                            )
                            StatusPill(
                                text = stringResource(R.string.label_shader_cache_usage, usedLabel, limitLabel),
                                containerColor = MaterialTheme.colorScheme.secondaryContainer,
                                contentColor = MaterialTheme.colorScheme.onSecondaryContainer
                            )
                        }
                    }
                }

                LinearProgressIndicator(
                    progress = { fraction },
                    modifier = Modifier
                        .fillMaxWidth()
                        .height(8.dp)
                        .clip(RoundedCornerShape(4.dp)),
                    color = if (fraction >= 0.85f) {
                        MaterialTheme.colorScheme.error
                    } else {
                        MaterialTheme.colorScheme.primary
                    },
                    trackColor = MaterialTheme.colorScheme.surfaceContainerHighest
                )

                Text(
                    text = pluralStringResource(
                        R.plurals.label_shader_cache_total_files,
                        shaderCache.totalFileCount,
                        shaderCache.totalFileCount
                    ),
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )

                Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                    Text(
                        text = stringResource(R.string.label_shader_cache_dir),
                        style = MaterialTheme.typography.labelMedium,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                    val hasActiveDir = shaderCache.activeCacheDir.isNotBlank()
                    Text(
                        text = if (hasActiveDir) {
                            shaderCache.activeCacheDir
                        } else {
                            stringResource(R.string.label_shader_cache_dir_pending)
                        },
                        style = if (hasActiveDir) {
                            MaterialTheme.typography.bodySmall.copy(fontFamily = FontFamily.Monospace)
                        } else {
                            MaterialTheme.typography.bodySmall
                        },
                        color = if (hasActiveDir) {
                            MaterialTheme.colorScheme.onSurface
                        } else {
                            MaterialTheme.colorScheme.onSurfaceVariant
                        }
                    )
                }

                if (!shaderCache.isDirectlyAccessible) {
                    Text(
                        text = stringResource(R.string.label_shader_cache_private_note),
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }

                if (shaderCache.pendingDeferredClear) {
                    Text(
                        text = stringResource(R.string.label_shader_cache_clear_scheduled),
                        style = MaterialTheme.typography.bodySmall,
                        fontWeight = FontWeight.Medium,
                        color = MaterialTheme.colorScheme.primary
                    )
                }
            }
        }

        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(10.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            IconButton(
                onClick = onRefreshShaderCache,
                enabled = !shaderCache.isScanning && !shaderCache.isClearing,
                modifier = Modifier.size(48.dp)
            ) {
                if (shaderCache.isScanning) {
                    CircularProgressIndicator(
                        modifier = Modifier
                            .size(20.dp)
                            .semantics { contentDescription = refreshingDesc },
                        strokeWidth = 2.dp
                    )
                } else {
                    Icon(
                        imageVector = Icons.Rounded.Refresh,
                        contentDescription = stringResource(R.string.action_refresh_shader_cache)
                    )
                }
            }

            FilledTonalButton(
                onClick = { onShowClearDialogChange(true) },
                enabled = !shaderCache.isClearing && !shaderCache.isScanning,
                colors = ButtonDefaults.filledTonalButtonColors(
                    containerColor = MaterialTheme.colorScheme.errorContainer,
                    contentColor = MaterialTheme.colorScheme.onErrorContainer
                ),
                shape = RoundedCornerShape(16.dp),
                contentPadding = PaddingValues(horizontal = 14.dp, vertical = 10.dp),
                modifier = Modifier
                    .weight(1f)
                    .heightIn(min = 48.dp)
            ) {
                if (shaderCache.isClearing) {
                    CircularProgressIndicator(
                        modifier = Modifier.size(18.dp),
                        strokeWidth = 2.dp,
                        color = LocalContentColor.current
                    )
                    Spacer(modifier = Modifier.width(8.dp))
                    Text(
                        text = stringResource(R.string.action_clearing_shader_cache),
                        maxLines = 2,
                        overflow = TextOverflow.Ellipsis
                    )
                } else {
                    Icon(
                        imageVector = Icons.Rounded.DeleteSweep,
                        contentDescription = null,
                        modifier = Modifier.size(18.dp)
                    )
                    Spacer(modifier = Modifier.width(8.dp))
                    Text(
                        text = stringResource(R.string.action_clear_shader_cache),
                        maxLines = 2,
                        overflow = TextOverflow.Ellipsis
                    )
                }
            }
        }
    }

    if (showClearDialog) {
        AlertDialog(
            onDismissRequest = { onShowClearDialogChange(false) },
            title = { Text(text = stringResource(R.string.dialog_clear_cache_title)) },
            text = { Text(text = stringResource(R.string.dialog_clear_cache_body)) },
            confirmButton = {
                TextButton(
                    onClick = {
                        onShowClearDialogChange(false)
                        onClearShaderCache()
                    },
                    modifier = Modifier.heightIn(min = 48.dp)
                ) {
                    Text(
                        text = stringResource(R.string.action_confirm_clear),
                        color = MaterialTheme.colorScheme.error
                    )
                }
            },
            dismissButton = {
                TextButton(
                    onClick = { onShowClearDialogChange(false) },
                    modifier = Modifier.heightIn(min = 48.dp)
                ) {
                    Text(text = stringResource(R.string.action_cancel))
                }
            }
        )
    }
}
