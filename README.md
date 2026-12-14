<h1 align="center"><img src="docs/assets/openkai2-banner.webp" width="900" alt="OpenKai2"></h1>

<p align="center">
  <strong>Dragon Ball Z: Budokai 2 on Windows</strong><br>
  An independent fan project powered by <a href="https://github.com/ran-j/PS2Recomp">PS2Recomp</a>.
</p>

<p align="center">
  <a href="https://github.com/7v0biscuit/OpenKai2/releases"><img src="https://img.shields.io/badge/Download%20for%20Windows-B44817?style=for-the-badge&amp;logo=windows11&amp;logoColor=white" alt="Download for Windows"></a>
</p>

<p align="center">
  <a href="#quick-start">Quick start</a> ·
  <a href="#inside-openkai2">Features</a> ·
  <a href="#experimental-features">Experimental</a> ·
  <a href="#known-issues-and-workarounds">Known issues</a> ·
  <a href="#roadmap">Roadmap</a> ·
  <a href="#support">Support</a>
</p>

<p align="center">
  <a href="https://github.com/7v0biscuit/OpenKai2/releases"><img src="https://img.shields.io/github/v/release/7v0biscuit/OpenKai2?include_prereleases&amp;label=Windows%20prerelease&amp;color=8b451d" alt="Current Windows prerelease"></a>
  <a href="https://github.com/7v0biscuit/OpenKai2/actions/workflows/probes.yml"><img src="https://github.com/7v0biscuit/OpenKai2/actions/workflows/probes.yml/badge.svg?branch=main" alt="Component test status"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0--only-46566c" alt="GPL-3.0-only license"></a>
</p>

