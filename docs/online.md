# Online play

Play versus against other players from the launcher's **Online** page (Ctrl+2).

## Profiles

Create a local profile before your first offline or online game. The setup page
lets you preview a starter look for your public card. **Create offline** saves
the profile immediately. Its saved card appears online when you connect. When
you started from Play, your new profile opens with a button
to continue to the same game. Open **Profile → Users** to add another profile
or manage one you already use. Each profile has a key created on your
PC. Friends and stats follow that key when you rename the profile.

The launcher checks the name against the online service when available. You can
create a local profile and play offline during a service outage. If the name is
already claimed when you connect, **Fix profile name** on Online opens the
existing profile for rename. Its key, friends, and local appearance carry over.
Case, spaces and symbols do not count, so "Joint", "joint" and "J-O-I-N-T" are
the same name.
Players whose name does not match its holder are marked "(name not verified)" in
the Players list, invites and friend requests.

On the public broker the claim is signed but not enforced by the server, so a
modified client could still copy a name; OpenKai2 clients flag it. A self-hosted
**OpenKai2Lobby** refuses the copy outright.

The **[DEV]** tag is reserved for the OpenKai2 developer, whose profile is
**[DEV] Biscuit**. Adding a [DEV] name asks for the developer key; without it the
tag is removed, and other players' games check the key's signature too.

Developers can assign **[TTV]**, **[YT]**, **[ToB]**, and **[KICK]** through the
player's profile menu. These tags also support legacy key files. Type a name with the tag, such as `[TTV] Joint`, and the launcher asks for
that tag's key file once. After that any profile can carry the tag with any name.
**Rename** on the Profile page renames the active profile and keeps its tag:
`[TTV] Biscuit` can become `[TTV] Joint` or `[TTV] Slender` by typing only the new
name. Friends, picture and stats stay with the profile. Without the key the tag is
removed, and other players' games check each tag's signature. Each tag has its
own animated name effects (see **Profile appearance**).

The [TTV] and [YT] keys were replaced. Key files issued before this change no
longer work in new builds; ask the developer for the new file.

## Finding a match

The launcher connects to the online service on its own. The **Rooms** list and
the **Players** list update live. **Refresh** also rechecks room latency.

Wave has four separate destinations under Network. **Rooms** lists matches.
**Online Players** shows the public directory and recent opponents. **Friends**
includes saved profiles even when they are offline. **Host & Direct Join** holds
the room settings and direct connection form. Rooms, Players, and Friends
search independently. The room password follows its selected listing, and
direct join uses its own password field.

- **Join a room:** pick it and press **Join room**, or double-click it. When the
  room has a password, a password box appears below the list.
  **Copy room details** or **Ctrl+C** on a selected room copies its name, host,
  version, and access type. Each room shows
  its ping in green, yellow or red; **RELAY** means the host can't be reached
  directly, and the match will go through the online service instead. Rooms on
  your version with the lowest ping are listed first, and rooms that need
  another OpenKai2 version show it in red.
- **Join by address:** type the host's address and press **Join address**. Add
  `:port` only if the host's room shows a port other than 7350. Use
  **Paste address** to fill the field from your clipboard. Changing the host
  clears the previous direct-join password.
- **Keyboard:** Enter in the password box joins the selected room, Enter in the
  address box joins that address, Enter in the Profile page's name box adds a
  profile, **Esc**
  stops waiting in a room and **Ctrl+R** refreshes the lists.

The game does not start while you wait. Both launchers first meet in the room,
check the version, password and connection, and measure the ping. Both
players need the same OpenKai2 version; a game from a different version is
refused with both version numbers so you know who needs to update. Only then do
both games start together. Press **Cancel** or **Close room** to stop waiting.

## Hosting

Fill in **Host a room** and press **Host room**:

| Setting | |
| --- | --- |
| Room name, password | Both optional. |
| Input delay | **Auto** picks it from the ping when someone joins. |
| Who can see it | **Public** lists the room. **Invite only** hides it from the list; invited players can still join. **Not listed** shares no room at all; give players your address. |

