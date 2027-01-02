#!/bin/sh
# Builds the Chop Lab test version for Akai's MPC Sample (firmware 1.4, Developer Mode).
#   sh build.sh                       -> dist/card/ (what goes on the microSD card) and dist/Chop-Lab-MPC-Sample-<version>.zip
#   sh build.sh --with-luma <zip>     -> also dist/card-both/ and dist/Chop-Lab-and-Luma-MPC-Sample-<version>.zip: both apps on
#                                     one card, with a menu. <zip> is Luma's own Luma-8-MPC-Sample-...zip
#   sh build.sh --test [aarch64]      only the program test/run.py uses, with a pretend sound card (never in the zip)
# Needs: zig 0.13 (pip install ziglang==0.13.0), python3 with Pillow, fonttools and brotli.
set -e
LUMA=; [ "$1" = --with-luma ] && LUMA=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
cd "$(dirname "$0")"
ZIG=${ZIG:-python3 -m ziglang}; VERSION=0.1.0-test; G=$PWD/build/gen; FONTS=../plugins/mpc/skin/art/fonts
mkdir -p "$G"; [ -f "$G/assets.bin" ] || python3 tools/gen_assets.py $FONTS "$G"
build() { $ZIG c++ -target "$1" -mcpu="$2" -std=c++20 -O2 -ffast-math -fno-finite-math-only -static -ffunction-sections -fdata-sections -Wall -Wextra -Wno-unused-parameter -Wno-c99-designator -Wno-unused-function -DVERSION="\"$VERSION\"" -DASSETS="\"$G/assets.bin\"" -I"$G" src/app.cpp -o "$3" -Wl,--gc-sections -Wl,-s -pthread $4; }
if [ "$1" = --test ]; then case "$2" in
  aarch64) build aarch64-linux-musl cortex_a55 build/choplab-test-aarch64 -DSAMPLE_TEST;; *) build x86_64-linux-musl x86_64_v2 build/choplab-test-x86_64 -DSAMPLE_TEST;; esac; exit; fi
rm -rf dist; OUT=dist/card; mkdir -p "$OUT/autorun"
build aarch64-linux-musl cortex_a55 "$OUT/autorun/choplab"
cp card/autorun.sh "$OUT/"; cp card/autorun/autorun.sh card/autorun/sampleboot.txt "$OUT/autorun/"; cp INSTALL.txt "$OUT/CHOP-LAB-READ-ME.txt"
L="$OUT/autorun/CHOP-LAB-LICENSES.txt"; cat ../LICENSE > "$L"; for f in MAGPIE-LICENSE.txt $FONTS/inter-LICENSE.txt $FONTS/space-grotesk-LICENSE.txt; do printf '\n----------------------------------------\n\n' >> "$L"; cat "$f" >> "$L"; done
pack() { (cd dist && python3 -c "import shutil,sys; shutil.make_archive(sys.argv[1], 'zip', sys.argv[2])" "$1" "$2"); }
pack "Chop-Lab-MPC-Sample-$VERSION" card
if [ -n "$LUMA" ]; then                     # Luma's files first, then ours: the start scripts are the ones with the menu
  mkdir dist/card-both; python3 -c "import sys,zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])" "$LUMA" dist/card-both
  rm -f dist/card-both/autorun/sampleboot.png; mv dist/card-both/autorun/LICENSES.txt dist/card-both/autorun/LUMA-LICENSES.txt; cp -R dist/card/. dist/card-both/; cp BOTH.txt dist/card-both/START-HERE.txt; printf 'Chop Lab and Luma 8 (test)\n' > dist/card-both/autorun/sampleboot.txt
  pack "Chop-Lab-and-Luma-MPC-Sample-$VERSION" card-both
fi
ls -l dist
