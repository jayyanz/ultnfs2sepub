# Changelog

## v9 (Release 9): released 7 Dec 2026

An options menu on Windows 11. Not tested on Windows 95 and 98 (use v4.1 there if anything goes
wrong). Full notes: [`docs/release-notes-v9.md`](docs/release-notes-v9.md).

**Added**
- Windows 11: an options menu in the game's own front end. Options, graphics: display, picture and
  world detail pages with every `nfs2glide.ini` setting; Options, controls: rumble. Most settings
  change at once (DONE saves, CANCEL and Esc put back); screen, window size, widescreen, render
  height and vsync through apply and a 15 second "keep these settings?" countdown, with fall back
  when a setting cannot be used. The menu reads and writes `nfs2glide.ini` (comments kept).
- Windows 11: safe mode, Shift held while the game starts (full screen, widescreen, vsync on for that
  run; only the display settings; `nfs2glide.ini` unchanged).
- Windows 11: night on the location page (`Night` in `nfs2glide.ini`); a saved replay's night state
  in a side file next to it (`replayNNN.ini`), read when it is viewed and deleted with it.
- Windows 11, wide screens: both cockpit views in the camera cycle (4:3, then cropped), each with its
  own mirror place.

**Changed**
- `CockpitView` is no longer chosen in `nfs2glide.ini`: the camera key switches the cockpit view, and
  the last one used is written there.
- README and release notes: v9 is not tested on Windows 95 and 98; Windows 98 users are pointed to
  v4.1.

**Fixed**
- Windows 11: races never started in the cockpit view; the game keeps the last camera view, the
  cockpit now included.
- Windows 11: the Ford Mustang's 3dfx mirror box at 21:9 and wider, cropped cockpit view, was partly
  covered by the cockpit roof (since v6).

## v8 (Release 8): released 5 Dec 2026

World detail on Windows 11. Not tested on Windows 95 and 98 (use v4.1 there if anything goes wrong).
Full notes: [`docs/release-notes-v8.md`](docs/release-notes-v8.md).