The host is player 1. There is nothing to set up and no port to forward. The
room uses TCP port 7350, or the next free one, and asks your router to open it
(UPnP). When a player can't reach the room that way, the two launchers meet
through the online service, then open a direct UDP connection through both
routers (hole punching): each asks a public STUN server for its own outside
address, they swap addresses, and both send to each other at once. That works
with most home routers and gives the same ping as a direct connection. Only if
the routers block it does the match run through the online service, at a
higher ping. The launcher log says which one a match used: "Connected directly
to the other player" or "Playing through the online service".

Lost packets on a direct connection are sent again after about one and a half
round trips instead of a fixed 0.4 seconds, so a dropped packet no longer
freezes the match for a moment.

## Friends and invites

Open **Messages** from Network or press **Ctrl+M** in the launcher. Select a
saved friend to see your conversation, and press **Enter** to send. Both
players must be online with a messaging-capable launcher. The relay carries
encrypted messages without keeping an offline queue. Windows protects up to
256 recent messages per local profile. Unread conversations appear first. A
draft stays with its conversation while the launcher is open.

During play, press **Ctrl+Shift+G** to open the **OpenKai2 Guide**. Switch
between Notifications, Friends, Messages, Achievements, and Players with **Ctrl+1** through **Ctrl+5**. Open **Social Guide** in the lobby to reach the same views. Players can send a friend request from a search result. **Ctrl+U** opens an unread conversation. Use **Ctrl+F** in Players, Friends or Messages to filter by name or profile ID. Messages puts unread conversations first, followed by recently active chats. The composer shows the UTF-8 byte count. OpenKai2 keeps your reading position when replies arrive, when you switch conversations, and when you reopen the Guide during the same launcher session.

On a narrow window, the Guide shows a full-width roster or conversation. Choose
**Details** to open the selected player, and use **Conversations** or **Player list**
to return. The Friends pop-out opens with **Ctrl+Shift+F**. Its **Message** button
opens the selected friend's conversation and returns you to Friends when you close the Guide.
The desktop Guide keeps its size and position during the launcher session.
Use **Ctrl+F** in Achievements to search the running game's trophies and challenges.
You can accept or decline friend requests and reply to messages. With requests cleared, **Read messages** jumps directly to the oldest unread conversation. Keep a match
invitation for later or decline it when another game is running. Press **Esc**
or the same shortcut to return to play.

- **Pop-out friends:** open a separate Friends window from an Online page.
  Search by name or ID, or select **Available** to see friends who are online
  or hosting. **All friends** also shows friends who are busy or offline.
  Use the scroll thumb or mouse wheel to browse the list. The selected
  friend's details and actions sit beside the list in a wide window, with
  the actions under the list in a compact window. Double-click a row to
  open its card. Closing it returns to your selected friend.
  Press **Ctrl+F** to search, **Down** to move into the results,
  **Ctrl+M** to message, or **Ctrl+C** from the list to copy the selected ID.
  **Paste ID** fills the search from your clipboard. Choose **Add by ID**
  to send a request. The pop-out remembers its size, position, and search.
- **Add friend:** look up a player by name or full profile ID. Open their
  card and choose **Add friend** to send a request. A request sent while they are offline waits until they come
  online. Saved profiles are available from **Friends** and quick access on Play.
  A green dot means online, yellow means in a match or hosting, and grey means
  offline. A friend who is hosting shows the room's name. **All friends**
  includes offline friends and their last-seen times. **Recent players**
  keeps previous opponents within reach.
- **Player card:** press Enter or double-click a friend or player to open a card
  beside the list. **Overview** shows the featured fighter and match progress.
  **About** shows the shared bio, region, and playstyle. **Activity** shows
  the player's version, public room, and your recent match history with them.
  Use the arrow buttons or Left and Right to browse the list. **Join room** and **Invite** are available when
  the player can play. **Full profile** opens the larger card, and **Copy ID**
  copies the profile ID. Press Esc to return to the selected row.
- **Friend alerts:** when a friend comes online, a Windows notification shows
  their name and card. Turn it off per profile with **Friends coming online** on
  the Profile page (Ctrl+P). Quiet mode, Do not disturb and a running game
  silence it.
- **Invite:** pick a player and press **Invite**. Your room opens and the invite
  is sent. The invited player gets a Windows notification and an **Accept** /
  **Decline** card in **Notifications** (the bell, or Ctrl+Shift+N), and joins without needing the
  room password.
