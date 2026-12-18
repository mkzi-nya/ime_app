package cjtw;

import android.os.SystemClock;
import android.view.inputmethod.InputConnection;

/** Only change an adjacent mark committed by this keyboard in the same editor. */
final class Punctuation {
  static final String DOT = "\ue000CJTW.dot\ue001";
  static final String COMMA = "\ue000CJTW.comma\ue001";
  static final int WINDOW_MS = 450;
  private static long lastMark, lastDot;
  private static String previous = "";
  private static boolean doubleDot;

  static void reset() {
    previous = "";
    lastMark = lastDot = 0;
    doubleDot = false;
  }

  static void key(String label, long when) {
    if ("。".equals(label)) {
      doubleDot = lastDot != 0 && when - lastDot <= WINDOW_MS;
      lastDot = doubleDot ? 0 : when;
    } else {
      lastDot = 0;
    }
  }

  static String narrow(String mark) {
    switch (mark) {
      case "，":
        return ",";
      case "。":
        return ".";
      case "；":
        return ";";
      case "：":
        return ":";
      case "？":
        return "?";
      case "！":
        return "!";
      case "“":
      case "”":
        return "\"";
      case "、":
        return "\\";
      case "……":
        return "...";
      case "——":
        return "--";
      default:
        return null;
    }
  }

  static void period(InputConnection ic) {
    boolean half = doubleDot;
    lastDot = 0;
    doubleDot = false;
    emit(ic, half ? "." : "。");
  }

  static void emit(InputConnection ic, String mark) {
    if (ic == null) return;
    long now = SystemClock.uptimeMillis();
    String half = narrow(mark);
    if (half != null
        && previous.equals(mark)
        && now - lastMark <= WINDOW_MS
        && Undo.replaceMark(ic, mark, half)) {
      reset();
      return;
    }
    Undo.direct(ic, mark);
    previous = half == null ? "" : mark;
    lastMark = now;
  }
}
