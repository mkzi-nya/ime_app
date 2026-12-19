package cjtw;

import static cjtw.Panel.*;

import android.view.*;
import java.lang.ref.WeakReference;
import java.util.WeakHashMap;

public final class Flick implements Runnable {
  private static final WeakHashMap<View, Flick> sessions = new WeakHashMap<>();
  static final String alpha = "QWERTYUIOPASDFGHJKLZXCVBNM";
  static final String[] zh = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "", "……", "@", "；", "！", "-", "#", "“", "”",
    "", "", "", "", "——", "、", "："
  };
  static final String[] en = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "", "*", "@", ";", "!", "-", "#", "'", "$",
    "\\", "", "", "", "_", "/", ":"
  };
  static long lastShift;
  final WeakReference<View> v;
  String name;
  boolean fired, up, moving, cn;
  float y, x, threshold;
  long start;

  Flick(View a) {
    v = new WeakReference<>(a);
  }

  public static boolean handle(View a, MotionEvent event) {
    if (!(a.getParent() instanceof ViewGroup)) return false;
    ViewGroup row = (ViewGroup) a.getParent();
    View kb = Gao.current.get();
    if (kb == null || row.getParent() != kb) return false;
    int i = ((ViewGroup) kb).indexOfChild(row), j = row.indexOfChild(a);
    if (i < 0 || i >= 4 || j < 0 || j >= Gao.names[i].length) return false;
    Flick f = sessions.get(a);
    if (f == null) {
      f = new Flick(a);
      sessions.put(a, f);
    }
    return f.process(a, event, Gao.names[i][j]);
  }

  static final android.util.SparseArray<Flick> fingers = new android.util.SparseArray<>();

  static void releaseAll() {
    for (int i = 0; i < fingers.size(); i++) {
      Flick f = fingers.valueAt(i);
      View target = f.v.get();
      if (target != null) target.removeCallbacks(f);
    }
    fingers.clear();
  }

  public static boolean dispatchKeys(ViewGroup kb, MotionEvent e) {
    if (!Gao.valid(kb) || kb != Gao.current.get()) return false;
    int action = e.getActionMasked(), index = e.getActionIndex();
    if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_CANCEL) releaseAll();
    if (action == MotionEvent.ACTION_CANCEL) return true;
    if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
      float x = e.getX(index), y = e.getY(index);
      boolean land = Geo.land(kb);
      int head = Geo.head(kb);
      int row = Geo.row(y - head, kb.getHeight() - head, land);
      ViewGroup line = (ViewGroup) kb.getChildAt(row);
      int col = Geo.col(kb.getWidth(), Geo.inset(kb), row, x, land);
      if (col < 0) return true;
      View a = line.getChildAt(col);
      // Preserve press order on overlapping taps, even when the second finger lifts first.
      for (int i = 0; i < fingers.size(); i++) {
        Flick old = fingers.valueAt(i);
        View child = old.v.get();
        if (child != null && !old.fired && !old.up && old.typingKey()) {
          int pointer = e.findPointerIndex(fingers.keyAt(i));
          if (pointer < 0) continue;
          float ox = e.getX(pointer), oy = e.getY(pointer);
          // A small sideways drift is still a tap. Leave deliberate flicks to ACTION_UP.
          if (Math.abs(ox - old.x) >= child.getWidth()
              || Math.abs(oy - old.y) >= old.threshold) continue;
          old.processAt(child, MotionEvent.ACTION_UP, ox, oy, e.getEventTime(), old.name);
          old.fired = true;
        }
      }
      Flick f = new Flick(a);
      fingers.put(e.getPointerId(index), f);
      f.processAt(a, MotionEvent.ACTION_DOWN, x, y, e.getEventTime(), Gao.names[row][col]);
    } else if (action == MotionEvent.ACTION_MOVE
        || action == MotionEvent.ACTION_UP
        || action == MotionEvent.ACTION_POINTER_UP) {
      boolean lift = action != MotionEvent.ACTION_MOVE;
      for (int i = 0; i < e.getPointerCount(); i++) {
        if (lift && i != index) continue;
        int id = e.getPointerId(i);
        Flick f = fingers.get(id);
        if (f == null) continue;
        View a = f.v.get();
        if (a != null && !f.fired)
          f.processAt(
              a,
              lift ? MotionEvent.ACTION_UP : MotionEvent.ACTION_MOVE,
              e.getX(i),
              e.getY(i),
              e.getEventTime(),
              f.name);
        if (lift) {
          if (a != null) a.removeCallbacks(f);
          fingers.remove(id);
        }
      }
    }
    return true;
  }

  boolean typingKey() {
    return alpha.contains(name) || "—".equals(name) || "，".equals(name) || "。".equals(name);
  }

  boolean process(View a, MotionEvent e, String label) {
    return processAt(a, e.getActionMasked(), e.getX(), e.getY(), e.getEventTime(), label);
  }

  boolean processAt(View a, int action, float px, float py, long time, String label) {
    switch (action) {
      case MotionEvent.ACTION_DOWN:
        a.removeCallbacks(this);
        name = label;
        x = px;
        y = py;
        start = time;
        fired = up = moving = false;
        cn = chinese();
        threshold =
            Math.min(a.getHeight() * .51f, 27 * a.getResources().getDisplayMetrics().density);
        a.postDelayed(this, name.equals("⌫") ? 340 : name.equals("—") ? 290 : typingKey() ? 255 : 180);
        break;
      case MotionEvent.ACTION_MOVE:
      case MotionEvent.ACTION_UP:
        float dy = y - py, dx = Math.abs(x - px);
        boolean fast = alpha.contains(name) && time - start < 100;
        float travel = Math.abs(dy);
        float limit =
            Math.max(
                threshold * (fast ? 1.32f : 1f),
                android.view.ViewConfiguration.get(a.getContext()).getScaledTouchSlop() * 1.45f);
        if (travel > limit && travel > dx * 1.35f) up = true;
        if (up || dx > threshold || Math.abs(dy) > threshold * .75f) {
          moving = true;
          a.removeCallbacks(this);
        }
        if (action == MotionEvent.ACTION_UP) {
          a.removeCallbacks(this);
          if (!fired) {
            if (up && travel > limit * .78f && travel > dx * 1.1f) alt(a, true);
            else if ((fast && dx < a.getWidth() * 1.45f && Math.abs(dy) < a.getHeight())
                || (dx < Math.max(a.getWidth() * .95f, threshold * 1.6f)
                    && dy > -a.getHeight() * 1.4f)) {
              if (cn) Punctuation.key(name, time);
              View board = Gao.current.get();
              if (!cn && "Shift".equals(name) && board instanceof Keys) {
                Keys keys = (Keys) board;
                boolean twice = lastShift != 0 && time - lastShift < 400 && keys.capsLevel() == 2;
                keys.switchCapsState(twice);
                lastShift = keys.capsLevel() == 2 ? time : 0;
                board.invalidate();
                return true;
              }
              lastShift = 0;
              if (cn && offset > 0 && ("—".equals(name) || "，".equals(name) || "。".equals(name))) {
                int n = "—".equals(name) ? 0 : "，".equals(name) ? 1 : 2;
                if (n < shown) choose(offset + n);
              } else a.performClick();
            }
          }
        }
        break;
      case MotionEvent.ACTION_CANCEL:
        a.removeCallbacks(this);
        fired = true;
        break;
    }
    return true;
  }

  public void run() {
    View a = v.get();
    if (a == null || !a.isShown() || moving) return;
    if (name.equals("⌫")) {
      a.performClick();
      fired = true;
      a.postDelayed(this, 65);
      return;
    }
    if (!fired) {
      fired = true;
      alt(a, false);
    }
  }

  void alt(View a, boolean swipe) {
    int idx = alpha.indexOf(name);
    if (name.equals("—")) {
      if (!swipe) {
        a.performLongClick();
        return;
      }
      if (cn && words.length > 0) {
        toggleGrid();
        repaint();
      } else if (!cn) a.performClick();
      return;
    }
    if (name.equals("Shift")) {
      if (swipe) {
        hideBar = !hideBar;
        repaint();
      } else {
        page = 5;
        repaint();
      }
      return;
    }
    if (name.equals("⌫")) {
      if (cn && words.length > 0) send("");
      else edit(android.R.id.undo);
      return;
    }
    if (name.equals("Enter")) {
      if (swipe) edit(android.R.id.redo);
      else {
        light = !light;
        repaint();
        View kb = Gao.current.get();
        if (kb != null) kb.invalidate();
      }
      return;
    }
    if (name.equals("，")) {
      literal(cn ? "？" : "?");
      return;
    }
    if (name.equals("。")) {
      literal(cn ? "。" : "♪");
      return;
    }
    if (name.equals("A")) {
      edit(android.R.id.selectAll);
      return;
    }
    if (name.equals("X")) {
      edit(android.R.id.cut);
      return;
    }
    if (name.equals("C")) {
      edit(android.R.id.copy);
      return;
    }
    if (name.equals("V")) {
      edit(android.R.id.paste);
      return;
    }
    if (name.equals("Z") && cn) {
      if (swipe) send(".");
      else send("`");
      return;
    }
    if (idx >= 0) literal((cn ? zh : en)[idx]);
  }

  static void literal(String s) {
    if (chinese() && words.length > 0) {
      android.view.inputmethod.InputConnection target = ic();
      choose(offset);
      View v = owner.get();
      if (v != null) {
        v.postDelayed(
            () -> {
              if (ic() == target) Punctuation.emit(target, s);
            },
            40);
        return;
      }
    }
    if (chinese()) Punctuation.emit(ic(), s);
    else commit(s);
  }
}
