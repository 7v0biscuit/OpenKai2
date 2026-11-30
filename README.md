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
  <a href="#roadmap">Roadmap</a> ·
  <a href="#support">Support</a>
</p>

<p align="center">
  <a href="https://github.com/7v0biscuit/OpenKai2/releases"><img src="https://img.shields.io/github/v/release/7v0biscuit/OpenKai2?include_prereleases&amp;label=Windows%20prerelease&amp;color=8b451d" alt="Current Windows prerelease"></a>
  <a href="https://github.com/7v0biscuit/OpenKai2/actions/workflows/probes.yml"><img src="https://github.com/7v0biscuit/OpenKai2/actions/workflows/probes.yml/badge.svg?branch=main" alt="Component test status"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0--only-46566c" alt="GPL-3.0-only license"></a>
</p>

## Quick start

**Requires Windows 10 or 11 (x64), a CPU with SSE4.1, and your original Budokai 2 USA ISO.** The download contains the launcher, runtime, and dependencies.

1. Pick a package from the [Windows releases](https://github.com/7v0biscuit/OpenKai2/releases).
2. Open OpenKai2 and select your **Budokai 2 USA ISO**. The launcher verifies the disc before launch.
3. Select **Play**. [Windows setup and controls](docs/windows.md)

| Package | When to use it |
| --- | --- |
| **OpenKai2-Setup.exe** | Install for your Windows account and get a Start menu shortcut. |
| **OpenKai2.exe** | Run the portable app directly. |
| **OpenKai2-windows-x64.zip** | Unpack the app and run the executable alongside its DLLs. |

## Inside OpenKai2

### Play Dragon World, local versus, and World Tournament

Follow Dragon World from the first stage to the ending, challenge a friend locally, or enter World Tournament. Try the character randomizer in Dragon World and Tournament fights, or set the CPU difficulty from Z1 to Z6. All nine Dragon World stages and the ending have been completed in playtesting. [Playtest record](docs/dragon-world-validation.md) · [CPU difficulty](docs/cpu-difficulty.md)

### Make the launcher and game your own

Start on the animated **Original Wave** home or switch layouts in **Settings → Launcher**. Press **Ctrl+K** to find a page or tool. Edit profile colors, remap controls, and choose OpenGL 4.3, Vulkan, or CPU rendering. Tune the internal resolution, widescreen, upscaling, and HD textures. Import supported characters, movesets, and stages, or back up your memory card and use save states offline. [Launcher guide](docs/windows.md) · [Graphics](docs/graphics.md) · [Modding](docs/modding.md) · [Save states](docs/save-states.md)

### Connect, compete, and track your runs

Host or browse online rooms, join by address, send invites, and add friends from player cards. Online versus is experimental and works best when players use the same version. Time Dragon World and World Tournament runs with splits, optional permadeath, and checksummed run logs. Earn built-in achievements or connect RetroAchievements. [Online play](docs/online.md) · [Speedrun tools](docs/speedrun.md) · [Achievements](docs/achievements.md)

## Roadmap

| Project | Direction |
| --- | --- |
| **Dragon Ball Z: Budokai** | Native Windows support for the first game, using your own supported disc. |
| **Dragon Ball Z: Budokai 3** | A native development build runs the main menu modes, including Dragon Universe, Dueling, World Tournament, and Practice. Longer story playthroughs are still being tested. [Development notes](docs/budokai-2.5.md#status) |
| **Budokai 2.5** | The long-term fusion project brings Budokai 3’s full combat system, mechanics, and gameplay additions into Budokai 2, with Dragon World and the rest of Budokai 2 as the foundation. The current development mode runs Budokai 3 through the OpenKai2 runtime. [Budokai 2.5 development notes](docs/budokai-2.5.md) |

## Support

- Check the [known issues and workarounds](docs/known-issues.md) for current audio and import limitations. See the [release notes](https://github.com/7v0biscuit/OpenKai2/releases) for changes between builds.
- Include your version, steps to reproduce, and `startup.log` from `%LOCALAPPDATA%\OpenKai2\logs` when you [report an issue](https://github.com/7v0biscuit/OpenKai2/issues/new/choose).
- Find [build instructions](docs/building.md), [development status](docs/status.md), and [contribution guidelines](CONTRIBUTING.md).

## License

OpenKai2 is licensed under [GPL-3.0-only](LICENSE). Third-party credits are in [NOTICE](NOTICE). Game content and trademarks belong to their respective owners.
