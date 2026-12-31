package com.radvxclipse.renderer.ui.home

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.AutoAwesome
import androidx.compose.material.icons.rounded.CheckCircle
import androidx.compose.material.icons.rounded.ErrorOutline
import androidx.compose.material.icons.rounded.Extension
import androidx.compose.material.icons.rounded.HourglassEmpty
import androidx.compose.material.icons.rounded.Layers
import androidx.compose.material.icons.rounded.RocketLaunch
import androidx.compose.material.icons.rounded.Search
import androidx.compose.material.icons.rounded.Widgets
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.pluralStringResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.radvxclipse.renderer.R
import com.radvxclipse.renderer.model.ComponentLoadState
import com.radvxclipse.renderer.model.HardwareReport
import com.radvxclipse.renderer.model.NativeLibInfo
import com.radvxclipse.renderer.model.normalizeVersionTag
import com.radvxclipse.renderer.ui.components.ExpressiveSectionCard
import com.radvxclipse.renderer.ui.components.StatusPill

private enum class UnavailableReason {
    MISSING,
    INVALID,
    NOT_INSTALLED
}

@Composable
internal fun DriverComponentsCard(
    hardware: HardwareReport,
    isProbing: Boolean,
    modifier: Modifier = Modifier
) {
    val initialLoading = isProbing && hardware.nativeLibs.isEmpty()
    val libMap = remember(hardware.nativeLibs) { hardware.nativeLibs.associateBy { it.name } }

    fun stateOf(lib: NativeLibInfo?): ComponentLoadState? = when {
        initialLoading -> null
        lib?.loaded == true -> ComponentLoadState.LOADED
        lib != null && lib.present && lib.elfValid -> ComponentLoadState.AVAILABLE
        else -> ComponentLoadState.UNAVAILABLE
    }

    fun unavailableReason(lib: NativeLibInfo?): UnavailableReason =
        if (lib != null && lib.present && !lib.elfValid) UnavailableReason.INVALID else UnavailableReason.MISSING

    val installedLaunchers = remember(hardware.launchers) { hardware.launchers.filter { it.installed } }
    val launcherNames = remember(installedLaunchers) {
        installedLaunchers.joinToString(", ") { launcher ->
            val ver = launcher.versionName?.trim().orEmpty()
            if (ver.isNotEmpty()) "${launcher.displayName} (${normalizeVersionTag(ver)})" else launcher.displayName
        }
    }
    val launcherState: ComponentLoadState? = when {
        initialLoading -> null
        installedLaunchers.isNotEmpty() -> ComponentLoadState.AVAILABLE
        else -> ComponentLoadState.UNAVAILABLE
    }
    val launcherDetail = when {
        initialLoading -> "…"
        installedLaunchers.isNotEmpty() -> pluralStringResource(
            R.plurals.comp_launchers_detail_some,
            installedLaunchers.size,
            installedLaunchers.size,
            launcherNames
        )
        else -> stringResource(R.string.comp_launchers_detail_none)
    }

    val radvLib = libMap["libvulkan_radeon.so"]
    val fsrLib = libMap["libvulkan_radv_fsr.so"]
    val hwLib = libMap["libhardware.so"]
    val probeLib = libMap["libgpu_probe.so"]

    ExpressiveSectionCard(
        icon = Icons.Rounded.Extension,
        title = stringResource(R.string.section_driver_components),
        modifier = modifier
    ) {
        Surface(
            shape = RoundedCornerShape(16.dp),
            color = MaterialTheme.colorScheme.surfaceContainer,
            modifier = Modifier.fillMaxWidth()
        ) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = 14.dp, vertical = 8.dp)
            ) {
                DriverComponentRow(
                    icon = Icons.Rounded.Layers,
                    title = stringResource(R.string.comp_radv_driver),
                    subtitle = "libvulkan_radeon.so",
                    state = stateOf(radvLib),
                    unavailableReason = unavailableReason(radvLib)
                )
                HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.5f))
                DriverComponentRow(
                    icon = Icons.Rounded.AutoAwesome,
                    title = stringResource(R.string.comp_fsr_shim),
                    subtitle = "libvulkan_radv_fsr.so",
                    state = stateOf(fsrLib),
                    unavailableReason = unavailableReason(fsrLib)
                )
                HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.5f))
                DriverComponentRow(
                    icon = Icons.Rounded.Widgets,
                    title = stringResource(R.string.comp_hw_stub),
                    subtitle = "libhardware.so",
                    state = stateOf(hwLib),
                    unavailableReason = unavailableReason(hwLib)
                )
                HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.5f))
                DriverComponentRow(
                    icon = Icons.Rounded.Search,
                    title = stringResource(R.string.comp_gpu_probe),
                    subtitle = "libgpu_probe.so",
                    state = stateOf(probeLib),
                    unavailableReason = unavailableReason(probeLib)
                )
                HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.5f))
                DriverComponentRow(
                    icon = Icons.Rounded.RocketLaunch,
                    title = stringResource(R.string.comp_launchers),
                    subtitle = launcherDetail,
                    state = launcherState,
                    unavailableReason = UnavailableReason.NOT_INSTALLED
                )
            }
        }
    }
}

