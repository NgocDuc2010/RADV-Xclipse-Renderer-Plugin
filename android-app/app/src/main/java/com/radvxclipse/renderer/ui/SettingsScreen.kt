package com.radvxclipse.renderer.ui

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.net.Uri
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.WindowInsetsSides
import androidx.compose.foundation.layout.calculateEndPadding
import androidx.compose.foundation.layout.calculateStartPadding
import androidx.compose.foundation.layout.consumeWindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.ArrowBack
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.Immutable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.nestedscroll.nestedScroll
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.radvxclipse.renderer.R
import com.radvxclipse.renderer.model.AppLanguage
import com.radvxclipse.renderer.model.OpenSourceCredit
import com.radvxclipse.renderer.model.ThemeMode
import com.radvxclipse.renderer.ui.components.AdaptiveLayoutMetrics
import com.radvxclipse.renderer.ui.components.StatusNoticeEffect
import com.radvxclipse.renderer.ui.settings.AboutSectionCard
import com.radvxclipse.renderer.ui.settings.AcknowledgementsSectionCard
import com.radvxclipse.renderer.ui.settings.AppearanceSectionCard
import com.radvxclipse.renderer.ui.settings.ShaderCacheSectionCard
import com.radvxclipse.renderer.ui.settings.SyncDiagnosticsSectionCard
import com.radvxclipse.renderer.ui.settings.UpdatesSectionCard
import kotlinx.coroutines.launch

