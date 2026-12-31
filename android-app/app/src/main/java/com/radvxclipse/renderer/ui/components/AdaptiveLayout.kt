package com.radvxclipse.renderer.ui.components

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.IntrinsicSize
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.Icon
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import com.radvxclipse.renderer.model.StatusNotice
import kotlinx.coroutines.launch

internal data class AdaptiveLayoutMetrics(
    val isTwoPane: Boolean,
    val horizontalPadding: Dp,
    val maxContentWidth: Dp
) {
    companion object {
        fun fromMaxWidth(maxWidth: Dp): AdaptiveLayoutMetrics {
            val twoPane = maxWidth >= 840.dp
            val horizontalPad = if (twoPane) 28.dp else 16.dp
            val contentWidth = if (twoPane) 1160.dp else 720.dp
            return AdaptiveLayoutMetrics(
                isTwoPane = twoPane,
                horizontalPadding = horizontalPad,
                maxContentWidth = contentWidth
            )
        }
    }
}

@Composable
internal fun StatusNoticeEffect(
    notice: StatusNotice?,
    isActive: Boolean,
    snackbarHostState: SnackbarHostState,
    onConsumeNotice: (Long) -> Unit
) {
    val scope = rememberCoroutineScope()
    LaunchedEffect(notice?.id, isActive) {
        val current = notice
        if (current != null && isActive) {
            onConsumeNotice(current.id)
            if (current.message.isNotBlank()) {
                scope.launch {
                    snackbarHostState.currentSnackbarData?.dismiss()
                    snackbarHostState.showSnackbar(current.message)
                }
            }
        }
    }
}

internal enum class AdaptiveButtonStyle {
    FILLED,
    TONAL,
    OUTLINED
}

@Composable
internal fun AdaptiveButtonPair(
    leftLabel: String,
    leftIcon: ImageVector,
    onLeftClick: () -> Unit,
    rightLabel: String,
    rightIcon: ImageVector,
    onRightClick: () -> Unit,
    modifier: Modifier = Modifier,
    leftEnabled: Boolean = true,
    rightEnabled: Boolean = true,
    leftStyle: AdaptiveButtonStyle = AdaptiveButtonStyle.TONAL,
    rightStyle: AdaptiveButtonStyle = AdaptiveButtonStyle.TONAL,
    stackPrimaryFirst: Boolean = false
) {
    val fontScale = LocalDensity.current.fontScale
    BoxWithConstraints(modifier = modifier.fillMaxWidth()) {
        fun visualLength(text: String): Int = text.sumOf { ch ->
            val code = ch.code
            val isEastAsianWide =
                code in 0x1100..0x11FF ||
                    code in 0x2E80..0x9FFF ||
                    code in 0xAC00..0xD7AF ||
                    code in 0xF900..0xFAFF ||
                    code in 0xFF00..0xFFEF
            if (isEastAsianWide) 2 else 1
        }
        val maxLabelLen = maxOf(visualLength(leftLabel), visualLength(rightLabel))
        val sideBySide = fontScale <= 1.1f && (
            (maxWidth >= 280.dp && maxLabelLen <= 14) ||
                (maxWidth >= 340.dp && maxLabelLen <= 18) ||
                maxWidth >= 420.dp
            )
        if (sideBySide) {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(IntrinsicSize.Min),
                horizontalArrangement = Arrangement.spacedBy(12.dp)
            ) {
                StyledActionButton(
                    label = leftLabel,
                    icon = leftIcon,
                    onClick = onLeftClick,
                    enabled = leftEnabled,
                    style = leftStyle,
                    modifier = Modifier
                        .weight(1f)
                        .fillMaxHeight()
                )
                StyledActionButton(
                    label = rightLabel,
                    icon = rightIcon,
                    onClick = onRightClick,
                    enabled = rightEnabled,
                    style = rightStyle,
                    modifier = Modifier
                        .weight(1f)
                        .fillMaxHeight()
                )
            }
        } else {
            Column(
                modifier = Modifier.fillMaxWidth(),
                verticalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                if (stackPrimaryFirst) {
                    StyledActionButton(
                        label = rightLabel,
                        icon = rightIcon,
                        onClick = onRightClick,
                        enabled = rightEnabled,
                        style = rightStyle,
                        modifier = Modifier.fillMaxWidth()
                    )
                    StyledActionButton(
                        label = leftLabel,
                        icon = leftIcon,
                        onClick = onLeftClick,
                        enabled = leftEnabled,
                        style = leftStyle,
                        modifier = Modifier.fillMaxWidth()
                    )
                } else {
                    StyledActionButton(
                        label = leftLabel,
                        icon = leftIcon,
                        onClick = onLeftClick,
                        enabled = leftEnabled,
                        style = leftStyle,
                        modifier = Modifier.fillMaxWidth()
                    )
                    StyledActionButton(
                        label = rightLabel,
                        icon = rightIcon,
                        onClick = onRightClick,
                        enabled = rightEnabled,
                        style = rightStyle,
                        modifier = Modifier.fillMaxWidth()
                    )
                }
            }
        }
    }
}

@Composable
private fun StyledActionButton(
    label: String,
    icon: ImageVector,
    onClick: () -> Unit,
    enabled: Boolean,
    style: AdaptiveButtonStyle,
    modifier: Modifier = Modifier
) {
    val content: @Composable () -> Unit = {
        Icon(
            imageVector = icon,
            contentDescription = null,
            modifier = Modifier.size(18.dp)
        )
        Spacer(modifier = Modifier.width(6.dp))
        Text(
            text = label,
            maxLines = 2,
            textAlign = TextAlign.Center,
            overflow = TextOverflow.Ellipsis
        )
    }
    val shape = RoundedCornerShape(16.dp)
    val padding = PaddingValues(horizontal = 12.dp, vertical = 10.dp)
    val sizedModifier = modifier.heightIn(min = 48.dp)

    when (style) {
        AdaptiveButtonStyle.FILLED -> Button(
            onClick = onClick,
            enabled = enabled,
            modifier = sizedModifier,
            shape = shape,
            contentPadding = padding
        ) { content() }

        AdaptiveButtonStyle.TONAL -> FilledTonalButton(
            onClick = onClick,
            enabled = enabled,
            modifier = sizedModifier,
            shape = shape,
            contentPadding = padding
        ) { content() }

        AdaptiveButtonStyle.OUTLINED -> OutlinedButton(
            onClick = onClick,
            enabled = enabled,
            modifier = sizedModifier,
            shape = shape,
            contentPadding = padding
        ) { content() }
    }
}
