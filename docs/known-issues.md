# Known issues and workarounds

This guide covers the Budokai 2 Windows prerelease and the separate Budokai 3
development build. If you're setting up OpenKai2 for the first time, see the
[quick start](../README.md#start-playing) and [feature overview](../README.md#the-budokai-collection).

## Online versus

Online play is experimental. Both players need the same OpenKai2 version and
the supported Budokai 2 USA disc. Check versions first if the launcher refuses
to start a match. Rooms labeled **RELAY** use the online service for match data,
which can add latency. If a match goes out of sync, OpenKai2 can automatically
resync from the host up to three times per match.

Mods, save states, randomizer and speedrun mode are disabled online. A match uses
a copy of the host's memory card. [Online play guide](online.md#in-the-match)

## Music playback

Music is mixed at 48 kHz stereo from the game's sound chip output. The remaining
problems concern playback consistency:

- A track may fail to load after a fight or fail to resume when returning to
  character selection.
- A long frame hitch can briefly interrupt the music. At substantially reduced
  game speed, time stretching can affect its clarity.

A crackle that started a few seconds into playback and then persisted was
fixed after v0.2.7. It came from the step that matches the game's audio rate to
the sound card's clock, not from the sound card running short. If you still
hear pops, please report them with `startup.log`.

Missing tracks remain under investigation. `startup.log` ends with an
`[audio:device]` line showing whether the output buffer ran short, records
`[audio:music] resumed after_silence_s=...` each time the music stream restarts
after two or more seconds of silence, and adds `starved=` to the `[audio:adma]`
lines, counting the times the sound chip ran out of stream data. Include the
log when reporting a problem.

For offline play, set **Music** to **Off** in the launcher if the interruptions
are distracting. This silences music while retaining voices, sound effects and
video audio. Online matches ignore the **Music** toggle.

## Graphics performance

High internal resolutions take more GPU time. If fights slow down with a fixed
resolution, set **Internal resolution** to **Auto** or **Native** and relaunch.
Auto can lower the resolution when the GPU falls behind. CPU-bound slowdowns
can persist at native resolution. HD textures need a GPU renderer and at least
2× internal resolution. [Graphics settings](graphics.md)

## Mod tools

| Issue | Current status |
| --- | --- |
| Budokai 3 movesets | Experimental. Imported characters walk, guard, punch and kick in their Budokai 3 animations, and button moves are matched to their Budokai 3 entries, but ki blasts show the stance and fire nothing. |
| Budokai 3 voices | Imported characters have their own fight voice, but keep their base character's select-screen, intro and win lines. |
| Imported Budokai 3 stages | Fight effects such as dust and impacts are imported. Moving stage objects and some stage-wide effects are not yet supported. |
| New roster slots | Experimental. A dedicated slot borrows the selected base slot's name and portrait. |

See [Modding](modding.md) for the supported import workflow and current limits.

## RetroAchievements

Budokai 1 USA matches the official set. The stock USA discs supported by the Budokai 2 and 3 runners differ from the revisions used for live awards. Budokai 2 requires the Skill Cheat Patch, and Budokai 3 requires USA Greatest Hits. You can still view your account progress for both sets and earn their local trophies. [Disc compatibility](achievements.md#retroachievements)

## Save states and updates

Save states require the same OpenKai2 build and the same disc. Save from the
game's menu and back up the memory card from **Saves** before updating.
Save states are unavailable during movies, speedruns and online matches.
[Save states](save-states.md) · [Memory-card backups](windows.md#save-import-and-backups)

## Budokai 2.5 gameplay

Choose **Play Budokai 2.5** with your Budokai 2 and Budokai 3 USA discs. Budokai 3's menus and every fight run on Budokai 3, and Dragon World runs on Budokai 2, all in one window.

| Issue | Current status |
| --- | --- |
| Progress | Budokai 3's menus, the switch to Dragon World, a Budokai 2 Dueling fight played on Budokai 3 and the result handed back to Budokai 2 have been tested in one window. Longer story playthroughs are still being tested. |
| Starting a fight | Each fight starts a fresh Budokai 3 engine in the background, so the window can stay black for a moment before the fight appears. |
| Save states | During a fight, save states, instant replay and clips are off; F5 and F9 say so. They work in Budokai 3's menus and in Dragon World. |
| Characters | Budokai 2 characters and stages that Budokai 3 does not have are replaced by the closest Budokai 3 ones. |

See [Budokai 2.5 gameplay](budokai-2.5.md).

## Gameplay verification

Full Dragon World completion has been reported in playtesting. Earlier
progression, dialogue and animation reports are no longer listed as active
issues. The [validation record](dragon-world-validation.md) documents this
completion status alongside the targeted checks and automated regressions.

For graphics configuration, including internal resolution and automatic
resolution scaling, see [Graphics](graphics.md).

## Reporting a problem

Include your OpenKai2 version, the mode or launcher page, and the steps that
trigger the problem. Mention whether the window closes or stays open.
Attach `startup.log` for Budokai 2 and 2.5, `budokai1.log` for Budokai 1 and 1.5, `budokai3.log` for Budokai 3, or `launcher.log` for launcher and import-tool issues. The files are in
`%LOCALAPPDATA%\OpenKai2\logs`.

For music problems, include where playback stopped and whether voices and
sound effects continued. For online problems, include whether a match started,
whether the connection was direct or relayed, and whether it went out of sync.

Report problems through [GitHub Issues](https://github.com/7v0biscuit/OpenKai2/issues/new/choose).
