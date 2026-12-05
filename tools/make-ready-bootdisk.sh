#!/bin/bash
# Makes MAI4BBM2-READY.IMD: a copy of the BB/M 9.3D boot disk whose start program
# OSMONR no longer ends in START 42,"MENU" (each site added its own menu there; a fresh
# boot disk stops at READY). It is done with BB/M itself: LOAD "OSMONR", DELETE 1000,
# SAVE "OSMONR", then a second boot checks that it ends at READY without an error.
# MAME, S10_ROMS and S10_DISKS as for run.sh. Usage: bash tools/make-ready-bootdisk.sh OUT.IMD
set -e
T=$(cd "$(dirname "$0")" && pwd)
R=$(dirname "$T")
OUT=$(readlink -f "$1")
: "${MAME:?}" "${S10_ROMS:?}" "${S10_DISKS:?}"
W=$(mktemp -d /tmp/s10ready.XXXX)
mkdir -p "$W/disks" "$W/run/nvram/s10"
cp "$S10_DISKS/S10-BBM/MAI4BBM2.IMD" "$S10_DISKS/S10-BBM/MAI4BBM1.IMD" "$W/disks/"
cp "$R/pack/harddisk/nvram-7270" "$W/run/nvram/s10/nvram"
7z x -o"$W" "$R/pack/harddisk/bbm93-harddisk.7z" > /dev/null
HD=$(ls "$W"/*.hd)
export S10_DISKS="$W/disks" S10_WORK="$W" S10_EXTRA=keys.lua
S10_KEYS_AT=25 S10_KEYS='LOAD "OSMONR"|' S10_KEYS2_AT=30 S10_KEYS2='DELETE 1000|' \
	S10_KEYS3_AT=33 S10_KEYS3='SAVE "OSMONR"|' \
	bash "$T/run.sh" 40 MAI4BBM2.IMD MAI4BBM1.IMD -hard "$HD" > /dev/null
cp "$W/run/a.imd" "$W/disks/MAI4BBM2-READY.IMD"
S10_KEYS_AT=30 S10_KEYS='PRINT 2+2|' \
	bash "$T/run.sh" 40 MAI4BBM2-READY.IMD MAI4BBM1.IMD -hard "$HD" > /dev/null
S="$W/run/screen.txt"
if grep -q 'ERROR' "$S" || ! grep -q '^| 4' "$S"; then
	echo "the corrected boot disk did not stop at READY; see $S"
	exit 1
fi
cp "$W/disks/MAI4BBM2-READY.IMD" "$OUT"
rm -rf "$W"
ls -la "$OUT"
