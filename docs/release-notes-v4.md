# ultnfs2se v4: Windows 11 complete for Need for Speed II SE (3dfx)

The fourth release finishes the Windows 11 support: modern gamepads through SDL 3, with separate
triggers and plugging in at any time, the remaining Windows 11 fixes, and the multiplayer choices that
cannot work on Windows 11 hidden. Linux, Proton and Steam Deck should work too (untested on real
hardware). On Windows 95 and 98 nothing changes for the player.

Same install as before, with three new files: copy everything in the zip into the game folder over
the old files. None of the game's files are changed: delete our files to go back to the original game.

## What's new

### Controllers (Windows 11)

- **Gamepads through SDL 3**, in a new `nfs2input.dll`: Xbox, PlayStation (DualShock 4 and
  DualSense), Nintendo Switch and most other gamepads, with the community controller database
  (`gamecontrollerdb.txt`, SDL_GameControllerDB) for less common pads. Tested with an Xbox
  controller; the others should work but are untested.
- **Two controllers always present**, Gamepad 1 and Gamepad 2 (for split screen). The first pad
  connected is Gamepad 1, the second Gamepad 2.
- **Plug in or unplug at any time**, during a race too. An unplugged pad reads as released and the
  game carries on.
- **Separate triggers**: left trigger and right trigger are separate axes (Z and Rz), so accelerate
  and brake can be mapped to them and pressed together.
- **The same layout on every pad, by position**: bottom face is button 1, right face 2, left face 3,
  top face 4, then the shoulders, Back, Start and the stick clicks (table in the README). Left stick
  on X and Y, right stick on the two sliders, D-pad on the point-of-view hat.
