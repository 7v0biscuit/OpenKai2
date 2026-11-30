# SPDX-License-Identifier: GPL-3.0-only
"""The optional OpenKai2 Discord companion bot."""

import asyncio
import json
import logging
import os
import time
from dataclasses import dataclass
from typing import Literal
from urllib.parse import quote
from urllib.request import Request, urlopen

import discord
from discord import app_commands

REPOSITORY = "https://github.com/7v0biscuit/OpenKai2"
RELEASES = f"{REPOSITORY}/releases"
WINDOWS_GUIDE = f"{REPOSITORY}/blob/main/docs/windows.md#downloads"
ONLINE_GUIDE = f"{REPOSITORY}/blob/main/docs/online.md"
ISSUES = f"{REPOSITORY}/blob/main/docs/known-issues.md"
FEATURES = f"{REPOSITORY}#inside-openkai2"
COLOR = 0xE47B29
LOG = logging.getLogger(__name__)


@dataclass(frozen=True)
class WindowsRelease:
    tag: str
    prerelease: bool

    @property
    def url(self):
        return f"{RELEASES}/tag/{quote(self.tag, safe='')}"

    @property
    def label(self):
        status = "Windows prerelease" if self.prerelease else "Windows release"
        return f"{discord.utils.escape_markdown(self.tag)} • {status}"


def fetch_windows_release():
    request = Request(
        "https://api.github.com/repos/7v0biscuit/OpenKai2/releases?per_page=10",
        headers={"Accept": "application/vnd.github+json", "User-Agent": "OpenKai2-Discord"},
    )
    with urlopen(request, timeout=5) as response:
        releases = json.loads(response.read(1024 * 1024))
    for release in releases:
        if release["draft"]:
            continue
        windows_assets = {"OpenKai2-Setup.exe", "OpenKai2.exe", "OpenKai2-windows-x64.zip"}
        if windows_assets.intersection(asset["name"] for asset in release["assets"]):
            return WindowsRelease(release["tag_name"], release["prerelease"])
    return None


def link_buttons(*links):
    view = discord.ui.View()
    for label, url in links:
        view.add_item(discord.ui.Button(label=label, url=url))
    return view


class MatchCard(discord.ui.View):
    def __init__(self, host_id: int, match_format: str):
        super().__init__(timeout=900)
        self.host_id = host_id
        self.match_format = match_format
        self.player_id = None
        self.message = None
        self.lock = asyncio.Lock()
        self.add_item(discord.ui.Button(label="Online setup", url=ONLINE_GUIDE))

    def embed(self, player_id, status=""):
        if not status:
            status = "Ready to play" if player_id else "Looking for an opponent"
        embed = discord.Embed(title=f"OpenKai2 versus • {self.match_format}", color=COLOR)
        embed.add_field(name="Host", value=f"<@{self.host_id}>")
        embed.add_field(name="Opponent", value=f"<@{player_id}>" if player_id else "Open slot")
        embed.add_field(name="Status", value=status, inline=False)
        embed.description = (
            "Start the match from the OpenKai2 launcher. Both players need the same "
            "OpenKai2 version and an original Budokai 2 USA disc."
        )
        if status in ("Looking for an opponent", "Ready to play"):
            embed.set_footer(text="Expires after 15 minutes of inactivity")
        return embed

    @discord.ui.button(label="Join / leave", style=discord.ButtonStyle.primary)
    async def join_or_leave(self, interaction: discord.Interaction, button: discord.ui.Button):
        async with self.lock:
            player = interaction.user.id
            if self.is_finished():
                await interaction.response.send_message("This match card has closed.", ephemeral=True)
                return
            if player == self.host_id:
                await interaction.response.send_message("You're hosting this match.", ephemeral=True)
                return
            if self.player_id is not None and self.player_id != player:
                await interaction.response.send_message("This match already has an opponent.", ephemeral=True)
                return
            new_player = None if player == self.player_id else player
            await interaction.response.edit_message(embed=self.embed(new_player))
            self.player_id = new_player

    @discord.ui.button(label="Close", style=discord.ButtonStyle.secondary)
    async def close_card(self, interaction: discord.Interaction, button: discord.ui.Button):
        async with self.lock:
            if interaction.user.id != self.host_id or self.is_finished():
                await interaction.response.send_message("Only the host can close an open match card.", ephemeral=True)
                return
            await interaction.response.edit_message(embed=self.embed(self.player_id, "Closed by host"), view=None)
            self.stop()

    async def on_timeout(self):
        async with self.lock:
            if self.message:
                try:
                    await self.message.edit(embed=self.embed(self.player_id, "Expired"), view=None)
                except (discord.NotFound, discord.Forbidden):
                    pass
                except discord.HTTPException:
                    LOG.warning("Could not update an expired match card")


