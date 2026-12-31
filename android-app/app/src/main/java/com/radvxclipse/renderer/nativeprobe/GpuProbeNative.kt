package com.radvxclipse.renderer.nativeprobe

object GpuProbeNative {
    init {
        System.loadLibrary("gpu_probe")
    }

    external fun nativeProbe(nativeLibDir: String): String
}
