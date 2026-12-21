package cjtw;

import android.content.res.Configuration;
import android.util.DisplayMetrics;
import android.view.View;

public final class Geo {
  static final int[][] normal = {
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9},
    {0, 1, 2, 3, 4, 5, 6, 7, 8},
    {0, 1, 2, 3, 4, 5, 6, 7, 8},
    {0, 1, 3, 4, 5}
  };
  static final int[][] split = {
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9},
    {0, 1, 2, 3, 4, 4, 5, 6, 7, 8},
    {0, 1, 2, 3, 4, 5, 5, 6, 7, 8},
    {0, 1, 3, 3, 4, 5}
  };
  static boolean joined;
  static int size = 1;
  static final float[] scales = {.35f, .405f, .46f};
  static android.content.SharedPreferences settings;
  static android.content.SharedPreferences fcitxSettings;

  static void init(View v) {
    if (settings != null) return;
    settings =
        v.getContext()
            .getApplicationContext()
            .createDeviceProtectedStorageContext()
            .getSharedPreferences("wide91", 0);
    android.content.Context app = v.getContext().getApplicationContext().createDeviceProtectedStorageContext();
    fcitxSettings = app.getSharedPreferences(app.getPackageName() + "_preferences", 0);
    joined = settings.getBoolean("joined", true);
    size = Math.max(0, Math.min(2, settings.getInt("size", 1)));
    repairHeightPreference(false);
    repairHeightPreference(true);
  }

  static void repairHeightPreference(boolean landscape) {
    String key = landscape ? "keyboard_height_percent_landscape" : "keyboard_height_percent";
    int defaultValue = landscape ? 35 : 30;
    int value = fcitxSettings.getInt(key, defaultValue);
    if (value < 10 || value > 90) {
      fcitxSettings.edit().putInt(key, defaultValue).apply();
    }
  }

  static void setOption(View root, int key) {
    init(root);
    if (key < 2) joined = key == 1;
    else size = key - 2;
    settings.edit().putBoolean("joined", joined).putInt("size", size).apply();
    if (root instanceof Clip) ((Clip) root).updateKeyboardSize();
    View v = Gao.current.get();
    if (v != null) {
      v.requestLayout();
      v.invalidate();
    }
    root.requestLayout();
    root.invalidate();
  }

  public static float barDp(View v) {
    return land(v) ? 26f : 40f;
  }

  static int[] keys(int row, boolean wide) {
    return (wide && !joined ? split : normal)[row];
  }

  static float unit(View v, float h) {
    return Math.min(v.getResources().getDisplayMetrics().density, h / 108f);
  }

  static float wideEdge(float w, float pad, int row, int pos, boolean end) {
    float d = Math.max(1, (pad - 6.5f) / 3);
    float margin = Math.min(w * .018f, 8 * d);
    int j = pos + (end ? 1 : 0);
    if (joined) {
      margin = Math.max(margin, (w - 676 * d) / 2);
      float span = w - 2 * margin;
      if (row == 0) return margin + span * j / 10;
      if (row == 1) return margin + span * (j + .5f) / 10;
      if (row == 2) return margin + span * (j == 0 ? 0 : j == 9 ? 1 : (j + .5f) / 10);
      return margin + span * joinedBottom[j];
    }
    int half = row == 2 ? 6 : row == 3 ? 3 : 5;
    boolean right = pos >= half;
    int index = right ? pos - half : pos;
    int cells = right && row == 2 ? 4 : half;
    float gap = Math.max(w * .06f, Math.min(w * .165f, w - 2 * 320 * d));
    float span = (w - gap) / 2 - margin;
    float base = right ? w - margin - span : margin;
    int k = index + (end ? 1 : 0);
    if (row == 3) return base + span * (right ? rightBottom : leftBottom)[k];
    if (row == 1) return base + span * ((right ? 0 : .055f) + .945f * k / 5);
    if (row == 2 && right) return base + span * rightThird[k];
    if (row == 2) return base + span * leftThird[k];
    return base + span * k / cells;
  }

  static final float[] leftThird = {0, .19f, .352f, .514f, .676f, .838f, 1};
  static final float[] rightThird = {0, .222f, .444f, .666f, 1};
  static final float[] leftBottom = {0, .26f, .48f, 1}, rightBottom = {0, .52f, .74f, 1};
  static final float[] joinedBottom = {0, .14f, .26f, .74f, .86f, 1};

  static boolean land(View v) {
    return v.getResources().getConfiguration().orientation == Configuration.ORIENTATION_LANDSCAPE;
  }

  static float pitch(int screen) {
    return .0564f * screen + 22;
  }

  public static void watch(View root, View bar) {
    root.addOnLayoutChangeListener(
        new View.OnLayoutChangeListener() {
          int width, height;

          public void onLayoutChange(
              View v, int l, int t, int r, int b, int ol, int ot, int or, int ob) {
            DisplayMetrics dm = v.getResources().getDisplayMetrics();
            if (width == r - l && height == dm.heightPixels) return;
            width = r - l;
            height = dm.heightPixels;
            v.post(
                () -> {
                  if (!v.isAttachedToWindow()) return;
                  android.view.ViewGroup.LayoutParams lp = bar.getLayoutParams();
                  int target = Math.round(barDp(v) * v.getResources().getDisplayMetrics().density);
                  if (lp.height != target) {
                    lp.height = target;
                    bar.setLayoutParams(lp);
                  }
                  if (v instanceof Clip) ((Clip) v).updateKeyboardSize();
                });
          }
        });
  }

  public static int bottom(View v, int old) {
    DisplayMetrics dm = v.getResources().getDisplayMetrics();
    return land(v) ? Math.round(17 * dm.density) : Math.round(.041f * dm.heightPixels + 9);
  }

  public static int height(View v, int old) {
    init(v);
    DisplayMetrics dm = v.getResources().getDisplayMetrics();
    int H = dm.heightPixels;
    boolean landscape = land(v);
    String key = landscape ? "keyboard_height_percent_landscape" : "keyboard_height_percent";
    int defaultValue = landscape ? 35 : 30;
    int configured = fcitxSettings.getInt(key, defaultValue);
    if (configured < 10 || configured > 90) {
      configured = defaultValue;
      fcitxSettings.edit().putInt(key, configured).apply();
      old = Math.round(H * configured / 100f);
    }
    // InputView has already converted the built-in preference to pixels. Keep that
    // value so the slider has one source of truth and the custom skin is laid out
    // at the same height as the host keyboard window.
    int safe = Math.max(1, old);
    int max = Math.max(1, Math.round(H * .90f));
    if (safe > max) safe = max;
    return safe;
  }

  static int head(View v) {
    DisplayMetrics dm = v.getResources().getDisplayMetrics();
    return land(v) ? 0 : Math.max(0, Math.round(.05f * dm.heightPixels + 15 - 40 * dm.density));
  }

  static float inset(View v) {
    return 6.5f + 3 * v.getResources().getDisplayMetrics().density;
  }

  static float rowH(float h, boolean land) {
    return land ? h / 4 : (h - 14) / 4;
  }

  static float line(int idx, float h, boolean land) {
    return land ? idx * h / 4 : 10.3f + idx * rowH(h, false);
  }

  static int row(float y, float h, boolean land) {
    return Math.max(0, Math.min(3, (int) ((y - (land ? 0 : 11)) / rowH(h, land))));
  }

  static float edge(float w, float pad, int row, int i, boolean end, boolean land) {
    if (land) return wideEdge(w, pad, row, i, end);
    float a = pad, span = w - 2 * pad + 4;
    int j = end ? i + 1 : i;
    if (row == 0) return a + span * j / 10;
    if (row == 1) return a + 40 + (span - 80) * j / 9;
    if (j == 0) return a;
    if (row == 2) {
      float shift = w * .13f + 9;
      return j == 9 ? a + span : a + shift + (span - 2 * shift) * (j - 1) / 7;
    }
    float key = w * .14f + 8.65f;
    return j <= 2 ? a + key * j : a + span - key * (5 - j);
  }

  static int col(float w, float pad, int row, float x, boolean land) {
    int[] ids = keys(row, land);
    for (int i = 0; i < ids.length; i++) {
      float start = edge(w, pad, row, i, false, land), end = edge(w, pad, row, i, true, land);
      if (land && !joined && i > 0 && x < start - 8) return -1;
      if (land
          && x >= end
          && x < end + 8
          && i + 1 < ids.length
          && edge(w, pad, row, i + 1, false, true) > end + 16) return ids[i];
      if (x < end || i == ids.length - 1) return ids[i];
    }
    return -1;
  }
}
