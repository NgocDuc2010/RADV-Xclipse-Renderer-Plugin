package com.radvxclipse.renderer.ui.settings

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.ContentCopy
import androidx.compose.material.icons.rounded.FileDownload
import androidx.compose.material.icons.rounded.FileUpload
import androidx.compose.material.icons.rounded.RestartAlt
import androidx.compose.material.icons.rounded.Sync
import androidx.compose.material.icons.rounded.WarningAmber
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.radvxclipse.renderer.R
import com.radvxclipse.renderer.model.SyncStatus
import com.radvxclipse.renderer.ui.components.AdaptiveButtonPair
import com.radvxclipse.renderer.ui.components.AdaptiveButtonStyle
import com.radvxclipse.renderer.ui.components.ExpressiveSectionCard
import com.radvxclipse.renderer.ui.components.InlineNoticeBanner
import com.radvxclipse.renderer.ui.components.SwitchSettingRow

@Composable
internal fun SyncDiagnosticsSectionCard(
    syncStatus: SyncStatus,
    isProbing: Boolean,
    showResetDialog: Boolean,
    onShowResetDialogChange: (Boolean) -> Unit,
    onToggleAutoSync: (Boolean) -> Unit,
    onSyncNow: () -> Unit,
    onCopyReport: () -> Unit,
    onImportClick: () -> Unit,
    onExportClick: () -> Unit,
    onResetDefaults: () -> Unit,
    modifier: Modifier = Modifier
) {
    val statusText = when {
        syncStatus.error != null -> stringResource(R.string.label_cfg_error, syncStatus.error)
        syncStatus.isSyncing -> stringResource(R.string.status_sync_syncing)
        syncStatus.hasPendingChanges -> stringResource(R.string.status_sync_pending)
        syncStatus.lastSavedTime != null && syncStatus.autoSyncEnabled ->
            stringResource(R.string.status_sync_auto_at, syncStatus.lastSavedTime)
        syncStatus.lastSavedTime != null ->
            stringResource(R.string.label_cfg_saved_at, syncStatus.lastSavedTime)
        else -> stringResource(R.string.label_cfg_not_saved)
    }

    ExpressiveSectionCard(
        icon = Icons.Rounded.Sync,
        title = stringResource(R.string.settings_sync_diag),
        modifier = modifier
    ) {
        SwitchSettingRow(
            title = stringResource(R.string.label_auto_sync),
            subtitle = stringResource(R.string.label_auto_sync_desc),
            checked = syncStatus.autoSyncEnabled,
            onCheckedChange = onToggleAutoSync
        )

        Surface(
            shape = RoundedCornerShape(16.dp),
            color = MaterialTheme.colorScheme.surfaceContainer,
            modifier = Modifier.fillMaxWidth()
        ) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(14.dp),
                verticalArrangement = Arrangement.spacedBy(4.dp)
            ) {
                Text(
                    text = statusText,
                    style = MaterialTheme.typography.bodySmall,
                    fontWeight = FontWeight.SemiBold,
                    color = when {
                        syncStatus.error != null -> MaterialTheme.colorScheme.error
                        syncStatus.hasPendingChanges -> MaterialTheme.colorScheme.primary
                        else -> MaterialTheme.colorScheme.onSurface
                    }
                )
                if (syncStatus.filePath.isNotBlank()) {
                    Text(
                        text = syncStatus.filePath,
                        style = MaterialTheme.typography.bodySmall.copy(fontFamily = FontFamily.Monospace),
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
            }
        }

        InlineNoticeBanner(
            visible = syncStatus.usingPrivateFallback,
            text = stringResource(R.string.warning_private_cfg_path),
            icon = Icons.Rounded.WarningAmber,
            containerColor = MaterialTheme.colorScheme.errorContainer,
            contentColor = MaterialTheme.colorScheme.onErrorContainer
        )

        AdaptiveButtonPair(
            leftLabel = stringResource(R.string.action_sync_now),
            leftIcon = Icons.Rounded.Sync,
            onLeftClick = onSyncNow,
            leftEnabled = !syncStatus.isSyncing,
            rightLabel = stringResource(R.string.action_copy_report),
            rightIcon = Icons.Rounded.ContentCopy,
            onRightClick = onCopyReport,
            leftStyle = AdaptiveButtonStyle.FILLED,
            rightStyle = AdaptiveButtonStyle.OUTLINED
        )

        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.5f))

        Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                Text(
                    text = stringResource(R.string.label_import_export),
                    style = MaterialTheme.typography.bodyMedium,
                    fontWeight = FontWeight.SemiBold,
                    color = MaterialTheme.colorScheme.onSurface
                )
                Text(
                    text = stringResource(R.string.label_import_export_desc),
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }
            AdaptiveButtonPair(
                leftLabel = stringResource(R.string.action_import_config),
                leftIcon = Icons.Rounded.FileDownload,
                onLeftClick = onImportClick,
                rightLabel = stringResource(R.string.action_export_config),
                rightIcon = Icons.Rounded.FileUpload,
                onRightClick = onExportClick,
                leftStyle = AdaptiveButtonStyle.TONAL,
                rightStyle = AdaptiveButtonStyle.TONAL
            )
        }

        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.5f))

        Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                Text(
                    text = stringResource(R.string.label_reset_defaults_title),
                    style = MaterialTheme.typography.bodyMedium,
                    fontWeight = FontWeight.SemiBold,
                    color = MaterialTheme.colorScheme.onSurface
                )
                Text(
                    text = stringResource(R.string.label_reset_defaults_desc),
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }
            OutlinedButton(
                onClick = { onShowResetDialogChange(true) },
                enabled = !isProbing,
                shape = RoundedCornerShape(16.dp),
                modifier = Modifier
                    .fillMaxWidth()
                    .heightIn(min = 48.dp)
            ) {
                Icon(
                    imageVector = Icons.Rounded.RestartAlt,
                    contentDescription = null,
                    modifier = Modifier.size(18.dp)
                )
                Spacer(modifier = Modifier.width(8.dp))
                Text(
                    text = stringResource(R.string.action_reset_defaults),
                    maxLines = 2,
                    overflow = TextOverflow.Ellipsis
                )
            }
        }
    }

    if (showResetDialog) {
        AlertDialog(
            onDismissRequest = { onShowResetDialogChange(false) },
            title = { Text(text = stringResource(R.string.dialog_reset_defaults_title)) },
            text = { Text(text = stringResource(R.string.dialog_reset_defaults_body)) },
            confirmButton = {
                TextButton(
                    onClick = {
                        onShowResetDialogChange(false)
                        onResetDefaults()
                    },
                    modifier = Modifier.heightIn(min = 48.dp)
                ) {
                    Text(
                        text = stringResource(R.string.action_confirm_reset),
                        color = MaterialTheme.colorScheme.error
                    )
                }
            },
            dismissButton = {
                TextButton(
                    onClick = { onShowResetDialogChange(false) },
                    modifier = Modifier.heightIn(min = 48.dp)
                ) {
                    Text(text = stringResource(R.string.action_cancel))
                }
            }
        )
    }
}