- **Notifications:** open the bell in the header to review requests. The card shows who sent the invite or friend request, how
  long ago, which room, and how many more are waiting. **Next request**
  moves to the next pending request and keeps the current one in the inbox. Repeat invites from the
  same player are merged into one. The **Online** tab shows how many are
  waiting. **Recent alerts** lists this session's alerts and lets you filter
  Social, Game & trophies, or System & tools. **Clear shown** clears the
  current category. A blue dot on the bell means alerts arrived since you
  last opened it.
- **Pop-up alerts:** up to three alerts slide in along the edge of the
  launcher. They move beside or below an open player card. Point at an alert
  to pause it. Click its action to open the inbox or the relevant page, or
  click × to dismiss it. **Pause pop-ups** mutes them for this launcher
  session while alerts continue to reach the inbox. Alerts wait while the launcher is inactive and go
  straight to **Recent** while the inbox is open. **Quiet** and **Do not
  disturb** keep social alerts in the inbox.

## In the match

When both games start, they connect again with a one-time key from the room, and
the host sends its memory card and full game state, so both games start the
same. Your controls work while the games link up. The games then exchange button presses a few frames ahead
and use rollback to hide the delay (see below). Every two seconds they compare memory; if they ever differ,
the in-game bar shows **out of sync** and the host sends its full game state to
the other player, who continues from it, so the match carries on in sync. This
happens at most three times per match. The bar at the top shows the opponent,
ping and input delay. While the game is correcting late inputs it also shows
**rollback N**, the most frames it has had to replay in the last two seconds;
it disappears again when the connection is steady.

