package dev.apksim.intelcheck;

import android.app.Activity;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.os.Bundle;
import dev.apksim.composeapp.BitmapFixture;
import android.widget.TextView;
import dev.apksim.plugin.PluginNative;
import java.util.Arrays;

public final class MainActivity extends Activity {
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
            System.loadLibrary("androidx.graphics.path");
            throw new AssertionError("AndroidX requires unsupported Android TLS");
        } catch (UnsatisfiedLinkError expected) {
            if (!expected.getMessage().contains("__stack_chk_fail")) throw expected;
        }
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
        TextView text = new TextView(this);
        text.setText("Android JNI passed");
        setContentView(text);
        System.out.println("INTEL_JNI_OK answer=42 loads=1 registered=46 rejected=3 pixels=64 threads=8");
    }
}
