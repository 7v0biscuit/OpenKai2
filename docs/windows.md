# Windows build and startup

Gameplay has been verified through completion in playtesting. Current work
focuses on music playback and mod tools.

## Launcher preferences

The bottom dock has six pages: **Play**, **Online**, **Speedrun**, **Mods**,
**Settings** and **Updates**. **Controls** and **Saves & backups** are shortcuts
on Play, with a **Back to Play** button on each page. Alt+1 to Alt+6 (or
Ctrl+1 to Ctrl+6) follow the visible dock order. **Arrange tabs** reorders or
hides tabs; Play and Settings remain visible. Existing tab arrangements keep
their relative order when the two Play tools move out of the dock.

**Ctrl+K** searches pages and tools from the keyboard. The header search bar is removed.
Use the arrow keys and Enter to open a result; Esc returns to the previous page. Search for a specific Budokai title to launch it directly. In Settings, Enter in the search box focuses the first result, and Esc clears the query.
Hover over a dock tab to see its keyboard shortcut. **Ctrl+O** selects an ISO,
**F5** starts the game after verification, and **Ctrl+L** opens logs.
Each time OpenKai2 opens, the sign-in screen asks who is playing. Pick a profile
with the arrow keys, the mouse or a controller, then press Enter to sign in. The
last profile you used is selected first. Choose **New profile** to add another
one; with no profiles yet, the screen opens profile setup. If you launch from a
terminal, `OpenKai2 --create-profile "Player name"` sets up the first profile.
Profile setup works without an internet connection.
**Alt+Left** or **Esc** returns from a detail page. In dropdowns, Enter confirms
a choice and Esc cancels it; browsing the list does not change saved settings.

**Play** keeps the game panel, ISO verification, current release notes and
profile shortcuts together. Thirteen color palettes coordinate the launcher.
Bundled OpenKai2 Display lettering gives the interface a Budokai-inspired comic style
and scales with Windows display scaling. The profile panel customizes your
local profile. Friends appear on the left, the game and Play tools in the
middle, and selected-room details on the right.
Pick Budokai 1, 1.5, 2, 2.5 or 3 on Play. The launcher selects its runtime and discs and applies the saved options that title supports. A configured Budokai 2 speedrun category stays available when you return to that game.

**Verify ISO** checks the selected disc or lets you choose another one.
Smaller windows scroll the
page while the header and navigation dock stay in place. The overlay editor
keeps its preview available by scrolling instead of hiding it.

See [Online play](online.md) and
[Speedrun mode](speedrun.md). **Settings** groups display mode, resolution, aspect ratio,
frame rate cap and VSync; CPU difficulty, HD textures, music, the FPS
counter and the randomizer (**Game**, see below); renderer, anti-aliasing (FXAA, FXAA High or FXAA Ultra),
texture filtering, upscaling and internal resolution (**Graphics**); and the
launcher's look (**Launcher**, see below) (see
[Internal resolution and HD textures](graphics.md)). **Music:
Off** silences the game's music tracks only; voices, sound effects and videos
still play. Lists support mouse and keyboard selection. Changes save
automatically and apply to the next game session; an already running game keeps
its launch settings. Borderless mode uses the desktop resolution. **Restore
defaults** resets only display and graphics settings, preserving the ISO, saves
and update preferences.

### Randomizer

**Randomizer: On** gives you a random character from the Budokai 2 roster for
every fight in Dragon World and the World Tournament, with that character's own
model, moves and skills. In Dragon World the story scene and the "Battle!"
screen show the ally you chose, then the fight loads the random character. Every fight and every retry after a loss picks again, and the
same character never comes twice in a row. Only your character changes: the
CPU's character, skills and difficulty stay as the game set them. Dueling and
Babidi's Spaceship are not affected, and the randomizer is off in online play.
A message in the corner names your new character when a fight starts.
Budokai 2.5 uses the same randomizer. It also covers Story Mode and the World
Tournament in Budokai 1 and 1.5, and Dragon Universe and the World Tournament
in Budokai 3 (see [Budokai 1](budokai-1.md) and [Budokai 3](budokai-3.md)).

### Making the launcher your own

- **Interface style:** **Wave home** (the default) opens on an animated menu bar
  over a moving sky, with glass panels and pages that slide in. **Classic** keeps
  the dock layout. Older settings switch to Wave home once; after that your
  choice is kept. In Wave home, Start on, Arrange tabs and Theme colors apply
  to the home menu and pages, and parts that only exist in Classic are hidden
  from the Theme colors list.

  The home menu opens on the category and item you last used. The Play item
  shows when you last played and your total play time, counted from when the
  game starts until it closes. When a game ends, an alert shows how long you
  played and any trophies you unlocked.

  Each Wave item opens its own page. The top left shows where you are (for
  example Home › Settings › Display), and **Esc** goes back. You can open
  the profile editor from Online, the overlay editor from Speedrun, and the
  import tool from Mods. The panels take their tint from the Wave sky.
