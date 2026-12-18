"""Override the Android install number for an optional local upgrade build."""
import pathlib
import sys

code = int(sys.argv[1])
if not 0 <= code <= 2100000000:
    raise ValueError("Android versionCode out of range")
manifest = pathlib.Path("resources/AndroidManifest.xml")
xml = manifest.read_text()
if 'android:versionCode="0"' not in xml:
    raise ValueError("Missing versionCode")
manifest.write_text(xml.replace('android:versionCode="0"', f'android:versionCode="{code}"'))
config = pathlib.Path("resources/apktool.yml")
config.write_text(config.read_text().replace("versionCode: 0", f"versionCode: {code}"))
