#!/bin/sh
# Builds Barsmith.exe and the installer on Linux. Needs: g++-mingw-w64-x86-64-posix nsis
set -e; cd "$(dirname "$0")"; mkdir -p out obj
x86_64-w64-mingw32-windres -Isrc src/app.rc obj/app.o
x86_64-w64-mingw32-g++-posix -std=c++17 -O2 -s -municode -mwindows -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DNTDDI_VERSION=0x0A000006 -static src/*.cpp obj/app.o -o out/Barsmith.exe -ld2d1 -ldwrite -lwindowscodecs -ldwmapi -lole32 -loleaut32 -luuid -lshell32 -lshlwapi -lpropsys -lwlanapi -liphlpapi -lversion -lwinhttp -lws2_32 -lbcrypt -lcrypt32 -lsetupapi -lcfgmgr32 -lwbemuuid -lcomdlg32 -lgdi32 -luser32 -ladvapi32 -lksuser
[ -f installer.nsi ] && makensis -V2 installer.nsi
cp out/Barsmith-Setup.exe .; sed -n 's/^VIAddVersionKey "FileVersion" "\(.*\)"/\1/p' installer.nsi > version.txt
v=$(cat version.txt); mkdir -p "versions/$v"; cp Barsmith-Setup.exe "versions/$v/"   # every version is kept, so Barsmith can always go back
[ -f versions/list.txt ] && grep -q "^$v|" versions/list.txt || { t=$(mktemp); { echo "$v|$(date '+%-d %B %Y, %H:%M')"; cat versions/list.txt 2>/dev/null; } > "$t"; cat "$t" > versions/list.txt; rm "$t"; }
ls -la out