- **Menus by position**: the bottom face button selects and the right face button goes back; the
  D-pad moves round the menus like the left stick (the game's menus read only the stick).
- **Start pauses** the race (sent to the game as Escape).
- **Menus move with a light push of the stick**: 30% of the way, where the original needs half
  way, and they read the stick every frame with a key-style repeat (400 ms, then every 150 ms)
  instead of about twice a second, which lost quick pushes (any joystick, Windows 11).
- **Analogue steering**: the stick steers proportionally, a little stick for a little steering.
- Steering wheels, pedals and anything SDL does not see as a gamepad keep the game's own DirectInput,
  force feedback included. A pad SDL takes over is not listed twice.

### Windows 11 fixes

- **Alt+F4 quits** the game at once.
- **Lock keys left alone**: the game no longer switches Caps Lock, Num Lock or Scroll Lock for the
  whole PC when it starts.
- **Fast mice**: the menu pointer should no longer stutter or stop with a 1000 Hz mouse (fixed from
  the game's code; not tested with such a mouse).
- **Multiplayer**: modem, serial link and network are no longer offered on the game setup screen.
  The game's network play is IPX only (no internet play), and Windows has had no IPX since Vista;
  modem and serial link are dial-up and null-modem cable. One player and split screen remain. A
  network setting saved earlier (for example a game folder from Windows 98) comes back as one player.
- Looked at and not needed: pinning the game's stream thread to one core, and the movie thread's
  start-up order (both correct in the game's own code; no hang seen in Releases 2 and 3 on two PCs or
  under Wine).

### Linux, Proton and Steam Deck

- Should work, untested on real hardware. The Windows 11 package was run in Wine 9.0 in our automated
  tests (WineD3D for Direct3D 11): menus, a night race in cockpit view, split screen and quitting, at
  1280x1024 and at the Steam Deck's 1280x800 (the 4:3 picture is then 1066x800 with side bars).
- README: a Linux, Proton and Steam Deck section.

### Debug build

- `logs\nfs2input.log` (Windows 11): the SDL version, the controller database, each pad connected or
  removed and which Gamepad it is, and the state the game reads (every 2 seconds, when it changes).
- `ultnfs2se.log`: the input fixes applied (`compat: N of 6 input fixes`), the multiplayer choices
  hidden, each lock key press skipped, and "exit: Alt+F4" when the game is quit that way.
- Fixed: in a session of more than about 10 hours the Glide call counts wrapped round to 0 and a
  stray second "first call" line was logged; the counts now stop at their maximum and the
  end-of-session report says "or more".
- Fixed: on a slow Windows 98 PC a quit from the in-race menu could be labelled as a quit from the
  main menu in the session summary (the window is now 5 seconds, was 2).

### README

- Install: the three new files. Controllers, Multiplayer, and Linux, Proton and Steam Deck sections.
- Windows SmartScreen and other antivirus programs.
- The Ford Indigo's rear-view mirror box listed with the deliberate differences from the software
  version (the software version has no mirror in the Indigo's cockpit; ours keeps the 3dfx box, and
  F7 turns it off).
- Night replays after a restart: checked against the software version's code, which also needs N
  held to play a saved replay at night. The README already said so; unchanged.

### Faults in the original game fixed (Windows 11)

- Alt+F4 did nothing: the game's key handler marks every key as handled, so Windows never sees it.
- The game changes the PC's lock keys with synthetic key presses at start-up, which on Windows NT
  and later affects every program.
- The menu pointer's mouse read treats DirectInput's "buffer overflow" success code as an error and
  drops the whole batch of movements, which a 1000 Hz mouse causes every frame.
- The menus read a joystick only once every 30 or 40 game ticks (about twice a second), whether or
  not anything is pressed, so quick pushes were lost; and they needed the stick pushed half way.
- Unplugging a controller ends the game with a fatal error, and a controller plugged in after the
  game starts is never seen (both for gamepads, through SDL).
- An Xbox pad's triggers share one DirectInput axis, so accelerate and brake on the triggers cancel
  out (Windows' own DirectInput view of Xbox pads; separate through SDL).

## Requirements

As Release 3:

**Windows 11** (Windows 10 is untested): a graphics card with Direct3D 11 (feature level 10.0 or
later), and your own Need for Speed II SE disc copied by hand as in the README. Its `NFS2SEA.EXE`
(975,360 bytes, SHA-1 `b71687d01966171bcdd5d653a9beaaf028fc1e2d`) is the supported exe.

**Windows 95 and 98**: a 3dfx Voodoo Banshee, Voodoo 3, 4 or 5 with 3dfx's Glide driver.

## Known limitations

- No settings menu (display options in `nfs2glide.ini`); no force feedback for gamepads; multiplayer
  on Windows 11 is split screen only; no cockpit in split screen; Ferrari 355 mph dial art (the game
  never loads the disc's mph dash); not for use with a third-party Glide wrapper in the game folder.
- Linux, Proton and Steam Deck untested on real hardware. The software version (`NFS2SEN.EXE`, not
  changed by this project) does not run under Wine 9.0.

## Files

| File | Contents | SHA-1 |
|---|---|---|
| `ultnfs2se-v4.zip` | Normal build, for playing | `52d0d7b56fe6093a88a289a70de117fe33743e9d` |
| `ultnfs2se-v4-debug.zip` | Debug build, for testing and bug reports | `8ce861cb8589c006104024b347ca3f9b4129a228` |

Each zip holds `glide2x.dll`, `nfs2glide.dll`, `nfs2snd.dll`, `nfs2input.dll`, `SDL3.dll`,
`SDL3-LICENSE.txt`, `gamecontrollerdb.txt`, `gamecontrollerdb-LICENSE.txt`, `nfs2glide.ini`,
`README.md` and `LICENSE`.

SHA-1 of each file, to check them after unzipping:

| File | Normal build | Debug build |
|---|---|---|
| `glide2x.dll` | `7825a7270a33c988afb035f653983230c69c029e` | `20270449b0935a652179b6065c34494d7a39e6d5` |
| `nfs2glide.dll` | `9a47a2d14ed364092e49340d992c7de6f9de4576` | `7ce475126ef46d12d1186d7b0a87eb37bd2a45ba` |
| `nfs2snd.dll` | `c12f5cfaadafd8068c6f37bd89f2cc9309f74a89` | `ed31ee6de6289a5112cfe439526e5386a8c52093` |
| `nfs2input.dll` | `e6b85c05468b5acdee16d41b2a503de24d9dbd62` | `49d88a01c44ffd38128d83516e6bb44b731847a1` |
| `SDL3.dll` | `357b8e9e343bae63c78f904138554f7b1a64aef1` | the same |
| `gamecontrollerdb.txt` | `016addb4a67beb8254c5347522a0a04b8ab8d801` | the same |

Built from tag `v4` with the pinned toolchain in `build/BUILDING.md` (`ULT_VER="v4 (Release 4)"` for
the three Windows 11 DLLs); a rebuild gives the same SHA-1s.

## Tested on

- Windows 11 (build 26300), NVIDIA GeForce RTX 5090, 3840x2160, 150% display scaling, with an Xbox
  controller (USB): mapping the controls, accelerate and brake on the triggers together,
  proportional steering, unplugging and plugging back in during a race, menus with the stick, the
  D-pad and the face buttons, Start to pause, the game type choices, a night race in cockpit view,
  Alt+F4 at the main menu, quitting from the pause menu.
- 86Box, Windows 98 SE, Voodoo3 3000 (AGP), the full package: a day race and a night race in cockpit
  view, the game type choices (all five), sound, quitting from the pause menu and the main menu,
  normal and debug builds; none of the Windows 11 code active.
- Wine 9.0 in the cloud test harness, at 1280x1024 and at 1280x800: menus, a night race in cockpit
  view, split screen, quitting; the controller layer with a virtual gamepad.
- Emulator tests against the game's own code (`tests/game/`): unchanged results.
- Not tested: a 1000 Hz mouse; controllers other than Xbox; Linux, Proton and Steam Deck on real
  hardware; network play.
