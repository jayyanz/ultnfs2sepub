# ultnfs2se v6: widescreen for Need for Speed II SE (3dfx)

**Windows 95 and 98: v6 is not tested there.** Its new features are for Windows 11 only, and on
Windows 95 and 98 the game should run as with v4.1, but no Windows 98 test was run for this release.
If you have any problem with v6 on Windows 95 or 98, use
[v4.1 (now 0.4.1)](https://github.com/jayyanz/ultnfs2sepub/releases/tag/0.4.1), the last release tested there.

On Windows 11 the game now fills a wide screen. Races are drawn Hor+: the middle of the picture is
the original 4:3 view, with more of the world to each side, so nothing is stretched or cut off. The
HUD keeps its original shape, the cockpit view is drawn across the whole width (or 4:3, if you
prefer), and the cockpit's rear-view mirror is drawn at the screen's own resolution. Menus, loading
screens and movies stay 4:3 with black side bars. On Windows 95 and 98, with a real 3dfx card, the
picture stays 4:3.

Same install as before: copy everything in the zip into the game folder over the old files. This
release adds settings to `nfs2glide.ini`: if you changed yours, copy the new lines into it (or take
the new file and set your changes again). None of the game's files are changed: delete our files to
go back to the original game.

Release 5 (Windows 98 OpenGL) is still to come and keeps its number, so this release goes from v4.1
to v6.

## What's new (Windows 11)

### Widescreen races

- **Hor+ on any wide screen or window,** on by default: 16:10, 16:9, 21:9, 32:9 or any shape in
  between. The game still works in its own 640x480 screen, so its own tests for what is on screen
  are unchanged; our wrapper widens the view and draws it across the whole width with square
  pixels. Every camera view, the cockpit included.
- **`Widescreen=0`** in `nfs2glide.ini` gives the original 4:3 picture with black side bars, as in
  v4.1.
- **The horizon** (the far hills and the sky backdrop) reaches both edges of the picture; the
  original only draws it as wide as a 4:3 screen needs. This includes Proving Grounds' storm sky,
  which the game draws flat.
- **Pictures the game sizes on the screen keep their shape:** the start countdown lights and other
  flat 2D pictures drawn inside the 3D view, and all the weather (rain streaks, snowflakes and the
  drops that land on the screen).
- **Alt+Enter** between full screen and a window keeps the right shape: the picture is laid out
  again at once. The window keeps its set size (`Width` and `Height`, 1280x960 by default, which is
  4:3); for wide races in a window, start with `Windowed=1` and a wide size such as 1600x900.
- **Screenshots** (Page Down) save the whole picture at its own shape.

### HUD

- **The top bar runs across the whole width.** The timer, position and lap boxes widen with it;
  their text, the OMEGA logo and the box edges keep their size and shape.
- **The record box and the track map sit in the bottom corners** of the wide picture, and the 3dfx
  mirror box (outside the cockpit, and in the cockpit for the Ford Indigo, and the Mustang at 21:9
  and wider) under the right end of the top bar.
- **`HudScale`** in `nfs2glide.ini` sizes the HUD: 1.0 is the original size, 0.75 smaller, 1.25
  larger (0.25 to 2.0; a value outside that range gives 1.0), in 4:3 too.

### Cockpit view

- **`CockpitView`** in `nfs2glide.ini` has two choices:
  - **`cropped`** (the default): the dash is drawn across the whole width, at its own shape. Being
    wider than the screen it is also taller, so it is cropped at the top and bottom, with the horizon
    kept at its original height so the road meets the dash where it did.
  - **`4:3`**: the cockpit view is drawn 4:3 with black side bars, as the original, with the HUD and
    mirror as on a 4:3 screen. The other camera views stay wide.
- **The rear-view mirror at full resolution,** in widescreen and in 4:3: the mirror's view is kept to
  the glass on the graphics card at the screen's own resolution, instead of through a 640x480 copy.
  Sharp mirror edges; no line beside the Ferrari F50's mirror and no see-through edges on the mirror
  frames, which the copy showed once the cockpit was widened. The McLaren F1's second mirror and the
  F50's extra glass are done the same way.
- **The mirror is kept clear of the top bar.** In the cropped cockpit the top of the dash can be
  above or under the top bar. For each car and screen shape the mirror (frame and glass together) is either
  left where the art has it or moved down just clear of the bar, chosen by looking at every car at
  16:10, 16:9 and 21:9 (wider screens use the 21:9 choice). The Ford GT90's mirror is moved by its
  frame, so its mounting arms still run up under the bar. The Ford Mustang's mirror is part of its
  pillar art and cannot move; at 21:9 and wider, where it is hidden, the game's usual 3dfx mirror box
  is shown instead, as for the Ford Indigo. `MirrorBelowHud=0` in `nfs2glide.ini` leaves every
  mirror where the art has it.

### Other screens

- **Split screen:** both views Hor+ across the whole width; each player's HUD in their own half.
- **Replays** and the **pause screen**: the race across the whole width, the pause menu in the
  middle at its own shape.
- **Menus and loading screens:** 4:3 with black side bars.
- **Movies:** the game's movies are full 4:3 pictures (not letterboxed), so they play 4:3 with side
  bars.

## Fixed

- **A thin line of the picture behind the HUD's top bar** (a strip of sky between the bar's panels
  and their dark outline), in 4:3 too: our wrapper drew Glide's lines half a pixel away from the row
  a 3dfx card fills. Lines are now drawn over exactly that row, which also brings the HUD's outlines
  and the map's lines closer to a real Voodoo's picture.
