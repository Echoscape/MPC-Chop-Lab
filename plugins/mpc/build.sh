#!/bin/sh
# Builds the Chop Lab MPC plugin folder with zig (https://ziglang.org, or: pip install ziglang).
# Output: build/ECHOSCAPE - VST - Chop Lab/  -> copy it into "VST2 Plugins" on your MPC's drive.
set -e
cd "$(dirname "$0")"
ZIG=${ZIG:-zig}
OUT="build/ECHOSCAPE - VST - Chop Lab"
FL="-std=c++17 -O2 -fPIC -shared -fvisibility=hidden -fvisibility-inlines-hidden -ffunction-sections -fdata-sections -Iframework -I../engine"
ARM="-Wl,--gc-sections -Wl,-s -Wl,--version-script=exports.map"
mkdir -p "$OUT/VST/windows-intel64" "$OUT/Plugin Skins/browser_images" "$OUT/Content/Samples"
# 64-bit file numbers: without them a 32-bit build skips samples on a drive whose file numbers are large
$ZIG c++ -target arm-linux-gnueabihf.2.31 -mcpu=cortex_a17 -D_FILE_OFFSET_BITS=64 $FL $ARM -o "$OUT/VST/chop-lab-arm32.so" ChopLab.cpp
$ZIG c++ -target aarch64-linux-gnu.2.31   -mcpu=cortex_a55 $FL $ARM -o "$OUT/VST/chop-lab-arm64.so" ChopLab.cpp
# MPC desktop software (Windows, macOS)
$ZIG c++ -target x86_64-windows-gnu $FL -o "$OUT/VST/windows-intel64/chop-lab.dll" ChopLab.cpp
rm -f "$OUT"/VST/windows-intel64/*.lib "$OUT"/VST/windows-intel64/*.pdb
for k in arm64:aarch64-macos intel64:x86_64-macos; do
  key=${k%%:*}; tgt=${k#*:}; B="$OUT/VST/macOS-$key/Chop Lab.vst/Contents"; mkdir -p "$B/MacOS"
  $ZIG c++ -target $tgt $FL -o "$B/MacOS/chop-lab" ChopLab.cpp
  cp Info.plist "$B/Info.plist"; printf 'BNDLEcCL' > "$B/PkgInfo"
done
cp plugin.json version.xml "$OUT/"; cp browser_images/*.png "$OUT/Plugin Skins/browser_images/"
# The touch screen. skins/ is made by skin/: node skin/art/render.js, then skin/build_skin.py <params.json: host_sim dump>
cp skins/* "$OUT/Plugin Skins/"
echo "Built: $OUT"
