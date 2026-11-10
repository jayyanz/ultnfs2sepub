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
| `night_test.py` | Night driving: a day race leaves the game's fog pointers, fog and settings untouched; a night race (N held) sends the game's own fog set-up and per-frame fog to the driver as table fog with the night table and colour 10, 10, 10, black sky, horizon display off and the shortest view distance (applied by the game's own routine); race end puts the pointers, the game's own table and colour, the view distance and horizon display back, from the race teardown too, so split screen races end the same way; a replay of a night race is night without N, a replay of a day race is day. Given the software exe (`NFS2SEN.EXE`) as a third argument, and where the analysis tool `tools/fog_tables.py` is present (it is not in the public repository), the night table is also checked against the software version's own night curve |
| `clip_test.py` | The cockpit view clip area fix, against the game's own clip area routine run directly: only the top edge may differ, and only when it was above the screen; registers, stack and the arguments popped identical |

Run each with the original exe and a test DLL, for both test builds:

    python3 tests/game/cdpath_test.py NFS2SEA.EXE out/mingw_test/glide2x.dll
    python3 tests/game/clip_test.py   NFS2SEA.EXE out/mingw_test/glide2x.dll
    python3 tests/game/cdpath_test.py NFS2SEA.EXE out/mingw_debug_test/glide2x.dll
    python3 tests/game/clip_test.py   NFS2SEA.EXE out/mingw_debug_test/glide2x.dll
    python3 tests/game/night_test.py  NFS2SEA.EXE out/mingw_test/glide2x.dll [NFS2SEN.EXE]
    python3 tests/game/night_test.py  NFS2SEA.EXE out/mingw_debug_test/glide2x.dll [NFS2SEN.EXE]

Each prints its cases and ends with `PASS` or `FAIL`.

The cockpit itself was developed first as assembly patches and then ported to C++; the tests comparing
the two need the assembly builds and stay in the development repository.
