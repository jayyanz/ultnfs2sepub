# ultnfs2se v3: night driving for Need for Speed II SE (3dfx)

The third release brings the software version's hidden night mode to the 3dfx version: hold **N**
while a race loads. It works on Windows 95 and 98 with a 3dfx card and on Windows 11 through our
wrapper, in every track, car and camera view, the cockpit view and split screen included.

Same package and install as Release 2: copy the files into the game folder over the old ones.
None of the game's files are changed: delete our files to go back to the original game.

## What's new

### Night driving (both platforms)

- **Hold N while a race loads** (from the loading screen until the race starts), as in the software
  version. The race is at night: a black sky with no clouds, and the road, scenery and cars fading
  to near black with distance.
- **The software version's own night look**: the fade follows the software version's night curve,
  read from its own code, starting at about 19 world units and near black by about 140, towards the
  same colour (10, 10, 10). The 3dfx version draws it with Glide's own table fog, so it is applied
  per pixel.
- **Replays**: a replay of a night race plays at night, in the same game session (after the game is restarted, hold N while the replay loads). A replay of a day race
  is by day unless N is held while it loads. Restarting a night race keeps it at night.
- **Your settings are kept**: for the night race the view distance is set to its shortest and the
  horizon is off, as in the software version, and your own view distance and horizon settings are
  put back when the race ends (the software version leaves the view distance at its shortest). The
  in-race view distance keys still work at night; the horizon stays off. Split screen races end the same way.
- **By day nothing changes**: the game's own per-track fog and settings are untouched unless N is
  held.

### Windows 11

- **Screenshots: Page Down** (was End) saves the picture as a PNG in a `screenshots` folder in the
  game folder.

### Debug build

- `ultnfs2se.log` notes each night race or replay (`night: N held, night race`, `night: N held,
  night replay` or `night: replay of a night race, night`), the view distance and horizon settings for the race, and at race end the game's
  fog and the settings put back. Every 300 frames of a night race it logs the distances drawn.
- Movies: each movie started from the front end's attract loop and the car showroom is logged, with
  how long its first data took, and the details if it cannot be read (the game's "SHOWDCT: No DCT
  chunks found!" error).

### README

- A Night driving section.
- Manual installs: a movie file still read-only from the CD makes the game close with "SHOWDCT: No
  DCT chunks found!" when it plays that movie, for example the attract movie after about 30 seconds
  on the main menu. The install step that clears the read-only flag on every file fixes it (not a
  bug in the game or in our files).

### Faults in the original game

None new in this release. One deliberate difference from the software version: after a night race
the view distance goes back to the player's own setting, where the software version leaves it at the
shortest.

## Differences from the software version at night

- The 3dfx version fades each pixel by its own distance; the software version shades each polygon
  by its average distance. Long walls and roads therefore fade slightly earlier along their length.
  The 3dfx version's brighter gamma (1.5, as the game sets it) makes up for it.
- Smoke and dirt look different, by day and at night, because the two versions ship different art
  for them: shade maps in the software version, painted grey smoke and brown dirt in the 3dfx
  version. Sparks, snow, gravel and grass spray are the same art in both.
- The pause menu: the 3dfx version shows the race behind the menu, drawn close up, so the night fade
  barely reaches it; the software version has a full-screen menu with its own background.

## Requirements

As Release 2:

**Windows 11** (Windows 10 is untested): a graphics card with Direct3D 11 (feature level 10.0 or
later), and your own Need for Speed II SE disc copied by hand as in the README. Its `NFS2SEA.EXE`
(975,360 bytes, SHA-1 `b71687d01966171bcdd5d653a9beaaf028fc1e2d`) is the supported exe.

**Windows 95 and 98**: a 3dfx Voodoo Banshee, Voodoo 3, 4 or 5 with 3dfx's Glide driver.

## Known limitations

- Release 2's limitations still apply: no settings menu (display options in `nfs2glide.ini`); Wine,
  Proton and Steam Deck not part of this release; controllers through the game's own DirectInput
  code; network play on Windows 11 untested; no cockpit in split screen; Ferrari 355 mph dial art;
  Ford Indigo mirror box; not for use with a third-party Glide wrapper in the game folder.

## Files

| File | Contents | SHA-1 |
|---|---|---|
| `ultnfs2se-v3.zip` | Normal build, for playing | `9de34f17c73bb4af967ed0fd9da1ee792b0e98b8` |
| `ultnfs2se-v3-debug.zip` | Debug build, for testing and bug reports | `cff15c5d039397ac71ca238b17a546d67b76c339` |

Each zip holds the same files as Release 2: `glide2x.dll`, `nfs2glide.dll`, `nfs2snd.dll`,
`SDL3.dll`, `SDL3-LICENSE.txt`, `nfs2glide.ini`, `README.md` and `LICENSE`.

SHA-1 of each DLL, to check the files after unzipping:

| File | Normal build | Debug build |
|---|---|---|
| `glide2x.dll` | `bdacbe7be538787812dd0d0a3a350f6169e133b3` | `f555551e084269ca59680cdd551e0b8ea16ae326` |
| `nfs2glide.dll` | `b08e8886b60a40aae5596177b5c53b3a2b83ae0e` | `3765a1f02657073fbd181b8f39d68849d35a73dc` |
| `nfs2snd.dll` | `d5a7cc7a163907328fe7616eef466d4ce810252a` | `76ad0eeb687ee2f896cd7fd5365e2d3c3b14210d` |
| `SDL3.dll` | `357b8e9e343bae63c78f904138554f7b1a64aef1` | the same |

Built from tag `v3` with the pinned toolchain in `build/BUILDING.md` (`ULT_VER="v3 (Release 3)"` for
the two Windows 11 DLLs); a rebuild gives the same SHA-1s.

## Tested on

- Windows 11 (build 26300), NVIDIA GeForce RTX 5090, 3840x2160 at 60 Hz and 120 Hz, 150% display
  scaling: all 8 tracks at night, night and day races alternated in one launch, cockpit view at
  night, split screen at night, restart, replays of night and day races, pause menu, loading
  screens, the car showroom, the attract and showroom movies, quitting from the main menu and the
  in-race menu.
- 86Box, Windows 98 SE, Voodoo3 3000 (AGP): night race, a night race's replay, split screen at
  night, day races and a day replay, the cockpit view.
- The release candidate: Microsoft Defender found nothing in either zip.
- Night driving checked in a CPU emulator against the game's own code (`tests/game/night_test.py`):
  the game's fog calls on a night race, the night table against the software version's own curve,
  race end, replays and split screen.
