# Budokai 2.5 gameplay

Budokai 2.5 runs Dragon Ball Z: Budokai 3 (USA) through the OpenKai2
runtime, so its fighting system, Dragon Universe story mode and other
features play with OpenKai2's renderer, audio and launcher settings.
It is a separate native translation of the Budokai 3 executable, built
the same way as Budokai 2; no Budokai 3 game data is shipped.

## Turning it on

1. On the home screen, choose **Play Budokai 2.5** (or **Play Budokai 3** for
   the original game) under **Game**. You can also set **Gameplay** in
   **Settings → Game** and press **Play**.
2. The first time, the launcher asks for your Budokai 3 USA ISO. It checks
   that the file can be read and holds the Budokai 3 USA executable, then
   remembers it. The character importer under **Import** uses the same file,
   so a disc chosen there works too.
3. The launcher starts `OpenKai2-Budokai3.exe` with that ISO.

**Budokai 3 (original)** plays the same ISO without OpenKai2's additions:
no high frame rate or FPS counter, PS2 load times, native internal
resolution, and no texture filtering. Window, audio, controller, image effect
and color correction settings still apply.

Set Gameplay back to **Original (Budokai 2)** to play Budokai 2. Speedrun
mode and online play always use Original gameplay.

## Settings that apply

Budokai 2.5 reads the launcher's display, graphics and game settings:
window mode, resolution, aspect ratio, frame rate cap, vsync, renderer,
anti-aliasing, texture filtering, upscaling, internal resolution, image
effect, brightness, game audio and volume, controller bindings, Discord
activity, PS2 load times, high frame rate and the FPS counter (F7 hides it). The keyboard direction keys also steer the left
stick, so Goku can fly across the Dragon Universe map without a controller.
HD texture packs are made for Budokai 2 and stay off. The Budokai 2 mod
tools and speedrun splits are not available in Budokai 2.5.
**Randomizer: On** in Settings gives you a random character for every
Dragon Universe and World Tournament fight in Budokai 2.5 and Budokai 3
(original), with that character's model and default skills. It picks from the
characters your save has unlocked, never repeats the previous pick, and never
gives you the character the fight would have used or your opponent's
character. In Dragon Universe your story character, its level and its skill
tray are kept for the story; only the fight uses the random character. Only
your side changes; Dueling and Practice are not affected, and the randomizer
is off in RetroAchievements hardcore mode. A message in the corner names your character when
the fight starts.
**CPU difficulty** (Z1 to Z6) applies as in Budokai 2: it comes from Settings,
and **F6** changes it during play. **F5** saves a state and **F9** loads it; see
[Save states](save-states.md). **Run-ahead** in Settings applies to Budokai 2.5
and turns high frame rate off, as in Budokai 2. Budokai 3 (original) has no save
states or run-ahead.

## High frame rate

**Settings → Display → High frame rate** presents Budokai 2.5 battles at
120, 180 or 240 frames per second while the game itself still runs at 60.
During a fight the runtime raises the vertical blank rate. On every extra
frame only the game's draw tasks run, on a copy of the battle state blended
between the last two game frames, so fighters and the camera move between
logic frames. The real state is put back before the next game frame, and the
game's frame step keeps timers, animation and round clocks at their 60 FPS
pace. Menus, the Dragon Universe map and movies stay at 60. The rate never
goes above the frame rate cap, and a display that refreshes that fast shows
the difference. Each extra frame costs a full render, so a slower
graphics card may not hold 240.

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
   `python tools/native/game-translation.py --config native.toml --elf SLUS_209.98`.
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
modules (including the CRI ADX sound driver), plays the intro movies and
saves to the memory card. Every main menu mode runs: Dragon Universe (story
text, skill screens and flying across the 3D world map), Dueling and World
Tournament fights with transformations, combos and beam attacks, Practice
with its move list, Skill Editing and Options. Longer story playthroughs are
still being tested.