- **The cockpit mirror's surroundings looked softer** than the scene round them at high resolutions
  (the 640x480 copy): now at full resolution (above).

No original game bugs were fixed in this release.

## Known limitations

- **Edges of very wide screens:** at 32:9, road lines and pieces of track at the far left and right
  appear a little late, most visibly into hairpins: the game only draws what a 4:3 view needs at
  that distance. To be dealt with in a later release (draw distance).
- **The mirror's place is set when a race loads.** After changing the window's shape in a race
  (Alt+Enter), the mirror keeps its place until the next race.
- **Tested on a 16:9 screen only** (3840x2160), with the other shapes shown letterboxed or
  pillarboxed by a test key in the debug build; not on a real 16:10, 21:9 or 32:9 monitor.
- **HUD layout:** placed automatically; no settings for moving each part (planned with the options
  menu).
- **Slow race loading from a network drive:** each race load copies the track's music into
  `temp.mus` and reads the game's files in thousands of small pieces (the original game's way); on a
  network drive that can take up to a minute. Install the game on a local drive.
- **Windows 95 and 98:** no widescreen (real 3dfx Glide draws the original 4:3 picture), and not
  tested with v6 (see the top of these notes).

## Every change

- `glide2x.dll` (Windows 11 only unless stated):
  - Widescreen: tells `nfs2glide.dll` which part of the picture each draw belongs to (main view,
    mirror view, HUD, map, cockpit, menus and 2D, split screen HUD), through new exports of
    `nfs2glide.dll` found at run time; widens the game's horizontal projection by the screen shape at
    the game's view set-up, split screen and zoom camera calls (13 hooks, each checked against the
    original bytes); widens the horizon ring past 45 degrees; in the cropped cockpit, moves the view's
    projection centre and clip area to match the dash drawn across the width.
  - Weather: the game's screen quad routine (rain streaks, snowflakes, drops on the screen) is drawn
    through a wrapper that tells `nfs2glide.dll` to keep their 4:3 shape (the routine's table entry,
    checked before it is changed).
  - `CockpitView=4:3`: the cockpit view keeps the game's 4:3 projection and is drawn in the 4:3 box.
  - Cockpit mirror: the save and restore of the forward view round the mirror are done by
    `nfs2glide.dll` at full resolution, from a mask of the glass built from the dash art; per car and
    screen shape the mirror frame is moved clear of the top bar, or (the Mustang at 21:9 and wider)
    replaced by the 3dfx mirror box. The dash and the cockpit mirror's view are never scaled with the
    HUD. On Windows 95 and 98 the mirror works as in v4.1 (through the 640x480 copy).
  - Debug build: the render pool's peak per race and the mirror's placement for each race in
    `ultnfs2se.log`; the time each race load spends opening, reading and writing files.
