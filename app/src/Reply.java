package cjtw;

import android.app.PendingIntent;
import android.content.*;
import android.os.*;
import android.view.inputmethod.*;
import java.util.UUID;

public class Reply extends BroadcastReceiver {
  static String token, original, mode;
  static InputConnection connection;
  static PendingIntent pending;
  static int start, end;
  static boolean strip;

  static void cancel() {
    if (pending != null) pending.cancel();
    token = original = mode = null;
    connection = null;
    pending = null;
  }

  static ExtractedText field(InputConnection ic) throws Exception {
    ExtractedText t = ic.getExtractedText(new ExtractedTextRequest(), 0);
    if (t == null
        || t.startOffset != 0
        || t.partialStartOffset >= 0
        || t.text == null
        || t.text.length() > 8192) throw new Exception("無法讀取完整文字或長度超過 8192");
    return t;
  }

  static PendingIntent prepare(Context c, InputConnection ic, String output, boolean trim)
      throws Exception {
    cancel();
    ExtractedText t = field(ic);
    original = t.text.toString();
    start = t.selectionStart;
    end = t.selectionEnd;
    connection = ic;
    mode = output;
    strip = trim;
    String id = UUID.randomUUID().toString();
    token = id;
    pending =
        PendingIntent.getBroadcast(
            c,
            0,
            new Intent(c, Reply.class).setAction(id),
            PendingIntent.FLAG_ONE_SHOT | PendingIntent.FLAG_MUTABLE);
    new Handler(Looper.getMainLooper())
        .postDelayed(
            () -> {
              if (id.equals(token)) {
                cancel();
                Quick.toast(c, "指令等待逾時");
              }
            },
            60000);
    return pending;
  }

  public void onReceive(Context c, Intent it) {
    if (token == null || !token.equals(it.getAction())) return;
    try {
      Bundle b = it.getBundleExtra("result");
      if (b == null || b.getInt("err", -1) > 0 || b.getInt("exitCode", -1) != 0)
        throw new Exception("腳本未成功，請檢查 Termux 設定及腳本");
      String val = b.getString("stdout", "");
      if (val.length() > 65536
          || Integer.parseInt(b.getString("stdout_original_length", "0")) > val.length())
        throw new Exception("腳本輸出過長或已截斷");
      finish(val);
    } catch (Exception e) {
      Quick.toast(c, e.getMessage());
    } finally {
      cancel();
    }
  }

  static boolean current() throws Exception {
    return current(false);
  }

  static boolean current(boolean sync) throws Exception {
    InputConnection ic = Panel.ic();
    if (ic == null || ic != connection || !Panel.visible || (!sync && Panel.words.length != 0))
      return false;
    ExtractedText now = field(ic);
    return original.contentEquals(now.text)
        && now.selectionStart == start
        && now.selectionEnd == end;
  }

  static boolean finish(String val) throws Exception {
    return finish(val, false);
  }

  static boolean finish(String val, boolean sync) throws Exception {
    if (!current(sync)) return false;
    if (strip) val = val.replaceFirst("\\r?\\n\\z", "");
    if (mode.equals("none")) return true;
    if (mode.equals("clear")) val = "";
    InputConnection ic = connection;
    ic.beginBatchEdit();
    try {
      if ((mode.equals("clear") || mode.equals("replace"))
          && !ic.setSelection(0, original.length())) return false;
      if (mode.equals("append") && !ic.setSelection(original.length(), original.length()))
        return false;
      Undo.clear();
      return ic.commitText(val, 1);
    } finally {
      ic.endBatchEdit();
    }
  }
}
