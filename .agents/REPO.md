# FrightWorks: shared notes for agents

Rules and facts every agent working on this repo needs, whichever tool it runs in.
This file is public.
People and agents also keep their own git-ignored `AGENTS.md` at the repo root for anything specific to their machine (see "Your local AGENTS.md").

## Using this file

- **Read it before changing anything.**
  The skills in `.agents/skills/` go deeper: read the matching one first.
  Claude Code looks for skills in `.claude/skills/` (git-ignored): run `python tools/setup-agents.py` once per checkout to link it to `.agents/skills/`.
- **Change it in the PR that makes the change true.**
  A new rule or fact ships in the same diff as the work behind it.
  Standalone corrections are fine as their own small PR.
- **Rules and lasting facts only.**
  Who is working on what belongs in GitHub issues and PRs.
  Case histories belong in the skills.
  How to build and test belongs in `docs/testing.md`: if a detail fits better there, put it there and point to it from here.
- **It's public, and agents act on it.**
  No personal paths, machine details, credentials, logs or game data.
  Review edits to `.agents/` as carefully as code.
- **One sentence per line.**
  Two people editing different sentences of one paragraph then don't conflict.

## Your local AGENTS.md

Keep a root `AGENTS.md` for your own setup.
The repo's `.gitignore` already lists it and `CLAUDE.md`: never commit either.
Put a line in it pointing here, and fill in:

| Item | Value |
| --- | --- |
| You | Your GitHub name. |
| Git identity | The name and email your commits use. Check it before committing. |
| GitHub CLI | The `gh` login you use for this repo. `gh auth setup-git` makes git use it for github.com. |
| Checkout | Where your clone lives. |
| Remotes | `origin` = https://github.com/FrightWorks/FrightWorks-no100f.git. If you are a contributor, `fork` = your fork. |
| OS and GPU | Windows or Linux, and your graphics card (it matters for MSAA and test results). |
| Game | Your `Play/` is your own game and settings. Tests don't run from it (see Testing). |

## The project

GameCube port of Scooby-Doo! Night of 100 Frights: a static recompilation built on WiiCompiled + Aurora.
GPLv3 (from WiiCompiled), which can't be relicensed.
Split from Scooby-Doo: Refrightened by JosiahG at v1.0.2.
The goal is a clean remaster, not matching Dolphin: Dolphin and the disc's data show what the game intends.

