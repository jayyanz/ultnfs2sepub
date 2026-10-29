# ultnfs2se: cockpit view for Need for Speed II SE (3dfx)

Need for Speed II Special Edition (1997) shipped with two versions of the game: a software-rendered
one (`NFS2SEN.EXE`) with a full cockpit view, and a 3dfx Glide one (`NFS2SEA.EXE`) without it. This
project brings the software version's cockpit to the 3dfx version: the dashboard, steering wheel,
working needles, gear readout, digital dash and the rear-view mirror in the dash glass, for every car.

The game is long out of sale and depends on car manufacturer licences, so a re-release is unlikely. This
project is about preservation: keeping the best version of the game playable on the hardware it was made for.

**Unofficial.** Not affiliated with or endorsed by Electronic Arts. You need your own copy of the
game. No EA code, data or art is included in this project or its downloads.

## Requirements

- Windows 95 or 98 (tested on Windows 98 SE).
- Need for Speed II SE installed from the original disc, with the 3dfx version's exe:
  `NFS2SEA.EXE`, 975,360 bytes, SHA-1 `b71687d01966171bcdd5d653a9beaaf028fc1e2d` (the version on the
  SE disc). Any other exe runs as normal, without the cockpit (see below).
- A 3dfx card with its Windows Glide driver installed (`glide2x.dll` in the Windows System folder):

| Card | Status |
|---|---|
| Voodoo 3, Voodoo 4, Voodoo 5 | Supported (tested on a Voodoo 3 in 86Box and on real hardware with a Voodoo5 5500) |
| Banshee | Supported (tested on real hardware: Voodoo Banshee AGP, Windows 98 SE) |
| Voodoo 2 | Untested, on real hardware or in an emulator. Likely needs the 12 MB card (4 MB of texture memory per texture unit); the 8 MB card is expected to run short of texture memory. Reports from Voodoo 2 owners are welcome: run one race in cockpit view with the debug build and open an issue with `dashlog.txt` |
| Voodoo Graphics (Voodoo 1), Voodoo Rush | Not supported. Tested in 86Box: not enough texture memory, so the cockpit art does not load. Advanced users are free to try it, at their own risk and without support; see the note below |

When a card does not have enough free texture memory, the game does not crash: the cockpit is built
with less (the steering wheel fixed in its centre position, or no dash at all).

## Install

1. Install the game from the disc as normal, choosing the 3dfx version.
2. Download `ultnfs2se-v1.zip` from the release and take `glide2x.dll` out of it.
3. Copy it into the game folder (the folder with `NFS2SEA.EXE`, by default
   `C:\Program Files\Electronic Arts\Need For Speed II SE`).
4. Start the 3dfx version of the game (`NFS2SEA.EXE`). In a race, press **C** to change the camera view: the cockpit view is now one of the views.

Our `glide2x.dll` passes every Glide call through to your card's own Glide driver in the Windows
System folder and adds the cockpit (and the no-disc changes below) in memory. The game's files, including the exe, are never changed.

**Voodoo 2 and later owners:** the SE installer only recognises the Voodoo Graphics and Voodoo Rush.
With a later card it still installs `NFS2SEA.EXE`, but the Start menu only gets a shortcut for the
software version (`NFS2SEN.EXE`). Run `NFS2SEA.EXE` from the game folder, or make your own shortcut
to it.

**Voodoo Graphics and Voodoo Rush (advanced users only, unsupported):** with these cards the SE
installer may have copied EA's own `glide2x.dll` into the game folder. Ours would replace it, and ours
only uses the Glide driver in the Windows System folder. Back up any existing `glide2x.dll` in the
game folder before copying ours in, and make sure a working Glide driver is in the System folder.
Issues raised for these cards are not handled.

## Playing without the disc

Our DLL removes the game's CD check. To play without the disc:

1. Copy the `FEDATA` and `GAMEDATA` folders from your own game disc into the game folder, merging
   them with the folders already there (about 550 MB).
2. Start the game as normal.

Any data folder the install left on the disc is then read from the game folder instead. Nothing
else needs changing: `INSTALL.WIN` is not edited, and with the disc in the drive the game works as
before.

## Uninstall

Delete `glide2x.dll` from the game folder (and `ultnfs2se_exe.txt` and `nfs2g3dx.dll`, if present).
The game is back to original. If you backed up a `glide2x.dll` before installing, put it back.

## Normal and debug builds

Each release has two DLLs:

- **Normal** (`glide2x.dll` in `ultnfs2se-v1.zip`): for playing. Writes no logs. The only files it
  can write are `ultnfs2se_exe.txt` (see Unsupported exe, below) and, if Windows will not load the
  Glide driver from the System folder directly, `nfs2g3dx.dll`, a copy of that driver it then loads
  from the game folder instead.
- **Debug** (`glide2x.dll` in `ultnfs2se-v1-debug.zip`): for testing and bug reports. Writes
  `ultnfs2se.log` and `dashlog.txt` in the game folder, writes `ultnfs2se_crash.txt` if the game
  crashes or ends itself unexpectedly, and skips the intro movie.

Use one or the other: both are called `glide2x.dll`, so copy only one into the game folder.

## Unsupported exe

If `NFS2SEA.EXE` is not the version above, a one-time message says the cockpit is disabled, and the
game runs as normal. The message is not shown again for that exe (it is recorded in
`ultnfs2se_exe.txt` in the game folder).

## Known limitations

- **Another Glide wrapper in the game folder:** our DLL is itself a `glide2x.dll` in the game
  folder, so it cannot be used together with a third-party Glide wrapper placed there. It is meant for
  real 3dfx hardware with 3dfx's own drivers.
- **Split screen:** the cockpit is not available in two-player split screen.
- **Night driving** is not part of this release.
- **Ferrari 355 speedometer in mph:** the dash keeps its km/h dial art with imperial units, as in the
  software version (the HUD speed reads mph correctly). The game never loads the disc's mph dash file.
- **Ford Indigo:** its dash has no mirror of its own, so the cockpit view keeps the game's usual 3dfx
  rear-view mirror box.

## Differences from the software version

The cockpit follows the software version's art and behaviour. Deliberate differences:

| Item | Software version | With our DLL |
|---|---|---|
| Ferrari F50 rear-view mirror | The mirror view is 2 columns narrower than the glass, leaving a black sliver at the right tip | The glass is filled completely, the 15 left-tip pixels copying the view's edge pixel |

## Building from source

The DLL is built from C++ with a pinned MinGW-w64 toolchain on Ubuntu 24.04; see
[`build/BUILDING.md`](build/BUILDING.md). The build is reproducible: the same source and toolchain
give the same SHA-1 as the release files.

## How this was made

AI coded (Claude, by Anthropic), human directed (jayyanz), AI and human tested. The cockpit was first
developed as assembly patches to a copy of the exe and checked in a CPU emulator, then ported to C++.
The C++ build is checked against the tested assembly builds by emulator comparison tests, and in
game in 86Box and on real 3dfx hardware. The comparison tests need the assembly builds, which stay in
the development repository; `tests/game/` here has the emulator checks that need only your own
`NFS2SEA.EXE` (see its README).

## Thanks

If you enjoy this, a small thanks to Claude and jayyanz is appreciated (not required).

## Licence

CC0 1.0 Universal (public domain dedication). See [`LICENSE`](LICENSE).
