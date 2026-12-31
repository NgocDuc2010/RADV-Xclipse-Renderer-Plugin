package com.radvxclipse.renderer.ui.home

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.expandVertically
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.shrinkVertically
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Close
import androidx.compose.material.icons.rounded.ExpandLess
import androidx.compose.material.icons.rounded.ExpandMore
import androidx.compose.material.icons.rounded.WarningAmber
import androidx.compose.material3.FilterChip
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.radvxclipse.renderer.R
import com.radvxclipse.renderer.model.DriverLogLevel
import com.radvxclipse.renderer.model.PbbMode
import com.radvxclipse.renderer.model.PluginConfig
import com.radvxclipse.renderer.ui.components.InlineNoticeBanner
import com.radvxclipse.renderer.ui.components.SegmentOption
import com.radvxclipse.renderer.ui.components.SegmentedSelectorRow
import com.radvxclipse.renderer.ui.components.SwitchSettingRow
import java.util.Locale

@Composable
internal fun AdvancedTuningSection(
    config: PluginConfig,
    expanded: Boolean,
    onExpandedChange: (Boolean) -> Unit,
    onToggleSafeRt: (Boolean) -> Unit,
    onToggleNopf: (Boolean) -> Unit,
    onTogglePace: (Boolean) -> Unit,
    onToggleMeshShaders: (Boolean) -> Unit,
    onPbbModeChange: (PbbMode) -> Unit,
    onToggleBc6h: (Boolean) -> Unit,
    onDriverLogLevelChange: (DriverLogLevel) -> Unit,
    onTogglePerfTelemetry: (Boolean) -> Unit,
    onTogglePerftestFlag: (String) -> Unit,
    onPerftestChange: (String) -> Unit,
    onToggleRadvDebugFlag: (String) -> Unit,
    onRadvDebugChange: (String) -> Unit,
    onToggleZinkDebugFlag: (String) -> Unit,
    onZinkDebugChange: (String) -> Unit
) {
    val pbbAutoLabel = stringResource(R.string.pbb_auto)
    val pbbUpstreamLabel = stringResource(R.string.pbb_upstream)
    val pbbForceLabel = stringResource(R.string.pbb_force)
    val pbbOptions = remember(pbbAutoLabel, pbbUpstreamLabel, pbbForceLabel) {
        listOf(
            SegmentOption(PbbMode.AUTO, pbbAutoLabel),
            SegmentOption(PbbMode.UPSTREAM, pbbUpstreamLabel),
            SegmentOption(PbbMode.FORCE_ON, pbbForceLabel)
        )
    }

    val logOffLabel = stringResource(R.string.log_off)
    val logBasicLabel = stringResource(R.string.log_basic)
    val logVerboseLabel = stringResource(R.string.log_verbose)
    val logOptions = remember(logOffLabel, logBasicLabel, logVerboseLabel) {
        listOf(
            SegmentOption(DriverLogLevel.OFF, logOffLabel),
            SegmentOption(DriverLogLevel.BASIC, logBasicLabel),
            SegmentOption(DriverLogLevel.VERBOSE, logVerboseLabel)
        )
    }

    val perftestQuickFlags = remember { listOf("nircache", "sam", "nosam", "dccmsaa", "nggc") }
    val radvDebugQuickFlags = remember { listOf("nocompute", "nodcc", "nofastclears", "syncshaders", "hang") }
    val zinkDebugQuickFlags = remember { listOf("validation", "sync", "compact", "rp", "spirv") }

    val hasHangFlag = remember(config.radvDebug) {
        config.radvDebug.split(",").any { it.trim().equals("hang", ignoreCase = true) }
    }

    Surface(
        shape = RoundedCornerShape(18.dp),
        color = MaterialTheme.colorScheme.surfaceContainer,
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(modifier = Modifier.fillMaxWidth()) {
            val expandedDesc = stringResource(R.string.state_expanded)
            val collapsedDesc = stringResource(R.string.state_collapsed)
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .clip(RoundedCornerShape(18.dp))
                    .clickable(role = Role.Button) { onExpandedChange(!expanded) }
                    .semantics {
                        stateDescription = if (expanded) expandedDesc else collapsedDesc
                    }
                    .heightIn(min = 56.dp)
                    .padding(horizontal = 14.dp, vertical = 12.dp),
                horizontalArrangement = Arrangement.spacedBy(12.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Column(
                    modifier = Modifier.weight(1f),
                    verticalArrangement = Arrangement.spacedBy(2.dp)
                ) {
                    Text(
                        text = stringResource(R.string.label_advanced_tuning),
                        style = MaterialTheme.typography.titleSmall,
                        color = MaterialTheme.colorScheme.onSurface
                    )
                    Text(
                        text = stringResource(R.string.label_advanced_tuning_desc),
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
                Icon(
                    imageVector = if (expanded) Icons.Rounded.ExpandLess else Icons.Rounded.ExpandMore,
                    contentDescription = null,
                    tint = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }

            AnimatedVisibility(
                visible = expanded,
                enter = fadeIn() + expandVertically(),
                exit = fadeOut() + shrinkVertically()
            ) {
                Column(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(start = 14.dp, end = 14.dp, bottom = 14.dp),
                    verticalArrangement = Arrangement.spacedBy(14.dp)
                ) {
                    HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.55f))

                    Text(
                        text = stringResource(R.string.label_adv_group_stability),
                        style = MaterialTheme.typography.labelLarge,
                        color = MaterialTheme.colorScheme.primary
                    )
                    SwitchSettingRow(
                        title = stringResource(R.string.label_safe_rt),
                        subtitle = stringResource(R.string.label_safe_rt_desc),
                        checked = config.safeRtEnabled,
                        onCheckedChange = onToggleSafeRt
                    )
                    SwitchSettingRow(
                        title = stringResource(R.string.label_nopf),
                        subtitle = stringResource(R.string.label_nopf_desc),
                        checked = config.nopfEnabled,
                        onCheckedChange = onToggleNopf
                    )
                    SwitchSettingRow(
                        title = stringResource(R.string.label_pace),
                        subtitle = stringResource(R.string.label_pace_desc),
                        checked = config.paceEnabled,
                        onCheckedChange = onTogglePace
                    )

                    HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.55f))

                    Text(
                        text = stringResource(R.string.label_adv_group_rendering),
                        style = MaterialTheme.typography.labelLarge,
                        color = MaterialTheme.colorScheme.primary
                    )
                    SwitchSettingRow(
                        title = stringResource(R.string.label_mesh_shaders),
                        subtitle = stringResource(R.string.label_mesh_shaders_desc),
                        checked = config.meshShadersEnabled,
                        onCheckedChange = onToggleMeshShaders
                    )
                    SwitchSettingRow(
                        title = stringResource(R.string.label_bc6h),
                        subtitle = stringResource(R.string.label_bc6h_desc),
                        checked = config.bc6hRgba16fEnabled,
                        onCheckedChange = onToggleBc6h
                    )
                    Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                        Text(
                            text = stringResource(R.string.label_pbb_mode),
                            style = MaterialTheme.typography.bodyMedium,
                            fontWeight = FontWeight.SemiBold,
                            color = MaterialTheme.colorScheme.onSurface
                        )
                        Text(
                            text = stringResource(R.string.label_pbb_mode_desc),
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                        SegmentedSelectorRow(
                            options = pbbOptions,
                            selected = config.pbbMode,
                            onSelect = onPbbModeChange,
                            minWidthPerSegmentDp = 124
                        )
                    }

                    HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.55f))

                    Text(
                        text = stringResource(R.string.label_adv_group_diagnostics),
                        style = MaterialTheme.typography.labelLarge,
                        color = MaterialTheme.colorScheme.primary
                    )
                    SwitchSettingRow(
                        title = stringResource(R.string.label_perf_telemetry),
                        subtitle = stringResource(R.string.label_perf_telemetry_desc),
                        checked = config.perfTelemetryEnabled,
                        onCheckedChange = onTogglePerfTelemetry
                    )
                    Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                        Text(
                            text = stringResource(R.string.label_driver_log),
                            style = MaterialTheme.typography.bodyMedium,
                            fontWeight = FontWeight.SemiBold,
                            color = MaterialTheme.colorScheme.onSurface
                        )
                        SegmentedSelectorRow(
                            options = logOptions,
                            selected = config.driverLogLevel,
                            onSelect = onDriverLogLevelChange,
                            minWidthPerSegmentDp = 96
                        )
                    }

                    FlagChipsEditor(
                        title = stringResource(R.string.label_perftest),
                        value = config.radvPerftest,
                        placeholderHint = "nircache,sam",
                        quickFlags = perftestQuickFlags,
                        onToggleFlag = onTogglePerftestFlag,
                        onValueChange = onPerftestChange
                    )

                    FlagChipsEditor(
                        title = stringResource(R.string.label_radv_debug),
                        value = config.radvDebug,
                        placeholderHint = "nodcc,nofastclears",
                        quickFlags = radvDebugQuickFlags,
                        onToggleFlag = onToggleRadvDebugFlag,
                        onValueChange = onRadvDebugChange
                    )
                    InlineNoticeBanner(
                        visible = hasHangFlag,
                        text = stringResource(R.string.warning_hang_flag),
                        icon = Icons.Rounded.WarningAmber,
                        containerColor = MaterialTheme.colorScheme.errorContainer,
                        contentColor = MaterialTheme.colorScheme.onErrorContainer
                    )

                    FlagChipsEditor(
                        title = stringResource(R.string.label_zink_debug),
                        value = config.zinkDebug,
                        placeholderHint = "validation,sync",
                        quickFlags = zinkDebugQuickFlags,
                        onToggleFlag = onToggleZinkDebugFlag,
                        onValueChange = onZinkDebugChange
                    )
                }
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun FlagChipsEditor(
    title: String,
    value: String,
    placeholderHint: String,
    quickFlags: List<String>,
    onToggleFlag: (String) -> Unit,
    onValueChange: (String) -> Unit
) {
    val activeTokens = remember(value) {
        value.split(",")
            .map { it.trim().lowercase(Locale.ROOT) }
            .filter { it.isNotEmpty() }
            .toSet()
    }
    Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
        Text(
            text = title,
            style = MaterialTheme.typography.bodyMedium,
            fontWeight = FontWeight.SemiBold,
            color = MaterialTheme.colorScheme.onSurface
        )
        FlowRow(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(6.dp),
            verticalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            quickFlags.forEach { flag ->
                FilterChip(
                    selected = flag.lowercase(Locale.ROOT) in activeTokens,
                    onClick = { onToggleFlag(flag) },
                    shape = RoundedCornerShape(10.dp),
                    modifier = Modifier.heightIn(min = 48.dp),
                    label = {
                        Text(
                            text = flag,
                            style = MaterialTheme.typography.labelSmall,
                            fontFamily = FontFamily.Monospace
                        )
                    }
                )
            }
        }
        OutlinedTextField(
            value = value,
            onValueChange = onValueChange,
            singleLine = true,
            shape = RoundedCornerShape(14.dp),
            textStyle = MaterialTheme.typography.bodySmall.copy(fontFamily = FontFamily.Monospace),
            placeholder = {
                Text(
                    text = stringResource(R.string.hint_custom_flags, placeholderHint),
                    style = MaterialTheme.typography.bodySmall.copy(fontFamily = FontFamily.Monospace),
                    color = MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.82f),
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis
                )
            },
            trailingIcon = if (value.isNotEmpty()) {
                {
                    IconButton(onClick = { onValueChange("") }) {
                        Icon(
                            imageVector = Icons.Rounded.Close,
                            contentDescription = stringResource(R.string.action_clear)
                        )
                    }
                }
            } else {
                null
            },
            modifier = Modifier.fillMaxWidth()
        )
    }
}
