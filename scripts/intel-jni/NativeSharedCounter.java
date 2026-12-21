package androidx.datastore.core;

// JNI declarations for the shared counter in AndroidX DataStore.
public final class NativeSharedCounter {
    public native int nativeTruncateFile(int fd);
    public native long nativeCreateSharedCounter(int fd);
    public native int nativeGetCounterValue(long address);
    public native int nativeIncrementAndGetCounterValue(long address);
}
