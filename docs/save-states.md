# Save states

Save states store the whole console: the EE, IOP, GS and video memory, VU0 and
VU1, sound, and timers. Loading one puts the game back exactly where it was.

| Key | Action |
|---|---|
| F5 | Save to slot 1 |
| F9 | Load slot 1 |

A short message shows when the state is saved or loaded.

Budokai 1, Budokai 1.5, Budokai 2.5 and Budokai 3 have save states too, with F5
and F9 and one slot each, stored separately from Budokai 2's slot. Load state on
the Play page applies to Budokai 2 only.

**Load state** on the launcher's Play page starts the game and loads slot 1 as
soon as the game is running. If the state cannot load yet (for example while
the opening movie plays), it tries again every second for up to 30 seconds.

States are taken between frames, when every game thread is waiting. When you
press a key, the state is saved or loaded within a frame or two.

States are saved to `%LOCALAPPDATA%\OpenKai2\states\`. A state only loads in the
same OpenKai2 build with the same disc. A state from another build or another
disc is refused, and the game keeps running.

If a state cannot be loaded, the game goes back to where it was before the load.

Save states are not available while a movie plays. While the game is reading
or writing the memory card, a state waits until it has finished.

Save states are off in speedrun mode.

## Instant replay

Press **F3** to watch the last 7 to 9 seconds of play again. A **REPLAY** label
counts down in the top-left corner. When the replay ends, the game goes back to
the exact moment you pressed F3 and carries on. Press F3 during a replay to
return straight away, or press it again after a replay to watch the same moment
once more.

Instant replay works in every game, Budokai 1, 1.5, 2, 2.5 and 3, wherever save
states work. It keeps a snapshot of the game every 2 seconds and the controller input in
between, then plays that input back from a snapshot, so the replay shows
exactly what happened, with sound. Trophies, achievements and the randomizer
ignore the replayed seconds, so a knockout in a replay never counts twice.

There is nothing to replay for the first 2 seconds after the game starts or a
state is loaded. Save states wait until a replay ends. Instant replay is off in
online play, speedrun mode and RetroAchievements hardcore mode, and while
run-ahead is on.

Press **F1** during a replay to watch it in slow motion at half speed, and
again to go back to normal speed. The sound slows down with it. Slow motion
only changes how fast the replay is shown, so the replay still matches the
game, and the game always returns at full speed.

During a replay you can move the camera around the fight:

| Key | Gamepad | Action |
|---|---|---|
| Arrow keys | Right stick | Turn the camera around the fighters, or tilt it up and down |
| Page Up / Page Down | R1 / L1 | Zoom in / out |
| Backspace | R3 | Put the camera back where the game had it |

The camera turns around the point between the two fighters, and can't go below
the ground. It only changes what you see: the fight itself replays exactly as
it happened, and the game always returns with its own camera. Because the
game's drawing data changes with the view, a replay you turned the camera in is
logged as drifted, with a line saying that the camera was turned.

Press **F2** to save the last few seconds as a clip. It starts an instant
replay and records it as an animated GIF at 480×360, at the game's own speed;
press F2 during a replay to record the rest of it. Pressing F3 ends the replay
and the clip early. Clips follow the same rules as instant replay.

Press **F12** at any time, including during a replay, to save a screenshot of
the game. Screenshots leave out the REPLAY label, messages and the FPS counter.
Screenshots and clips are cropped to the game picture, without the black side
bars. They go to `Pictures\OpenKai2` and show on the launcher's **Screenshots**
page, where a clip shows its first frame and opens in your GIF viewer.

The log records each replay with `[replay]` lines, including whether the end of
the replay matched the game exactly.
