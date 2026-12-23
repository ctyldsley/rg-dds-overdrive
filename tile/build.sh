#!/bin/bash
# Builds the Quick Settings tile app without Gradle.
#
#   ANDROID_HOME=/path/to/Android/Sdk ./tile/build.sh
#
# Needs a JDK (17 was used here) and an Android SDK with build-tools and one platform.
# Output: out/ddsod-tile.apk, signed with a local debug key that is made on first run.
set -e
cd "$(dirname "$0")"
[ -n "$ANDROID_HOME" ] || ANDROID_HOME="$LOCALAPPDATA/Android/Sdk"
[ -d "$ANDROID_HOME/build-tools" ] || { echo "Set ANDROID_HOME to your Android SDK folder"; exit 1; }
[ -n "$BUILD_TOOLS" ] || BUILD_TOOLS=$(ls -d "$ANDROID_HOME"/build-tools/* | sort -V | tail -1)
[ -n "$PLATFORM" ] || PLATFORM=$(ls -d "$ANDROID_HOME"/platforms/android-* | sort -V | tail -1)
JAR="$PLATFORM/android.jar"
tool() { if [ -f "$BUILD_TOOLS/$1.bat" ]; then echo "$BUILD_TOOLS/$1.bat"; else echo "$BUILD_TOOLS/$1"; fi; }

B=build; OUT=../out
mkdir -p $B/res $B/classes $B/dex $OUT
"$BUILD_TOOLS/aapt2" compile --dir res -o $B/res.zip
"$BUILD_TOOLS/aapt2" link -o $B/unsigned.apk -I "$JAR" --manifest AndroidManifest.xml $B/res.zip
javac -source 11 -target 11 -Xlint:-options -cp "$JAR" -d $B/classes src/io/github/ctyldsley/ddsod/*.java
"$(tool d8)" --lib "$JAR" --min-api 29 --output $B/dex $(find $B/classes -name '*.class')
(cd $B/dex && jar uf ../unsigned.apk classes.dex)
"$BUILD_TOOLS/zipalign" -f 4 $B/unsigned.apk $B/aligned.apk
[ -f debug.keystore ] || keytool -genkeypair -keystore debug.keystore -storepass android -keypass android \
  -alias key -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=ddsod debug"
"$(tool apksigner)" sign --ks debug.keystore --ks-pass pass:android --key-pass pass:android \
  --out $OUT/ddsod-tile.apk $B/aligned.apk
ls -l $OUT/ddsod-tile.apk
