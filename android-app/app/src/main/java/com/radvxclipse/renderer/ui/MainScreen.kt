package com.radvxclipse.renderer.ui

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.expandVertically
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.shrinkVertically
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.WindowInsetsSides
import androidx.compose.foundation.layout.asPaddingValues
import androidx.compose.foundation.layout.calculateEndPadding
import androidx.compose.foundation.layout.calculateStartPadding
import androidx.compose.foundation.layout.consumeWindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.ime
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Refresh
import androidx.compose.material.icons.rounded.Settings
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilledTonalIconButton
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.material3.TopAppBarState
import androidx.compose.material3.rememberTopAppBarState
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
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.platform.LocalResources
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.radvxclipse.renderer.R
import com.radvxclipse.renderer.model.BackendMode
import com.radvxclipse.renderer.model.DriverLogLevel
import com.radvxclipse.renderer.model.FsrPreset
import com.radvxclipse.renderer.model.GlVersionOverride
import com.radvxclipse.renderer.model.MinecraftProfile
import com.radvxclipse.renderer.model.PbbMode
import com.radvxclipse.renderer.model.PresentMode
import com.radvxclipse.renderer.model.VrsMode
import com.radvxclipse.renderer.ui.components.AdaptiveLayoutMetrics
import com.radvxclipse.renderer.ui.components.StatusNoticeEffect
import com.radvxclipse.renderer.ui.home.ConfigurationCard
import com.radvxclipse.renderer.ui.home.DriverComponentsCard
import com.radvxclipse.renderer.ui.home.FsrControlCard
import com.radvxclipse.renderer.ui.home.GpuInfoCard
import kotlinx.coroutines.launch

