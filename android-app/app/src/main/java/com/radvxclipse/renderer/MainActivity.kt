package com.radvxclipse.renderer

import android.content.Context
import android.content.ContextWrapper
import android.content.Intent
import android.content.res.AssetManager
import android.content.res.Configuration
import android.content.res.Resources
import android.os.Bundle
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.LocalActivityResultRegistryOwner
import androidx.activity.compose.LocalOnBackPressedDispatcherOwner
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.viewModels
import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.ContentTransform
import androidx.compose.animation.SizeTransform
import androidx.compose.animation.core.CubicBezierEasing
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.rememberTopAppBarState
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalResources
import androidx.core.net.toUri
import com.radvxclipse.renderer.data.ConfigRepository
import com.radvxclipse.renderer.model.UpdateReleaseInfo
import com.radvxclipse.renderer.ui.MainScreen
import com.radvxclipse.renderer.ui.MainScreenActions
import com.radvxclipse.renderer.ui.PluginViewModel
import com.radvxclipse.renderer.ui.SettingsScreen
import com.radvxclipse.renderer.ui.SettingsScreenActions
import com.radvxclipse.renderer.ui.UpdateAvailableDialog
import com.radvxclipse.renderer.ui.theme.RadvXclipseTheme
import java.util.Locale

class MainActivity : ComponentActivity() {

    private val viewModel: PluginViewModel by viewModels()

    override fun attachBaseContext(newBase: Context) {
        runCatching { android.system.Os.setenv("RADV_FSR_IN_PROBE_APP", "1", false) }
        newBase.applicationInfo?.nativeLibraryDir?.takeIf { it.isNotBlank() }?.let { dir ->
            runCatching {
                android.system.Os.setenv("RADV_FSR_BACKEND_LIB", "$dir/libvulkan_radeon.so", false)
            }
        }
        val savedTag = ConfigRepository.readSavedLanguageTag(newBase)
        val localized = buildLocalizedContext(newBase, savedTag)
        super.attachBaseContext(localized)
    }

    override fun onResume() {
        super.onResume()
        viewModel.onAppResumed()
    }

