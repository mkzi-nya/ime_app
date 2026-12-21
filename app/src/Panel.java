package cjtw;

import static cjtw.Gao.*;

import android.content.Context;
import android.graphics.*;
import android.inputmethodservice.InputMethodService;
import android.os.SystemClock;
import android.view.*;
import android.view.inputmethod.*;
import java.lang.ref.WeakReference;

public final class Panel {
  public static CharSequence langHint(CharSequence text) {
    if ("En".contentEquals(text)) return "en";
    if ("智".contentEquals(text)) return "中";
    return text;
  }

  static volatile boolean heom = true;
  static final java.util.concurrent.atomic.AtomicBoolean resetChinese =
      new java.util.concurrent.atomic.AtomicBoolean();
  static boolean visible;

  public static void opening(EditorInfo info, boolean restart) {
    if (!restart) Reply.cancel();
    Flick.lastShift = 0;
    Punctuation.reset();
    Undo.editor(info);
    // Let Lua discard pending word boundaries between editors. No typed text here.
    if (marker != null) {
      java.io.File session = new java.io.File(marker.getParentFile(), "cjtw-session");
      try (java.io.FileOutputStream out = new java.io.FileOutputStream(session)) {
        int variation = info.inputType & 0xff0;
        boolean secret = (info.inputType & 15) == 1 &&
            (variation == 128 || variation == 144 || variation == 224)
            || (info.inputType & 15) == 2 && variation == 16
            || (info.imeOptions & EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING) != 0;
        String token = secret ? "-" : Long.toString(System.nanoTime());
        out.write(token.getBytes(java.nio.charset.StandardCharsets.US_ASCII));
      } catch (java.io.IOException | SecurityException ignored) {
        session.delete();
      }
    }
    int kind = info.inputType & 15;
    if (!visible || !restart) {
      resetChinese.set(kind != 2 && kind != 3 && kind != 4);
      reset();
      hideBar = false;
    }
    visible = true;
  }

  public static boolean takeChinese() {
    return resetChinese.getAndSet(false);
  }

  static java.io.File marker;

  public static void configure(java.io.File base, Context c) {
    Quick.init(base, c);
    marker = new java.io.File(base, "data/rime/cjtw.enabled");
    heom = !marker.exists();
    java.io.File dir = new java.io.File(base, "config/conf");
    java.io.File cfg = new java.io.File(dir, "rime.conf");
    try {
      if (cfg.exists()) return;
      if (!dir.isDirectory() && !dir.mkdirs()) return;
      if (!cfg.createNewFile()) return;
      try (java.io.FileOutputStream f = new java.io.FileOutputStream(cfg)) {
        f.write("PreeditMode=No\n".getBytes(java.nio.charset.StandardCharsets.UTF_8));
      }
    } catch (java.io.IOException | SecurityException ignored) {
    }
  }

  static String[][] pages = {
    {
      "+", "1", "2", "3", "返回", "-", "4", "5", "6", "=", "*", "7", "8", "9", "⌫", "/", ",", "0",
      ".", "↩"
    },
    {
      "@", "＃", "＆", "￥", "“”", "‘’", "返回", "〔〕", "：", "、", "％", "＊", "……", "——", "【】", "｛｝", "「」",
      "『』", "（）", "《》", "〈〉", "～", "＋", "－", "×", "÷", "＝", "⌫"
    },
    {
      "@", "#", "&", "$", "\"", "'", "返回", "<", ">", "%", "_", "`", "^", "|", "{", "}", "(", ")",
      "[", "]", "\\", "~", "+", "-", "*", "/", "=", "⌫"
    },
    {
      "😍", "😘", "🥰", "🤣", "😭", "😂", "返回", "😏", "😣", "🙄", "🤔", "😊", "🤭", "😱", "🌧",
      "🌹", "🍺", "🍚", "🍉", "🎂", "💣", "🙏", "👏", "🖕", "🤟", "👌", "👍", "⌫"
    },
    {
      "☰", "⟲", "⌫", "↩", "◖", "●", "返回", "␣", "☑", "✁", "❐", "▣", "⏍", "▤", "☩", "⚿", "ϟ", "✧",
      "↶", "↷", "◑", "♪", "♫", "♬", "❅", "✕", "🎤", "⌫"
    },
    {
      "☑", "↶", "↑", "↷", "返回", "✁", "←", "☩", "→", "␣", "❐", "⇤", "↓", "⇥", "⌫", "▣", "Tab", "↔",
      "Del", "↩"
    }
  };
  static String[] tabs = {"数字", "中文", "英文", "😊", "特殊", "Edit", "符號"}, alt = {"&", "%", "#", ":"};
  static final int blue = 0xff9ec8fa;
  static String[] words = {};
  static int page = -1, down = -1, shown;
  static boolean shift, handled, active, expanded, hideBar, light;
  static WeakReference<ViewGroup> owner = new WeakReference<>(null);
  static WeakReference<InputMethodService> ime = new WeakReference<>(null);
  static int[] loc = new int[2];
  static float w, h, top, bottom, bar, unit, left, dx, dy;
  static float[] edge = new float[101];
  static final float[] width = new float[100], sz = new float[100], sx = new float[100];
  static final String[] labels = new String[100];
  static String[] cachedWords;
  static float cachedWidth, cachedUnit, gap;