- **Wave sky:** Time of day, Saiyan sunset, Namek, Kaio-ken, Kami's lookout,
  Frieza night, Ki blue, Time chamber, Planet Vegeta, Kame House dusk, Majin
  pink or Starry night. Stars drift and twinkle in exposed background areas in
  every layout, with an occasional shooting star.
- **Launcher layout** in **Settings > Launcher** offers five full designs
  alongside **Original Wave**, the default XMB home. **Glass Deck** uses
  cyan tiles and a left rail. **Orbit** uses round cards and a bottom dock.
  **Prism** uses angled violet panels and a top tab bar. **Strata** uses
  green directory rows and a right-hand index. **Midnight Console** uses an
  icon rail and a blue command grid with an action preview. Use **Preview
  layout** or find **Launcher settings** with Ctrl+K. The selected design
  applies across the launcher. Navigation stays fixed when the content scrolls.
- **Page controls:** use **Back** or Alt+Left to retrace your route. **Find**
  searches pages and tools, placing matching titles first. **Actions**
  offers commands for the section you're on. The scroll rail supports
  track clicks and thumb dragging while the navigation stays fixed.
- **Launcher motion:** the animation clock follows the active display refresh
  rate up to 240 FPS. The launcher always animates while in the foreground
  and pauses when minimized or inactive. Windows animation settings and older
  older Reduced motion values are separate from the current launcher switch. The game
  frame-rate setting is separate.
- **Clock:** the Windows time format, 12-hour, 24-hour, or hidden.
- **Dragon Ball emblem:** choose any of the seven numbered Dragon Balls, or hide the emblem. The selection applies across the Wave home layouts.
- **Wave background:** an animated space scene behind the Wave home: Spiral
  galaxy (a slowly turning galaxy), Nebula drift (colored clouds drifting
  past), Milky Way (a shimmering band across the sky), Star voyage (stars
  gliding toward you) or Star field (drifting stars against a still sky).
  Original Wave pages show the same scene faintly through the glass panels.
- **Theme:** twenty-one color palettes for the entire launcher, including its
  title bar, fields, selection focus and game panel. Illustrated backgrounds
  have been removed. Choose a theme to apply its complete palette; **Undo
  change** restores your previous theme, accent and custom colors.
  - **Budokai Orange:** warm charcoal and orange (the default).
  - **Capsule White:** white and cool blue.
  - **Radar Green:** forest green with bright green accents.
  - **Scouter Red:** dark burgundy and red.
  - **Obsidian Black:** near-black with white accents.
  - **Graphite:** slate grey and steel blue.
  - **Majin Pink:** plum and pink.
  - **Royal Purple:** dark violet and lavender.
  - **Saiyan Gold:** deep brown and gold.
  - **Midnight Blue:** navy and blue.
  - **Ice Blue:** dark blue-grey and icy cyan.
  - **Nimbus Yellow:** warm cream and yellow, with ochre controls for contrast.
  - **Emerald:** dark teal and emerald green.
  - **Super Saiyan Blue:** deep navy and bright Saiyan blue.
  - **Ultra Instinct:** cool graphite and silver.
  - **Namek Sky:** teal sky with Namekian green.
  - **Frieza Frost:** frosted white and purple.
  - **Kaio-ken Crimson:** dark crimson and red.
  - **Planet Vegeta Dusk:** dusky plum and sunset orange.
  - **Capsule Corp Navy:** navy and capsule yellow.
  - **Time Chamber:** bright white with deep red controls.

  Existing theme choices keep their position in the list and use the matching
  new color palette. Your own profile and split images remain supported.
- **Accent color:** the theme's own color, or Goku orange, Super Saiyan gold,
  Kaio-ken red, Majin pink, Frieza purple, Vegeta blue, Bulma teal, Piccolo
  green, Kami white, Super Saiyan Blue, Ultra Instinct silver, Super Saiyan
  Rose, Hakai purple, Senzu lime, Galick violet, Solar Flare yellow, Destructo
  amber, Namek jade, Capsule Corp navy, Cell green, Buu bubblegum or
  Kamehameha cyan for buttons and highlights. **Shenron rainbow (cycling)**
  moves slowly through every color, once round the color wheel per minute,
  redrawn at 60 FPS. Accent colors removed in v0.1.100 move to the closest one
  that remains (for example Crimson to Kaio-ken red, Amber to Super Saiyan gold,
  Teal to Bulma teal).
- **Colors…:** recolor any part of the launcher with the Windows color picker:
  background, navigation, panels, fields, buttons and their hover color, borders,
  the three text shades, accent, highlight, glow, main buttons and their text,
  both sides of the Play banner with its title and details, success, error and
  link colors, and the Dragon Ball with its stars. Pick a part and choose
  **Change color…** (or double-click it); **Use theme color** undoes one part
  and **Reset all colors** undoes them all. Parts you do not change follow the
  theme.
- **Copy colors / Paste colors:** copy your whole look (theme, accent and every
  changed color) as one line of text, and paste a look you saved or someone
  shared to apply it. **Surprise me** picks a random theme and accent.
- **Arrange tabs…:** move tabs up or down and hide the ones you do not use. Play and Settings are always shown.
  Alt+1 to Alt+6 and Ctrl+1 to Ctrl+6 follow the visible dock order.