- `nfs2glide.dll`:
  - The wide render path: the render target at the window's own shape; main view across the whole
    width; the HUD's top bar stretched by sections, its corners anchored, `HudScale`; cockpit art
    across the width, dropped down; menus, 2D, loading screens and movies in a centred 4:3 box;
    split screen per half; the picture laid out again from the window's real size at Alt+Enter (it
    used the window size from the ini even in full screen).
  - Flat pictures drawn over the 3D view (after its first triangle in depth) go in the 4:3 box; the
    weather quads, the rain streaks and the screen drops keep their 4:3 shape.
  - `CockpitView=4:3`: a frame of the cockpit view is drawn wholly in the 4:3 box, with the 4:3 HUD
    layout.
  - Native-resolution cockpit mirror (GPU copy and a masking pass).
  - Glide lines drawn over the row a 3dfx card fills.
  - Debug build: each 2D picture moved out of the main view logged; **Page Up** steps the picture
    through test shapes (the window's own, 16:10, 16:9, 21:9, 32:9, 4:3) for testing on one screen;
    `CockpitRaise` (0 to 100, the cropped cockpit's eye position) for testing.
- `nfs2glide.ini`: `Widescreen=1`, `HudScale=1.0`, `CockpitView=cropped` and `MirrorBelowHud=1`, with
  notes.
- README: Widescreen; Windows 95 and 98 not tested with v6; install on a local drive; known
  limitations.
- Tests (development repository): the emulator used by the game tests answers `GetModuleHandleA`.
- `nfs2snd.dll` and `nfs2input.dll`: no code change (version text only; the normal `nfs2input.dll` is
  byte-identical to v4.1's). `SDL3.dll` and `gamecontrollerdb.txt`: unchanged from v4.1.

## Files

| File | Contents | SHA-1 |
|---|---|---|
| `ultnfs2se-v6.zip` | Normal build, for playing | `f0515a6b7e99d7384756b75a8d7e73e0dab67e9e` |
| `ultnfs2se-v6-debug.zip` | Debug build, for testing and bug reports | `fbead880c10b2706ff6f86bb0d74726a37be9cdf` |

Each zip holds `glide2x.dll`, `nfs2glide.dll`, `nfs2snd.dll`, `nfs2input.dll`, `SDL3.dll`,
`SDL3-LICENSE.txt`, `gamecontrollerdb.txt`, `gamecontrollerdb-LICENSE.txt`, `nfs2glide.ini`,
`README.md` and `LICENSE`.

SHA-1 of each file, to check them after unzipping:

| File | Normal build | Debug build |
|---|---|---|
| `glide2x.dll` | `89a60b97e71233e05133de47adeb9d6f523991f0` | `0e58d4cc751665936e3665e94252ec96ad4bdb67` |
| `nfs2glide.dll` | `3a33488954fb1aec6d8fe28220bf7cc3c4d5bb25` | `5b2b4e9a805977f8cdfe795b9d61ade3bd40c999` |
| `nfs2snd.dll` | `1da28b960243bdf9331943673777d92ef38b6f58` | `21d6a46f6f3ca43c6004bc543da2204aa9b27b99` |
| `nfs2input.dll` | `fe177bf4848c8bf88d68a736e98621b9a215b45e` | `5922955a2aba5d0a8e5ea8bd74b46100219496e4` |
| `SDL3.dll` | `357b8e9e343bae63c78f904138554f7b1a64aef1` | the same |
| `gamecontrollerdb.txt` | `016addb4a67beb8254c5347522a0a04b8ab8d801` | the same |

Built from tag `v6` with the pinned toolchain in `build/BUILDING.md` (`ULT_VER="v6 (Release 6)"` for
the three Windows 11 DLLs); a rebuild gives the same SHA-1s. `SDL3.dll` and `gamecontrollerdb.txt`
are the same files as in v4.1.

## Tested on

- Windows 11 (26H2), Ryzen 7 9800X3D, GeForce RTX 5090, 3840x2160: all 12 cars in the cockpit at
  16:10, 16:9, 21:9 and 32:9 (the shapes shown on the 16:9 screen by the debug build's test key);
  all 8 tracks at 32:9; split screen; a replay; rain on Proving Grounds and snow on Mystic Peaks at
  every shape; night races.
- Windows 11 on a handheld (Ryzen Z1 Extreme, 1920x1080): the HUD, the cockpit mirror and rain.
- Wine 9.0 in the cloud test harness: every shape from 4:3 to 32:9, the cockpit at 16:10, 16:9 and
  21:9, split screen, the pause menu, `CockpitView`, `HudScale` and `Widescreen=0`; a recorded Glide session
  replayed with `Widescreen=0` gives the same pictures as v4.1 (a race in the chase view), apart
  from the line fix above.
- Not tested on Windows 95 or 98 (see the top of these notes).