  // Give short words their natural width, then reclaim padding, type width
  // and finally whole character positions from right to left.
  static float listWidth() {
    return w - 36 * unit;
  }

  static int offset, count, depth;
  static final int[] past = new int[101];

  static void nextRow(boolean forward) {
    if (forward) {
      if (shown < 1 || offset + shown >= words.length) return;
      past[depth++] = offset;
      offset += shown;
    } else if (depth > 0) offset = past[--depth];
    else return;
    cachedWords = null;
    repaint();
  }

  static void choose(int idx) {
    if (idx < 0 || idx >= words.length) return;
    if (!chinese()) {
      expanded = false;
      commit(words[idx]);
      return;
    }
    if (idx < 9) send(Integer.toString(idx + 1));
    else {
      send("0");
      send(Integer.toString(idx / 10));
      send(Integer.toString(idx % 10));
    }
  }

  static String[] preview = {};

  static void allocate(float u) {
    if (cachedWords == words && cachedWidth == w && cachedUnit == u) {
      shown = count;
      return;
    }
    count = shown = 0;
    paint.setTextSize(16 * u);
    float need = 0;
    for (int j = offset; j < words.length; j++) {
      float cell = Math.max(42 * u, paint.measureText(preview[j]) * .76f + 15 * u);
      if (need + cell > listWidth()) {
        if (shown == 0 || listWidth() - need >= 105 * u) shown++;
        break;
      }
      shown++;
      need += cell;
    }
    if (words == Calc.choices) shown = words.length;
    count = shown;
    cachedWords = words;
    cachedWidth = w;
    cachedUnit = u;
    float w = listWidth();
    float minTap = 42 * u;
    gap = 23 * u;
    float total = 0;
    for (int pass = 0; pass < 2; pass++) {
      total = 0;
      for (int i = 0; i < shown; i++) {
        sz[i] = 16 * u;
        sx[i] = 1;
        paint.setTextSize(sz[i]);
        width[i] = Math.max(minTap, paint.measureText(preview[offset + i]) + gap);
        total += width[i];
      }
      if (total <= w) break;
      gap = 13.5f * u;
    }
    for (int i = shown - 1; i >= 0 && total > w; i--) {
      float natural = width[i] - gap;
      if (natural <= minTap - gap) continue;
      float ratio = Math.max(.72f, 1 - (total - w) / natural);
      sz[i] = 16 * u * Math.max(.84f, ratio);
      sx[i] = ratio * 16 * u / sz[i];
      paint.setTextSize(sz[i]);
      paint.setTextScaleX(sx[i]);
      float smaller = Math.max(minTap, paint.measureText(preview[offset + i]) + gap);
      paint.setTextScaleX(1);
      total += smaller - width[i];
      width[i] = smaller;
    }
    for (int pass = 0; pass < 2; pass++)
      for (int i = shown - 1; i >= 0 && total > w; i--) {
        float floor = pass == 0 ? gap + 3 * sz[i] * sx[i] + u : minTap;
        float take = Math.min(total - w, Math.max(0, width[i] - floor));
        width[i] -= take;
        total -= take;
      }
    float spare = 0;
    edge[0] = 0;
    for (int i = 0; i < shown; i++) {
      width[i] += spare;
      edge[i + 1] = edge[i] + width[i];
      paint.setTextScaleX(sx[i]);
      labels[i] = fit(preview[offset + i], sz[i], width[i] - gap + .25f);
      paint.setTextScaleX(1);
    }
  }

  static int cols() {
    return page == 0 || page == 5 ? 5 : 7;
  }

  public static void update(String[] labels) {
    if (!activeChinese) labels = new String[0];
    if (java.util.Arrays.equals(words, labels)) return;
    offset = depth = 0;
    gridWords = null;
    scroll = 0;
    velocity = 0;
    preview = new String[labels.length];
    for (int i = 0; i < labels.length; i++)
      preview[i] = labels[i].replace('\n', ' ').replace('\r', ' ');
    words = labels;
    if (labels.length == 0) expanded = false;
    Gao.update(labels.length);
    repaint();
  }

  static void repaint() {
    View v = owner.get();
    if (v != null) v.postInvalidateOnAnimation();
  }

