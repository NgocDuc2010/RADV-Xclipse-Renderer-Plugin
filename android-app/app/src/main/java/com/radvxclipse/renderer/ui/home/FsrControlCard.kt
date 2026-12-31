package com.radvxclipse.renderer.ui.home

import android.os.Build
import android.view.WindowManager
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.expandVertically
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.shrinkVertically
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.AutoAwesome
import androidx.compose.material.icons.rounded.HighQuality
import androidx.compose.material.icons.rounded.Info
import androidx.compose.material.icons.rounded.WarningAmber
import androidx.compose.material3.FilterChip
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalWindowInfo
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.radvxclipse.renderer.R
import com.radvxclipse.renderer.model.BackendMode
import com.radvxclipse.renderer.model.FsrPreset
import com.radvxclipse.renderer.model.HardwareReport
import com.radvxclipse.renderer.model.PluginConfig
import com.radvxclipse.renderer.ui.components.ExpressiveSectionCard
import com.radvxclipse.renderer.ui.components.InlineNoticeBanner
import com.radvxclipse.renderer.ui.components.SwitchSettingRow
import java.util.Locale
import kotlin.math.floor
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun FsrControlCard(
    hardware: HardwareReport,
    config: PluginConfig,
    isProbing: Boolean,
    onToggleFsr: (Boolean) -> Unit,
    onSelectPreset: (FsrPreset) -> Unit,
    onCustomScaleChange: (Float) -> Unit,
    onSharpnessChange: (Float) -> Unit,
    onToggleFp16: (Boolean) -> Unit,
    modifier: Modifier = Modifier
) {
    val context = LocalContext.current
    val containerSize = LocalWindowInfo.current.containerSize
    val (dispW, dispH) = remember(context, containerSize) {
        val realBounds = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            runCatching {
                context.getSystemService(WindowManager::class.java)?.maximumWindowMetrics?.bounds
            }.getOrNull()
        } else {
            null
        }
        val rawW = realBounds?.width()?.takeIf { it > 0 }
            ?: containerSize.width.takeIf { it > 0 }
            ?: 2340
        val rawH = realBounds?.height()?.takeIf { it > 0 }
            ?: containerSize.height.takeIf { it > 0 }
            ?: 1080
        val longSide = max(rawW, rawH).coerceAtLeast(1280)
        val shortSide = min(rawW, rawH).coerceAtLeast(720)
        longSide to shortSide
    }

    val downscaling = config.fsrScale < 0.99f
    val renderW = if (downscaling) {
        (floor(dispW.toDouble() * config.fsrScale).toInt() and 1.inv()).coerceIn(64, dispW)
    } else {
        dispW
    }
    val renderH = if (downscaling) {
        (floor(dispH.toDouble() * config.fsrScale).toInt() and 1.inv()).coerceIn(64, dispH)
    } else {
        dispH
    }
    val scalePercent = (config.fsrScale * 100f).roundToInt()
    val previewPercent = if (downscaling) scalePercent else 100
    val matchedPreset = FsrPreset.exactMatchOrNull(config.fsrScale)
    val sharpnessText = remember(config.rcasSharpness) {
        String.format(Locale.US, "%.2f", config.rcasSharpness)
    }

    ExpressiveSectionCard(
        icon = Icons.Rounded.AutoAwesome,
        title = stringResource(R.string.section_fsr_title),
        subtitle = stringResource(R.string.section_fsr_subtitle),
        modifier = modifier
    ) {
        SwitchSettingRow(
            title = stringResource(R.string.label_fsr_master),
            subtitle = stringResource(R.string.label_fsr_master_desc),
            checked = config.fsrEnabled,
            onCheckedChange = onToggleFsr
        )

        AnimatedVisibility(
            visible = config.fsrEnabled,
            enter = fadeIn() + expandVertically(),
            exit = fadeOut() + shrinkVertically()
        ) {
            Column(verticalArrangement = Arrangement.spacedBy(14.dp)) {
                HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.55f))

                Surface(
                    shape = RoundedCornerShape(14.dp),
                    color = MaterialTheme.colorScheme.primaryContainer,
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Row(
                        modifier = Modifier.padding(horizontal = 12.dp, vertical = 10.dp),
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Icon(
                            imageVector = Icons.Rounded.HighQuality,
                            contentDescription = null,
                            tint = MaterialTheme.colorScheme.onPrimaryContainer,
                            modifier = Modifier.size(18.dp)
                        )
                        Text(
                            text = if (config.backendMode == BackendMode.NATIVE_VULKAN) {
                                stringResource(
                                    R.string.label_fsr_preview_native_rcas,
                                    dispW,
                                    dispH
                                )
                            } else {
                                stringResource(
                                    R.string.label_fsr_resolution_preview,
                                    renderW,
                                    renderH,
                                    dispW,
                                    dispH,
                                    previewPercent
                                )
                            },
                            style = MaterialTheme.typography.bodySmall,
                            fontWeight = FontWeight.SemiBold,
                            color = MaterialTheme.colorScheme.onPrimaryContainer
                        )
                    }
                }

                InlineNoticeBanner(
                    visible = config.fsrEnabled && config.backendMode != BackendMode.KOPPER_ZINK,
                    text = stringResource(R.string.hint_fsr_native_vulkan_hal),
                    icon = Icons.Rounded.Info,
                    containerColor = MaterialTheme.colorScheme.secondaryContainer,
                    contentColor = MaterialTheme.colorScheme.onSecondaryContainer
                )

                Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    Text(
                        text = stringResource(R.string.label_fsr_preset),
                        style = MaterialTheme.typography.labelLarge,
                        color = MaterialTheme.colorScheme.onSurface
                    )
                    FlowRow(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                        verticalArrangement = Arrangement.spacedBy(4.dp)
                    ) {
                        FsrPreset.entries.forEach { preset ->
                            val label = when (preset) {
                                FsrPreset.ULTRA_QUALITY -> stringResource(R.string.preset_ultra_quality)
                                FsrPreset.QUALITY -> stringResource(R.string.preset_quality)
                                FsrPreset.BALANCED -> stringResource(R.string.preset_balanced)
                                FsrPreset.PERFORMANCE -> stringResource(R.string.preset_performance)
                                FsrPreset.RCAS_ONLY -> stringResource(R.string.preset_rcas_only)
                            }
                            FilterChip(
                                selected = matchedPreset == preset,
                                onClick = { onSelectPreset(preset) },
                                shape = RoundedCornerShape(12.dp),
                                modifier = Modifier.heightIn(min = 48.dp),
                                label = {
                                    Text(
                                        text = "$label (${(preset.scale * 100).roundToInt()}%)",
                                        style = MaterialTheme.typography.labelMedium,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                }
                            )
                        }
                    }
                }

                // Direct commit via ViewModel's debounced write prevents permanent desync on cancelled drags
                Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Text(
                            text = stringResource(R.string.label_fsr_custom_scale),
                            style = MaterialTheme.typography.labelLarge,
                            color = MaterialTheme.colorScheme.onSurface,
                            modifier = Modifier.weight(1f)
                        )
                        Text(
                            text = "$scalePercent%",
                            style = MaterialTheme.typography.labelLarge,
                            fontFamily = FontFamily.Monospace,
                            color = MaterialTheme.colorScheme.primary
                        )
                    }
                    val scaleDesc = stringResource(R.string.label_fsr_custom_scale)
                    Slider(
                        value = config.fsrScale.coerceIn(0.50f, 1.00f),
                        onValueChange = onCustomScaleChange,
                        valueRange = 0.50f..1.00f,
                        steps = 0,
                        modifier = Modifier.semantics {
                            contentDescription = scaleDesc
                            stateDescription = "$scalePercent%"
                        }
                    )
                }

                Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Text(
                            text = stringResource(R.string.label_rcas_sharpness),
                            style = MaterialTheme.typography.labelLarge,
                            color = MaterialTheme.colorScheme.onSurface,
                            modifier = Modifier.weight(1f)
                        )
                        Text(
                            text = sharpnessText,
                            style = MaterialTheme.typography.labelLarge,
                            fontFamily = FontFamily.Monospace,
                            color = MaterialTheme.colorScheme.primary
                        )
                    }
                    val sharpDesc = stringResource(R.string.label_rcas_sharpness)
                    Slider(
                        value = config.rcasSharpness.coerceIn(0.00f, 2.00f),
                        onValueChange = onSharpnessChange,
                        valueRange = 0.00f..2.00f,
                        steps = 0,
                        modifier = Modifier.semantics {
                            contentDescription = sharpDesc
                            stateDescription = sharpnessText
                        }
                    )
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Text(
                            text = stringResource(R.string.label_rcas_sharpest),
                            style = MaterialTheme.typography.labelSmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                            modifier = Modifier.weight(1f)
                        )
                        Text(
                            text = stringResource(R.string.label_rcas_softest),
                            style = MaterialTheme.typography.labelSmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                            textAlign = TextAlign.End,
                            modifier = Modifier.weight(1f)
                        )
                    }
                    InlineNoticeBanner(
                        visible = config.rcasSharpness < 0.25f,
                        text = stringResource(R.string.warning_rcas_halo),
                        icon = Icons.Rounded.WarningAmber,
                        containerColor = MaterialTheme.colorScheme.errorContainer,
                        contentColor = MaterialTheme.colorScheme.onErrorContainer,
                        modifier = Modifier.padding(top = 6.dp)
                    )
                }

                HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.55f))

                SwitchSettingRow(
                    title = stringResource(R.string.label_fp16_toggle),
                    subtitle = if (isProbing || hardware.fp16Wave32Supported) {
                        stringResource(R.string.label_fp16_desc)
                    } else {
                        stringResource(R.string.label_fp16_desc_fallback)
                    },
                    checked = config.fp16Enabled,
                    onCheckedChange = onToggleFp16
                )
            }
        }
    }
}
