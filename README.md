# no100f-nx: Scooby-Doo! Night of 100 Frights for Nintendo Switch

> This is an unofficial fan project.
> It is not affiliated with or endorsed by Nintendo or Warner Bros.
> Scooby-Doo! Night of 100 Frights and all game IP belong to Warner Bros.
> The code in this repository is under the GPLv3; no game data is included or distributed.
> This port builds on Scooby-Doo: Refrightened by JosiahG (https://github.com/josiahg2502-glitch/Scooby-Doo-Refrightened), continued as the FrightWorks PC port (https://github.com/FrightWorks/FrightWorks-no100f).

An unofficial Switch port of Scooby-Doo! Night of 100 Frights (GameCube, 2002), built with WiiCompiled and Aurora static recompilation.
It is not an emulator.
The game's own code, from the USA GameCube disc, is translated ahead of time into native code and built as a homebrew program (a `.nro`) for a modded Switch running Atmosphère.

## Status

Latest release **v0.1.2**, with the built-in updater.
It was boot-verified on hardware: it boots, loads a save, and spawns at Mystic Manor.

- Boots and plays on real hardware: front end, title, menu, save load, and gameplay in Mystic Manor all work, and a full 12-leg patrol route runs end to end.
- Performance at stock clocks is below 60 fps in heavy 3D.
- See Performance.
- Not played start to finish.
- Later areas are little tested; expect bugs there.
- The redesigned retrace delivery is in this release: the PGO boot stall and the load-path stall are fixed by it. The redesign PGO line loaded 8 out of 8 times in flight testing, where the resident build loaded 2 out of 5 on the same night.
- Settings now persist: the frame-rate pick and controller bindings save to the card.
- Button labels use Switch letters throughout the overlay and the tutorial hints.
- v0.1.1 fixes the v0.1.0 overlay label reversal and the X-unbind dialog, guards the confirm button against unbinding, and carries the release title "Scooby-Doo! Night of 100 Frights - NX" with the game's box art as the NRO icon.
- v0.1.2 fixes the missing button_icons folder: fresh installs now get the complete button prompt art (keyboard keycaps plus the Nintendo, PlayStation, and Xbox families). In-game prompts render the icons; the overlay Controls binding rows show text labels.

## Performance

Measured on real hardware at certified stock handheld clocks (CPU 1020 MHz, GPU 384 MHz, memory 1331.2 MHz), verified by readback.
The frame is CPU-bound.

On the standard patrol route (DOWN, LEFT, UP, RIGHT from the Mystic Manor spawn, 12 legs, 12 windows of 600 frames), the v0.1.0 release build measured **31.55 ms per frame**, the same as the resident build (254f7a07) measured in the same comparison (31.55 ms).
The resident's earlier patrol runs measured 31.7 to 31.9 ms per frame, about 31.5 fps.
Per-window means ranged from 26.93 to 33.81 ms.
A denser scene, the f001 dock, measured 48.19 ms per frame on the resident build.
The v0.1.2 release ships the same frame path; the 0.1.2 changes are the version string and the button_icons folder in the zip. No fresh performance run was made on the 0.1.2 build (48e4b644).

60 fps needs 16.7 ms per frame.
The current frame is about twice that, so **60 fps is the goal and is not reached**.
The v0.1.2 release ships the redesign PGO build.
The performance numbers above were measured on the v0.1.0 release build and the resident build (254f7a07) as noted.

## Installing

You need a modded Switch running Atmosphère, and your own legally obtained copy of the game: GameCube USA, GIHE78, revision 1.

1. Download `no100f-nx-v0.1.2.zip` from this repository's releases page.
2. Unzip it into `switch/no100f-nx/` on the SD card, merging with the folder that is already there.
   **Never replace the whole folder**: `UserData` inside it holds your saves, settings, and logs.
3. Put your game files in `sdmc:/switch/no100f-nx/game/`: the extracted disc's `DATA` folder contents, with `files/` and `sys/` inside.
   The port does nothing without them.
4. Launch with title takeover: hold R while starting any installed game, then pick no100f-nx in the homebrew menu.

The zip holds `no100f-nx.nro`, `dsp_coef.bin`, `cacert.pem`, `initial_pipeline_cache.db`, a `wii_bootstrap/` folder, a `button_icons/` folder, and a `licenses/` folder.
It holds no saves, no settings, and no game data.

Saves live in `sdmc:/switch/no100f-nx/UserData/` as GameCube memory-card saves.
Copy that folder somewhere safe to back them up.

## Updating

The release includes a built-in updater.
Hold MINUS for about 2 seconds to open the F10 bar, go to the UPDATE page, and it shows the current version (`Current version 0.1.2`) with an Update button.
When a newer release is published, it downloads and applies it, then restarts straight into the new version.

To update by hand instead, replace only `no100f-nx.nro` in `switch/no100f-nx/` with the new release's file.
Leave everything else in place.
To go back to an older build, put its `.nro` back the same way.

## Controls

| Input | What it does |
|---|---|
| PLUS | Opens the main menu from the title screen; exits a movie to the title screen |
| B | Choose in the menu (the on-screen prompt reads "B CHOOSE") |
| Left stick up/down | Moves the menu selection |
| D-pad down in the menu | Does not move the selection |
| Hold MINUS (about 2 s) | Opens the options console (the F10 bar) |

The main menu offers NEW GAME, LOAD GAME, OPTIONS, THEATRICAL TRAILER, and CREDITS.

## Settings

Hold MINUS for about 2 seconds to open the options console.
The coloured keys along its top are the pages: Video, Audio, Controls, Cheats, Update and About.
L and R change the page, A opens it, and B goes back.
On a page, left and right on the D-pad change the row the cursor is on, and the Scooby-Scope beside it says what that row does.
In handheld you can also tap rows and drag the volume faders.

The frame rate (30 or 60 fps) and a switch between 4:3 and widescreen take effect after a restart.
When one of them has changed, the console shows a Restart to apply button.

Settings live in `Config.toml` in `sdmc:/switch/no100f-nx/UserData/` and persist across restarts.
The shipped render scale is 1.5x (720p), which is what the performance numbers above were measured at.

## Known issues

- Heavy 3D runs below 60 fps at stock clocks.
- See Performance.
- Not played start to finish on this build.
- Later areas are little tested.
- One black game scene was seen once during testing (frames kept advancing, the overlay still rendered, cleared on a relaunch). Cause undiagnosed; it has not recurred.
- One in-game tutorial hint text has not yet been observed in game; the label table behind it is verified on screen.
- The overlay Controls binding rows show text labels, not button icon pictures; the in-game prompts do render the icons.

## Reporting a problem

1. Note the build (the first 8 hex characters of the `.nro` file's SHA-256), whether your clocks are stock or not, and what you were doing when it happened.
2. Attach `stderr.log` from `switch/no100f-nx/UserData/Logs/` on the card (and `crash.txt` from the same folder if one was written).
3. Open a GitHub issue in this repository with a line about where you were and what happened.

## Building from source

For developers.
Players want the release, above.
You need your own legally obtained copy of the game for both steps.

### Step 1: translate on Windows

On Windows, from the clone:

```powershell
tools\build-no100f.ps1
```

This translates the game (from your extracted disc at `Disc/DATA`, using `wiicompiled/projects/no100f/recomp.yml`) and writes the generated code to `wiicompiled/generated/`.
Generated code is produced, never committed, and the Switch build refuses to run without it.

### Step 2: build for Switch in WSL

In WSL (or on Linux) with podman or docker, from the clone:

```sh
switch/scripts/build-switch.sh --deko
```

`--deko` is the build that matters: it turns on the deko3d renderer (`FW_SWITCH_DEKO=ON`) in its own `build-deko` folder.
The script copies the sources into `~/no100f-switch`, builds inside the container, and stages the result by default to `Downloads/no100f-nx-sd/switch/no100f-nx/`, laid out like the SD card.
Use `--out none` to skip staging, and `--out DIR` to stage somewhere else.
`--game` also stages your extracted disc as `switch/no100f-nx/game/` (about 1.4 GB, only needed once).

| Variant | What it does | When to use it |
|---|---|---|
| `default` | Plain build, no instrumentation, no profile | Playing, and the build to ship |
| `pgo` | Instrumented PGO capture build: the translated shards, the runtime, and Aurora count every block they run, and counts land in `UserData/pgo` on the card | Training runs only, never for playing, and never quote its frame rates |
| `pgo-trim` | Instrumented PGO capture build with the Aurora scope trimmed | Training runs only, never for playing, and never quote its frame rates |
| `pgo-use` | Merges the `.profraw` files in `pgo/` with llvm-profdata, builds with the trained profile, and enforces the function-level fit check before staging anything | Building a trained build from a finished training set |

Use `--variant <name>` with the build command, for example `switch/scripts/build-switch.sh --deko --variant pgo-use`.
A capture build also records its training manifest into `pgo/` at the repo root; a `pgo-use` build refuses a profile recorded with a different clang major or for a different region (USA, GIHE78 only).

The generated code, the game files, and the built `.nro` are made on your machine, from your disc, and stay there.
None of them is in this repository and none should be added to it.

## Credits

- **JosiahG**: creator of Scooby-Doo: Refrightened, the project this port derives from.
- **Loneranger419, BitsofBitsofBits and Junkaholic55**: the helpers behind this port, credited in game as "Made by Loneranger419 with the help of BitsofBits".
- **ScoobyHD by dogerki**: the HD texture pack.
- **FrightWorks**: the PC port this Switch port builds on.
- **WiiCompiled**: the recompilation runtime and translator.
- **Aurora**: the GX graphics layer, vendored at `wiicompiled/aurora-main`.
- **spm-nx**: the Switch layer derives from it, itself building on SwitchWakerHD.
- **devkitPro and libnx**, the homebrew toolchain and library the Switch build is made with, and **deko3d**, the Switch's native GPU interface.
- The **Luckiest Guy** and **Roboto** fonts (Apache 2.0), built into the in-game menus.
- **Warner Bros. and Heavy Iron Studios**, who made the game.

## Licence

GPLv3 for this project's own code.
See [LICENSE](LICENSE).
Third-party components are under their own licences; see [THIRD_PARTY.md](THIRD_PARTY.md) and `switch/licenses/`.

## AI assistance

This project is developed with help from AI coding tools.
All code is reviewed and tested by the maintainer before it is committed.
