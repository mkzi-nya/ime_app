package cjtw;

import static cjtw.Quick.*;

import android.content.*;
import android.content.pm.*;
import android.os.*;
import android.view.inputmethod.*;
import java.io.*;
import java.util.*;
import java.util.concurrent.*;
import org.json.JSONObject;

final class Local {
  static final Handler main = new Handler(Looper.getMainLooper());
  static final ExecutorService pool = Executors.newFixedThreadPool(2);

  static Intent lookup(Context c, String name) {
    String q = name.trim().toLowerCase(Locale.ROOT);
    if (q.isEmpty()) return null;
    PackageManager pm = c.getPackageManager();
    Intent query = new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER);
    ComponentName best = null;
    int shortest = Integer.MAX_VALUE;
    for (ResolveInfo r : pm.queryIntentActivities(query, 0)) {
      ActivityInfo a = r.activityInfo;
      if (a == null || !a.exported || !a.enabled || !a.applicationInfo.enabled) continue;
      try {
        String label = r.loadLabel(pm).toString().trim().toLowerCase(Locale.ROOT);
        if (!label.contains(q)) continue;
        int len = label.equals(q) ? 0 : label.codePointCount(0, label.length());
        ComponentName app = new ComponentName(a.packageName, a.name);
        if (len < shortest || len == shortest && app.compareTo(best) < 0) {
          shortest = len;
          best = app;
        }
      } catch (RuntimeException ignored) {
      }
    }
    return best == null
        ? null
        : Intent.makeMainActivity(best)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED);
  }

  static String output(InputStream stream) throws IOException {
    ByteArrayOutputStream buf = new ByteArrayOutputStream();
    byte[] b = new byte[4096];
    int n;
    while ((n = stream.read(b)) != -1) {
      if (buf.size() + n > 65536) throw new IOException("輸出超過 64 KiB");
      buf.write(b, 0, n);
    }
    return buf.toString("UTF-8");
  }

  static void execute(Context c, InputConnection ic, String path, String data, JSONObject rule)
      throws Exception {
    File file = script(path);
    boolean open = file.getName().equals("app.sh");
    String mode = open ? "clear" : rule.optString("output", "replace");
    if (!mode.matches("clear|replace|append|insert|none")) throw new IOException("未知回填模式");
    Reply.prepare(c, ic, mode, rule.optBoolean("trimFinalNewline", true));
    String id = Reply.token;
    pool.execute(
        () -> {
          File tmp = null;
          java.lang.Process proc = null;
          try {
            if (open) {
              Intent app = lookup(c, data);
              main.post(
                  () -> {
                    if (!id.equals(Reply.token)) return;
                    try {
                      if (Reply.finish("") && app != null) c.startActivity(app);
                    } catch (Exception ignored) {
                    } finally {
                      Reply.cancel();
                    }
                  });
              return;
            }
            String body = read(file).replace("\r\n", "\n");
            tmp = File.createTempFile("delegate", ".tmp", c.getCacheDir());
            String prefix =
                "termux() { [ $# -eq 1 ] || exit 2; printf '%s' \"$1\" > \"$NYA_REQUEST\" || exit"
                    + " 2; cat; exit 0; }\n";
            ProcessBuilder pb =
                new ProcessBuilder("/system/bin/sh", "-c", prefix + body, file.getAbsolutePath());
            pb.directory(root);
            pb.environment().put("HOME", root.getAbsolutePath());
            pb.environment().put("NYA_REQUEST", tmp.getAbsolutePath());
            pb.redirectError(new File("/dev/null"));
            proc = pb.start();
            final java.lang.Process child = proc;
            main.postDelayed(
                () -> {
                  if (child.isAlive()) child.destroyForcibly();
                },
                15000);
            try (OutputStream stdin = proc.getOutputStream()) {
              stdin.write(data.getBytes("UTF-8"));
            }
            String result = output(proc.getInputStream());
            if (proc.waitFor() != 0) throw new IOException("腳本退出碼非零");
            String request = read(tmp);
            main.post(
                () -> {
                  if (!id.equals(Reply.token)) return;
                  try {
                    if (!request.isEmpty()) {
                      if (Reply.current()) Quick.run(c, path, result, rule, ic, request);
                    } else Reply.finish(result);
                  } catch (Exception e) {
                    toast(c, e.getMessage());
                  } finally {
                    if (id.equals(Reply.token)) Reply.cancel();
                  }
                });
          } catch (Exception ex) {
            main.post(
                () -> {
                  if (id.equals(Reply.token)) {
                    Reply.cancel();
                    toast(c, "指令 · " + ex.getMessage());
                  }
                });
          } finally {
            if (tmp != null) tmp.delete();
            if (proc != null) proc.destroy();
          }
        });
  }
}
