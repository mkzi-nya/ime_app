from frontend import independent
import zipfile as z, json, hashlib, re, pathlib

b = z.ZipFile("deps/base.apk")
touch = z.ZipFile("touch.apk")
r = z.ZipFile("deps/plugin.apk")
d = "assets/descriptor.json"
data = json.loads(b.read(d))
extra = json.loads(r.read(d))
data["symlinks"] = extra["symlinks"]
out = z.ZipFile("unsigned.apk", "w", 8, compresslevel=9)


def put(k, v):
    if k.startswith("assets/"):
        key = k[7:]
        for a in pathlib.PurePosixPath(key).parents:
            if str(a) != ".":
                data["files"][str(a)] = ""
        data["files"][key] = hashlib.sha256(v).hexdigest()
    out.writestr(k, v, 0 if k.startswith("lib/") else 8)


resources = z.ZipFile("resources.apk")


def branded(k):
    return k in ("AndroidManifest.xml", "resources.arsc") or k.startswith("res/")


for item in resources.infolist():
    if branded(item.filename):
        out.writestr(item.filename, resources.read(item), item.compress_type)
for f in b.infolist():
    if branded(f.filename):
        continue
    k = f.filename
    if k == "classes.dex":
        out.writestr(k, touch.read(k), f.compress_type)
        continue
    if k in (d, "META-INF/CERT.SF", "META-INF/CERT.RSA", "META-INF/MANIFEST.MF"):
        continue
    if k.startswith("assets/usr/share/fcitx5/default/"):
        put(k, b"[DefaultInputMethod]\n0=rime\n")
    else:
        out.writestr(k, independent(k, b.read(f)), f.compress_type)
for k in r.namelist():
    if k.startswith(("lib/", "assets/usr/")) and k not in b.NameToInfo:
        v = r.read(k)
        if k.endswith("/default.yaml"):
            v = re.sub(
                b"schema_list:.*?switcher:",
                b"schema_list:\n  - schema: cjtw\n\nswitcher:",
                v,
                flags=re.S,
            )
        if k.endswith("inputmethod/rime.conf"):
            v = (
                re.sub(
                    r"^Name.*?=.*$",
                    lambda m: m[0].split("=")[0] + "=智慧倉頡五代",
                    v.decode(),
                    flags=re.M,
                )
                .replace("Label=ㄓ", "Label=倉")
                .encode()
            )
        put(k, v)
put("classes3.dex", pathlib.Path("dex/classes.dex").read_bytes())
put("lib/arm64-v8a/libcjtw.so", pathlib.Path("libcjtw.so").read_bytes())
for f in pathlib.Path("pack").rglob("*"):
    if f.name.startswith(".") or f.suffix == ".wild":
        continue
    if f.is_file():
        put(
            "assets/usr/share/rime-data/" + str(f.relative_to("pack")),
            f.read_bytes().replace(b"get_user_data_dir()", b"get_shared_data_dir()"),
        )
data["sha256"] = hashlib.sha256(json.dumps(data["files"]).encode()).hexdigest()
out.writestr(d, json.dumps(data))
for root in ("fonts", "defaults"):
    for path in sorted(pathlib.Path("..", root).rglob("*")):
        if path.is_file() and not path.name.startswith("."):
            out.write(path, "assets/" + str(path.relative_to("..")))
out.close()
