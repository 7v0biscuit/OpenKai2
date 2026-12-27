# Internal resolution and HD textures

Both settings are on the launcher's **Settings** page and apply the next time
the game starts. They need the **Direct3D 12** or **Vulkan** renderer; the CPU
renderer always draws at the PS2's native resolution.

## Internal resolution

| Choice | Picture size |
|---|---|
| Auto (match display) | Picked from your display, see below. This is the default |
| Native | 640x448, as on a PS2 |
| 2x | 1280x896 |
| 3x | 1920x1344 |
| 4x | 2560x1792 |

**Auto** picks the smallest choice that covers the height the game is shown
at: the window height, or the screen height in borderless mode. A 720p window
gets 2x, 1080p gets 3x, and 1440p or 4K gets 4x. With HD textures on it never
picks less than 2x. `startup.log` records the choice as
`[display] internal_scale=auto display_height=1080 chosen=3x`. If you updated
from a version before Auto existed and had never changed this setting from
Native, it is switched to Auto once; choose Native again to keep the PS2 picture.

On lower-end hardware Auto starts lower. With an integrated GPU or about 2 GB
of graphics memory it picks Native; with about 4 GB (for example a GTX 1050 Ti)
it picks at most 2x; and with 8 GB of system memory or less it picks at most 2x.
`startup.log` notes this as
`[display] internal_scale=auto lowered 3x to 2x for NVIDIA GeForce GTX 1050 Ti`.

3D scenes, menus and sprites are drawn at the higher resolution. Pictures the
game draws and then reuses as a texture, such as full-screen copies and
effects, keep the higher resolution too. When the
picture is taller than the window, the graphics card averages it down to the
window height before it is copied out, which smooths edges and keeps the copy
small. The result is scaled to the window with the chosen upscaler; when it is
still larger than the window, every upscaler except Nearest averages it down
instead of skipping pixels. The game's own memory is still drawn at
native resolution as well, so effects that read back the picture, videos and
anything the game copies with the CPU stay at native sharpness. Higher choices
need more graphics power and graphics memory; 4x uses about 400 MB. If the
graphics card cannot hold the chosen size at all, the game uses the largest
size that fits and notes it in `startup.log`
(`internal_resolution=4x does not fit this GPU; using 3x`).

Each new frame at 2x to 4x is copied out of the graphics card once, straight
into a buffer that is reused from frame to frame, and the window uploads that
buffer without copying it again. Before v0.6.8 every frame made a fresh buffer
(about 15 MB at 4x) and copied the picture two more times, which took about
3.5 ms more per frame in our measurement; in heavy fight scenes at 4x the
presentation thread needed up to 19 ms per frame and the frame rate fell to
about 48 FPS.

If you choose Native, 2x, 3x or 4x yourself, the game keeps exactly that
resolution for the whole session, even when it runs below 60 FPS. With **Auto**
the chosen resolution is a maximum: when the graphics card cannot keep up and
the game starts falling behind 60 FPS (the card is busy more than 85% of the
time and more than a tenth of frames are late, for two seconds in a row), the
game lowers the internal resolution by one step, down to Native if needed.
When the card has had plenty of headroom for 15 seconds, it goes back up one
step, but not sooner than 20 seconds after a step down; if a step up has to be
undone within 30 seconds, it waits twice as long before trying again, up to
five minutes. Each change is written to `startup.log` as
`[renderer] internal_resolution lowered to 2x to keep 60 FPS` or
`[renderer] internal_resolution raised to 3x`. Frame drops caused by the CPU
rather than the graphics card do not change the resolution, since lowering it
would not help.

`startup.log` reports `[renderer] internal_resolution=2x enabled` at start, and
every 600 frames a `[renderer:hires]` line counts frames shown at the higher
resolution (`frames_scaled`) and frames that fell back to native
(`frames_native`, with the reason).

## HD textures

Needs an internal resolution of 2x or higher. Choosing an HD texture mode while
internal resolution is Native sets it to 2x; choosing Native turns HD textures
off. HD textures work in Budokai 1, 1.5, 2, 2.5 and 3; Budokai 3 (original)
keeps the game's own textures. Each game's textures have their own hashes, so
packs for different games can share the textures folder.

Textures are recognised by a hash of their memory pages, so a texture the game
uploads again unchanged is matched without reading it again. At most 262,144
new texels are read per frame; textures beyond that keep their original look
for a frame and are picked up on the next. **Texture packs** with no PNG files
in the textures folder turns itself off.

| Choice | What it does |
|---|---|
| Off | The game's textures as they are |
| Upscaled from your disc | Each texture is upscaled while you play (2x, or 4x at 3x and 4x internal resolution). Nothing is downloaded |
| Texture packs | PNG files in the textures folder replace the game's textures |
| Texture packs, upscale the rest | Packs where a file exists, upscaling for everything else |
| Dump textures for pack makers | Saves every texture the game uses once, as a PNG |

