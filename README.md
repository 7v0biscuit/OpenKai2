<p align="center"><img src="docs/images/openkai2-banner.svg" width="920" alt="OpenKai2: native on Windows"></p>

<p align="center">
  <strong>Dragon Ball Z: Budokai, back on your PC and running natively.</strong><br>
  The PS2 game code has been translated into a real Windows program that plays from your own disc,<br>
  with a launcher styled after the PlayStation XMB menu. A fan project, built on <a href="https://github.com/ran-j/PS2Recomp">PS2Recomp</a>.
</p>

<p align="center">
  <a href="https://github.com/7v0biscuit/OpenKai2/releases/tag/v0.9.8.3"><img src="https://img.shields.io/badge/Download%20v0.9.8.3%20for%20Windows-e2601c?style=for-the-badge&amp;logo=windows11&amp;logoColor=white" alt="Download v0.9.8.3 for Windows"></a>
</p>

<p align="center">
  <a href="#start-playing">Start playing</a> &nbsp;✦&nbsp;
  <a href="#the-budokai-collection">The games</a> &nbsp;✦&nbsp;
  <a href="#playing">Playing</a> &nbsp;✦&nbsp;
  <a href="#the-xmb-launcher">Launcher</a> &nbsp;✦&nbsp;
  <a href="#graphics-and-performance">Graphics</a> &nbsp;✦&nbsp;
  <a href="#saves-speedruns-and-achievements">Saves and speedruns</a> &nbsp;✦&nbsp;
  <a href="#online-and-experimental">Online</a> &nbsp;✦&nbsp;
  <a href="#under-the-hood">Under the hood</a> &nbsp;✦&nbsp;
  <a href="#known-issues">Known issues</a> &nbsp;✦&nbsp;
  <a href="#help-and-reporting">Help</a>
</p>

<p align="center">
  <a href="https://github.com/7v0biscuit/OpenKai2/releases"><img src="https://img.shields.io/github/v/release/7v0biscuit/OpenKai2?include_prereleases&amp;label=Windows%20prerelease&amp;color=ff8a1e" alt="Current Windows prerelease"></a>
  <a href="https://github.com/7v0biscuit/OpenKai2/actions/workflows/probes.yml"><img src="https://github.com/7v0biscuit/OpenKai2/actions/workflows/probes.yml/badge.svg?branch=main" alt="Component test status"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0--only-2b3566" alt="GPL-3.0-only license"></a>
  <img src="https://img.shields.io/badge/runs%20on-Windows%2010%20%C2%B7%2011-141a3a" alt="Runs on Windows 10 and 11">
</p>

