# Budokai 1 gameplay

Budokai 1 runs Dragon Ball Z: Budokai (USA) through the OpenKai2 runtime with
OpenKai2's renderer, audio and launcher settings. It is a separate native
translation of the Budokai executable, built the same way as Budokai 2 and
Budokai 3; no Budokai game data is shipped.

## Turning it on

1. Choose **Play Budokai 1** under **Game** on the XMB. In the Classic layout, select Budokai 1 on **Play**, then press **Play game**.
2. The first time, the launcher asks for your Budokai USA ISO
   and remembers it. It then starts `OpenKai2-Budokai1.exe` with that ISO.

Choose **Play Budokai 2** to return to the second game. Speedrun mode
and online play always use Budokai 2.

## Settings that apply

Budokai 1 reads the launcher's display, graphics and game settings: window
mode, resolution, aspect ratio, frame rate cap, vsync, renderer,
anti-aliasing, texture filtering, upscaling, internal resolution, image effect,
brightness, game audio and volume, controller bindings, Discord activity, PS2
load times, high frame rate and the FPS counter (F7 hides it). High frame rate
draws Budokai 1 and 1.5 battles at 120, 180 or 240 frames per second while the
game runs at 60, as in Budokai 2; on a PC that cannot draw that fast it lowers
itself after a few seconds so the fight stays at full speed. The keyboard direction keys also
steer the left stick. **F5** saves a state and **F9** loads it, as in Budokai 2;
see [Save states](save-states.md). **Run-ahead** in Settings applies to
Budokai 1 and Budokai 1.5 too and turns high frame rate off, as in Budokai 2.
**CPU difficulty** (Z1 to Z6) applies to Budokai 1 and 1.5 as in Budokai 2:
it comes from Settings, and **F6** changes it during play. The CPU deals more
damage, takes less, gains ki faster and recovers health between exchanges at
higher levels. **Randomizer: On** in Settings gives you a random character
for every Story Mode and World Tournament fight in Budokai 1 and 1.5, with that
character's own model and default skills. In Story Mode the scenes and the
"Battle!!" briefing still show the story character and the fight then loads the
random one; in the World Tournament your random character is set when each
match is drawn up.
Every fight picks again, never repeats the previous pick and never gives you
the character the fight would have used. Only your side changes; Duel is not
affected, and the randomizer is off in RetroAchievements hardcore mode. A message in the corner
names your character when the fight starts. **Budokai 1 HUD: Inside the
screen** in Settings moves the capsule rings and their labels in from the
bottom corners, where the original layout cuts them off at the screen edge, in
Budokai 1 and 1.5 at either aspect ratio. HD textures work as in Budokai 2,
including F4 to compare them with the originals. The Budokai 2 mod tools and
speedrun splits are Budokai 2 features.

The startup log is `logs/budokai1.log` beside the Budokai 2 `startup.log`.
The disc is verified against the Budokai USA executable (`SLUS_205.91`,
SHA-256 `d1bb8ab8…c4bd9b`) and extracted to the same disc cache as Budokai 2.

## Building

Set `OPENKAI2_GAME=budokai1`. Budokai 1 is translated from
`$OPENKAI2_WORK_DIR/budokai1-native/output`:

1. Run `ps2_analyzer` on `SLUS_205.91`, apply the same configuration edits as
   Budokai 2, then run
   `python tools/native/game-translation.py --config native.toml --elf SLUS_205.91`.
   It adds the function entry points the analyzer misses and keeps
   `sceSdTransToIOP` as translated game code.
2. Run `ps2_recomp native.toml`.
3. Configure PS2Recomp with `OPENKAI2_GAME=budokai1` and `attach-game.cmake`,
   then build `ps2EntryRunner`.

`tools/native/cross-windows.py --game budokai1` performs all three steps and
cross-compiles the Windows executable. `tools/native/package-windows.py
--budokai1-binary` adds it to the Windows bundle next to `OpenKai2.exe`.

## Status

Budokai 1 is playable. The translated game boots, verifies the disc, plays
the intro and the attract battles, creates and loads its memory card save, and
runs the main menu, Story Mode cutscenes, character and stage selection and
Duel battles on the GPU and CPU renderers. Practice battles and the Edit Skills
menus also work. World Tournament matches load and play; in slow test
environments the VS screen before a match can wait a long time for the
announcer's voice stream before the match loads.

Budokai 1 shows a separately drawn image on each field. When a PC cannot keep
the game at 60 frames per second, the older image of the pair can show for a
field, which looks like flicker; it does not happen while the game holds 60.

Budokai 1 renders interlaced with one 224-line image per field. Its double
buffer setup keeps libgraph's layout: the two colour buffers sit below the
depth buffer, and the display height covers both fields, so depth writes
never land in the shown image and the whole picture is shown.

Two runtime changes make the original kernel behaviour available to it: DMA
completion interrupts acknowledge the channel in `D_STAT` before the game's
handlers run, and an interrupt can wake the thread that ran last once that
thread is asleep.
