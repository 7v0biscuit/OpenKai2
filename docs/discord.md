# Discord activity and companion bot

The Windows launcher and game send Rich Presence activity through the local
Discord desktop app. The companion bot runs separately and provides release,
support, and match-finding commands in a Discord server.

## Choose what to share

Open **Settings → Launcher → Discord activity**.

| Setting | What Discord can show |
| --- | --- |
| **Off** | OpenKai2 clears its activity. |
| **Game only** | The game shares activity while it is starting or running. |
| **Launcher & game** | Discord can show launcher and game activity. This is the default for existing settings with sharing enabled. |

Discord's activity privacy settings control who can see the card. Sharing
uses the desktop client on the same PC. OpenKai2 can launch and play while
Discord is closed.

## Activity cards

- **Launcher.** Shows when you're hosting or joining a lobby, customizing
  your player card, browsing achievements or screenshots, preparing a speedrun,
  managing mods, or using a local tournament or settings. Launcher activity
  pauses during play and resumes after the game closes.
- **Budokai 2 and 2.5.** Each uses its own title. The card can show the menus,
  Dragon World, World Tournament, an offline battle, or its results. Speedrun
  sessions show their category. Online versus shows when the match is
  connecting, playing, or finished.
- **Budokai, Budokai 1.5, and Budokai 3.** Each shows its own title and whether
  it is starting or playing offline.

Cards include elapsed session time, the OpenKai2 icon, and links to the Windows
downloads and the relevant guide. They contain no player names, room codes,
network addresses, disc paths or save names.

### Set up the artwork

The desktop client uses Discord application ID `1565006652468625510`. The
application owner can upload the [OpenKai2 icon](../packaging/windows/openkai2-discord.png)
in its Developer Portal under **Rich Presence → Art Assets** with the key
`openkai2`. Discord hosts the image and can cache it after changes.

## Companion bot commands

| Command | What it does |
| --- | --- |
| `/openkai2 download` | Finds the latest Windows build on GitHub, including prereleases, and links to Windows setup. |
| `/openkai2 status` | Shows the Windows release status and links to the feature overview and known issues. |
| `/openkai2 help` | Links to setup, online play and bug reporting. |
| `/openkai2 play` | Posts a match card for a casual match, first to 3, or first to 5. |

The download, status and help replies are visible to the person running the
command. Match cards are visible in the channel and have one opponent slot.
Players can join or leave it. The host can close the card, and idle cards
expire after 15 minutes. Use the launcher to start the actual match. Match
cards live in memory, so restarting the bot ends their interactive sessions.
[Online setup](online.md)

### Run the bot

1. Create a dedicated application with a bot in the [Discord Developer Portal](https://discord.com/developers/applications).
2. Install it in your server with the `bot` and `applications.commands` scopes.
   Let it view channels, send messages, and embed links in the channels where
   you want it to work. The bot uses slash commands and buttons, so Message
   Content, Server Members, and Presence privileged intents can stay off.
3. On the bot host, use Python 3.9 or later and install the dependencies from
   the repository root.

   ```sh
   python -m venv .venv
   . .venv/bin/activate
   python -m pip install -r tools/discord/requirements.txt
   ```

4. Set `OPENKAI2_DISCORD_BOT_TOKEN` in the host's secret store or process
   environment. To register commands for one server, also set
   `OPENKAI2_DISCORD_GUILD_ID` to that server's ID. Leaving it unset registers
   the commands for the application globally.
5. Run `python tools/discord/bot.py` and try `/openkai2 help` in your server.

The bot token belongs on the bot host. Desktop activity uses the existing
public application ID and needs only the local Discord client.
