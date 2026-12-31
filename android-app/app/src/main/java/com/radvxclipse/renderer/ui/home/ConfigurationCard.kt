package com.radvxclipse.renderer.ui.home

import androidx.compose.animation.animateColorAsState
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.IntrinsicSize
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.AutoFixHigh
import androidx.compose.material.icons.rounded.Bolt
import androidx.compose.material.icons.rounded.Shield
import androidx.compose.material.icons.rounded.Speed
import androidx.compose.material.icons.rounded.Tune
import androidx.compose.material.icons.rounded.WbSunny
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.FilterChip
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.radvxclipse.renderer.R
import com.radvxclipse.renderer.model.BackendMode
import com.radvxclipse.renderer.model.DriverLogLevel
import com.radvxclipse.renderer.model.GlVersionOverride
import com.radvxclipse.renderer.model.HardwareReport
import com.radvxclipse.renderer.model.MinecraftProfile
import com.radvxclipse.renderer.model.PbbMode
import com.radvxclipse.renderer.model.PluginConfig
import com.radvxclipse.renderer.model.PresentMode
import com.radvxclipse.renderer.model.VrsMode
import com.radvxclipse.renderer.ui.components.ExpressiveSectionCard
import com.radvxclipse.renderer.ui.components.InlineNoticeBanner
import com.radvxclipse.renderer.ui.components.SegmentOption
import com.radvxclipse.renderer.ui.components.SegmentedSelectorRow
import kotlin.math.roundToInt

