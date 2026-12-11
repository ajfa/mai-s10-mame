#!/bin/bash
# Gate for the Linux side of a pack zip: unzips it in a fresh folder and runs each launcher
# as shipped (./run-*.sh), headless. If MAME_DIR is set, the build tree is hidden meanwhile,
# so nothing can be picked up from it.
# Usage: bash tools/gate-linux.sh PACK.zip
ZIP=$(readlink -f "$1")
T=$(cd "$(dirname "$0")" && pwd)
G=$(mktemp -d /tmp/s10gate.XXXX)
cd "$G" && unzip -q "$ZIP" && cd mai-s10-mame || exit 1
for f in run-*.sh reset-work.sh; do [ -x "$f" ] || echo "NOT EXECUTABLE: $f"; done
if grep -l $'\r' *.sh; then echo "CRLF in scripts"; fi
HIDE=""
[ -n "$MAME_DIR" ] && HIDE="mkdir -p /tmp/empty; mount --bind /tmp/empty $MAME_DIR;"
run() { # launcher seconds keys-at keys [press-list at 52 s]
	unshare -r -m bash -c "$HIDE \
		env -u DISPLAY -u WAYLAND_DISPLAY -u XDG_SESSION_TYPE SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
		S10_TOOLS=$T/ S10_SCREEN=$G/$1.txt S10_EXTRA=keys.lua,padpress.lua S10_PRESS='$5' S10_PRESS_AT=52 S10_KEYS_AT=$3 S10_KEYS='$4' \
		./$1.sh -video none -sound none -seconds_to_run $2 -verbose -autoboot_script $T/main.lua" > "$G/$1.out" 2>&1
	echo "== $1 rc=$? $(grep -m1 Videodriver "$G/$1.out")"
	grep -v '^||$' "$G/$1.txt" | tail -8
}
run run-cpm 45 30 'DIR|'
run run-bbm-9.2a 60 40 'RUN "***"|120586|1200|Y|'
run run-bbm-9.3d-harddisk 40 30 'PRINT 2+2|'
run run-bbm-9.3d-harddisk 110 45 'START 42,"***"|120586|1200|Y|1|'
# Alt+F1 to F4 are I to IV: the loop has to print 1 2 3 4
ALT=ROW7:0040+ROW4:0001,ROW7:0040+ROW4:0002,ROW7:0040+ROW4:0004,ROW7:0040+ROW4:0008
run run-bbm-9.2a 62 36 '10 INPUT A$|20 PRINT CTL|30 GOTO 10|RUN|' $ALT
run run-bbm-9.3d-harddisk 62 36 '10 INPUT A$|20 PRINT CTL|30 GOTO 10|RUN|' $ALT
echo "gate dir: $G"