@Composable
private fun DriverComponentRow(
    icon: ImageVector,
    title: String,
    subtitle: String,
    state: ComponentLoadState?,
    unavailableReason: UnavailableReason
) {
    val pillText = when {
        state == null -> stringResource(R.string.status_probing)
        state == ComponentLoadState.LOADED -> stringResource(R.string.status_loaded)
        state == ComponentLoadState.AVAILABLE -> stringResource(R.string.status_available)
        unavailableReason == UnavailableReason.INVALID -> stringResource(R.string.status_invalid)
        unavailableReason == UnavailableReason.NOT_INSTALLED -> stringResource(R.string.status_not_installed)
        else -> stringResource(R.string.status_missing)
    }
    val (pillBg, pillFg, pillIcon) = when (state) {
        null -> Triple(
            MaterialTheme.colorScheme.surfaceContainerHighest,
            MaterialTheme.colorScheme.onSurfaceVariant,
            Icons.Rounded.HourglassEmpty
        )
        ComponentLoadState.LOADED -> Triple(
            MaterialTheme.colorScheme.tertiaryContainer,
            MaterialTheme.colorScheme.onTertiaryContainer,
            Icons.Rounded.CheckCircle
        )
        ComponentLoadState.AVAILABLE -> Triple(
            MaterialTheme.colorScheme.secondaryContainer,
            MaterialTheme.colorScheme.onSecondaryContainer,
            Icons.Rounded.CheckCircle
        )
        ComponentLoadState.UNAVAILABLE -> Triple(
            MaterialTheme.colorScheme.errorContainer,
            MaterialTheme.colorScheme.onErrorContainer,
            Icons.Rounded.ErrorOutline
        )
    }

    val fontScale = LocalDensity.current.fontScale
    BoxWithConstraints(
        modifier = Modifier
            .fillMaxWidth()
            .padding(vertical = 10.dp)
    ) {
        val stackPill = fontScale >= 1.25f || maxWidth < 280.dp
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(10.dp),
            verticalAlignment = if (stackPill) Alignment.Top else Alignment.CenterVertically
        ) {
            Surface(
                shape = RoundedCornerShape(10.dp),
                color = MaterialTheme.colorScheme.surfaceContainerHighest,
                modifier = Modifier.size(34.dp)
            ) {
                Box(contentAlignment = Alignment.Center) {
                    Icon(
                        imageVector = icon,
                        contentDescription = null,
                        tint = MaterialTheme.colorScheme.primary,
                        modifier = Modifier.size(18.dp)
                    )
                }
            }
            Column(
                modifier = Modifier.weight(1f),
                verticalArrangement = Arrangement.spacedBy(2.dp)
            ) {
                Text(
                    text = title,
                    style = MaterialTheme.typography.bodyMedium,
                    fontWeight = FontWeight.SemiBold,
                    color = MaterialTheme.colorScheme.onSurface,
                    maxLines = 2,
                    overflow = TextOverflow.Ellipsis
                )
                Text(
                    text = subtitle,
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    maxLines = 2,
                    overflow = TextOverflow.Ellipsis
                )
                if (stackPill) {
                    Box(modifier = Modifier.padding(top = 4.dp)) {
                        StatusPill(
                            text = pillText,
                            containerColor = pillBg,
                            contentColor = pillFg,
                            icon = pillIcon
                        )
                    }
                }
            }
            if (!stackPill) {
                StatusPill(
                    text = pillText,
                    containerColor = pillBg,
                    contentColor = pillFg,
                    icon = pillIcon
                )
            }
        }
    }
}