@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun ConfigurationCard(
    hardware: HardwareReport,
    config: PluginConfig,
    isProbing: Boolean,
    advancedExpanded: Boolean,
    onAdvancedExpandedChange: (Boolean) -> Unit,
    onApplyRecommended: (String) -> Unit,
    onApplyProfile: (MinecraftProfile, String) -> Unit,
    onBackendModeChange: (BackendMode) -> Unit,
    onPresentModeChange: (PresentMode) -> Unit,
    onGlVersionChange: (GlVersionOverride) -> Unit,
    onVrsModeChange: (VrsMode) -> Unit,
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
    onZinkDebugChange: (String) -> Unit,
    modifier: Modifier = Modifier
) {
    val targetName = if (hardware.detectedModel.isXclipse) {
        hardware.detectedModel.displayName
    } else {
        stringResource(R.string.gpu_generic_device)
    }
    val detectingLabel = stringResource(R.string.msg_detecting_gpu)

    val profileConfigs = remember(
        hardware.detectedModel,
        config.shaderCacheEnabled,
        config.backendMode
    ) {
        val seed = PluginConfig(
            shaderCacheEnabled = config.shaderCacheEnabled,
            backendMode = config.backendMode
        )
        MinecraftProfile.entries.associateWith { profile ->
            hardware.detectedModel.minecraftProfileConfig(profile, seed)
        }
    }
    val recommendedCfg = profileConfigs.getValue(MinecraftProfile.RECOMMENDED)
    val meshShortLabel = stringResource(R.string.flag_short_mesh)
    val safeRtShortLabel = stringResource(R.string.flag_short_safe_rt)
    val tuningFlags = buildList {
        if (recommendedCfg.nopfEnabled) add("NOPF")
        if (recommendedCfg.meshShadersEnabled) add(meshShortLabel)
        if (recommendedCfg.paceEnabled) add("PACE")
        if (recommendedCfg.safeRtEnabled) add(safeRtShortLabel)
        if (recommendedCfg.radvPerftest.isNotBlank()) add(recommendedCfg.radvPerftest)
    }.joinToString(" • ").ifBlank { stringResource(R.string.gpu_tuning_default) }

    val backendAutoLabel = stringResource(R.string.backend_auto)
    val backendVulkanLabel = stringResource(R.string.backend_vulkan)
    val backendZinkLabel = stringResource(R.string.backend_zink)
    val backendOptions = remember(backendAutoLabel, backendVulkanLabel, backendZinkLabel) {
        listOf(
            SegmentOption(BackendMode.AUTO, backendAutoLabel),
            SegmentOption(BackendMode.NATIVE_VULKAN, backendVulkanLabel),
            SegmentOption(BackendMode.KOPPER_ZINK, backendZinkLabel)
        )
    }

    val presentMailboxLabel = stringResource(R.string.present_mailbox)
    val presentFifoLabel = stringResource(R.string.present_fifo)
    val presentImmediateLabel = stringResource(R.string.present_immediate)
    val presentRelaxedLabel = stringResource(R.string.present_relaxed)
    val presentOptions = remember(presentMailboxLabel, presentFifoLabel, presentImmediateLabel, presentRelaxedLabel) {
        listOf(
            SegmentOption(PresentMode.MAILBOX, presentMailboxLabel),
            SegmentOption(PresentMode.FIFO, presentFifoLabel),
            SegmentOption(PresentMode.IMMEDIATE, presentImmediateLabel),
            SegmentOption(PresentMode.RELAXED, presentRelaxedLabel)
        )
    }

    val vrsOffLabel = stringResource(R.string.vrs_off)
    val vrs2x1Label = stringResource(R.string.vrs_2x1)
    val vrs2x2Label = stringResource(R.string.vrs_2x2)
    val vrsOptions = remember(vrsOffLabel, vrs2x1Label, vrs2x2Label) {
        listOf(
            SegmentOption(VrsMode.OFF, vrsOffLabel),
            SegmentOption(VrsMode.VRS_2X1, vrs2x1Label),
            SegmentOption(VrsMode.VRS_2X2, vrs2x2Label)
        )
    }

    ExpressiveSectionCard(
        icon = Icons.Rounded.Tune,
        title = stringResource(R.string.section_configuration),
        modifier = modifier
    ) {
        FilledTonalButton(
            onClick = { onApplyRecommended(targetName) },
            enabled = !isProbing,
            modifier = Modifier
                .fillMaxWidth()
                .heightIn(min = 48.dp),
            shape = RoundedCornerShape(16.dp),
            contentPadding = PaddingValues(horizontal = 14.dp, vertical = 10.dp)
        ) {
            Icon(
                imageVector = Icons.Rounded.AutoFixHigh,
                contentDescription = null,
                modifier = Modifier.size(18.dp)
            )
            Spacer(modifier = Modifier.width(8.dp))
            Text(
                text = if (isProbing) detectingLabel else stringResource(R.string.action_apply_recommended, targetName),
                maxLines = 2,
                overflow = TextOverflow.Ellipsis
            )
        }

        if (hardware.detectedModel.isXclipse) {
            Text(
                text = stringResource(
                    R.string.gpu_tuning_summary_format,
                    hardware.detectedModel.displayName,
                    (recommendedCfg.fsrScale * 100f).roundToInt(),
                    tuningFlags
                ),
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                modifier = Modifier.padding(horizontal = 4.dp)
            )
        }

        // Quick Minecraft Profiles (2x2 grid on phones, 4-up on wide cards)
        Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text(
                text = stringResource(R.string.label_mc_profiles),
                style = MaterialTheme.typography.labelLarge,
                color = MaterialTheme.colorScheme.onSurface
            )
            val recLabel = stringResource(R.string.profile_recommended)
            val maxFpsLabel = stringResource(R.string.profile_max_fps)
            val irisLabel = stringResource(R.string.profile_iris)
            val safeLabel = stringResource(R.string.profile_safe)
            val entries = remember(recLabel, maxFpsLabel, irisLabel, safeLabel) {
                listOf(
                    Triple(MinecraftProfile.RECOMMENDED, recLabel, Icons.Rounded.AutoFixHigh),
                    Triple(MinecraftProfile.MAX_FPS, maxFpsLabel, Icons.Rounded.Bolt),
                    Triple(MinecraftProfile.IRIS_SHADERS, irisLabel, Icons.Rounded.WbSunny),
                    Triple(MinecraftProfile.SAFE_MODE, safeLabel, Icons.Rounded.Shield)
                )
            }
            val fontScale = LocalDensity.current.fontScale
            BoxWithConstraints(modifier = Modifier.fillMaxWidth()) {
                val twoCols = maxWidth < 540.dp || fontScale > 1.15f
                if (twoCols) {
                    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        for (row in entries.chunked(2)) {
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .height(IntrinsicSize.Min),
                                horizontalArrangement = Arrangement.spacedBy(8.dp)
                            ) {
                                for ((profile, label, icon) in row) {
                                    val isSelected = !isProbing && config.matchesProfile(profileConfigs.getValue(profile))
                                    ProfileTileButton(
                                        label = label,
                                        icon = icon,
                                        selected = isSelected,
                                        enabled = !isProbing,
                                        onClick = { onApplyProfile(profile, label) },
                                        modifier = Modifier
                                            .weight(1f)
                                            .fillMaxHeight()
                                    )
                                }
                            }
                        }
                    }
                } else {
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .height(IntrinsicSize.Min),
                        horizontalArrangement = Arrangement.spacedBy(8.dp)
                    ) {
                        for ((profile, label, icon) in entries) {
                            val isSelected = !isProbing && config.matchesProfile(profileConfigs.getValue(profile))
                            ProfileTileButton(
                                label = label,
                                icon = icon,
                                selected = isSelected,
                                enabled = !isProbing,
                                onClick = { onApplyProfile(profile, label) },
                                modifier = Modifier
                                    .weight(1f)
                                    .fillMaxHeight()
                            )
                        }
                    }
                }
            }
        }

        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.55f))

        Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text(
                text = stringResource(R.string.label_backend_mode),
                style = MaterialTheme.typography.labelLarge,
                color = MaterialTheme.colorScheme.onSurface
            )
            SegmentedSelectorRow(
                options = backendOptions,
                selected = config.backendMode,
                onSelect = onBackendModeChange,
                minWidthPerSegmentDp = 124
            )
        }

        Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text(
                text = stringResource(R.string.label_present_mode),
                style = MaterialTheme.typography.labelLarge,
                color = MaterialTheme.colorScheme.onSurface
            )
            SegmentedSelectorRow(
                options = presentOptions,
                selected = config.presentMode,
                onSelect = onPresentModeChange,
                minWidthPerSegmentDp = 110
            )
        }

        Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text(
                text = stringResource(R.string.label_gl_version),
                style = MaterialTheme.typography.labelLarge,
                color = MaterialTheme.colorScheme.onSurface
            )
            FlowRow(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalArrangement = Arrangement.spacedBy(4.dp)
            ) {
                GlVersionOverride.entries.forEach { glVer ->
                    val label = if (glVer == GlVersionOverride.AUTO) {
                        stringResource(R.string.gl_auto)
                    } else {
                        "OpenGL ${glVer.glValue}"
                    }
                    FilterChip(
                        selected = config.glVersionOverride == glVer,
                        onClick = { onGlVersionChange(glVer) },
                        shape = RoundedCornerShape(12.dp),
                        modifier = Modifier.heightIn(min = 48.dp),
                        label = {
                            Text(
                                text = label,
                                style = MaterialTheme.typography.labelMedium,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis
                            )
                        }
                    )
                }
            }
        }

        Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
            Text(
                text = stringResource(R.string.label_vrs_mode),
                style = MaterialTheme.typography.labelLarge,
                color = MaterialTheme.colorScheme.onSurface
            )
            Text(
                text = stringResource(R.string.label_vrs_mode_desc),
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
            SegmentedSelectorRow(
                options = vrsOptions,
                selected = config.vrsMode,
                onSelect = onVrsModeChange,
                minWidthPerSegmentDp = 78
            )
            InlineNoticeBanner(
                visible = config.vrsMode == VrsMode.VRS_2X2,
                text = stringResource(R.string.warning_vrs_2x2),
                icon = Icons.Rounded.Speed,
                containerColor = MaterialTheme.colorScheme.tertiaryContainer,
                contentColor = MaterialTheme.colorScheme.onTertiaryContainer
            )
        }

        AdvancedTuningSection(
            config = config,
            expanded = advancedExpanded,
            onExpandedChange = onAdvancedExpandedChange,
            onToggleSafeRt = onToggleSafeRt,
            onToggleNopf = onToggleNopf,
            onTogglePace = onTogglePace,
            onToggleMeshShaders = onToggleMeshShaders,
            onPbbModeChange = onPbbModeChange,
            onToggleBc6h = onToggleBc6h,
            onDriverLogLevelChange = onDriverLogLevelChange,
            onTogglePerfTelemetry = onTogglePerfTelemetry,
            onTogglePerftestFlag = onTogglePerftestFlag,
            onPerftestChange = onPerftestChange,
            onToggleRadvDebugFlag = onToggleRadvDebugFlag,
            onRadvDebugChange = onRadvDebugChange,
            onToggleZinkDebugFlag = onToggleZinkDebugFlag,
            onZinkDebugChange = onZinkDebugChange
        )
    }
}