- **Start on:** open the launcher on Play or on the last page you used.
- **Interface motion:** Smooth follows Windows’ animation preference. Reduced
  motion keeps dock transitions, animated profile/split images and cycling
  profile accents still.
- **Help hints:** turn hover explanations on or off. Keyboard shortcuts keep working.
- **Discord activity:** choose **Off**, **Game only**, or **Launcher & game**.

Changes apply at once and are saved with your other settings.
Search Settings for a control such as texture filtering, frame rate, or
brightness. The results show matching controls. Choose **Search all settings**
to use the same query across sections. Ctrl+F focuses the current page’s search; Ctrl+K opens
the action finder. The bell or Ctrl+Shift+N opens the Notifications inbox. **Undo change** restores
the last settings edit in this session without replacing profiles, disc paths,
saves or update preferences. Display and Game each have a reset button.

**Play > Saves & backups** contains automatic session backups, imports and recovery.
Search by save name or backup filename, sort backups by date or name, and select
several items to delete. Restoring a backup first shows its contents and creates
a recovery copy of the current card. Controls stack into one column in narrower
windows so controller binding names remain readable.
**Unlock all** unlocks characters, stages and all 404 supported capsules in an existing USA progress
save, filling skill quantities to their supported capacity. It checks both save checksums and creates a backup before replacing the
card. Story progress, equipped skills, preferences and other games' files are preserved. Existing quantities above the normal capacity are retained.
Restore the backup from **Backup history** to undo the change. Create a save
in the game first; the tool does not manufacture a new game save.

In **Mods → Mod profiles**, save the current load order under a name and
apply it later. **Vanilla (all mods off)** disables the installed mods. Applying
a profile also disables mods that were installed after it was saved. Missing
enabled mods are listed in the result count.

Use **Settings → Launcher → Home music** to play the built-in ambient loop
or a custom MP3 or uncompressed WAV file up to 32 MB. Use **Choose audio** on
the setting row or **Choose home music** in Quick Access. The music keeps
playing as you move between tabs. Set **Music on tabs → Home only** to pause it
on other tabs. It pauses while a game runs or another window has focus, and
picks up where it left off when you come back. Choose
**Play track at startup → Also at startup** to hear the first few seconds
at sign-in.

Choose **Home music → Game soundtrack** to play the music from the Budokai
discs you have added in Settings. The launcher reads the music tracks from each
disc, shuffles them, and plays each one through its intro and loop before
fading into the next. The status line shows which disc and track is playing.
Search for **Next soundtrack track** in Quick Access (Ctrl+K), or press your
keyboard's Next track media key, to skip to another track. Nothing is copied
off the disc.

To pick a track yourself, type **track** in Quick Access with a game and track
number, such as `budokai 3 track 12`, or just `budokai 2 track` to list every
track on that disc with its length. Choosing one plays it straight away and
switches Home music to Game soundtrack if it was set to something else; the
shuffle carries on after it ends.

**Pause or resume home music** in Quick Access, or the Play/Pause media key,
pauses any home music and picks it up from the same spot.

Use **Profile → Privacy → Incoming friend requests** to accept requests
from everyone, hide requests from people you already declined during this
session, or hide all new friend requests. Match invitations have separate
controls.

In **Settings → Launcher**, choose Xbox or PlayStation controller button
hints. The XMB switches back to keyboard hints when you use the keyboard
or mouse. **Keyboard only** keeps those hints visible with either input.

Enable **Clean game capture** in **Settings → Launcher** to hide the in-game
Guide and launcher alerts during play. Check the Notifications page afterward.

The **Mods** page lists installed mods in load order and opens the import
tool, which copies characters, movesets and stages from a PS2 ISO or your own
files into a mod. See [Modding](modding.md).

Discord activity can show the launcher or the current game mode, along with
elapsed time and links to downloads and guides. It uses the Discord desktop
client. [Discord activity and companion bot](discord.md)

Update checks run independently of ISO selection and settings. Installation
waits until the game and save operations finish.

**AMD FSR 1 · Spatial** requires OpenGL 4.3 and uses EASU upscaling followed by RCAS sharpening. It scales
the completed native-resolution image to the window, including the game's UI;
it does not reduce guest execution cost or generate extra game frames. Smaller
output sizes use bicubic filtering. FSR 3/4 temporal reconstruction and frame
generation require renderer inputs and backend support that are not available.

## Launcher updates

The **Updates** page checks releases from `7v0biscuit/OpenKai2`
on GitHub. Automatic updates are enabled by default on the **Stable and
prerelease** channel, so published development builds are included. Choose
**Stable** to exclude prereleases, or turn automatic updates off and use
**Check now** / **Install**.
Checks do not require a GitHub account or token. If GitHub does not answer, the
connection drops or a download is interrupted, the launcher tries again a few
times before reporting it. A connection failure leaves the existing application
available.

