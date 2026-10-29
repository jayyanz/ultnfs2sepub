# Emulator tests against the game's own code

These tests run parts of your own `NFS2SEA.EXE` in a CPU emulator (Unicorn), with a test build of our
`glide2x.dll` whose own patcher applies its changes in emulated memory, exactly as in the game. The DLL
is placed away from its preferred base, so the tests also cover a relocated DLL. No game files are in
this repository: the tests read your exe.

Set-up (Python 3.13 used):

    pip install -r tests/game/requirements.txt
    ULT_TEST=1 build/build_mingw.sh                 # normal build's code plus test exports
    ULT_TEST=1 ULT_DEBUG=1 build/build_mingw.sh     # debug build's code plus test exports

| Test | Checks |
|---|---|
| `cdpath_test.py` | Data folders read from the game folder instead of the CD: which INSTALL.WIN folder paths are changed, with and without the disc and with the data copied or not (Windows' own files such as Thumbs.db ignored); other lines untouched, the critical-error mode set and restored, registers kept, a second run does nothing |
| `clip_test.py` | The cockpit view clip area fix, against the game's own clip area routine run directly: only the top edge may differ, and only when it was above the screen; registers, stack and the arguments popped identical |

Run each with the original exe and a test DLL, for both test builds:

    python3 tests/game/cdpath_test.py NFS2SEA.EXE out/mingw_test/glide2x.dll
    python3 tests/game/clip_test.py   NFS2SEA.EXE out/mingw_test/glide2x.dll
    python3 tests/game/cdpath_test.py NFS2SEA.EXE out/mingw_debug_test/glide2x.dll
    python3 tests/game/clip_test.py   NFS2SEA.EXE out/mingw_debug_test/glide2x.dll

Each prints its cases and ends with `PASS` or `FAIL`.

The cockpit itself was developed first as assembly patches and then ported to C++; the tests comparing
the two need the assembly builds and stay in the development repository.
