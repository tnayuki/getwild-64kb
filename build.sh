#!/bin/sh
set -eu
cd "$(dirname "$0")"

# Keep player.o and player.exe one level above the compressor. The linker
# and the compressor use the same artwork.inc in the source directory.
work=$(mktemp -d .build.XXXXXXXX)
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM
export TMPDIR="$PWD/$work"
mkdir "$work/compact"

x86_64-w64-mingw32-gcc -c compact/decode.S -o "$work/decode.o"
cc -arch x86_64 -I. -O2 -Wall -Wextra -Wno-unused-function \
    compact/check_art.c compact/decode.S -o "$work/compact/check_art"
"$work/compact/check_art"

x86_64-w64-mingw32-gcc -Oz -mtune=bdver1 -Wall -Wextra -Werror -fno-ident \
    -fno-tree-loop-optimize -fno-caller-saves -fno-inline-small-functions -fno-if-conversion -fno-tree-dominator-opts \
    -fno-omit-frame-pointer -fno-move-loop-invariants -fno-tree-loop-im \
    -fno-code-hoisting -fno-tree-fre -fno-schedule-insns -fno-schedule-insns2 \
    -fno-math-errno -fno-trapping-math -ffp-contract=off -DGETWILD_X64 -DGETWILD_RELEASE \
    -c main.c -o "$work/player.o"
x86_64-w64-mingw32-gcc -nostdlib -mwindows -s -Wl,-e,start,--gc-sections,--no-insert-timestamp \
    -o "$work/player.exe" "$work/player.o" "$work/decode.o" \
    -lwinmm -ld3d11 -ld3dcompiler_47 -lgdi32 -luser32 -lkernel32 -lmsvcrt

cp "$work/player.exe" compact/model.h compact/params.h compact/codec.c \
    compact/native_test.c compact/stub.c compact/stub.ld compact/build.py \
    compact/project.py "$work/compact/"
(
    cd "$work/compact"
    python3 -B build.py
    python3 -B build.py restore
    cmp recovered.exe ../player.exe
)

# Publish only after the size, import table and round trip checks pass.
chmod +x "$work/compact/demo.exe"
mv -f "$work/compact/demo.exe" GETWILD.exe
wc -c GETWILD.exe
