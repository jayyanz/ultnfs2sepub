# Changelog

## v1 (Release 1)

The cockpit view from the software version (`NFS2SEN.EXE`) in the 3dfx version (`NFS2SEA.EXE`),
as a pass-through `glide2x.dll`, and the CD check removed. Full notes:
[`docs/release-notes-v1.md`](docs/release-notes-v1.md).

**Added**
- Cockpit view for all 12 standard cars, in the camera cycle (C): dashboard, steering wheel, rev and
  speed needles with pivot caps, Ferrari 355 gear readout, Ford Indigo digital dash, rear-view mirror
  in the dash glass (both mirrors on the McLaren F1), Mustang dash and Lotus GT1 body panels in the
  car's paint colour.
- No disc needed: the CD check is removed, and data folders copied from the disc into the game
  folder are read from there (no INSTALL.WIN edit; Windows' own files such as Thumbs.db ignored).
- Exe check: the changes are made only to the supported `NFS2SEA.EXE`, and only where the original
  game code is found; otherwise the game runs as normal. One-time notice for an unsupported exe.
- Debug build: session log with the machine's specs, cockpit log, crash reports (including the
  game's silent out-of-memory exits), test crash, intro movie skipped. The normal build writes no logs.

**Fixed (faults in the original game's code, exposed by the cockpit view)**
- Wedges across the horizon and torn trees in cockpit view: the game's polygon clipping fails when
  the view starts above the top of the screen.
- White streaks and wedges in the sky in cockpit view: seams from the game's clipping of the cloud
  layer seen edge-on.
- Cockpit memory not freed at race end (the 3dfx version's clean-up had been emptied), which would
  end the game with out of memory after several races.

## Development history

Tested builds, in order. Each was tested in game in 86Box (Windows 98 SE, Voodoo 3) unless noted.

### Exe-patch builds (assembly, kept in the development repository)

| Build | Content |
|---|---|
| cockpitgate | Camera cycle reaches mode 0 |
| cockpitcam | The software version's in-car camera |
| m1, m1b | Static dashboard |
| m2 | Steering wheel |
| m3 | Rev and speed needles |
| m4 | Needle pivot caps |
| m5 | Ferrari 355 gear readout |
| m6 | Ford Indigo digital dash |
| m7 | Rear-view mirror in the dash glass |
| m8 | Mustang dash in the car's paint |
| m9 | Lotus GT1 body panels |
| m10 | McLaren F1 left mirror |
| m11, m12 | Sky streak fix attempts |
| m13 | Sky streaks fixed |
| m14 | Ferrari F50 mirror glass gap filled (deliberate difference from the software version) |

### DLL builds (C++, `src/`)

| Build | Content |
|---|---|
| spike | Toolchain spike: pass-through `glide2x.dll` built with MinGW-w64 and with Open Watcom, both working on Windows 98 |
| stage 1 | The m14 cockpit applied in memory from the DLL (assembly blob); exe hash check and one-time unsupported-exe notice |
| stage 2a, 2b | The cockpit in C++, checked against m14 in the emulator |
| stage 2c | Dash files freed at race end (a memory leak present in every build since m1, which ended the game after enough races) |
| stage 2c debug | Crash handler in the debug build |
| stage 2d | Normal build writes no logs; debug build skips the intro movie |
| stage 2e | CD check removed |
| stage 2f, r2, r3 | Data folders left on the disc are read from the game folder once copied there (no INSTALL.WIN edit); Windows' own files (Thumbs.db and so on) ignored |
| stage 2g, r2, r3 | Debug build only: session header, local times and machine specs in `ultnfs2se.log` (Windows, CPU, memory, display and sound devices with driver versions, the 3dfx card as Glide reports it) |
| stage 2h | Cockpit view clip area: its top edge above the screen moved to y = 0, fixing wedges across the horizon and torn trees on Proving Grounds |
| v1 | Release 1: stage 2h with the version text set to v1 (the normal build is byte-identical to stage 2h; the debug build differs only in that text) |