**Added**
- Windows 11, all in `nfs2glide.ini`:
  - `DrawDistance` (1.0 to 2.0, default 2.0): the track drawn up to twice as far, fading into the
    track's own fog; 0.4 times it at night; the other cars' draw limits with it; one player only.
  - `TrackDetail=1`, `CarDetail=1`: the track's high-detail pieces and every car's full model at every
    distance (default 0, the game's own).
  - `MirrorDetail=1` and `MirrorDistance` (1.0 to 10.0): the rear-view mirror at the main view's detail
    and further (defaults the game's own).
  - `Fog=0`: no distance fog, day and night (was a debug build setting; default 1).
- Debug build: keys for the new settings (Ctrl+Shift+8, 9, 0, M, B, F) with a short on-screen note
  for every debug key; per-race and per-minute world detail counts in the log; `ULTNFS2SE_NIGHT=1` in
  the environment makes every race a night race, for automated tests.

**Changed**
- Windows 11: the default draw distance is twice the game's (`DrawDistance=1.0` for the original).
- Windows 11: the frame's work area is 2.8 MB (four times the game's 700 KB, which some of the game's
  routines wrote past when a frame needed more); road lines kept for up
  to 127 track pieces a frame (the game's limit was 10).
- README and release notes: v8 is not tested on Windows 95 and 98; Windows 98 users are pointed to
  v4.1.

**Fixed**
- Windows 11, wide screens: road lines, track pieces and the other cars at the far left and right
  appeared late or vanished at 21:9 and 32:9 (the game's tests for a 4:3 picture, in six places).
- Windows 11, wide screens: smoke, mud, gravel, snow and grass thrown up by the wheels were stretched
  sideways (since v6).
- Windows 11, wide screens: pieces of sky haze could flash in the wrong place for a frame (since v6).

## v7 (Release 7): released 28 Nov 2026

Picture settings on Windows 11. Not tested on Windows 95 and 98 (use v4.1 there if anything goes
wrong). Full notes: [`docs/release-notes-v7.md`](docs/release-notes-v7.md).

**Added**
- Windows 11, all in `nfs2glide.ini`, each off or as before by default:
  - `VSync=0` truly off (presented at once, tearing allowed); `VSync=2` for G-Sync and FreeSync
    screens (variable refresh).
  - `FrameLimit` 60 (the default) or 64, the game's own rate (other values from 30 to 64 also work).
  - `RenderHeight`: the game drawn at 480 lines (its own resolution) or another height, then scaled
    to the screen.
  - `CRT=1`: a CRT monitor filter (Hyllian's CRT shader, MIT licence, ported to Direct3D 11) at the
    game's own 480 lines, widescreen kept, fitted to the screen's height; `IntegerScale=1` scales by
    whole multiples only.
  - `Anisotropic` (2 to 16): sharper road and walls at a shallow angle, in the race view and the mirror
    box only.
  - `FieldOfView` (70 to 110 degrees across 4:3; 90 the game's own): the race view wider or narrower;
    the cockpit view, zoom camera, mirror and split screen keep the game's angle.
- The log states the colour depth (32-bit) and the picture settings in use.
- Debug build: Ctrl+Shift+1 to 7 switch the new settings and `CockpitView` during a race, for
  testing.
- `CRT-HYLLIAN-LICENSE.txt` in the zips (the CRT filter's MIT notice).

**Changed**
- README and release notes: v7 is not tested on Windows 95 and 98; Windows 98 users are pointed to
  v4.1.

**Fixed**
- Windows 11: Alt+Enter did nothing during a race on some PCs (the game keeps the key from its
  window); it is now also read directly, once per frame.
- Windows 11, widescreen: for one frame at the start of a race in the cockpit view, the dash could be
  drawn at the wrong size before the widescreen cockpit was set up.
- Windows 11: if the graphics card refused the cockpit mirror's restore pass, the mirror's view was
  left over the forward view for that frame; the dash is now drawn over the glass instead.

## v6 (Release 6): released 28 Nov 2026

Widescreen on Windows 11. Not tested on Windows 95 and 98 (use v4.1 there if anything goes wrong).
Full notes: [`docs/release-notes-v6.md`](docs/release-notes-v6.md).

**Added**
- Windows 11: Hor+ widescreen on any screen or window wider than 4:3 (16:10 to 32:9 and between), on
  by default; `Widescreen=0` gives the 4:3 picture with side bars. The horizon reaches both edges;
  countdown lights, flat 2D pictures and the weather (rain, snow, drops on the screen) keep their
  shape; split screen, replays and the pause screen wide; menus, loading screens and movies 4:3 with
  side bars.
- Windows 11: the top HUD bar across the whole width, the record box and map in the bottom corners;
  `HudScale` (0.25 to 2.0) sizes the HUD, in 4:3 too.
- Windows 11: the cockpit view across the whole width (`CockpitView=cropped`, the default) or 4:3 with
  side bars while the other views stay wide (`CockpitView=4:3`).
- Windows 11: the cockpit mirror at the screen's own resolution; placed clear of the top bar per car
  and screen shape (`MirrorBelowHud=1`); the Ford Mustang shows the 3dfx mirror box at 21:9 and wider.
- Debug build: Page Up steps through test screen shapes; render pool peak, mirror placement and file
  time per race load in the logs; `CockpitRaise` for testing the cropped cockpit's eye position.
- README: Widescreen; install on a local drive.

**Changed**
- README and release notes: v6 is not tested on Windows 95 and 98; Windows 98 users are pointed to
  v4.1.

**Fixed**
- Windows 11: a thin strip of the picture between the top bar's panels and their outline (Glide lines
  drawn half a pixel off the row a 3dfx card fills), in 4:3 too.
- Windows 11: the cockpit mirror's surroundings softer than the scene at high resolutions.
- Windows 11: after starting in a window, Alt+Enter to full screen kept the window's size for the
  picture; it is now laid out from the full screen's real size.

## v4.1 (Release 4.1): released 22 Nov 2026

Controller rumble on Windows 11. Full notes: [`docs/release-notes-v4.1.md`](docs/release-notes-v4.1.md).

**Added**
- Windows 11: rumble. Gamepad 1 reports force feedback to the game, and the game's own force
  effects (car and wall collisions, landings, gear changes, the surface off the road) play as SDL
  rumble: jolts mainly on the heavy motor, the road feel on the light motor. The game's force
  feedback strength screen sets the strength. `nfs2glide.ini`: `[input]` `Rumble=0` turns it off.
  Rumble is stopped within about a third of a second when the game stops reading the gamepad. In
  split screen the effects are those of player 2's car, as the original game makes them.
- Debug build: the force effects the game creates, and each jolt and road effect it starts, changes
  and stops, in `nfs2input.log`; the game's force feedback state and control mappings at each race
  in `ultnfs2se.log`.
- README: Rumble.

**Changed**
- Windows 11: a real force feedback device (wheel or joystick), when connected, is listed before
  Gamepad 1 and Gamepad 2, so it is the game's first joystick and gets the force effects (since v4
  the gamepads were always first, which left a force feedback wheel without effects). Untested on a
  real wheel.
- The shipped `nfs2glide.ini` has the `[input]` section.

**Fixed (original game, Windows 11)**
- Only the first force feedback jolt of each race was sent: the hold-off after a jolt used the
  address of the jolt's duration instead of the duration. Now every jolt is sent, each held off for
  an eighth of the previous one's duration, as the code intends.

## v4 (Release 4): released 22 Nov 2026

Windows 11 complete: SDL 3 gamepads, the remaining Windows 11 fixes, multiplayer choices that cannot
work on Windows 11 hidden; Linux, Proton and Steam Deck should work (untested on real hardware). Full
notes: [`docs/release-notes-v4.md`](docs/release-notes-v4.md).

**Added**
- Windows 11: `nfs2input.dll` (SDL 3): gamepads as two always-present DirectInput controllers,
  Gamepad 1 and Gamepad 2; plug in or unplug at any time; separate trigger axes; one layout by
  position on Xbox, PlayStation and Switch pads; the community controller database
  `gamecontrollerdb.txt` (SDL_GameControllerDB, zlib). Wheels and other devices keep DirectInput.
- Windows 11: Alt+F4 quits.
- Debug build: `nfs2input.log`; input fixes, hidden multiplayer choices, skipped lock key presses
  and Alt+F4 in `ultnfs2se.log`.
- README: Controllers; Multiplayer; Linux, Proton and Steam Deck; SmartScreen and antivirus; the
  Ford Indigo mirror in the differences table.
- Windows 11, gamepads: Start pauses the race; the D-pad moves round the menus; the menus answer
  a 30% stick push, every frame, with a key-style repeat.

**Changed**
- Windows 11: modem, serial link and network are no longer offered (IPX only, no IPX on Windows 11).

**Fixed (original game, Windows 11)**
- Alt+F4 ignored; lock keys changed for the whole PC at start-up; menu mouse stutter with 1000 Hz
  mice; menus reading the stick only about twice a second and needing it half way; quit on
  controller disconnect and no hot-plugging (gamepads); Xbox triggers on one shared axis
  (gamepads).

**Fixed (ours, debug build)**
- Glide call counts no longer wrap after about 10 hours; the in-race quit label window is 5 s.

## v3 (Release 3): released 10 Nov 2026

Night driving from the software version in the 3dfx version, on Windows 95 and 98 and on Windows 11.
Full notes: [`docs/release-notes-v3.md`](docs/release-notes-v3.md).

**Added**
- Night driving: hold N while a race loads. Black sky, and the software version's night curve and
  colour drawn as Glide table fog; every track, car and camera view, cockpit and split screen
  included. A replay of a night race plays at night.
- The view distance (shortest) and horizon (off) used for a night race are put back to the player's
  own settings when the race ends; the software version keeps the shortest view distance.
- Debug build: night race lines in `ultnfs2se.log`; movie diagnostics for "SHOWDCT: No DCT chunks
  found!".
- `tests/game/night_test.py`.
- README: Night driving section.

**Changed**
- Windows 11: the screenshot key is now Page Down (was End).
- README: a read-only movie file makes the game close when it plays that movie ("SHOWDCT: No DCT
  chunks found!", for example after about 30 seconds on the main menu); the manual install step that
  clears the read-only flag fixes it.

## v2 (Release 2): released 8 Nov 2026

Windows 11 support through our own Glide wrapper (`nfs2glide.dll`, Direct3D 11) and sound driver
(`nfs2snd.dll`, SDL 3), in one package with Release 1's Windows 98 route. Full notes:
[`docs/release-notes-v2.md`](docs/release-notes-v2.md).

**Added**
- Windows 11: the game runs through `nfs2glide.dll` (Glide 2 on Direct3D 11, from jayyanz's
  `ultnbalive98`), cockpit view included; borderless full screen at the desktop's 4:3 size, drawn at
  full resolution, vsync, at most 60 frames a second; the game's own per-track fog.
- Windows 11: sound through `nfs2snd.dll` (SDL 3, from `ultnbalive98`) in place of EA's `EACSND.DLL`.
- Windows 11: Alt+Enter for a window; End for a screenshot; `nfs2glide.ini` for a window and vsync.
- One package for Windows 9x and Windows 11: our `glide2x.dll` picks the route by Windows version.
- Debug build: all logs in a `logs` folder; the logs name the PC, the real Windows version and the
  display adapters, each race (track, car, reverse, mirrored, split screen) and how the session ended.
- README: installing on Windows 11 by hand from your own disc, and clearing the CD's read-only flag
  so the game can save its settings and lap records.

**Fixed (Windows 11 only, in memory)**
- Start-up errors from memory and disk amounts too large for the game (capped at 1 GB).
- Hangs at race loading and between races: the game's force-stop of its task threads.
- Exit to Windows hanging: two exit waits limited to 1 s; the process ends directly once the game is done.
- Display scaling above 100%: the process is made DPI aware before the game creates its window.
- Thin outlines round the HUD readouts at high resolution.

## v1 (Release 1): released 30 Oct 2026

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