@Immutable
data class SettingsScreenActions(
    val onBack: () -> Unit,
    val onSelectLanguage: (AppLanguage) -> Unit,
    val onSelectThemeMode: (ThemeMode) -> Unit,
    val onToggleDynamicColor: (Boolean) -> Unit,
    val onTogglePrerelease: (Boolean) -> Unit,
    val onCheckUpdates: () -> Unit,
    val onSyncNow: () -> Unit,
    val onToggleAutoSync: (Boolean) -> Unit,
    val onToggleShaderCache: (Boolean) -> Unit,
    val onRefreshShaderCache: () -> Unit,
    val onClearShaderCache: () -> Unit,
    val onSuggestedExportName: () -> String,
    val onExportConfig: (Uri) -> Unit,
    val onImportConfig: (Uri) -> Unit,
    val onResetDefaults: () -> Unit,
    val onBuildReport: () -> String,
    val onOpenUrl: (String) -> Boolean,
    val onConsumeNotice: (Long) -> Unit
)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun SettingsScreen(
    state: PluginUiState,
    isActive: Boolean,
    actions: SettingsScreenActions
) {
    BackHandler(enabled = isActive, onBack = actions.onBack)

    val context = LocalContext.current
    val snackbarHostState = remember { SnackbarHostState() }
    val scope = rememberCoroutineScope()

    val reportCopiedMsg = stringResource(R.string.msg_report_copied)
    val reportClipLabel = stringResource(R.string.clipboard_report_label)
    val defaultsRestoredMsg = stringResource(R.string.msg_defaults_restored)
    val browserMissingMsg = stringResource(R.string.msg_browser_unavailable)

    val exportLauncher = rememberLauncherForActivityResult(
        contract = ActivityResultContracts.CreateDocument("application/json")
    ) { uri ->
        if (uri != null) {
            actions.onExportConfig(uri)
        }
    }

    val importLauncher = rememberLauncherForActivityResult(
        contract = ActivityResultContracts.OpenDocument()
    ) { uri ->
        if (uri != null) {
            actions.onImportConfig(uri)
        }
    }

    StatusNoticeEffect(
        notice = state.statusNotice,
        isActive = isActive,
        snackbarHostState = snackbarHostState,
        onConsumeNotice = actions.onConsumeNotice
    )

    val showToast: (String) -> Unit = remember(scope, snackbarHostState) {
        { message ->
            scope.launch {
                snackbarHostState.currentSnackbarData?.dismiss()
                snackbarHostState.showSnackbar(message)
            }
        }
    }
    val pickerMissingMsg = stringResource(R.string.error_file_picker_unavailable)
    var showClearDialog by rememberSaveable { mutableStateOf(false) }
    var showResetDialog by rememberSaveable { mutableStateOf(false) }
    val launchImport: () -> Unit = remember(importLauncher, showToast, pickerMissingMsg) {
        {
            runCatching { importLauncher.launch(arrayOf("*/*")) }
                .onFailure { showToast(pickerMissingMsg) }
        }
    }
    val launchExport: () -> Unit = remember(exportLauncher, actions, showToast, pickerMissingMsg) {
        {
            runCatching { exportLauncher.launch(actions.onSuggestedExportName()) }
                .onFailure { showToast(pickerMissingMsg) }
        }
    }

    val reportCopyFailedMsg = stringResource(R.string.msg_clipboard_failed)
    val copyReport: () -> Unit = remember(context, reportClipLabel, actions, showToast, reportCopiedMsg, reportCopyFailedMsg) {
        {
            val clipboard = context.getSystemService(Context.CLIPBOARD_SERVICE) as? ClipboardManager
            val copied = clipboard != null && runCatching {
                clipboard.setPrimaryClip(ClipData.newPlainText(reportClipLabel, actions.onBuildReport()))
            }.isSuccess
            showToast(if (copied) reportCopiedMsg else reportCopyFailedMsg)
        }
    }
    val onShowClearDialogChange: (Boolean) -> Unit = remember { { showClearDialog = it } }
    val onShowResetDialogChange: (Boolean) -> Unit = remember { { showResetDialog = it } }
    val onResetDefaults: () -> Unit = remember(actions, showToast, defaultsRestoredMsg) {
        {
            actions.onResetDefaults()
            showToast(defaultsRestoredMsg)
        }
    }
    val onShowBrowserMissing: () -> Unit = remember(showToast, browserMissingMsg) {
        { showToast(browserMissingMsg) }
    }

    val credits = remember {
        listOf(
            OpenSourceCredit(
                name = "JimVulkan / radv-xclipse",
                projectResId = R.string.credit_radv_xclipse_desc,
                url = "https://github.com/JimVulkan/radv-xclipse"
            ),
            OpenSourceCredit(
                name = "Mesa 3D (RADV & Zink)",
                projectResId = R.string.credit_mesa_desc,
                url = "https://gitlab.freedesktop.org/mesa/mesa"
            ),
            OpenSourceCredit(
                name = "AMD GPUOpen FidelityFX FSR 1.0",
                projectResId = R.string.credit_fsr_desc,
                url = "https://github.com/GPUOpen-Effects/FidelityFX-FSR"
            ),
            OpenSourceCredit(
                name = "ZalithLauncher / RendererPlugin-v2",
                projectResId = R.string.credit_zalith_desc,
                url = "https://github.com/ZalithLauncher/RendererPlugin-v2"
            ),
            OpenSourceCredit(
                name = "FCL-Team / FoldCraftLauncher",
                projectResId = R.string.credit_fcl_desc,
                url = "https://github.com/FCL-Team/FoldCraftLauncher"
            ),
            OpenSourceCredit(
                name = "Vera-Firefly / FCL-Mesa-Plugin",
                projectResId = R.string.credit_vera_desc,
                url = "https://github.com/Vera-Firefly/FCL-Mesa-Plugin"
            ),
            OpenSourceCredit(
                name = "GoyDevv / IronizedZink",
                projectResId = R.string.credit_ironized_desc,
                url = "https://github.com/GoyDevv/IronizedZink"
            ),
            OpenSourceCredit(
                name = "Khronos Group (Vulkan & glslang)",
                projectResId = R.string.credit_khronos_desc,
                url = "https://github.com/KhronosGroup/glslang"
            ),
            OpenSourceCredit(
                name = "AndroidX Jetpack Compose & Material 3",
                projectResId = R.string.credit_jetpack_desc,
                url = "https://developer.android.com/compose"
            )
        )
    }

    val scrollBehavior = TopAppBarDefaults.pinnedScrollBehavior()
    val layoutDirection = LocalLayoutDirection.current

    Scaffold(
        modifier = Modifier.nestedScroll(scrollBehavior.nestedScrollConnection),
        contentWindowInsets = WindowInsets.safeDrawing,
        containerColor = MaterialTheme.colorScheme.background,
        snackbarHost = { SnackbarHost(snackbarHostState) },
        topBar = {
            TopAppBar(
                scrollBehavior = scrollBehavior,
                windowInsets = WindowInsets.safeDrawing.only(
                    WindowInsetsSides.Horizontal + WindowInsetsSides.Top
                ),
                colors = TopAppBarDefaults.topAppBarColors(
                    containerColor = MaterialTheme.colorScheme.background,
                    scrolledContainerColor = MaterialTheme.colorScheme.surfaceContainerLow
                ),
                navigationIcon = {
                    IconButton(
                        onClick = actions.onBack,
                        modifier = Modifier.size(48.dp)
                    ) {
                        Icon(
                            imageVector = Icons.AutoMirrored.Rounded.ArrowBack,
                            contentDescription = stringResource(R.string.action_back)
                        )
                    }
                },
                title = {
                    Text(
                        text = stringResource(R.string.settings_title),
                        style = MaterialTheme.typography.titleLarge,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                }
            )
        }
    ) { innerPadding ->
        BoxWithConstraints(
            modifier = Modifier
                .fillMaxSize()
                .padding(
                    start = innerPadding.calculateStartPadding(layoutDirection),
                    end = innerPadding.calculateEndPadding(layoutDirection),
                    top = innerPadding.calculateTopPadding()
                )
                .consumeWindowInsets(innerPadding)
        ) {
            val metrics = AdaptiveLayoutMetrics.fromMaxWidth(maxWidth)
            val bottomPad = innerPadding.calculateBottomPadding() + 28.dp

            Box(
                modifier = Modifier.fillMaxSize(),
                contentAlignment = Alignment.TopCenter
            ) {
                LazyColumn(
                    modifier = Modifier
                        .widthIn(max = metrics.maxContentWidth)
                        .fillMaxSize(),
                    contentPadding = PaddingValues(
                        start = metrics.horizontalPadding,
                        end = metrics.horizontalPadding,
                        top = 12.dp,
                        bottom = bottomPad
                    ),
                    verticalArrangement = Arrangement.spacedBy(16.dp)
                ) {
                    val appearanceCard: @Composable () -> Unit = {
                        AppearanceSectionCard(
                            appLanguage = state.appLanguage,
                            themeMode = state.themeMode,
                            useDynamicColor = state.useDynamicColor,
                            onSelectLanguage = actions.onSelectLanguage,
                            onSelectThemeMode = actions.onSelectThemeMode,
                            onToggleDynamicColor = actions.onToggleDynamicColor
                        )
                    }
                    val shaderCacheCard: @Composable () -> Unit = {
                        ShaderCacheSectionCard(
                            shaderCache = state.shaderCache,
                            shaderCacheEnabled = state.config.shaderCacheEnabled,
                            appLanguage = state.appLanguage,
                            showClearDialog = showClearDialog,
                            onShowClearDialogChange = onShowClearDialogChange,
                            onToggleShaderCache = actions.onToggleShaderCache,
                            onRefreshShaderCache = actions.onRefreshShaderCache,
                            onClearShaderCache = actions.onClearShaderCache
                        )
                    }
                    val syncDiagnosticsCard: @Composable () -> Unit = {
                        SyncDiagnosticsSectionCard(
                            syncStatus = state.syncStatus,
                            isProbing = state.isProbing,
                            showResetDialog = showResetDialog,
                            onShowResetDialogChange = onShowResetDialogChange,
                            onToggleAutoSync = actions.onToggleAutoSync,
                            onSyncNow = actions.onSyncNow,
                            onCopyReport = copyReport,
                            onImportClick = launchImport,
                            onExportClick = launchExport,
                            onResetDefaults = onResetDefaults
                        )
                    }
                    val updatesCard: @Composable () -> Unit = {
                        UpdatesSectionCard(
                            usePrereleaseUpdates = state.usePrereleaseUpdates,
                            isCheckingUpdate = state.isCheckingUpdate,
                            onTogglePrerelease = actions.onTogglePrerelease,
                            onCheckUpdates = actions.onCheckUpdates
                        )
                    }
                    val aboutCard: @Composable () -> Unit = {
                        AboutSectionCard(
                            onOpenUrl = actions.onOpenUrl,
                            onShowBrowserMissing = onShowBrowserMissing
                        )
                    }
                    val creditsCard: @Composable () -> Unit = {
                        AcknowledgementsSectionCard(
                            credits = credits,
                            onOpenUrl = actions.onOpenUrl,
                            onShowBrowserMissing = onShowBrowserMissing
                        )
                    }

                    if (metrics.isTwoPane) {
                        item(key = "two_pane_settings") {
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                horizontalArrangement = Arrangement.spacedBy(16.dp),
                                verticalAlignment = Alignment.Top
                            ) {
                                Column(
                                    modifier = Modifier.weight(1f),
                                    verticalArrangement = Arrangement.spacedBy(16.dp)
                                ) {
                                    appearanceCard()
                                    shaderCacheCard()
                                    syncDiagnosticsCard()
                                }
                                Column(
                                    modifier = Modifier.weight(1f),
                                    verticalArrangement = Arrangement.spacedBy(16.dp)
                                ) {
                                    updatesCard()
                                    aboutCard()
                                    creditsCard()
                                }
                            }
                        }
                    } else {
                        item(key = "appearance") { appearanceCard() }
                        item(key = "shader_cache") { shaderCacheCard() }
                        item(key = "sync_diag") { syncDiagnosticsCard() }
                        item(key = "updates") { updatesCard() }
                        item(key = "about") { aboutCard() }
                        item(key = "credits") { creditsCard() }
                    }
                }
            }
        }
    }
}