    override fun onPause() {
        viewModel.onAppPaused()
        super.onPause()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        viewModel.syncSystemLanguageIfUnset()
        enableEdgeToEdge()
        @OptIn(ExperimentalMaterial3Api::class)
        setContent {
            val state by viewModel.uiState.collectAsState()
            var showSettings by rememberSaveable { mutableStateOf(false) }
            val mainListState = rememberLazyListState()
            val mainTopAppBarState = rememberTopAppBarState()

            val baseConfig = LocalConfiguration.current
            val baseContext = LocalContext.current
            val localizedPair = remember(state.appLanguage, baseConfig) {
                val cfg = Configuration(baseConfig).apply {
                    setLocale(Locale.forLanguageTag(state.appLanguage.tag))
                }
                val cfgCtx = baseContext.createConfigurationContext(cfg)
                cfg to LocalizedActivityContext(base = baseContext, localized = cfgCtx)
            }
            val localizedConfig = localizedPair.first
            val localizedContext = localizedPair.second
            val localizedRes = remember(localizedContext) { localizedContext.resources }

            val openExternalUrl: (String) -> Boolean = remember(this@MainActivity) {
                { rawUrl ->
                    runCatching {
                        val uri = rawUrl.toUri()
                        val scheme = uri.scheme?.lowercase(Locale.ROOT)
                        require(scheme == "https" || scheme == "http") { "Unsupported URI scheme" }
                        startActivity(Intent(Intent.ACTION_VIEW, uri))
                    }.isSuccess
                }
            }

            val mainActions = remember(viewModel) {
                MainScreenActions(
                    onRefreshProbe = viewModel::refreshHardwareProbe,
                    onOpenSettings = { showSettings = true },
                    onApplyRecommended = viewModel::applyRecommendedForDetectedGpu,
                    onApplyProfile = viewModel::applyMinecraftProfile,
                    onBackendModeChange = viewModel::setBackendMode,
                    onPresentModeChange = viewModel::setPresentMode,
                    onGlVersionChange = viewModel::setGlVersionOverride,
                    onVrsModeChange = viewModel::setVrsMode,
                    onToggleSafeRt = viewModel::setSafeRtEnabled,
                    onToggleNopf = viewModel::setNopfEnabled,
                    onTogglePace = viewModel::setPaceEnabled,
                    onToggleMeshShaders = viewModel::setMeshShadersEnabled,
                    onPbbModeChange = viewModel::setPbbMode,
                    onToggleBc6h = viewModel::setBc6hRgba16fEnabled,
                    onDriverLogLevelChange = viewModel::setDriverLogLevel,
                    onTogglePerfTelemetry = viewModel::setPerfTelemetryEnabled,
                    onTogglePerftestFlag = viewModel::toggleRadvPerftestFlag,
                    onPerftestChange = viewModel::setRadvPerftest,
                    onToggleRadvDebugFlag = viewModel::toggleRadvDebugFlag,
                    onRadvDebugChange = viewModel::setRadvDebug,
                    onToggleZinkDebugFlag = viewModel::toggleZinkDebugFlag,
                    onZinkDebugChange = viewModel::setZinkDebug,
                    onToggleFsr = viewModel::setFsrEnabled,
                    onSelectPreset = viewModel::selectFsrPreset,
                    onCustomScaleChange = viewModel::setFsrScaleCustom,
                    onSharpnessChange = viewModel::setRcasSharpness,
                    onToggleFp16 = viewModel::setFp16Enabled,
                    onConsumeNotice = viewModel::consumeStatusNotice
                )
            }

            val settingsActions = remember(viewModel, openExternalUrl) {
                SettingsScreenActions(
                    onBack = { showSettings = false },
                    onSelectLanguage = viewModel::setAppLanguage,
                    onSelectThemeMode = viewModel::setThemeMode,
                    onToggleDynamicColor = viewModel::setUseDynamicColor,
                    onTogglePrerelease = viewModel::setUsePrereleaseUpdates,
                    onCheckUpdates = viewModel::checkForUpdates,
                    onSyncNow = { viewModel.syncConfigNow(notifyUser = true) },
                    onToggleAutoSync = viewModel::setAutoSyncEnabled,
                    onToggleShaderCache = viewModel::setShaderCacheEnabled,
                    onRefreshShaderCache = viewModel::refreshShaderCache,
                    onClearShaderCache = viewModel::clearShaderCache,
                    onSuggestedExportName = viewModel::suggestedExportFileName,
                    onExportConfig = viewModel::exportConfigToUri,
                    onImportConfig = viewModel::importConfigFromUri,
                    onResetDefaults = viewModel::resetToDefaults,
                    onBuildReport = viewModel::buildDiagnosticReport,
                    onOpenUrl = openExternalUrl,
                    onConsumeNotice = viewModel::consumeStatusNotice
                )
            }

            CompositionLocalProvider(
                LocalContext provides localizedContext,
                LocalConfiguration provides localizedConfig,
                LocalResources provides localizedRes,
                LocalActivityResultRegistryOwner provides this@MainActivity,
                LocalOnBackPressedDispatcherOwner provides this@MainActivity
            ) {
                RadvXclipseTheme(
                    themeMode = state.themeMode,
                    useDynamicColor = state.useDynamicColor
                ) {
                    val emphasizedEasing = remember { CubicBezierEasing(0.05f, 0.7f, 0.1f, 1.0f) }
                    Surface(
                        modifier = Modifier.fillMaxSize(),
                        color = MaterialTheme.colorScheme.background
                    ) {
                        AnimatedContent(
                            targetState = showSettings,
                            transitionSpec = {
                                if (targetState) {
                                    ContentTransform(
                                        targetContentEnter = slideInHorizontally(
                                            animationSpec = tween(durationMillis = 340, easing = emphasizedEasing),
                                            initialOffsetX = { fullWidth -> fullWidth }
                                        ) + fadeIn(animationSpec = tween(durationMillis = 140)),
                                        initialContentExit = slideOutHorizontally(
                                            animationSpec = tween(durationMillis = 340, easing = emphasizedEasing),
                                            targetOffsetX = { fullWidth -> -(fullWidth / 4) }
                                        ) + fadeOut(animationSpec = tween(durationMillis = 220)),
                                        targetContentZIndex = 1f,
                                        sizeTransform = SizeTransform(clip = false)
                                    )
                                } else {
                                    ContentTransform(
                                        targetContentEnter = slideInHorizontally(
                                            animationSpec = tween(durationMillis = 300, easing = emphasizedEasing),
                                            initialOffsetX = { fullWidth -> -(fullWidth / 4) }
                                        ) + fadeIn(animationSpec = tween(durationMillis = 180)),
                                        initialContentExit = slideOutHorizontally(
                                            animationSpec = tween(durationMillis = 300, easing = emphasizedEasing),
                                            targetOffsetX = { fullWidth -> fullWidth }
                                        ) + fadeOut(animationSpec = tween(durationMillis = 220)),
                                        targetContentZIndex = 0f,
                                        sizeTransform = SizeTransform(clip = false)
                                    )
                                }
                            },
                            label = "screenRoute"
                        ) { inSettings ->
                            if (inSettings) {
                                SettingsScreen(
                                    state = state,
                                    isActive = showSettings,
                                    actions = settingsActions
                                )
                            } else {
                                MainScreen(
                                    state = state,
                                    listState = mainListState,
                                    topAppBarState = mainTopAppBarState,
                                    isActive = !showSettings,
                                    actions = mainActions
                                )
                            }
                        }
                    }

                    val pendingUpdate = state.pendingUpdate
                    if (pendingUpdate != null) {
                        val onUpdateNow = remember(viewModel, openExternalUrl, localizedContext) {
                            { release: UpdateReleaseInfo ->
                                val url = release.downloadUrl.trim()
                                if (url.isNotBlank() && openExternalUrl(url)) {
                                    viewModel.dismissUpdateDialog()
                                } else {
                                    Toast.makeText(
                                        this@MainActivity,
                                        localizedContext.getString(R.string.msg_browser_unavailable),
                                        Toast.LENGTH_SHORT
                                    ).show()
                                }
                            }
                        }
                        val onOpenReleasePage = remember(openExternalUrl, localizedContext) {
                            { url: String ->
                                if (!openExternalUrl(url)) {
                                    Toast.makeText(
                                        this@MainActivity,
                                        localizedContext.getString(R.string.msg_browser_unavailable),
                                        Toast.LENGTH_SHORT
                                    ).show()
                                }
                            }
                        }
                        UpdateAvailableDialog(
                            release = pendingUpdate,
                            onDismissLater = viewModel::dismissUpdateDialog,
                            onUpdateNow = onUpdateNow,
                            onOpenReleasePage = onOpenReleasePage
                        )
                    }
                }
            }
        }
    }

    private fun buildLocalizedContext(
        base: Context,
        languageTag: String
    ): Context {
        val cfg = Configuration().apply {
            setLocale(Locale.forLanguageTag(languageTag))
        }
        return base.createConfigurationContext(cfg)
    }

    private class LocalizedActivityContext(
        base: Context,
        private val localized: Context
    ) : ContextWrapper(base) {
        override fun getResources(): Resources = localized.resources
        override fun getAssets(): AssetManager = localized.assets
        override fun createConfigurationContext(overrideConfiguration: Configuration): Context =
            localized.createConfigurationContext(overrideConfiguration)
    }
}
