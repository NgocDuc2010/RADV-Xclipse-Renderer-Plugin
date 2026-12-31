import com.android.build.api.artifact.SingleArtifact
import com.launchers_plugin.renderer.buildscript.buildEnvs
import com.launchers_plugin.renderer.buildscript.buildJsonValue
import com.launchers_plugin.renderer.buildscript.legacyManifest
import com.launchers_plugin.renderer.buildscript.nativePath
import com.launchers_plugin.renderer.buildscript.renderer
import java.io.File
import java.io.RandomAccessFile
import java.nio.ByteBuffer
import java.nio.ByteOrder
import org.jetbrains.kotlin.gradle.dsl.JvmTarget

plugins {
    id("com.launchers_plugin.renderer.dsl")
    alias(libs.plugins.android.application)
    alias(libs.plugins.kotlin.compose)
}

fun isElf16KbAligned(file: File): Boolean {
    if (!file.isFile || file.length() < 64L) return false
    return runCatching {
        RandomAccessFile(file, "r").use { raf ->
            val fileLen = raf.length()
            val hdr = ByteArray(64)
            raf.readFully(hdr)
            if (hdr[0] != 0x7F.toByte() || hdr[1] != 'E'.code.toByte() ||
                hdr[2] != 'L'.code.toByte() || hdr[3] != 'F'.code.toByte()
            ) return false
            if (hdr[4].toInt() != 2 || hdr[5].toInt() != 1) return false // ELF64 LSB

            val hdrBuf = ByteBuffer.wrap(hdr).order(ByteOrder.LITTLE_ENDIAN)
            val eType = hdrBuf.getShort(16).toInt() and 0xFFFF
            val eMachine = hdrBuf.getShort(18).toInt() and 0xFFFF
            if (eType != 3 || eMachine != 183) return false // ET_DYN / EM_AARCH64

            val ePhoff = hdrBuf.getLong(32)
            val ePhentsize = hdrBuf.getShort(54).toInt() and 0xFFFF
            val ePhnum = hdrBuf.getShort(56).toInt() and 0xFFFF
            val tableSize = ePhentsize.toLong() * ePhnum.toLong()
            if (ePhentsize < 56 || ePhnum <= 0 || ePhoff < 0L || tableSize > 4L * 1024L * 1024L ||
                tableSize > fileLen || ePhoff > fileLen - tableSize
            ) return false

            val phBytes = ByteArray(tableSize.toInt())
            raf.seek(ePhoff)
            raf.readFully(phBytes)

            val phBuf = ByteBuffer.wrap(phBytes).order(ByteOrder.LITTLE_ENDIAN)
            var loadCount = 0
            for (i in 0 until ePhnum) {
                val base = i * ePhentsize
                val pType = phBuf.getInt(base)
                if (pType == 1) { // PT_LOAD
                    loadCount++
                    val pOffset = phBuf.getLong(base + 8)
                    val pVaddr = phBuf.getLong(base + 16)
                    val pAlign = phBuf.getLong(base + 48)
                    if (pAlign < 0x4000L || (pAlign and 0x3FFFL) != 0L ||
                        (pAlign and (pAlign - 1L)) != 0L ||
                        (pOffset and 0x3FFFL) != (pVaddr and 0x3FFFL)
                    ) {
                        return false
                    }
                }
            }
            loadCount > 0
        }
    }.getOrDefault(false)
}

val prebuiltArm64Dir = rootProject.layout.projectDirectory.dir("../prebuilt/arm64-v8a")
val prebuiltZinkDir = prebuiltArm64Dir.dir("zink")
val stagedJniLibsArm64Dir = layout.projectDirectory.dir("src/main/jniLibs/arm64-v8a")

val coreRequiredLibs = setOf("libvulkan_radv_fsr.so", "libvulkan_radeon.so")

fun hasAlignedPrebuiltSo(name: String): Boolean {
    val primary = prebuiltArm64Dir.file(name).asFile
    if (isElf16KbAligned(primary)) return true
    val zink = prebuiltZinkDir.file(name).asFile
    return isElf16KbAligned(zink)
}

val hasAlignedZink: Boolean = run {
    val zinkDir = prebuiltZinkDir.asFile
    val zinkSos = if (zinkDir.isDirectory) {
        zinkDir.listFiles { f -> f.isFile && f.name.endsWith(".so") }.orEmpty()
    } else {
        emptyArray()
    }
    val allZinkSosAligned = zinkSos.all { isElf16KbAligned(it) }
    allZinkSosAligned &&
        hasAlignedPrebuiltSo("libOSMesa.so") &&
        hasAlignedPrebuiltSo("libEGLBridge.so")
}

