# ultnfs2se: cockpit view, night driving, widescreen, picture settings, world detail, an options menu and Windows 11 support for Need for Speed II SE (3dfx)

Need for Speed II Special Edition (1997) shipped with two versions of the game: a software-rendered
one (`NFS2SEN.EXE`) with a full cockpit view, and a 3dfx Glide one (`NFS2SEA.EXE`) without it. This
project brings the software version's cockpit to the 3dfx version: the dashboard, steering wheel,
working needles, gear readout, digital dash and the rear-view mirror in the dash glass, for every car.
It also brings the software version's hidden night driving (hold N while a race loads), and runs the
3dfx version on Windows 11, with no 3dfx card, through its own Glide wrapper, with modern gamepads
(separate triggers, plug in at any time, rumble), widescreen races on any wide screen, and picture
settings: vsync off or variable refresh, the game's own 480 lines or a CRT monitor filter, sharper
textures and a wider or narrower view. The track is drawn twice as far by default, with settings for
the track's, the other cars' and the mirror's detail and for the fog. On Windows 11 all of these
settings are in the game's own options menu, night is a choice on the track page, and both cockpit
views are in the camera cycle. **v9 is not tested on Windows 95 and 98:** use v4.1 there if anything
goes wrong (see Requirements).

The game is long out of sale and depends on car manufacturer licences, so a re-release is unlikely. This
project is about preservation: keeping the best version of the game playable on the hardware it was made for.

**Unofficial.** Not affiliated with or endorsed by Electronic Arts. You need your own copy of the
game. No EA code, data or art is included in this project or its downloads.

## Screenshots

Taken on Windows 11 with v8.

![Night race in the rain, chase view, 32:9](docs/screenshots/night-chase-32x9.jpg)
*Night race in the rain, chase view, on a 32:9 screen.*

![Cockpit view at night with the CRT filter, 4:3](docs/screenshots/cockpit-night-4x3-crt.jpg)
*The cockpit view on the 3dfx version, at night, with the CRT filter, at 4:3.*

![Cockpit view at night with the CRT filter, 16:9](docs/screenshots/cockpit-night-16x9-crt.jpg)
*The same cockpit in widescreen, 16:9, with the rear-view mirror in the dash glass.*

![Two-player split screen, 32:9](docs/screenshots/split-screen-32x9.jpg)
*Two-player split screen on a 32:9 screen.*

![Low in-car view through a tunnel, 16:9](docs/screenshots/bumper-view-16x9.jpg)
*Low in-car view at 16:9, with the mirror box at the top right.*

## Requirements

One package works on both platforms: our `glide2x.dll` checks which Windows it is running on.

### Windows 11

- Windows 11 (Windows 10 is untested), with a graphics card that supports Direct3D 11 (feature level
  10.0 or later; any card from the last fifteen years or so). No 3dfx card or Glide driver needed.
- Your own Need for Speed II SE disc (the SE edition), copied by hand (see Install on Windows 11).
  Its `NFS2SEA.EXE` is the supported exe: 975,360 bytes, SHA-1
  `b71687d01966171bcdd5d653a9beaaf028fc1e2d`.

### Windows 95 and 98

