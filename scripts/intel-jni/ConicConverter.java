package androidx.graphics.path;

// JNI declaration only. The implementation comes from the demo APK's AndroidX library.
public final class ConicConverter {
    public native int internalConicToQuadratics(float[] points, int offset, float[] output,
                                               float weight, float tolerance);
}
