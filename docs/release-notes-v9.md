# ultnfs2se v9: an options menu for Need for Speed II SE (3dfx)

**Windows 95 and 98: v9 is not tested there.** Its new features are for Windows 11 only, and on
Windows 95 and 98 the game should run as with v4.1, but no Windows 98 test was run for this release
(or for v6 to v8). If you have any problem with v9 on Windows 95 or 98, use
[v4.1 (now 0.4.1)](https://github.com/jayyanz/ultnfs2sepub/releases/tag/0.4.1), the last release tested there.

On Windows 11 every setting is now in the game's own options menu, drawn and worked like the game's
own pages: no more editing `nfs2glide.ini` with the game closed (you still can). Night is a choice on
the track page, a saved replay remembers whether it was at night, and both cockpit views are in the
camera cycle, with the last view you used kept for the next race.

**The default picture does not change.** With the menu not used, v9 draws what v8 did, apart from
the cockpit views and the fixes below.

Same install as before: copy everything in the zip into the game folder over the old files. Your own
`nfs2glide.ini` can stay: the menu writes the settings it needs into it. None of the game's files
are changed: delete our files to go back to the original game.

## What's new (Windows 11)

### Options menu

- **Options, graphics:** after the game's own items, **display...**, **picture...** and **world
  detail...**
  - **Display:** screen (full screen or window), window size, widescreen, render height, vsync and
    **apply**; frame limit, HUD size, mirror below HUD.
  - **Picture:** CRT filter, whole pixels, anisotropic filter, field of view.
  - **World detail:** draw distance, track detail, AI car detail, mirror detail, mirror distance, fog.
- **Options, controls:** after the game's own items, **rumble**.
- Keyboard, mouse and controller (bottom button selects, right button back), DONE, CANCEL and Esc,
  as on the game's own pages.
- **Most settings change at once** (behind the menu, or from the next race for the race-only ones);
  DONE saves them, CANCEL and Esc put them back.
- **Screen, window size, widescreen, render height and vsync** change on **apply** (or DONE): the new
  picture is shown with **KEEP THESE SETTINGS?** and a 15 second countdown. **keep** saves them;
  **revert**, Esc or the countdown running out puts the old ones back. A setting the PC cannot use
  goes back at once, with a message.
- **Steps:** HUD size 0.5 to 2.0 by 0.25, field of view 70 to 110 by 5, draw distance 1.0 to 2.0 by
  0.25, mirror distance 1.0, 2.5, 5.0 and 10.0, anisotropic off, 2, 4, 8 and 16, render height the
  screen's own and heights below it, window size 4:3 sizes that fit the desktop. A value typed in by
  hand between steps shows as the nearest step and is only written back if you change it.
- **`nfs2glide.ini` stays the one place for settings:** the menu reads and writes it, keeps your
  comments and other lines, and writes only the settings you changed. The `Crt*` tuning keys and the
  debug keys stay ini only. The game's own `config.dat` is not touched.
- **Safe mode:** hold **Shift** while the game starts. That run uses full screen at the screen's size,
  widescreen on and vsync on; `nfs2glide.ini` is not changed. Only those display settings are reset:
  picture and world detail settings (the CRT filter, for example) stay as saved, so with the display
  settings already at their defaults safe mode looks the same as a normal start.

### Night

- **Night on the location (track) page**, under laps: with it on, every race is at night, as if N
  were held while it loads (kept in `nfs2glide.ini` as `Night`). Holding N still works.
- **A saved replay remembers whether it was at night.** Saving `replay001.rpy` also writes
  `replay001.ini` next to it (`[replay]` `Night=0` or `1`); viewing that replay reads it, after a
  restart too; deleting the replay deletes it. EA's replay file is not changed, so replays still
  play in the original game. Replays saved before v9 play by day, as before.

### Cockpit views

- **Both cockpit views in the camera cycle** on a wide screen: bumper, chase, far chase, cockpit 4:3,
  cockpit cropped, then bumper again (backwards the other way round). At 4:3, in split screen and
  without `nfs2glide.dll`, the game's own cycle.
- **Each cockpit view has its own mirror place:** the 4:3 view where the cockpit art has it, the
  cropped view moved clear of the top bar where `MirrorBelowHud=1` moves it. For the Ford Mustang at
  21:9 and wider, the cropped view keeps the game's 3dfx mirror box and the 4:3 view shows the
  cockpit's own mirror.
- **The last view is kept:** the next race (and the next game) starts in the camera view you last
  used, the cockpit included; which cockpit view is kept in `nfs2glide.ini` as `CockpitView`.
  `CockpitView` is no longer a setting to choose: the camera key does that.

## Fixed

- **Races never started in the cockpit view.** The game keeps the last camera view between races
  (in `HUDCON.DAT`), but the 3dfx version, which had no cockpit, took a saved cockpit view as the
  bumper view. Windows 11 only.
- **Ford Mustang at 21:9 and wider, cropped cockpit view: the cockpit roof covered the top of the 3dfx
  mirror box** (since v6). The mirror box's picture is now kept and drawn over the cockpit art.

## Known limitations

- **Replays keep the game's own cameras:** the cockpit views are not among them.
- **The menu's words are English**, whatever the game's language.
- **From v6 to v8, still:** the cockpit mirror's places are set when a race loads (after changing the
  window's shape in a race, right again from the next race); no real 16:10, 21:9 or 32:9 monitor used
  for testing; slow race loading from a network drive (install on a local drive); far scenery across
  open water at night at `DrawDistance=2.0`; the game's own track gaps; split screen keeps the game's
  draw distance and mirror.
- **Windows 95 and 98:** no options menu (the game's own pages, as before) and none of the Windows 11
  settings; not tested with v9 (see the top of these notes).

## Every change

- `glide2x.dll` (Windows 11 only; checked against the game's own code before anything is changed,
  and left alone if it does not match):
  - Options menu: our words merged into the game's text table after each load (the game frees its own
    buffer: `0x41b78e`, `0x41b74f`, `0x41b632`); our copies of the graphics, controls and location
    pages with new sub-pages, reached through the options and main menu items (`0x4d1908`,
    `0x4d18f4`, `0x4d1d24`) and the page handler's compares of those pages (`0x40c1ec`, `0x40c1e0`,
    `0x40c53c`, `0x40c6ed`, `0x40c8f8`, `0x40cdbf`); hooks on the page engine's handler call
    (`0x40f65c`) and on its item code and key read (`0x4102e7`, `0x4102c8`) for apply, the countdown
    and saving. The graphics and controls pages stay the game's own when `nfs2glide.dll` or
    `nfs2input.dll` is missing. All our words in one place (`src/menu_text.h`).
  - Night from the location page, read at race load as N held.
  - Replays: saving (`0x409977`), viewing (`0x4097cb`) and deleting (`0x40986d`) a replay also write,
    read and delete its night side file through `nfs2glide.dll`.
  - Cockpit views: the camera key's two steps (`0x449a8e` next, `0x449a6a` previous) through our
    routine, which keeps the cockpit for one more press and switches `nfs2glide.dll`'s cockpit view;
    the game's check of the saved camera view at race start (`0x457beb`) takes the cockpit too; the
    cockpit view written to `nfs2glide.ini` at race end when it changed.
  - Cockpit mirror: both places built at race load (both glass areas cut out of the dash, with the
    dash's own pixels drawn over the one not in use), each with its own frame, view and native
    resolution mask, switched with the view. Where the cropped view keeps the 3dfx mirror box (the
    Mustang at 21:9 and wider), the box's picture is saved before the dash is drawn and put back over
    it (`nfs2glide_box_keep`).
  - Menu keys: the pointer the game puts on a chosen item lands inside our CANCEL-type items too
    (`0x4223b9`: the game's 46-pixel step is for its own longer "CANCEL" word), so **revert** on the
    countdown page takes Enter from the keyboard and the controller; the countdown's tick leaves the
    pointer where the mouse left it.
  - The menus read the controller stick once per clock tick (since v4 on every turn of the menu loop,
    tens of thousands of times a second, which made our pages slow to answer keys).
  - Version text v9.
- `nfs2glide.dll`:
  - `nfs2glide_setting`: reads, sets (applied at once, as Alt+Enter and the debug keys do), stages
    and saves each setting, for the menu.
  - `nfs2glide_replay_night`: the replay side files.
  - `nfs2glide_box_keep`: saves and puts back the 3dfx mirror box's picture around the cockpit art.
  - Safe mode (Shift held at start).
  - `Night` read from `nfs2glide.ini`.
  - Debug build: `NFS2_MENU_REFUSE=<setting>` in the environment makes that setting's change fail,
    to test the fall back.
- `nfs2input.dll`: `nfs2input_rumble` export, so the menu can switch rumble.
- `nfs2glide.ini`: notes on the menu and safe mode; `Night=0`; `CockpitView` and `MirrorBelowHud`
  notes for the two cockpit views.
- README: Options menu; cockpit views; night on the location page and replay side files; v9 not
  tested on Windows 95 and 98.
- `nfs2snd.dll`: no code change (version text only).

## Files

| File | Contents | SHA-1 |
|---|---|---|
| `ultnfs2se-v9.zip` | Normal build, for playing | `6ebaa11b6cfc7feed1836da116054db5459509b6` |
| `ultnfs2se-v9-debug.zip` | Debug build, for testing and bug reports | `0fd7729555f23fd7723bd1cbc8fc87d6f69b0f9c` |

Each zip holds `glide2x.dll`, `nfs2glide.dll`, `nfs2snd.dll`, `nfs2input.dll`, `SDL3.dll`,
`SDL3-LICENSE.txt`, `gamecontrollerdb.txt`, `gamecontrollerdb-LICENSE.txt`,
`CRT-HYLLIAN-LICENSE.txt`, `nfs2glide.ini`, `README.md` and `LICENSE`.

SHA-1 of each file, to check them after unzipping:

| File | Normal build | Debug build |
|---|---|---|
| `glide2x.dll` | `399459a672783a32e3acfa11497c7598565ea565` | `1fb94cf8c0ceb38e4c3bfd6a6eb620c3fea52a87` |
| `nfs2glide.dll` | `1120f99aedd9694d84b2ddb28869f74557048bb7` | `16fed11f130ae72e23b28007c1913c6cc95f8b35` |
| `nfs2snd.dll` | `3acea0d29dca07d3364e7b820b32370924f143b6` | `8c2aefeea88350376a0e3502efdd967b39d37d07` |
| `nfs2input.dll` | `02dd410fb1b44c47ae79a90df17d675727e3184e` | `656fe4cf065a28885a2eca9a5c7f66d116e95ece` |
| `nfs2glide.ini` | `419cd3573073ef45e2c07a3b102d857d0c5c882a` | the same |
| `SDL3.dll` | `357b8e9e343bae63c78f904138554f7b1a64aef1` | the same |
| `gamecontrollerdb.txt` | `016addb4a67beb8254c5347522a0a04b8ab8d801` | the same |

Built from tag `v9` with the pinned toolchain in `build/BUILDING.md` (`ULT_VER="v9 (Release 9)"` for
the three Windows 11 DLLs); a rebuild gives the same SHA-1s. `SDL3.dll` and `gamecontrollerdb.txt`
are the same files as in v4.1.

## Tested on

- **Windows 11** (build 26300, 26H2), Ryzen 7 9800X3D, NVIDIA RTX 5090, 3840x2160 at 120 Hz: the
  options menu with keyboard, mouse and an Xbox controller, apply, keep, revert and time out, safe
  mode, night from the location page and replays with their side files, both cockpit views with 11
  of the 12 cars at 16:9 and 21:9 (screen shapes by the debug build's Page Up; the Ford Indigo,
  which has no cockpit mirror, not raced), the last view kept between races and runs. Debug build
  of the release candidates.
- **Windows 11** (26H2), AMD Ryzen Z1 Extreme handheld, 1920x1080: the menu with keyboard, mouse and
  controller, display settings in a window and full screen, the nine camera views cheat with both
  cockpit views, a night race and its replay, a split screen night race and its replay. Debug build.
- **Wine 9.0** (Linux): the menu with the game set to French (our words in English, the game's in
  French).
- Earlier tests of the unchanged parts as in the v8 notes. Not tested on Windows 95 or 98, or on a
  real 16:10, 21:9 or 32:9 monitor.