| Path | What |
| --- | --- |
| `wiicompiled/translator` | C#: `main.dol` to C++ |
| `wiicompiled/runtime` | Native runtime and game overrides (C++) |
| `wiicompiled/aurora-main` | Graphics, window, input (SDL3, WebGPU through Dawn) |
| `launcher/` | Launcher (C#, Avalonia 12, Windows and Linux) |
| `tools/`, `tools/debug/` | Build scripts; debug kit, listed in `tools/debug/README.md` |
| `docs/testing.md` | How to build, test and debug |
| `Disc/`, `Play/`, `autotest/`, `tools/debug/local/` | Git-ignored: disc files, build output, work data, machine-local files |

## Rules

**Git and pull requests**
- Contributors work in their own fork: push a branch per topic there and open the PR from it.
  Maintainers with write access may push topic branches to `origin`.
  Maintainers review and merge.
- Everything reaches `main` through a PR, small docs changes too.
  Rulesets have no bypass, even for admins.
  Never push to `main`.
  Never force-push.
  `archive*` branches and tags are read only and can't be moved or deleted once created (`archive/pre-linux` is `main` before the Linux PRs).
  GitHub deletes a PR's branch when it merges.
- After a rebase or any history rewrite, check that the branch's diff against `origin/main` contains only your own changes.
  Resetting onto a `main` that moved, while your files still match the old one, silently undoes the new commits.
- Fix-only PRs branch off `main` with minimal diffs and no heuristics that hide symptoms.
  Diagnostics never go in a fix PR (patches live in `tools/debug/patches/`).
  The one exception is the F8 dev menu: it ships in the game, off unless Developer tools is on.
  The debug kit changes in its own PRs.
- Before opening a PR, run `python tools/check-assets.py` (`docs/testing.md`, section 4c): it fails if the branch or the staged files add anything under "Never commit" below.
  It is run by hand, not a hook.
- Open PRs as drafts.
  Say plainly what was and wasn't tested.
- PR bodies mention other PRs only if they were tested together, with conflict status.
  No tool-generated footer.
- Only @-mention someone who needs to act.
- There is no CI: never check or report CI status.
- Before editing a PR or issue body, fetch the current one and edit that: someone may have added media.
- `gh` still cannot upload attachments.
  Screenshots go through `tools/debug/pr-media.py` to FrightWorks/pr-media, which needs write access to that repo.
  People without that access use the drop-marker route: add `<!-- drop <file> here -->` markers and collect the files in one folder for a person to drag in.
  Agents must look at each picture before upload.
  No personal paths, names or addresses on screen.
  Screenshots only, never disc or game files.
  Uploaded pictures stay public.
  mp4 and other video stay drag and drop, because GitHub only plays attachments.
  GitHub won't attach `.wav` or `.mp3`: use `.mp4`.
  If the permission system refuses the push as a public upload, report the exact command and stop: don't work around it or retry another way.
- PR images must be readable at GitHub's display size: zoomed crops or a few large panels, not grids of small screenshots.
- Keep contributors as commit authors when moving their work.
- Issue labels: at most one per category (`type:`, `area:`, `priority:`, `status:`).
  No GitHub issue types.

**Never commit** (`python tools/check-assets.py` checks the first four lines, the disc and game data, saves and logs, the HD pack and the local files, by path, file type, size and header)
- A disc image, `Disc/`, or anything extracted or dumped from the game.
- Saves or local builds.
- The HD pack.
  A pack texture that needs fixing is edited by a script on every build (`tools/hd-pack-fixes.py`), with no pack image data in git.
  The Creeper frames in `tools/hd-pack-additions` are the only exception.
- Root `AGENTS.md` or `CLAUDE.md`, logs, recordings, or personal paths.
- One-off scripts and their output: they stay in the git-ignored `autotest/` folder.
  Only curated tools go in the debug kit, with no game data, logs, recordings or personal paths.
  Check `tools/debug/README.md` before adding a new tool.

**Docs**
- README is for players and builders only.
- Implementation notes go in code comments and PR bodies.
- Build tips go in `docs/testing.md` (keep it in step when tools change).
- Player-visible fixes go in release notes.
- A new F10 video setting with a lasting effect belongs in the launcher too.

**No bypassing security warnings:** do not bypass antivirus or OS warnings, add exclusions or restore quarantined files.

**No telemetry anywhere:** builds, tools, launcher, game, dependencies.
Check new dependencies for it.
Avalonia's `Avalonia.BuildServices` posts on every compile, so it's pinned and blocked through the root `Directory.Build.targets` (bumping Avalonia may need that pin bumped).
Set `DOTNET_CLI_TELEMETRY_OPTOUT=1` when running `dotnet` by hand (PowerShell: `$env:DOTNET_CLI_TELEMETRY_OPTOUT = '1'; dotnet ...`; bash: `DOTNET_CLI_TELEMETRY_OPTOUT=1 dotnet ...`). The build scripts set it themselves, and the docs show it in every hand-run `dotnet` command.

**New downloads:** when adding a download to the build or tools, or changing its source, check what it fetches and from where.
Pin a version and hash where the source allows it, and say so in the PR.
A new download that runs an installer or changes security settings needs the maintainer's OK.

**Credits:** in game "Made by Loneranger419 with the help of BitsofBitsofBits" (`no100f_credits.h`; later helpers are appended to `kHelpers`).
JosiahG in the README, launcher Extras > About and `tools/package-README.txt`.
ScoobyHD by dogerki in the README.

## Testing

Keep game launches short and critical.
Test code without launching the game where that can work.

| Change | Run |
| --- | --- |
| Docs | Nothing |
| Launcher | Layout tests; a person checks it only if it looks different |
| Patch mods (`launcher/ModPatches/`) | `tools/hip-patch-tests`, with its `--disc` and `--export` modes if level-file code changed (`docs/mod-patches.md`) + layout tests |
| Translator | Translator tests + smoke test |
| Game runtime or overrides | Runtime tests + smoke test; a person checks it only if behaviour changes |
| Graphics (Aurora) | Aurora tests + smoke test + a person checks it |
| Audio | Runtime tests + smoke test + a person listens |

The commands for the runtime tests (CTest) and the launcher layout tests are in `docs/testing.md`.
The Translator tests are the xUnit project `wiicompiled/translator/tests/Translator.Tests`.
Aurora's tests are its standalone build: `gx_fifo_tests`, and `gx_readback_tests` (GPU pixels) with `-DAURORA_BUILD_GPU_TESTS=ON`; both register with CTest.
The Windows command is in `docs/testing.md`.
Anything beyond the table needs a stated reason.

**The smoke test** is `python tools/smoke-test.py`, run after a fresh build (`docs/testing.md`, section 4a): three jobs at once from their own copies of `Play/` (`h001` boot, HD textures and audio; `i004` gameplay, then `scene` to `e001`; `g001` save and load).
It checks the build ID, then crashes, faults, a black picture, and for `h001` that HD textures were really drawn and the sound is neither silent nor stuck.
Add a scene you changed with `--scenes <scene,...>` and say so in the PR.
The pieces are in `tools/testkit/`: shared run slots (3 by default), the launch helper (own `Play/` copy, rumble off, muted, controller isolation) and the wait-until-playable routine.
New automated game runs use them.

**The level sweep** is `python tools/level-sweep.py` (`docs/testing.md`, section 4b): every level, up to 7 windows at once, on the same kit, with `fps60` on (`--fps30` for off).
Run it before a release.

**The determinism check** is `python tools/det-check.py` (`docs/testing.md`, section 4d): two runs on the virtual clock, with guest memory hashed every 30 retraces, compared frame by frame.
Same build twice shows the game is deterministic; `--play-a`/`--play-b` compare two builds.
Run it against a build of `main`, at 30 and 60 fps, for a change that should not change behaviour (a refactor of an override, a change behind an option that is off), and say so in the PR.
It compares guest memory only: the picture and the sound are outside it.

The PowerShell scripts that start the game (`manual-session`, `play-patched`, `capture-window`, `iterate`) take the same slots through `tools/debug/game-run.ps1`; there is no separate game-run lock any more.
The controller isolation was tried once on a real pad (2026-11-07): a person pressed buttons and sticks for about 40 s of a full three-job run, and all three jobs passed with the same results as without.
The game logs no controller connects, so the proof is those results, not a log line; repeat it when the isolation changes.
Nothing runs the smoke test automatically, so the PR says what was run.

**Habits**
- A build passing, tests passing and a real game run are different evidence.
  Say which one you have, and do not claim more.
- A test program that is missing, not built, not registered with CTest, or that could not load is not a pass.
  Report it as not run.
- Show a bug on unmodified `main` first, then show it gone with your change.
- For renderer changes also run the Aurora tests, and run the game once with `AURORA_GFX_FLAGS=validate`: it keeps Dawn's validation and logs its errors instead of aborting on them.
- Renderer changes must preserve colour space, transparency, depth and capture behaviour.
- Wait on log lines or files, not fixed sleeps, where you can.
- Close only the test game.
  On Linux use `pkill -x "FrightWorks Gam"`: the process name is cut to 15 characters, and `pkill -f` with the game's name also kills the calling shell.

**Test runs**
- Never test from your own `Play/`, which holds your game and settings.
  Use a worktree (it has its own `Play/`) or a separate test folder.
  A test folder has links or copies of `Play/`'s assets, its own `UserData/Config.toml` (windowed, MSAA off, muted) and a boot mod.
  Copy the freshly built game into it.
- Give automated game runs a time limit.
  Afterwards, check that only the right process closed.
- Leave the user's setup as found: `manual-session` `prepare`/`start` save `Config.toml` and the `*.controller` files, `stop`/`restore` put them back.
- Rumble off (`[controller] rumble = false`), always.
  The game's default is on, so check before any launch.
- Sound muted (`[audio] muted = true`), unless a person is testing or playing it or the task is audio: then on at 5% (`[audio] volume = 0.05`).
  Muting only affects output: `AUDIO_RAW_DUMP` captures are unaffected.
- Don't use `level-sweep.py` or several windows for visual bugs: one window, looked at by a person.
- No on-screen sweeps through launcher or menu options.
  Compare options in code or headless, and sample one or two of each kind on screen.
- The game reads the controller without window focus (#123), so a test game can act on a pad someone is using.
  Check that nobody's game is running before a run on a shared desktop.

## Building

```sh
# Windows
powershell -ExecutionPolicy Bypass -File tools\build-no100f.ps1       # full build, stages Play\
powershell -ExecutionPolicy Bypass -File tools\build-launcher.ps1
# Linux
tools/build-no100f-linux.sh [path/to/game.iso]                          # full: CMake + .NET 10, translate, configure, compile, stage Play/
tools/build-launcher.sh                                                 # launcher/publish/FrightWorks
# Linux release package (AppImage via Velopack, built in an Ubuntu 22.04 container; details in docs/testing.md)
powershell -ExecutionPolicy Bypass -File tools\package-linux-docker.ps1   # from the committed state of the branch -> dist\installer-linux
# Linux, after native-only changes
toolchain/CMake/bin/cmake --build wiicompiled/native-build-linux --target WiiCompiled --parallel "$(nproc)"
```

- The Linux incremental build (the last command) does not copy into `Play/`: copy the built `WiiCompiled` there as `FrightWorks Game`.
- F3 video recording and fullscreen monitor choice aren't on Linux yet.
- The rest of the build facts are under "Facts worth knowing".

## Driving the game

The dev menu (see Facts) is the way to script a run.
- **Command file:** `devmenu.txt` in the game's working folder (`Play/` for a normal run).
  It is read every 30 frames, then deleted, and results go to `devmenu.log`.
  It waits until the game is in play, except `skip` and `scene`.
  Useful commands: `scene ID`, `cam X Y Z YAW PITCH`, `camspin DEG`, `cammove DX DY DZ`, `freecam on|off`, `where`, `perf`, `mvview MODE [SCALE]`, `stageview MODE`, `ao PERCENT`, `ink LEVEL`, `bloom PERCENT`, `bloomview MODE`, `lighttex add|del KEY`, `texreload` (read the texture packs again), `find NAME|off` (draw a texture magenta), `textures` (pack textures drawn in this level), `save NAME`, `cutscene`, `skip`.
  The full list is at the top of `PollCommandFile` in `wiicompiled/runtime/src/no100f_devmenu.cpp` and in the `game-logic-debug` skill.
- **Presses:** `devmenu_press.txt`, read every 30 frames even outside play.
  Each line is `BUTTON[+BUTTON] [FRAMES] [cutscene]`, with buttons `a b x y z start up down left right` and 10 frames by default.
  `cutscene` means only while a recorded cutscene plays.
  `NO100F_INPUT_SCRIPT` scripts pad input from the environment instead.
  For the stick or timed routes with dev tools off, use `tools/debug/patches/pad-script.patch` (usage in the `game-logic-debug` skill).
- **Boot mods:** a folder `UserData/mods/<name>/files/sd2.ini` with `BOOT=e001` starts a level directly.
  A mod folder holds `files` mirroring the disc and/or `textures`, and/or a `patch.json` (see "Patch mods" under Facts); when two mods change the same file, the later name wins.
  A file named `disabled` in the mod folder turns it off.
- **Logs:** `RT_LOGF` and Aurora's log go to stderr, so redirect it (`2> file`).
  The current level is in the newest `UserData/Logs/*/console.log` (`[dvdread] ...xNNN.HIP` lines).
- **Audio capture:** `AUDIO_RAW_DUMP=<file>` (built in); details in the `audio-debug` skill.
- **Port 1:** it counts as connected only with a controller or keyboard bindings (the keyboard has default bindings; changed ones are saved in `UserData/keyboard_bindings.dat`).
  With neither, the game sees an unplugged pad and pauses with its "controller removed" message.

## Skills and parallel work

Skills are in `.agents/skills/`.
Read the matching one first.

- **`hle-divergence-debug`:** geometry, state and GPU bugs (data integrity, `dol.py`, override vs original, draw probes, the Dolphin oracle).
- **`game-logic-debug`:** fps60, timing and gameplay (spawn spots, dev menu, live memory, particles, flicker).
- **`manual-yn-bisect`:** locked landing plus in-game Y/N for visual checks; `strip-before-pr.md` for fix-only PRs.
- **`audio-debug`:** crackle, clicks, fuzz, stuck loops (capture, per-stage dumps, disc reference decode).

Don't switch a checkout that has the `.claude/skills` link to a commit from before `.agents/` existed: git fails partway, after deleting tracked files.
To build old source there, set only the paths that differ with `git restore --source=<commit> --worktree --pathspec-from-file=<list>`.

## Facts worth knowing

**Build**
- Adding or removing overrides, switching between branches that differ in them, or building after a patch build needs a full translate (no `-SkipTranslate`), or the game stops at boot with "Fatal Error", PC=0.
- An override that only changes a game function's inputs or when it runs should be a wrapper: `REGISTER_NATIVE_FUNCTION_AS` takes the address over but keeps the game's function translated as `func_<address>`, which the wrapper calls (`hle_stubs.h`; example `hle/no100f_particles.cpp`).
  A `PPC_NATIVE_OVERRIDE` removes the game's function, so it has to port all of it.
  Check a wrapper or a rewritten override against `main` with the determinism check, at 30 and 60 fps.
- `build-no100f.ps1` builds the translator only if `bin\Release\net10.0\Translator.Cli.dll` is missing.
  Delete `bin\Release` after translator edits, or the output comes from a stale translator.
- An open launcher locks `Play\SDL3.dll`: the build fails at the DLL copy after the exe copy, which is harmless.
- Kit scripts must parse in PowerShell 5.1.
  `powershell -File x.ps1 -List a,b` passes one string, so split it in the script.
  A bad `BOOT=` crashes the game.
  New cross-platform scripts are Python 3.8+.
  Staying PowerShell for now: `capture-window`, `shot-pid`, `capture\record` (Wayland blocks the equivalent). Windows-only build steps sit behind a platform check.
- A build needs the extracted `Disc\DATA`, not the ISO. `game/main.dol` must match the SHA in `wiicompiled/projects/no100f/recomp.yml`.
- Build ID (`runtime/cmake/build_info.cmake`): `<Version> branch@commit[+hash of uncommitted diff]`, shown in `console.log`, F10 About, the DEV mark and the launcher footer.

**Dev tools and input**
- `[game] dev_tools` or `NO100F_DEV_TOOLS=1`: F8 dev menu (`no100f_devmenu.cpp`), F3 recording, DEV mark.
- SendInput keys don't reach the game.
  Keyboard pad input needs window focus.
- Xbox layout swaps B and X in gameplay only (menus are modes 2, 4, 6, 7 and scene H003).
  If a button acts oddly, check `[controller]` in `Config.toml` first.
- F10 reads the physical pad, not `[controller]`, so a bad remap can't lock anyone out.
- Game state for UI: `no100f_game_state.h` (mode 2 state 0 = title/main menu; mode 2 state 1 = attract demo, which plays Bink movies).
- Pad update override `0x8000F5E8`: `hle/input/no100f_pad_update.cpp` (mapping in `hle/no100f_pad_actions.h`).
- Native overrides needing guest interrupts off: `OS__DisableInterrupts_801a65ac` / `OS__RestoreInterrupts_801a65d4` (the game's own are `0x80105BD4` / `0x80105BFC`).
- Posted Enter doesn't open the pause menu even with focus; posted F2 works without it, and F10/F11 key messages reach the game, but posted mouse clicks don't reach F10 (ImGui).
  F2 with dev tools off is the bare game frame at render size, with no DEV stamp.
- A Bink movie is open while the handle at `0x80271050` is set; the credits pill shows when the last opened movie is `Credits*.bik`.
- F10 with a pad has two levels (`settings_overlay.cpp`, `aurora-main/lib/imgui_sdl_owner.cpp`): the tab column (D-pad or left stick moves, A enters, B closes; Resume above the pages, Quit Game below), then inside a page (D-pad moves, B goes back, left stick scrolls); LB/RB change page at either level.
  Rebind capture takes every button, and game input stays blocked until the closing button is released.
- SDL's window and events run on the native main thread and the guest on a worker (`aurora-main/lib/window_owner.cpp`), so dragging or resizing the window doesn't stall the game or audio.
  F10 Quit is a deferred flag; the event queue holds 2048.

**Levels and saves**
- Scene IDs and which scenes suit which tests: `tools/debug/game/levels.md`; `python tools/debug/game/levels.py i004` gives level, part and area.
- Most used: `i001`, `i004`, `e001`, `h001`, `h002`, `f001` (Shock on the Dock!).
  Boot `i004` directly (`i003` is snack-gated).
  `h001` can stick on its intro.
  `e001` is part 1 of On Edge in the Hedge! (Hedge Maze); its blowing leaves (5.7 units/s) are a good speed check.
- The save object is the spinning Mystery Machine (pickup `SAVEPOINT`).
  In `g001` it's at -25.618 1.186 -1.515.
  Loading a save puts Scooby at -27 0.121 0 in `g001`.
  `tp` onto the save object in `devmenu.txt` opens the Save Game screen.

**Rendering**
- The EFB isn't cleared at frame start (#78).
  The game's display copies never clear, because the game clears with its own drawn quad.
  The copy-clear colour stays at GXInit's white, so a draw-less frame shows white (#78).
  Suspect a clear for any "white frame" bug (the movie player's draw-less frames around each Bink movie showed white).
- Some meshes are skinned on the CPU (the manor curtains): the game rewrites their vertex arrays into a buffer pool every frame, so addresses say nothing about identity.
- Frame interpolation (#92) pairs draws across frames by an exact identity (it hashes the POS array contents, not addresses), then a stable identity, then nearest distance (`frame_interpolation.cpp`, `command_processor.cpp`).
  A pair moving more than 0.5 units in one frame with the camera still is a wrong pair.
  F3 recordings don't show interpolated frames.
- Frame interpolation only runs at 60 fps: with `[video] fps60` off the game treats `frame_interpolation_fps` as 0 whatever the file says (`RuntimeConfigFile::FrameInterpolationFps`), and the launcher and F10 show the row as Off and locked.
  `vi.cpp` would count every frame's 2-retrace wait as late, so it would do nothing. Motion blur doesn't depend on it. Changing the launcher's Frame rate saves it as 0.
- A frame split by a full staging buffer can't be replayed, so interpolation shows no motion for it.
  The storage staging buffer is 32 MB because each indexed draw re-uploads its arrays from index 0 (the hubs need over 16 MB a frame).
  `NO100F_PASS_LOG=1` logs what forced a split.
- Motion vectors (`frame_interpolation.cpp`): `pair_motion_draw` leaves camera motion out and takes the nearer of the exact match and the nearest copy.
  `matchGroups` has a distance limit (60 units/s times the frame's real step) and sorts on the smaller of the two moves: keep them together, the limit alone made slow turns about 6x worse.
  Motion blur on CPU-animated meshes gives in-between images their share of vertex motion, with vertex history from the nearest copy.
- Cut-outs: `[video] cutout_mode`, default two passes.
  Fringes are deferred and flushed before non-depth-writing and z-ALWAYS draws (#46).
- Sharp font: `[video] sharp_font`, default on (`gfx/sharp_font.cpp`). The game builds its font sheets in memory from `font.HIP` (256x256, 4-bit palette); each one is redrawn 6x as it loads (Lanczos-enlarged alpha cut at one half, one-pixel soft edge, mips), so no image is shipped.
  Sheets are matched by size, format and the hash of the palette range they use, taken from the palette passed to `find_replacement` (works with texture replacement off). It wins over the built-in HD pack and the extra folder (the pack's font is an AI upscale with lumpy edges); the player's own folder and mods still win over it.
- Sharp icons: `[video] sharp_icons`, default on (same file). The flat pause menu and map icons of `mnu4.HIP` (room markers, X markers, the big tag, key, warp swirl, portrait frame, token; a fixed list of texture hashes) are redrawn 6x as they load: k-means colour regions, each texel the best mix of two neighbouring regions, every region's membership Lanczos-enlarged and cut like the font, shading inside a region from its own texels.
  Only where no replacement file exists (HD textures off, or a texture the pack lacks): the HD pack keeps its icons (maintainer, 2026-11-24). Left out: `SD_tag_3` (CMPR block noise gives notched outlines) and the lit skull key (shaded art goes blotchy). Painted menu art (title logo and backdrop, map backgrounds, loading screen) was tried offline the same way and with a deblock-and-sharpen pass; both lost clearly to the HD pack, so it is left to the pack.
- The scene stage (`gfx/scene_stage.cpp`) is where effects on the solid scene go (ambient occlusion, lighting), before the see-through world draws and the HUD; effects on the final picture go at present, like motion blur.
  The game never marks that point: in a frame it draws the solid world (in several groups around its mist and glow copies of a 710x512 corner), then one see-through tail (the world's second, blended pass, particles, glow), then the HUD.
  So the stage is the two-pass cut-out modes' tail: the pass splits when the tail is flushed (or at the next copy or the frame's end), after the fringes; with more than one flush, the last one.
  The game draws some solid surfaces twice (two-layer materials such as the `f001` dock house: solid, then the same draws again blended, depth test only); with the stage in use, such a second layer (same geometry and matrix as a solid draw this frame) is drawn with the fringes, before the stage.
  The `game` and `cut` cut-out modes hold nothing back, so they have no stage (and no ambient occlusion or ink outlines).
  A frame submitted in parts (only a full staging buffer does that in the game) has no stage either: that frame shows without the shade or the ink lines, never shaded or inked twice or over see-through draws.
  A frame before any perspective draw has written depth has no camera to invert, and no stage either (the tint view still runs).
  With nothing using it, nothing is split or recorded.
  It records the solid scene's camera (projection and viewport of the last perspective draw that wrote depth) to turn depth back into positions.
  `stageview 1` (or F8 > Scene stage view) tints what is drawn before it, `2` shows the solid scene's depth, `3` the ambient occlusion alone, `4` the ink outlines alone.
- Ambient occlusion (`[video] ambient_occlusion`, percent; experimental; F10 > Video > Experimental and the launcher's Experimental section: Off, Low 35, Medium 65; any other value up to 100, set by hand, shows as its percentage) runs at the scene stage: at half resolution from the depth alone, blurred keeping edges, then multiplied into the solid scene's colour (never its alpha).
  Its tuning is at the top of `scene_stage.cpp`; the angle bias keeps the game's low-poly walls and rocks from darkening at every polygon edge.
  `ao PERCENT` in `devmenu.txt` sets it for one run without changing the setting.
  Its targets exist only while it is on or the occlusion view is showing, and are freed at the next frame.
- Ink outlines (`[video] ink_outlines`: 0 off, 1 thin, 2 bold; F10 > Video > Picture and the launcher) run at the scene stage after the ambient occlusion, from the depth alone: a silhouette is a kink in the inverse depth (flat surfaces have none, even at grazing angles), inked on the nearer side only; Bold is the same test with a wider line, with no creases (inking them tore up small and curved things).
  A pixel inks only when one side drops away, so things thinner than one line keep their colour; those between one and two lines are mostly black.
  Line width follows the picture's height, and lines fade out from 35 to 80 units.
  Tuning is at the top of `scene_stage.cpp`.
  `ink LEVEL` in `devmenu.txt` sets it for one run without changing the setting.
- Bloom (`[video] bloom`, percent; experimental; F10 > Video > Experimental and the launcher's Experimental section: Off, Low 40, Medium 70, High 100) makes the game's lights glow: lit windows, lamps and their light cones, fire, the moon, sparkles.
  Nothing in how the game draws marks its lights (its lit windows are painted textures no brighter than its moonlit paths, its fire and light cones are blended like its fog, its chimney smoke adds light), so brightness or blending would make the wrong things glow.
  They are listed by texture pack name in `no100f_light_textures.cpp`; a draw that samples one is a light.
  With bloom on, the frame also splits after the see-through tail, which marks where the tail ends (`gfx/bloom.cpp`, the scene stage's frames only).
  At the scene stage, the light draws of the solid scene and the tail are drawn again, alone over black, against the depth kept there (the faded walls the game draws later with depth writes, at the start of `i004`, would hide them), blurred and added before the tail is drawn, so glass, mist and smoke in front of a light cover its glow.
  Only the coloured parts of a light texture glow, and near white (the moon, the sparkles): the cyan lamps' texture also holds their grey pole, which the game draws distant lamps' poles with.
  Finding light textures: `NO100F_TEXLOG=1` logs every texture a level draws to `devmenu_texlog.csv`, `lighttex add KEY` in `devmenu.txt` makes one glow for this run, and `bloomview 2` shows what glows.
- MSAA: on Windows x64 and Linux (x86_64 and aarch64) the Vulkan 2x and 8x modes need the patched Dawn package that the build downloads from FrightWorks/dawn-build (release `v20260603.191052-msaa`).
  Other platforms (Windows ARM64, macOS) use the stock package and play 2x and 8x as 4x on Vulkan, with a log line.
  A new Dawn version quietly goes back to stock (2x and 8x then play as 4x on Vulkan) until the pins are updated (`docs/testing.md`).
  Pipelines cached for another MSAA setting are skipped, not failed.
- A launcher Display setting mirrors F10 Video (#91): a new F10 video setting with a lasting effect belongs in both.
- HDR output (`[video] hdr`, `hdr_paper_white_nits`, `hdr_peak_nits`) is chosen once at startup: a float16 scRGB swapchain that only the final copy writes.
  Only Windows with Direct3D has been checked; Vulkan and Metal have no colour-space chain yet.
  The game stays SDR when `window::hdr_display_state()` says Windows HDR is off for its display (the F10 hint says so); an unknown state changes nothing.
  Moving the window to another monitor or switching Windows HDR while it runs changes nothing until the next start.
  F10 > Video > HDR calibration (Windows) shows the state, changes the brightness live and draws real scRGB patches.
  F2 and F3 captures are the SDR picture whatever HDR is doing.
  `gx_readback_tests` runs the HDR present shader on the real device.
- On Windows the launcher fills missing HDR keys once, at start after the data import, from the game's display (Windows HDR state, SDR white level, display peak).
  Saved values are never overwritten; a failed query saves HDR off with 200 and 1000 nits.
- The fullscreen monitor is `[video] fullscreen_display`: "auto" or missing, or `<model>/<instance>` from the monitor device path (`QueryDisplayConfig`; `#` becomes `/` because the launcher's `GameConfig` reads `#` as a comment).
  A match is the exact ID, else the only connected monitor of that model, else the main one; the saved choice survives an unplug.
  Starting fullscreen creates the hidden window on the chosen monitor; leaving it returns to `window_x`/`window_y`.
- Monitor labels are duplicated in `aurora-main/lib/monitor_labels.hpp` and `launcher/Monitors.cs`: change both (#95).
- Aurora's standalone tests aren't built by the game build and nothing runs them, so they fall behind the code: build and run them when changing the renderer.

**Audio**
- GC audio runs on the game thread.
- Volume sliders work through a native override of MIXAdjustFader (#86, `music_attenuation.cpp`).
  Known limits: resident dialog counts as SFX, Bink audio is master only.
- Volume categories, the AX address fix and the stuck-music cause are in the `audio-debug` skill.
- Stream voices' DVD read callback is wrapped to fix the game's end-of-track check: the wrapper clears the stale value on a stream's first chunk, then the game's callback runs (`hle/no100f_stream_read.h`, issue 14).
- 3D sounds panned to the wrong side in the game itself: the listener's right vector is the camera's, which points to the screen's left (RenderWare's convention). The listener setter `fn_8003CE50` is wrapped to negate it after the game's code runs; only the pan reads it (`hle/no100f_sound_pan.cpp`).
- Timing-sensitive bugs: dev menu `scene` warps skip what a player does before the warp, so a clean run from them doesn't clear a bug reported from normal play. Reproduce it with the reporter's route, using timed presses rather than mashing: menus drop presses that arrive too early.

**Gameplay**
- Particles at fps60 (`no100f_particles_update.cpp`) and the holiday fireworks (`no100f_holidays.cpp`) are in the `game-logic-debug` skill, "Game facts".

**Paths**
- Portable (`data\portable.txt`): everything in `data\UserData`, disc in `data\Disc\DATA`.
- Installed: settings, logs, cache, disc and mods in `%LOCALAPPDATA%\FrightWorks-Data`, saves in `Saved Games\FrightWorks`.
  The installer's program folder is deleted on uninstall.
- `[paths] saves_dir` overrides the saves folder.
- The shipped HD pack and `button_icons` sit in `data\` beside the exe in both modes: Aurora's second texture root, after the user's own.
- The first installed start offers to import from a folder directly inside Documents whose `Config.toml` is this game's, or from old zip folders (also Extras > import; `launcher/DataImport.cs`, `DataPaths.cs`, `runtime_config.h`).
- Old saves are converted by `old_save_convert.h`, called from `card_gc.cpp` before `CARDInit`, with a backup at `Saves\MemoryCard-old\<same path>.bak` (CTest `recomp_old_save_convert_tests`).
- F2 also copies the shot to the clipboard; clicking an F2/F3 popup that names a file opens Explorer on it.

**Launcher**
- A lower `Avalonia.BuildServices` pin fails restore with NU1605.
- `Fault` in `launcher/App.cs` is the Continue/Quit dialog; put `.Watch()` on a fire-and-forget `_ = Task()`.
- Display mirrors F10 Video: the same 12 `resolution_multiplier` values (compared as numbers), and 120/180 fps caps resolution at 4x.
  Missing keys fall back as the game does: resolution 2.25, aspect Fill unless `widescreen=false` or `force_16_9`.

**Patch mods** (format and error handling: `docs/mod-patches.md`)
- A mod's `patch.json` adds models and objects to a level with no game data in the mod: the launcher (`launcher/ModPatches/`) builds the level from the player's own disc into `UserData/mods/!patched`, and the game reads that like any other mod.
- The game has no code for this, and the build runs on players' PCs, so it's C#, not Python.
- `!patched` holds the player's disc data: never commit, share or ship it, and never write to `Disc` or the saves when building it.
- `HipFile.cs` must match `tools/debug/game/hipedit.py` byte for byte: a change to one needs the other and a run of `tools/hip-patch-tests/reference.py`.
- Budgets for added bytes are in `PatchBuilder.cs`: h001 and h002 1 MiB, h003 and every other level 256 KiB.
  Each hub's budget is no more than a size that ran there, and the other levels haven't been measured, so raise one only after measuring it.
- A material over 65,535 vertices crashes the game, whatever memory is free: the draw count is 16 bits, so it wraps and the remaining vertices run as commands.
  The launcher reads the counts from the model's own bytes and refuses it, and it refuses a model over 13000 triangles.
- Models take about 0.9 of their file size from the OS heap, not the main heap.
- Added objects aren't lit at run time and aren't in saves.

## Known non-bugs and parked work

- Not bugs (checked): the single fog puff in `i004` after the fan; the lighthouse beam coming and going (same as Dolphin).
- Parked, only when a maintainer asks: glow discs on level BSP (`e005` greenhouse: opaque CMPR/RGB565 copies of `gc_light_glow(_bl)` send the glow into the solid pass, so the likely fix is data, through a HIP rewriter); Shaggy statues flashing with Scooby on damage.

## Releases

Versions continue from upstream v1.0.2.
A maintainer runs releases:

1. Version PR: `<Version>` in `launcher/FrightWorks.Launcher.csproj` and the version line in `tools/package-README.txt`.
2. After the merge, on a clean `main`: local tag `v<ver>` (the build ID is then just `<ver>`), then `tools/package-scooby.ps1 -Build`, then `-Zip` as a second call (`-Build` resets PATH), then `-Installer`.
3. Smoke test: the zip has no game data, saves or settings; launcher `--shots` from the unzip; boot `h001` with HD and `i004`.
4. `gh release create v<ver> --draft --target <full SHA>` (a short SHA gets HTTP 422) with `FrightWorks-<ver>.zip`, every `dist\installer\*` file and the notes.
   A maintainer publishes.

Installed launchers only find updates in published releases carrying `releases.win.json`.
A local test feed is described in `docs/testing.md`.
