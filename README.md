<div align="center">

# OpenKai2

**Dragon Ball Z: Budokai 2 on Windows**

An independent fan project that brings the PS2 game to Windows through [PS2Recomp](https://github.com/ran-j/PS2Recomp).

[![Windows prerelease](https://img.shields.io/github/v/release/7v0biscuit/OpenKai2?include_prereleases&label=Windows%20prerelease&color=0078D4)](https://github.com/7v0biscuit/OpenKai2/releases)
[![Component tests](https://github.com/7v0biscuit/OpenKai2/actions/workflows/probes.yml/badge.svg?branch=main)](https://github.com/7v0biscuit/OpenKai2/actions/workflows/probes.yml)
[![GPL-3.0-only](https://img.shields.io/badge/license-GPL--3.0--only-blue)](LICENSE)

**[Download for Windows](https://github.com/7v0biscuit/OpenKai2/releases)** · [Setup and controls](docs/windows.md) · [Online play](docs/online.md)

Windows 10 or 11 x64 · An SSE4.1-capable CPU · Your original Budokai 2 USA ISO

</div>

Dragon World has been completed through all nine stages and the ending in playtesting. OpenKai2 is available as a development prerelease. [Playtest record](docs/dragon-world-validation.md) · [Known issues](docs/known-issues.md)

## Get started

| Download | How to use it |
| --- | --- |
| **OpenKai2-Setup.exe** | Install for your Windows account with a Start menu shortcut. |
| **OpenKai2.exe** | Launch the portable app directly. |
| **OpenKai2-windows-x64.zip** | Extract the archive and run the executable. Keep the DLLs beside it. |

Open the launcher, choose your **Budokai 2 USA ISO**, and select **Play**. OpenKai2 verifies the disc before launch. Downloads contain the runtime and its dependencies. Game files are excluded.

## What’s in OpenKai2

| Feature | What you can do |
| --- | --- |
| **Game modes** | Play Dragon World, local versus, or World Tournament. Enable the character randomizer for Dragon World and Tournament fights, or select Z1–Z6 CPU difficulty. |
| **Launcher** | Use the animated Original Wave home or choose a different layout in **Settings → Launcher**. Find tools with **Ctrl+K**, remap controls, check for updates, and manage profiles from the launcher. |
| **Graphics and input** | Choose OpenGL 4.3, Vulkan, or CPU rendering. Adjust internal resolution, HD textures, widescreen, anti-aliasing, upscaling, and optional offline run-ahead. [Graphics guide](docs/graphics.md) |
| **Online versus** | Browse password-protected or public rooms, host, join by address, send invites, and manage friends from player cards. Online play is experimental and players should use the same version. [Online guide](docs/online.md) |
| **Speedruns and achievements** | Track timed Dragon World and World Tournament categories with splits, permadeath options, and checksummed run logs. Earn built-in achievements or connect RetroAchievements. [Speedrun guide](docs/speedrun.md) · [Achievements](docs/achievements.md) |
| **Mods and saves** | Import supported characters, movesets, and stages. Back up or restore memory cards and use save states in regular offline play. [Modding](docs/modding.md) · [Save states](docs/save-states.md) |

The [release notes](https://github.com/7v0biscuit/OpenKai2/releases) cover the latest launcher changes, including animated backgrounds, new profile colors, profile ID search, and alerts that stay steady once they open.

## Roadmap

- **Dragon Ball Z: Budokai:** a native Windows build of the first game, using your own supported disc.
- **Dragon Ball Z: Budokai 3:** native Windows support for the third game, including its combat and Dragon Universe. A source-build option is already in development.
- **Budokai 2.5:** a fusion mode that brings Budokai 3’s full combat system, mechanics, and other gameplay additions into Budokai 2, with Dragon World and the rest of Budokai 2 as the foundation. The current development build runs Budokai 3 through OpenKai2. Blending the two games is the longer-term goal. [Budokai 2.5 development notes](docs/budokai-2.5.md)

## Support and development

- **Known issues:** Some music tracks may fail to load after battles. Imported Budokai 3 stages and movesets have limitations. [Details and workarounds](docs/known-issues.md)
- **Bug reports:** Include your OpenKai2 version, steps to reproduce, and `startup.log` from `%LOCALAPPDATA%\OpenKai2\logs`. [Report an issue](https://github.com/7v0biscuit/OpenKai2/issues/new/choose)
- **Build and contribute:** [Build instructions](docs/building.md) · [Development status](docs/status.md) · [Contributing](CONTRIBUTING.md)

## License

OpenKai2 is licensed under [GPL-3.0-only](LICENSE). Third-party credits are in [NOTICE](NOTICE). Game content and trademarks belong to their respective owners.