**Open texture folder** opens `%LOCALAPPDATA%\OpenKai2\textures`.

In game, **F4** switches HD textures off and on, so you can compare them with
the original textures. A message shows how many textures have been replaced
from packs or upscaled. Textures the game draws itself, such as reflections and
some effects, keep their original look.

## Anti-aliasing

| Choice | What it does |
|---|---|
| Off | No edge smoothing |
| FXAA | Fast smoothing of the sharpest edges |
| FXAA High | Follows each edge a few pixels further, so long edges are smoother |
| FXAA Ultra | Follows edges furthest and also smooths small details; the softest picture |
| NFAA | Blends each edge pixel along the edge's direction only, so outlines smooth without softening flat areas or text |
| DLAA (long edges) | Finds whether an edge runs mostly across or up and down and blends up to three pixels along it, strongest on long, nearly straight edges such as the horizon and stage geometry |

Anti-aliasing runs before the picture is scaled to the window. Internal
resolution 2x or higher also smooths edges, because the picture is averaged
down to the window.

## Upscaling

| Choice | What it does |
|---|---|
| Nearest | Repeats pixels; blocky but exact |
| Bilinear | Blends the four nearest pixels; soft |
| Bicubic | Catmull-Rom over sixteen pixels; sharper than bilinear |
| AMD FSR 1 | Edge-adaptive upscaling followed by FSR sharpening |
| Lanczos | A wider windowed-sinc filter; the sharpest smooth option |
| Sharp pixels | Keeps pixels square and only blends their borders |
| Mitchell (smooth) | A softer bicubic with less ringing around outlines |
| Integer scaling | Draws the picture at the largest whole-number multiple that fits, centred with black borders, so every pixel is the same size. The game picture is 448 lines tall, so a window needs to be at least 896 pixels tall (1080p fullscreen) for 2x; in a 720p window it is shown at 1x |

The upscaler scales the game picture to the window when the picture is smaller
than the window, for example at Native in a large window. When the picture is
larger than the window, as with Auto internal resolution, it is averaged down
instead; with **AMD FSR 1** chosen, FSR's sharpening pass then restores detail
lost in the averaging, so the choice still matters at high internal
resolutions.

## Image effect

| Choice | What it does |
|---|---|
| None | The picture as drawn |
| Sharpen | Strengthens fine detail and outlines without halos: each pixel is pushed away from its neighbours but never past their brightest or darkest value |
| Vibrant colors | Raises the saturation of dull colors more than already strong ones, with a slight contrast lift |
| CRT scanlines | Dark gaps between the game's 448 lines and a gentle vignette, like a CRT television |
| Sharpen + vibrant | Both of the above, sharpening first |
| Soft glow | Bright areas such as energy blasts, auras and the sky bleed softly into their surroundings |
| Screen-space lighting | Lighting worked out from the finished picture: corners and contact areas darken like ambient occlusion, nearby colors bounce onto each other, highlights bloom and roll off smoothly instead of clipping |

Screen-space lighting is a post-process on the finished picture, not ray
tracing: it sees only what is on screen, has no scene geometry and casts no
rays. It works on any GPU that runs OpenKai2. Earlier versions called it RTX
lighting; a saved choice carries over.

## Color correction

| Choice | What it does |
|---|---|
| Off | The game's own colors |
| Natural | A light saturation and contrast lift for the PS2's slightly flat output |
| Warm | Warmer whites and skin tones |
| Cool | Cooler, bluer highlights |
| Film | Higher contrast with teal shadows and warm highlights, slightly less saturated |
| Vivid | Strong saturation and contrast |

Color correction stacks with any image effect: the effect runs first, then the
color correction, then brightness.

**Brightness** (Darker, Normal, Brighter, Much brighter) adjusts the picture's
gamma: dark areas brighten most while white stays white, so night stages and
dim monitors become easier to read without washing out the picture.

The effect, color correction and brightness are the last steps, after anti-aliasing and scaling,
and work with every renderer and every game: Budokai 1, 1.5, 2, 2.5 and 3. They are in
**Settings > Graphics** and apply at the next launch.

### Making a texture pack

1. Choose **Dump textures for pack makers** and play the parts of the game you
   want to change. Each texture is saved once to `textures\dump`, named by a
   16-digit hash of its pixels and palette, for example `3f9a0c12d4e5b678.png`.
2. Copy a file out of `dump`, edit it at any size (2x, 4x or 8x the original
   keeps texels square), and keep the file name.
3. Put the file anywhere in the textures folder except `dump`. Subfolders are
   fine, so a pack can be its own folder.
4. Choose **Texture packs** or **Texture packs, upscale the rest**.

Packs only contain your own edits. Do not share textures taken from the game.

Textures the game draws into itself (render targets) and textures that use the
PS2's region-repeat addressing are not replaced.
