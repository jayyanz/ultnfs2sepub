# ultnfs2se v8: world detail for Need for Speed II SE (3dfx)

**Windows 95 and 98: v8 is not tested there.** Its new features are for Windows 11 only, and on
Windows 95 and 98 the game should run as with v4.1, but no Windows 98 test was run for this release
(or for v6 and v7). If you have any problem with v8 on Windows 95 or 98, use
[v4.1 (now 0.4.1)](https://github.com/jayyanz/ultnfs2sepub/releases/tag/0.4.1), the last release tested there.

On Windows 11 the world now goes further: the track is drawn twice as far ahead by default, nothing is
missing at the sides of a wide screen any more, and there are settings for the track's and the other
cars' detail, the rear-view mirror and the fog. Every new setting is in `nfs2glide.ini`.

**The default picture changes in one way:** `DrawDistance=2.0` draws the track twice as far as the
original. `DrawDistance=1.0` gives the original distance. Every other new setting's default keeps the
game's own picture.

Same install as before: copy everything in the zip into the game folder over the old files. This
release adds settings to `nfs2glide.ini`: if you changed yours, copy the new lines into it (or take
the new file and set your changes again). None of the game's files are changed: delete our files to
go back to the original game.

## What's new (Windows 11)

### Draw distance

- **`DrawDistance`** (`1.0` to `2.0`, default `2.0`): how far the track is drawn, as a multiple of the
  game's own distance (500 units by day). At 2.0 the road, scenery and other cars reach about 1,000
  units, and the extra distance fades into each track's own fog, as the game's own distance does.
  At night it is 0.4 times the setting (400 units at 2.0 instead of the game's 200), still under the
  night fade. The other cars' own draw limits (50 track nodes along the track and 200 units) are
  multiplied by the setting too, so cars further ahead stay in view. One player only: split screen keeps the game's distance
  (two players would need twice the track in memory).
- The sky, horizon and clouds look as before: the game draws them behind everything, so the longer
  distance never cuts into them.

### Nothing missing at the sides of a wide screen

At 21:9 and 32:9, road lines, pieces of track and the other cars at the far left and right no longer
appear late or vanish, into hairpins included. The game decided what to draw for a 4:3 picture (90
degrees across) in six places; each now uses the picture actually shown. On by default, with no
setting; at 4:3 nothing changes.

### Detail

- **`TrackDetail=1`**: the track's high-detail pieces at every distance (the game uses simpler pieces
  further away, and draws road lines on high-detail pieces only, so far road lines appear too).
  Default `0`, the game's own.
- **`CarDetail=1`**: every car with its full model at every distance (the game gives the other cars
  simpler models further away). Default `0`, the game's own.

### Mirror

- **`MirrorDetail=1`**: the rear-view mirror's track at the main view's detail (`TrackDetail`
  included). The game always draws the mirror with its simplest pieces (no road lines, gaps along
  the kerb). Default `0`, the game's own.
- **`MirrorDistance`** (`1.0` to `10.0`, default `1.0`): how far the mirror draws, as a multiple of
  the game's 100 units, with its cars. Never further than the main view at that moment (so at night
  0.4 times it); the mirror only draws what the main view already has in memory.

### Fog

- **`Fog=0`** turns the game's distance fog off, day and night (night races then have no fade to
  dark, only the black sky). Default `1`, the game's fog. Until now this was a debug build setting.

## Fixed

- **Road lines and track at the sides of a wide screen** appeared late or not at all at 21:9 and
  32:9 (a known limitation of v6 and v7): see above.
- **The other cars could vanish at the sides of a wide screen**, most often on the left, while still
  in the picture.
- **Smoke, mud, gravel, snow and grass thrown up by the wheels were stretched sideways** on wide
  screens (2.7 times as wide at 32:9) since v6. The game sizes these in screen pixels; they now keep
  their shape at any screen shape.
- **Pieces of sky haze could flash in the wrong place** for a frame at wide screens, most at speed
  (since v6): far see-through polygons at the screen edge were taken for rain streaks and squeezed.
  Rain is now told apart by the game's own weather code only.

## Original game limits changed (Windows 11 only)

The original game, by its design for a 4:3 picture and the PCs of 1997:
- left out any track piece, car or object more than 45 degrees to the side (cars beyond 63 degrees),
  and any list of road polygons wholly beyond 45 degrees;
- kept road lines for the first 10 track pieces of each frame only, and dropped the rest;
- built each frame in a 700 KB work area; when a frame needed more, the track still to come was left
  out, and some of the game's routines carried on writing past its end;
- drew the track out to 500 units, the other cars within 50 track nodes and 200 units, the mirror out
  to 100 units and always at its lowest detail.

