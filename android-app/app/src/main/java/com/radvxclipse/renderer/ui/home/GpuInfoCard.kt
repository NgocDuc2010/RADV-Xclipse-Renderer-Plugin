package com.radvxclipse.renderer.ui.home

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Info
import androidx.compose.material.icons.rounded.Memory
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import com.radvxclipse.renderer.R
import com.radvxclipse.renderer.model.BackendMode
import com.radvxclipse.renderer.model.GlVersionOverride
import com.radvxclipse.renderer.model.HardwareReport
import com.radvxclipse.renderer.ui.components.ExpressiveSectionCard
import com.radvxclipse.renderer.ui.components.InlineNoticeBanner

@Composable
internal fun GpuInfoCard(
    hardware: HardwareReport,
    backendMode: BackendMode,
    glVersionOverride: GlVersionOverride,
    safeRtEnabled: Boolean,
    isProbing: Boolean,
    modifier: Modifier = Modifier
) {
    val initialLoading = isProbing && !hardware.radvVulkan.available && !hardware.systemVulkan.available
    val hasGpu = hardware.primaryGpuName.isNotBlank()
    val gpuTitle = when {
        initialLoading -> stringResource(R.string.msg_detecting_gpu)
        hasGpu -> hardware.primaryGpuName
        else -> stringResource(R.string.gpu_unknown)
    }
    val cpuSubtitle = when {
        initialLoading -> "…"
        hardware.cpuDisplayName.isNotBlank() && hardware.cpuCores > 0 ->
            stringResource(R.string.cpu_cores_format, hardware.cpuDisplayName, hardware.cpuCores)
        hardware.cpuDisplayName.isNotBlank() -> hardware.cpuDisplayName
        else -> stringResource(R.string.gpu_fallback_arm64_soc)
    }

    val driverText = when {
        initialLoading -> "…"
        hardware.radvVulkan.available -> hardware.driverDisplayText
        hardware.systemVulkan.available -> {
            if (hardware.systemVulkan.driverName.isNotBlank()) {
                hardware.driverDisplayText
            } else {
                val base = stringResource(R.string.driver_system_vulkan)
                if (hardware.systemVulkan.driverInfo.isNotBlank()) {
                    "$base • ${hardware.systemVulkan.driverInfo}"
                } else {
                    base
                }
            }
        }
        else -> stringResource(R.string.driver_unavailable)
    }

    val vulkanText = when {
        initialLoading -> "…"
        hardware.radvVulkan.available && hardware.systemVulkan.available -> stringResource(
            R.string.vulkan_dual_format,
            hardware.radvVulkan.deviceApiVersion.ifBlank { "?" },
            hardware.systemVulkan.deviceApiVersion.ifBlank { "?" }
        )
        hardware.radvVulkan.available -> stringResource(
            R.string.vulkan_radv_format,
            hardware.radvVulkan.deviceApiVersion.ifBlank { "?" }
        )
        hardware.systemVulkan.available -> stringResource(
            R.string.vulkan_system_format,
            hardware.systemVulkan.deviceApiVersion.ifBlank { "?" }
        )
        else -> stringResource(R.string.vulkan_unavailable)
    }

    val backendText = when (backendMode) {
        BackendMode.AUTO -> stringResource(R.string.backend_detail_auto)
        BackendMode.NATIVE_VULKAN -> stringResource(R.string.backend_detail_vulkan)
        BackendMode.KOPPER_ZINK -> if (glVersionOverride == GlVersionOverride.AUTO) {
            stringResource(R.string.backend_detail_zink_auto)
        } else {
            stringResource(R.string.backend_detail_zink_ver, glVersionOverride.glValue)
        }
    }

    val rtText = when {
        initialLoading -> "…"
        !hardware.radvVulkan.available && !hardware.systemVulkan.available ->
            stringResource(R.string.driver_unavailable)
        safeRtEnabled && hardware.rtExtensionsPresent -> stringResource(R.string.rt_hidden_safe)
        hardware.rtExtensionsPresent -> stringResource(R.string.rt_available)
        else -> stringResource(R.string.rt_not_available)
    }

    ExpressiveSectionCard(
        icon = Icons.Rounded.Memory,
        title = gpuTitle,
        subtitle = cpuSubtitle,
        modifier = modifier
    ) {
        Surface(
            shape = RoundedCornerShape(16.dp),
            color = MaterialTheme.colorScheme.surfaceContainer,
            modifier = Modifier.fillMaxWidth()
        ) {
            val fontScale = LocalDensity.current.fontScale
            BoxWithConstraints(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = 14.dp, vertical = 10.dp)
            ) {
                val stackRows = fontScale >= 1.25f || maxWidth < 280.dp
                val labelColWidth = (maxWidth * 0.36f).coerceIn(92.dp, 132.dp)
                Column(
                    modifier = Modifier.fillMaxWidth(),
                    verticalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    SpecInfoRow(
                        label = stringResource(R.string.label_driver),
                        value = driverText,
                        labelWidth = labelColWidth,
                        stackVertically = stackRows
                    )
                    HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.55f))
                    SpecInfoRow(
                        label = stringResource(R.string.label_vulkan),
                        value = vulkanText,
                        labelWidth = labelColWidth,
                        stackVertically = stackRows
                    )
                    HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.55f))
                    SpecInfoRow(
                        label = stringResource(R.string.label_backend),
                        value = backendText,
                        labelWidth = labelColWidth,
                        stackVertically = stackRows
                    )
                    HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.55f))
                    SpecInfoRow(
                        label = stringResource(R.string.label_ray_tracing),
                        value = rtText,
                        labelWidth = labelColWidth,
                        stackVertically = stackRows
                    )
                    HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.55f))
                    SpecInfoRow(
                        label = stringResource(R.string.label_architecture),
                        value = if (initialLoading) "…" else hardware.architectureDisplayText,
                        labelWidth = labelColWidth,
                        stackVertically = stackRows
                    )
                }
            }
        }

        InlineNoticeBanner(
            visible = !initialLoading && !hardware.detectedModel.isXclipse,
            text = stringResource(R.string.gpu_non_xclipse_note),
            icon = Icons.Rounded.Info,
            containerColor = MaterialTheme.colorScheme.secondaryContainer,
            contentColor = MaterialTheme.colorScheme.onSecondaryContainer
        )
    }
}

@Composable
private fun SpecInfoRow(
    label: String,
    value: String,
    labelWidth: Dp,
    stackVertically: Boolean
) {
    if (stackVertically) {
        Column(
            modifier = Modifier.fillMaxWidth(),
            verticalArrangement = Arrangement.spacedBy(2.dp)
        ) {
            Text(
                text = label,
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
            Text(
                text = value,
                style = MaterialTheme.typography.bodyMedium,
                fontWeight = FontWeight.SemiBold,
                color = MaterialTheme.colorScheme.onSurface,
                maxLines = 3,
                overflow = TextOverflow.Ellipsis
            )
        }
    } else {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(10.dp),
            verticalAlignment = Alignment.Top
        ) {
            Text(
                text = label,
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                modifier = Modifier.width(labelWidth),
                maxLines = 2,
                overflow = TextOverflow.Ellipsis
            )
            Text(
                text = value,
                style = MaterialTheme.typography.bodySmall,
                fontWeight = FontWeight.SemiBold,
                color = MaterialTheme.colorScheme.onSurface,
                maxLines = 3,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.weight(1f)
            )
        }
    }
}
