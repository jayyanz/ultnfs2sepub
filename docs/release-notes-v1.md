# ultnfs2se v1: cockpit view for Need for Speed II SE (3dfx)

The first release brings the software version's cockpit view to the 3dfx version of Need for Speed II
Special Edition, on Windows 95 and 98 with a 3dfx Voodoo Banshee, Voodoo 3 or later. It also removes
the CD check, so the game can run without its disc.

It is one file, `glide2x.dll`, placed in the game folder. It passes every Glide call through to your
3dfx driver and makes its changes in memory while the game runs. None of the game's files are
changed: delete the DLL to go back to the original game.

## What's new

### Cockpit view

- **A cockpit view for all 12 standard cars**, from the software version's own art. Press **C** in a
  race: the cockpit is now one of the camera views, from the driver's seat, as in the software version.
- **Dashboard** for every car, drawn over the 3D view and under the race HUD.
- **Steering wheel** that turns with your steering, both ways.
- **Rev counter and speedometer needles**, with their pivot caps where the car has them.
- **Ferrari 355 gear readout** on the dash.
- **Ford Indigo digital dash**: its digital readouts and rev bar, in the units you have chosen.
- **Rear-view mirror in the dash's mirror glass**, where the car has one. The McLaren F1 has both its
  mirrors working. The mirror follows the game's mirror on/off key, as in the software version.
- **Paint colours:** the Ford Mustang's dash and the Lotus GT1's body panels over the dash take the
  car's paint colour.
- **Works with the game's track options:** reverse and mirrored tracks (the wheel turns the right
  way on a mirrored track), every track including the bonus track, and the cheat codes, including
  the nine camera views and the 3dfx-only rainbow car and flying cows.
- **When texture memory runs short**, the game does not crash: the cockpit is built with less (the
  steering wheel fixed in its centre position, or no dash at all).
- **Cars without a cockpit** (the three bonus cars, and drivable traffic from the GO codes) and
  split screen work as before, with no cockpit view.

### No disc needed

- **CD check removed.** The game no longer asks for the disc in the drive.
- **Data folders from the game folder.** Copy the disc's `FEDATA` and `GAMEDATA` folders into the
  game folder and the game reads its data from there instead of the CD. There is nothing to edit,
  and the game folder can be copied to another PC as it is. Folders you have not copied are still
  read from the disc as before, so a normal install with the disc in the drive keeps working.

### Safety

- **Only the supported exe is changed.** The DLL checks that `NFS2SEA.EXE` is the disc version (by
  its SHA-1) and that every place it changes still holds the original game code. If anything differs,
  it changes nothing and the game runs as normal.
- **Unsupported exe notice:** with any other exe, a one-time message says the cockpit is disabled.

### Debug build

A second DLL for testing and bug reports. The normal build writes no logs.

- **Log** (`ultnfs2se.log`): each game session with its date and time, the machine's specs (Windows,
  CPU, memory, display and sound devices with their drivers, the 3dfx card as Glide reports it) and
  what the DLL did.
- **Cockpit log** (`dashlog.txt`): what the cockpit loaded and built for each race.
- **Crash report** (`ultnfs2se_crash.txt`) if the game crashes or ends itself unexpectedly, for
  example when it runs out of memory, which the game otherwise does silently.
- **Test crash:** with a file called `ultnfs2se_testcrash.txt` in the game folder, the first cockpit
  frame crashes on purpose, to check that crash reports work.
- **Skips the intro movie**, to get to the menus faster while testing.

## Fixes to the original game's code

The 3dfx version never used its cockpit view, so these faults in the game's own code never showed
before. With the cockpit restored, they did, and they are fixed in this release:

- **Wedges across the horizon and torn trees in cockpit view.** The cockpit view's picture
  starts just above the top of the screen, and the game's polygon clipping goes wrong when it does:
  neighbouring polygons no longer meet, so wedges of background showed through along the horizon
  and parts of trees went missing, worst when the car pitched nose down. The clip area now starts at
  the top of the screen; nothing visible is lost.
- **White streaks and wedges in the sky in cockpit view.** From the low cockpit camera the cloud
  layer is seen almost edge-on, and the game's clipping left seams between cloud panels running off
  the top of the screen. Those panels are now drawn whole and cropped by the 3dfx card instead.
- **Cockpit memory not freed at race end.** The 3dfx version still calls the cockpit's race-end
  clean-up, but its contents had been removed. With the cockpit restored, each race would have kept
  about 1.1 to 1.4 MB, until the game ran out of memory and closed after several races. The dash
  files are now freed at the end of every race.

## Requirements

- Windows 95 or 98 (tested on Windows 98 SE), with a 3dfx Voodoo Banshee, Voodoo 3, 4 or 5
  and 3dfx's Glide driver installed.
- Need for Speed II SE from the original disc, 3dfx version: `NFS2SEA.EXE`, SHA-1
  `b71687d01966171bcdd5d653a9beaaf028fc1e2d` (the disc version). Any other exe runs normally
  without the cockpit.
- Voodoo 2: untested; likely needs the 12 MB card. Reports from Voodoo 2 owners are welcome: run one
  race in cockpit view with the debug build and open an issue with `dashlog.txt`.
- Voodoo Graphics and Voodoo Rush: not supported (tested in 86Box: not enough texture memory, so the
  cockpit art does not load). Advanced users may try at their own risk, without support.

Install and set-up: see the README.

## Known limitations

- Not for use with a third-party Glide wrapper in the game folder.
- No cockpit in two-player split screen.
- Night driving is not in this release.
- Ferrari 355 speedometer in mph: the dash keeps its km/h dial art with imperial units, as in the
  software version. The HUD speed reads mph correctly.
- Ford Indigo: its dash has no mirror of its own, so its cockpit view keeps the game's usual 3dfx
  rear-view mirror box.

## Differences from the software version

- Ferrari F50 mirror: the glass is filled completely, where the software version leaves a black
  sliver at its right tip.

## Files

| File | Contents | SHA-1 of `glide2x.dll` |
|---|---|---|
| `ultnfs2se-v1.zip` | Normal build, for playing | `e4ced2e3a7d7e1ba9542ddb193fc80f815aa9e0b` |
| `ultnfs2se-v1-debug.zip` | Debug build, for testing and bug reports | `adb82ded1994e9c6b27a5bb9368ae0daf87cbc26` |

Each zip holds `glide2x.dll`, the README and the licence. Built from tag `v1` with the pinned
toolchain in `build/BUILDING.md`; a rebuild gives the same SHA-1.

## Tested on

- 86Box 5.0, Windows 98 SE, Voodoo 3 3000 (all development testing)
- Voodoo Banshee AGP, Pentium II 233 MHz, Windows 98 SE (real hardware: the full release test checklist)
- Voodoo5 5500, Pentium III 1 GHz, Windows 98 SE (real hardware: many races in one session, soak test and
  a cockpit spot check)
- 86Box, Voodoo Graphics and Voodoo Rush (confirmed not supported)
