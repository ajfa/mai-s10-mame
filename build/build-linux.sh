#!/bin/bash
# Adds the driver to a MAME 0.289 tree and builds the s10 subtarget.
# Usage: MAME_DIR=/path/to/mame bash build/build-linux.sh
set -e
R=$(cd "$(dirname "$0")/.." && pwd)
: "${MAME_DIR:?set MAME_DIR to a MAME 0.289 source tree}"
cd "$MAME_DIR"
mkdir -p src/mame/mai
cp "$R/src/mame/mai/s10.cpp" src/mame/mai/s10.cpp
grep -q '^@source:mai/s10.cpp' src/mame/mame.lst || printf '\n@source:mai/s10.cpp\ns10\n' >> src/mame/mame.lst
for p in "$R"/patches/*.patch; do
	if git apply --check "$p" 2>/dev/null; then git apply "$p"; echo "applied $(basename "$p")"; fi
done
# one job per 2.5 GB of free memory, at most 3
J=$(awk -v cpus="$(nproc)" '/MemAvailable/ { j = int($2 / 2621440); if (j < 1) j = 1; if (j > 3) j = 3; if (j > cpus) j = cpus; print j }' /proc/meminfo)
make SUBTARGET=s10 SOURCES=src/mame/mai/s10.cpp NOWERROR=1 USE_QTDEBUG=0 REGENIE=1 -j"$J" > build-s10.log 2>&1 || { tail -30 build-s10.log; exit 1; }
ls -la s10