> [!NOTE]
> **Windows development prerelease.** [v0.9.7.1](https://github.com/7v0biscuit/OpenKai2/releases/tag/v0.9.7.1) compiles the 3D geometry programs on each disc to native code ahead of time, so every part of Budokai 1, 2 and 3 (and 1.5 and 2.5) now runs as compiled native code. Every game can use Direct3D 12, Vulkan or OpenGL. Pick a title on Play to load its disc and supported settings. The launcher supports Budokai 2, Budokai 2.5, Budokai 1, Budokai 1.5, and the original Budokai 3 with their respective disc images. Dragon World has been completed through all nine stages and the ending in playtesting. [Dragon World validation](docs/dragon-world-validation.md)

## Quick start

**Requires Windows 10 or 11 (x64), a CPU with SSE4.1, and your original Budokai 2 USA ISO (SLUS-207.79).** Game data comes from your disc image.

1. Pick a package from the [Windows releases](https://github.com/7v0biscuit/OpenKai2/releases).
2. Open OpenKai2 and select your **Budokai 2 USA ISO**. The launcher verifies the disc before launch.
3. Select **Play**. On your first launch, create a local profile and pick a starter look for your public card. Then return to Play. [Windows setup and controls](docs/windows.md)

| Package | When to use it |
| --- | --- |
| **OpenKai2-Setup.exe** | Install for your Windows account and get a Start menu shortcut. |
| **OpenKai2.exe** | Run the portable app directly. |
| **OpenKai2-windows-x64.zip** | Unpack the app and run the executable alongside its DLLs. |

The prerelease executables are unsigned. The release includes `SHA256SUMS.txt` to verify the downloads. [Windows download guide](docs/windows.md#downloads)

## Inside OpenKai2

### Offline play

Play the Dragon World campaign, share a PC for local versus, or enter World Tournament. Player 1 can use a keyboard or gamepad, and Player 2 uses a second controller. Z1–Z6 adjust CPU difficulty. The optional randomizer picks your fighter for each Dragon World or World Tournament battle. [Controls](docs/windows.md#controls-and-saving) · [Randomizer](docs/windows.md#randomizer) · [CPU difficulty](docs/cpu-difficulty.md)

### Launcher and profiles

**Original Wave** is the animated XMB-style home. Preview five alternate layouts in **Settings → Launcher** or press **Ctrl+K** to find a page or tool. Use an XInput-compatible controller to navigate, open the Finder, or check Notifications. Animations pause when the launcher is inactive or minimized. [Layouts and themes](docs/windows.md#making-the-launcher-your-own)

Choose from eleven presets, 16 animated frames, and four card compositions. Compare covers in the design gallery and preview them in the friends pop-out before saving. Player cards separate the overview, bio, and activity, including public rooms and recent matches. The Friends pop-out lets you filter by availability, add friends by ID, and join or invite a friend. [Profile appearance](docs/online.md#profile-appearance) · [Friends and notifications](docs/online.md#friends-and-invites)

The Discord integration in newer source builds shows your current game mode and lets you share game activity only. The companion bot offers setup links and match cards for Discord servers. [Discord integration](docs/discord.md)

### Graphics and performance

Choose widescreen, upscaling or a display cap up to 240 FPS. Game simulation keeps its original timing. Direct3D 12 and Vulkan support higher internal resolutions and optional HD textures. The CPU renderer draws at native PS2 resolution. **Auto** can lower the internal resolution when the GPU falls behind. [Graphics settings](docs/graphics.md) · [Display frame limit](docs/windows.md#display-frame-limit)

**High frame rate** shows fights at 120, 180 or 240 FPS while the game logic stays at 60, blending fighter and camera movement between game frames. It applies to Budokai 2, Budokai 2.5, Budokai 1 and Budokai 1.5. [High frame rate](docs/windows.md#high-frame-rate)

**Run-ahead** can reduce input latency in regular offline play by simulating extra frames. It scales back when the PC can't keep up. [Run-ahead settings](docs/windows.md#loading-times)

### Saves, speedruns and achievements

- **Saves** imports supported memory-card saves and makes ZIP backups. In regular offline play, **F5** saves a state and **F9** loads it. Save states require the same build and disc. [Memory-card backups](docs/windows.md#save-import-and-backups) · [Save states](docs/save-states.md)
- **Speedrun** times Dragon World and World Tournament runs, with automatic splits, optional permadeath and a checksummed run log. Use the category rules to check what counts for a leaderboard submission. [Speedrun guide](docs/speedrun.md)
- **Achievements** tracks 46 Budokai 2 goals and 15 trophies each for Budokai 1, 1.5, 2.5 and 3, plus weekly challenges and monthly challenges that rotate each month. Select a title to see local trophies and linked RetroAchievements progress. [Achievements guide](docs/achievements.md)

## Experimental features

- **Friends and messages.** Press **Ctrl+M** to message online friends. During play, **Ctrl+Shift+G** opens friend requests, conversations and trophies over the game. [Guide controls](docs/online.md#friends-and-invites)
- **Online versus and rollback.** Host a room, accept an invite, or join by address. Use the same OpenKai2 version and Budokai 2 USA disc on both PCs. Relayed matches can add latency, and the game may briefly resync after a desync. Online play uses a copy of the host's memory card and disables mods, save states, randomizer and speedrun mode. [Online play guide](docs/online.md#in-the-match)
- **Cross-game imports.** The Mods page manages packages and load order. Budokai 3 movesets, stage imports, and adding dedicated roster slots are experimental. Imported fighters can use basic Budokai 3 animations, while ki blasts may fail to fire. Moving stage objects and some stage-wide effects are still unsupported. [Modding and import limits](docs/modding.md#what-can-be-imported-so-far)
- **Native Budokai 3.** Set Gameplay to **Budokai 3 (original)** to play it from your Budokai 3 USA ISO without OpenKai2 enhancements. Main menu modes run in development testing, with longer Dragon Universe playthroughs still being tested. [Budokai 3 development status](docs/budokai-2.5.md#status)
- **Budokai 1 and Budokai 1.5.** Set Gameplay to **Budokai 1** to play the first game from your Budokai USA ISO, or **Budokai 1.5** for Budokai 3 battle mechanics rebuilt on its own moves: ki charge, Dragon Dash, Hyper Mode, Dragon Rush and teleport counters. [Budokai 1](docs/budokai-1.md) · [Budokai 1.5](docs/budokai-1.5.md)

## Known issues and workarounds

- **Music may go quiet after a fight or on returning to character selection.** For offline play, set **Music** to **Off** if the interruptions are distracting. Voices, sound effects, and video audio stay enabled. [Music playback](docs/known-issues.md#music-playback)
- **Heavy fights can slow down at high internal resolutions.** If you set a fixed 2×–4× resolution, try **Auto** or **Native**. Lowering resolution helps when graphics rendering is the bottleneck. [Internal resolution](docs/graphics.md#internal-resolution)
- **RetroAchievements may show that the disc isn't supported by its set.** The official Budokai 2 set requires the Skill Cheat Patch, and Budokai 3 requires USA Greatest Hits. The stock releases can show account progress and earn local trophies. [RetroAchievements status](docs/achievements.md#retroachievements)

[Full known-issues and compatibility guide](docs/known-issues.md)

## Roadmap

| Project | Direction |
| --- | --- |
| **Dragon Ball Z: Budokai** | **Playable in testing.** Menus, Story Mode, Duel and saves run from your own Budokai USA ISO at the original 60 FPS or with high frame rate battles, in 4:3 or true 16:9, with the launcher's settings and an optional HUD that stays inside the screen. World Tournament, Practice and Edit Skills work too, and the randomizer covers Story Mode and World Tournament. Next: fixing reported mid-fight crashes, fighters and the camera flying away, and crackling audio (logs from v0.8.1 or later record these). [Development notes](docs/budokai-1.md) |
| **Budokai 1.5** | **In development.** Budokai with Budokai 3 battle mechanics rebuilt on its own moves: ki charge, Dragon Dash, Hyper Mode, Dragon Rush and teleport counters, used by the computer too. Dragon Rush exchanges play Budokai's own strike for each button. Tested in Duel and Story Mode; the randomizer and run-ahead work as in Budokai. Next: balancing from player feedback. [Development notes](docs/budokai-1.5.md) |
| **Dragon Ball Z: Budokai 3** | **In testing.** Choose **Budokai 3 (original)** to run the third game through OpenKai2 at its original 60 FPS, including Dragon Universe, Dueling, World Tournament, and Practice, with save states and the randomizer. The launcher asks for your Budokai 3 USA ISO and checks it before starting. Longer Dragon Universe playthroughs are still being tested. [Development notes](docs/budokai-2.5.md) |
| **Budokai 2.5** | **In development.** Budokai 2’s Dragon World, Dueling, World Tournament, menus and saves, with every fight played on the Budokai 3 engine with its characters, move sets, stages and mechanics, and Dragon Rush turned off. Needs both the Budokai 2 and Budokai 3 USA ISOs. Tested on Linux in Dueling and in the first Dragon World fights, with wins and losses handed back to the story. On Windows the Budokai 3 fight engine stops while starting; v0.8.19 logs the cause. Next: fixing the Windows engine start, then playing through Dragon World on Budokai 3 fights. [Development notes](docs/budokai-2.5.md) |

## Support

- Read the [release notes](https://github.com/7v0biscuit/OpenKai2/releases) for changes between builds.
- When you [report an issue](https://github.com/7v0biscuit/OpenKai2/issues/new/choose), include your version, the game mode or launcher page, and steps to reproduce. Attach `startup.log` for the game or `launcher.log` for launcher and import issues. Both are in `%LOCALAPPDATA%\OpenKai2\logs`. [Reporting guide](docs/known-issues.md#reporting-a-problem)
- Find [build instructions](docs/building.md), [development status](docs/status.md), and [contribution guidelines](CONTRIBUTING.md).

## License

OpenKai2 is licensed under [GPL-3.0-only](LICENSE). Third-party credits are in [NOTICE](NOTICE). Game content and trademarks belong to their respective owners.