  static void reset() {
    Calc.clear();
    page = -1;
    expanded = false;
    shift = false;
    down = -1;
    handled = false;
    active = false;
    View v = owner.get();
    if (v != null) v.removeCallbacks(hold);
  }

  public static void hide() {
    Reply.cancel();
    visible = false;
    offset = depth = 0;
    Flick.releaseAll();
    reset();
    words = new String[0];
    Gao.update(0);
  }

  static final String[] wideControls = {"分區", "整排", "低", "中", "高"};

  static float toolbarCell() {
    return Math.min(49 * unit, w / 7);
  }

  static float toolbarX(int i) {
    return w * .5f + (i - 2.5f + (i >= 2 ? .5f : 0)) * toolbarCell();
  }

  static void toolbar(Canvas c, float mid) {
    float cell = toolbarCell(), t = Math.min(10 * unit, (top - bar) * .42f);
    for (int i = 0; i < 5; i++) {
      boolean selected = i < 2 ? (i == 1) == Geo.joined : Geo.size == i - 2;
      float x = toolbarX(i);
      if (selected) {
        paint.setColor(0xff455862);
        c.drawRoundRect(x - .47f * cell, mid - t, x + .47f * cell, mid + t, t, t, paint);
      }
      text(c, wideControls[i], x, mid, 11.6f * unit, selected ? 0xffb6ddff : 0xffa9b3b7);
    }
    paint.setColor(0xff535b60);
    float x = (toolbarX(1) + toolbarX(2)) * .5f;
    c.drawRect(x, mid - t * .56f, x + unit, mid + t * .56f, paint);
  }

  static boolean geometry(ViewGroup root) {
    View v = current.get();
    if (v == null || !v.isShown() || v.getRootView() != root.getRootView() || v.getWidth() < 1)
      return false;
    if (owner.get() != root) {
      reset();
      owner = new WeakReference<>(root);
    }
    root.getLocationInWindow(loc);
    int x = loc[0], y = loc[1];
    v.getLocationInWindow(loc);
    int extra = Geo.head(v);
    left = loc[0] - x;
    top = loc[1] - y + extra;
    h = v.getHeight() - extra;
    w = v.getWidth();
    bottom = top + h;
    unit = Math.min(w / 360f, h / 206f);
    if (Geo.land(root)) unit = Geo.unit(root, h);
    bar =
        Math.max(
            0, top - extra - Geo.barDp(root) * root.getResources().getDisplayMetrics().density);
    return h > 0;
  }

  static String fit(String s, float size, float width) {
    paint.setTextSize(size);
    if (paint.measureText(s) <= width) return s;
    int n = paint.breakText(s, true, Math.max(0, width - paint.measureText("…")), null);
    if (n > 0 && Character.isHighSurrogate(s.charAt(n - 1))) n--;
    return s.substring(0, n) + "…";
  }

