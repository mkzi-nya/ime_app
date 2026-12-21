#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
SDK="${ANDROID_HOME:-$HOME/Library/Android/sdk}"
export PATH="$JAVA_HOME/bin:$SDK/build-tools/35.0.0:$PATH"
NDK="${ANDROID_NDK_HOME:-$SDK/ndk/27.2.12479018}"
python3 scripts/bootstrap.py
cd build
if [[ "${1:-}" != --fast ]]; then
    apktool d -f -r deps/base.apk -o stock
    (cd stock && git apply --no-index ../../patches/keyboard.patch)
    apktool b stock -o touch.apk
    apktool d -f -s deps/base.apk -o resources
    (cd resources && git apply --no-index ../../patches/resources.patch && cp -R ../../app/res/. res/)
    python3 ../scripts/version.py "${VERSION_CODE:-0}"
    apktool b resources -o resources.apk
    unzip -p deps/plugin.apk lib/arm64-v8a/librime.so >librime.so
    ln -sf deps/wan.dict wan.dict
    python3 -c "import shutil; shutil.rmtree('pack', ignore_errors=True)"
    mkdir -p pack
    cp ../engine/pack/cjtw.dict.yaml pack/
    "${CXX:-c++}" -O3 -std=c++17 ../engine/native/trie.cpp -o trie
    python3 ../scripts/bridge.py
    mkdir -p mainland/pack
    ln -sf ../wan.dict mainland/wan.dict
    ln -sf ../../pack/cjtw.lm mainland/pack/cjtw.lm
    for name in base ext; do
        ln -sf "../deps/$name.dict" "mainland/$name.dict"
    done
    python3 -m pip install --target mainland/lib 'opencc==1.4.2'
    (
        cd mainland
        PYTHONPATH=lib python3 ../../scripts/mainland.py
        python3 ../../scripts/lex.py | ../trie
        python3 ../../scripts/segments.py
    )
    python3 ../scripts/context.py
fi
XZ_CLANG=("$NDK"/toolchains/llvm/prebuilt/*/bin/aarch64-linux-android23-clang)
XZ_FLAGS=(-O3 -std=c11 -I../engine/native/xz -DXZ_USE_CRC64 -DXZ_DEC_ANY_CHECK -DXZ_DEC_CONCATENATED -DXZ_DEC_ARM64)
for src in ../engine/native/xz/xz_crc32.c ../engine/native/xz/xz_crc64.c ../engine/native/xz/xz_dec_stream.c ../engine/native/xz/xz_dec_lzma2.c ../engine/native/xz/xz_dec_bcj.c; do
    "${XZ_CLANG[0]}" "${XZ_FLAGS[@]}" -c "$src" -o "$(basename "$src" .c).o"
done
"$NDK"/toolchains/llvm/prebuilt/*/bin/aarch64-linux-android23-clang++ -O3 -std=c++17 -shared -fPIC -static-libstdc++ -Wl,-z,max-page-size=16384 ../engine/native/engine.cpp xz_crc32.o xz_crc64.o xz_dec_stream.o xz_dec_lzma2.o xz_dec_bcj.o -L. -lrime -o libcjtw.so
for suffix in bin roots cost grams; do
    cp "mainland/pack/cjtw.$suffix" pack/
done
if [[ ! -s pack/cjtw.habits || ../scripts/habits.py -nt pack/cjtw.habits || pack/cjtw.dict.yaml -nt pack/cjtw.habits || wan.dict -nt pack/cjtw.habits ]]; then
    python3 ../scripts/habits.py
fi
if [[ ! -s pack/cjtw.ctx || ../scripts/context.py -nt pack/cjtw.ctx || ../engine/pack/cjtw.dict.yaml -nt pack/cjtw.ctx ]]; then
    cp ../engine/pack/cjtw.dict.yaml pack/
    python3 ../scripts/context.py
fi
cp -R ../engine/pack/. pack/
# Stage the verified CJWIN002 model and the verified jointbench companion.
cp ../engine/pack/cjtw.window pack/cjtw.window
rm -f pack/cjtw.q8 pack/cjtw.window2
python3 -c "import shutil; [shutil.rmtree(d, ignore_errors=True) for d in ('classes','dex')]"
mkdir -p classes dex
javac -encoding UTF-8 -cp "$SDK/platforms/android-34/android.jar:deps/*" -source 8 -target 8 -d classes ../app/src/*.java
d8 --lib "$SDK/platforms/android-34/android.jar" --min-api 23 --output dex classes/cjtw/*.class deps/*.jar
python3 ../scripts/package.py
zipalign -f -P 16 4 unsigned.apk aligned.apk
if [[ -n "${SIGNING_STORE:-}" ]]; then
    apksigner sign --ks "$SIGNING_STORE" --ks-pass env:SIGNING_PASSWORD --out nya-1.2-arm64-v8a.apk aligned.apk
    apksigner verify --min-sdk-version 31 --max-sdk-version 31 nya-1.2-arm64-v8a.apk
else
    echo "Unsigned and aligned: build/aligned.apk"
fi
