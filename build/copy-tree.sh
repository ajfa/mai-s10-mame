#!/bin/bash
# Copies a prepared Linux MAME tree (after build-linux.sh) to a Windows folder for the
# Windows build: sources plus build/generated, so the layout step is not run again.
# Usage: MAME_DIR=/path/to/mame WIN_TREE=/mnt/c/somewhere/mame bash build/copy-tree.sh
set -e
: "${MAME_DIR:?}" "${WIN_TREE:?}"
mkdir -p "$WIN_TREE"
cd "$MAME_DIR"
tar -cf - makefile dist.mak COPYING 3rdparty scripts src regtests build/generated \
	--exclude='./3rdparty/*/tests' --exclude='./3rdparty/*/test' | tar -C "$WIN_TREE" -xf -
find "$WIN_TREE/build/generated" -exec touch {} +