val stagePrebuiltJniLibs by tasks.registering(Sync::class) {
    duplicatesStrategy = DuplicatesStrategy.EXCLUDE
    doFirst {
        for (req in coreRequiredLibs) {
            val f = prebuiltArm64Dir.file(req).asFile
            if (!f.isFile) {
                throw GradleException("[16KB-Gate] Missing required prebuilt library: ${f.absolutePath}")
            }
            if (!isElf16KbAligned(f)) {
                throw GradleException("[16KB-Gate] Required library is not 16 KB ELF aligned: ${f.absolutePath}")
            }
        }
    }
    from(prebuiltArm64Dir) {
        include("*.so")
        exclude { details ->
            val ok = isElf16KbAligned(details.file)
            if (!ok) {
                if (details.name in coreRequiredLibs) {
                    throw GradleException("[16KB-Gate] Required library is not 16 KB ELF aligned: ${details.name}")
                }
                logger.lifecycle("[16KB-Gate] Skipping optional non-16KB-aligned prebuilt: ${details.name}")
            }
            !ok
        }
    }
    if (hasAlignedZink && prebuiltZinkDir.asFile.exists()) {
        from(prebuiltZinkDir) {
            include("*.so")
            exclude { details ->
                val ok = isElf16KbAligned(details.file)
                if (!ok) {
                    logger.lifecycle("[16KB-Gate] Skipping non-16KB-aligned prebuilt: ${details.name}")
                }
                !ok
            }
        }
    }
    into(stagedJniLibsArm64Dir)
}

tasks.matching { it.name == "preBuild" }.configureEach {
    dependsOn(stagePrebuiltJniLibs)
}

val resolvedRendererId = if (hasAlignedZink) "vulkan_zink" else "opengles3_desktopgl_zink_kopper"
val resolvedGlPath = if (hasAlignedZink) nativePath("libOSMesa.so") else "libEGL_mesa.so"
val resolvedEglPath = if (hasAlignedZink) nativePath("libEGLBridge.so") else "libEGL_mesa.so"
val resolvedLegacyGlLib = if (hasAlignedZink) "/libOSMesa.so" else "libEGL_mesa.so"
val resolvedLegacyEglLib = if (hasAlignedZink) "/libEGLBridge.so" else "libEGL_mesa.so"
val appId = "com.radvxclipse.renderer"
val cfgMediaPath = "/sdcard/Android/media/$appId/radv_fsr.cfg"