  public static void draw(ViewGroup root, Canvas c) {
    if (!geometry(root)) return;
    c.save();
    c.translate(left, 0);
    float u = unit, mid = (bar + top) / 2;
    paint.setColor(bg);
    c.drawRect(0, bar, w, top, paint);
    if (Geo.land(root) && page < 0 && !expanded && !hideBar && words.length == 0) toolbar(c, mid);
    boolean calc = Calc.input != null && page >= 0;
    boolean results = calc && Calc.choices != null;
    if (calc && !results) {
      String label = fit("=" + Calc.input, 16 * u, w - 20 * u);
      paint.setTextSize(16 * u);
      text(c, label, 10 * u + paint.measureText(label) / 2, mid, 16 * u, blue);
    }
    shown = 0;
    Typeface originalFace = paint.getTypeface();
    paint.setTypeface(FullFont.get(root));
    if (results || page < 0 && !hideBar && !expanded) {
      String[] saved = words, oldPreview = preview;
      int oldOffset = offset;
      if (results) {
        words = Calc.choices;
        preview = Calc.previews();
        offset = 0;
      }
      shown = words.length;
      if (shown > 0) {
        allocate(u);
        if (results) {
          words = saved;
          preview = oldPreview;
          offset = oldOffset;
        }
      }
      for (int i = 0; i < shown; i++) {
        float l = edge[i], cell = width[i];
        paint.setTextSize(sz[i]);
        paint.setTextScaleX(sx[i]);
        float tw = paint.measureText(labels[i]);
        paint.setTextScaleX(1);
        float start = l + Math.max(1 * u, (gap - 11 * u) / 2);
        if (i < 9) text(c, Integer.toString(i + 1), start + 3.5f * u, mid, 12 * u, 0xff979c9d);
        paint.setTextScaleX(sx[i]);
        text(c, labels[i], start + 11 * u + tw * .5f, mid, sz[i], i == 0 ? blue : 0xffccd2d2);
        paint.setTextScaleX(1);
      }
    }
    if (expanded && page < 0 && words.length > 0) {
      drawGrid(c, u);
      paint.setTypeface(originalFace);
      c.restore();
      return;
    }
    paint.setTypeface(originalFace);
    float base = root.getHeight();
    paint.setColor(bg);
    c.drawRect(0, bottom, w, base, paint);
    if (page >= 0) {
      c.drawRect(0, top, w, bottom, paint);
      paint.setColor(0xff1f2325);
      c.drawRoundRect(0, top, w, bottom, 27 * u, 27 * u, paint);
      boolean land = Geo.land(root);
      float pad = land ? 6 * u : Geo.inset(root);
      int count = cols();
      float cw = (w - 2 * pad + (land ? 0 : 4)) / count, rh = Geo.rowH(h, land);
      float gap = land ? 3 * u : 6f, vgap = land ? 1.65f * u : 11f;
      for (int i = 0; i < count * 4; i++) {
        String s = pages[page][i];
        int col = i % count, row = i / count;
        float x = pad + cw * (col + .5f), y = top + Geo.line(row, h, land) + rh * .5f;
        int color = key;
        if (col == count - 1 && (row == 0 || count == 5))
          color = row == 3 ? 0xff627d9d : 0xff67729e;
        if (count == 7 && i == 27) color = 0xff68816a;
        if (page == 5 && i == 7 && shift) color = 0xff835a5e;
        paint.setColor(color);
        c.drawRoundRect(
            x - cw / 2 + gap,
            y - rh / 2 + vgap,
            x + cw / 2 - gap,
            y + rh / 2 - vgap,
            Math.min(30, 15 * u),
            Math.min(30, 15 * u),
            paint);
        text(c, s, x, y, (s.length() > 1 ? 13.5f : 16) * u, white);
        if (page == 0 && col == 0)
          text(c, alt[row], x - cw / 2 + 10 * u, y - 10 * u, 10 * u, 0xffc3cace);
      }
      float t = (base - bottom) * .5f + bottom;
      float sw = Math.min(44 * u, w * .11f);
      paint.setColor(0xff42494a);
      c.drawRoundRect(4 * u, bottom + 2 * u, sw - 2 * u, base - 2 * u, 8 * u, 8 * u, paint);
      text(c, heom ? "倉五" : "鶴倉", sw / 2 + u, t, 11 * u, blue);
      for (int j = 0; j < 7; j++) {
        String s = tabs[j];
        float x = sw + (j + .5f) * (w - sw) / 7;
        text(
            c,
            s,
            x,
            t + (land ? 0 : 3) * u,
            (land ? 11 : 13) * u,
            page == j || j == 6 ? blue : 0xff96999a);
        if (!land && page == j) text(c, "▾", x + 18 * u, t - 8 * u, 11 * u, blue);
      }
    } else if (down >= 100 && down <= 105) {
      float[] b = {0, .14f, .28f, .50f, .72f, .86f, 1};
      String[] a = {"⌨", "4", "←", "→", "5", "⌄"};
      int j = down - 100;
      text(c, a[j], (b[j] + b[j + 1]) * w / 2, (base + bottom) / 2, 14 * u, blue);
    }
    c.restore();
  }

  static final String[] arrows = {"▲", "▼", "↖", "↗"};
  static String[] gridWords;
  static final float[] gx = new float[100], gw = new float[100], gy = new float[100];
  static final String[] gl = new String[100];
  static float scroll, maxScroll, velocity, grab, gridW, gridH, gridSize, rowHeight;
  static long tick;
  static boolean dragging;
  static VelocityTracker tracker;

  static int rowCount() {
    return w > h * 2.5f ? 4 : 6;
  }

  static float gridHeight() {
    return bottom - bar - (w > h * 2.5f ? 37 : 50) * unit;
  }

  static float gridStep() {
    return Math.min(w / 5, 55 * unit);
  }

  static void flow(float u) {
    if (words == gridWords && gridW == w && gridH == gridHeight()) return;
    gridWords = words;
    gridW = w;
    gridH = gridHeight();
    rowHeight = (gridH - 12 * u) / rowCount();
    gridSize = Math.min(17 * u, rowHeight * .68f);
    paint.setTextSize(gridSize);
    float avail = w - 22 * u, y = 0;
    for (int first = 0; first < words.length; ) {
      int end = first;
      float used = 0;
      while (end < words.length) {
        float cell = Math.min(avail, Math.max(44 * u, paint.measureText(words[end]) + 22 * u));
        if (end > first && used + cell > avail) break;
        gw[end++] = cell;
        used += cell;
      }
      float extra = end == words.length ? 0 : Math.min(12 * u, (avail - used) / (end - first)),
          x = 11 * u;
      for (int i = first; i < end; i++) {
        gw[i] += extra;
        gx[i] = x;
        gy[i] = y;
        x += gw[i];
        gl[i] = fit(words[i].replace('\n', ' ').replace('\r', ' '), gridSize, gw[i] - 9 * u);
      }
      y += rowHeight;
      first = end;
    }
    maxScroll = Math.max(0, y - rowHeight * rowCount());
    scroll = Math.min(maxScroll, gy[Math.min(offset, words.length - 1)]);
  }