@Immutable
data class MainScreenActions(
    val onRefreshProbe: () -> Unit,
    val onOpenSettings: () -> Unit,
    val onApplyRecommended: () -> Unit,
    val onApplyProfile: (MinecraftProfile) -> Unit,
    val onBackendModeChange: (BackendMode) -> Unit,
    val onPresentModeChange: (PresentMode) -> Unit,
    val onGlVersionChange: (GlVersionOverride) -> Unit,
    val onVrsModeChange: (VrsMode) -> Unit,
    val onToggleSafeRt: (Boolean) -> Unit,
    val onToggleNopf: (Boolean) -> Unit,
    val onTogglePace: (Boolean) -> Unit,
    val onToggleMeshShaders: (Boolean) -> Unit,
    val onPbbModeChange: (PbbMode) -> Unit,
    val onToggleBc6h: (Boolean) -> Unit,
    val onDriverLogLevelChange: (DriverLogLevel) -> Unit,
    val onTogglePerfTelemetry: (Boolean) -> Unit,
    val onTogglePerftestFlag: (String) -> Unit,
    val onPerftestChange: (String) -> Unit,
    val onToggleRadvDebugFlag: (String) -> Unit,
    val onRadvDebugChange: (String) -> Unit,
    val onToggleZinkDebugFlag: (String) -> Unit,
    val onZinkDebugChange: (String) -> Unit,
    val onToggleFsr: (Boolean) -> Unit,
    val onSelectPreset: (FsrPreset) -> Unit,
    val onCustomScaleChange: (Float) -> Unit,
    val onSharpnessChange: (Float) -> Unit,
    val onToggleFp16: (Boolean) -> Unit,
    val onConsumeNotice: (Long) -> Unit
)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun MainScreen(
    state: PluginUiState,
    listState: LazyListState,
    topAppBarState: TopAppBarState = rememberTopAppBarState(),
    isActive: Boolean,
    actions: MainScreenActions
) {
    val snackbarHostState = remember { SnackbarHostState() }
    val scope = rememberCoroutineScope()
    val resources = LocalResources.current
    val refreshingDesc = stringResource(R.string.msg_refreshing)
    var advancedExpanded by rememberSaveable { mutableStateOf(false) }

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

    val scrollBehavior = TopAppBarDefaults.pinnedScrollBehavior(topAppBarState)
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
                title = {
                    Column(verticalArrangement = Arrangement.spacedBy(1.dp)) {
                        Text(
                            text = stringResource(R.string.app_name),
                            style = MaterialTheme.typography.titleLarge,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis
                        )
                        Text(
                            text = stringResource(R.string.app_subtitle),
                            style = MaterialTheme.typography.labelSmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis
                        )
                    }
                },
                actions = {
                    FilledTonalIconButton(
                        onClick = actions.onRefreshProbe,
                        enabled = !state.isRefreshing && !state.isProbing,
                        modifier = Modifier.size(48.dp)
                    ) {
                        if (state.isRefreshing) {
                            CircularProgressIndicator(
                                modifier = Modifier
                                    .size(18.dp)
                                    .semantics { contentDescription = refreshingDesc },
                                strokeWidth = 2.dp
                            )
                        } else {
                            Icon(
                                imageVector = Icons.Rounded.Refresh,
                                contentDescription = stringResource(R.string.action_refresh_probe)
                            )
                        }
                    }
                    Spacer(modifier = Modifier.width(8.dp))
                    FilledTonalIconButton(
                        onClick = actions.onOpenSettings,
                        modifier = Modifier.size(48.dp)
                    ) {
                        Icon(
                            imageVector = Icons.Rounded.Settings,
                            contentDescription = stringResource(R.string.action_open_settings)
                        )
                    }
                    Spacer(modifier = Modifier.width(12.dp))
                }
            )
        }
    ) { innerPadding ->
        val imeBottom = WindowInsets.ime.asPaddingValues().calculateBottomPadding()
        BoxWithConstraints(
            modifier = Modifier
                .fillMaxSize()
                .padding(
                    start = innerPadding.calculateStartPadding(layoutDirection),
                    end = innerPadding.calculateEndPadding(layoutDirection),
                    top = innerPadding.calculateTopPadding(),
                    bottom = imeBottom
                )
                .consumeWindowInsets(innerPadding)
        ) {
            val metrics = AdaptiveLayoutMetrics.fromMaxWidth(maxWidth)
            val bottomPad = (innerPadding.calculateBottomPadding() - imeBottom).coerceAtLeast(0.dp) + 28.dp

            Column(modifier = Modifier.fillMaxSize()) {
                AnimatedVisibility(
                    visible = state.isRefreshing || state.isProbing,
                    enter = fadeIn() + expandVertically(),
                    exit = fadeOut() + shrinkVertically()
                ) {
                    Surface(
                        color = MaterialTheme.colorScheme.surfaceContainerLow,
                        modifier = Modifier.fillMaxWidth()
                    ) {
                        Column {
                            LinearProgressIndicator(modifier = Modifier.fillMaxWidth())
                            Text(
                                text = stringResource(
                                    if (state.isRefreshing) R.string.msg_refreshing else R.string.msg_detecting_gpu
                                ),
                                style = MaterialTheme.typography.labelSmall,
                                color = MaterialTheme.colorScheme.primary,
                                modifier = Modifier.padding(horizontal = metrics.horizontalPadding, vertical = 6.dp)
                            )
                        }
                    }
                }

                val onAdvancedExpandedChange = remember { { expanded: Boolean -> advancedExpanded = expanded } }
                val onApplyRecommended = remember(actions, showToast, resources) {
                    { target: String ->
                        actions.onApplyRecommended()
                        showToast(resources.getString(R.string.msg_recommended_applied, target))
                    }
                }
                val onApplyProfile = remember(actions, showToast, resources) {
                    { profile: MinecraftProfile, label: String ->
                        actions.onApplyProfile(profile)
                        showToast(resources.getString(R.string.msg_profile_applied, label))
                    }
                }
                Box(
                    modifier = Modifier.fillMaxSize(),
                    contentAlignment = Alignment.TopCenter
                ) {
                    LazyColumn(
                        state = listState,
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
                        val gpuInfoCard: @Composable () -> Unit = {
                            GpuInfoCard(
                                hardware = state.hardware,
                                backendMode = state.config.backendMode,
                                glVersionOverride = state.config.glVersionOverride,
                                safeRtEnabled = state.config.safeRtEnabled,
                                isProbing = state.isProbing
                            )
                        }
                        val driverComponentsCard: @Composable () -> Unit = {
                            DriverComponentsCard(
                                hardware = state.hardware,
                                isProbing = state.isProbing
                            )
                        }
                        val configurationCard: @Composable () -> Unit = {
                            ConfigurationCard(
                                hardware = state.hardware,
                                config = state.config,
                                isProbing = state.isProbing,
                                advancedExpanded = advancedExpanded,
                                onAdvancedExpandedChange = onAdvancedExpandedChange,
                                onApplyRecommended = onApplyRecommended,
                                onApplyProfile = onApplyProfile,
                                onBackendModeChange = actions.onBackendModeChange,
                                onPresentModeChange = actions.onPresentModeChange,
                                onGlVersionChange = actions.onGlVersionChange,
                                onVrsModeChange = actions.onVrsModeChange,
                                onToggleSafeRt = actions.onToggleSafeRt,
                                onToggleNopf = actions.onToggleNopf,
                                onTogglePace = actions.onTogglePace,
                                onToggleMeshShaders = actions.onToggleMeshShaders,
                                onPbbModeChange = actions.onPbbModeChange,
                                onToggleBc6h = actions.onToggleBc6h,
                                onDriverLogLevelChange = actions.onDriverLogLevelChange,
                                onTogglePerfTelemetry = actions.onTogglePerfTelemetry,
                                onTogglePerftestFlag = actions.onTogglePerftestFlag,
                                onPerftestChange = actions.onPerftestChange,
                                onToggleRadvDebugFlag = actions.onToggleRadvDebugFlag,
                                onRadvDebugChange = actions.onRadvDebugChange,
                                onToggleZinkDebugFlag = actions.onToggleZinkDebugFlag,
                                onZinkDebugChange = actions.onZinkDebugChange
                            )
                        }
                        val fsrControlCard: @Composable () -> Unit = {
                            FsrControlCard(
                                hardware = state.hardware,
                                config = state.config,
                                isProbing = state.isProbing,
                                onToggleFsr = actions.onToggleFsr,
                                onSelectPreset = actions.onSelectPreset,
                                onCustomScaleChange = actions.onCustomScaleChange,
                                onSharpnessChange = actions.onSharpnessChange,
                                onToggleFp16 = actions.onToggleFp16
                            )
                        }

                        if (metrics.isTwoPane) {
                            item(key = "two_pane_main") {
                                Row(
                                    modifier = Modifier.fillMaxWidth(),
                                    horizontalArrangement = Arrangement.spacedBy(16.dp),
                                    verticalAlignment = Alignment.Top
                                ) {
                                    Column(
                                        modifier = Modifier.weight(0.95f),
                                        verticalArrangement = Arrangement.spacedBy(16.dp)
                                    ) {
                                        gpuInfoCard()
                                        driverComponentsCard()
                                    }
                                    Column(
                                        modifier = Modifier.weight(1.05f),
                                        verticalArrangement = Arrangement.spacedBy(16.dp)
                                    ) {
                                        configurationCard()
                                        fsrControlCard()
                                    }
                                }
                            }
                        } else {
                            item(key = "gpu_info") { gpuInfoCard() }
                            item(key = "driver_components") { driverComponentsCard() }
                            item(key = "configuration") { configurationCard() }
                            item(key = "fsr_control") { fsrControlCard() }
                        }
                    }
                }
            }
        }
    }
}
