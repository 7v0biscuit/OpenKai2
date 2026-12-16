<p align="center"><img src="docs/images/openkai2-banner.svg" width="920" alt="OpenKai2: Dragon Ball Z Budokai, native on Windows"></p>

<p align="center">
  <strong>The Dragon Ball Z: Budokai games, recompiled to run natively on Windows.</strong><br>
  The PS2 game code runs as a Windows program, read from your own disc,<br>
  with a PlayStation-style XMB launcher in front of it. An independent fan project built on <a href="https://github.com/ran-j/PS2Recomp">PS2Recomp</a>.
</p>

<p align="center">
  <a href="https://github.com/7v0biscuit/OpenKai2/releases/tag/v0.9.8.1"><img src="https://img.shields.io/badge/Download%20v0.9.8.1%20for%20Windows-ff9a2e?style=for-the-badge&amp;logo=windows11&amp;logoColor=white" alt="Download v0.9.8.1 for Windows"></a>
</p>

<p align="center">
  <a href="#start-playing">Start playing</a> &nbsp;✦&nbsp;
  <a href="#the-budokai-collection">The games</a> &nbsp;✦&nbsp;
  <a href="#the-xmb-launcher">Launcher</a> &nbsp;✦&nbsp;
  <a href="#what-openkai2-adds">What it adds</a> &nbsp;✦&nbsp;
  <a href="#under-the-hood">Under the hood</a> &nbsp;✦&nbsp;
  <a href="#help-and-reporting">Help</a>
</p>

<p align="center">
  <a href="https://github.com/7v0biscuit/OpenKai2/releases"><img src="https://img.shields.io/github/v/release/7v0biscuit/OpenKai2?include_prereleases&amp;label=Windows%20prerelease&amp;color=e2650f" alt="Current Windows prerelease"></a>
  <a href="https://github.com/7v0biscuit/OpenKai2/actions/workflows/probes.yml"><img src="https://github.com/7v0biscuit/OpenKai2/actions/workflows/probes.yml/badge.svg?branch=main" alt="Component test status"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0--only-2b3566" alt="GPL-3.0-only license"></a>
  <img src="https://img.shields.io/badge/runs%20on-Windows%2010%20%C2%B7%2011-141a3a" alt="Runs on Windows 10 and 11">
</p>