@Composable
private fun ProfileTileButton(
    label: String,
    icon: ImageVector,
    selected: Boolean,
    enabled: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier
) {
    val bg by animateColorAsState(
        targetValue = if (selected) {
            MaterialTheme.colorScheme.primaryContainer
        } else {
            MaterialTheme.colorScheme.surfaceContainer
        },
        label = "profileTileBg"
    )
    val fg by animateColorAsState(
        targetValue = if (selected) {
            MaterialTheme.colorScheme.onPrimaryContainer
        } else {
            MaterialTheme.colorScheme.onSurface
        },
        label = "profileTileFg"
    )
    val effectiveFg = if (enabled) fg else fg.copy(alpha = 0.38f)
    Surface(
        onClick = onClick,
        enabled = enabled,
        shape = RoundedCornerShape(14.dp),
        color = bg,
        border = BorderStroke(
            width = if (selected) 1.5.dp else 1.dp,
            color = if (selected) {
                MaterialTheme.colorScheme.primary
            } else {
                MaterialTheme.colorScheme.outlineVariant
            }
        ),
        modifier = modifier
            .heightIn(min = 48.dp)
            .semantics {
                this.role = Role.RadioButton
                this.selected = selected
            }
    ) {
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 10.dp, vertical = 10.dp),
            contentAlignment = Alignment.Center
        ) {
            Row(
                horizontalArrangement = Arrangement.spacedBy(6.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Icon(
                    imageVector = icon,
                    contentDescription = null,
                    tint = effectiveFg,
                    modifier = Modifier.size(16.dp)
                )
                Text(
                    text = label,
                    style = MaterialTheme.typography.labelMedium,
                    fontWeight = if (selected) FontWeight.Bold else FontWeight.Medium,
                    color = effectiveFg,
                    maxLines = 2,
                    overflow = TextOverflow.Ellipsis
                )
            }
        }
    }
}