With our DLLs on Windows 11: the side tests use the picture shown; road lines are kept for up to 127
pieces a frame; the work area is 2.8 MB (four times the game's; the busiest frame measured, at 32:9
with every detail setting on, used under half of it); the distances follow the settings above.
None of this changes the game on Windows 95 and 98 or with real 3dfx Glide.

## Known limitations

- **Far scenery across open water at night** (Outback, at `DrawDistance=2.0`): the road on the far
  side of the bay can show as flat grey strips against the black sky. The night fog colour is a very
  dark grey, as in the software version, and the ground under that road is too dark to show. The
  track was never modelled to be seen from that far.
- **The game's own track gaps:** a few joins between pieces of track (for example the water and the
  sea wall at Outback's bay) leave a thin gap. By day it is hard to see; at night it shows as black.
  It is in the game's track files, the same with the original game.
- **Split screen** keeps the game's draw distance and mirror.
- **Fell through the track once:** seen a single time in testing on Windows 11, and not seen again;
  the cause is not known. If it happens to you, please report it with the track and place (and the
  debug build's log if you can); `DrawDistance=1.0` gives the game's own track streaming.
- **Settings are read when the game starts.** Change `nfs2glide.ini` with the game closed. (The debug
  build has keys that switch them during a race, for testing.)
- **From v6 and v7, still:** the cockpit mirror's place is set when a race loads; no real 16:10, 21:9
  or 32:9 monitor used for testing; slow race loading from a network drive (install on a local
  drive).
- **Windows 95 and 98:** none of the new settings (real 3dfx Glide draws the original picture), and
  not tested with v8 (see the top of these notes).

## Every change

- `glide2x.dll` (Windows 11 only; checked against the game's own code before anything is changed,
  and left alone if it does not match):
  - Side tests at wide pictures: a track piece's four corners (`0x445fdb`), the cars' culling (both
    stored axes, `0x46afa3`, `0x46afe7`), a car's and a single object's way into the frame
    (`0x46f550` via `0x46b71e`, `0x46f670` via `0x43215d`) and the polygon lists into the frame's
    depth order (`0x46f780`, our routine at wide pictures, the game's at 4:3): sideways distance
    times the view's width factor before the game's test.
  - Wheel and effect sprites at wide pictures: after the game's two sprite builders (`0x433060`:
    smoke, gravel, snow, grass; `0x432df0`: mud; 8 calls), the corners' sideways distance from the
    sprite's centre times the view's width factor.
  - Road line lists: the table of 10 per frame moved to one of 127 (`0x45a2a3`, `0x45a2ab`,
    `0x45a4b7`, `0x45a4c4`, limit `0x45a4ab`).
  - The frame's work area: 2.8 MB from Windows (`VirtualAlloc`, looked up by name, so no new import)
    for the race set-up's allocation (`0x46e3e6`), kept at race end (`0x46db68`); the game's own
    700 KB if Windows refuses.
  - `DrawDistance`: for the one-player main view, the track piece renderer (`0x44672a`) is given the
    camera's list with the pieces further along the track appended (the game's list first,
    unchanged), and for that call its distance times the setting, its polygon budget times the square
    and its load list the whole list; all put back after. The other cars' limits (`0x46ae9c`,
    `0x46ad1c`) times the setting.
  - `TrackDetail`, `CarDetail`: the detail choice for each track piece (`0x447b80`, two calls) and the
    cars' model levels after the game's choice (`0x46ac2c`).
  - `MirrorDetail`, `MirrorDistance`: in the mirror, the same detail rule as the main view; its
    distance and budget times the setting (never past the main view's distance, its load list left
    alone) and its cars' distance (`0x46ad9c`).
  - Debug build: per race and per minute, the track pieces drawn and left out (and why), the work
    area's peak, road line lists, the cars' levels and the cars that vanished; with each report, the
    settings in force. `ULTNFS2SE_NIGHT=1` in the environment makes every race a night race, for
    automated tests.
  - Version text v8.
