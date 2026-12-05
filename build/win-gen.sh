#!/bin/bash
# Step 1 of the Windows build, from an MSYS2 MINGW64 shell: builds genie and writes the
# mingw64 project. Needs the Windows python.exe (not the Microsoft Store alias).
# Usage: bash build/win-gen.sh /c/path/to/mame
set -e
cd "${1:?MAME tree on the Windows side}"
export OS=Windows_NT
PY=${PYTHON_EXE:-$(ls -d /c/Users/*/AppData/Local/Programs/Python/Python3*/python.exe 2>/dev/null | tail -1)}
echo "python: $PY"
mingw32-make SUBTARGET=s10 SOURCES=src/mame/mai/s10.cpp PYTHON_EXECUTABLE="$PY" \
	MINGW64=C:/msys64/mingw64 PTR64=1 TOOLCHAIN=C:/msys64/mingw64/bin/ NOWERROR=1 REGENIE=1 \
	generate build/projects/windows/mames10/gmake-mingw64-gcc/Makefile
