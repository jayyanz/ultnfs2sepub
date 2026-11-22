# ultnfs2se v4.1: controller rumble for Need for Speed II SE (3dfx)

A small release on top of v4: on Windows 11 the first gamepad now rumbles. The game already had force
feedback for the joysticks and wheels of 1997; a gamepad now receives those effects and plays them
as rumble, with nothing to set up. On Windows 95 and 98 nothing changes for the player.

Same install as before: copy everything in the zip into the game folder over the old files (if you
changed `nfs2glide.ini`, keep yours). None of the game's files are changed: delete our files to go
back to the original game.

## What's new

### Rumble (Windows 11)

- **The game's own force effects as rumble** on Gamepad 1: hitting another car, hitting a wall or
  roadside object, landing after a jump, each gear change, and the surface under the car off the
  road. Jolts play mainly on the heavy motor, the road feel on the light motor. The game's steering
  centring spring has no rumble equivalent and is not played.
- **Nothing to set up.** Gamepad 1 now tells the game it has force feedback (`nfs2input.dll`); the
  controls must be mapped to the gamepad, as the game sends no effects when driving with the keyboard.
- **Strength:** the game's own force feedback strength screen (Options, then Controls) sets the
  rumble strength; 0 is off.
- **Off switch:** `Rumble=0` under `[input]` in `nfs2glide.ini` turns rumble off; Gamepad 1 then
  reports no force feedback and behaves as in v4.
- Rumble is stopped when the game pauses or ends a race, and within about a third of a second
  whenever the game stops reading the gamepad (loading screens, or if the game hangs).
- A replay at normal speed rumbles too: the game sends its effects again there, as it would to a
  force feedback wheel.

### Force feedback wheels and joysticks (Windows 11)

- The game sends its force effects to the first joystick it lists, and to no other. Since v4 the
  two gamepads were always listed first, so a force feedback wheel got no effects. Now **a real
  force feedback device, when one is connected, is listed before the gamepads** and gets the
  effects; the gamepads then do not rumble. It must be connected when the game starts, as the game
  lists its joysticks once. Checked in our automated tests with a stand-in device;
  **untested on a real force feedback wheel**.

## Original game bug fixed (Windows 11)

- **Only the first jolt of a race was ever sent.** After a jolt the game holds the next one off for
  a short time, an eighth of the jolt's duration; but it used the memory address of the duration
  instead of the duration, so the hold-off lasted for the rest of the race. A force feedback
  joystick in the original game therefore felt one collision, landing or gear change per race. Now
  every jolt is sent. On Windows 95 and 98 the game is left as it is.

## Known limitations

- Rumble is on Gamepad 1 only, for one car. In split screen the game makes its force effects for
  player 2's car, as the original does, so Gamepad 1 rumbles for player 2's car whoever holds it.
- The game has no force effect for the normal road surface or for skidding tyres, so neither rumbles.
- Trigger rumble and the DualSense's adaptive triggers are not used.
- Tested with an Xbox controller only. Other gamepads with rumble that SDL supports should work but
  are untested.

## Every change

- `nfs2input.dll`: Gamepad 1 reports force feedback (unless `Rumble=0`, or a real force feedback
  device is connected); the game's force effects (create, set parameters, start, stop, status,
  download, unload), device commands (reset, stop all, pause, continue, actuators on and off) and
  gain are accepted and played as SDL rumble each time the game reads the gamepad; each rumble
  command lasts 0.3 s and is renewed while effects play, and a small watch thread stops the rumble
  when the game has not read the gamepad for 0.3 s.
- `nfs2input.dll`: real force feedback joysticks are listed to the game before Gamepad 1 and
  Gamepad 2; other real devices after them, as before.
- `nfs2input.dll`: reads `[input]` `Rumble` from `nfs2glide.ini`.
- `glide2x.dll` (Windows 11 only): the game's jolt hold-off fixed (above); the debug log's input
  fixes line counts seven fixes.
- `nfs2glide.ini` as shipped: the `[input]` section with `Rumble=1`.
- Debug build: `ultnfs2se.log` records the game's force feedback state and control mappings at each
  race.
- Debug build: `nfs2input.log` lists the force effects created, and each jolt and road effect
  started, changed and stopped, the force commands and the gain, and says when a force feedback
  device is listed first.
- README: the Rumble section; force feedback wheels listed first; known limitations.
- Tests (development repository): the input test checks force effects and rumble through an SDL
  virtual gamepad, and the wheel-first listing with a stand-in DirectInput.
- `nfs2glide.dll` and `nfs2snd.dll`: no code change (version text only).

## Files

| File | Contents | SHA-1 |
|---|---|---|
| `ultnfs2se-v4.1.zip` | Normal build, for playing | `fbcf7e69df43c96485c1d9b94068ac59baf6903a` |
| `ultnfs2se-v4.1-debug.zip` | Debug build, for testing and bug reports | `6d50be293f838e011d76ed6ae13341d6124986d0` |

Each zip holds `glide2x.dll`, `nfs2glide.dll`, `nfs2snd.dll`, `nfs2input.dll`, `SDL3.dll`,
`SDL3-LICENSE.txt`, `gamecontrollerdb.txt`, `gamecontrollerdb-LICENSE.txt`, `nfs2glide.ini`,
`README.md` and `LICENSE`.

SHA-1 of each file, to check them after unzipping:

| File | Normal build | Debug build |
|---|---|---|
| `glide2x.dll` | `9aaed46e54e396f601bb8fc3d5b98a29f947a6f4` | `4c9b11df04d807d9d762f53e6b09baedeaea43e5` |
| `nfs2glide.dll` | `7d56bcdd00cab9a0692bcc07f3631f96e8f45471` | `acda3618bc142635a3fe46e6777b1fc4e3ad9a34` |
| `nfs2snd.dll` | `b34421475a2cc72fc05220358c6414a78b69d4d4` | `302fbbb81e50685f693119935a89029fc40fbdc9` |
| `nfs2input.dll` | `fe177bf4848c8bf88d68a736e98621b9a215b45e` | `155a095a4ef003546b65b7c52cf1ac8f609fd79a` |
| `SDL3.dll` | `357b8e9e343bae63c78f904138554f7b1a64aef1` | the same |
| `gamecontrollerdb.txt` | `016addb4a67beb8254c5347522a0a04b8ab8d801` | the same |

Built from tag `v4.1` with the pinned toolchain in `build/BUILDING.md` (`ULT_VER="v4.1 (Release 4.1)"`
for the three Windows 11 DLLs); a rebuild gives the same SHA-1s. `SDL3.dll` and
`gamecontrollerdb.txt` are the same files as in v4.

## Tested on

- Windows 11 (26H2), Ryzen 7 9800X3D, GeForce RTX 5090, Xbox controller: rumble for car and wall
  collisions, landings, gear changes and off-road surfaces; pause; the strength screen; `Rumble=0`;
  unplugging and replugging the gamepad during a race.
- Wine 9.0 in the cloud test harness: the input test, including force effects, rumble and the
  wheel-first listing.
- Windows 98 SE in 86Box (Voodoo3 3000), the full package: a night race and a day race in cockpit
  view, quit from the in-race menu. Nothing changed from v4: Glide straight to the card's driver,
  EA's own sound driver, none of the Windows 11 code active.
