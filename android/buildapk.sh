#!/bin/bash
# usage: buildapk.sh <projectdir> <out.apk> [assets]
set -e
P=$1; OUT=$2; AJ=${ANDROID_JAR:-android.jar}; export JAVA_TOOL_OPTIONS= _JAVA_OPTIONS=
cd $P; rm -rf build; mkdir -p build/classes
javac -nowarn -source 8 -target 8 -bootclasspath $AJ -classpath $AJ -d build/classes $(find src -name '*.java') 2>&1 | grep -E "error" && exit 1 || true
/usr/lib/android-sdk/build-tools/debian/dx --dex --output=build/classes.dex build/classes 2>/dev/null
A=""; [ -d assets ] && A="-A assets"
aapt package -f -0 arsc -M AndroidManifest.xml -S res $A -I $AJ -F build/unaligned.apk
cd build && aapt add -0 arsc unaligned.apk classes.dex >/dev/null
zipalign -f -p 4 unaligned.apk aligned.apk
apksigner sign --ks ${KEYSTORE:-release.keystore} --out $OUT aligned.apk 2>/dev/null
apksigner verify --verbose $OUT 2>/dev/null | grep -E "v2 scheme|v3 scheme" | head -2
aapt dump badging $OUT 2>/dev/null | grep -E "^package|targetSdk"
unzip -v $OUT | grep resources.arsc | awk '{print "arsc method:",$2}'
