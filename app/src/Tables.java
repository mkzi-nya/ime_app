package cjtw;

import android.content.Context;
import java.io.*;
import java.security.MessageDigest;
import org.json.JSONObject;

/** Editable input tables can be larger than the configuration editor's size limit. */
final class Tables {
  private static String copy(InputStream input, File target) throws Exception {
    MessageDigest hash = MessageDigest.getInstance("SHA-256");
    try (InputStream in = input;
        FileOutputStream out = target == null ? null : new FileOutputStream(target)) {
      byte[] data = new byte[32768];
      for (int n; (n = in.read(data)) != -1; ) {
        hash.update(data, 0, n);
        if (out != null) out.write(data, 0, n);
      }
      if (out != null) out.getFD().sync();
    }
    StringBuilder hex = new StringBuilder();
    for (byte b : hash.digest()) hex.append(Integer.toHexString(256 + (b & 255)).substring(1));
    return hex.toString();
  }

  static void update(Context c, File root, JSONObject state, String folder) {
    File dir = new File(root, "tables");
    dir.mkdirs();
    for (String name : new String[] {"heom.keys", "cjtw.keys", "cjtw.emoji"}) {
      String key = "tables/" + name;
      File dst = new File(dir, name);
      if (dst.isFile() && Defaults.VERSION.equals(state.optString("version:" + key))) continue;
      File tmp = null;
      try {
        tmp = File.createTempFile("table", ".tmp", dir);
        String fresh = copy(c.getAssets().open("usr/share/rime-data/" + name), tmp);
        String old = dst.exists() ? copy(new FileInputStream(dst), null) : "";
        if (!old.isEmpty() && !old.equals(fresh) && !old.equals(state.optString(key))) {
          File backup = new File(root, folder + key);
          backup.getParentFile().mkdirs();
          if (!backup.createNewFile() || !copy(new FileInputStream(dst), backup).equals(old))
            continue;
        } else if (!old.equals(fresh) && !tmp.renameTo(dst)) continue;
        state.put(key, fresh).put("version:" + key, Defaults.VERSION);
      } catch (Exception e) {
        android.util.Log.w("Nya", "Table update deferred: " + name);
      } finally {
        if (tmp != null) tmp.delete();
      }
    }
  }
}