  static void moveGrid(float pos) {
    scroll = Math.max(0, Math.min(maxScroll, pos));
    repaint();
  }

  static void drawGrid(Canvas c, float u) {
    flow(u);
    if (Math.abs(velocity) > 10 * u) {
      long now = SystemClock.uptimeMillis();
      float dt = Math.min(.05f, (now - tick) * .001f);
      tick = now;
      moveGrid(scroll + velocity * dt);
      velocity *= Math.exp(-6 * dt);
      if (scroll == 0 || scroll == maxScroll) velocity = 0;
    }
    float gh = gridHeight(), rh = rowHeight;
    paint.setColor(bg);
    c.drawRect(0, bar, w, c.getHeight(), paint);
    paint.setColor(key);
    c.drawRoundRect(9 * u, bar + 6 * u, w - 7 * u, bar + gh, 22 * u, 22 * u, paint);
    c.save();
    c.clipRect(10 * u, bar + 9 * u, w - 9 * u, bar + gh - 3 * u);
    for (int j = 0; j < words.length; j++) {
      float y = bar + 9 * u + gy[j] - scroll;
      if (y + rh < bar || y > bar + gh) continue;
      if (j > 0 && gy[j] != gy[j - 1]) {
        paint.setColor(0xff858789);
        c.drawRect(13 * u, y, w - 12 * u, y + .6f * u, paint);
      }
      text(c, gl[j], gx[j] + gw[j] * .5f, y + rh * .5f, gridSize, white);
    }
    if (maxScroll > 0) {
      float span = rowCount() * rh,
          len = span * span / (span + maxScroll),
          t = bar + 9 * u + (span - len) * scroll / maxScroll;
      paint.setColor(0xff91acc5);
      c.drawRoundRect(w - 13 * u, t, w - 10 * u, t + len, u, u, paint);
    }
    c.restore();
    float step = gridStep(), y = bar + gh + (w > h * 2.5f ? 27 : 36) * u;
    paint.setTypeface(null);
    for (int i = 0; i < 4; i++) {
      float x = w * (w > h * 2.5f ? .5f : .565f) + (i - 1.5f) * step, r = step * .445f;
      paint.setColor(0xff1f2325);
      c.drawRoundRect(x - r - u, y - 18 * u, x + r + u, y + 18 * u, 14 * u, 14 * u, paint);
      paint.setColor(0xff69749c);
      c.drawRoundRect(x - r, y - 16 * u, x + r, y + 16 * u, 13 * u, 13 * u, paint);
      text(c, arrows[i], x, y, 12 * u, white);
    }
  }

  static int gridHit(float x, float y) {
    if (y >= bar + gridHeight()) {
      int j = (int) Math.floor((x - w * (w > h * 2.5f ? .5f : .565f)) / gridStep() + 2);
      return j >= 0 && j < 4 ? 240 + j : 249;
    }
    float py = y - bar - 9 * unit + scroll;
    for (int j = 0; j < words.length; j++)
      if (py >= gy[j] && py < gy[j] + rowHeight && x >= gx[j] && x < gx[j] + gw[j]) return 300 + j;
    return 249;
  }

  static void toggleGrid() {
    expanded = !expanded;
    velocity = 0;
    gridWords = null;
  }

  static int hit(float x, float y) {
    if (expanded && page < 0 && y >= bar) return gridHit(x, y);
    if (page < 0 && y >= bottom - 4 * unit && x <= .15f * w) return 100;
    if (x < 0 || x > w || y < bar) return -1;
    if (y >= bottom) {
      if (page >= 0) {
        float sw = Math.min(44 * unit, w * .11f);
        return x < sw ? 117 : 110 + Math.min(6, (int) ((x - sw) * 7 / (w - sw)));
      }
      float f = x / w;
      return 100 + (f < .14f ? 0 : f < .28f ? 1 : f < .5f ? 2 : f < .72f ? 3 : f < .86f ? 4 : 5);
    }
    if (y < top) {
      if (Calc.input != null)
        return Calc.choices == null || x >= edge[2] ? 249 : x < edge[1] ? 170 : 171;
      if (x >= listWidth()) return 144;
      if (expanded || hideBar) return 143;
      if (page < 0 && words.length == 0 && Geo.land(current.get())) {
        for (int i = 0; i < 5; i++)
          if (Math.abs(x - toolbarX(i)) < toolbarCell() / 2) return 160 + i;
      }
      for (int i = 0; i < shown; i++) if (x < edge[i + 1]) return 300 + offset + i;
      return page >= 0 || shown == 0 ? 130 : 143;
    }
    if (page >= 0) {
      int n = cols();
      View kb = current.get();
      boolean land = Geo.land(kb);
      float pad = land ? 6 * unit : Geo.inset(kb);
      return Geo.row(y - top, h, land) * n
          + Math.min(n - 1, Math.max(0, (int) ((x - pad) * n / (w - 2 * pad + (land ? 0 : 4)))));
    }
    View kb = current.get();
    boolean land = Geo.land(kb);
    int row = Geo.row(y - top, h, land);
    if (row >= 2 && Geo.col(w, Geo.inset(kb), row, x, land) == 0) {
      if (row == 3) return 140;
      if (words.length > 0 && chinese()) return 141;
    }
    return -1;
  }