Downloads use HTTPS and the release's `SHA256SUMS.txt`. Extracted and installed
copies also validate every ZIP payload against its release manifest. The local
update worker waits for the launcher, game and save operations to finish, replaces
application files with recovery copies, and restarts the launcher. The single-file
portable edition replaces its outer executable after its wrapper exits. A
replacement error restores files already replaced. Keep application files
in a writable folder; Windows PowerShell 5.1 is required to apply updates.

Settings, ISO preferences, saves, backups, and cached game files remain under
`%LOCALAPPDATA%\OpenKai2`. Update reports are retained under its `updates`
subfolder in `apply.log`. No game files are downloaded by the updater.
**Open logs folder** on the Updates page opens the folder with the launcher and
game logs.

## Downloads

Get the Windows development build from
[Releases](https://github.com/7v0biscuit/OpenKai2/releases).

- `OpenKai2.exe` is a self-contained portable launcher. It temporarily extracts
  its runtime, opens the desktop launcher, and removes temporary files after the launcher and game exit.
- `OpenKai2-windows-x64.zip` can be extracted to a folder of your choice. Keep
  its DLLs beside the included application EXE.
- `OpenKai2-Setup.exe` installs for the current Windows user and adds Start-menu
  and uninstall entries. It does not require administrator access. Uninstalling
  preserves the disc cache, logs, and unrelated files in the installation folder.

The downloads need Windows 10/11 x64, an SSE4.1-capable CPU, and your original
USA ISO. GPU rendering requires Direct3D 12 (shader model 6.0) or Vulkan, and the game window needs OpenGL 3.3. Python and Visual Studio are needed only for building from source.
Development downloads are unsigned. Verify their SHA-256 values against the
release's `SHA256SUMS.txt`.

## Loading times

Disc reads follow the timing of a PS2 DVD drive: 30 ms short seeks, 100 ms full
seeks and a constant-angular-velocity transfer rate from about 1.65x DVD speed at
the hub to 4x at the edge of the layer. This covers the game's own reads
(`sceCdRead`, `sceCdSeek` and `sceCdSync` on the EE), which is where Budokai 2
loads its data, as well as reads made by IOP modules. The time is counted in
game fields, so loads take as many frames as on a console regardless of host
disk speed, which keeps load-inclusive runs comparable. The log shows
`[cdvd:timing] game reads take PS2 drive time` at startup.

**Settings > Game > PS2 load times** chooses between **Accurate (PS2)**, the
default described above, and **Fastest (this PC)**, which reads the disc as
fast as your PC can so loading screens pass almost instantly. Speedrun mode
always uses PS2 load times so every run is timed the same; the choice is
greyed out while a speedrun category is selected. Developers can also set
`OPENKAI2_DISC_TIMING=instant` for immediate reads.

**Settings > Game > Run-ahead** lowers input lag. Budokai 2's game logic runs at
60 frames a second, and like most fighting games it takes a frame or more after
a button press before the screen shows the result. With run-ahead on, OpenKai2
saves the game at the end of each frame, runs the next one or two frames
instantly and silently with your current buttons, shows the newest one, and
then rewinds and runs the real next frame with sound. You see the game one or
two frames sooner than it would normally appear. The finished frame is shown at
your monitor's next refresh, so a 240 Hz monitor shows it within about 4 ms.

Run-ahead makes the PC emulate three (1 frame) or four (2 frames) frames for
every frame shown, so it needs a fast PC. If more than a quarter of recent
frames arrive late, OpenKai2 lowers run-ahead by one frame, and turns it off if
even 1 frame is too much, so it never slows the game down. The log notes each
step with `[runahead] ... run-ahead is now N frame(s)`. It is off online, where rollback handles timing, and in speedrun
mode. Budokai 1, Budokai 1.5 and Budokai 2.5 use the same setting;
Budokai 3 (original) does not. During loading screens, memory card saves and other moments the game
cannot be saved, run-ahead pauses and the game runs normally. The log shows
`[runahead] showing the game N frame(s) ahead` at startup. Developers can set
`OPENKAI2_RUNAHEAD=0`, `1` or `2` to override the setting.

### High frame rate

**Settings > Display > High frame rate** shows fights at 120, 180 or 240 frames
a second in Budokai 2, Budokai 2.5, Budokai 1 and Budokai 1.5. The game still runs its logic 60 times a
second, so timing, combos and round clocks are unchanged. Between two game
frames OpenKai2 draws one to three extra frames. Only the game's drawing tasks
run on those frames, on a copy of the fight blended between the last two game
frames, so fighters and the camera move smoothly. The real game state comes
back before the next game frame. The extra frames show the game up to one game
frame later than it would otherwise appear.

Menus, story maps and movies stay at 60 FPS. The rate never goes above the
frame rate cap, and each extra frame is a full render, so a slower PC may not
hold 240. When a battle runs below full speed for a few seconds, OpenKai2
lowers the rate to the highest one the PC kept up with (180, 120 or 60) so the
fight stays at full speed, and the log shows `[highfps] lowered to N frames per second`. High frame rate is off online, in speedrun mode, with
run-ahead on and in RetroAchievements hardcore mode, where every frame must
match the original game. F5 save states wait for the next game frame, so they
never store a blended picture. The log shows
`[highfps] battles present N frames per second` at startup. Developers can set
`OPENKAI2_HIGH_FPS=1` to `4` to override the setting.

## Controls and saving

By default, arrows or WASD move, **X or Space is Cross/confirm**, **V is Triangle/back**,
C is Circle, and Enter is Start. A gamepad's lower face button is Cross.

To change them, open the **Controls** tab. Every PS2 button has a key, an
alternate key and a controller button. Click a key box and press the new key;
right-click a box to clear it. Pick the controller button from its list. A key
or controller button can only do one thing, so giving it to a new PS2 button
takes it off the old one. **Reset to defaults** restores the bindings above.
Bindings apply the next time the game starts. Player 1 uses the keyboard and the
first controller, and player 2 uses the second controller. Xbox, PlayStation and
most other controllers share the same layout. F1 to F12 and Ctrl stay reserved
for OpenKai2 shortcuts such as save states.

Enter does not replace Cross in confirmation dialogs. Short taps are retained
until the game polls input, including when game frames are slow. Keyboard input
remains available when a controller is connected.

Memory-card files are stored in the disc cache's `mc0` directory. Preserve this
directory when troubleshooting; the runtime self-test uses a separate temporary
card. The `[startup:save]` log record shows the active save root and last command.
Cumulative `[runtime:work]` log records separate guest execution, DMA, and
vector-unit work. `path1-submit` measures graphics submission inside vector
execution. These are inclusive host timings, not a game-FPS counter; nested
stages must not be added together.
The renderer defaults to **Direct3D 12 (GPU)**, which runs the compute renderer
on a graphics card with shader model 6.0. If Direct3D 12 cannot start, the game
falls back to Vulkan, then the CPU, and the startup log records why. **Vulkan (GPU)**
runs the same renderer through Vulkan, and **Software (CPU)** draws on the CPU.
It rasterizes game primitives on the GPU, with a software compatibility path
for unsupported or overlapping buffer states. Stable 60 game FPS remains
unverified. See [GPU rendering](graphics.md) for renderer selection, requirements,
and the scope of validation.

## Desktop launcher

Double-click any Windows package to open the launcher. **Choose ISO** opens the
Windows file picker (it reads **Change…** once a disc is chosen). Verification
runs in the background; **Play** becomes available after the supported
executable and every disc file have been checked, and the disc card shows
**Verified** with **Verify again** beside it. **Load state** starts the game and
loads save-state slot 1 as soon as the game is running; it is available when
slot 1 has a state and speedrun mode is off, and the banner shows when that
state was saved. A strip under the tiles lists what is new in this version, and
**Release notes** opens them on GitHub.
The verified ISO path is remembered for the next session. The ISO remains
required, including when a verified cache already exists.

The launcher uses owner-drawn Windows controls with bundled OpenKai2 Display lettering and a system-font fallback, plus
line icons for every tab and tile. Comic-style headings, controls and descriptions use consistent sizes and spacing.
Windows file dialogs keep their system appearance.

**Settings** saves the renderer, frame-rate limit, window resolution,
windowed/borderless mode, aspect ratio, VSync, FXAA, texture filtering, and spatial upscaling.
Texture filtering can retain the game's choice or force nearest/bilinear
sampling. Display scaling supports nearest, bilinear, and bicubic sampling;
FXAA runs before enlargement. Changes apply to the next game launch.
The default 4:3 aspect restores the original television proportions; 16:9,
stretch, and native-pixel modes are also available. At 16:9, Budokai 1, 2 and 3
(and so 1.5 and 2.5) widen the 3D camera's view instead of stretching the
picture, so fighters keep their shape and more of the stage shows at the sides.
In every game, the fight HUD keeps its original shape and sits in the centred
4:3 area of the screen, and menus keep their 4:3 picture. These spatial filters do not
create additional game frames. AMD FSR 1 spatial upscaling is included; temporal
FSR upscaling and frame generation are not included.

Preferences are stored in `%LOCALAPPDATA%\OpenKai2\settings.ini`. They are
shared by the installed and portable packages by default. To make a self-contained
Windows copy, put an empty file named `OpenKai2.portable` beside the executable.
At the next launch, OpenKai2 stores profiles, settings, logs, disc caches and
saves in an `OpenKai2-data` folder beside that file. The outer executable
location also applies to the single-file portable package.
Cancelling ISO selection leaves
the current selection unchanged. Verification errors appear in the launcher;
launcher activity is recorded separately in `logs\launcher.log`.

In **Settings → Launcher**, use **Launcher motion** to steady the home screen,
Guide artwork and animated portraits. **Interface contrast** brightens labels
and edges against a darker sky. **Status colors** offers blue for available and
amber for busy. **Profile banner colors** tints the launcher from the active
profile's saved banner. Optional **Seasonal sky** adds December snow and
fireworks on January 1 and October 20, the repository's anniversary.
Turn on **Startup wave** for a short animated intro with a soft chime. Press
any button to skip it.
**Interface text size** enlarges launcher controls, labels and captions.
Use **Wave height**, **Wave speed**, **Wave glow** and **Star density**
to preview adjustments against the live background. Release a slider to save.
Use **Game tile cover** to choose a game and import its cover independently.
**Per-game controls** saves keyboard and controller bindings for each game or
variant. The launcher applies them when you select that title in Play.

Under **Saves → Automatic backups**, choose **Daily** or **Weekly** to retain
five scheduled backups of the verified memory card. The launcher checks while
it is open and idle and after play. Manual and recovery backups are kept
separately from that limit.

## Save import and backups

The **Saves** page manages slot 1 for the verified ISO. Import an extracted
memory-card folder, a single game-save folder containing `icon.sys`, a PSU
save, or a ZIP backup created by OpenKai2. Raw `.ps2` memory-card images and
compressed ZIPs must first be exported or extracted to a supported format.

Imports merge save files and preserve other games' folders. Restoring a backup
replaces the active card with that snapshot. Both operations validate the
entire source and back up the current card before replacement. Damaged
archives, unsafe paths, conflicting names, and links are rejected. Save tools
are locked while a game is running.

Use the list selector to switch between **Backups** and **Game saves**. Click a
backup and choose **Restore backup**, or double-click it. Confirming restores
that snapshot and first retains a recovery copy of the current card. Load the
restored save from the game's title menu to use its progress.

**Select all** selects the visible list; click it again to clear the selection.
Ctrl-click or Shift-click selects several rows. **Delete** shows the selection
count and asks for confirmation. Game-save deletion first backs up the card;
backup deletion permanently removes only the selected archives.

**Back up now** creates a ZIP snapshot and verifies the written archive. Automatic session backups are enabled
by default and run before launch and after the game closes. Imports and
restores always retain a recovery backup, regardless of this preference.
Backups live under `%LOCALAPPDATA%\OpenKai2\backups\<ISO hash>`; use
**Open folder** in Backups view to copy or archive them elsewhere. Existing backups are not
automatically deleted. Uninstalling preserves saves, backups, and preferences.

The Saves page keeps separate searches for backups and game saves during the
launcher session. Press **Ctrl+R** to refresh the list. Select one item and
choose **Show in folder** to reveal it in File Explorer.

## Display frame limit

The default presentation limit is **240 FPS**; game simulation stays at
**60 FPS**. Choose another presentation limit in Settings, including
240 or unlimited, or use the direct game command:

```powershell
.\OpenKai2.exe --fps-limit=60 "D:\Games\Budokai 2 USA.iso"
.\OpenKai2.exe --fps-limit=0 "D:\Games\Budokai 2 USA.iso"
```

A value of `0` removes the host display cap; integers from 1 through 240 select
a limit. For direct game launches, command-line values override
`OPENKAI2_FPS_LIMIT`, followed by saved preferences. The desktop launcher passes
its saved selection explicitly. `[display]` records the effective setting.

Original game timing is independent of the window's refresh cap. After a long
host stall, pacing resumes from the current time instead of replaying a backlog
of vertical blanks in a burst. Guest cycle deadlines and interrupt order are
preserved. Repeated window updates are not new game frames; higher caps do not
establish higher simulation FPS or resolve slow fights.

## Vector execution

VU1 microprograms use PCSX2's microVU native recompiler on x64. Startup records
`[vector:engine] backend=pcsx2-microvu`. If executable memory is unavailable,
the runtime selects its previous interpreter before vector execution starts.
This changes CPU execution cost while retaining the original game clocks.
Character distortion and stable 60 FPS remain under investigation.
See [Vector execution](vector-runtime.md) for validation and developer settings.

## Audio output

Game audio is synthesized by PCSX2's SPU2 core from the same register writes
and transfers the console's sound chip receives: music, voices, sound effects
and reverb. When the game runs below full speed, audio is time-stretched
with SoundTouch's stereo, pitch-preserving processing. At full speed the PCM
passes through unchanged, apart from volume, a short start/stop fade and the
mixer's existing peak limiter. SoundTouch is built from the version pinned by
PCSX2 v2.1.27. Settings → Display → Game audio turns it off or sets
the volume (100, 75, 50 or 25%). The startup log reports `[audio:output]
enabled=1` with the stream format, or the reason output is off, and
`[audio:output] stopped` with underrun counts. Per-core `[audio:core]` records
include submitted frames, stop requests, queued frames and playback tempo to
help distinguish game-side interruptions from device starvation. `--audio-test` checks the mixer
without opening a playback device.

## Build requirements

- Windows 10/11, x64, with an SSE4.1-capable CPU.
- Visual Studio 2022 or Build Tools 2022 with **Desktop development with C++**.
- Python 3.10+, Git, and CMake 3.21+ on PATH.
- Your original **Budokai 2 USA ISO**. Game data is not distributed with OpenKai2.

Extract a compressed disc archive to a `.iso` file before building or launching.

The first build downloads PS2Recomp and development dependencies. It generates
and compiles game code locally. Use `--jobs 2` initially to limit compiler memory.

## Build

From the repository root in PowerShell:

```powershell
python tools/native/build-windows.py --iso "D:\Games\Budokai 2 USA.iso" --jobs 2
```

The builder verifies the disc before translating its executable. The supported
executable SHA-256 is:

```text
431568221bb744a6affc47dc91144b24892839d4d1ab8236bee1e03d83e6b898
```

PS2Recomp is pinned to `eb8688b2fd191129f103a39543002c005b33409c`.
Build output and runtime DLLs are staged under
`.local/openkai2/budokai2-native/`. Set `OPENKAI2_WORK_DIR` or pass `--work-dir`
to keep development files elsewhere; set the same environment variable when
using the startup diagnostic.

## Launch

```powershell
& ".\.local\openkai2\budokai2-native\OpenKai2.exe" "D:\Games\Budokai 2 USA.iso"
```

Double-click `OpenKai2.exe` to use the desktop launcher. Choose and verify the
ISO, then press **Play**. The launcher returns when the game closes. Game output
is saved to `%LOCALAPPDATA%\OpenKai2\logs\startup.log`.

The Windows builder also creates `OpenKai2-windows-x64.zip` in its working
directory. Extract the whole archive before launching. It contains the executable,
its required DLLs, license notices, and a SHA-256 manifest. Python and the build
tools are not needed to launch that bundle. The packager checks both direct and
transitive DLL imports and refuses to package an incomplete dependency set.

The ISO is required at every boot. Passing an extracted ELF or removing the ISO
while retaining the cache does not satisfy startup requirements.

Before initializing the runtime, OpenKai2 validates ISO9660 directory records,
checks the USA executable identity, hashes every file, and verifies each cached
copy against the ISO. Missing or altered cache files are refreshed from the
image. Multi-extent files are reconstructed in order. Runtime disc searches
retain the original ISO sector addresses, and raw sector reads use that ISO. Unsupported layouts,
unsafe paths, incomplete discs, and conflicting filenames stop startup.

The extracted disc cache is stored under `%LOCALAPPDATA%\OpenKai2\discs`,
keyed by the full ISO SHA-256. Allow space for the extracted disc contents.
Every launch rereads the ISO and cached files, so verification time depends on
disc size and storage speed.

Only one OpenKai2 instance at a time can verify a disc. The lock is released
automatically when that instance exits, even if it crashes or is closed during
verification, so "Disc cache is in use" only appears while another instance is
still running.

Executable identity is checked against the known USA SHA-256. The remaining
file hashes establish consistency with your supplied ISO; a separate trusted
hash for the entire retail disc is not currently pinned.

## Startup diagnostics

Runtime integration can be checked without booting the game:

```powershell
& ".\.local\openkai2\budokai2-native\OpenKai2.exe" --self-test
```

This checks IOP import arguments, module-worker startup, sleep and wake
deadlines, SPU2 initialization, read-only wait diagnostics, and an isolated
compiled callback's stores and return. It also checks subsystem method-table
coverage, original leaf returns, file-driver queries and size arithmetic, and
their compiled callers. Scratchpad DMA checks verify received bytes, wraparound,
cached and uncached addresses, completion registers, and the original compiled
copy caller. The original ISO remains required for
game startup.

Normal launches retain EE wait-state and graphics-activity reports in
`startup.log` at 5, 15, 30, and 60 seconds, and on shutdown. If the window remains
blank, leave it open for at least 60 seconds before closing it and retaining the
log. Reports are bounded and do not release waits or change guest state. The log
starts with the source revision. Save-wait reports retain observed/delivered
buttons and the original card command state, including samples after the movie.
Adjacent `[startup:frame-wait]` records include the original frame flags,
countdown, DMA queue counts, active commands, and channel ownership. Empty
graphics transfers are checked through the original game's queue and VBlank
callback as well as direct device tests; invalid empty chains must stay busy.
After five seconds without a game-side controller read, `[startup:stall]` and
`[startup:save-menu]` report the captured guest PC, stack, menu callback, fade
state, and queues. `snapshot_age_ms` distinguishes a stopped executor from a
continuing guest wait. `parallel_draws` records completed parallel sprite and triangle batches.
`[GS:timing]` records aggregate triangle, sprite, and upload work; triangle
`bounds_pixels` counts the bounding boxes tested, including uncovered pixels.
These reports also appear before shutdown joins the game thread, so a blocked
shutdown can retain its last known continuation. Leave a frozen screen open
for at least ten seconds before closing the window and retaining `startup.log`.
At shutdown, presentation metrics distinguish window frames, completed renders,
and guest fields; window refresh rate alone is not game FPS.
Graphics records include frame dimensions, source framebuffer, nonblack pixel
count, RGB hash, drawing state, and recent draw/transfer events. Movie-wait
records include the original player state and display registers, sampled on the
EE executor. A zero nonblack count means a black rendered frame when `frame=1`;
`frame=0` means no host presentation frame is available.
Movie activation and backend-state changes are recorded immediately, with
follow-up samples timed from activation. Those records include the live player,
filename, SDK error, and scene callback, with at most 12 movie reports per run.
The self-test also checks the original MPEG SDK work area, callbacks, native
dispatcher, reset, and reference buffers with the compiled Sofdec no-data callback.

The self-test also checks callback stack separation, nested allocations, and
resumption of an interrupted caller through the EE scheduler using an original
translated callback.

It also verifies the SDK bootstrap-priority transition and runs the game's
translated initialization to create four EE workers and reach their sleep points.
The SJRBF stream checks execute all nine interface methods and the original
cleanup caller, including buffer recycling, wraparound, and error callbacks.
The sound-transfer checks execute the original `sceSdTransToIOP` routine,
verify bytes in IOP RAM, and resume the caller reported in the startup log.
Asset relocation checks execute all seven tagged handlers through the original
dispatcher, including nested assets and protection against repeated relocation.
Fade checks execute the logged update caller and original renderers, inspect
overlay command packets, and verify completion callbacks and saved registers.
Movie-interface checks exercise the logged volume call, original ADX volume and
pan adapters, channel selection, clamping, status queries, and memory bounds.

```powershell
python tools/native/diagnose-startup.py "D:\Games\Budokai 2 USA.iso" --timeout 180
```

The diagnostic writes `startup-status.json` and `startup-verified.log` under
`.local/openkai2/budokai2-native/`. Disc verification, ELF loading, and graphics
initialization are reported separately. A timeout or missing-module failure
stops the run; it does not count as a verified game boot.

The build also runs the ISO parser tests, an EE/IOP original-sector regression,
and four upstream IOP test groups. CI builds these tools and tests without game
data using `--tools-only`; this mode does not produce a translated game binary.

Windows CI builds the development tools and runtime integration tests with
Visual Studio 2022. The translated game executable is cross-built in the Linux
development environment and checked under Wine. Real Windows game startup with
the complete ISO still requires verification.

The fallback translation still reports unresolved instructions. Analyzer and
recompiler logs remain in the native working directory. See
[development status](status.md) for the current evidence and limitations.

`[startup:dma-queue]` and `[startup:dma-channel]` retain the executor's DMA
registers, tag words, queue entries, and interrupt enables at a stall.
`[GS:sprite]` identifies large-draw formats, depth state, and worker eligibility.
The latest retail log shows an existing save loaded successfully, followed by
a missing draw-setup callback. Preserve the existing `mc0` files.

### Controller navigation

Use an XInput-compatible controller on the XMB home, on launcher pages, or
inside player cards and the Friends pop-out. The **D-pad** or **left stick**
moves focus, **A** selects, and **B** goes back. The **bumpers** switch between
tabs or home categories. **X** opens the Finder and **Y** opens
Notifications from the main launcher. Use the keyboard for text entry and
Windows file dialogues.

### Launcher shortcuts and support tools

**F1** opens Help & shortcuts. It is also available under **Settings → Launcher**.
The header keeps the clock and Notifications; the action search bar is removed.
**Ctrl+K** opens Quick Access. Pin up to eight actions to keep them ahead of
recent tools. Search for an individual setting, such as **Renderer**, to open its
section and focus the control. **Clear** takes you back to pinned and recent actions.
**Actions** in the header opens a searchable list of commands for the current page.
Use **Ctrl+Shift+K** or the controller’s **View** button to open it. Select with the
arrow keys or D-pad, and run the selected action with **Enter** or **A**.
Play actions include all five game modes and apply the selected mode when launched.
Search results scroll independently, with the action buttons kept in view.

Online Players, Friends, Mods, Saves, and Notifications remember the selected
views across launcher restarts. **Undo clear** in Notifications restores the most
recently cleared batch for the active profile, including links to conversations.
Each notification filter remembers your selected alert and list position for the
current launcher session.

- Hold **F2** or the **right stick button** on an XMB game tile to see its play
  time, last session and trophies. Open **Game → Play history** for a comparison
  of playtime across titles.
- **Ctrl+Page Up / Page Down:** move between visible dock tabs in your chosen order.
- **Ctrl+Home / End:** scroll to the top or bottom; text fields keep their normal caret shortcuts.
- **Ctrl+R** refreshes Saves, Mods, Online, or Achievements. On Updates, it checks for a new release.
- **Mouse wheel:** pages glide to each step. A slim bar at the right edge shows
  where you are on a long page; it brightens while you scroll and dims after.
- **Tab / Shift+Tab:** Wave pages scroll to the next or previous control.
  Back restores the page scroll position and returns focus to the previous control when it is still visible.
- **Ctrl+S:** save the profile you are editing, or the selected overlay split name.
- **Ctrl+Z:** undo a settings or theme color change, or undo text editing when a text field has focus.
- **Ctrl+Shift+Z:** redo a preference change. Up to 16 changes are remembered per launcher session.
- **F11:** fullscreen the launcher, or return to a window. The window keeps its size and position.
- **Escape:** cancel a control binding without changing it.

In **Help → Game discs**, choose **Check discs** to check your Budokai 1, 2
and 3 disc images. Each game has its own button for selecting a replacement
USA ISO.

Help includes **Copy setup summary**, **Open logs folder** and **Open ISO folder**.
The copied summary contains the app version and launcher settings. It excludes
profile names, identity keys and file paths.
