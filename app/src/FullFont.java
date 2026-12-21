package cjtw;

import android.content.res.AssetManager;
import android.graphics.Typeface;
import android.graphics.fonts.Font;
import android.graphics.fonts.FontFamily;
import android.os.*;
import android.view.View;

final class FullFont {
  private static boolean started;
  private static Typeface face;

  static Typeface get(View root) {
    if (!started && Build.VERSION.SDK_INT >= 29) {
      started = true;
      AssetManager assets = root.getContext().getApplicationContext().getAssets();
      new Thread(
              () -> {
                android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_BACKGROUND);
                try {
                  Typeface loaded = load(assets);
                  new Handler(Looper.getMainLooper())
                      .post(
                          () -> {
                            face = loaded;
                            Panel.cachedWords = null;
                            Panel.repaint();
                          });
                } catch (Throwable e) {
                  android.util.Log.w("CJTW", "Font fallback", e);
                }
              },
              "CJTW-font")
          .start();
    }
    return face;
  }

  private static FontFamily part(AssetManager assets, int n) throws Exception {
    Font f = new Font.Builder(assets, "fonts/PlangothicP" + n + "-Regular.ttf").build();
    return new FontFamily.Builder(f).build();
  }

  private static Typeface load(AssetManager assets) throws Exception {
    return new Typeface.CustomFallbackBuilder(part(assets, 1))
        .addCustomFallback(part(assets, 2))
        .setSystemFallback("sans-serif")
        .build();
  }
}
