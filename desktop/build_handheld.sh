#!/bin/sh
# Builds "Chop Lab Handheld" for the Lenovo Legion Go S (Windows 11): full screen, big touch controls,
# built-in controller on. Needs electron + electron-builder in node_modules and makensis.
set -e
cd "$(dirname "$0")"
VER=${1:-2.3.0}
cp ../web/index.html app/index.html
npx electron-builder --win dir --x64 --publish never \
  -c.productName="Chop Lab Handheld" -c.appId=us.thumpermusic.choplab.handheld \
  -c.directories.output=dist-handheld \
  -c.extraMetadata.chopLabHandheld=true -c.extraMetadata.version="$VER"
cp build/icon.ico "dist-handheld/win-unpacked/choplab.ico"
sed -e 's/Chop Lab\.exe/Chop Lab Handheld.exe/g' -e 's/"Chop Lab"/"Chop Lab Handheld"/g' \
    -e 's/\\Chop Lab\.lnk/\\Chop Lab Handheld.lnk/g' -e 's/Uninstall Chop Lab/Uninstall Chop Lab Handheld/g' \
    -e 's/Programs\\Chop Lab"/Programs\\Chop Lab Handheld"/' -e 's/ECHOSCAPE\\Chop Lab"/ECHOSCAPE\\Chop Lab Handheld"/g' \
    -e 's/Uninstall\\ChopLab"/Uninstall\\ChopLabHandheld"/g' -e 's/Open Chop Lab"/Open Chop Lab Handheld"/' \
    -e "s/1\.0\.0\.0/$VER.0/; s/\"1\.0\.0\"/\"$VER\"/g" \
    -e "s|dist/ChopLab-Setup-1.0.0.exe|dist-handheld/ChopLab-Handheld-LegionGoS-Setup-$VER.exe|" \
    -e 's|dist/win-unpacked|dist-handheld/win-unpacked|' installer.nsi > installer-handheld.nsi
makensis -V2 installer-handheld.nsi
ls -la dist-handheld/*.exe