**v9 is not tested on Windows 95 and 98.** Its new features (widescreen in v6, the picture settings
in v7, world detail in v8, the options menu in v9) are for Windows 11 only, and on Windows 95 and 98
the game should run as with v4.1, but no Windows 98 test was run for v6 to v9. If you have any
problem with v9 on Windows 95 or 98, go back to
[v4.1 (now 0.4.1)](https://github.com/jayyanz/ultnfs2sepub/releases/tag/0.4.1), the last release tested there:
copy its `glide2x.dll` over ours.

- Windows 95 or 98 (v4.1 tested on Windows 98 SE).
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

## Install on Windows 11

EA's 1997 installer is not used on Windows 11: you copy the game from your own disc by hand. Nothing
else is needed (no registry entries, no disc in the drive afterwards).

1. Make a game folder, for example `C:\Games\Need for Speed II SE`. Avoid `C:\Program Files`: Windows
   protects it and quietly redirects a 1997 program's saves (and our debug logs) somewhere else. Use a
   local drive: from a network drive each race takes much longer to load, as the game reads and
   writes its files in thousands of small pieces.
2. From the root of your Need for Speed II SE disc, copy these into the game folder:
   - the `FEDATA` and `GAMEDATA` folders (about 550 MB);
   - the files `NFS2SEA.EXE`, `EACSND.DLL` and `DSETUP.DLL`;
   - the file `INSTALL.NFS`, then rename the copy in the game folder to `INSTALL.WIN`.
3. Clear the read-only flag the files kept from the CD, or the game cannot save its settings and lap
   records, and closes when it tries to play a movie (see Settings and records not saving, below). In
   a Command Prompt, with your own folder:

       attrib -r "C:\Games\Need for Speed II SE\*" /s /d

4. Download `ultnfs2se-v9.zip` from the release and copy everything in it into the game folder:
   `glide2x.dll`, `nfs2glide.dll`, `nfs2snd.dll`, `nfs2input.dll`, `SDL3.dll`, `SDL3-LICENSE.txt`,
   `gamecontrollerdb.txt`, `gamecontrollerdb-LICENSE.txt`, `CRT-HYLLIAN-LICENSE.txt`, `nfs2glide.ini`,
   and this `README.md` and `LICENSE`. Leave EA's `EACSND.DLL` where it is.
5. Start `NFS2SEA.EXE` (make a shortcut to it if you like). In a race, press **C** to change the
   camera view: the cockpit view is now one of the views.

A game folder already installed on Windows 95 or 98 can also be copied to the Windows 11 PC instead of
steps 1 to 3 (copy the disc's `FEDATA` and `GAMEDATA` into it too, as in Playing without the disc).

The game opens borderless full screen on your desktop, with vsync. Races fill a wide screen (see
Widescreen, below); menus and loading screens are 4:3 with black side bars. To play in a window
instead, set `Windowed=1` in `nfs2glide.ini`, or press Alt+Enter at any time. The window keeps its
set size: `Width` and `Height` when the game starts with `Windowed=1`, otherwise 1280x960 (4:3). For
wide races in a window, start with `Windowed=1` and a wide size such as 1600x900. **Page Down** saves
a screenshot as a PNG in a `screenshots` folder in the game folder. The game runs at 60 frames a
second, as on a 3dfx card; vsync, frame rate and the other picture settings are in Picture settings,
below.

Windows Defender, SmartScreen and other antivirus: the files are not signed. Microsoft Defender found
nothing in the release files when tested. Windows may show "Windows protected your PC" (SmartScreen)
the first time, because the download is new and little known: choose **More info**, then **Run
anyway**, after checking the SHA-1s against the release notes. Other antivirus programs sometimes
flag game patches that change a program in memory, as ours does; if yours removes a DLL, check its
SHA-1 and add the game folder as an exception. Never turn your antivirus off to install this.

Also on Windows 11 only:

- **Alt+F4** quits the game at once (the original ignores it on Windows 11).
- **Caps Lock, Num Lock and Scroll Lock** are left as you set them. The original game switches them
  on or off for the whole PC when it starts; it does not need them.
- **The mouse in the menus** should no longer stutter or stop with a fast (1000 Hz) gaming mouse
  (fixed from the game's code; not tested with such a mouse).
- **Modem, serial link and network play are not offered** (see Multiplayer, below).

## Widescreen (Windows 11)

On a screen or window wider than 4:3, races fill the whole width. They are drawn Hor+: the middle of
the picture is the original 4:3 view, with more of the world to each side, so nothing is stretched
or cut off. Any shape works: 16:10, 16:9, 21:9, 32:9 and anything in between. Every camera view,
split screen, replays and the pause screen behind the menu are wide; menus, loading screens and the
movies stay 4:3 with black side bars. The settings are in `nfs2glide.ini`:

- **`Widescreen=0`**: the original 4:3 picture with black side bars, as in v4.1.
- **`HudScale`**: the size of the race display (the top bar, the record box and the map). 1.0 is
  the original size, 0.75 smaller, 1.25 larger (0.25 to 2.0; a value outside that range gives
  1.0). On a wide screen the top bar runs
  across the whole width (its timer, position and lap boxes widen; the text keeps its shape) and the
  record box and map sit in the bottom corners.
- **Two cockpit views:** on a wide screen the camera key (C) steps through both, after the far chase
  view: the cockpit **4:3**, drawn with black side bars as the original, then the cockpit
  **cropped**, the dash across the whole width at its own shape (being wider than the screen it is
  also taller, so it is cropped at the top and bottom; the horizon stays at its original height).
  The other camera views stay wide. At 4:3 there is one cockpit view, as before. The game starts
  each race in the view you last used, the cockpit included (the original went back to the
  bumper view after a cockpit race), and the cockpit view you last used is kept in
  `nfs2glide.ini` as `CockpitView` (`4:3` or `cropped`).
- **`MirrorBelowHud`**: on a wide screen the cockpit's rear-view mirror can sit above or under the
  top bar.
  `1` (the default) moves it down clear of the bar for the cars and screen shapes where that is
  needed (chosen car by car) in the cropped cockpit view; the 4:3 cockpit view always has it
  where the art does. `0` leaves every mirror where the cockpit art has it. The Ford Mustang's
  mirror is part of its pillar art and stays put; at 21:9 and wider, where it is hidden in the
  cropped view, the game's usual 3dfx mirror box is shown there instead.

The cockpit's rear-view mirror is drawn at your screen's own resolution, in widescreen and in 4:3.
On Windows 95 and 98, with a real 3dfx card, the picture stays 4:3.

## Picture settings (Windows 11)

In the options menu (see Options menu) and in `nfs2glide.ini`; each one's default keeps the picture
as it was before v7.

- **`VSync`**: `1` (the default) waits for the screen's refresh, with no tearing. `0` turns vsync off
  (the picture may tear). `2` is for G-Sync and FreeSync screens: the screen shows each frame as it
  comes, with no tearing and no wait (turn variable refresh on for windowed games in your graphics
  driver or in Windows' display settings). On a screen without variable refresh `2` can tear, as
  `0` does; on a PC where Windows does not allow it, `2` works as `1` (the debug log says which).
- **`FrameLimit`**: the most frames a second, `60` (the default) or `64` (other values from 30 to 64
  also work). The game itself runs 64
  steps a second, so 64 shows every one: smoothest with `VSync=2` on a G-Sync or FreeSync screen. On
  a 60 Hz screen keep 60.
- **`RenderHeight`**: how many lines the game is drawn at before it is scaled to your screen. `0` (the
  default) draws at your screen's own height; `480` is the game's own resolution (853x480 on a 16:9
  screen), smoothed when scaled up; `960` or `1440` sit between.
- **`CRT`**: `1` shows the game through a CRT monitor filter, scanlines and a phosphor mask, at the
  game's own 480 lines (unless `RenderHeight` says otherwise), so it looks as the original did on a
  CRT monitor. Widescreen stays on, and the picture is fitted to your screen's height. The mask
  suits the screen: a slot mask above 1440 lines, a fine shadow mask up to 1440. The filter is
  Hyllian's CRT shader, used under the MIT licence (`CRT-HYLLIAN-LICENSE.txt`), with the shader's own
  default values. For tuning only, `CrtScanlines`, `CrtMask`, `CrtBeamMin`, `CrtBeamMax`, `CrtBoost`,
  `CrtGammaIn`, `CrtGammaOut`, `CrtLayout` and `CrtFilter` can be added under `[glide]`; they are not
  checked, so leave them out unless you know the shader.
- **`IntegerScale`**: `1` scales the picture by whole multiples only (sharp, even pixels; black borders
  where the screen is not a whole multiple of it). Most useful with `RenderHeight=480` or `CRT=1`.
- **`Anisotropic`**: sharpens the road and walls where they are seen at a shallow angle, in the race
  view and the mirror box. `0` (the default) is off; `2` to `16` (usually `2`, `4`, `8` or `16`) take
  that many samples at most (8 is plenty). The HUD, map, menus and the cockpit are never changed by it.
- **`FieldOfView`**: the race view's angle across a 4:3 picture, in degrees: `90` (the default) is
  the game's own, `70` to `110` narrower or wider (a value outside that range gives 90). A wide screen
  adds to the sides as usual. The cockpit view (its art and road meet at the game's angle), the zoom
  camera, the mirror and split screen keep the game's angle.

The picture is drawn in 32-bit colour, as since v2 (the original's 16-bit colour banding and dither
are gone).

## World detail (Windows 11)

In the options menu (see Options menu) and in `nfs2glide.ini`. Of the settings, only `DrawDistance`
changes the game's picture by default.

- **`DrawDistance`**: how far the track is drawn, as a multiple of the game's own distance (500 units
  by day): `1.0` to `2.0`, `2.0` the default (about 1,000 units); `1.0` is the original. The extra
  distance fades into each track's own fog, and the other cars' draw limits grow with it. At night
  it is 0.4 times the setting, as the game's own night distance is. One player only: split screen
  keeps the game's distance.
- **`TrackDetail`**: `1` draws the track's high-detail pieces at every distance (the game uses
  simpler pieces further away, and puts road lines on high-detail pieces only). `0` (the default) is
  the game's own.
- **`CarDetail`**: `1` draws every car with its full model at every distance (the game gives the other
  cars simpler models further away). `0` (the default) is the game's own.
- **`MirrorDetail`**: `1` draws the rear-view mirror's track at the main view's detail (`TrackDetail`
  included). `0` (the default) is the game's own: the mirror always uses its simplest pieces.
- **`MirrorDistance`**: how far the mirror draws, as a multiple of the game's 100 units: `1.0` (the
  default) to `10.0`. Never further than the main view at that moment.
- **`Fog`**: `0` turns the game's distance fog off, day and night (night races then lose their fade to
  dark). `1` (the default) is the game's fog.

On a wide screen, road lines, track and the other cars at the far left and right are drawn as for the
picture shown (the game only drew what a 4:3 view needed). Always on; nothing changes at 4:3.

## Options menu (Windows 11)

Every setting above (the cockpit view is chosen with the camera key), and rumble, is in the game's
own front end, drawn and worked like the game's pages (keyboard, mouse or controller; DONE, CANCEL
and Esc as usual):

