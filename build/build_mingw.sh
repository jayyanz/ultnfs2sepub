#!/bin/sh
# Build glide2x.dll with MinGW-w64 (i686). Output: out/mingw/glide2x.dll
# ULT_DEBUG=1: debug build (logs, crash reports, test crash; also compiles src/debug/) in out/mingw_debug; normal build writes no logs; ULT_TEST=1: test exports
set -e
cd "$(dirname "$0")/.."
OUT=out/mingw${ULT_DEBUG:+_debug}${ULT_TEST:+_test}; mkdir -p $OUT
DEFS="${ULT_TEST:+-DULT_TEST} ${ULT_DEBUG:+-DULT_DEBUG}"
CXX=${CXX:-i686-w64-mingw32-g++}
# Pinned toolchain (build/BUILDING.md). A newer MinGW may quietly drop Windows 98 support, so any
# other version stops the build. ULT_ANY_TOOLCHAIN=1 overrides, for trying a new version only.
# Ubuntu's gcc reports itself only as "13-win32", so on Ubuntu the package version is checked too.
PIN="gcc 13, mingw-w64 11.0.1, ld 2.41.90.20240122"; PIN_PKG="13.2.0-6ubuntu1+26.1"
GOT_V=$(printf '#include <_mingw.h>\nV __GNUC__ __MINGW64_VERSION_MAJOR.__MINGW64_VERSION_MINOR.__MINGW64_VERSION_BUGFIX\n' \
        | $CXX -E -P -x c - 2>/dev/null | sed -n 's/^V \([0-9]*\) \([0-9]*\) *\. *\([0-9]*\) *\. *\([0-9]*\).*/\1 \2.\3.\4/p')
GOT_LD=$($CXX -Wl,--version -nostdlib -shared -o /dev/null 2>/dev/null | sed -n '1s/.* \([0-9][0-9.]*\)$/\1/p')
GOT="gcc ${GOT_V%% *}, mingw-w64 ${GOT_V#* }, ld $GOT_LD"
if command -v dpkg-query >/dev/null 2>&1; then
    GOT_PKG=$(dpkg-query -W -f='${Version}' g++-mingw-w64-i686-win32 2>/dev/null || true)
    [ -n "$GOT_PKG" ] && [ "$GOT_PKG" != "$PIN_PKG" ] && GOT="$GOT, package $GOT_PKG"
fi
if [ "$GOT" != "$PIN" ]; then
    echo "toolchain is: $GOT" >&2; echo "pinned is:    $PIN (Ubuntu package $PIN_PKG); see build/BUILDING.md" >&2
    if [ -z "$ULT_ANY_TOOLCHAIN" ]; then exit 1; fi
    echo "ULT_ANY_TOOLCHAIN set: building anyway. Not for release until tested on Windows 98." >&2
fi
# export names exactly as the game asks for them: _name@N
{ echo "LIBRARY glide2x.dll"; echo "EXPORTS";
  sed -n 's/^GLIDE_FN(\([A-Za-z0-9]*\), *\([0-9]*\)).*/    _\1@\2 = \1@\2/p' src/glide_exports.h
  if [ -n "$ULT_TEST" ]; then printf '    ult_test_apply = ult_test_apply@8\n    ult_test_base = ult_test_base@0\n    ult_test_night_table = ult_test_night_table@0\n    ult_test_world = ult_test_world@8\n    ult_test_fx = ult_test_fx@4\n    ult_test_dd = ult_test_dd@12\n'; fi; } > $OUT/glide2x.def
$CXX -O2 -march=i586 -mtune=pentium2 -masm=att -fno-exceptions -fno-rtti -fexcess-precision=standard -fwrapv -fno-strict-aliasing -mpreferred-stack-boundary=2 -fno-asynchronous-unwind-tables \
     -fno-stack-protector -ffreestanding -fno-builtin -Wall -Wno-unused-function $DEFS -shared -nostdlib \
     -o $OUT/glide2x.dll src/*.cpp ${ULT_DEBUG:+src/debug/*.cpp} $OUT/glide2x.def \
     -Wl,-e,_DllMain@12 -Wl,--enable-stdcall-fixup -Wl,--disable-dynamicbase -Wl,--disable-nxcompat \
     -Wl,--major-subsystem-version,4 -Wl,--minor-subsystem-version,0 \
     -Wl,--major-os-version,4 -Wl,--minor-os-version,0 -Wl,--image-base,0x10000000 \
     -Wl,--no-insert-timestamp -s -lkernel32 -luser32 -ladvapi32 -lversion -lgcc
# Windows 98 guard: every import must be in build/win98_imports.txt (functions already run on
# Windows 98 SE in 86Box), and the PE header must say Windows 4.0. A new import is added to the
# list by hand once it is confirmed on Windows 98.
OBJDUMP=${OBJDUMP:-i686-w64-mingw32-objdump}
$OBJDUMP -p $OUT/glide2x.dll | sed -n '/The Import Tables/,/The Export Tables/p' \
    | awk '/DLL Name:/{d=toupper($3)} /^\t[0-9a-f]+\t +[0-9]+ +[A-Za-z]/{print d" "$3}' | sort -u > $OUT/imports.txt
NEW=$(comm -23 $OUT/imports.txt build/win98_imports.txt)
OSV=$($OBJDUMP -p $OUT/glide2x.dll | awk '/^MajorOSystemVersion/{a=$2} /^MinorOSystemVersion/{b=$2} /^MajorSubsystemVersion/{c=$2} /^MinorSubsystemVersion/{d=$2} END{print a"."b" "c"."d}')
if [ -n "$NEW" ] || [ "$OSV" != "4.0 4.0" ]; then
    [ -n "$NEW" ] && { echo "imports not yet confirmed on Windows 98:" >&2; echo "$NEW" | sed 's/^/  /' >&2; }
    [ "$OSV" != "4.0 4.0" ] && echo "PE OS and subsystem versions are $OSV, need 4.0 4.0" >&2
    rm -f $OUT/glide2x.dll; exit 1
fi
echo "built $OUT/glide2x.dll ($(wc -l < $OUT/imports.txt) imports, all confirmed on Windows 98)"
