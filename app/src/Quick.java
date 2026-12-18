package cjtw;

import android.content.*;
import android.view.inputmethod.*;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.regex.*;
import org.json.*;

final class Quick {
  static File root, json;
  static final String PERM = "com.termux.permission.RUN_COMMAND";

  static synchronized void init(File base, Context c) {
    if (base == null) return;
    root = new File(base, "config/nya");
    new File(root, "cmd").mkdirs();
    json = new File(root, "quick.json");
    Defaults.update(c, root);
  }

  static void save(File f, String s) throws Exception {
    byte[] data = s.getBytes(StandardCharsets.UTF_8);
    if (data.length > 65536) throw new IOException("超過 64 KiB");
    File tmp = File.createTempFile("nya", ".tmp", f.getParentFile());
    try {
      try (FileOutputStream out = new FileOutputStream(tmp)) {
        out.write(data);
      }
      if (!tmp.renameTo(f)) throw new IOException("無法儲存");
    } finally {
      tmp.delete();
    }
  }

  static String read(File f) throws Exception {
    if (!f.isFile()) throw new IOException("找不到 " + f.getName());
    if (f.length() > 65536) throw new IOException("超過 64 KiB");
    byte[] data = new byte[(int) f.length()];
    try (DataInputStream in = new DataInputStream(new FileInputStream(f))) {
      in.readFully(data);
    }
    return StandardCharsets.UTF_8.newDecoder().decode(java.nio.ByteBuffer.wrap(data)).toString();
  }

  static File script(String path) throws Exception {
    if (path.startsWith("~~/")) path = path.substring(1);
    if (!path.matches("~/cmd/[\\p{L}\\p{N}_-]+\\.sh")) throw new IOException("腳本名稱無效");
    File f = new File(root, path.substring(2));
    if (!f.getCanonicalFile().getParentFile().equals(new File(root, "cmd").getCanonicalFile()))
      throw new IOException("路徑無效");
    return f;
  }

  static void toast(Context c, String t) {
    android.widget.Toast.makeText(c, t, 1).show();
  }

  static String fill(String s, Matcher m) {
    Matcher p = Pattern.compile("\\{([0-9]+)\\}").matcher(s);
    StringBuffer b = new StringBuffer();
    while (p.find()) {
      String val = m.group(Integer.parseInt(p.group(1)));
      p.appendReplacement(b, Matcher.quoteReplacement(val == null ? "" : val));
    }
    p.appendTail(b);
    return b.toString();
  }

  static void run(
      Context c, String path, String data, JSONObject rule, InputConnection ic, String body)
      throws Exception {
    if (body.indexOf(0) >= 0 || data.indexOf(0) >= 0) throw new IOException("內容包含空字元");
    if (c.checkSelfPermission(PERM) != 0) throw new IOException("請安裝 Termux，長按 = 授權");
    String k = "com.termux.RUN_COMMAND";
    Intent it =
        new Intent(k)
            .setClassName("com.termux", "com.termux.app.RunCommandService")
            .putExtra(k + "_PATH", "/data/data/com.termux/files/usr/bin/bash")
            .putExtra(
                k + "_ARGUMENTS",
                new String[] {
                  "-c",
                  "head -c \"$1\" | bash -c \"$2\" \"$3\"",
                  "nya",
                  String.valueOf(data.getBytes(StandardCharsets.UTF_8).length),
                  body,
                  path
                })
            .putExtra(k + "_STDIN", data)
            .putExtra(k + "_BACKGROUND", true);
    String output = rule.optString("output", "replace");
    if (!output.matches("replace|append|insert|none")) throw new IOException("未知回填模式");
    Reply.cancel();
    if (!output.equals("none"))
      it.putExtra(
          k + "_PENDING_INTENT",
          Reply.prepare(c, ic, output, rule.optBoolean("trimFinalNewline", true)));
    try {
      if (c.startService(it) == null) throw new IOException("無法啟動 Termux");
    } catch (Exception ex) {
      Reply.cancel();
      throw ex;
    }
  }

  static void apply(InputConnection ic, String key, boolean secret) {
    android.inputmethodservice.InputMethodService c = Panel.ime.get();
    if (c == null || c.getCurrentInputConnection() != ic) return;
    try {

      JSONObject cfg = new JSONObject(read(json));
      JSONObject extra = cfg.optJSONObject(Panel.heom ? "heom" : "cangjie");
      String value =
          (extra != null && extra.has(key) ? extra : cfg.getJSONObject("symbols"))
              .optString(key, "");
      if (value.equals("@repeat")) value = secret ? "" : Undo.latest(ic);
      else if (value.equals("@rules")) {
        if (secret
            || c.getCurrentInputEditorInfo() == null
            || c.getCurrentInputEditorInfo().inputType == 0) return;
        value = cfg.optString("fallback", "");
        JSONArray rules = cfg.getJSONArray("rules");
        for (int i = 0; i < rules.length(); i++) {
          JSONObject r = rules.getJSONObject(i);
          String src = r.optString("source", "field");
          CharSequence text;
          if (src.equals("selection")) text = ic.getSelectedText(0);
          else if (src.equals("before")) text = ic.getTextBeforeCursor(8192, 0);
          else if (src.equals("field")) {
            ExtractedText t = ic.getExtractedText(new ExtractedTextRequest(), 0);
            if (t == null || t.startOffset != 0 || t.partialStartOffset >= 0 || t.text == null)
              throw new IOException("無法取得完整輸入框文字");
            text = t.text;
          } else throw new IOException("未知來源");
          if (text == null) continue;
          if (text.length() > 8192) throw new IOException("輸入超過 8192 字元");
          Matcher m = Pattern.compile(r.getString("pattern")).matcher(text);
          if (!m.matches()) continue;
          String action = r.getString("action");
          if (action.equals("local") || action.equals("termux")) {
            String path = fill(r.getString("script"), m),
                data = fill(r.optString("stdin", "{0}"), m);
            String cmd = script(path).getName();
            if ((cmd.equals("重载.sh") || cmd.equals("重載.sh")) && !script(path).exists()) {
              new File(Panel.marker.getParentFile(), "nya-reload").createNewFile();
              Reply.prepare(c, ic, "clear", false);
              try {
                Reply.finish("", true);
              } finally {
                Reply.cancel();
              }
              toast(c, "下次輸入時重載碼表");
              return;
            }
            if (cmd.equals("time.sh") && !script(path).exists()) {
              Reply.prepare(c, ic, "replace", false);
              try {
                java.text.SimpleDateFormat f =
                    new java.text.SimpleDateFormat(
                        "yyyy年MM月dd日 EEEE HH:mm:ss.SSS XXX", java.util.Locale.TAIWAN);
                Reply.finish(
                    f.format(new java.util.Date()) + " (" + f.getTimeZone().getID() + ")", true);
              } finally {
                Reply.cancel();
              }
              return;
            }
            File lua = new File(root, "cmd/" + cmd.substring(0, cmd.length() - 3) + ".lua");
            if (!script(path).exists() && lua.isFile()) {
              Script.run(c, ic, lua, data);
              return;
            }
            if (path.startsWith("~~/")) action = "local";
            if (action.equals("local") || path.endsWith("/app.sh"))
              Local.execute(c, ic, path, data, r);
            else run(c, path, data, r, ic, read(script(path)));
            return;
          }
          if (!action.equals("insert")) throw new IOException("未知動作");
          value = fill(r.getString("text"), m);
          break;
        }
      }
      if (!value.isEmpty()) Undo.direct(ic, value);
    } catch (Exception ex) {
      toast(c, "快符 · " + ex.getMessage());
    }
  }
}
