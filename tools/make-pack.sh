#!/bin/bash
# Builds the Windows + Linux pack zip from its parts (run in Linux or WSL, needs zip and 7z).
# S10_EXE    s10.exe from the Windows build
# S10_BIN    s10 from the Linux build (built without Qt: USE_QTDEBUG=0)
# S10_ROMS   folder with s10/012560_a0.bin and s10/012640_a0.bin
# S10_DISKS  folder with the S10-BBM and S10-CPM ImageDisk sets
# Usage: bash tools/make-pack.sh OUT.zip
set -e
OUT=$(readlink -f "$1")
R=$(cd "$(dirname "$0")/.." && pwd)
: "${S10_EXE:?}" "${S10_BIN:?}" "${S10_ROMS:?}" "${S10_DISKS:?}"
if [ -e "$OUT" ]; then echo "$OUT already exists"; exit 1; fi
TMP=$(mktemp -d /tmp/s10pack.XXXX)
S=$TMP/mai-s10-mame
mkdir -p "$S/windows" "$S/linux/lib" "$S/roms/s10" "$S/disks/harddisk" "$S/ini" "$S/source/mame/mai" "$S/source/mame/patches"
(cd "$S" && python3 "$R/pack/make-launchers.py")
cp "$R/pack/README.txt" "$S/"
cp "$R/pack/ini/ui.ini" "$R/pack/ini/bbm92-keyboard.cfg" "$S/ini/"
cp "$S10_EXE" "$S/windows/s10.exe"
cp "$S10_BIN" "$S/linux/s10" && strip "$S/linux/s10"
for l in libSDL2-2.0.so.0 libSDL2_ttf-2.0.so.0 libXss.so.1 libXxf86vm.so.1 libdecor-0.so.0; do
	cp -L "/lib/x86_64-linux-gnu/$l" "$S/linux/lib/"
done
cp "$S10_ROMS"/s10/012560_a0.bin "$S10_ROMS"/s10/012640_a0.bin "$S/roms/s10/"
cp -r "$S10_DISKS/S10-BBM" "$S10_DISKS/S10-CPM" "$S/disks/"
7z x -o"$S/disks/harddisk" "$R/pack/harddisk/bbm93-harddisk.7z" > /dev/null
cp "$R/pack/harddisk/nvram-7270" "$S/disks/harddisk/"
MAME="$S10_BIN" bash "$R/tools/make-ready-bootdisk.sh" "$S/disks/harddisk/MAI4BBM2-READY.IMD"
cp "$R/src/mame/mai/s10.cpp" "$S/source/mame/mai/"
cp "$R"/patches/*.patch "$S/source/mame/patches/"
find "$S" -type d -exec chmod 755 {} +
find "$S" -type f -exec chmod 644 {} +
chmod 755 "$S"/*.sh "$S/linux/s10"
sed -i 's/\r\?$/\r/' "$S/README.txt" "$S"/*.bat
cd "$TMP"
zip -qry "$OUT" mai-s10-mame
unzip -tq "$OUT"
ls -la "$OUT"
