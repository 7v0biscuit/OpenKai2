# Budokai 2.5 gameplay

Budokai 2.5 runs Dragon Ball Z: Budokai 3 (USA) through the OpenKai2
runtime, so its fighting system, Dragon Universe story mode and other
features play with OpenKai2's renderer, audio and launcher settings.
It is a separate native translation of the Budokai 3 executable, built
the same way as Budokai 2; no Budokai 3 game data is shipped.

## Turning it on

1. Under **Import**, choose your Budokai 3 USA ISO (the same file the
   character importer uses).
2. In **Settings → Game**, set **Gameplay** to **Budokai 2.5 (Budokai 3)**.
3. Press **Play**. The launcher starts `OpenKai2-Budokai3.exe` with that ISO.

Set Gameplay back to **Original (Budokai 2)** to play Budokai 2. Speedrun
mode and online play always use Original gameplay.

## Settings that apply

Budokai 2.5 reads the launcher's display, graphics and game settings:
window mode, resolution, aspect ratio, frame rate cap, vsync, renderer,
anti-aliasing, texture filtering, upscaling, internal resolution, image
effect, brightness, game audio and volume, controller bindings and Discord
activity. The keyboard direction keys also steer the left stick, so Goku can
fly across the Dragon Universe map without a controller. HD texture packs are made for Budokai 2 and stay off. Disc reads
run as fast as the PC allows: PS2 load times stalled the intro movie handoff
in about half of test boots, so they are not applied in Budokai 2.5 yet.
The Budokai 2 mod tools, CPU difficulty levels, randomizer, run-ahead,
speedrun splits and save states are not available in Budokai 2.5.

The startup log is `logs/budokai3.log` beside the Budokai 2 `startup.log`.
The disc is verified against the Budokai 3 USA executable
(`SLUS_209.98`, SHA-256 `c9e0dc83…99d1b1`) and extracted to the same disc
cache as Budokai 2.

## Building

The build selects a game with the `OPENKAI2_GAME` environment variable
(`budokai2` by default, or `budokai3`). Budokai 3 is translated from
`$OPENKAI2_WORK_DIR/budokai3-native/output`:

1. Run `ps2_analyzer` on `SLUS_209.98`, apply the same configuration edits
   as Budokai 2, then run
   `python tools/native/budokai3-translation.py --config native.toml --elf SLUS_209.98`.
   It adds the function entry points that the analyzer misses (functions
   reached only through pointer tables) and keeps `sceSdTransToIOP` and the
   MPEG setup routines as translated game code, as Budokai 2 does.
2. Run `ps2_recomp native.toml`.
3. Configure PS2Recomp with `OPENKAI2_GAME=budokai3` and
   `attach-game.cmake`, then build `ps2EntryRunner`.

`tools/native/cross-windows.py --game budokai3` performs all three steps and
cross-compiles the Windows executable with llvm-mingw.
`tools/native/package-windows.py --budokai3-binary` adds it to the Windows
bundle next to `OpenKai2.exe`.

## Status

Budokai 2.5 is in development. The translated game boots, loads its IOP
modules (including the CRI ADX sound driver), opens the controller ports and
memory card, streams audio and plays the intro movies. The title screen,
memory card saves, main menu and Dueling work: character and stage select,
the stage introduction and full fights with transformations, combos and
beam attacks. Dragon Universe runs its story text, skill screens and the
3D world map; longer story playthroughs are still being tested.
