package cjtw;

import android.graphics.*;
import android.view.*;
import android.widget.TextView;

public final class Gao {
  static int candidates;
  static java.lang.ref.WeakReference<View> current = new java.lang.ref.WeakReference<>(null);

  public static void update(int count) {
    // Only Esc and the second-candidate label depend on candidate count.
    count = Math.min(count, 2);
    if (count == candidates) return;
    candidates = count;
    View v = current.get();
    if (v != null) v.postInvalidateOnAnimation();
  }

  static final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
  static final String[][] names = {
    {"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P"},
    {"A", "S", "D", "F", "G", "H", "J", "K", "L"},
    {"Shift", "Z", "X", "C", "V", "B", "N", "M", "⌫"},
    {"ϟ12", "，", "", "—", "。", "Enter"}
  };
  static final float[][] bounds = {
    {0, .1f, .2f, .3f, .4f, .5f, .6f, .7f, .8f, .9f, 1},
    {.05f, .15f, .25f, .35f, .45f, .55f, .65f, .75f, .85f, .95f},
    {0, .13f, .236f, .341f, .447f, .553f, .659f, .764f, .87f, 1},
    {0, .156f, .312f, .401f, .688f, .844f, 1}
  };
  static final int bg = 0xff2c3032, key = 0xff42494a, white = 0xfffefefe;

  static boolean valid(ViewGroup v) {
    if (v.getChildCount() != 4) return false;
    for (int i = 0; i < 4; i++)
      if (!(v.getChildAt(i) instanceof ViewGroup)
          || ((ViewGroup) v.getChildAt(i)).getChildCount() != names[i].length) return false;
    return true;
  }

  // InputView draws the strip and bottom mask outside the cached keyboard subtree.
  static final View.OnAttachStateChangeListener refreshOverlay =
      new View.OnAttachStateChangeListener() {
        public void onViewAttachedToWindow(View v) {
          v.post(Panel::repaint);
        }

        public void onViewDetachedFromWindow(View v) {
          Panel.repaint();
        }
      };

  public static void layout(ViewGroup v) {
    if (!valid(v)) return;
    if (current.get() != v) {
      v.removeOnAttachStateChangeListener(refreshOverlay);
      v.addOnAttachStateChangeListener(refreshOverlay);
      current = new java.lang.ref.WeakReference<View>(v);
    }
    int w = v.getWidth(), head = Geo.head(v), h = v.getHeight() - head;
    boolean land = Geo.land(v);
    for (int i = 0; i < 4; i++) {
      ViewGroup row = (ViewGroup) v.getChildAt(i);
      row.layout(
          0,
          head + Math.round(Geo.line(i, h, land)),
          w,
          head + Math.round(Geo.line(i + 1, h, land)));
      int[] ids = Geo.keys(i, land);
      for (int j = 0; j < ids.length; j++) {
        float l = Geo.edge(w, Geo.inset(v), i, j, false, land),
            r = Geo.edge(w, Geo.inset(v), i, j, true, land);
        row.getChildAt(ids[j]).layout(Math.round(l), 0, Math.round(r), row.getHeight());
      }
      if (i == 3) row.getChildAt(2).layout(0, 0, 0, row.getHeight());
    }
  }

  static CharSequence title(View v) {
    if (v instanceof TextView) return ((TextView) v).getText();
    if (v instanceof ViewGroup) {
      ViewGroup g = (ViewGroup) v;
      for (int i = 0; i < g.getChildCount(); i++) {
        CharSequence s = title(g.getChildAt(i));
        if (s != null && s.length() > 0) return s;
      }
    }
    return "";
  }

  static void text(Canvas c, String s, float x, float y, float size, int color) {
    paint.setColor(color);
    paint.setTextSize(size);
    paint.setTextAlign(Paint.Align.CENTER);
    c.drawText(s, x, y - (paint.ascent() + paint.descent()) * .5f, paint);
  }

  public static boolean draw(ViewGroup v, Canvas c) {
    if (!valid(v)) return false;
    float w = v.getWidth(), h = v.getHeight(), d = v.getResources().getDisplayMetrics().density;
    boolean land = Geo.land(v);
    int head = Geo.head(v);
    h -= head;
    float u = Math.min(w / 360f, h / 206f), pad = Geo.inset(v);
    c.save();
    c.translate(0, head);
    if (land) u = Geo.unit(v, h);
    c.drawColor(bg);
    paint.setColor(Panel.light ? 0xffd7dcde : 0xff1f2325);
    c.drawRoundRect(0, 0, w, h, land ? 10 * u : 27 * u, land ? 10 * u : 27 * u, paint);
    boolean cn = Panel.chinese();
    boolean cap = title(((ViewGroup) v.getChildAt(0)).getChildAt(0)).toString().equals("Q");
    for (int i = 0; i < 4; i++) {
      ViewGroup row = (ViewGroup) v.getChildAt(i);
      int[] ids = Geo.keys(i, land);
      for (int n = 0; n < ids.length; n++) {
        int j = ids[n];
        boolean space = i == 3 && j == 3;
        float gap = land ? Math.min(2.3f * u, w * .005f) : 6f;
        float left = Geo.edge(w, pad, i, n, false, land) + gap,
            right = Geo.edge(w, pad, i, n, true, land) - gap;
        float vgap = land ? 1.35f * u : 11f;
        float top = Geo.line(i, h, land) + vgap, bot = Geo.line(i + 1, h, land) - vgap;
        float x = (left + right) * .5f, y = (top + bot) * .5f;
        int color = key;
        if (i == 2 && j == 0) color = cap ? 0xff776a49 : 0xff575242;
        if (i == 2 && j == 8) color = 0xff68816a;
        if (i == 3 && j == 0) color = 0xff835a5e;
        if (i == 3 && j == 5) color = 0xff627d9d;
        if (Panel.light && color == key) color = 0xfffcfcfc;
        paint.setColor(color);
        c.drawRoundRect(
            left,
            top,
            right,
            bot,
            land ? 7 * u : Math.min(30, 15 * u),
            land ? 7 * u : Math.min(30, 15 * u),
            paint);
        String label = names[i][j];
        if (i == 2 && j == 0 && cap)
          label = v instanceof Keys && ((Keys) v).capsLevel() == 3 ? "CAPS" : "⇧";
        if (cn && i == 3 && j == 1 && candidates >= 2) label = "2";
        if (!cn && !cap && label.length() == 1 && label.charAt(0) >= 65 && label.charAt(0) <= 90)
          label = label.toLowerCase(java.util.Locale.ROOT);
        if (cn && candidates > 0 && i == 2 && j == 0) label = "Esc";
        if (!cn && i == 3) {
          if (j == 1) label = ",";
          if (j == 4) label = ".";
        }
        float size = (i == 3 || label.length() > 1) ? 13.6f : 15.5f;
        text(
            c,
            label,
            x,
            y + (land ? 0 : 3),
            (land ? Math.min(size * u, (bot - top) * .68f) : size * u),
            Panel.light && color == 0xfffcfcfc ? 0xff2b373c : white);
        if (space) {
          text(
              c,
              cn ? (Panel.heom ? "鶴倉" : "倉五") : "EN",
              right - 18 * u,
              top + (land ? 8 : 10) * u,
              (land ? 10 : 11) * u,
              Panel.light ? 0xff37474f : cn ? 0xffc0c5c5 : 0xffb8d9ff);
        }
      }
    }
    c.restore();
    return true;
  }
}
