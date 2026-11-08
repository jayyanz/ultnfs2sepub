# ultnfs2se v2: Windows 11 support for Need for Speed II SE (3dfx)

The second release runs the 3dfx version of Need for Speed II Special Edition on Windows 11, with
the cockpit view from Release 1, through our own Glide wrapper and sound driver. No 3dfx card is
needed on Windows 11. On Windows 95 and 98 nothing changes: the same files run exactly as Release 1
with your 3dfx card.

One package for both. Copy its files into the game folder; our `glide2x.dll` checks which Windows it
is running on and picks the right route, so the same game folder can be copied between a Windows 98
PC and a Windows 11 PC. None of the game's files are changed: delete our files to go back to the
original game.

## What's new

### Windows 11

- **Runs on Windows 11 with any graphics card that supports Direct3D 11** (feature level 10.0 or
  later). Our Glide wrapper, `nfs2glide.dll`, draws the game's Glide calls with Direct3D 11,
  including the cockpit view, its mirror and the race HUD.
- **Borderless full screen at the desktop's 4:3 size**: the game fills the screen height, centred
  with black bars, drawn at the full resolution (1440x1080 on a 1920x1080 desktop, 2880x2160 on a 4K
  desktop) with the game's own 3dfx look (gamma 1.5, as the game sets it). Vsync on.
- **Sharp at any display scaling**: drawn in real pixels on desktops scaled above 100% (tested at 150%).
- **Game speed kept as on a 3dfx card**: at most 60 frames a second, whatever the display's refresh
  rate. On 120 and 240 Hz displays each frame is shown for 2 or 4 refreshes; on other rates (144 Hz,
  for example) the game is paced to 60 and each frame waits for the next refresh, so there is no
  tearing. (Tested at 60 Hz; higher refresh rates are untested.)
- **A clean HUD at high resolution**: the speed, gear, position and lap readouts are drawn without
  the thin outlines that scaling the game's 640x480 HUD art would otherwise leave round each one.
- **The 3dfx version's own fog**: each track's distance haze and colour, as on a Voodoo. The game
  sets its fog through a second, separate load of Glide, which our wrapper also answers.
- **Sound through our own driver**, `nfs2snd.dll` (SDL 3, WASAPI), in place of EA's `EACSND.DLL`,
  which locks up on Windows 11 when the game stops its sound. EA's file stays in the folder for
  Windows 98.
- **Alt+Enter** switches between full screen and a window. For debugging, `Windowed=1` in
  `nfs2glide.ini` starts in a window (`Width` and `Height` set its size); `VSync=0` turns vsync off.
- **Screenshots: End** saves the picture as a PNG in a `screenshots` folder in the game folder.
- **Fixes for a 1997 game on a modern PC**, made in memory by our `glide2x.dll` on Windows 11 only:
  - "Your hard drive has less than 1MB free space" and "INITMEMMAN REQUIRED BEFORE INITGRAPHICS" at
    start-up: memory and disk amounts are reported to the game capped at 1 GB, which it can count.
  - Races and loading screens that hung: the game force-stopped its own task threads at a moment
    that, on Windows 11, left Windows' loader locked. The threads now finish by themselves.
  - Quitting to Windows hung and needed Task Manager: two waits in the game's exit, for a window
    thread that never answers on Windows 11, are limited to 1 s, and the process ends directly once
    the game has finished. Quitting takes about a second, from the main menu or the in-race menu.
- **Install by hand from your own disc**: EA's 1997 installer is not used on Windows 11. The README
  lists the files to copy; no registry entries and no disc in the drive are needed afterwards.

### Both platforms

- **Logs folder (debug build)**: all logs and crash reports now go to a `logs` folder in the game
  folder, created when needed: `ultnfs2se.log`, `dashlog.txt`, `ultnfs2se_crash.txt`, and on
  Windows 11 also `nfs2glide.log` and `nfs2snd.log`. Delete the folder any time. The normal build
  still writes no logs.
- **Debug logs name the PC and what was played**: the date and time, the computer's name, the real
  Windows version and the display adapters at the top; a line for each race (track, car, reverse,
  mirrored, split screen); and a summary at the end of the session, including how it ended. Crash
  reports show the real Windows version too.
