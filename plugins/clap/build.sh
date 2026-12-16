#!/bin/sh
# Builds Chop Lab as a CLAP plugin. Needs the CLAP SDK headers:
#   git clone --depth 1 https://github.com/free-audio/clap ../../clap-sdk   (or set CLAP_INCLUDE)
# Linux uses zig so the result runs on any distro with glibc 2.27+; Windows uses MinGW-w64.
set -e
cd "$(dirname "$0")"
CLAP_INCLUDE=${CLAP_INCLUDE:-../../clap-sdk/include}
ZIG=${ZIG:-zig}
FL="-std=c++17 -O2 -I$CLAP_INCLUDE -I../engine"
mkdir -p dist/Linux dist/Windows "dist/macOS/Chop Lab.clap/Contents/MacOS"
$ZIG c++ -target x86_64-linux-gnu.2.28 $FL -fPIC -shared -fvisibility=hidden -Wl,-s -o "dist/Linux/Chop Lab.clap" choplab_clap.cpp
x86_64-w64-mingw32-g++-posix $FL -shared -static -static-libgcc -static-libstdc++ -s -o "dist/Windows/Chop Lab.clap" choplab_clap.cpp -lole32 -lshell32 -luuid
$ZIG c++ -target aarch64-macos $FL -fPIC -shared -fvisibility=hidden -o "dist/macOS/Chop Lab.clap/Contents/MacOS/Chop Lab" choplab_clap.cpp
cp Info.plist "dist/macOS/Chop Lab.clap/Contents/Info.plist"
echo "Built: dist/"