Both players need the same OpenKai2 version and Budokai 2 disc. Mods, save states,
the randomizer and speedrun mode are off online. **Music off** is ignored online,
because it changes the music data the game reads and the two games would differ. Online matches always use PS2 disc timing,
whatever **PS2 load times** is set to, so both games load at the same moments.
The disc drive's position and the game's random numbers travel with the
starting state, so both games begin from exactly the same point. Your own memory card is not changed: matches
use a copy in `%LOCALAPPDATA%\OpenKai2\netplay\`.

## Watching a match

Up to four people can watch a match that's already running. Choose a room
marked **In a match** in the **Rooms** list, or type the host's address in
**Host & Direct Join**, plus the host's room password in the
direct-join password box if the room has one, and press **Watch match**.
The game starts, receives the host's game state, and then plays the match
from both players' confirmed button presses, so it shows the same fight a
moment behind the players. Rollback never reaches a spectator, and nothing a
spectator does is sent to the players. The bar at the top shows
**Watching** with both players' names, and the host's bar shows how many
people are watching.

- A room without a password can be watched by anyone who knows the host's
  address.
- Watching works only when the host can be reached directly. A match that
  runs through the online service (**RELAY**) can't be watched.
- A spectator who falls behind plays the backlog without drawing until it
  catches up. If a spectator's game ever differs from the host's, it asks for
  the host's game state again, at most three times.
- When a spectator joins, the host's game pauses briefly while it waits for
  the other player's latest input and saves its state.
- A listed room stays in the **Rooms** list while its match runs, marked
  **In a match**. Choose it and press **Watch match**; a room with a password
  asks for it first. Rooms that connected through the online service are taken
  off the list when the match starts, because they can't be watched.

## The online service

Rooms, player lists, friend requests and invites go through a public MQTT broker
(`broker.emqx.io:1883` by default). Match traffic goes directly between the two
players' PCs whenever their routers allow it, and through the broker only when
they don't.

Room listings include the host's public IP address, so anyone using the service
can see it. Use **Not listed** to avoid that.

To use your own service instead, run `OpenKai2Lobby --port=1883` (built from
source) or any MQTT broker, and set `online_room ... "<host>:<port>"` in
`settings.ini`. Everyone who should see each other must use the same service.

## Profile appearance

Use **Customize profile** on Play to choose avatar initials, an accent, a
short tagline, an optional **Name color** and a **Main fighter**. Appearance is
saved separately for each profile on this PC and does not change the public
profile name, ID or private key.

**Style preset** combines a frame, tint, background, accent, and name color.
There are eleven presets, including Emerald Horizon, Violet Eclipse, and Amber
Nova. Profiles without a picture use a shaded badge with their initials.
**Preview my card** opens the same card layout people use online.
**Undo look** restores the look before the last preset or reset. **Reset look**
loads the default appearance for preview. Choose **Save profile** to apply
it. The bio, picture, notification preferences, and sharing level stay saved
when you reset the look.

Tagged profiles also get animated Dragon Ball Z name effects in the same list.
Each tag has its own set, and a profile can only use its own tag's effects. The
[DEV] key can use every effect, including the other tags' sets:

- **[DEV]:** Shenron wish, Fusion dance, Super Saiyan, Ki blast, Frost demon,
  Super Saiyan 2, Dragon Balls, Spirit Bomb, Powering up, Aurora drift,
  Solar ember, Lunar silk, Jade shimmer, Founder spectrum, Dev glass,
  Aurora Developer, Blueprint Pulse and Solar Circuit.
- **[TTV]:** Galick Gun, Majin Buu, Death Ball, Majin magic, Candy beam,
  Instant Transmission, Ginyu Force, Creator orchid and Broadcast violet.
- **[YT]:** Kaio-ken, Kaio-ken x20, Red Ribbon, Champion belt, Cell Games,
  Dragon Fist, Dynamite Kick, Premiere coral and Studio sunset.
- **[ToB]:** Namek inferno, Kamehameha, Perfect Cell, Planet Vegeta, Big Bang
  Attack, Piccolo, Kid Buu rampage, Club aurora and Tidal glass.

In Powering up, Ginyu Force, Dynamite Kick and Kid Buu rampage the letters of
the name move as well as change color. The **Name color** list previews every
color and effect in its own colors.

The effects and role badges appear for verified accounts with either an
assigned role or a tag key. Each role has its own animated colors and three
exclusive profile frames. Older launchers show the corresponding public
frame. **[DEV]** can equip every role's frames and effects.

| Role | Exclusive frames | New animated colors |
| --- | --- | --- |
| **[DEV]** | Helios Command, Blueprint Citadel, Founder Nova | Cobalt prism, Amber lattice |
| **[TTV]** | Violet Broadcast, Amethyst Echo, Orchid Lens | Violet veil, Orchid refraction |
| **[YT]** | Crimson Premiere, Scarlet Signal, Redshift Archive | Crimson signal, Coral flash |
| **[ToB]** | Jade Sentinel, Tidal Beacon, Verdigris Ward | Jade relay, Tidal glass |
| **[KICK]** | Lime Circuit, Emerald Trail, Ion Surge | Lime current, Emerald filament, Glacier flare, Chartreuse arc |

Each tag has a profile theme: verified **[DEV]**, **[TTV]**, **[YT]** and
**[ToB]** players get a tinted card with a glowing edge and the theme name on
their player card. Verified tag labels shimmer in their tag colors. With
**Theme default**, a verified developer name uses the same golden sweep. A verified tag holder is recognized by other players even without
a name effect. In online matches the opponent's name on the in-game banner is
drawn with their name color, tag colors and name effect.

### Developer Studio

With a verified **[DEV]** profile active, open **Developer Studio** from Profile actions,
Ctrl+Shift+D, or the Finder. Start a sample and move between pages to check
launcher paint cost and spacing. Copy timing reports the 95th percentile over
up to 1,440 recent paints. It records launcher paint activity, while GPU and
display timing require a separate capture.

Show guides outlines the scrollable content on launcher pages. Preview social,
match, system, message, and trophy alerts without adding an inbox entry. **Copy Guide report** copies relay status, messaging availability, local history counts, shortcut status and RetroAchievements sign-in state. The report omits names, messages, profile IDs and account tokens. The render and appearance
reports are copied to the clipboard. Choose Aurora Developer, Blueprint Pulse,
or Solar Circuit to stage its frame, card backdrop, accent, and animated name
effect in your profile. Use **Undo look** to revert or **Save profile** to keep it.

Tagged profiles can also add a **Channel link** (a Twitch, YouTube or Kick
`https://` address). It is signed with the tag's key, and other players see an
**Open channel** button on the player's profile. Right-click the player's name
for **Open channel** and **Copy channel link**. **Copy creator card** in the
Profile actions or Ctrl+K copies your name, profile ID, and approved channel
link for sharing.

