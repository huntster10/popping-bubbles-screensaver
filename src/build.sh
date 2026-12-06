#!/bin/sh
# Builds PoppingBubbles.scr with the MinGW-w64 cross compiler (Linux or WSL).
#   Ubuntu/Debian: sudo apt install gcc-mingw-w64-x86-64 python3
set -e
cd "$(dirname "$0")"
python3 gen_shader.py
x86_64-w64-mingw32-windres res.rc -O coff -o res.o
x86_64-w64-mingw32-gcc -O2 -mwindows -static -s main.c res.o -o PoppingBubbles.scr \
  -ld3d11 -ldxgi -lcomctl32 -lwinmm -lgdi32 -luser32 -ladvapi32 -lpsapi -lm
echo "Built PoppingBubbles.scr"
