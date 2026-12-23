#!/bin/bash
# Builds the hook library and the launcher, then packs the flashable Magisk module.
#
#   NDK=/path/to/android-ndk-r27c ./build.sh
#
# Works in Git Bash on Windows, and on Linux/macOS. Output goes to out/.
set -e
cd "$(dirname "$0")"
[ -n "$NDK" ] || NDK="$ANDROID_NDK_HOME"
[ -d "$NDK/toolchains/llvm/prebuilt" ] || { echo "Set NDK to your Android NDK folder (r27c was used here)"; exit 1; }
HOST=$(ls "$NDK/toolchains/llvm/prebuilt" | head -1)
CC="$NDK/toolchains/llvm/prebuilt/$HOST/bin/clang"
[ -x "$CC.exe" ] && CC="$CC.exe"
F="--target=aarch64-linux-android34 -O2 -Wall -Wextra -fvisibility=hidden -fPIC $EXTRA"

mkdir -p out
"$CC" $F -shared -o out/libddsod.so src/ddsod.c src/repaint.c -lEGL -lGLESv3 -llog -ldl -Wl,-z,max-page-size=16384
"$CC" $F -fPIE -pie -o out/surfaceflinger src/wrapper.c

# Stage the module: scripts from module/, binaries from out/. The device's own compositor
# is copied in on the device at install time (see module/customize.sh), never shipped here.
STAGE=out/module
mkdir -p "$STAGE/system/bin" "$STAGE/system/lib64" "$STAGE/META-INF/com/google/android"
cp module/module.prop module/customize.sh module/post-fs-data.sh module/service.sh \
   module/uninstall.sh module/sepolicy.rule "$STAGE/"
cp module/META-INF/com/google/android/update-binary module/META-INF/com/google/android/updater-script \
   "$STAGE/META-INF/com/google/android/"
cp out/surfaceflinger "$STAGE/system/bin/surfaceflinger"
cp out/libddsod.so "$STAGE/system/lib64/libddsod.so"

VER=$(sed -n 's/^version=//p' module/module.prop)
ZIP="rg-dds-overdrive-$VER.zip"
PY=python3; command -v python3 >/dev/null 2>&1 && python3 -c "" 2>/dev/null || PY=python
"$PY" tools/mkzip.py "$STAGE" "out/$ZIP"
ls -l out/libddsod.so out/surfaceflinger "out/$ZIP"
