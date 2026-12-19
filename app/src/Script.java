package cjtw;

import android.content.Context;
import android.util.Base64;
import android.view.inputmethod.InputConnection;
import java.io.*;
import java.text.*;
import java.util.*;
import java.util.concurrent.*;
import javax.crypto.Mac;
import javax.crypto.spec.SecretKeySpec;
import okhttp3.*;
import org.json.*;
import org.luaj.vm2.*;
import org.luaj.vm2.compiler.LuaC;
import org.luaj.vm2.lib.*;

final class Script {
  static File settings() {
    return new File(Quick.root, "ai.json");
  }

  static final Map<String, String> memory = new HashMap<>();
  static final OkHttpClient client =
      new OkHttpClient.Builder()
          .followRedirects(false)
          .followSslRedirects(false)
          .retryOnConnectionFailure(false)
          .callTimeout(50, TimeUnit.SECONDS)
          .build();

  // Bound both attempts to the 60-second editor reply window.
  static String chat(String url, String auth, String body, int seconds) {
    if (!url.startsWith("https://")) return null;
    Request req = new Request.Builder().url(url).header("Authorization", auth)
        .post(RequestBody.create(MediaType.parse("application/json"), body)).build();
    Call call = client.newBuilder().callTimeout(seconds, TimeUnit.SECONDS)
        .readTimeout(seconds, TimeUnit.SECONDS).build().newCall(req);
    try (Response res = call.execute()) {
      if (!res.isSuccessful() || res.body() == null) return null;
      String text = get(new JSONObject(Local.output(res.body().byteStream())),
          "choices.0.message.content");
      return text == null || text.trim().isEmpty() ? null : text;
    } catch (Exception e) {
      return null;
    }
  }

  static void reset() {
    memory.clear();
    Reply.cancel();
    client.dispatcher().cancelAll();
  }

  static String b64(byte[] data) {
    return Base64.encodeToString(data, Base64.NO_WRAP);
  }

  static String get(JSONObject obj, String path) throws Exception {
    Object cur = obj;
    for (String s : path.split("\\.")) {
      if (cur instanceof JSONObject) cur = ((JSONObject) cur).opt(s);
      else if (cur instanceof JSONArray) cur = ((JSONArray) cur).opt(Integer.parseInt(s));
      else return null;
    }
    return cur == null || cur == JSONObject.NULL ? null : cur.toString();
  }

  interface Op {
    String call(Varargs args) throws Exception;
  }

  static void bind(Globals g, String name, Op op) {
    g.set(
        name,
        new VarArgFunction() {
          public Varargs invoke(Varargs args) {
            try {
              String s = op.call(args);
              return s == null ? NIL : valueOf(s);
            } catch (Exception e) {
              throw new LuaError("operation failed");
            }
          }
        });
  }

  static Globals globals() {
    Globals g = new Globals();
    g.load(new BaseLib());
    g.load(new PackageLib());
    g.load(new TableLib());
    g.load(new StringLib());
    g.load(
        new DebugLib() {
          int n;

          public void onInstruction(int pc, Varargs v, int top) {
            if (++n > 1500000) throw new LuaError("limit");
          }
        });
    LuaC.install(g);
    for (String name :
        new String[] {
          "require",
          "module",
          "package",
          "dofile",
          "loadfile",
          "load",
          "loadstring",
          "debug",
          "print",
          "pcall",
          "xpcall"
        }) g.set(name, LuaValue.NIL);
    return g;
  }

