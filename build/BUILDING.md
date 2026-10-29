# Building glide2x.dll

## Pinned toolchain

Release 1 is built with exactly this MinGW-w64 toolchain. A newer MinGW may quietly drop Windows 98
support (for example by calling a kernel32 function Windows 98 does not have, or by changing the PE
header versions), so `build_mingw.sh` stops if the toolchain is anything else.

| Part | Version |
|---|---|
| Host | Ubuntu 24.04 LTS (noble), amd64 |
| gcc (i686, win32 threads) | 13.2.0, Ubuntu package `13.2.0-6ubuntu1+26.1` |
| binutils (i686) | 2.41.90.20240122, Ubuntu package `2.41.90.20240122-1ubuntu1+11.4` |
| mingw-w64 headers and import libraries | 11.0.1, Ubuntu package `11.0.1-3build1` |

Install on Ubuntu 24.04:

    sudo apt-get install g++-mingw-w64-i686-win32=13.2.0-6ubuntu1+26.1 \
        gcc-mingw-w64-i686-win32=13.2.0-6ubuntu1+26.1 \
        gcc-mingw-w64-i686-win32-runtime=13.2.0-6ubuntu1+26.1 \
        gcc-mingw-w64-base=13.2.0-6ubuntu1+26.1 \
        binutils-mingw-w64-i686=2.41.90.20240122-1ubuntu1+11.4 \
        mingw-w64-i686-dev=11.0.1-3build1 mingw-w64-common=11.0.1-3build1
    sudo apt-mark hold g++-mingw-w64-i686-win32 gcc-mingw-w64-i686-win32 \
        gcc-mingw-w64-i686-win32-runtime gcc-mingw-w64-base binutils-mingw-w64-i686 \
        mingw-w64-i686-dev mingw-w64-common

Ubuntu's mirrors can drop old package versions after updates, so the project keeps a copy of the
packages themselves, outside the repository. SHA-256 of each:

    5236ef254532c1f4ebddbce898e884fe9cc1ac4803092211ec615cbdeba7aafb  binutils-mingw-w64-i686_2.41.90.20240122-1ubuntu1+11.4_amd64.deb
    eb8c406cfe63795f439f42d28c462ce656ed9c47523ade50818934176f83a9db  g++-mingw-w64-i686-win32_13.2.0-6ubuntu1+26.1_amd64.deb
    a30c07e807e9874ea93909448c5d6d37f9569ebe60ad32de8e490aad198538a3  gcc-mingw-w64-base_13.2.0-6ubuntu1+26.1_amd64.deb
    34fe47512cb203ff0cfb52f1ca157c3b1d257b105913cf17875d6d72556de50e  gcc-mingw-w64-i686-win32-runtime_13.2.0-6ubuntu1+26.1_amd64.deb
    869bdcfb8020d2b07b4b497bbdb8775e73fb81695cd7b70f97cc5b691c1e87c3  gcc-mingw-w64-i686-win32_13.2.0-6ubuntu1+26.1_amd64.deb
    4a42fd30fbc3838c58c929d8a4882682fc12408bb7a0e6cafa913c0f0a57c187  mingw-w64-common_11.0.1-3build1_all.deb
    903e09f47c0e441f9476a32efc745430a0cc39b1c33a13ea1f1d0414a24b7970  mingw-w64-i686-dev_11.0.1-3build1_all.deb

Install from a copy of the packages (all seven `.deb` files in one folder): `sudo apt-get install ./*.deb`.

## Windows 98 guard

As a second check, `build_mingw.sh` rejects a DLL that imports any function not listed in
`build/win98_imports.txt` (Windows functions the release and debug builds already run on Windows 98
SE in 86Box, or that the game itself imports and so has on Windows 98), or whose PE header does not
say Windows 4.0. A new import is added to the list by hand once it is confirmed on Windows 98.

## Build

    build/build_mingw.sh                  # normal (release): out/mingw/glide2x.dll, no logs (only the one-time unsupported-exe marker)
    ULT_DEBUG=1 build/build_mingw.sh      # debug: ultnfs2se.log, dashlog.txt, crash reports, test crash
    ULT_TEST=1 build/build_mingw.sh       # normal build's code plus equivalence-test exports
    ULT_TEST=1 ULT_DEBUG=1 build/build_mingw.sh   # debug build's code plus test exports

The build is reproducible (no timestamp in the PE header): the same source and toolchain give the
same SHA-1. Check a fresh build against the SHA-1 recorded for that release.

## Trying a newer toolchain

`ULT_ANY_TOOLCHAIN=1` builds with whatever is installed, with a warning. Such a build is not for
release until it has passed the emulator tests (`tests/game/`, and the assembly comparison tests in the
development repository) and an in-game test on Windows 98.
If it passes, update the pinned versions here and in `build_mingw.sh` together.

## Backup toolchain (Open Watcom)

MinGW-w64 is the toolchain, with Open Watcom as the backup, made buildable only if MinGW ever breaks.
The Watcom build script is kept in the development repository and does not build the current DLL:
the asm stubs (hook entries, `ult_wcall`, camera) use GCC inline asm and would move to a NASM file,
then the tests are re-run under Watcom.