android {
    namespace = appId
    compileSdk = 35
    ndkVersion = "29.0.14206865"

    defaultConfig {
        applicationId = appId
        minSdk = 26
        targetSdk = 35
        versionCode = 200
        versionName = "2.0.0"

        buildConfigField("String", "GITHUB_REPO", "\"NgocDuc2010/RADV-Xclipse-Renderer-Plugin\"")

        ndk {
            abiFilters += "arm64-v8a"
        }

        externalNativeBuild {
            cmake {
                cppFlags += "-std=c++20"
                arguments += listOf("-DANDROID_STL=c++_static")
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.31.6"
        }
    }

    buildFeatures {
        resValues = true
        compose = true
        buildConfig = true
    }

    packaging {
        jniLibs {
            useLegacyPackaging = true
        }
    }

    bundle {
        language {
            enableSplit = false
        }
    }

    val releaseKeystorePath = providers.gradleProperty("RADV_KEYSTORE_FILE")
        .orElse(providers.environmentVariable("RADV_KEYSTORE_FILE"))
        .orNull
    val releaseKeystorePassword = providers.gradleProperty("RADV_KEYSTORE_PASSWORD")
        .orElse(providers.environmentVariable("RADV_KEYSTORE_PASSWORD"))
        .orNull
    val releaseKeyAlias = providers.gradleProperty("RADV_KEY_ALIAS")
        .orElse(providers.environmentVariable("RADV_KEY_ALIAS"))
        .orNull
    val releaseKeyPassword = providers.gradleProperty("RADV_KEY_PASSWORD")
        .orElse(providers.environmentVariable("RADV_KEY_PASSWORD"))
        .orNull
    val releaseKeystoreFileConfigured = !releaseKeystorePath.isNullOrBlank()
    if (releaseKeystoreFileConfigured && !file(releaseKeystorePath!!).isFile) {
        throw GradleException("RADV_KEYSTORE_FILE points to a missing file: $releaseKeystorePath")
    }
    val hasReleaseSigning = releaseKeystoreFileConfigured &&
        !releaseKeystorePassword.isNullOrBlank() &&
        !releaseKeyAlias.isNullOrBlank() &&
        !releaseKeyPassword.isNullOrBlank()
    val requireReleaseSigning = providers.gradleProperty("RADV_REQUIRE_RELEASE_SIGNING")
        .orElse(providers.environmentVariable("RADV_REQUIRE_RELEASE_SIGNING"))
        .orNull
        ?.equals("true", ignoreCase = true) == true
    if (!hasReleaseSigning) {
        if (requireReleaseSigning) {
            throw GradleException("RADV_REQUIRE_RELEASE_SIGNING=true but RADV_KEYSTORE_* credentials are missing.")
        }
        logger.warn("[Signing] RADV_KEYSTORE_* not configured; release APK is signed with debug key.")
    }

    signingConfigs {
        if (hasReleaseSigning) {
            create("release") {
                storeFile = file(releaseKeystorePath!!)
                storePassword = releaseKeystorePassword
                keyAlias = releaseKeyAlias
                keyPassword = releaseKeyPassword
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            signingConfig = if (hasReleaseSigning) {
                signingConfigs.getByName("release")
            } else {
                signingConfigs.getByName("debug")
            }
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
        }
        val sharedStaticEnv: Map<String, String> = linkedMapOf(
            "MESA_LOADER_DRIVER_OVERRIDE" to "zink",
            "GALLIUM_DRIVER" to "zink",
            "LIBGL_ES" to "3",
            "LIBGL_KOPPER_DRI2" to "1",
            "MESA_GL_VERSION_OVERRIDE" to "4.6",
            "MESA_GLSL_VERSION_OVERRIDE" to "460",
            "MESA_SHADER_CACHE_DISABLE" to "0",
            "MESA_SHADER_CACHE_MAX_SIZE" to "1G",
            "MESA_DISK_CACHE_SINGLE_FILE" to "1",
            "MESA_DISK_CACHE_COMBINE_RW_WITH_RO_FOZ" to "1",
            "force_glsl_extensions_warn" to "true",
            "allow_higher_compat_version" to "true",
            "allow_glsl_extension_directive_midshader" to "true",
            "allow_glsl_compat_shaders" to "true",
            "RADV_BACKEND_MODE" to "auto",
            "MESA_VK_WSI_PRESENT_MODE" to "mailbox",
            "RADV_PERFTEST" to "auto",
            "RADV_FSR_ENABLE" to "1",
            "RADV_FSR_SCALE" to "auto",
            "RADV_FSR_SHARPNESS" to "auto",
            "RADV_FSR_FP16" to "1",
            "RADV_XCLIPSE_VRS" to "off",
            "RADV_XCLIPSE_SAFE_RT" to "auto",
            "RADV_XCLIPSE_PACE" to "auto",
            "RADV_XCLIPSE_NOPF" to "auto",
            "RADV_XCLIPSE_MESH" to "auto",
            "RADV_XCLIPSE_PBB" to "auto",
            "RADV_FSR_CFG_PATH" to cfgMediaPath
        )

        configureEach {
            resValue("string", "config", buildJsonValue {
                renderer(
                    displayName = "RADV-Xclipse",
                    rendererId = resolvedRendererId,
                    rendererGLPath = resolvedGlPath,
                    rendererEGLPath = resolvedEglPath,
                    dlopenLibPaths = if (hasAlignedZink) {
                        listOf(
                            nativePath("libOSMesa.so"),
                            nativePath("libEGLBridge.so")
                        )
                    } else {
                        emptyList()
                    },
                    env = buildEnvs {
                        normal("DRIVER_PATH", nativePath(""))
                        normal("DRIVER_LIB", "libvulkan_radv_fsr.so")
                        normal("DRIVER_GPU", "any")
                        normal("POJAV_ZINK_PREFER_SYSTEM_DRIVER", "0")
                        normal("VULKAN_DRIVER", nativePath("libvulkan_radv_fsr.so"))
                        normal("ZINK_VULKAN_DRIVER", nativePath("libvulkan_radv_fsr.so"))
                        normal("RADV_FSR_BACKEND_LIB", nativePath("libvulkan_radeon.so"))
                        if (hasAlignedZink) {
                            normal("LIB_MESA_NAME", nativePath("libOSMesa.so"))
                            normal("LIB_EGL_NAME", nativePath("libEGLBridge.so"))
                        } else {
                            normal("SDL_EGL_LIBRARY", "libEGL_mesa.so")
                            normal("POJAVEXEC_EGL", "libEGL_mesa.so")
                            normal("MESA_ANDROID_NO_KMS_SWRAST", "1")
                        }
                        sharedStaticEnv.forEach { (k, v) -> normal(k, v) }
                    },
                    minMCVer = null,
                    maxMCVer = null
                )
            })

            manifestPlaceholders.putAll(legacyManifest {
                displayName = "RADV-Xclipse"
                rendererName = "RADV-Xclipse"
                rendererLib = resolvedLegacyGlLib
                eglLib = resolvedLegacyEglLib
                minMCVer = ""
                maxMCVer = ""

                val sharedLegacyEnv: MutableMap<String, String>.() -> Unit = {
                    put("POJAV_RENDERER", resolvedRendererId)
                    if (hasAlignedZink) {
                        put("DLOPEN", "libOSMesa.so,libEGLBridge.so")
                        put("LIB_MESA_NAME", "libOSMesa.so")
                        put("LIB_EGL_NAME", "libEGLBridge.so")
                    } else {
                        put("SDL_EGL_LIBRARY", "libEGL_mesa.so")
                        put("POJAVEXEC_EGL", "libEGL_mesa.so")
                        put("MESA_ANDROID_NO_KMS_SWRAST", "1")
                    }
                    put("DRIVER_LIB", "libvulkan_radv_fsr.so")
                    put("DRIVER_GPU", "any")
                    put("POJAV_ZINK_PREFER_SYSTEM_DRIVER", "0")
                    put("VULKAN_DRIVER", "libvulkan_radv_fsr.so")
                    put("ZINK_VULKAN_DRIVER", "libvulkan_radv_fsr.so")
                    putAll(sharedStaticEnv)
                }

                boatEnv { sharedLegacyEnv() }
                pojavEnv { sharedLegacyEnv() }
            })
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

kotlin {
    compilerOptions {
        jvmTarget.set(JvmTarget.JVM_17)
    }
}

androidComponents {
    onVariants { variant ->
        val variantName = variant.name.replaceFirstChar { it.uppercase() }
        val isRelease = variant.buildType == "release"
        val appVer = android.defaultConfig.versionName ?: "2.0.0"
        val outFileName = if (isRelease) {
            "RADV-Xclipse-$appVer-arm64-v8a.apk"
        } else {
            "RADV-Xclipse-$appVer-arm64-v8a-${variant.buildType}.apk"
        }
        val apkDirProvider = variant.artifacts.get(SingleArtifact.APK)
        val builtArtifactsLoader = variant.artifacts.getBuiltArtifactsLoader()
        val destFile = layout.buildDirectory.file("outputs/apk-export/${variant.name}/$outFileName")
        val exportTask = tasks.register("export${variantName}Apk") {
            inputs.dir(apkDirProvider)
            outputs.file(destFile)
            doLast {
                val builtArtifacts = builtArtifactsLoader.load(apkDirProvider.get())
                    ?: throw GradleException("No built APK metadata found in ${apkDirProvider.get().asFile.absolutePath}")
                val sourceApk = builtArtifacts.elements.singleOrNull()?.outputFile?.let(::File)
                    ?: throw GradleException("Expected a single packaged APK in ${apkDirProvider.get().asFile.absolutePath}")
                val target = destFile.get().asFile
                target.parentFile?.mkdirs()
                sourceApk.copyTo(target, overwrite = true)
                logger.lifecycle("[APK-Export] Wrote ${target.absolutePath}")
            }
        }
        tasks.matching { it.name == "assemble${variantName}" }.configureEach {
            finalizedBy(exportTask)
        }
    }
}

dependencies {
    implementation(libs.androidx.core.ktx)
    implementation(libs.androidx.lifecycle.runtime.ktx)
    implementation(libs.androidx.activity.compose)
    implementation(platform(libs.androidx.compose.bom))
    implementation(libs.androidx.compose.ui)
    implementation(libs.androidx.compose.ui.graphics)
    implementation(libs.androidx.compose.material3)
    implementation(libs.androidx.compose.material.icons.extended)
    testImplementation("junit:junit:4.13.2")
}