**[DEV]** profiles also have **Copy developer render report** and **Copy
developer style report**. The render report includes the display and launcher
size, DPI, animation target, renderer and frame cap. The style report includes
the layout, theme, background, Dragon Ball, frame and name effect. Both are
copied locally and omit disc paths and account credentials.

Name colors come in Dragon Ball Z presets (Super Saiyan gold, Kamehameha blue,
Namekian green, Frieza purple, Kaio-ken red, Goku gi orange, Majin pink, Kami
white, Vegeta blue, Senzu green, Android teal, Ultra Instinct silver, Super
Saiyan Blue, Super Saiyan Rose, Hakai violet, Galick flare, Destructo amber,
Cell green, Capsule navy, Lava crimson, Frost cyan, Spirit Bomb aqua, Dragon
Radar lime and Shenron jade), or
choose **Custom color…** to pick any color. Preset colors shade softly into a
lighter tone across the name. Colors picked in older versions switch to the
refreshed tones automatically. Everyone sees your name color in the launcher
and on the in-game online banner. Very
dark or very light colors are adjusted so the name stays readable. **Theme
default** keeps the normal text color.

## Player cards

Your saved card shows other players your picture, name color and effects,
frame, and public details such as your main fighter, tagline, bio and match
count. Players can see your card from Players, Friends and Rooms.

The service receives a small thumbnail of your picture and a compact animation
for supported GIF portraits. Older versions show the still portrait. Your
original picture stays on your PC. Cards are signed with the profile's key and
stay available to other players while you are offline.

**Card look** adds more to your card:

In the Wave interface the Profile page is split into sections listed on the
left (Player card, Picture, About me, Privacy and Users) with your card shown
above the options. Users holds switching, adding, renaming and removing
profiles.

- **Frame**: sixteen animated frames inspired by the sun and deep space, from
  Solar Orbit, Supernova and Corona to Comet Trail, Pulsar, Nova Crown and
  Diamond Dust. Each has its own motion, such as orbiting lights, solar flares,
  supernova rays or falling stars, and none covers your picture.
- **Frame color**: keep the frame's own colors or tint it gold, silver, Super
  Saiyan Blue, Namek green and more.
- **Card design**: sixteen space card designs with their own animated ribbon
  colors and motion: Solar Orbit, Supernova, Corona, Solar Prominence, Nova
  Remnant, Stellar Nursery, Binary Dance, Comet Pass, Pulsar Beam, Milky Way,
  Spiral Galaxy, Rose Nebula, Shockwave, Starfall, Solar Wind and Star Cluster.
  A saved card keeps its slot, so it shows the new design in that slot.
- **Title**: forty-one titles. Most unlock with your level; some need an
  achievement, including the speedrun and skill titles. Four developer titles
  (OpenKai2 Developer, Lead Developer, Grand Kai of Code and Bug Slayer) are
  only for profiles with the developer key, which can also use every title and
  feature any achievement.
- **Featured achievement**: show one achievement you have unlocked under your
  name.

On the Wave home the Profile page shows your card as players see it at the top,
drawn as a Budokai 2 style panel with your name banner, title ribbon, level
badge and experience bar,
with **Card look**, **About you**, **Privacy & alerts** and the save buttons
below. Launchers older than v0.6.2 don't show cards from v0.6.2 or later.

**Preview edits** opens the current draft. **View shared profile** in Profile
actions opens the saved public view.
Online matches and the member-since date are counted automatically. **Copy
profile ID** copies the public ID for sharing. **Use defaults** resets
appearance without deleting the profile, its friends or its stats.

**Browse designs** opens the Card Design Gallery. Choose a banner and frame
independently and compare the combination with your current draft. **Preview
pop-out** shows the same choices on a compact card. **Use this look** applies
both choices to the draft in the profile editor.
**Save profile** applies it to your shared card.

## Viewing other players

Right-click any name in Players, Friends or Rooms for a menu: **View profile**,
**Invite to play** (or **Join their room** while they host), **Add friend** or
**Remove friend**, **Copy name**, **Copy profile ID** and **Block**. The selected
player's **Profile** button on Online opens the same page, and Ctrl+K finds
players by name, or by a pasted profile ID.

A player profile shows their picture, colored name, tagline, main fighter,
status, about text, region, playstyle, online matches, member-since date, when
you last played them and their OpenKai2 version, with buttons to invite, join,
add or remove a friend, copy their ID or block them.

