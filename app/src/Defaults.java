package cjtw;

import static cjtw.Quick.*;

import android.content.Context;
import java.io.*;
import java.security.MessageDigest;
import java.util.regex.Pattern;
import org.json.*;

final class Defaults {
  static final String VERSION = "1.0";

  static String hash(String text) throws Exception {
    byte[] sum = MessageDigest.getInstance("SHA-256").digest(text.getBytes("UTF-8"));
    StringBuilder out = new StringBuilder();
    for (byte b : sum) out.append(Integer.toHexString((b & 255) + 256).substring(1));
    return out.toString();
  }

  static String asset(Context c, String path) throws Exception {
    try (InputStream in = c.getAssets().open(path)) {
      return Local.output(in);
    }
  }

  static boolean valid(String name, String text) {
    try {
      if (name.equals("quick.json")) {
        JSONObject o = new JSONObject(text);
        o.getJSONObject("symbols");
        JSONArray a = o.getJSONArray("rules");
        for (int i = 0; i < a.length(); i++)
          Pattern.compile(a.getJSONObject(i).getString("pattern"));
      } else if (name.equals("ai.json")) new JSONObject(text);
      else if (name.endsWith(".lua")) Script.globals().load(text, "ai.lua");
      return true;
    } catch (Exception | StackOverflowError e) {
      return false;
    }
  }

  static void update(Context c, File root) {
    if (!root.isDirectory()) return;
    try {
      JSONObject legacy = new JSONObject(asset(c, "defaults/previous.json"));
      File index = new File(root, ".defaults.json");
      JSONObject prev = new JSONObject();
      if (index.isFile())
        try {
          prev = new JSONObject(read(index));
        } catch (Exception ignored) {
        }
      JSONObject next = new JSONObject(prev.toString());
      String folder = "backups/" + VERSION + "-" + System.currentTimeMillis() + "/";
      for (String name :
          new String[] {"quick.json", "cmd/demo.sh", "cmd/ai.lua", "cmd/统计.lua", "ai.json"}) {
        try {
          String fresh = asset(c, "defaults/" + name), digest = hash(fresh);
          File dst = new File(root, name);
          String prior = prev.optString(name, "");
          boolean upgrade = !VERSION.equals(prev.optString("version:" + name));
          if (!dst.isFile() && !dst.exists()) {
            if (!digest.equals(prior) || name.equals("quick.json")) save(dst, fresh);
          } else if (upgrade || !digest.equals(prior)) {
            String old = read(dst), actual = hash(old);
            boolean original =
                actual.equals(prior)
                    || (prior.isEmpty() && legacy.getJSONArray(name).toString().contains(actual));
            if (!actual.equals(digest)) {
              boolean required = !name.equals("cmd/demo.sh") && !valid(name, old);
              if (!original && !name.equals("cmd/demo.sh")) {
                File bak = new File(root, folder + name);
                bak.getParentFile().mkdirs();
                if (bak.exists()) throw new IOException();
                save(bak, old);
                if (!read(bak).equals(old)) throw new IOException();
              }
              if (original || required) {
                if (!read(dst).equals(old)) throw new IOException();
                save(dst, fresh);
              }
            }
          }
          next.put(name, digest).put("version:" + name, VERSION);
        } catch (Exception ex) {
          android.util.Log.w("Nya", "Configuration preserved: " + name);
        }
      }
      Tables.update(c, root, next, folder);
      if (!next.toString().equals(prev.toString())) save(index, next.toString());
      File example = new File(root, "defaults/" + VERSION + "/quick.json");
      if (!example.exists()) {
        example.getParentFile().mkdirs();
        save(example, asset(c, "defaults/quick.json"));
      }
    } catch (Exception ex) {
      android.util.Log.w("Nya", "Configuration update deferred");
    }
  }
}
