#!/bin/bash
# Step 2 of the Windows build, from WSL: compiles the project written by win-gen.sh with
# GNU make from WSL calling the MSYS2 gcc.exe (MSYS2's own sh.exe tends to hang when
# Windows is short of memory).
# Usage: bash build/win-make.sh /mnt/c/path/to/mame [JOBS]
set -e
TREE=${1:?MAME tree on the Windows side, as a WSL path}
J=${2:-2}
P=$TREE/build/projects/windows/mames10/gmake-mingw64-gcc
cd "$P"
# MSYS2 wrote some C:/ paths that make in WSL cannot use
sed -i 's#\([cC]\):/#/mnt/c/#g' *.make Makefile
export GCC_EXEC_PREFIX=C:/msys64/mingw64/lib/gcc/
export PATH=/mnt/c/msys64/mingw64/bin:$PATH
export WSLENV=GCC_EXEC_PREFIX:PATH/l
# the driver list is made by the Windows python, which needs a Windows root path
WROOT=$(wslpath -m "$TREE")/
sed -i "s#-r /mnt/c/[^ ]*/ driverlist#-r $WROOT driverlist#" s10.make
M="make config=release64 CC=gcc.exe CXX=g++.exe AR=ar.exe WINDRES=windres.exe"
$M precompile
$M -j"$J"
ls -la "$TREE/s10.exe"
