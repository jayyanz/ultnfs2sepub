#!/bin/sh
# Build nfs2input.dll, game controllers through SDL3 (Windows NT and later only; glide2x.dll points
# the exe's DirectInputCreateA import at it, so it is outside the Windows 98 import guard). Needs
# SDL3.dll (32-bit, 3.2.x, zlib licence) next to the game at run time; it is loaded with LoadLibrary.
# ULT_DEBUG=1: debug build (logs\nfs2input.log). Output: out/nfs2input[_debug]/
set -e
cd "$(dirname "$0")/../.."
OUT=out/nfs2input${ULT_DEBUG:+_debug}; mkdir -p $OUT
CC=${CC:-i686-w64-mingw32-gcc}
# the debug build's source paths are made relative, so it is the same DLL from any folder
if [ -n "$ULT_DEBUG" ]; then OPT="-O1 -g -fno-omit-frame-pointer -fdebug-prefix-map=$(pwd)=."; STRIP=""; else OPT="-O2"; STRIP="-s"; fi
# ULT_VER: fixed version text for release builds (build/BUILDING.md)
VER="${ULT_VER:-v4.1 $(git describe --always --dirty 2>/dev/null || echo dev)}"
$CC $OPT -Wall ${ULT_DEBUG:+-DULT_DEBUG} -DNFS2_VERSION_LINE="\"$VER${ULT_DEBUG:+ debug}\"" -static-libgcc -shared \
    -o $OUT/nfs2input.dll src/nfs2input/nfs2input.c src/nfs2input/nfs2input.def -Wl,--no-insert-timestamp $STRIP
echo "built $OUT/nfs2input.dll"
