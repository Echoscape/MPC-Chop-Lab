#!/bin/bash
# Builds and signs the Chop Lab APK with the Android SDK that GitHub's runners include (no Gradle).
# usage: android/build-ci.sh <out.apk>
#   KEYSTORE_B64 / KEYSTORE_PASS / KEY_ALIAS: the release key (repository secrets). Without them the APK is
#   signed with a throwaway key, which installs fine but can't update an APK signed with the release key.
set -euo pipefail
OUT=$(realpath -m "${1:-ChopLab.apk}")
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(dirname "$HERE")
SDK=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-/usr/local/lib/android/sdk}}
API=34
BT=$(ls -d "$SDK"/build-tools/* | sort -V | tail -1)
if [ ! -f "$SDK/platforms/android-$API/android.jar" ]; then
  yes | "$SDK/cmdline-tools/latest/bin/sdkmanager" "platforms;android-$API" >/dev/null
fi
AJ="$SDK/platforms/android-$API/android.jar"
echo "build-tools: $BT   platform: android-$API"
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
mkdir -p "$W/classes" "$W/dex" "$W/assets"
cp "$ROOT"/web/index.html "$W/assets/"
javac -nowarn -Xlint:-options -source 8 -target 8 -bootclasspath "$AJ" -classpath "$AJ" -d "$W/classes" $(find "$HERE/src" -name '*.java')
"$BT/d8" --release --min-api 23 --lib "$AJ" --output "$W/dex" $(find "$W/classes" -name '*.class')
"$BT/aapt" package -f -0 arsc -M "$HERE/AndroidManifest.xml" -S "$HERE/res" -A "$W/assets" -I "$AJ" -F "$W/unaligned.apk"
(cd "$W/dex" && "$BT/aapt" add -0 arsc "$W/unaligned.apk" classes.dex >/dev/null)
"$BT/zipalign" -f -p 4 "$W/unaligned.apk" "$W/aligned.apk"
if [ -n "${KEYSTORE_B64:-}" ]; then
  # Tolerate line breaks, spaces, quotes or a BOM picked up while copying the value.
  if ! printf '%s' "$KEYSTORE_B64" | LC_ALL=C tr -d '[:space:]"\357\273\277' | base64 -d > "$W/release.keystore" 2>/dev/null ||
     [ "$(wc -c < "$W/release.keystore")" -lt 500 ]; then
    # Say what is wrong without printing any of the value.
    case "$KEYSTORE_B64" in
      *ToBase64String*|*ReadAllBytes*) WHY="it holds the PowerShell command, not the command's result" ;;
      *characters\ copied*) WHY="it holds the 'characters copied' message, not the key" ;;
      *:\\*|*.keystore*|*.jks*) WHY="it holds a file path, not the contents of the file" ;;
      MII*) WHY="it starts like a key file but has extra or missing characters" ;;
      *) WHY="it isn't the base64 text of a key file" ;;
    esac
    echo "::error::KEYSTORE_B64 isn't usable: $WHY"
    exit 1
  fi
  "$BT/apksigner" sign --ks "$W/release.keystore" --ks-pass env:KEYSTORE_PASS --ks-key-alias "${KEY_ALIAS:-choplab}" --out "$OUT" "$W/aligned.apk"
else
  echo "::warning::No KEYSTORE_B64 secret: signing with a throwaway key"
  keytool -genkeypair -keystore "$W/tmp.keystore" -storepass android -keypass android -alias tmp -keyalg RSA -keysize 2048 -validity 3650 -dname "CN=Chop Lab test" >/dev/null 2>&1
  "$BT/apksigner" sign --ks "$W/tmp.keystore" --ks-pass pass:android --out "$OUT" "$W/aligned.apk"
fi
"$BT/apksigner" verify --print-certs "$OUT" | head -3
"$BT/aapt" dump badging "$OUT" | grep -E "^package|targetSdk|sdkVersion"
ls -l "$OUT"
