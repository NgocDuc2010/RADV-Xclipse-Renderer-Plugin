package com.radvxclipse.renderer

import com.radvxclipse.renderer.data.ConfigFlagUtils
import com.radvxclipse.renderer.data.UpdateRepository
import com.radvxclipse.renderer.model.BackendMode
import com.radvxclipse.renderer.model.MinecraftProfile
import com.radvxclipse.renderer.model.PbbMode
import com.radvxclipse.renderer.model.PluginConfig
import com.radvxclipse.renderer.model.PresentMode
import com.radvxclipse.renderer.model.VrsMode
import com.radvxclipse.renderer.model.XclipseModel
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class CoreLogicUnitTest {

    @Test
    fun canonicalApkRanksAboveVariantsAndSkipsDebugInRelease() {
        val canonical = UpdateRepository.selectBestApkScore("RADV-Xclipse-2.0.0-arm64-v8a.apk", allowDebug = false)
        val canonicalRc = UpdateRepository.selectBestApkScore("RADV-Xclipse-2.0.0-rc1-arm64-v8a.apk", allowDebug = false)
        val canonicalCanary = UpdateRepository.selectBestApkScore("RADV-Xclipse-2.0.0-canary.1-arm64-v8a.apk", allowDebug = false)
        val canonicalNightly = UpdateRepository.selectBestApkScore("RADV-Xclipse-2.0.0-nightly-20261231-arm64-v8a.apk", allowDebug = false)
        val variant = UpdateRepository.selectBestApkScore("RADV-Xclipse-2.0.0-Custom-arm64-v8a.apk", allowDebug = false)
        val genericArm64 = UpdateRepository.selectBestApkScore("plugin-arm64-v8a.apk", allowDebug = false)
        val debugApk = UpdateRepository.selectBestApkScore("RADV-Xclipse-2.0.0-arm64-v8a-debug.apk", allowDebug = false)
        assertEquals(5, canonical)
        assertEquals(5, canonicalRc)
        assertEquals(5, canonicalCanary)
        assertEquals(5, canonicalNightly)
        assertEquals(4, variant)
        assertEquals(3, genericArm64)
        assertEquals(-1, debugApk)
        assertTrue(canonical > variant)
    }

    @Test
    fun migrateLegacyPerftestStripsObsoleteFlagsAndRespectsFallbackFlag() {
        assertEquals("nircache", ConfigFlagUtils.migrateLegacyPerftest("gpl,bolist,transfer_queue", true))
        assertEquals("", ConfigFlagUtils.migrateLegacyPerftest("gpl,bolist,transfer_queue", false))
        assertEquals("sam", ConfigFlagUtils.migrateLegacyPerftest("nosam,sam,gpl", false))
        assertEquals("nircache,dccmsaa", ConfigFlagUtils.migrateLegacyPerftest("nircache,transfer_queue,dccmsaa", true))
    }

    @Test
    fun pbbModeParsesBoolAliasesAndNumericValues() {
        assertEquals(PbbMode.FORCE_ON, PbbMode.fromCfg("1"))
        assertEquals(PbbMode.FORCE_ON, PbbMode.fromCfg("true"))
        assertEquals(PbbMode.FORCE_ON, PbbMode.fromCfg("ON"))
        assertEquals(PbbMode.UPSTREAM, PbbMode.fromCfg("0"))
        assertEquals(PbbMode.UPSTREAM, PbbMode.fromCfg("false"))
        assertEquals(PbbMode.UPSTREAM, PbbMode.fromCfg("off"))
        assertEquals(PbbMode.AUTO, PbbMode.fromCfg("auto"))
        assertEquals(PbbMode.AUTO, PbbMode.fromCfg("unknown"))
    }

    @Test
    fun xclipseDetectionCoversAllSevenModelsAndExynosNumbers() {
        assertEquals(XclipseModel.XCLIPSE_530, XclipseModel.detect("radv titan", "", ""))
        assertEquals(XclipseModel.XCLIPSE_540, XclipseModel.detect("", "", "", socProps = "exynos8855"))
        assertEquals(XclipseModel.XCLIPSE_550, XclipseModel.detect("", "", "", socProps = "s5e8865"))
        assertEquals(XclipseModel.XCLIPSE_920, XclipseModel.detect("", "", "", socProps = "exynos9935"))
        assertEquals(XclipseModel.XCLIPSE_940, XclipseModel.detect("", "", "", socProps = "exynos2400e"))
        assertEquals(XclipseModel.XCLIPSE_950, XclipseModel.detect("", "", "", socProps = "exynos9955"))
        assertEquals(XclipseModel.XCLIPSE_960, XclipseModel.detect("radv juno", "", ""))
    }

    @Test
    fun v200PresetsEnableMeshEverywhereAndPreserve920PaceAnd960AutoPbb() {
        val xclipseModels = XclipseModel.entries.filter { it.isXclipse }
        assertEquals(7, xclipseModels.size)
        for (m in xclipseModels) {
            val rec = m.recommendedPreset()
            assertTrue("Expected mesh enabled for $m", rec.meshShadersEnabled)
            val maxFps = m.minecraftProfileConfig(MinecraftProfile.MAX_FPS, rec)
            assertEquals(PresentMode.MAILBOX, maxFps.presentMode)
            assertEquals(VrsMode.VRS_2X1, maxFps.vrsMode)
            assertEquals(PbbMode.AUTO, maxFps.pbbMode)
            assertEquals(m == XclipseModel.XCLIPSE_920, maxFps.paceEnabled)
            val nativeVulkanMax = m.minecraftProfileConfig(
                MinecraftProfile.MAX_FPS,
                PluginConfig(backendMode = BackendMode.NATIVE_VULKAN)
            )
            assertEquals(BackendMode.NATIVE_VULKAN, nativeVulkanMax.backendMode)
            assertFalse("Expected FSR disabled for MAX_FPS on NATIVE_VULKAN ($m)", nativeVulkanMax.fsrEnabled)
        }
        assertFalse(XclipseModel.NON_XCLIPSE.recommendedPreset().meshShadersEnabled)
    }
}
