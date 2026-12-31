package com.radvxclipse.renderer.ui.theme

import android.app.Activity
import android.content.Context
import android.content.ContextWrapper
import android.graphics.Color as AndroidColor
import android.os.Build
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Shapes
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.dynamicDarkColorScheme
import androidx.compose.material3.dynamicLightColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.text.PlatformTextStyle
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.LineHeightStyle
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.radvxclipse.renderer.model.ThemeMode

private val AmberOrangeLightColors = lightColorScheme(
    primary = Color(0xFFA34D00),
    onPrimary = Color(0xFFFFFFFF),
    primaryContainer = Color(0xFFFFDCBE),
    onPrimaryContainer = Color(0xFF391900),
    secondary = Color(0xFF7D5000),
    onSecondary = Color(0xFFFFFFFF),
    secondaryContainer = Color(0xFFFFE0A3),
    onSecondaryContainer = Color(0xFF2C1900),
    tertiary = Color(0xFF2F5E52),
    onTertiary = Color(0xFFFFFFFF),
    tertiaryContainer = Color(0xFFBEECD9),
    onTertiaryContainer = Color(0xFF002019),
    background = Color(0xFFFFFBF7),
    onBackground = Color(0xFF211A14),
    surface = Color(0xFFFFFBF7),
    onSurface = Color(0xFF211A14),
    surfaceVariant = Color(0xFFF3E2D4),
    onSurfaceVariant = Color(0xFF534439),
    surfaceContainerLowest = Color(0xFFFFFFFF),
    surfaceContainerLow = Color(0xFFFFF5EC),
    surfaceContainer = Color(0xFFFAECE0),
    surfaceContainerHigh = Color(0xFFF3E2D4),
    surfaceContainerHighest = Color(0xFFEDD9C8),
    error = Color(0xFFBA1A1A),
    onError = Color(0xFFFFFFFF),
    errorContainer = Color(0xFFFFDAD6),
    onErrorContainer = Color(0xFF410002),
    outline = Color(0xFF857467),
    outlineVariant = Color(0xFFDCC7B6),
    inverseSurface = Color(0xFF372F28),
    inverseOnSurface = Color(0xFFFDF0E4),
    inversePrimary = Color(0xFFFFB76B)
)

private val AmberOrangeDarkColors = darkColorScheme(
    primary = Color(0xFFFFB76B),
    onPrimary = Color(0xFF4F2500),
    primaryContainer = Color(0xFF723700),
    onPrimaryContainer = Color(0xFFFFDCBE),
    secondary = Color(0xFFF2C066),
    onSecondary = Color(0xFF452B00),
    secondaryContainer = Color(0xFF634000),
    onSecondaryContainer = Color(0xFFFFE0A3),
    tertiary = Color(0xFFA2D0BF),
    onTertiary = Color(0xFF07372C),
    tertiaryContainer = Color(0xFF234E42),
    onTertiaryContainer = Color(0xFFBEECD9),
    background = Color(0xFF15110D),
    onBackground = Color(0xFFEDE0D4),
    surface = Color(0xFF15110D),
    onSurface = Color(0xFFEDE0D4),
    surfaceVariant = Color(0xFF393028),
    onSurfaceVariant = Color(0xFFD2C3B5),
    surfaceContainerLowest = Color(0xFF100C09),
    surfaceContainerLow = Color(0xFF1D1813),
    surfaceContainer = Color(0xFF241E18),
    surfaceContainerHigh = Color(0xFF2E2720),
    surfaceContainerHighest = Color(0xFF3A3129),
    error = Color(0xFFFFB4AB),
    onError = Color(0xFF690005),
    errorContainer = Color(0xFF93000A),
    onErrorContainer = Color(0xFFFFDAD6),
    outline = Color(0xFF9D8E81),
    outlineVariant = Color(0xFF4E433A),
    inverseSurface = Color(0xFFEDE0D4),
    inverseOnSurface = Color(0xFF372F28),
    inversePrimary = Color(0xFFA34D00)
)

private val ExpressiveShapes = Shapes(
    extraSmall = RoundedCornerShape(10.dp),
    small = RoundedCornerShape(14.dp),
    medium = RoundedCornerShape(20.dp),
    large = RoundedCornerShape(24.dp),
    extraLarge = RoundedCornerShape(28.dp)
)

@Suppress("DEPRECATION")
private val ExpressivePlatformStyle = PlatformTextStyle(includeFontPadding = false)

private val ExpressiveLineHeightStyle = LineHeightStyle(
    alignment = LineHeightStyle.Alignment.Center,
    trim = LineHeightStyle.Trim.None
)