  static InputConnection ic() {
    InputMethodService m = ime.get();
    return m == null ? null : m.getCurrentInputConnection();
  }

  static void send(String s) {
    View v = current.get();
    if (v instanceof Keys) ((Keys) v).sendCJ(s);
  }

  static void commit(String s) {
    InputConnection c = ic();
    if (c != null) Undo.direct(c, s);
  }

  static void key(int code) {
    InputConnection c = ic();
    if (c == null) return;
    long now = SystemClock.uptimeMillis();
    int mods = shift ? KeyEvent.META_SHIFT_ON : 0;
    c.sendKeyEvent(new KeyEvent(now, now, 0, code, 0, mods));
    c.sendKeyEvent(new KeyEvent(now, now, 1, code, 0, mods));
  }

  static void edit(int id) {
    InputConnection c = ic();
    if (c != null) c.performContextMenuAction(id);
  }

  static void act(int k) {
    InputMethodService m = ime.get();
    if (m == null) return;
    if (k == 170 || k == 171) {
      if (Calc.choices != null) {
        String val = Calc.choices[k - 170];
        Calc.clear();
        commit(val);
      }
      return;
    }
    if (k >= 110 && k <= 117 && k != 110 && k != 111 && k != 112) Calc.clear();
    if (k >= 160 && k <= 164) {
      View root = owner.get();
      if (root != null) Geo.setOption(root, k - 160);
      cachedWords = gridWords = null;
      return;
    }
    if (k == 249) return;
    if (k == 240 || k == 241) {
      velocity = 0;
      moveGrid(scroll + (k == 240 ? -1 : 1) * rowHeight);
      return;
    }
    if (k == 242) {
      toggleGrid();
      return;
    }
    if (k == 243) {
      expanded = false;
      if (chinese()) send("");
      else m.requestHideSelf(0);
      return;
    }
    if (k >= 300 && k < 400) {
      choose(k - 300);
      return;
    }
    if (k == 144) {
      if (words.length == 0) {
        act(105);
        return;
      }
      page = -1;
      shift = false;
      hideBar = false;
      toggleGrid();
      return;
    }
    if (k == 143) {
      if (expanded) toggleGrid();
      hideBar = false;
      return;
    }
    if (k == 141) {
      send("");
      return;
    }
    if (k == 140) {
      if (words.length > 0 && chinese()) send("");
      page = 0;
      shift = false;
      return;
    }
    if (k >= 120 && k < 129) {
      int n = k - 120;
      if (chinese()) send(Integer.toString(n + 1));
      else if (n < words.length) commit(words[n]);
      return;
    }
    if (k >= 110 && k < 116) {
      page = k - 110;
      shift = false;
      return;
    }
    if (k == 117 && marker != null) {
      try {
        if (!heom) {
          if (!marker.delete() && marker.exists()) return;
        } else {
          marker.getParentFile().mkdirs();
          marker.createNewFile();
        }
        heom = !marker.exists();
        if (!chinese()) {
          ViewGroup v = (ViewGroup) current.get();
          if (v != null) ((ViewGroup) v.getChildAt(3)).getChildAt(3).performLongClick();
        }
        page = -1;
        shift = false;
        expanded = false;
        View kb = current.get();
        if (kb != null) kb.invalidate();
      } catch (java.io.IOException e) {
        android.util.Log.w("CJTW", "Scheme switch", e);
      }
      return;
    }
    if (k == 116) {
      View v = current.get();
      if (v instanceof Keys) {
        page = -1;
        shift = false;
        expanded = false;
        ((Keys) v).openSymbols();
      }
      return;
    }
    if (k == 105) {
      page = -1;
      m.requestHideSelf(0);
      return;
    }
    if (k == 100) {
      android.view.inputmethod.InputMethodManager picker =
          (android.view.inputmethod.InputMethodManager)
              m.getSystemService(Context.INPUT_METHOD_SERVICE);
      if (picker != null) picker.showInputMethodPicker();
      return;
    }
    if (k == 101 || k == 104) {
      if (chinese() && words.length > 0) {
        if (shown >= (k == 101 ? 4 : 5)) choose(offset + (k == 101 ? 3 : 4));
      } else if (chinese()) Punctuation.emit(ic(), k == 101 ? "，" : "。");
      else commit(k == 101 ? "," : ".");
      return;
    }
    if (k == 102 || k == 103) {
      if (chinese() && words.length > 0) nextRow(k == 103);
      else key(k == 102 ? 21 : 22);
      return;
    }
    if (k < 0 || page < 0 || k >= pages[page].length) return;
    String s = pages[page][k];
    if (s.equals("=") || s.equals("＝")) {
      if (Calc.input == null) {
        Calc.set("");
        page = 0;
      } else if (Calc.input.isEmpty()) {
        Calc.clear();
        commit("=");
      } else if (Calc.choices != null) act(171);
      return;
    }
    if (Calc.input != null) {
      String v = Calc.input;
      if ((cols() == 5 && k == 14) || (cols() == 7 && k == 27)) {
        if (v.isEmpty()) Calc.clear();
        else Calc.set(v.substring(0, v.length() - 1));
        return;
      }
      if (k == cols() - 1) {
        Calc.clear();
        return;
      }
      if (cols() == 5 && k == 19) {
        act(171);
        return;
      }
      s = s.replace('＋', '+').replace('－', '-').replace('×', '*').replace('÷', '/');
      if (s.equals("（）"))
        s = v.isEmpty() || "+-*/(".contains(v.substring(v.length() - 1)) ? "(" : ")";
      if (s.length() == 1 && "0123456789+-*/.()".contains(s) && !Calc.append(s))
        Quick.toast(m, "純數字最多一萬位，算式最多 96 字元");
      return;
    }
    if (k == cols() - 1) {
      page = -1;
      shift = false;
      return;
    }
    if ((cols() == 5 && k == 14) || (cols() == 7 && k == 27)) {
      key(67);
      return;
    }
    if (cols() == 5 && k == 19) {
      int opt =
          m.getCurrentInputEditorInfo() == null
              ? 0
              : m.getCurrentInputEditorInfo().imeOptions & 255;
      if (opt > 1 && !shift && !m.sendDefaultEditorAction(true)) key(66);
      else if (opt <= 1 || shift) key(66);
      return;
    }
    if (page == 5) {
      switch (k) {
        case 0:
          edit(android.R.id.selectAll);
          break;
        case 1:
          edit(android.R.id.undo);
          break;
        case 2:
          key(19);
          break;
        case 3:
          edit(android.R.id.redo);
          break;
        case 5:
          edit(android.R.id.cut);
          break;
        case 6:
          key(21);
          break;
        case 7:
          shift = !shift;
          break;
        case 8:
          key(22);
          break;
        case 9:
          commit(" ");
          break;
        case 10:
          edit(android.R.id.copy);
          break;
        case 11:
          key(122);
          break;
        case 12:
          key(20);
          break;
        case 13:
          key(123);
          break;
        case 15:
          edit(android.R.id.paste);
          break;
        case 16:
          key(61);
          break;
        case 17:
          key(122);
          shift = true;
          key(123);
          shift = false;
          break;
        case 18:
          key(112);
          break;
      }
    } else if (page == 1 && s.length() == 2 && "“‘〔【｛「『（《〈".indexOf(s.charAt(0)) >= 0) {
      InputConnection c = ic();
      if (c == null) return;
      CharSequence t = c.getSelectedText(0);
      boolean wrap = t != null && t.length() > 0;
      c.beginBatchEdit();
      c.commitText(wrap ? s.substring(0, 1) + t + s.substring(1) : s, 1);
      c.endBatchEdit();
      if (!wrap) key(21);
    } else commit(s);
  }

