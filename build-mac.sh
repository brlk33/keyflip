#!/bin/bash
set -eu
cd "$(dirname "$0")"
app=out/keyflip.app
mkdir -p "$app/Contents/"{MacOS,Resources}
cp mac/Info.plist "$app/Contents/"
cp assets/icon.icns assets/tray*.png DATA.md "$app/Contents/Resources/"
cp update/check-mac.sh "$app/Contents/Resources/check-updates.sh"
cp update/public.pem "$app/Contents/Resources/keyflip-updates.pem"
size_flags=()
if [[ "${KEYFLIP_COMPACT_BUILD:-1}" == 1 ]]; then
    size_flags=(-flto=thin -Wl,-dead_strip)
fi
clang++ -std=c++17 -fobjc-arc -Os ${size_flags[@]+"${size_flags[@]}"} -arch arm64 -arch x86_64 -mmacosx-version-min=13 -framework Cocoa -framework Carbon -framework ServiceManagement mac/main.mm -o "$app/Contents/MacOS/keyflip"
strip -x "$app/Contents/MacOS/keyflip"
codesign --force --sign - "$app"
codesign --verify --deep --strict "$app"
"$app/Contents/MacOS/keyflip" --self-test