- **Settings and lap records not saving** after copying the game off the disc by hand: the files
  keep the CD's read-only flag. Not a bug in the game or in our files; the README explains the
  one-line fix.

## Requirements

**Windows 11** (Windows 10 is untested):
- A graphics card with Direct3D 11 (feature level 10.0 or later). No 3dfx card or Glide driver.
- Your own Need for Speed II SE disc, copied by hand as in the README. Its `NFS2SEA.EXE` (975,360
  bytes, SHA-1 `b71687d01966171bcdd5d653a9beaaf028fc1e2d`) is the supported exe.

**Windows 95 and 98**: as Release 1 (a 3dfx Voodoo Banshee, Voodoo 3, 4 or 5 with 3dfx's Glide
driver). The Windows 11 files in the folder are never loaded there.

## Known limitations

- **No settings menu**: display options are in `nfs2glide.ini` only.
- **Wine, Proton and Steam Deck**: not part of this release.
- **Controllers on Windows 11**: through the game's own DirectInput code; Xbox triggers share one
  axis as before. SDL controller support is planned for a later release.
- **Network play** on Windows 11: untested.
- Release 1's limitations still apply (no cockpit in split screen; Ferrari 355 mph dial art; Ford
  Indigo mirror box; not for use with a third-party Glide wrapper in the game folder).
- Night driving is the next release.

## Files

| File | Contents | SHA-1 |
|---|---|---|
| `ultnfs2se-v2.zip` | Normal build, for playing | `056380b100caeb8866035711c5f9c70955ab34ad` |
| `ultnfs2se-v2-debug.zip` | Debug build, for testing and bug reports | `349a36b030ff6ba9dba0145720b0a4e5a8ff2930` |

Each zip holds:

| File | Used on | What it is |
|---|---|---|
| `glide2x.dll` | Both | Our DLL: the cockpit view and no-disc changes (Release 1); picks the route by Windows version; the Windows 11 fixes |
| `nfs2glide.dll` | Windows 11 | Our Glide wrapper (Direct3D 11), from jayyanz's `ultnbalive98` wrapper |
| `nfs2snd.dll` | Windows 11 | Our sound driver (SDL 3), from jayyanz's `ultnbalive98` driver |
| `SDL3.dll`, `SDL3-LICENSE.txt` | Windows 11 | SDL 3.2.26, SDL's own 32-bit release build, unchanged (zlib licence) |
| `nfs2glide.ini` | Windows 11 | Display settings (full screen by default) |
| `README.md`, `LICENSE` | | |

SHA-1 of each DLL, to check the files after unzipping:

| File | Normal build | Debug build |
|---|---|---|
| `glide2x.dll` | `2570f3468e1f75ee33729514b0ada32a951e3030` | `044e5f59b62852c93e826c26801564ffea9b5819` |
| `nfs2glide.dll` | `18856e284d59e349b0804481b4fd605ef21d4f88` | `ba39719405593a39b861ea9181b87e79aab22f7c` |
| `nfs2snd.dll` | `61089c49f08df6ee425d2d2c0fe6e5c847063a4f` | `516c48385d0e443cdd739051a192a2cd02df8fe4` |
| `SDL3.dll` | `357b8e9e343bae63c78f904138554f7b1a64aef1` | the same |

Built from tag `v2` with the pinned toolchain in `build/BUILDING.md` (`ULT_VER="v2 (Release 2)"` for
the two Windows 11 DLLs); a rebuild gives the same SHA-1s.

## Tested on

- Windows 11 (build 26300), NVIDIA GeForce RTX 5090, 3840x2160 at 60 Hz, 150% display scaling:
  every track, every car in the cockpit view, reverse and mirrored tracks, split screen, Alt+Tab,
  quitting from the main menu and the in-race menu, a 66-minute session of 12 races in one launch.
- Windows 11, an AMD Z1 Extreme handheld, 1920x1080 (during development).
- 86Box, Windows 98 SE, Voodoo 3, with the full package in the folder.
- The release candidate: installed on Windows 11 by the README alone from the disc, both builds, and
  on Windows 98 in 86Box; Microsoft Defender found nothing in either zip.
