#!/bin/bash
# Headless run on copies of the floppies: bash tools/run.sh SECONDS DISK_A [DISK_B|-] [MAME options]
# MAME = the s10 binary, S10_ROMS = folder holding s10/012560_a0.bin and s10/012640_a0.bin,
# S10_DISKS = folder of the IMD images, S10_WORK = scratch folder (default ./work).
# The screen as text goes to $S10_WORK/run/screen.txt; probes are picked with S10_EXTRA.
T=$(cd "$(dirname "$0")" && pwd)
W=${S10_WORK:-$PWD/work}
SECS=$1; A=$2; B=$3; shift 3
mkdir -p "$W/run" && cd "$W/run" || exit 1
: > error.log; : > screen.txt
cp "$S10_DISKS/$A" a.imd
ARGS="-flop1 a.imd"
if [ -n "$B" ] && [ "$B" != "-" ]; then cp "$S10_DISKS/$B" b.imd; ARGS="$ARGS -flop2 b.imd"; fi
env -u DISPLAY -u WAYLAND_DISPLAY -u XDG_SESSION_TYPE SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
	S10_TOOLS="$T/" S10_SCREEN="$W/run/screen.txt" \
	"$MAME" s10 -rompath "$S10_ROMS" $ARGS -video none -sound none -skip_gameinfo \
	-nothrottle -seconds_to_run "$SECS" -log -verbose -autoboot_script "$T/main.lua" "$@" > mame.out 2>&1
echo "rc=$?"
grep -m1 "Videodriver" mame.out