> [!NOTE]
> **Latest: [v0.9.8.1](https://github.com/7v0biscuit/OpenKai2/releases/tag/v0.9.8.1), a Windows development prerelease.** The Budokai 1 battle camera keeps both fighters in view again, quick repeated button presses are no longer lost, and Budokai 2.5 now runs Budokai 3 as the main game with Budokai 2's Dragon World as its story. [Full notes](docs/release-notes/0.9.8.1.md)

## Start playing

**You need** Windows 10 or 11 (x64), a CPU with SSE4.1, and your own USA disc image (`.iso`) of the game you want to play. Direct3D 12 or Vulkan draws the game on your GPU; without them it uses the CPU renderer.

1. Download a package from [v0.9.8.1](https://github.com/7v0biscuit/OpenKai2/releases/tag/v0.9.8.1).
2. Open **OpenKai2** and pick your **Budokai 2 USA ISO**. The launcher checks the disc before anything starts.
3. Choose **Play**. The first time, make a local profile and pick a starter look for your player card, then press Play again. [Windows setup and controls](docs/windows.md)

| Package | Best for |
| --- | --- |
| `OpenKai2-Setup.exe` | Installing for your Windows account, with a Start menu shortcut. No administrator rights needed. |
| `OpenKai2.exe` | Running a single portable file. |
| `OpenKai2-windows-x64.zip` | Unpacking the app and its DLLs into a folder of your choice. |

The prerelease files are unsigned; `SHA256SUMS.txt` in the release lets you check them. [Download guide](docs/windows.md#downloads)

> [!IMPORTANT]
> **Your disc, your game.** OpenKai2 ships no game data. The game is read from your own USA disc image at every start, and the launcher checks the game's executable and hashes every file before it plays.

## The Budokai collection

Budokai 2 is the main game. The others share the same runtime and launcher settings, and you pick which one to play in the launcher.

| Game | Disc you need (USA) | Where it stands |
| --- | --- | --- |
| **Dragon Ball Z: Budokai 2** | Budokai 2 (`SLUS-207.79`) | **Playable start to finish.** Dragon World has been played through all nine stages and the ending. Versus, World Tournament, saves and online play run here. [Validation](docs/dragon-world-validation.md) |
| **Dragon Ball Z: Budokai** | Budokai (`SLUS-205.91`) | **Playable in testing.** Menus, Story Mode, Duel, World Tournament, Practice, Edit Skills and saves, in 4:3 or true 16:9. [Notes](docs/budokai-1.md) |
| **Budokai 1.5** | Budokai (`SLUS-205.91`) | **In development.** Budokai with Budokai 3's ki charge, Dragon Dash, Hyper Mode, Dragon Rush and teleport counters, rebuilt on its own moves. [Notes](docs/budokai-1.5.md) |
| **Budokai 2.5** | Budokai 2 and Budokai 3 | **In development.** Budokai 3 as the main game, with Budokai 2's Dragon World as its story and every fight on the Budokai 3 engine. [Notes](docs/budokai-2.5.md) |
| **Dragon Ball Z: Budokai 3** | Budokai 3 (`SLUS-209.98`) | **In testing.** The original game at 60 FPS, without OpenKai2's enhancements: Dragon Universe, Dueling, World Tournament and Practice. [Notes](docs/budokai-2.5.md#budokai-3-original) |

<details>
<summary><strong>What each game needs next</strong></summary>
<br>

- **Budokai 2:** steadier music after fights, and better Budokai 3 moveset and stage imports. [Status](docs/status.md#current-priorities)
- **Budokai:** fixing reported mid-fight crashes, fighters and the camera flying away, and crackling audio.
- **Budokai 1.5:** balancing from player feedback.
- **Budokai 2.5:** the Budokai 3 fight engine can stop while starting on Windows, and the log records why. Longer Dragon World runs on Budokai 3 fights come after that.
- **Budokai 3:** longer Dragon Universe playthroughs.

</details>

## The XMB launcher

OpenKai2 opens on **Original Wave**, an animated XMB-style home. It works with a keyboard, a mouse or an XInput controller, and its animations pause when the window is in the background or minimised.

- **Five more layouts** to try in **Settings → Launcher**, and **Ctrl+K** to jump to any page or tool. [Layouts and themes](docs/windows.md#making-the-launcher-your-own)
- **Your profile:** eleven presets, 16 animated frames and four card layouts, with a design gallery to compare covers before you save. [Profile appearance](docs/online.md#profile-appearance)
- **Friends:** add friends by ID, see who's available, join or invite, and message with **Ctrl+M**. During play, **Ctrl+Shift+G** brings up friend requests, conversations and trophies over the game. [Friends and invites](docs/online.md#friends-and-invites)
- **Saves:** import memory-card saves and keep ZIP backups. **F5** and **F9** save and load a state in offline play. [Save states](docs/save-states.md)
- **Speedrun:** timed Dragon World and World Tournament runs with automatic splits, optional permadeath and a checksummed run log. [Speedrun guide](docs/speedrun.md)
- **Achievements:** 46 Budokai 2 goals, 15 trophies each for Budokai, 1.5, 2.5 and 3, weekly and monthly challenges, and linked RetroAchievements progress. [Achievements](docs/achievements.md)
- **Discord:** activity from the launcher and the game, and a companion bot with release, support and match-finding commands. [Discord integration](docs/discord.md)

## What OpenKai2 adds

| | On a PS2 | In OpenKai2 |
| --- | --- | --- |
| **Picture** | 640×448 | Up to 2560×1792 on Direct3D 12 or Vulkan. **Auto** picks a size for your screen and can step down when the GPU falls behind. [Graphics](docs/graphics.md) |
| **Screen shape** | 4:3 | Widescreen as an option |
| **Fights on screen** | 60 frames a second | 120, 180 or 240 with **High frame rate**, while the game itself still runs at 60 |
| **Input delay** | The original's | **Run-ahead** cuts it in offline play and backs off when your PC can't keep up |
| **Textures** | The disc's own | Optional HD texture packs, plus anti-aliasing, upscaling and colour correction |
| **Loading** | DVD drive speed | **Accurate (PS2)** timing by default, or **Fastest (this PC)** |
| **Versus** | Two pads, one TV | Local versus on one PC, plus experimental online versus with rollback |
| **Saves** | Memory card | The memory card, plus save states and ZIP backups |
| **Fighters** | Budokai 2's roster | A **randomizer** for Dragon World and World Tournament, CPU difficulty **Z1–Z6**, and experimental Budokai 3 imports |

<details>
<summary><strong>Experimental features and their limits</strong></summary>
<br>

- **Online versus and rollback.** Host a room, accept an invite or join by address. Both PCs need the same OpenKai2 version and the Budokai 2 USA disc. Relayed rooms can add latency, and a match may briefly resync after a desync. Online play uses a copy of the host's memory card and turns off mods, save states, the randomizer and speedrun mode. [Online play](docs/online.md#in-the-match)
- **Cross-game imports.** The Mods page manages packages and load order. Budokai 3 movesets, stage imports and new roster slots are experimental: imported fighters use basic Budokai 3 animations, ki blasts may not fire, and moving stage objects and some stage-wide effects aren't supported yet. [Modding and import limits](docs/modding.md#what-can-be-imported-so-far)

</details>

## Under the hood

```mermaid
flowchart TD
    ISO["Your USA disc image"] --> CHK["Launcher check<br>USA executable, every file hashed"]
    CHK --> RT
    EE["Game code<br>translated by PS2Recomp"] --> RT["OpenKai2 runtime<br>threads, interrupts, DMA, IOP"]
    IOP["Sound, streaming, memory card<br>and controller modules<br>compiled to native code"] --> RT
    RT --> GFX["Graphics<br>Direct3D 12 or Vulkan,<br>CPU renderer as fallback"]
    RT --> SND["Sound<br>PCSX2's SPU2 core at 48 kHz"]
    RT --> VU["Vector unit programs<br>PCSX2's microVU recompiler"]
```

The game's Emotion Engine code is translated ahead of time with PS2Recomp, and the runtime keeps the console's execution model: thread scheduling, interrupts, DMA and the IOP. The IOP modules on each disc and its VU1 microprograms can also be compiled to native code; each piece is checked before it runs, and anything the build didn't see falls back to an interpreter. [Development status](docs/status.md) · [Vector execution](docs/vector-runtime.md) · [Graphics](docs/graphics.md)

Component tests run on Windows and Linux for every change, covering compiled guest callbacks, rendering, movies, input, audio and saves, and they run every natively compiled module against its interpreter. [Building and testing](docs/building.md)

## Help and reporting

<details>
<summary><strong>Known issues and workarounds</strong></summary>
<br>

- **Music can go quiet after a fight or on the way back to character select.** Set **Music** to **Off** for offline play if it's distracting; voices, effects and movie audio stay on. [Music playback](docs/known-issues.md#music-playback)
- **Heavy fights can slow down at high internal resolutions.** If you fixed the resolution at 2× to 4×, try **Auto** or **Native**. [Internal resolution](docs/graphics.md#internal-resolution)
- **RetroAchievements may say the disc isn't supported by its set.** The official Budokai 2 set needs the Skill Cheat Patch, and Budokai 3 needs USA Greatest Hits. Stock discs still show account progress and earn local trophies. [RetroAchievements](docs/achievements.md#retroachievements)

[Every known issue](docs/known-issues.md)

</details>

- **[Report a problem](https://github.com/7v0biscuit/OpenKai2/issues/new/choose)** with your version, the game mode or launcher page, and the steps that cause it. Attach `startup.log` for the game or `launcher.log` for the launcher and import tools, both in `%LOCALAPPDATA%\OpenKai2\logs`. [Reporting guide](docs/known-issues.md#reporting-a-problem)
- **Changes between builds** are in the [release notes](https://github.com/7v0biscuit/OpenKai2/releases).
- **Build it yourself** with the [build guide](docs/building.md), and read the [contribution guidelines](CONTRIBUTING.md) before sending changes.

## License

OpenKai2's own code is under [GPL-3.0-only](LICENSE), and third-party credits are in [NOTICE](NOTICE). The launcher's display font is derived from Bangers; it, Inter and Barlow Condensed are under the SIL Open Font License, in [third_party](third_party).

*Dragon Ball Z* and *Budokai* belong to their respective owners. OpenKai2 is an independent fan project and is not affiliated with or endorsed by them.
