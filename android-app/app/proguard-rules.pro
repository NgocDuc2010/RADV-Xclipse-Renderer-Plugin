-keep class com.radvxclipse.renderer.nativeprobe.GpuProbeNative { *; }
-keep class * extends androidx.lifecycle.AndroidViewModel {
    <init>(android.app.Application);
}
-keepclassmembers enum com.radvxclipse.renderer.model.ThemeMode {
    public static **[] values();
    public static ** valueOf(java.lang.String);
}