  static void run(Context c, InputConnection ic, File script, String input) throws Exception {
    String source = Quick.read(script), key = script.getName();
    JSONObject config =
        key.equals("ai.lua") && settings().exists()
            ? new JSONObject(Quick.read(settings()))
            : new JSONObject();
    String signature = Defaults.hash(source + "\n" + config.toString());
    String marker = key + ":signature";
    if (!signature.equals(memory.get(marker))) {
      memory.remove(key);
      memory.put(marker, signature);
    }
    final String previous = memory.get(key);
    Reply.prepare(c, ic, "replace", false);
    String id = Reply.token;
    Local.pool.execute(
        () -> {
          try {
            Globals g = globals();
            g.set(
                "counters",
                new VarArgFunction() {
                  public Varargs invoke(Varargs ignored) {
                    String day =
                        new java.text.SimpleDateFormat("yyyyMMdd", Locale.ROOT).format(new Date());
                    long today = 0, total = 0;
                    try {
                      String[] rows =
                          Quick.read(new File(Panel.marker.getParentFile(), "nya-count.tsv"))
                              .split("\n");
                      total = Long.parseLong(rows[2]);
                      if (day.equals(rows[0])) today = Long.parseLong(rows[1]);
                    } catch (Exception ignoredRead) {
                    }
                    return varargsOf(
                        new LuaValue[] {
                          valueOf(day), valueOf(Long.toString(today)), valueOf(Long.toString(total))
                        });
                  }
                });
            g.set("context", previous == null ? "" : previous);
            g.set("input", input);
            SimpleDateFormat fmt =
                new SimpleDateFormat("EEE, dd MMM yyyy HH:mm:ss 'GMT'", Locale.US);
            fmt.setTimeZone(TimeZone.getTimeZone("GMT"));
            g.set("date", fmt.format(new Date()));
            bind(g, "config", a -> get(config, a.checkjstring(1)));
            bind(g, "get", a -> get(new JSONObject(a.checkjstring(1)), a.checkjstring(2)));
            bind(g, "quote", a -> JSONObject.quote(a.checkjstring(1)));
            bind(g, "base64", a -> b64(a.checkjstring(1).getBytes("UTF-8")));
            bind(
                g,
                "escape",
                a -> java.net.URLEncoder.encode(a.checkjstring(1), "UTF-8").replace("+", "%20"));
            bind(
                g,
                "hmac64",
                a -> {
                  Mac m = Mac.getInstance("HmacSHA256");
                  m.init(new SecretKeySpec(a.checkjstring(1).getBytes("UTF-8"), "HmacSHA256"));
                  return b64(m.doFinal(a.checkjstring(2).getBytes("UTF-8")));
                });
            bind(
                g,
                "chat",
                a -> {
                  String auth = a.checkjstring(3), body = a.checkjstring(4);
                  String answer = chat(a.checkjstring(1), auth, body, 18);
                  if (answer != null || !id.equals(Reply.token)) return answer;
                  return chat(a.checkjstring(2), auth, body, 37);
                });
            bind(
                g,
                "post",
                a -> {
                  String url = a.checkjstring(1);
                  if (!url.startsWith("https://")) throw new IOException();
                  Request req =
                      new Request.Builder()
                          .url(url)
                          .header("Authorization", a.checkjstring(2))
                          .post(
                              RequestBody.create(
                                  MediaType.parse("application/json"), a.checkjstring(3)))
                          .build();
                  try (Response res = client.newCall(req).execute()) {
                    if (!res.isSuccessful()) throw new IOException();
                    return Local.output(res.body().byteStream());
                  }
                });
            bind(
                g,
                "websocket",
                a -> {
                  socket(a.checkjstring(1), a.checkjstring(2), a.checkfunction(3));
                  return "";
                });
            Varargs output = g.load(source, key).invoke();
            String text = output.optjstring(1, null),
                hint = output.optjstring(2, null),
                next = g.get("context").checkjstring();
            if (next.length() > 65536 || text != null && text.length() > 65536)
              throw new IOException();
            Local.main.post(
                () -> {
                  if (!id.equals(Reply.token)) return;
                  try {
                    if (text != null && Reply.finish(text)) memory.put(key, next);
                    if (hint != null) Quick.toast(c, hint);
                  } catch (Exception ignored) {
                  } finally {
                    Reply.cancel();
                  }
                });
          } catch (Exception | StackOverflowError e) {
            Local.main.post(
                () -> {
                  if (id.equals(Reply.token)) {
                    Reply.cancel();
                    Quick.toast(c, "腳本執行失敗，請檢查配置、網路與服務權限");
                  }
                });
          }
        });
  }

  static void socket(String url, String payload, LuaFunction callback) throws Exception {
    if (!url.startsWith("wss://")) throw new IOException();
    BlockingQueue<String> frames = new ArrayBlockingQueue<>(512);
    WebSocket socket =
        client.newWebSocket(
            new Request.Builder().url(url).build(),
            new WebSocketListener() {
              public void onOpen(WebSocket ws, Response res) {
                ws.send(payload);
              }

              public void onFailure(WebSocket ws, Throwable t, Response res) {
                frames.offer("");
              }

              public void onClosing(WebSocket ws, int code, String reason) {
                frames.offer("");
              }

              public void onMessage(WebSocket ws, String s) {
                if (s.length() > 65536 || !frames.offer(s)) ws.cancel();
              }
            });
    long until = System.nanoTime() + TimeUnit.SECONDS.toNanos(50);
    try {
      for (int n = 0; n < 4096; n++) {
        String s = frames.poll(until - System.nanoTime(), TimeUnit.NANOSECONDS);
        if (s == null || s.isEmpty()) throw new IOException();
        if (callback.call(LuaValue.valueOf(s)).toboolean()) return;
      }
      throw new IOException();
    } finally {
      socket.cancel();
    }
  }
}