- `nfs2glide.dll`:
  - `TrackDetail`, `CarDetail`, `DrawDistance`, `MirrorDetail`, `MirrorDistance` read from
    `nfs2glide.ini` and handed to `glide2x.dll` through a new export.
  - `Fog` read in every build (was debug only).
  - Rain streaks kept at their 4:3 shape only when `glide2x.dll` says the game's weather code is
    drawing (the extra guess from the polygon's shape removed).
  - Debug build: a short on-screen note confirms each debug key; Ctrl+Shift+8, 9 and 0 switch
    `TrackDetail`, `CarDetail` and `DrawDistance` (1.0, 1.5, 2.0), Ctrl+Shift+M, B and F switch
    `MirrorDetail`, `MirrorDistance` (1.0, 2.5, 5.0, 10.0) and `Fog`, during a race, each logged.
- `nfs2glide.ini`: `TrackDetail=0`, `CarDetail=0`, `DrawDistance=2.0`, `MirrorDetail=0`,
  `MirrorDistance=1.0`, `Fog=1`, with notes.
- README: World detail; the 32:9 limitation removed; v8 not tested on Windows 95 and 98.
- `nfs2snd.dll` and `nfs2input.dll`: no code change (version text only).

## Files

| File | Contents | SHA-1 |
|---|---|---|
| `ultnfs2se-v8.zip` | Normal build, for playing | `39034072224602a8b7158f04a02e3e9ea6461029` |
| `ultnfs2se-v8-debug.zip` | Debug build, for testing and bug reports | `5a5421beb565f2bfe2867c4a1aa2d1812efa4ca8` |

Each zip holds `glide2x.dll`, `nfs2glide.dll`, `nfs2snd.dll`, `nfs2input.dll`, `SDL3.dll`,
`SDL3-LICENSE.txt`, `gamecontrollerdb.txt`, `gamecontrollerdb-LICENSE.txt`,
`CRT-HYLLIAN-LICENSE.txt`, `nfs2glide.ini`, `README.md` and `LICENSE`.

SHA-1 of each file, to check them after unzipping:

| File | Normal build | Debug build |
|---|---|---|
| `glide2x.dll` | `ebb73d50855eb4e0d7ce400dc5e9b5a4ee160169` | `3e8d8e22f60ca2f5d18f508afda7a6de8f344c5d` |
| `nfs2glide.dll` | `c7c15146b7dc27ddbf82ea024b169aa03f4e8521` | `faf05fd2f874624769c03f9ccba238ceee228564` |
| `nfs2snd.dll` | `fd7f56a19be935127fa56757ea4433b7b6f35e1a` | `effe90a9771729a9080bbb40716771086534eb33` |
| `nfs2input.dll` | `fe177bf4848c8bf88d68a736e98621b9a215b45e` | `69bb6380f89de3f32a9399b60c47a6aea1b68e5e` |
| `nfs2glide.ini` | `c93774d5072590733153d86f0552f4b06a7b5b30` | the same |
| `SDL3.dll` | `357b8e9e343bae63c78f904138554f7b1a64aef1` | the same |
| `gamecontrollerdb.txt` | `016addb4a67beb8254c5347522a0a04b8ab8d801` | the same |

Built from tag `v8` with the pinned toolchain in `build/BUILDING.md` (`ULT_VER="v8 (Release 8)"` for
the three Windows 11 DLLs); a rebuild gives the same SHA-1s. `SDL3.dll` and `gamecontrollerdb.txt`
are the same files as in v4.1; the normal `nfs2input.dll` is byte-identical to v7's.

## Tested on

All runs below used the debug build (the normal build is the same code without the logging). v8's
code is that of the last test build run on the handheld (below); only the version text differs.

- Windows 11 (26H2), Ryzen 7 9800X3D, GeForce RTX 5090, 3840x2160 at 120 Hz, with test builds before
  the last three fixes (sky haze, road line table, wheel sprites): all eight tracks by day and by
  night at 32:9 (the test key's letterboxed shape), every camera view, the cockpit with the car
  pitching and rolling, 16:10, 16:9, 21:9 and 4:3, split screen, the heaviest settings
  (`TrackDetail=1`, `CarDetail=1`, `MirrorDetail=1`, `MirrorDistance=10.0`, `DrawDistance=2.0`). Then,
  with the sky haze fix, North Country at 32:9 with the detail settings on and off, the sky and trees
  checked from Glide recordings.
- Windows 11 (26H2), Ryzen Z1 Extreme handheld, 1920x1080 at 59 Hz, with the road line table fix: at
  32:9, Mystic Peaks by day (2.0 and 1.0, hairpins, its replay), Outback by night in the cockpit (fog
  off and on, the mirror settings), Pacific Spirit by night (2.0 and 1.0, its replay at night), Last
  Resort split screen, Proving Grounds full race to the results screens; 48 to 59 frames a second at
  the heaviest settings. Then, with the wheel sprite fix (v8's code), smoke, mud, gravel, snow and
  grass on North Country and Mystic Peaks.
- Wine 9.0 in the cloud test harness: a recorded Glide session replayed into v7's and v8's
  `nfs2glide.dll` gives byte-identical pictures at `DrawDistance=1.0`; race start at
  `DrawDistance=1.0` against v7 at 4:3 (identical) and 32:9 (only the road lines now drawn at the
  sides differ); every debug key; the night water, horizon, sky and sign checks from Glide recordings.
- Emulator tests against the game's own code (`tests/game`), both builds.
- Not tested on Windows 95 or 98 (see the top of these notes).