private val ExpressiveTypography = Typography(
    headlineSmall = TextStyle(
        fontSize = 22.sp,
        lineHeight = 28.sp,
        fontWeight = FontWeight.Bold,
        letterSpacing = (-0.3).sp,
        platformStyle = ExpressivePlatformStyle,
        lineHeightStyle = ExpressiveLineHeightStyle
    ),
    titleLarge = TextStyle(
        fontSize = 19.sp,
        lineHeight = 25.sp,
        fontWeight = FontWeight.Bold,
        letterSpacing = (-0.2).sp,
        platformStyle = ExpressivePlatformStyle,
        lineHeightStyle = ExpressiveLineHeightStyle
    ),
    titleMedium = TextStyle(
        fontSize = 16.sp,
        lineHeight = 22.sp,
        fontWeight = FontWeight.SemiBold,
        platformStyle = ExpressivePlatformStyle,
        lineHeightStyle = ExpressiveLineHeightStyle
    ),
    titleSmall = TextStyle(
        fontSize = 14.sp,
        lineHeight = 20.sp,
        fontWeight = FontWeight.SemiBold,
        platformStyle = ExpressivePlatformStyle,
        lineHeightStyle = ExpressiveLineHeightStyle
    ),
    bodyLarge = TextStyle(
        fontSize = 15.sp,
        lineHeight = 21.sp,
        platformStyle = ExpressivePlatformStyle,
        lineHeightStyle = ExpressiveLineHeightStyle
    ),
    bodyMedium = TextStyle(
        fontSize = 13.5.sp,
        lineHeight = 19.5.sp,
        platformStyle = ExpressivePlatformStyle,
        lineHeightStyle = ExpressiveLineHeightStyle
    ),
    bodySmall = TextStyle(
        fontSize = 12.sp,
        lineHeight = 17.sp,
        platformStyle = ExpressivePlatformStyle,
        lineHeightStyle = ExpressiveLineHeightStyle
    ),
    labelLarge = TextStyle(
        fontSize = 13.sp,
        lineHeight = 18.sp,
        fontWeight = FontWeight.SemiBold,
        platformStyle = ExpressivePlatformStyle,
        lineHeightStyle = ExpressiveLineHeightStyle
    ),
    labelMedium = TextStyle(
        fontSize = 12.sp,
        lineHeight = 16.5.sp,
        fontWeight = FontWeight.Medium,
        platformStyle = ExpressivePlatformStyle,
        lineHeightStyle = ExpressiveLineHeightStyle
    ),
    labelSmall = TextStyle(
        fontSize = 11.sp,
        lineHeight = 15.sp,
        fontWeight = FontWeight.Medium,
        platformStyle = ExpressivePlatformStyle,
        lineHeightStyle = ExpressiveLineHeightStyle
    )
)

@Composable
fun RadvXclipseTheme(
    themeMode: ThemeMode,
    useDynamicColor: Boolean = true,
    content: @Composable () -> Unit
) {
    val systemDark = isSystemInDarkTheme()
    val useDark = when (themeMode) {
        ThemeMode.SYSTEM -> systemDark
        ThemeMode.LIGHT -> false
        ThemeMode.DARK -> true
    }

    val context = LocalContext.current
    val colorScheme = remember(context, useDark, useDynamicColor) {
        if (useDynamicColor && Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            if (useDark) dynamicDarkColorScheme(context) else dynamicLightColorScheme(context)
        } else {
            if (useDark) AmberOrangeDarkColors else AmberOrangeLightColors
        }
    }

    val view = LocalView.current
    if (!view.isInEditMode) {
        DisposableEffect(view, useDark) {
            val activity = view.context.findActivity() as? ComponentActivity
            if (activity != null) {
                val barStyle = if (useDark) {
                    SystemBarStyle.dark(AndroidColor.TRANSPARENT)
                } else {
                    SystemBarStyle.light(
                        AndroidColor.TRANSPARENT,
                        0x801B1B1B.toInt()
                    )
                }
                activity.enableEdgeToEdge(
                    statusBarStyle = barStyle,
                    navigationBarStyle = barStyle
                )
            }
            onDispose {}
        }
    }

    MaterialTheme(
        colorScheme = colorScheme,
        shapes = ExpressiveShapes,
        typography = ExpressiveTypography,
        content = content
    )
}

internal tailrec fun Context.findActivity(): Activity? = when (this) {
    is Activity -> this
    is ContextWrapper -> baseContext.findActivity()
    else -> null
}
