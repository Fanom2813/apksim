package androidx.graphics.path;

import android.graphics.Path;

// Graphics Path registers these signatures in JNI_OnLoad even on API 34+.
// The check does not pass framework pointers to the legacy Android iterator.
final class PathIteratorPreApi34Impl {
    private native long createInternalPathIterator(Path path, int mode, float tolerance);
    private native void destroyInternalPathIterator(long iterator);
    private native boolean internalPathIteratorHasNext(long iterator);
    private native int internalPathIteratorNext(long iterator, float[] points, int offset);
    private native int internalPathIteratorPeek(long iterator);
    private native int internalPathIteratorRawSize(long iterator);
    private native int internalPathIteratorSize(long iterator);
}