class OpenKai2Commands(app_commands.Group):
    def __init__(self):
        super().__init__(name="openkai2", description="OpenKai2 downloads, help and match finding", guild_only=True)
        self.release = None
        self.refresh_at = 0.0
        self.release_lock = asyncio.Lock()

    async def current_release(self):
        async with self.release_lock:
            if time.monotonic() >= self.refresh_at:
                try:
                    self.release = await asyncio.to_thread(fetch_windows_release)
                except (OSError, ValueError, TypeError, KeyError) as error:
                    LOG.warning("Could not refresh the Windows release (%s)", type(error).__name__)
                    self.refresh_at = time.monotonic() + 60
                else:
                    self.refresh_at = time.monotonic() + 300
            return self.release

    @app_commands.command(description="Get the latest official Windows download")
    async def download(self, interaction: discord.Interaction):
        await interaction.response.defer(ephemeral=True, thinking=True)
        release = await self.current_release()
        title = release.label if release else "OpenKai2 for Windows"
        url = release.url if release else RELEASES
        embed = discord.Embed(title=title, url=url, color=COLOR,
                              description="Requires Windows 10 or 11 (x64), SSE4.1, and your original Budokai 2 USA ISO.")
        embed.add_field(name="Installer", value="`OpenKai2-Setup.exe` adds a Start menu shortcut.")
        embed.add_field(name="Portable", value="`OpenKai2.exe` runs without installing.")
        await interaction.followup.send(embed=embed, view=link_buttons(("Download", url), ("Windows setup", WINDOWS_GUIDE)),
                                        ephemeral=True)

    @app_commands.command(description="Check release status, feature availability and known issues")
    async def status(self, interaction: discord.Interaction):
        await interaction.response.defer(ephemeral=True, thinking=True)
        release = await self.current_release()
        embed = discord.Embed(
            title=release.label if release else "OpenKai2 release status",
            url=release.url if release else RELEASES,
            description="Check the feature guide for current release features and experimental options.",
            color=COLOR,
        )
        await interaction.followup.send(embed=embed,
                                        view=link_buttons(("Features", FEATURES), ("Known issues", ISSUES)),
                                        ephemeral=True)

    @app_commands.command(description="Get setup, online play and bug-reporting help")
    async def help(self, interaction: discord.Interaction):
        embed = discord.Embed(
            title="OpenKai2 help",
            description="Use `/openkai2 download` to get the Windows build, `/openkai2 status` for current limits, or "
                        "`/openkai2 play` to invite an opponent in this channel.",
            color=COLOR,
        )
        await interaction.response.send_message(
            embed=embed,
            view=link_buttons(("Windows setup", WINDOWS_GUIDE), ("Online guide", ONLINE_GUIDE),
                              ("Report a bug", f"{REPOSITORY}/issues/new/choose")),
            ephemeral=True,
        )

    @app_commands.command(description="Post an OpenKai2 versus match card in this channel")
    @app_commands.describe(match_format="Choose a casual set or how many wins to play for")
    @app_commands.checks.cooldown(1, 30, key=lambda interaction: (interaction.guild_id, interaction.user.id))
    async def play(self, interaction: discord.Interaction,
                   match_format: Literal["Casual", "First to 3", "First to 5"] = "Casual"):
        card = MatchCard(interaction.user.id, match_format)
        await interaction.response.send_message(embed=card.embed(None), view=card)
        card.message = await interaction.original_response()

    async def on_error(self, interaction: discord.Interaction, error: app_commands.AppCommandError):
        if isinstance(error, app_commands.CommandOnCooldown):
            message = f"Try posting another match card in {max(1, round(error.retry_after))} seconds."
        else:
            LOG.warning("Discord command failed (%s)", type(error).__name__)
            message = "OpenKai2 couldn't complete this command. Try again in a moment."
        if interaction.response.is_done():
            await interaction.followup.send(message, ephemeral=True)
        else:
            await interaction.response.send_message(message, ephemeral=True)


class Bot(discord.Client):
    def __init__(self, guild_id):
        super().__init__(intents=discord.Intents(guilds=True), allowed_mentions=discord.AllowedMentions.none(),
                         activity=discord.Game(name="OpenKai2 • /openkai2"))
        self.tree = app_commands.CommandTree(self)
        self.guild = discord.Object(id=guild_id) if guild_id else None
        self.tree.add_command(OpenKai2Commands(), guild=self.guild)

    async def setup_hook(self):
        await self.tree.sync(guild=self.guild)


def main():
    token = os.environ.get("OPENKAI2_DISCORD_BOT_TOKEN")
    if not token:
        raise SystemExit("Set OPENKAI2_DISCORD_BOT_TOKEN before starting the bot.")
    guild_id = os.environ.get("OPENKAI2_DISCORD_GUILD_ID")
    if guild_id and not (guild_id.isdecimal() and int(guild_id) > 0):
        raise SystemExit("OPENKAI2_DISCORD_GUILD_ID must be a numeric Discord server ID.")
    logging.basicConfig(level=logging.INFO)
    Bot(int(guild_id) if guild_id else None).run(token)


if __name__ == "__main__":
    main()
