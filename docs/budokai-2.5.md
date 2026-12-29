# Budokai 2.5 gameplay

Budokai 2.5 is Budokai 3 with Budokai 2's story. Budokai 3 is the main game:
its title, menus, saves, Dueling, World Tournament, Practice, Skill Editing,
capsule shop and fusions all run as in Budokai 3. Choosing **Dragon Universe**
on Budokai 3's main menu opens Budokai 2's Dragon World instead: its board,
story scenes and rewards. Every Dragon World fight is played on the Budokai 3
engine, with Budokai 3's characters, move sets, stages and mechanics,
including Hyper Mode and Dragon Rush.

Everything plays in one window. Budokai 3 runs in the background without a
window of its own; whenever it is on screen, its picture is shown in the
OpenKai2 window and your controller and keyboard play it. Both games are
native translations run by the OpenKai2 runtime; no game data is shipped.

## Turning it on

1. Choose **Play Budokai 2.5** under **Game** on the XMB. In the Classic layout, select Budokai 2.5 on **Play**, then press **Play game**.
2. Budokai 2.5 needs two discs: your Budokai 2 USA ISO and your Budokai 3 USA
   ISO. The launcher asks for any it does not have yet, checks that each holds
   the right USA executable, and remembers them. The character importer under
   **Import** uses the same Budokai 3 file.
3. The launcher starts `OpenKai2.exe` with the Budokai 2 ISO and tells it where
   `OpenKai2-Budokai3.exe` and the Budokai 3 ISO are.

## How Dragon World works

Budokai 2 waits in the background while you use Budokai 3's menus. When you
choose Dragon Universe, the window switches to Budokai 2 on its New Game /
Load Game screen; after loading, Dragon World opens on its own. Quitting
Dragon World from its Start menu switches the window back to Budokai 3's main
menu. The next Dragon Universe visit goes straight back to the board. The
window stays black for a moment while Budokai 3 starts.

Set `OPENKAI2_STORY_HOST=0` to play Budokai 2.5 the older way, with Budokai 2's
own menus and modes and only the fights on Budokai 3.

## How fights work

Budokai 2 starts the Budokai 3 fight engine in the background once the
Budokai 3 main game is up. The
engine checks its disc first, which can take a minute; if a fight starts
before it is ready, Budokai 2 waits.

Fights the computer plays against itself, such as the title-screen demo, stay
on Budokai 2. When Budokai 2 starts a fight, the window switches to Budokai 3
playing the same matchup: both fighters, their costumes, the stage, and who
is played by a controller or by the computer. Budokai 2 characters that
Budokai 3 does not have are played by the closest Budokai 3 character
(for example Zarbon by Ginyu, Android 19 by Dr. Gero, Majin Vegeta by
Vegeta and the fusions by their Budokai 3 base characters).
Each Budokai 2 stage is played on the Budokai 3 stage of the same place:
the island, town, Hyperbolic Time Chamber, World Tournament, Namek, the
Supreme Kai's world and the Red Ribbon base. Budokai 3 has no snow field or
garden, so the snow stages use Mount Paozu and the garden uses the plains.

A fighter played by a controller brings the custom tray you set for that
character in Budokai 3's Skill Editing, as saved on the Budokai 3 memory card
when you opened Dragon Universe. A character with an empty tray, and every
computer-played fighter, uses Budokai 3's default skills. The capsules
equipped in Budokai 2 are not carried over, because the two games number their
skills differently.

When the Budokai 3 fight ends, Budokai 3 shows its own knockout and Budokai
2 then takes the result: the loser is knocked out, the winner keeps the same
share of health they had left, and Budokai 2 shows its own victory screen,
story scenes, menus and rewards as usual. Story
progress, Dragon World and Dueling results are therefore kept by Budokai 2.

After each fight Budokai 2 closes the Budokai 3 engine and starts a fresh one
in the background, so every fight begins from a clean Budokai 3 state. The
new engine is usually ready well before the next fight; if not, Budokai 2
waits for it. A fresh engine that closes before it is ready is started again,
up to two more times.

If the Budokai 3 engine closes during a fight, for example because its window
was closed, Budokai 2 finishes that fight itself and starts a fresh engine for
the next one, including a Battle Again rematch. This happens up to two times a
session. If the Budokai 3 engine cannot start, or closes more often, Budokai 2
plays its own fights and `logs/startup.log` says why. The Budokai 3 main game logs to
`logs/budokai3.log` and the fight engine to `logs/budokai3-fights.log`.
Budokai 3 fights are off in speedrun mode, online play and RetroAchievements
hardcore mode, which always use Budokai 2 fights.

## Budokai 3 (original)

Budokai 3 on its own is described in [Budokai 3](budokai-3.md). Set Gameplay
back to **Original (Budokai 2)** to play Budokai 2 with its own fights.

## Settings that apply

The sections below describe the Budokai 3 runtime, which plays Budokai 2.5
fights. It reads the launcher's display, graphics and game settings:
window mode, resolution, aspect ratio, frame rate cap, vsync, renderer,
anti-aliasing, texture filtering, upscaling, internal resolution, image
effect, brightness, game audio and volume, controller bindings, Discord
activity, PS2 load times, high frame rate and the FPS counter (F7 hides it). The keyboard direction keys also steer the left
stick, so Goku can fly across the Dragon Universe map without a controller.
HD textures work in the fights and menus too, and F4 compares them with the
originals. Budokai 3 (original) keeps the game's own textures. The Budokai 2
mod tools and speedrun splits are not available in Budokai 2.5.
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
and turns high frame rate off, as in Budokai 2. While Budokai 3 is on screen,
F1 to F6 and F9 go to Budokai 3. In Budokai 3's menus that means save states,
instant replay and clips work as in Budokai 3; in Dragon World they work as in
Budokai 2. During a fight, F6 still changes the CPU difficulty and F4 still
switches HD textures, but save states, instant replay and clips are off, and
F5 or F9 says so.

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