**Block** hides a player's invites and friend requests, removes them from your
friends and lists them last. **Unblock** from their profile or the right-click
menu. Players you face online are remembered as **Recent opponents**, up to 20
per profile.

On Play, the Friends panel shows **All friends**, **Online friends**,
**Everyone online** or **Recent opponents**. If no profile exists,
**Create profile** on Play or Online opens the Profile page to create one.

## Profile pictures and browsing

Choose **Customize profile** on Online or Play, then **Choose picture…** to
select a PNG, JPEG or animated GIF from your PC. You can also drop a picture
onto the Profile page. GIFs animate on Profile, Play and Online. Pictures are
displayed in a circle. **Picture framing** chooses **Fill the circle** (crop to
the center), **Fit the whole picture** (keep its edges), **Fill, keep the top**
(crop but keep the top, good for faces) or **Zoom in**. Use **Preview my card**
to check the crop, then choose **Save profile**. Initials are used when no
picture is set.

Pictures may be up to 16 MB, with up to 300 GIF frames. The launcher copies
files to `%LOCALAPPDATA%\OpenKai2\profiles\images`. Removing or replacing a
picture keeps the original file. Each profile keeps its own picture, initials,
accent, tagline, name color and main fighter. See **Player cards** for what other
players see.

Use **Search rooms or players** to find a room, host or player by name. **Clear**
restores the lists. **Ctrl+F** focuses the current page’s search. On Play and Online, it searches rooms and players. Room filters
show compatible versions by default, all versions, or compatible rooms without
a password. Player filters show everyone or just friends who are online.
Friends remain available in Online's Players list after being added.
Filters are remembered; search text is cleared when the launcher restarts.

**Reconnect** retries the service when offline; **Refresh** updates room pings
when connected. Join and invite buttons become available when their required
ISO, connection and selection are ready. List positions stay in place while
room pings and player presence update.

## Rollback

Online matches use rollback netcode. Input delay is capped at 2 frames; when
the other player's buttons for a frame have not arrived yet, the game repeats
their last known buttons and keeps running. If the real buttons turn out
different, the game returns to the last correct frame and replays up to the
present without drawing or sound. It runs up to 10 frames ahead of the other
player before it waits. Three times a second the two games compare how far
ahead each one is; the one that is ahead slows down by about 2 ms a frame until
they are level, so it rarely has to stop and wait. Rollback keeps working through loading screens. In the
few frames the game cannot be saved, such as while it uses the memory card, it
waits for the other player's buttons instead of guessing. Set `OPENKAI2_NETPLAY_ROLLBACK=0` on both PCs to go
back to plain lockstep. `OPENKAI2_NETPLAY_LAG_MS` adds artificial delay to
received inputs for testing. When a match ends, `startup.log` reports
`[netplay] rollback predicted=... mispredicted=... rollbacks=...`.

It was built in steps:

1. Done: snapshots that store only the memory that changed each frame, and
   save states that replay exactly. `OPENKAI2_ROLLBACK_TEST=start,frames,depth`
   makes the game snapshot every frame, roll back `depth` frames every
   `3 * depth` frames, replay them, and report in `startup.log` whether the
   replayed frames matched (`[rollback] ... differing=0`). It also rolls back
   over every stretch of frames the game could not save, except movies, and
   logs each one (`[rollback] replayed N frames across a stretch ...`).
2. Done: rollback snapshots leave the picture out and compare memory on
   several CPU cores (about 1.4 ms per snapshot on an idle four-core test
   machine). Rolled-back frames replay without waiting for real time, without
   sound and without drawing; the frame after a replay draws normally.
3. Done: predicted inputs and corrections in the match itself. Hash checks
   only cover frames whose inputs are confirmed on both sides.
4. Done: time sync. Every half second each game tells the other how far ahead
   of the other player's inputs it is running. When one game has drifted 1.5
   frames or more ahead, for example because its PC keeps time slightly
   faster, it waits one to three frames so both stay in step instead of the
   faster one repeatedly running out of inputs. The end-of-match log line adds
   `sync_waits=` and `sync_frames=`.
