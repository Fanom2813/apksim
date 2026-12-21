package dev.apksim.intelcheck;

import android.app.Activity;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.widget.TextView;
import androidx.datastore.core.NativeSharedCounter;
import androidx.graphics.path.ConicConverter;
import dev.apksim.composeapp.BitmapFixture;
import dev.apksim.plugin.PluginNative;
import java.io.File;
import java.io.IOException;
import java.util.Arrays;

public final class MainActivity extends Activity {
    private static native int addLocal(int delta);

    private static void checkTls() {
        System.loadLibrary("tlsfixture");
        if (addLocal(3) != 20) throw new AssertionError("TLS initializer");
        int[] results = new int[8];
        Thread[] workers = new Thread[results.length];
        for (int i = 0; i < results.length; i++) {
            int slot = i;
            workers[i] = new Thread(() -> {
                if (addLocal(slot) == 17 + slot) results[slot] = addLocal(1);
            }, "apksim-tls-" + i);
            workers[i].start();
        }
        for (int i = 0; i < results.length; i++) {
            try {
                workers[i].join();
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
                throw new AssertionError(e);
            }
            if (results[i] != 18 + i) throw new AssertionError("TLS worker " + i);
        }
        if (addLocal(1) != 21) throw new AssertionError("Main thread TLS changed");
    }

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        PluginNative.load("pluginfixture");
        PluginNative.loadThroughRuntime("pluginfixture");
        int answer = PluginNative.answer();
        int calls = PluginNative.loads();
        int registered = PluginNative.registered(23);
        if (answer != 42 || calls != 1 || registered != 46) {
            throw new AssertionError("JNI results: " + answer + ", " + calls + ", " + registered);
        }
        for (int i = 0; i < 2; i++) {
            try {
                PluginNative.load("missingfixture");
                throw new AssertionError("Unexpected success loading unsupported imports");
            } catch (UnsatisfiedLinkError expected) {
                if (!expected.getMessage().contains("unsupported imports on Intel macOS")) throw expected;
            }
        }
        if (PluginNative.answer() != 42) throw new AssertionError("Dependency lost after failed load");
        try {
            System.loadLibrary("unreviewed");
            throw new AssertionError("Unrecognized library was accepted");
        } catch (UnsatisfiedLinkError expected) {
            if (!expected.getMessage().contains("__stack_chk_fail")) throw expected;
        }
        checkTls();
        checkCounter();
        checkCurves();
        checkPixels();
        TextView text = new TextView(this);
        text.setPadding(48, 96, 48, 48);
        text.setTextSize(18);
        text.setText("Android JNI checks passed\n\nGraphics Path   ·   2 curves\nDataStore   ·   2 shared updates\nBitmap   ·   8 threads, 64 pixels\nThread-local state   ·   9 threads");
        setContentView(text);
        System.out.println("INTEL_JNI_OK answer=42 loads=1 registered=46 rejected=3 curves=2 counter=2 pixels=64 threads=8 tls=9");
    }

    private void checkCounter() {
        System.loadLibrary("datastore_shared_counter");
        NativeSharedCounter counter = new NativeSharedCounter();
        try {
            File file = File.createTempFile("counter", ".bin", getCacheDir());
            try (ParcelFileDescriptor fd = ParcelFileDescriptor.open(file, ParcelFileDescriptor.MODE_READ_WRITE)) {
                counter.nativeTruncateFile(fd.getFd());
                if (file.length() != 4) throw new AssertionError("Counter file size " + file.length());
                long a = counter.nativeCreateSharedCounter(fd.getFd());
                long b = counter.nativeCreateSharedCounter(fd.getFd());
                if (a == 0 || b == 0 || a == -1 || b == -1 || a == b) throw new AssertionError("Mapping failed");
                if (counter.nativeGetCounterValue(a) != 0 || counter.nativeIncrementAndGetCounterValue(a) != 1
                        || counter.nativeGetCounterValue(b) != 1 || counter.nativeIncrementAndGetCounterValue(b) != 2
                        || counter.nativeGetCounterValue(a) != 2) throw new AssertionError("Counter did not share state");
            } finally {
                file.delete();
            }
        } catch (IOException e) {
            throw new AssertionError(e);
        }
    }

    private static void checkCurves() {
        System.loadLibrary("androidx.graphics.path");
        ConicConverter converter = new ConicConverter();
        float[] points = {0, 0, 50, 100, 100, 0};
        float[] result = new float[256];
        int n = converter.internalConicToQuadratics(points, 0, result, 1f, 0.25f);
        if (n != 1 || !Arrays.equals(points, Arrays.copyOf(result, 6))) throw new AssertionError("Unit weight");
        n = converter.internalConicToQuadratics(points, 0, result, 0.5f, 0.25f);
        // At t = 1/2 the rational quadratic has midpoint (50, 100/3).
        if (n != 16 || result[0] != 0 || result[1] != 0 || result[n * 4] != 100 || result[n * 4 + 1] != 0
                || !(Math.abs(result[n * 2] - 50) < 0.001f && Math.abs(result[n * 2 + 1] - 100f / 3) < 0.001f)) {
            throw new AssertionError("Half weight");
        }
    }

    private static void checkPixels() {
        System.loadLibrary("bitmapfixture");
        Bitmap pixels = Bitmap.createBitmap(8, 8, Bitmap.Config.ARGB_8888);
        int[] info = BitmapFixture.info(pixels);
        if (info[0] != 0 || info[1] != 8 || info[2] != 8 || info[3] != 32) {
            throw new AssertionError(Arrays.toString(info));
        }
        byte[] red = { (byte) 255, 0, 0, (byte) 255 };
        if (BitmapFixture.write(pixels, 0, red) != 0 || pixels.getPixel(0, 0) != Color.RED
                || !Arrays.equals(BitmapFixture.read(pixels, 0, 4), red)) {
            throw new AssertionError("Native bitmap round trip failed");
        }
        if (BitmapFixture.threads(pixels, 8) != 0) throw new AssertionError("Worker failed");
        for (int y = 0; y < 8; y++) {
            for (int x = 0; x < 8; x++) {
                if (pixels.getPixel(x, y) != Color.rgb(y * 16 + 15, 0, 0)) {
                    throw new AssertionError("Worker pixel mismatch at " + x + ", " + y);
                }
            }
        }
    }
}
