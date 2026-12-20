#!/bin/bash
set -eu
cd "$(dirname "$0")/windows"
mkdir -p ../out
x86_64-w64-mingw32-windres app.rc -O coff -o ../out/app.res
x86_64-w64-mingw32-clang++ -std=c++17 -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DUNICODE -D_UNICODE -Os -fno-exceptions -fno-rtti -static -s -mwindows -municode main.cpp ../out/app.res -lole32 -loleaut32 -lgdi32 -lshell32 -ladvapi32 -luuid -lwinhttp -lbcrypt -o ../out/KeyFlip.exe
makensis -V2 setup.nsi