5. Done: recovery from going out of sync. When the memory check finds a
   difference, the host waits at its next frame for the other player's real
   inputs, then sends its full game state and memory card. The other game
   loads it and replays any frames it had already run ahead, exactly like a
   rollback. Memory checks made before the recovery are ignored. The
   end-of-match log line adds `resyncs=`.

## Managing profiles on this PC

The Profile page has an **Active profile** switcher. **Manage online profiles**
opens name creation and removal on Online. Switching and removal are disabled
while a game or room is active so a match keeps the identity it started with.

Use **Copy appearance** to preview another local profile’s frame, colors,
and picture. The editor keeps drafts while you visit other pages or switch
profiles. **Save profile** shares the updated card and a compact copy of its
picture with other players. Saved GIF portraits animate on v0.9.4 and later.
Profiles previously set to local-only publish their cards when they connect.

Use **Appearance Studio** in Profile Actions or Ctrl+K to save three named
looks, share appearance codes, audition launcher palettes or match the two
accents. Look codes carry only the visual settings used to recreate a style.
Use **Save profile** when a draft is ready to share.
**Discard edits** restores the last saved profile.

**Online availability** lets each profile appear as Available, Away or Do not
disturb. Hosting, joining and active matches take priority automatically. Do
not disturb also silences desktop alerts; your online status stays visible.

Each profile can use **Quiet — launcher inbox only** to turn off invitation
sounds, taskbar flashing and Windows alerts. Requests still appear in the
launcher’s Notifications inbox. This preference does not hide online presence.

**Remove** asks for confirmation and defaults to keeping the profile. Before
removal, the launcher saves its identity, friend list and appearance in
`%LOCALAPPDATA%\OpenKai2\profiles\recovery\last-removed.ini`.
**Undo removal** restores that profile without replacing game settings or
other profiles. This recovery file stores a private identity key, just like the
local settings file. It stays on this PC and is replaced on the next removal.
The original picture files and game saves are kept.

Foreground animations follow the display refresh rate up to 240 FPS. Hover
hints can be turned off under **Settings → Launcher**. Ctrl+K, Ctrl+F and the
dock shortcuts remain available.

Verified **[DEV]** users can right-click a player in Online Players and assign
**[TTV]**, **[YT]**, **[KICK]**, or **[ToB]** to that profile ID, or revoke an
assigned tag. These changes replace the previous assignment for that ID. A
verified **[ToB]** profile can open **Moderation** with Ctrl+Shift+D. Both
**[ToB]** and **[DEV]** can open it through Actions or with Ctrl+Shift+J.

Moderation covers rooms you host and requests you receive. Search invites or
muted senders, open a player card, dismiss individual invites, snooze or limit
incoming invites, pause new friend requests, and manage blocks. Hosts can
revoke previous invites or close a room that is waiting for an opponent.
**Developer Studio** and role assignment require **[DEV]**. Studio adds timed
paint sampling with CSV export, display-rate caps, layout guides, a clipping
overlay, a Social Guide tab preview and diagnostic reports.

For managed roles, connect everyone to the same **OpenKai2Lobby** service from
this release. Start it with `OpenKai2Lobby --port=1883 --roles=PATH` and keep
the role journal across restarts. The shared public MQTT relay has its own
retention policy. Assignments on that relay can be lost if its retained data is
reset.

Online Players and Friends show the game, activity and elapsed play time for players who share their cards. Budokai 2 reports menus, Dragon World, World Tournament, fights and speedruns. Budokai 1 and 3 and their companion variants report when a fight is in progress. Players sharing the same Versus session appear together in Online Players with their partner named.

The Guide keeps separate searches and selections for Players, Friends and Messages. Each conversation keeps its draft when you switch tabs. Use Playing now or In online matches in Online Players to narrow the roster.

**Page actions** can reset the Rooms, Online Players, or Friends filters. In a
conversation, **Latest** returns to the newest message when you are reading
older replies.

The Guide keeps each tab's search and filter when you move between tabs. Use
Ctrl+Tab to cycle tabs, Ctrl+F to search, or Ctrl+R to reply in Messages.
Use Ctrl+Shift+O to open Online Players or Ctrl+Shift+P to open Appearance
Studio from the launcher. In Guide Notifications, **Pause pop-ups** silences on-screen alerts
for the session. Inbox entries still arrive.
