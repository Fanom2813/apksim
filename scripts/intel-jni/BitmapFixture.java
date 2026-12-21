package dev.apksim.composeapp;

import android.graphics.Bitmap;

// JNI signatures from the existing bitmap-fixture library.
public final class BitmapFixture {
    private BitmapFixture() {}
    public static native int[] info(Bitmap bitmap);
    public static native int write(Bitmap bitmap, int offset, byte[] pixels);
    public static native byte[] read(Bitmap bitmap, int offset, int length);
    public static native int threads(Bitmap bitmap, int rows);
}
