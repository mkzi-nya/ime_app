package cjtw;

import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.SurroundingText;
import java.lang.ref.WeakReference;
import java.util.ArrayDeque;

/** Editor-local, bounded commit history. Never persisted. */
public final class Undo {
  private static final String SIGNAL = "\ue000CJTW.undo.86\ue001";
  private static final ArrayDeque<String> history = new ArrayDeque<>();
  private static final ArrayDeque<Integer> pending = new ArrayDeque<>();
  private static int end = -1, units;
  private static boolean privateField;
  private static WeakReference<InputConnection> owner;

  public static void clear() {
    history.clear();
    pending.clear();
    units = 0;
    owner = null;
    end = -1;
  }

  static void editor(EditorInfo info) {
    int kind = info.inputType & 15, v = info.inputType & 0xff0;
    privateField = (kind == 1 && (v == 128 || v == 144 || v == 224)) || (kind == 2 && v == 16);
    if (privateField) clear();
  }

  private static void expect(int caret) {
    end = caret;
    pending.addLast(caret);
    if (pending.size() > 100) pending.removeFirst();
  }

  public static void selection(int start, int stop) {
    if (start != stop) {
      clear();
      return;
    }
    if (pending.contains(start)) {
      while (!pending.isEmpty() && pending.removeFirst() != start) {}
    } else if (start != end) clear();
  }

  private static void record(InputConnection ic, String value, int start) {
    if (owner == null || owner.get() != ic || start != end) clear();
    if (privateField || start < 0 || value == null || value.isEmpty() || value.length() > 262144) {
      clear();
      return;
    }
    if (owner == null) owner = new WeakReference<>(ic);
    history.addLast(value);
    units += value.length();
    while (history.size() > 100 || units > 262144) units -= history.removeFirst().length();
    expect(start + value.length());
  }

  static String latest(InputConnection ic) {
    return owner != null && owner.get() == ic && !history.isEmpty() ? history.peekLast() : "";
  }

  static void direct(InputConnection ic, String text) {
    if (android.os.Build.VERSION.SDK_INT >= 31 && !privateField) {
      SurroundingText t = ic.getSurroundingText(0, 0, 0);
      if (t != null && t.getOffset() >= 0 && t.getSelectionStart() == t.getSelectionEnd())
        record(ic, text, t.getOffset() + t.getSelectionStart());
      else clear();
    }
    if (!ic.commitText(text, 1)) clear();
  }

  static boolean replaceMark(InputConnection ic, String before, String after) {
    if (privateField || android.os.Build.VERSION.SDK_INT < 31 || !before.equals(latest(ic)))
      return false;
    int n = before.length();
    ic.beginBatchEdit();
    try {
      SurroundingText t = ic.getSurroundingText(n, 0, 0);
      if (t == null || t.getOffset() < 0 || t.getSelectionStart() != t.getSelectionEnd())
        return false;
      int pos = t.getSelectionStart();
      if (pos < n
          || t.getOffset() + pos != end
          || !before.contentEquals(t.getText().subSequence(pos - n, pos))) return false;
      if (!ic.setSelection(end - n, end)) return false;
      if (!ic.commitText(after, 1)) {
        ic.setSelection(end, end);
        return false;
      }
      history.removeLast();
      history.addLast(after);
      units += after.length() - n;
      expect(end + after.length() - n);
      return true;
    } finally {
      ic.endBatchEdit();
    }
  }

  public static boolean process(InputConnection ic, String value, int start) {
    if (Punctuation.DOT.equals(value)) {
      Punctuation.period(ic);
      return true;
    }
    if (Punctuation.COMMA.equals(value)) {
      Punctuation.emit(ic, "，");
      return true;
    }
    String prefix = "\ue000CJTW.quick.";
    if (value != null && value.startsWith(prefix) && value.length() > prefix.length()) {
      int n = prefix.length();
      Quick.apply(ic, value.substring(n, n + 1), privateField);
      return true;
    }
    if (!SIGNAL.equals(value)) {
      record(ic, value, start);
      return false;
    }
    if (owner == null
        || owner.get() != ic
        || history.isEmpty()
        || android.os.Build.VERSION.SDK_INT < 31) {
      clear();
      return true;
    }
    String expected = history.peekLast();
    int n = expected.length();
    ic.beginBatchEdit();
    try {
      SurroundingText t = ic.getSurroundingText(n, 0, 0);
      if (t == null || t.getSelectionStart() != t.getSelectionEnd()) {
        clear();
        return true;
      }
      int at = t.getSelectionStart(), cursor = t.getOffset() < 0 ? start : t.getOffset() + at;
      if (at < n || cursor != end || !expected.contentEquals(t.getText().subSequence(at - n, at))) {
        clear();
        return true;
      }
      if (ic.deleteSurroundingText(n, 0)) {
        history.removeLast();
        units -= n;
        expect(end - n);
      } else clear();
    } finally {
      ic.endBatchEdit();
    }
    return true;
  }
}
