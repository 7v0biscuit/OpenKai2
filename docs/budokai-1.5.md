# Budokai 1.5 gameplay

Budokai 1.5 is Dragon Ball Z: Budokai (USA) with every fight played on
Budokai 3's own battle engine. Budokai's story, cutscenes, menus, modes and
rewards stay as they are; when Budokai starts a fight, the window switches to
Budokai 3 playing the same matchup, with Budokai 3's real mechanics: ki charge,
Hyper Mode, Dragon Rush, Dragon Dash, teleport counters and Budokai 3's combos.
Nothing is recreated: the fight is Budokai 3 itself.

## Turning it on

1. Choose **Play Budokai 1.5** under **Game** on the XMB. In the Classic layout, select Budokai 1.5 on **Play**, then press **Play game**.
2. The launcher needs two ISOs: your Budokai USA ISO (shared with Budokai 1)
   and your Budokai 3 USA ISO (chosen under **Import**, shared with Budokai 3
   and 2.5).

## How it works

Budokai 3 runs in the background and draws into the Budokai window; only one
window opens. The controller and the F-keys go to whichever game is on screen.

Fights the computer plays against itself, such as the title demo, stay on
Budokai. In every other fight, both fighters, their costumes, the stage and
who is played by a controller or by the computer are handed to Budokai 3.
Budokai characters that Budokai 3 does not play are replaced by the closest
Budokai 3 character: Zarbon by Ginyu, Dodoria by Recoome and Android 19 by
Dr. Gero. Each Budokai stage plays on the Budokai 3 stage of the same place:

| Budokai | Budokai 3 |
| --- | --- |
| Grassland and the other grass fields | Plains |
| Rocky areas, the wasteland and the mountain valley | Rocky Field |
| Islands | Island |
| Namek / Namek in ruins | Namek / Namek (destroyed) |
| Cell Games arena | Cell Games Arena |
| Hyperbolic Time Chamber | Hyperbolic Time Chamber |
| World Tournament | World Tournament |
| Kami's Lookout | Supreme Kai's World (Budokai 3 has no Lookout) |

Each fighter uses Budokai 3's default skills; capsules equipped in Budokai are
not carried over, because the games number their skills differently.

When the Budokai 3 fight ends, Budokai takes the result: the loser is knocked
out, the winner keeps the same share of health they had left, and Budokai shows
its own victory screen, story scenes and rewards. Story progress and unlocks
are kept by Budokai. After each fight Budokai closes the Budokai 3 engine and
starts a fresh one for the next fight, so there is a short black moment when a
fight starts.

If the Budokai 3 ISO or engine is missing, or the engine closes three times in
one session, Budokai plays its own fights and `budokai1.log` says why.
Run-ahead and high frame rate are off in Budokai 1.5, because Budokai only
waits while Budokai 3 plays the fight.

## Status

Budokai 1.5 is in development. The Budokai story and Duel fights hand over to
Budokai 3 and back.