  static boolean activeChinese = true;

  private static boolean englishSubmode(String sub) {
    return "en".equalsIgnoreCase(sub)
        || "ascii".equalsIgnoreCase(sub)
        || "A".equals(sub)
        || "English".equalsIgnoreCase(sub)
        || "英文".equals(sub)
        || "西文".equals(sub);
  }

  public static void engine(View board, String id, String sub) {
    Punctuation.reset();
    activeChinese = "rime".equals(id) && !englishSubmode(sub);
    if (!activeChinese) update(new String[0]);

    board.invalidate();
    board.postInvalidateOnAnimation();
    repaint();
  }

  static boolean chinese() {
    return activeChinese;
  }

  static final Runnable hold =
      new Runnable() {
        public void run() {
          int k = down;
          View ownerView = owner.get();
          if (!active || k < 0 || ownerView == null || !ownerView.isShown()) return;
          if (page == 0 && k == 17 && Calc.input != null) {
            handled = true;
            Context c = ownerView.getContext();
            try {
              android.content.ClipData clip =
                  ((android.content.ClipboardManager) c.getSystemService(Context.CLIPBOARD_SERVICE))
                      .getPrimaryClip();
              CharSequence raw = clip == null ? null : clip.getItemAt(0).getText();
              if (raw == null || raw.length() > 16000) throw new IllegalArgumentException();
              String num = raw.toString().trim();
              if (num.matches("-?[0-9]{1,3}(?:,[0-9]{3})++(?:\\.[0-9]++)?"))
                num = num.replace(",", "");
              if (!Calc.number.matcher(Calc.input + num).matches() || !Calc.append(num))
                throw new IllegalArgumentException();
              repaint();
            } catch (Exception e) {
              Quick.toast(c, "請複製一萬位以內的數字");
            }
            return;
          }
          if ((page == 0 && k == 9) || ((page == 1 || page == 2) && k == 26)) {
            handled = true;
            Context ctx = ownerView.getContext();
            ctx.startActivity(
                new android.content.Intent(ctx, Config.class)
                    .addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK));
            return;
          }
          if (k == 140) {
            page = 5;
            handled = true;
            repaint();
            return;
          }

          if (k == 101) {
            Punctuation.emit(ic(), chinese() ? "？" : "?");
            handled = true;
            return;
          }
          if (k == 100) {
            handled = true;
            Context ctx = ownerView.getContext();
            ctx.startActivity(
                new android.content.Intent(ctx, Config.class)
                    .addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK));
            return;
          }
          if (Calc.input == null && page == 0 && k < 20 && k % 5 == 0) {
            commit(alt[k / 5]);
            handled = true;
            return;
          }
          if ((k == 102 || k == 103) && !chinese()) {
            View v = current.get();
            if (v instanceof ViewGroup)
              ((ViewGroup) ((ViewGroup) v).getChildAt(3)).getChildAt(2).performClick();
            handled = true;
            return;
          }
          if ((k == 102 || k == 103) && words.length > 0) return;
          if (k == 102
              || k == 103
              || page >= 0
                  && ((cols() == 5 && k == 14)
                      || (cols() == 7 && k == 27)
                      || page == 5 && (k == 2 || k == 6 || k == 8 || k == 12 || k == 18))) {
            act(k);
            handled = true;
            View root = owner.get();
            if (root != null) root.postDelayed(this, 75);
          }
        }
      };

  public static boolean touch(ViewGroup root, InputMethodService m, MotionEvent e) {
    int a = e.getActionMasked();
    if (a == 0) {
      if (!geometry(root)) return false;
      if (ime.get() != m) ime = new WeakReference<>(m);
      dx = e.getX() - left;
      dy = e.getY();
      down = hit(dx, dy);
      handled = false;
      active = down >= 0;
      if (tracker != null) {
        tracker.recycle();
        tracker = null;
      }
      if (expanded && dy >= bar && dy < bar + gridHeight()) {
        dragging = false;
        grab = scroll;
        velocity = 0;
        tracker = VelocityTracker.obtain();
        tracker.addMovement(e);
      }
      if (active) root.postDelayed(hold, down == 101 ? 180 : 360);
      return active;
    }
    if (!active) return false;
    if (tracker != null) {
      tracker.addMovement(e);
      float d = dy - e.getY();
      if (Math.abs(d) > 5 * unit) dragging = true;
      if (dragging) {
        handled = true;
        moveGrid(grab + d);
      }
      if (a == 1 || a == 3) {
        if (dragging && a == 1) {
          tracker.computeCurrentVelocity(1000, 3200 * unit);
          velocity = -tracker.getYVelocity();
          tick = SystemClock.uptimeMillis();
        }
        tracker.recycle();
        tracker = null;
      }
    }
    if (a == 2 && Math.abs(dy - e.getY()) > unit * 12) root.removeCallbacks(hold);
    if (a == 1 || a == 3) {
      root.removeCallbacks(hold);
      if (a == 1 && !handled && down >= 0) {
        float d = Math.abs(e.getY() - dy);
        boolean swipe =
            d > Math.min(unit * 23, h * .15f) && d > Math.abs(e.getX() - left - dx) * 1.35f;
        if (Calc.input == null && page == 0 && down < 20 && down % 5 == 0 && swipe)
          commit(alt[down / 5]);
        else if (down == 101 && swipe) Punctuation.emit(ic(), chinese() ? "？" : "?");
        else if (down == 140 && swipe && root instanceof Clip) ((Clip) root).openClip();
        else if ((down == 102 || down == 103) && swipe && !chinese()) commit(" ");
        else act(down);
      }
      down = -1;
      active = false;
      repaint();
    }
    return true;
  }
}
