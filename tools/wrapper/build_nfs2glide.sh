#!/bin/sh
# Build nfs2glide.dll, our Glide 2 wrapper on Direct3D 11 (Windows 11 only; never loaded on
# Windows 9x, so it is outside the Windows 98 import guard). Same pinned MinGW as glide2x.dll.
# ULT_DEBUG=1: debug build (log nfs2glide.log, nfs2glide.ini overrides). Output: out/nfs2glide[_debug]/
set -e
cd "$(dirname "$0")/../.."
OUT=out/nfs2glide${ULT_DEBUG:+_debug}; mkdir -p $OUT
CC=${CC:-i686-w64-mingw32-gcc}
python3 tools/wrapper/gen_glide_stubs.py src/nfs2glide >/dev/null
# the debug build's source paths are made relative, so it is the same DLL from any folder
if [ -n "$ULT_DEBUG" ]; then OPT="-O1 -g -fno-omit-frame-pointer -fdebug-prefix-map=$(pwd)=."; STRIP=""; else OPT="-O2"; STRIP="-s"; fi
# ULT_VER: fixed version text for release builds, so the release DLLs can be rebuilt exactly
# (for example ULT_VER="v4.1 (Release 4.1)" for Release 4.1; build/BUILDING.md)
VER="${ULT_VER:-v4.1 $(git describe --always --dirty 2>/dev/null || echo dev)}"
$CC $OPT -Wall -Wno-unused-function ${ULT_DEBUG:+-DULT_DEBUG} -DNFS2_VERSION_LINE="\"$VER${ULT_DEBUG:+ debug}\"" \
    -static-libgcc -shared -o $OUT/nfs2glide.dll \
    src/nfs2glide/gl_api.c src/nfs2glide/gl_d3d.c src/nfs2glide/gl_win.c src/nfs2glide/gl_watch.c src/nfs2glide/gl_shot.c src/nfs2glide/gl_stubs.c \
    src/nfs2glide/nfs2glide.def -Wl,--no-insert-timestamp $STRIP -ld3d11 -ldxgi -lole32 -lwindowscodecs -luuid -lgdi32
echo "built $OUT/nfs2glide.dll"
