#!/usr/bin/env bash
# Purpose: Build a local debug APK with SDK tools, without Gradle or a device.
set -euo pipefail
cd "$(dirname "$0")/.."
: "${ANDROID_HOME:?Set ANDROID_HOME to an SDK with platform and build tools 36}"
tools="$ANDROID_HOME/build-tools/36.0.0"
platform="$ANDROID_HOME/platforms/android-36/android.jar"
out="$PWD/build/android"
mkdir -p "$out"
export TMPDIR="$out"
export JAVA_TOOL_OPTIONS="-Djava.io.tmpdir=$TMPDIR -XX:-UsePerfData"
python3 shared/generate.py
classes=$(mktemp -d "$out/classes.XXXXXX")
trap 'rm -rf "$classes"' EXIT
javac --release 11 -Xlint:all -Werror -encoding UTF-8 -cp "$platform" -d "$classes" android/src/*.java build/Layout.java
"$tools/d8" --min-api 26 --lib "$platform" --output "$out" "$classes"/wine/dawn/padboard/*.class
"$tools/aapt2" compile --dir android/res -o "$out/res.zip"
"$tools/aapt2" link -I "$platform" --manifest android/AndroidManifest.xml -o "$out/raw.apk" "$out/res.zip"
jar uf "$out/raw.apk" -C "$out" classes.dex
"$tools/zipalign" -f 4 "$out/raw.apk" "$out/aligned.apk"
key="$out/debug.p12"
if [[ ! -f $key ]]; then
	keytool -genkeypair -alias debug -keyalg RSA -keysize 2048 -validity 3650 \
		-keystore "$key" -storepass android -dname 'CN=Padboard local debug' -noprompt
fi
"$tools/apksigner" sign --ks "$key" --ks-pass pass:android --out build/padboard-debug.apk "$out/aligned.apk"
"$tools/apksigner" verify --verbose build/padboard-debug.apk
