from frontend import independent
import zipfile as z, json, hashlib, re, pathlib, tarfile, tempfile, os, subprocess

b = z.ZipFile("deps/base.apk")
touch = z.ZipFile("touch.apk")
r = z.ZipFile("deps/plugin.apk")
d = "assets/descriptor.json"
data = json.loads(b.read(d))
extra = json.loads(r.read(d))
data["symlinks"] = extra["symlinks"]
out = z.ZipFile("unsigned.apk", "w", 8, compresslevel=9)


def omit_asset(k):
    """Drop unused non-CJ schemes while retaining runtime libraries."""
    if not k.startswith("assets/usr/share/"):
        return False
    rel = k[len("assets/usr/share/"):]
    exact = {
        "libime/zh_CN.lm", "libime/sc.dict", "libime/zh_CN.lm.predict",
        "libime/extb.dict", "fcitx5/unicode/charselectdata",
        "rime-data/essay.txt", "rime-data/pinyin.yaml",
        "rime-data/stroke.dict.yaml", "rime-data/stroke.schema.yaml",
        "fcitx5/inputmethod/pinyin.conf",
        "fcitx5/inputmethod/shuangpin.conf",
        "fcitx5/inputmethod/db.conf", "fcitx5/inputmethod/wbpy.conf",
        "fcitx5/inputmethod/wbx.conf", "fcitx5/inputmethod/zrm.conf",
        "fcitx5/addon/pinyin.conf", "fcitx5/addon/pinyinhelper.conf",
        "fcitx5/table/wbpy.main.dict", "fcitx5/table/wbx.main.dict",
        "fcitx5/table/zrm.main.dict", "fcitx5/table/db.main.dict",
        "rime-data/cjtw.bin", "rime-data/cjtw.ctx", "rime-data/cjtw.cost",
        "rime-data/cjtw.dialog", "rime-data/cjtw.grams", "rime-data/cjtw.window",
        "rime-data/cjtw.window2", "rime-data/cjtw.q8", "rime-data/cjtw.rows",
        "rime-data/cjtw.cost.compact", "rime-data/cjtw.dialog.compact",
        "rime-data/cjtw.dict.yaml", "rime-data/cjtw.habits", "rime-data/cjtw.keys",
        "rime-data/heom.keys", "rime-data/cjtw.cloze", "rime-data/cjtw.roots",
        "rime-data/cjtw_bundle.tar.xz", "rime-data/luna_quanpin.schema.yaml",
    }
    return (rel in exact or rel.startswith("rime-data/luna_pinyin") or
            rel.startswith("fcitx5/pinyinhelper/") or
            rel.startswith("fcitx5/pinyin/") or
            rel == "fcitx5/lua/imeapi/extensions/pinyin.lua")


def put(k, v, stored=False):
    if k.startswith("assets/"):
        key = k[7:]
        for a in pathlib.PurePosixPath(key).parents:
            if str(a) != ".":
                data["files"][str(a)] = ""
        data["files"][key] = hashlib.sha256(v).hexdigest()
    out.writestr(k, v, 0 if stored or k.startswith("lib/") else 8)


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
    if omit_asset(k):
        continue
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
        if omit_asset(k):
            continue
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
    if f.name.startswith(".") or f.suffix in (".wild", ".lm", ".seg"):
        continue
    if omit_asset("assets/usr/share/rime-data/" + str(f.relative_to("pack"))):
        continue
    if f.is_file():
        put(
            "assets/usr/share/rime-data/" + str(f.relative_to("pack")),
            f.read_bytes().replace(b"get_user_data_dir()", b"get_shared_data_dir()"),
        )
 # Build one solid archive containing exactly the 12 verified members.
bundle = pathlib.Path("cjtw_bundle.tar.xz")
compact = pathlib.Path("/tmp/trie_diet/all_assets")
tar_raw = pathlib.Path("cjtw_bundle.tar")
with tarfile.open(tar_raw, "w", format=tarfile.USTAR_FORMAT) as archive:
    def add_file(src, name):
        info = archive.gettarinfo(str(src), arcname=name)
        info.mtime = 0
        with open(src, "rb") as fh:
            archive.addfile(info, fh)
    add_file(pathlib.Path("/tmp/trie_diet/cjtw.rows"), "cjtw.rows")
    add_file(compact / "cjtw.cost.compact", "cjtw.cost.compact")
    add_file(compact / "cjtw.dialog.compact", "cjtw.dialog.compact")
    add_file(compact / "cjtw.window.compact", "cjtw.window.shuffle")
    for name in ("cjtw.ctx", "cjtw.grams", "cjtw.dict.yaml", "cjtw.habits",
                 "cjtw.keys", "heom.keys", "cjtw.cloze", "cjtw.roots"):
        add_file(pathlib.Path("pack") / name, name)
with open(bundle, "wb") as dst, open(tar_raw, "rb") as src:
    # Keep the embedded decoder's dictionary bounded for IME startup RAM.
    subprocess.run(["xz", "-9", "--lzma2=dict=32MiB", "--check=crc32", "-c"], stdin=src, stdout=dst, check=True)
tar_raw.unlink()
put("assets/usr/share/rime-data/cjtw_bundle.tar.xz", bundle.read_bytes(), stored=True)
bundle.unlink()
# DataManager.sync() treats every descriptor file entry as a mandatory
# AssetManager.open() source.  Prune omitted files and refresh hashes from the
# exact asset bytes that will be written to the APK.  Fonts/defaults remain
# ordinary app assets and are intentionally outside this data descriptor.
asset_bytes = {
    name[7:]: out.read(name)
    for name in out.namelist()
    if name.startswith("assets/") and name != "assets/descriptor.json"
}
tracked = set(data["files"])
kept = {}
for key in tracked:
    if key in asset_bytes:
        kept[key] = hashlib.sha256(asset_bytes[key]).hexdigest()
    elif any(name.startswith(key + "/") for name in asset_bytes):
        kept[key] = ""
data["files"] = kept
data["sha256"] = hashlib.sha256(json.dumps(data["files"]).encode()).hexdigest()
# Re-write descriptor after the bundle entry has been registered.
out.writestr(d, json.dumps(data))
for root in ("fonts", "defaults"):
    for path in sorted(pathlib.Path("..", root).rglob("*")):
        if path.is_file() and not path.name.startswith("."):
            if root == "fonts" and path.name in ("PlangothicP1-Regular.ttf", "PlangothicP2-Regular.ttf"):
                staged = pathlib.Path("/tmp/font_slim/work") / path.name.replace(".ttf", "_subsetA.ttf")
                out.write(staged, "assets/fonts/" + path.name)
            else:
                out.write(path, "assets/" + str(path.relative_to("..")))
out.close()