- **Options, graphics:** the game's own items, then **display...**, **picture...** and **world
  detail...**
  - **Display:** screen (full screen or window), window size, widescreen, render height, vsync, then
    **apply**; below it frame limit, HUD size and mirror below HUD.
  - **Picture:** CRT filter, whole pixels (`IntegerScale`), anisotropic filter, field of view.
  - **World detail:** draw distance, track detail, AI car detail, mirror detail, mirror distance,
    fog.
- **Options, controls:** the game's own items, then **rumble**.
- **Location (the track page):** **night**, under laps (see Night driving).

Most settings change at once, so you can see them behind the menu or in the next race; DONE saves
them, CANCEL and Esc put them back. The screen, window size, widescreen, render height and vsync
change only when you choose **apply** (or DONE): the new picture is shown with **KEEP THESE
SETTINGS?** and a 15 second countdown. Choose **keep** to save them; **revert**, Esc or the countdown
running out puts the old ones back. If the PC cannot use a setting, the old ones come back at once
with a message.

The menu reads and writes `nfs2glide.ini`, so you can still edit it by hand (with the game closed):
your comments and other lines are kept, and only the settings you changed are written. A value
typed by hand between the menu's steps is shown as the nearest step and only written back if you
change it. The `Crt*` tuning keys and the debug keys stay ini only. The game's own `config.dat` is
not touched.