> [!NOTE]
> **Latest: [v0.9.8.3](https://github.com/7v0biscuit/OpenKai2/releases/tag/v0.9.8.3), a Windows development prerelease.** Budokai 2.5 is now one game in one window: Budokai 2 with Budokai 3's ki charging, Dragon Dash, Hyper Mode, Dragon Rush and teleport counters, needing only the Budokai 2 disc. Every game has instant replay on F3 with slow motion on F1, GIF clips on F2 and screenshots on F12. Up to four people can watch an online match, and Quick Access can play any soundtrack track from your discs. [Full notes](docs/release-notes/0.9.8.3.md)

## Start playing

### What you need

| | |
| --- | --- |
| **System** | Windows 10 or 11, 64-bit, with a CPU that supports SSE4.1 |
| **Graphics** | Direct3D 12 (shader model 6.0) or Vulkan for GPU rendering; the CPU renderer works without either. The game window needs OpenGL 3.3 |
| **Your disc** | A USA disc image (`.iso`) of each game you want to play. Extract a compressed archive to `.iso` first |
| **Space** | Room for the extracted disc cache in `%LOCALAPPDATA%\OpenKai2\discs` |

### Up and running in three steps

1. Download a package from [v0.9.8.3](https://github.com/7v0biscuit/OpenKai2/releases/tag/v0.9.8.3).
2. Open **OpenKai2** and pick your **Budokai 2 USA ISO** (**Ctrl+O**). The launcher checks the disc before anything starts.
3. Choose **Play** (or press **F5**). The first time, make a local profile and pick a starter look for your player card, then press Play again. Profile setup works offline. [Windows setup and controls](docs/windows.md)

Not sure which download to grab? The installer is the simplest.

| Package | Best for |
| --- | --- |
| `OpenKai2-Setup.exe` | Installing for your Windows account, with Start menu and uninstall entries. No administrator rights needed, and uninstalling keeps your disc cache and logs. |
| `OpenKai2.exe` | A single portable file. It unpacks its runtime while it runs and cleans up after the launcher and game close. |
| `OpenKai2-windows-x64.zip` | Unpacking the app into a folder of your choice. Keep its DLLs beside the EXE. |

The prerelease files are unsigned; `SHA256SUMS.txt` in the release lets you check them. [Download guide](docs/windows.md#downloads)

**Staying up to date.** The **Updates** page checks this repository's releases, with automatic updates on by default on the **Stable and prerelease** channel. Choose **Stable** to skip prereleases, or turn automatic updates off and use **Check now** and **Install**. Updates are checked against `SHA256SUMS.txt`, wait for the game and any saving to finish, keep recovery copies, and never download game files. Your settings, saves, backups and disc cache stay in `%LOCALAPPDATA%\OpenKai2`. [Launcher updates](docs/windows.md#launcher-updates)

> [!IMPORTANT]
> **Your disc, your game.** OpenKai2 ships no game data: no executables, disc images or disc assets. The game is read from your own USA disc image at every start. Before it plays, the launcher checks the game's executable against the known USA version and hashes every file on the disc.

## The Budokai collection

Budokai 2 is the main game and the most complete. The others run on the same runtime and share the launcher's settings. Pick Budokai 1, 1.5, 2, 2.5 or 3 on **Play** and the launcher sorts out the right runtime and discs for you, asks for any disc it's still missing, and brings along the saved options that game supports.

| Game | Disc you need (USA) | Where it stands |
| --- | --- | --- |
| **Dragon Ball Z: Budokai 2** | Budokai 2 (`SLUS-207.79`) | **Playable start to finish.** Dragon World has been played through all nine stages and the ending, at about 60 FPS. Dueling, World Tournament, saves and online play run here. [Validation](docs/dragon-world-validation.md) |
| **Dragon Ball Z: Budokai** | Budokai (`SLUS-205.91`) | **Playable in testing.** Menus, Story Mode, Duel, World Tournament, Practice, Edit Skills and saves, in 4:3 or true 16:9. [Notes](docs/budokai-1.md) |
| **Budokai 1.5** | Budokai (`SLUS-205.91`) and Budokai 3 (`SLUS-209.98`) | **In development.** Budokai's story, menus and modes with every fight played on Budokai 3's own engine in the same window. [Notes](docs/budokai-1.5.md) |
| **Budokai 2.5** | Budokai 2 (`SLUS-207.79`) and Budokai 3 (`SLUS-209.98`) | **In development.** Budokai 3 with Budokai 2's Dragon World, every fight on the real Budokai 3 engine, in one window. [Notes](docs/budokai-2.5.md) |
| **Dragon Ball Z: Budokai 3** | Budokai 3 (`SLUS-209.98`) | **In testing.** The original game at 60 FPS, without OpenKai2's enhancements. [Notes](docs/budokai-3.md) |

<details open>
<summary><strong>Each game in more detail</strong></summary>
<br>

**Dragon Ball Z: Budokai 2.** The intro, menus, versus fights and Dragon World all run, and Dragon World has been completed through all nine stages and the ending in playtesting. Next: stopping music pops and tracks that fail to resume after fights, and matching imported Budokai 3 moves to the right buttons. [Development status](docs/status.md)

**Dragon Ball Z: Budokai.** The game boots, checks the disc, plays the intro and attract battles, creates and loads its memory card save, and runs the main menu, Story Mode cutscenes, character and stage selection, Duel, World Tournament, Practice and Edit Skills, on the GPU and CPU renderers. It runs at the original 60 FPS or with high frame rate battles, and an optional HUD setting moves the capsule rings inside the screen. The randomizer covers Story Mode and World Tournament. Next: fixing reported mid-fight crashes, fighters and the camera flying away, and crackling audio. [Budokai](docs/budokai-1.md)

**Budokai 1.5.** Budokai's story and modes with every fight played on Budokai 3's own engine, shown inside the Budokai window: Budokai 3's real ki charge, Hyper Mode, Dragon Rush, Dragon Dash, teleport counters and combos. Budokai takes the result and carries on with its own victory screens and story. Tested in Duel, including a computer Dragon Rush and Battle Again.

**Budokai 2.5.** Budokai 3 is the main game, and **Dragon Universe** opens Budokai 2's Dragon World. Every fight, in the story and in Budokai 2's own modes, runs on Budokai 3's real battle engine, so its mechanics are the original ones, not a recreation. Both games share one window: Budokai 3 runs in the background and its picture and sound appear in the OpenKai2 window. It needs your Budokai 2 and Budokai 3 USA discs. [Budokai 2.5](docs/budokai-2.5.md)

**Dragon Ball Z: Budokai 3 (original).** Plays your Budokai 3 disc on its own at 60 FPS: Dragon Universe, Dueling, World Tournament and Practice, with the randomizer. It skips OpenKai2's additions (no high frame rate, PS2 load times, native internal resolution), while window, audio, controller, image effect and colour settings still apply. Longer Dragon Universe playthroughs are still being tested. [Budokai 3](docs/budokai-3.md)

</details>

## Playing

Work through the Dragon World story, grab a friend for local versus on one PC, or take on the World Tournament. Player 1 can use the keyboard or the first controller, and player 2 plays on the second controller. Xbox, PlayStation and most other pads work the same way, with Cross on the bottom face button.

| PS2 button | Default key |
| --- | --- |
| Move | Arrow keys or WASD |
| Cross (confirm) | X or Space |
| Triangle (back) | V |
| Circle | C |
| Start | Enter |

Change any of them on the **Controls** page: each PS2 button has a key, a second key and a controller button. Quick taps are kept until the game reads the pad, even when frames run slow. [Controls and saving](docs/windows.md#controls-and-saving)

| In game | What it does |
| --- | --- |
| **F3** | Instant replay of the last few seconds; press again to return early |
| **F5** / **F9** | Save and load a state (regular offline play) |
| **F6** | Cycle CPU difficulty for this session |
| **F1** | During an instant replay, switch between normal speed and half-speed slow motion |
| **Arrow keys / Page Up / Page Down** | During an instant replay, turn the camera around the fight and zoom; Backspace puts it back |
| **F2** | Save the last few seconds as an animated GIF clip |
| **F12** | Save a screenshot of the game to the launcher's Screenshots page |
| **Ctrl+Shift+G** | Friend requests, conversations and trophies over the game |

- **CPU difficulty Z1–Z6.** At higher levels the computer deals more damage, takes less, gains ki faster and recovers health between exchanges. Set it in Settings or change it with F6. [CPU difficulty](docs/cpu-difficulty.md)
- **Randomizer.** Gives you a random fighter from the roster for every Dragon World and World Tournament fight, with that fighter's own model, moves and skills. Every fight and every retry picks again, never the same fighter twice in a row. Only your side changes, and it's off in online play. [Randomizer](docs/windows.md#randomizer)
- **Music off, voices on.** **Music: Off** silences only the music tracks; voices, effects and movies still play.

## The XMB launcher

The first thing you'll see is **Original Wave**, an animated XMB-style home screen with a background scene you can pick yourself. Keyboard, mouse and XInput controllers all work, and the animations pause whenever the window is behind something else or minimised. Every time it opens it asks who's playing, so each player keeps their own profile.

- **Pages.** The dock holds **Play**, **Online**, **Speedrun**, **Mods**, **Settings** and **Updates**, reachable with **Alt+1** to **Alt+6**. **Arrange tabs** reorders or hides them. Controls and Saves are shortcuts on Play.
- **Five more layouts** to preview in **Settings → Launcher**, thirteen colour palettes, and lettering that scales with Windows display scaling. [Making the launcher your own](docs/windows.md#making-the-launcher-your-own)
- **Quick Access.** **Ctrl+K** finds any page, tool or single setting, launches a Budokai title by name, and keeps up to eight pinned actions. **Ctrl+Shift+K** or the controller's **View** button lists the actions for the current page, including all five games on Play.
- **Profiles and player cards.** Eleven presets, 16 animated frames and four card compositions. Compare covers in the design gallery and preview them in the Friends pop-out before saving. Player cards separate the overview, bio and activity, including public rooms and recent matches. [Profile appearance](docs/online.md#profile-appearance) · [Player cards](docs/online.md#player-cards)
- **Friends and messages.** Filter by availability, add friends by ID, and join or invite a friend from the Friends pop-out. **Ctrl+M** messages online friends. [Friends and invites](docs/online.md#friends-and-invites)
- **Play history.** Hold **F2** or the right stick button on a game tile for its play time, last session and trophies; **Game → Play history** compares all titles.
- **Discord.** Activity from the launcher and the game, which you can limit to the game only or turn off, plus a companion bot with release, support and match-finding commands. [Discord integration](docs/discord.md)

<details>
<summary><strong>Controller and keyboard shortcuts</strong></summary>
<br>

| Controller | Keyboard | Action |
| --- | --- | --- |
| D-pad or left stick | Arrow keys | Move focus |
| A | Enter | Select |
| B | Esc or Alt+Left | Back |
| Bumpers | Ctrl+Page Up / Page Down | Switch tabs or home categories |
| X | | Open the Finder |
| Y | | Open Notifications |
| View | Ctrl+Shift+K | Actions for this page |
| | Ctrl+K | Quick Access |
| | Ctrl+Shift+N | Notifications inbox |
| | F11 | Fullscreen the launcher, or back to a window |
| | F1 | Help and shortcuts |
| | Ctrl+O | Choose an ISO |
| | F5 | Start the game after the disc check |
| | Ctrl+L | Open the logs |
| | Ctrl+R | Refresh Saves, Mods, Online or Achievements; check for updates on Updates |
| | Ctrl+S | Save the profile you're editing |
| | Ctrl+Z / Ctrl+Shift+Z | Undo or redo a settings or colour change |

[Launcher shortcuts and support tools](docs/windows.md#launcher-shortcuts-and-support-tools)

</details>

## Graphics and performance

| | On a PS2 | In OpenKai2 |
| --- | --- | --- |
| **Picture** | 640×448 | Native, 2×, 3× or 4× (up to 2560×1792) on Direct3D 12 or Vulkan |
| **Screen shape** | 4:3 | Widescreen as an option |
| **Frame rate on screen** | 60 frames a second | A display cap up to 240 FPS, or none; the game itself keeps its original 60 |
| **Fights** | 60 frames a second | **High frame rate** draws fights at 120, 180 or 240 in Budokai 2 and Budokai 1, blending fighter and camera movement between game frames |
| **Input delay** | The original's | **Run-ahead** simulates extra frames in regular offline play and scales back when your PC can't keep up |
| **Textures** | The disc's own | Optional HD texture packs at 2× and above |
| **Edges and scaling** | The original's | FXAA (three strengths), NFAA and DLAA anti-aliasing, FSR 1 upscaling, image effects and colour correction |
| **Loading** | DVD drive speed | **Accurate (PS2)** by default, or **Fastest (this PC)** |

- **Renderers.** **Direct3D 12** is the default. If it can't start, the game falls back to **Vulkan**, then to the **CPU** renderer, which draws at the native PS2 resolution, and the startup log says why.
- **Auto resolution.** Picks the smallest size that covers your window or screen: 2× for 720p, 3× for 1080p, 4× for 1440p and 4K. It starts lower on integrated GPUs or cards with less memory, and can lower the resolution when the GPU falls behind.
- **Timing stays original.** A higher display cap or high frame rate never speeds up the game itself.

[Graphics settings](docs/graphics.md) · [High frame rate](docs/windows.md#high-frame-rate) · [Display frame limit](docs/windows.md#display-frame-limit) · [Loading and run-ahead](docs/windows.md#loading-times)

## Saves, speedruns and achievements

- **Memory cards and backups.** The **Saves** page imports supported memory-card saves and makes ZIP backups. Your card files live in the disc cache. [Memory-card backups](docs/windows.md#save-import-and-backups)
- **Save states.** **F5** saves and **F9** loads the whole console state in regular offline play. Budokai 1, 1.5, 2.5 and 3 have their own slot. A state needs the same build and disc it was made with. [Save states](docs/save-states.md)
- **Instant replay.** **F3** replays the last 7 to 9 seconds of play, then returns you to the moment you pressed it, in every game. You can turn and zoom the camera during it. [Instant replay](docs/save-states.md#instant-replay)
- **Speedrun mode.** Category profiles based on the speedrun.com rules for Budokai 2, with automatic Dragon World and World Tournament timing, splits, an on-screen overlay, LiveSplit support, optional permadeath and a checksummed run log. Each Z difficulty is its own local category, mods aren't loaded, and load times always follow the PS2. Check the category rules before submitting a run. [Speedrun guide](docs/speedrun.md)
- **Achievements.** 46 Budokai 2 goals and 15 trophies each for Budokai 1, 1.5, 2.5 and 3, plus weekly challenges and monthly challenges that rotate each month. Select a title to see its local trophies and linked RetroAchievements progress. [Achievements guide](docs/achievements.md)

## Online and experimental

All of these work today, but they're still being tested. Expect a few rough edges, and please report anything odd you run into.

- **Online versus and rollback.** Host a room, accept an invite, or join by address. Both PCs need the same OpenKai2 version and the Budokai 2 USA disc. Rooms marked **RELAY** send match data through the online service, which can add latency, and a match can resync from the host up to three times after a desync. Online play uses a copy of the host's memory card and turns off mods, save states, the randomizer and speedrun mode. [Online play](docs/online.md#in-the-match) · [Rollback](docs/online.md#rollback)
- **Friends over the game.** **Ctrl+Shift+G** opens friend requests, conversations and trophies while you play. [Friends and invites](docs/online.md#friends-and-invites)
- **Cross-game imports.** The **Mods** page manages packages and load order. Budokai 3 movesets, stage imports and new roster slots are experimental: imported fighters use basic Budokai 3 animations, ki blasts may not fire, and moving stage objects and some stage-wide effects aren't supported yet. [Modding](docs/modding.md) · [Import limits](docs/modding.md#what-can-be-imported-so-far)
- **Budokai 1, 1.5, 2.5 and 3.** See [the collection](#the-budokai-collection) for where each one stands.

## Under the hood

For the curious, here's roughly how the pieces fit together.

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

- **Game code.** The Emotion Engine code is translated ahead of time with PS2Recomp. The runtime keeps the console's execution model: thread scheduling, interrupts, DMA and the IOP. Where the recompiler splits a function right after a branch, the build copies the missing instruction back from the game's executable.
- **IOP modules.** The sound, streaming, memory card and controller modules on each disc are compiled to native code when the build is given the disc. Each instruction is checked before its native version runs, so modified or unknown code runs on the IOP interpreter instead.
- **Vector units.** VU1 microprograms on the disc are compiled to native code at build time. Programs the build did not see run on PCSX2's microVU recompiler. [Vector execution](docs/vector-runtime.md)
- **Graphics.** Direct3D 12 and Vulkan draw the console's graphics on the GPU, with a CPU fallback. Tests compare video memory across drawing, transfers, palettes, depth tests and presentation.
- **Sound.** PCSX2's SPU2 core mixes voices, effects and music at 48 kHz, with volume control and time stretching for slow frames.

Component tests run on Windows and Linux for every change and compare the runtime against independent models, and every natively compiled module is run against its interpreter. [Development status](docs/status.md)

<details>
<summary><strong>Build it yourself</strong></summary>
<br>

You need Windows 10 or 11 (x64) with SSE4.1, Visual Studio 2022 or Build Tools 2022 with **Desktop development with C++**, Python 3.10+, Git and CMake 3.21+ on your PATH, and your own Budokai 2 USA ISO. The first build downloads PS2Recomp and the development dependencies, then generates and compiles the game code on your PC. From the repository root in PowerShell:

```powershell
python tools/native/build-windows.py --iso "D:\Games\Budokai 2 USA.iso" --jobs 2
```

The builder checks the disc before translating its executable; the supported executable's SHA-256 is `431568221bb744a6affc47dc91144b24892839d4d1ab8236bee1e03d83e6b898`. Output goes to `.local/openkai2/budokai2-native/`. A Windows build can also be cross-compiled on Linux with llvm-mingw.

The component tests need only Python 3.10+, CMake and a C++17 compiler, and no game data:

```sh
python -m unittest discover -s tests -v
python tools/probes/run.py --skip-retail
```

[Building OpenKai2](docs/building.md) · [Windows build and startup](docs/windows.md#build-requirements) · [Contribution guidelines](CONTRIBUTING.md)

</details>

## Known issues

It isn't finished yet. These are the problems you're most likely to bump into, with what helps for now.

- **Music can go quiet after a fight or on the way back to character select.** Set **Music** to **Off** for offline play if it's distracting; voices, effects and movie audio stay on. [Music playback](docs/known-issues.md#music-playback)
- **Heavy fights can slow down at high internal resolutions.** If you fixed the resolution at 2× to 4×, try **Auto** or **Native**. Lowering it helps when drawing is the bottleneck. [Internal resolution](docs/graphics.md#internal-resolution)
- **RetroAchievements may say the disc isn't supported by its set.** The official Budokai 2 set needs the Skill Cheat Patch, and Budokai 3 needs USA Greatest Hits. Stock discs still show account progress and earn local trophies. [RetroAchievements](docs/achievements.md#retroachievements)
- **Online matches need matching versions.** If the launcher refuses to start a match, check that both players have the same OpenKai2 version and disc. [Online versus](docs/known-issues.md#online-versus)

[Every known issue and workaround](docs/known-issues.md)

## Help and reporting

If something breaks, a report with the right log attached makes it much easier to fix.

- **[Report a problem](https://github.com/7v0biscuit/OpenKai2/issues/new/choose)** with your version, the game mode or launcher page, the steps that cause it, and whether the window closes or stays open. Attach the log that fits: `startup.log` for Budokai 2 and 2.5, `budokai1.log` for Budokai 1 and 1.5, `budokai3.log` for Budokai 3, or `launcher.log` for the launcher and import tools. They're all in `%LOCALAPPDATA%\OpenKai2\logs`, and **Ctrl+L** opens the folder. [Reporting guide](docs/known-issues.md#reporting-a-problem)
- **Changes between builds** are in the [release notes](https://github.com/7v0biscuit/OpenKai2/releases) and in [docs/release-notes](docs/release-notes).
- **Development status** is in [docs/status.md](docs/status.md), and the [contribution guidelines](CONTRIBUTING.md) cover sending changes.

## Credits

OpenKai2 wouldn't exist without these projects. Full notices are in [NOTICE](NOTICE) and [third_party](third_party).

| Project | Used for |
| --- | --- |
| [PS2Recomp](https://github.com/ran-j/PS2Recomp) by ran-j and contributors | Translating the game code |
| [PCSX2](https://github.com/PCSX2/pcsx2) by the PCSX2 Dev Team | The SPU2 sound core, and the microVU recompiler and vector core for VU1 |
| [FidelityFX Super Resolution 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) by AMD | Spatial upscaling |
| [rcheevos](https://github.com/RetroAchievements/rcheevos) by RetroAchievements.org | RetroAchievements support |
| SoundTouch by Olli Parviainen | Music time stretching |
| minimp3 | Launcher MP3 playback |
| Bangers, Inter and Barlow Condensed | Fonts (OpenKai2 Display, the launcher's lettering, is derived from Bangers) |

## License

OpenKai2's own code is under [GPL-3.0-only](LICENSE). Bundled third-party code keeps its own licenses, listed in [NOTICE](NOTICE). The fonts are under the SIL Open Font License.

*Dragon Ball Z* and *Budokai* belong to their respective owners. OpenKai2 is an independent fan project and is not affiliated with or endorsed by them.
