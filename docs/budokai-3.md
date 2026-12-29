# Budokai 3 (original)

**Play Budokai 3** plays Dragon Ball Z: Budokai 3 (USA) from your own disc,
without OpenKai2's additions: no high frame rate, PS2 load times, native
internal resolution and no texture filtering. Window, audio, controller,
image effect and color correction settings still apply, as do the FPS
counter (F7 hides it) and Discord activity. The keyboard direction keys also
steer the left stick, so Goku can fly across the Dragon Universe map without
a controller. Budokai 3 keeps the game's own textures. Save states (F5 and F9)
and instant replay (F3) work as in the other games; run-ahead does not.

The launcher asks for the Budokai 3 USA ISO the first time and remembers it;
the character importer under **Import** uses the same file. The disc is
verified against the Budokai 3 USA executable (`SLUS_209.98`, SHA-256
`c9e0dc83…99d1b1`) and extracted to the same disc cache as Budokai 2. The
startup log is `logs/budokai3.log` beside the Budokai 2 `startup.log`.

**Randomizer: On** in Settings gives you a random character for every
Dragon Universe and World Tournament fight, with that character's model and
default skills. It picks from the characters your save has unlocked, never
repeats the previous pick, and never gives you the character the fight would
have used or your opponent's character. In Dragon Universe your story
character, its level and its skill tray are kept for the story; only the
fight uses the random character. Only your side changes; Dueling and
Practice are not affected, and the randomizer is off in RetroAchievements
hardcore mode. A message in the corner names your character when the fight
starts.

## Building

The build selects a game with the `OPENKAI2_GAME` environment variable
(`budokai2` by default, `budokai1` or `budokai3`). Budokai 3 is translated
from `$OPENKAI2_WORK_DIR/budokai3-native/output`:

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

Budokai 3 is in testing. The translated game boots, loads its IOP modules
(including the CRI ADX sound driver), plays the intro movies and saves to the
memory card. Every main menu mode runs: Dragon Universe (story text, skill
screens and flying across the 3D world map), Dueling and World Tournament
fights with transformations, combos and beam attacks, Practice with its move
list, Skill Editing and Options. Longer Dragon Universe playthroughs are
still being tested.