**Safe mode:** if a setting leaves you with a picture you cannot use, hold **Shift** while the game
starts. That run uses full screen at your screen's size, widescreen on and vsync on;
`nfs2glide.ini` is not changed, so you can fix the setting in the menu and save it. Only those
display settings are reset; picture and world detail settings (the CRT filter, for example) stay as
saved.

Without `nfs2glide.dll` (Windows 95 and 98, with a real 3dfx card) the game's own pages are shown,
as before. The menu's words are English, whatever the game's language.

## Controllers

On Windows 11, gamepads go through SDL 3 (`nfs2input.dll`), so Xbox, PlayStation (DualShock 4 and
DualSense), Nintendo Switch and most other gamepads work the same way, with the community controller
database (`gamecontrollerdb.txt`) for less common pads. Tested with an Xbox controller; the others
should work but are untested.

- The game sees two controllers, **Gamepad 1** and **Gamepad 2** (for split screen), whether or not
  anything is plugged in. The first pad you connect is Gamepad 1, the second Gamepad 2.
- **Plug in or unplug at any time**, also during a race: an unplugged pad reads as released, and the
  game carries on (the original quits on a disconnect, and never sees a pad plugged in after it
  starts).
- **The triggers are separate axes**, so you can map accelerate and brake to them and press both at
  once (the original sees an Xbox pad's triggers as one shared axis).
- Map the controls in the game's Controls screen as usual. Leave the sticks and triggers at rest
  when you start mapping, then move or press the one you want.

The buttons are by position, the same on every pad:

| Game's button | Position | Xbox | PlayStation | Switch |
|---|---|---|---|---|
| Button 1 | Bottom face | A | Cross | B |
| Button 2 | Right face | B | Circle | A |
| Button 3 | Left face | X | Square | Y |
| Button 4 | Top face | Y | Triangle | X |
| Button 5, 6 | Left, right shoulder | LB, RB | L1, R1 | L, R |
| Button 7, 8 | Back, Start | View, Menu | Create, Options | -, + |
| Button 9, 10 | Left, right stick click | LS, RS | L3, R3 | |

Axes: left stick X and Y (steering), left trigger Z, right trigger Rz, right stick on the two
sliders; the D-pad is the point-of-view hat.

- **The menus move with a light push of the stick** (30% of the way; the original needs half way),
  answer every push at once and repeat while you hold a direction (the original read the stick only
  about twice a second and missed quick pushes).
- **In the menus** the bottom face button (A on Xbox) selects and the right face button (B) goes
  back.
- **Start** pauses the race (it works as the Escape key); press it again to continue.
- **The D-pad moves round the menus** as the left stick does. In a race it steers too, at full lock.
  It also counts as the left stick when you map controls, so map steering with the stick.

### Rumble

The game has force feedback for the force feedback joysticks and wheels of 1997. On Windows 11 the
first gamepad now receives those effects and plays them as rumble, with nothing to set up:

- **What rumbles:** hitting another car, hitting a wall or roadside object, landing after a jump,
  each gear change, and the surface under the car when you leave the road. These are the game's own
  effects; it has none for the normal road surface or for skidding tyres. A replay at normal speed
  rumbles too, as the game sends the effects again.
- **Gamepad 1 only, for one car.** The game sends its force effects to its first controller and to
  no other. In split screen it makes them for player 2's car, as the original game does, so
  Gamepad 1 rumbles for player 2's car whoever is holding it: right when player 2 drives with
  Gamepad 1, odd when player 1 does. Turn rumble off for split screen if that bothers you.
- **The controls must be mapped to the gamepad** (the game sends no effects when you drive with the
  keyboard).
- **Strength:** the game's own force feedback strength screen (Options, then Controls) sets the
  rumble strength; 0 turns it off.
- **Off switch:** to turn rumble off completely, set **rumble** to off in Options, Controls (or
  `Rumble=0` under `[input]` in `nfs2glide.ini`; if you kept an older `nfs2glide.ini` without that
  section, add the two lines at the end). Gamepad 1 then reports no force feedback and behaves as
  in v4.

      [input]
      Rumble=0

- Tested with an Xbox controller. Other gamepads with rumble that SDL supports (PlayStation, Switch
  and others) should work but are untested. Trigger rumble and the DualSense's adaptive triggers
  are not used.

Steering wheels, pedals and any controller SDL does not recognise as a gamepad keep using the game's
own DirectInput, exactly as before. A pad SDL takes over is not listed twice. The game sends its
force effects to the first joystick only, so **a force feedback wheel or joystick, when one is
connected, is listed before the gamepads** and gets the effects (the gamepads then do not rumble).
This is untested on a real force feedback wheel. On Windows 95 and 98 nothing changes: controllers
use DirectInput as in the original.

## Multiplayer

The game's three multiplayer choices are modem (dial-up), serial link (null-modem cable) and network,
which is IPX only: the game has no internet (TCP/IP) play. Windows has had no IPX since Vista, so on
Windows 11 the game setup screen offers one player and split screen only. A network setting saved on
Windows 98 comes back as one player. On Windows 95 and 98 the choices are unchanged; network play
with our DLL is untested there.

## Linux, Proton and Steam Deck

Should work, untested on a real Linux PC, under Proton or on a Steam Deck. The Windows 11 package was
run in Wine 9.0 in our automated tests: menus, a night race in cockpit view, split screen and quitting
all worked, at 1280x1024 and at the Steam Deck's 1280x800.

- Install as for Windows 11, into a Wine prefix or, on a Steam Deck, add `NFS2SEA.EXE` as a non-Steam
  game and choose Proton in its compatibility settings.
- Graphics need Direct3D 11, which Wine provides through its own WineD3D or through DXVK (Proton's
  default). Our tests used WineD3D.
- At 1280x800 races fill the screen; menus are 1066x800 with black bars at the sides.
- Controllers: the Steam Deck's controls and pads under Steam Input appear as an Xbox-style gamepad,
  which our SDL support should see as Gamepad 1.
- The software version (`NFS2SEN.EXE`) does not run under Wine 9.0; this project does not change it.

## Settings and records not saving (manual installs)

If you copied the game files off the disc yourself (the Windows 11 install, or the disc's `FEDATA`
and `GAMEDATA` folders for playing without the disc), Windows keeps them read-only, as they were on
the CD. The game then cannot save its settings or lap records: they are back to the defaults each time
you start it. It also cannot open its movies, so it closes with "SHOWDCT: No DCT chunks found!" when it
plays one (for example after about 30 seconds left on the main menu). A normal install with EA's
installer is not affected.

To fix it, clear the read-only flag on the game folder once. Open a Command Prompt and run (with
your own game folder):

    attrib -r "C:\Games\Need for Speed II SE\*" /s /d

Or in File Explorer: right-click the game folder, Properties, clear **Read-only**, OK, and apply the
change to all subfolders and files.

## Install on Windows 95 and 98

1. Install the game from the disc as normal, choosing the 3dfx version.
2. Download `ultnfs2se-v9.zip` from the release and copy `glide2x.dll` into the game folder (the
   folder with `NFS2SEA.EXE`, by default `C:\Program Files\Electronic Arts\Need For Speed II SE`).
   The other files can go in too: they are only used on Windows 11, so the same folder then also
   works there.
3. Start the 3dfx version of the game (`NFS2SEA.EXE`). In a race, press **C** to change the camera view: the cockpit view is now one of the views.

v9 is not tested on Windows 95 and 98 (see Requirements): if you have any problem, use v4.1's
`glide2x.dll` instead.

On Windows 95 and 98 our `glide2x.dll` passes every Glide call through to your card's own Glide
driver in the Windows System folder and adds the cockpit (and the no-disc changes below) in memory,
exactly as Release 1. On Windows 11 it sends the calls to `nfs2glide.dll` instead, uses `nfs2snd.dll`
for sound in place of EA's `EACSND.DLL` (which locks up on Windows 11), and fixes, in memory, the
places where the 1997 game misreads a modern PC. The game's files, including the exe, are never
changed.

**Voodoo 2 and later owners:** the SE installer only recognises the Voodoo Graphics and Voodoo Rush.
With a later card it still installs `NFS2SEA.EXE`, but the Start menu only gets a shortcut for the
software version (`NFS2SEN.EXE`). Run `NFS2SEA.EXE` from the game folder, or make your own shortcut
to it.

**Voodoo Graphics and Voodoo Rush (advanced users only, unsupported):** with these cards the SE
installer may have copied EA's own `glide2x.dll` into the game folder. Ours would replace it, and ours
only uses the Glide driver in the Windows System folder. Back up any existing `glide2x.dll` in the
game folder before copying ours in, and make sure a working Glide driver is in the System folder.
Issues raised for these cards are not handled.

## Night driving

The software version has a hidden night mode: hold **N** while a race loads. With our DLL the 3dfx
version has it too, on Windows 95 and 98 and on Windows 11.

1. Choose the race as normal and start it.
2. Hold **N** from the moment the loading screen appears until the race starts.

On Windows 11 night is also a choice on the location (track) page, under laps: with **night** on,
every race is at night until you turn it off (kept in `nfs2glide.ini` as `Night`). Holding N still
works with it off.

The race is at night: a black sky, and the road and scenery fading to near black with distance, with
the software version's own night curve and colour. Every track, every car and every camera view,
split screen and the cockpit view included. A replay of a night race plays at night too, in the
same game session (on Windows 95 and 98, after the game is restarted, hold N while the replay
loads); hold N while a day race's replay loads to see it at night. Restarting a night race keeps it
at night. The next race is by day unless N is held again (or night is on, Windows 11).

On Windows 11 a saved replay remembers whether it was at night: saving `replay001.rpy` also writes
`replay001.ini` beside it (a short text file with `Night=0` or `1`), read when that replay is viewed,
after a restart too, and deleted with it. The game's replay file itself is not changed, so replays
still work in the original game. Replays saved before v9 have no such file and play by day.

For the night race the view distance is set to its shortest and the horizon is off, as in the
software version (on Windows 11 `DrawDistance` still applies: 0.4 times it at night); your own view
distance and horizon settings are put back when the race ends. The
in-race view distance keys still work at night; the horizon stays off.

## Playing without the disc

Our DLL removes the game's CD check. To play without the disc:

1. Copy the `FEDATA` and `GAMEDATA` folders from your own game disc into the game folder, merging
   them with the folders already there (about 550 MB).
2. Start the game as normal.

Any data folder the install left on the disc is then read from the game folder instead. Nothing
else needs changing: `INSTALL.WIN` is not edited, and with the disc in the drive the game works as
before.

## Uninstall

Delete our files from the game folder: `glide2x.dll`, `nfs2glide.dll`, `nfs2snd.dll`, `nfs2input.dll`,
`SDL3.dll`, `SDL3-LICENSE.txt`, `gamecontrollerdb.txt`, `gamecontrollerdb-LICENSE.txt`, `nfs2glide.ini`,
`README.md`, `LICENSE`, and `ultnfs2se_exe.txt`, `nfs2g3dx.dll` and the `logs` and `screenshots`
folders if present. (On Windows 11, deleting the whole game folder removes the game.)
The game is back to original. If you backed up a `glide2x.dll` before installing, put it back.

## Normal and debug builds

Each release has two builds, each a zip of the same files:

- **Normal** (`ultnfs2se-v9.zip`): for playing. Writes no logs. The only files it
  can write are `ultnfs2se_exe.txt` (see Unsupported exe, below), screenshots when you press Page Down (on
  Windows 11), and, on Windows 9x if Windows will not load the Glide driver from the System folder
  directly, `nfs2g3dx.dll`, a copy of that driver it then loads from the game folder instead.
- **Debug** (`ultnfs2se-v9-debug.zip`): for testing and bug reports. Writes its logs in a `logs`
  folder in the game folder: `ultnfs2se.log` and `dashlog.txt`, `ultnfs2se_crash.txt` if the game
  crashes or ends itself unexpectedly, and on Windows 11 `nfs2glide.log`, `nfs2snd.log` and
  `nfs2input.log`. Skips the intro movie. Delete the `logs` folder any time. The logs record your PC's set-up, including the
  computer's name and the game folder's path: look them over before posting them anywhere. For
testing, the debug build also has keys that change settings during a race (Page Up steps through
test screen shapes; Ctrl+Shift+1 to 7 switch `VSync`, `FrameLimit`, `RenderHeight`, `CRT`,
`Anisotropic`, `FieldOfView` and `CockpitView`; Ctrl+Shift+8, 9 and 0 `TrackDetail`, `CarDetail` and
`DrawDistance`; Ctrl+Shift+M, B and F `MirrorDetail`, `MirrorDistance` and `Fog`; a short note on
screen confirms each); the normal build only reads `nfs2glide.ini`.

Use one or the other: the files have the same names, so copy only one build into the game folder.

## Unsupported exe

If `NFS2SEA.EXE` is not the version above, a one-time message says the cockpit is disabled, and the
game runs as normal. The message is not shown again for that exe (it is recorded in
`ultnfs2se_exe.txt` in the game folder).

## Known limitations

- **Another Glide wrapper in the game folder:** our DLL is itself a `glide2x.dll` in the game
  folder, so it cannot be used together with a third-party Glide wrapper placed there. On Windows 95
  and 98 it is meant for real 3dfx hardware with 3dfx's own drivers; on Windows 11 it brings its own
  wrapper.
- **Split screen:** the cockpit is not available in two-player split screen.
- **Night at `DrawDistance=2.0`:** across open water (Outback's bay) the road on the far side can show
  as flat grey strips against the black sky: the track was never modelled to be seen from that far.
  A few of the game's own track joins leave a thin gap that shows black at night (Outback's sea wall).
- **Widescreen:** the cockpit mirror's places are set when a race loads; after changing the window's
  shape in a race (Alt+Enter), they are right again from the next race (a change to 4:3 takes the
  art's place at once). Tested on a 16:9 screen, with
  the other shapes shown letterboxed or pillarboxed by a test key; not on a real 16:10, 21:9 or 32:9
  monitor.
- **CRT filter:** tested at 3840x2160 and in a 1280x960 window, and on a 1920x1080 screen in our test
  harness; not on a real 1080p or 1440p monitor.
- **Slow race loading from a network drive:** the game copies the track's music to `temp.mus` and
  reads its files in small pieces each time a race loads; on a network drive that can take a minute.
  Install the game on a local drive.
- **Windows 11, not yet:** rumble for each player's own car in split screen, for skidding tyres and
  in the triggers; multiplayer other than split screen (see Multiplayer); the two cockpit views in
  the replay cameras (replays keep the game's own cameras).
- **Ferrari 355 speedometer in mph:** the dash keeps its km/h dial art with imperial units, as in the
  software version (the HUD speed reads mph correctly). The game never loads the disc's mph dash file.
- **Ford Indigo:** its dash has no mirror of its own, so the cockpit view keeps the game's usual 3dfx
  rear-view mirror box (see Differences from the software version).

## Differences from the software version

The cockpit follows the software version's art and behaviour. Deliberate differences:

| Item | Software version | With our DLL |
|---|---|---|
| Ferrari F50 rear-view mirror | The mirror view is 2 columns narrower than the glass, leaving a black sliver at the right tip | The glass is filled completely, the 15 left-tip pixels copying the view's edge pixel |
| View distance after a night race | Stays at the shortest setting | Put back to your own setting |
| Ford Indigo rear-view mirror in the cockpit | No mirror | The game's usual 3dfx mirror box; press F7 to turn it off, as for any car |

Night driving uses the software version's night curve and colour. The 3dfx version fades each
pixel by its own distance, where the software version shades each polygon by its average distance,
so long walls and roads fade slightly earlier along their length; the 3dfx version's brighter
gamma makes up for it. Smoke and dirt look different at night (and by day) because the two
versions ship different art for them: the software version's are shade maps, the 3dfx version's
painted grey and brown.

## Building from source

The DLLs are built from C++ (`glide2x.dll`) and C (`nfs2glide.dll`, `nfs2snd.dll`, `nfs2input.dll`) with a pinned
MinGW-w64 toolchain on Ubuntu 24.04; see `build/BUILDING.md` in the
[source repository](https://github.com/jayyanz/ultnfs2sepub/blob/main/build/BUILDING.md). The build is reproducible: the same source and toolchain
give the same SHA-1 as the release files.

## How this was made

The Windows 11 wrapper and sound driver started from jayyanz's `ultnbalive98` project (CC0). The
fix for the game's thread handling on Windows 11 follows the approach of NFSIISE by Błażej Szczygieł
(github.com/zaps166/NFSIISE, MIT), reached independently and read for reference; no code was copied.
The Release 4 Windows 11 fixes (lock keys, Alt+F4, fast mice) follow what SilentPatch NFS90s by Adrian
Zdanowicz (github.com/CookiePLMonster/SilentPatchNFS90s, MIT) found; read for reference, no code
copied.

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

`SDL3.dll` is SDL 3.2.26, SDL's own 32-bit release build (libsdl.org), unchanged, under the zlib
licence, included as `SDL3-LICENSE.txt`.

`gamecontrollerdb.txt` is the community controller database SDL_GameControllerDB
(github.com/mdqinc/SDL_GameControllerDB), unchanged, under the zlib licence, included with its source
and version as `gamecontrollerdb-LICENSE.txt`.

The CRT filter in `nfs2glide.dll` (source file `src/nfs2glide/crt_hyllian.h`) is a port to HLSL of
Hyllian's CRT shader, `crt-hyllian.glsl` from DOSBox Staging (itself from libretro's crt-hyllian). That
part is not CC0: it is under the MIT licence, with the copyright of The DOSBox Staging Team, Hyllian
and Tyrells, included as `CRT-HYLLIAN-LICENSE.txt`. Its phosphor mask function is by hunterk, public
domain.
