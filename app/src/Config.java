package cjtw;

import android.app.*;
import android.os.Bundle;
import android.widget.*;
import java.io.*;
import java.util.regex.*;
import org.json.*;

public class Config extends Activity {
  EditText editor;
  File file;
  TextView title;

  void load(File f) {
    try {
      String s = f.exists() ? Quick.read(f) : "";
      file = f;
      title.setText(f.getName());
      editor.setText(s);
    } catch (Exception e) {
      Quick.toast(this, e.getMessage());
    }
  }

  void save() {
    try {
      String s = editor.getText().toString();
      if (file.equals(Quick.json)) {
        JSONObject j = new JSONObject(s);
        j.getJSONObject("symbols");
        JSONArray a = j.getJSONArray("rules");
        for (int i = 0; i < a.length(); i++)
          Pattern.compile(a.getJSONObject(i).getString("pattern"));
      }
      if (file.exists())
        Quick.save(new File(file.getParentFile(), file.getName() + ".bak"), Quick.read(file));
      Quick.save(file, s);
      Quick.toast(this, "已儲存 · " + file.getName());
    } catch (Exception e) {
      Quick.toast(this, e.getMessage());
    }
  }

  protected void onCreate(Bundle b) {
    super.onCreate(b);
    getWindow().addFlags(android.view.WindowManager.LayoutParams.FLAG_SECURE);
    Quick.init(getExternalFilesDir(null), this);
    if (Quick.root == null) {
      finish();
      return;
    }

    LinearLayout box = new LinearLayout(this);
    box.setOrientation(1);
    title = new TextView(this);
    title.setPadding(24, 32, 24, 12);
    box.addView(title);
    LinearLayout row = new LinearLayout(this);
    box.addView(row);
    for (String s : new String[] {"配置", "腳本", "授權", "儲存"}) {
      Button btn = new Button(this);
      btn.setText(s);
      row.addView(btn, new LinearLayout.LayoutParams(0, -2, 1));
      btn.setOnClickListener(
          v -> {
            if (s.equals("儲存")) save();
            if (s.equals("配置")) load(Quick.json);
            if (s.equals("授權")) {
              if (checkSelfPermission(Quick.PERM) == 0) Quick.toast(this, "Termux 已授權");
              else if (getPackageManager().getLaunchIntentForPackage("com.termux") == null)
                Quick.toast(this, "請先安裝並初始化 Termux");
              else requestPermissions(new String[] {Quick.PERM}, 1);
            }
            if (s.equals("腳本")) {
              EditText name = new EditText(this);
              name.setSingleLine();
              name.setHint("demo");
              new AlertDialog.Builder(this)
                  .setTitle("開啟或新增腳本（不含 .sh）")
                  .setView(name)
                  .setPositiveButton(
                      "開啟",
                      (d, i) -> {
                        try {
                          if (name.getText().toString().matches("app|ai"))
                            throw new IOException("保留指令，請在配置目錄管理");
                          load(Quick.script("~/cmd/" + name.getText() + ".sh"));
                        } catch (Exception e) {
                          Quick.toast(this, e.getMessage());
                        }
                      })
                  .show();
            }
          });
    }
    editor = new EditText(this);
    editor.setGravity(48);
    editor.setTypeface(android.graphics.Typeface.MONOSPACE);
    editor.setTextSize(14);
    box.addView(editor, new LinearLayout.LayoutParams(-1, 0, 1));
    setContentView(box);
    load(Quick.json);
  }

}
