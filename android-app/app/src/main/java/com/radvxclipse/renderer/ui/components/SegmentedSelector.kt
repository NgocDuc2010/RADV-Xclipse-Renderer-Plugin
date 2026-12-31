package com.radvxclipse.renderer.ui.components

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.FilterChip
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.SegmentedButton
import androidx.compose.material3.SegmentedButtonDefaults
import androidx.compose.material3.SingleChoiceSegmentedButtonRow
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp

internal data class SegmentOption<T>(
    val value: T,
    val label: String,
    val icon: ImageVector? = null
)

@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun <T> SegmentedSelectorRow(
    options: List<SegmentOption<T>>,
    selected: T,
    onSelect: (T) -> Unit,
    modifier: Modifier = Modifier,
    minWidthPerSegmentDp: Int = 86
) {
    val fontScale = LocalDensity.current.fontScale
    BoxWithConstraints(modifier = modifier.fillMaxWidth()) {
        val neededDp = options.size * minWidthPerSegmentDp * fontScale.coerceAtLeast(1f)
        val useSegmentedRow = maxWidth >= neededDp.dp && fontScale <= 1.15f
        if (useSegmentedRow) {
            SingleChoiceSegmentedButtonRow(modifier = Modifier.fillMaxWidth()) {
                options.forEachIndexed { idx, opt ->
                    val isSelected = opt.value == selected
                    SegmentedButton(
                        selected = isSelected,
                        onClick = { onSelect(opt.value) },
                        shape = SegmentedButtonDefaults.itemShape(
                            index = idx,
                            count = options.size
                        ),
                        modifier = Modifier.heightIn(min = 48.dp),
                        icon = {
                            if (opt.icon != null) {
                                Icon(
                                    imageVector = opt.icon,
                                    contentDescription = null,
                                    modifier = Modifier.size(16.dp)
                                )
                            } else {
                                SegmentedButtonDefaults.Icon(active = isSelected)
                            }
                        },
                        contentPadding = PaddingValues(horizontal = 6.dp, vertical = 6.dp)
                    ) {
                        Text(
                            text = opt.label,
                            style = MaterialTheme.typography.labelMedium,
                            maxLines = 1,
                            softWrap = false,
                            overflow = TextOverflow.Ellipsis
                        )
                    }
                }
            }
        } else {
            FlowRow(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalArrangement = Arrangement.spacedBy(4.dp)
            ) {
                options.forEach { opt ->
                    val isSelected = opt.value == selected
                    FilterChip(
                        selected = isSelected,
                        onClick = { onSelect(opt.value) },
                        shape = RoundedCornerShape(12.dp),
                        modifier = Modifier.heightIn(min = 48.dp),
                        leadingIcon = if (opt.icon != null) {
                            {
                                Icon(
                                    imageVector = opt.icon,
                                    contentDescription = null,
                                    modifier = Modifier.size(16.dp)
                                )
                            }
                        } else {
                            null
                        },
                        label = {
                            Text(
                                text = opt.label,
                                style = MaterialTheme.typography.labelMedium,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis
                            )
                        }
                    )
                }
            }
        }
    }
}
