#!/bin/sh
# Builds the regular "Chop Lab" Windows app (x64) and its installer: dist/ChopLab-Setup-<version>.exe.
# Needs electron + electron-builder in node_modules and makensis.
# installer.nsi is the template (version 1.0.0); build_handheld.sh makes the Legion Go S version from it too.
set -e
cd "$(dirname "$0")"
VER=${1:-$(node -p "require('./package.json').version")}
cp ../web/index.html app/index.html
npx electron-builder --win dir --x64 --publish never -c.extraMetadata.version="$VER"
cp build/icon.ico dist/win-unpacked/choplab.ico
sed -e "s/1\.0\.0\.0/$VER.0/; s/\"1\.0\.0\"/\"$VER\"/g; s/ChopLab-Setup-1\.0\.0/ChopLab-Setup-$VER/" installer.nsi > installer-windows.nsi
makensis -V2 installer-windows.nsi
rm installer-windows.nsi
ls -la dist/*.exe
