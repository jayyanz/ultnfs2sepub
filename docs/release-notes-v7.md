# ultnfs2se v7: picture settings for Need for Speed II SE (3dfx)

**Windows 95 and 98: v7 is not tested there.** Its new features are for Windows 11 only, and on
Windows 95 and 98 the game should run as with v4.1, but no Windows 98 test was run for this release
(or for v6). If you have any problem with v7 on Windows 95 or 98, use
[v4.1 (now 0.4.1)](https://github.com/jayyanz/ultnfs2sepub/releases/tag/0.4.1), the last release tested there.

On Windows 11 the picture now has settings: vsync off or variable refresh for G-Sync and FreeSync
screens, the game's full 64 frames a second, the game's own 480 lines or any other height, a CRT
monitor filter, sharper textures at a distance and a wider or narrower view. Every setting is in
`nfs2glide.ini`, and every default keeps the picture exactly as v6 drew it.

Same install as before: copy everything in the zip into the game folder over the old files. This
release adds settings to `nfs2glide.ini`: if you changed yours, copy the new lines into it (or take
the new file and set your changes again). None of the game's files are changed: delete our files to
go back to the original game.

## What's new (Windows 11)

### Frame rate and vsync

- **`VSync=0`** now turns vsync fully off: each frame is shown at once, with tearing allowed. In v6
  the borderless full screen window still showed each frame at the next refresh.
- **`VSync=2`** is for G-Sync and FreeSync screens: the screen shows each frame as it comes, with no
  tearing and no waiting for a refresh. Turn variable refresh on for windowed games in your graphics
  driver or in Windows' display settings. On a screen without variable refresh `2` can tear, as `0`
  does; on a PC where Windows does not allow it, `2` works as `1`.
- **`FrameLimit`**: `60` (the default) or `64` (other values from 30 to 64 also work). The game
  itself runs 64 steps a second and draws after nearly every one, so 64 shows them all: smoothest
  with `VSync=2`. On a 60 Hz screen keep 60. (More than 64 would need the game's motion blended
  between its steps; not in this release.)

### Resolution and the CRT filter

- **`RenderHeight`** sets how many lines the game is drawn at before it is scaled to your screen: `0`
  (the default) your screen's own height, `480` the game's own resolution (853x480 on a 16:9 screen),
  or any height between, such as `960` or `1440`. The HUD and menus are drawn at the same height, so
  at 480 they are their original pixels.
- **`CRT=1`** shows the game through a CRT monitor filter, to look as the original did on a CRT
  monitor: the game's own 480 lines, scanlines and a phosphor mask, fitted to your screen's height.
  Widescreen stays on. The mask suits your screen: a slot mask above 1440 lines, a fine shadow mask
  up to 1440. The filter is Hyllian's CRT shader (from DOSBox Staging, MIT licence), ported to
  Direct3D 11; its notice is in `CRT-HYLLIAN-LICENSE.txt`. Its values are the shader's own defaults
  (not DOSBox Staging's presets). For tuning only, `CrtScanlines`, `CrtMask`, `CrtBeamMin`,
  `CrtBeamMax`, `CrtBoost`, `CrtGammaIn`, `CrtGammaOut`, `CrtLayout` and `CrtFilter` can be added
  under `[glide]`; they are not checked, so leave them out unless you know the shader.
- **`IntegerScale=1`** scales the picture by whole multiples only: sharp, even pixels, with black
  borders where your screen is not a whole multiple of the picture. Most useful with
  `RenderHeight=480` or `CRT=1`.

### Textures and view

- **`Anisotropic`** (`2` to `16`, usually `2`, `4`, `8` or `16`; `0`, the default, is off) sharpens
  the road and walls where they are seen at a shallow angle, in the race view and the mirror box.
  The HUD, map, menus and the cockpit's art are never changed by it.
- **`FieldOfView`** sets the race view's angle across a 4:3 picture: `90` (the default) is the game's
  own, `70` to `110` narrower or wider. A wide screen still adds to the sides. The cockpit view keeps
  the game's angle (its art and the road meet there), as do the zoom camera, the mirror and split
  screen.

### Also

- **32-bit colour:** the picture has been drawn in 32-bit colour since v2; the log now says so,
  with the picture settings in use.
- **The 3dfx mirror box** (outside the cockpit) was checked and is already drawn at your screen's own
  resolution; `Anisotropic` now sharpens it too.

## Fixed

- **Alt+Enter did nothing during a race** on some PCs: the game keeps the key from its own window
  there. It is now also read directly, once a frame, so it switches between full screen and a window
  in races as in the menus.
- **The dash at the start of a race (widescreen):** for one frame it could be drawn
  at the wrong size before the cockpit was set up.
- **If the graphics card refused the cockpit mirror's restore pass,** the mirror's view was left over
  the forward view for that frame; the dash is now drawn over the glass instead (and the debug log
  says so once).

No original game bugs were fixed in this release.

## Known limitations

- **CRT filter:** tested at 3840x2160 and in a 1280x960 window on Windows 11, and on a 1920x1080
  screen in our Wine test harness; not on a real 1080p or 1440p monitor.
- **Settings are read when the game starts.** Change `nfs2glide.ini` with the game closed. (The debug
  build has keys that switch them during a race, for testing.)
- **Frame rates above 64** are not offered: the game makes 64 pictures a second at most.
- **Debug build only:** after Ctrl+Shift+1 has stepped to `VSync=2` on a PC where Windows does not
  allow tearing (so 2 works as 1), further presses do not reach `VSync=0`; restart the game.
- **From v6, still:** at 32:9, road lines and pieces of track at the far left and right appear a little
  late (the game only draws what a 4:3 view needs at that distance); the cockpit mirror's place is set
  when a race loads; no real 16:10, 21:9 or 32:9 monitor used for testing; slow race loading from a
  network drive (install on a local drive).
- **Windows 95 and 98:** none of the new settings (real 3dfx Glide draws the original picture), and
  not tested with v7 (see the top of these notes).

## Every change

- `nfs2glide.dll`:
  - `VSync=0` presents at once with tearing allowed when Windows offers it; `VSync=2` presents each
    frame as it comes on a variable refresh screen (the swap chain is made with tearing allowed when
    Windows offers it, checked once at start-up), and falls back to `VSync=1` otherwise. The display's
    refresh rate and the mode chosen are logged.
  - `FrameLimit` (60 the default, 64, or any value from 30 to 64; above 64 is taken as 64, below 30 as
    60), logged.
  - `RenderHeight` (0, or 480 and up): the render target is that many lines high at the screen's
    shape, scaled to the screen at present.
  - `CRT` and the `Crt*` tuning values: the CRT pass at present (its own shader file,
    `src/nfs2glide/crt_hyllian.h`, MIT; compiled at start-up, and if it does not compile the log says
    why and CRT stays off); `CRT=1` draws at 480 lines unless `RenderHeight` is set.
  - `IntegerScale`: the largest whole multiple of the picture that fits, centred, point sampled.
  - `Anisotropic`: in the shader, up to that many filtered samples along the long side of each
    pixel's footprint on the texture, with the detail level picked from the short side; only in the
    race view and the mirror box's 3D view, never on a 2D picture.
  - `FieldOfView`, read by `glide2x.dll` through a new export.
  - Alt+Enter also read with a key check once per frame while the game is in front (with a short
    guard against one press counting twice).
  - The log's `picture:` line: colour depth, anisotropic, CRT, whole multiples.
  - Debug build: Ctrl+Shift+1 to 7 switch `VSync`, `FrameLimit`, `RenderHeight`, `CRT`,
    `Anisotropic`, `FieldOfView` and `CockpitView` during a race, each logged.
- `glide2x.dll` (Windows 11 only):
  - `FieldOfView`: both projection scales of the one-player main view (horizontal and vertical,
    float and integer) multiplied by tan(45) / tan(angle / 2), before the widescreen factor; the
    zoom camera, the cockpit view, the mirror and split screen are left at the game's angle. The
    horizon fix past 45 degrees now follows the picture's edge from both, so it also covers a wide
    view on a 4:3 screen.
  - Widescreen cockpit: the dash is first drawn from the second cockpit frame, once the cropped
    cockpit is set up.
  - Cockpit mirror: a refused restore pass in `nfs2glide.dll` is handled (the mirror is left out for
    that frame, logged once).
  - Version text v7.
- `nfs2glide.ini`: `VSync` (0, 1 or 2), `FrameLimit=60`, `RenderHeight=0`, `Anisotropic=0`,
  `FieldOfView=90`, `CRT=0`, `IntegerScale=0`, with notes.
- `CRT-HYLLIAN-LICENSE.txt`: new, in the zips.
- README: Picture settings; the CRT filter's licence; v7 not tested on Windows 95 and 98.
- CHANGELOG: v6's entry dated (it still said "to be released").
- `nfs2snd.dll` and `nfs2input.dll`: no code change (version text only; the normal `nfs2input.dll` is
  byte-identical to v4.1's and v6's). `SDL3.dll` and `gamecontrollerdb.txt`: unchanged from v4.1.

## Files

| File | Contents | SHA-1 |
|---|---|---|
| `ultnfs2se-v7.zip` | Normal build, for playing | `1735ef5238c40dbd1601b8b307306ab8bbb88ad5` |
| `ultnfs2se-v7-debug.zip` | Debug build, for testing and bug reports | `69ff672b47373477e88cfa75f4587a2887a31a3e` |

Each zip holds `glide2x.dll`, `nfs2glide.dll`, `nfs2snd.dll`, `nfs2input.dll`, `SDL3.dll`,
`SDL3-LICENSE.txt`, `gamecontrollerdb.txt`, `gamecontrollerdb-LICENSE.txt`,
`CRT-HYLLIAN-LICENSE.txt`, `nfs2glide.ini`, `README.md` and `LICENSE`.

SHA-1 of each file, to check them after unzipping:

| File | Normal build | Debug build |
|---|---|---|
| `glide2x.dll` | `22324f3f171c1887c4a4ab4556df09a73698aed0` | `f34e74cc61c814549ec69b82db97fbcedfea755c` |
| `nfs2glide.dll` | `29f61a7bc0b5bb13314aa74b13bf00a7c461110c` | `af8bd5af6819742377b7021b1979c458ce9c70e9` |
| `nfs2snd.dll` | `0ee19d442ad0557077ad5437a60627ce95b8d89d` | `711fe260081991c478e50482636139746b0740ca` |
| `nfs2input.dll` | `fe177bf4848c8bf88d68a736e98621b9a215b45e` | `ebb9d0a3f0f270adeac1e3d32d800db6fa66e6f7` |
| `SDL3.dll` | `357b8e9e343bae63c78f904138554f7b1a64aef1` | the same |
| `gamecontrollerdb.txt` | `016addb4a67beb8254c5347522a0a04b8ab8d801` | the same |

Built from tag `v7` with the pinned toolchain in `build/BUILDING.md` (`ULT_VER="v7 (Release 7)"` for
the three Windows 11 DLLs); a rebuild gives the same SHA-1s. `SDL3.dll` and `gamecontrollerdb.txt`
are the same files as in v4.1.

## Tested on

- Windows 11 (26H2), Ryzen 7 9800X3D, GeForce RTX 5090, 3840x2160 at 120 Hz with G-Sync: every
  setting on Mystic Peaks (reverse, snow) in the Ford GT90. `VSync` 0, 1 and 2 (64.0 and 60.0 frames a
  second over whole minutes), `FrameLimit` 60 and 64, `RenderHeight` 480, 960, 1440 and the screen's,
  `CRT` at 4K (fitted and whole multiples) and in a 1280x960 window, `IntegerScale`, `Anisotropic`
  0 and 16 (the HUD, top bar and mirror frame pixel-identical with it on and off), `FieldOfView` 70,
  90 and 110 in the chase, bumper and cockpit views, the cockpit at 480 lines in both
  `CockpitView`s, Alt+Enter in a race, the pause menu and a restart.
- Wine 9.0 in the cloud test harness: a recorded Glide session (a race in the chase view) replayed
  into v6 and v7 gives byte-identical pictures, with `Widescreen=0` and with the default settings;
  `FieldOfView=110` with `Anisotropic=16` at 16:10, 16:9, 21:9, 32:9 and 4:3; the CRT filter on a
  1920x1080 screen; every debug key.
- Not tested on Windows 95 or 98 (see the top of these notes).
