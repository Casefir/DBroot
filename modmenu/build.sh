#!/usr/bin/env bash
# Build the DBroot Mod Menu: native libdbmenu.so, dbinject/dbinput helpers and DBrootModMenu.apk.
set -euo pipefail
cd "$(dirname "$0")"

ROOT="$(cd .. && pwd)"
SDK="${ANDROID_SDK:-/opt/android-sdk}"
BT="$SDK/build-tools/37.0.0"
if [ ! -x "$BT/aapt2" ]; then
    BT="$(ls -d "$SDK"/build-tools/* | tail -1)"
fi
ANDROID_JAR="${ANDROID_JAR:-/home/drake/toolchain/sdk/platforms/android-34/android.jar}"
JDK_BIN="${JDK_BIN:-/home/drake/toolchain/jdk/bin}"
JAVAC="$JDK_BIN/javac"
[ -x "$JAVAC" ] || JAVAC="$(command -v javac)"
KEYSTORE="$ROOT/build/fexzploit.keystore"
KS_PASS="dbroot123"
KS_ALIAS="dbroot"

mkdir -p build/classes build/dex assets

CC_ANDROID=(clang --target=aarch64-linux-android30 -O2 -ffreestanding -fno-builtin
    -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables
    -fno-omit-frame-pointer -mno-outline-atomics)

echo "[*] Building libdbmenu.so"
clang --target=aarch64-linux-android30 -O2 -fPIC -shared -nostdlib -fno-stack-protector \
    -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-exceptions -fno-rtti \
    -mno-outline-atomics -Wl,--build-id=none -Wl,-z,max-page-size=4096 \
    -o build/libdbmenu.so native/dbmenu.c

echo "[*] Building dbinject"
"${CC_ANDROID[@]}" -fPIE -nostdlib -static-pie -Wl,-e,_start -Wl,--build-id=none \
    -Wl,-z,max-page-size=4096 -o build/dbinject native/dbinject.c

echo "[*] Building dbinput"
"${CC_ANDROID[@]}" -fPIE -nostdlib -static-pie -Wl,-e,_start -Wl,--build-id=none \
    -Wl,-z,max-page-size=4096 -o build/dbinput native/dbinput.c

cp build/libdbmenu.so assets/libdbmenu.so
cp build/dbinject assets/dbinject
cp build/dbinput assets/dbinput

echo "[*] Compiling Java"
rm -rf build/classes build/dex
mkdir -p build/classes build/dex
"$JAVAC" -encoding UTF-8 --release 11 -classpath "$ANDROID_JAR" -d build/classes \
    $(find java -name '*.java')

echo "[*] Dexing"
"$BT/d8" --lib "$ANDROID_JAR" --min-api 29 --release --output build/dex \
    $(find build/classes -name '*.class')

echo "[*] Linking resources + assets"
"$BT/aapt2" link -o build/base.apk -I "$ANDROID_JAR" \
    --manifest AndroidManifest.xml -A assets --min-sdk-version 29 --target-sdk-version 34

echo "[*] Packaging"
cp build/base.apk build/unsigned.apk
(cd build/dex && zip -q ../unsigned.apk classes.dex)
"$BT/zipalign" -f -p 4 build/unsigned.apk build/aligned.apk
"$BT/apksigner" sign --ks "$KEYSTORE" --ks-pass "pass:$KS_PASS" --key-pass "pass:$KS_PASS" \
    --ks-key-alias "$KS_ALIAS" --v1-signing-enabled false --v2-signing-enabled true \
    --v3-signing-enabled true --out "$ROOT/DBrootModMenu.apk" build/aligned.apk
"$BT/apksigner" verify --verbose "$ROOT/DBrootModMenu.apk"
ls -l "$ROOT/DBrootModMenu.apk" build/libdbmenu.so build/dbinject build/dbinput
