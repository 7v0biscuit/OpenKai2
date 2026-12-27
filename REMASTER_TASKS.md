# Remaster task list

The work list for turning each supported Budokai title into a native PC
remaster. Each requirement has a status, the evidence behind it and the next
action. Update an entry when its evidence changes, not when work starts.

| Status | Meaning |
|---|---|
| VERIFIED | Runtime evidence on the named title and revision |
| IMPLEMENTED_UNVERIFIED | Code is in place and reachable; runtime evidence is missing |
| PARTIAL | Part of the requirement works; the gap is listed |
| BLOCKED | Waiting on something outside the project; the blocker is listed |
| NOT_APPLICABLE | The requirement does not apply to this title |

## Titles and revisions

The builder refuses any other executable revision; the hashes are checked in
[`src/disc_image.h`](src/disc_image.h).

| Title | Disc | Executable | SHA-256 of the executable |
|---|---|---|---|
| Budokai 1 | USA | `SLUS_205.91` | `d1bb8ab8063ae97ec05fa2fe52f173b8d944805e500094ed1082b8176dc4bd9b` |
| Budokai 2 | USA | `SLUS_207.79` | `431568221bb744a6affc47dc91144b24892839d4d1ab8236bee1e03d83e6b898` |
| Budokai 3 | USA | `SLUS_209.98` | `c9e0dc83c434edd6021d88ab38f1b5d2c3cdc2f34e4f438c658e34259699d1b1` |
| Budokai 1.5 | Budokai 1 USA | Budokai 1 program with Budokai 3 mechanics | as Budokai 1 |
| Budokai 2.5 | Budokai 2 and 3 USA | Budokai 3 program, Budokai 2 story and fights linked | as Budokai 2 and 3 |

Other regions and the Budokai 3 Greatest Hits revision are not supported.

## Architecture

| Part | How it runs | Status |
|---|---|---|
| EE game code | Static recompilation by PS2Recomp, with delay-slot repairs from the executable | VERIFIED: all three titles boot and play |
| IOP modules | Compiled from the disc at build time; unknown code runs on the IOP interpreter | VERIFIED: machine state matched the interpreter frame for frame (600 frames Budokai 2, 78 frames Budokai 3) |
| VU1 microprograms | Compiled from the disc to one C++ function per program; unknown programs run on PCSX2 microVU | VERIFIED: every upload on the three discs that decodes as code is compiled (Budokai 1: 99, Budokai 2: 72, Budokai 3: 89); the remaining uploads contain invalid encodings or zeros and are data. Of 16,573 recorded runs, 16,572 ran compiled and 16,569 match the interpreter exactly; three differ only in the sticky divide-by-zero bit, as microVU does. The other run resumed mid-program after its cycle budget ran out and continued on microVU |
| VU0 | Existing runtime; no micro-mode programs reached | VERIFIED for the code the games run |
| GS | Direct3D 12, Vulkan and CPU renderers | PARTIAL: CPU renderer and the Linux GPU test suite run here; Direct3D 12 ran under Wine through vkd3d-proton; no Windows GPU run in this environment |
| SPU2 | PCSX2 SPU2 core, 48 kHz, host resampler | PARTIAL: see audio |
| Reference paths | PCSX2 interpreter and microVU kept linked for VU1; IOP interpreter kept; `OPENKAI2_VECTOR_BACKEND` selects them | VERIFIED |

## Reference projects

Only code that is actually used is listed. Licences and notices are in
[NOTICE](NOTICE) and [`third_party`](third_party).

| Project | Revision | Used for | Licence |
|---|---|---|---|
| [PS2Recomp](https://github.com/ran-j/PS2Recomp) | `eb8688b2fd191129f103a39543002c005b33409c` | EE translation and runtime base | GPL-3.0 |
| [PCSX2](https://github.com/PCSX2/pcsx2) | `dcfd663c1903025864a865d3fcf508d0caab70c7` (v2.1.27) | SPU2, microVU, VU interpreter | GPL-3.0 |
| [FidelityFX FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) | vendored | Spatial upscaling | MIT |
| [rcheevos](https://github.com/RetroAchievements/rcheevos) | vendored | RetroAchievements | MIT |
| SoundTouch | vendored | Music time stretching | LGPL-2.1-or-later |

The brief names other community ports as quality references. None of their
code is used and none of their features have been verified or ported; that
research is still to do (see section 03 below).

## Requirements by section

### 03 Reference research

| Item | Status | Evidence / next action |
|---|---|---|
| Reference matrix for the named community ports | BLOCKED | Their repositories and licences have not been identified from this environment. Next: find authoritative sources, record URL, commit and licence before adapting anything |

### 05 High-frequency game logic

The games run their logic 60 times a second. High frame rate draws extra
frames between game frames from a blended copy of the fight; it is
interpolation and is labelled that way in the launcher and docs.

| Item | Budokai 1 / 1.5 | Budokai 2 | Budokai 2.5 | Budokai 3 |
|---|---|---|---|---|
| Interpolated fight rendering at 120/180/240 | VERIFIED | VERIFIED | VERIFIED | NOT_APPLICABLE (original mode keeps 60) |
| Logic stays at original speed with a higher cap | VERIFIED | VERIFIED | VERIFIED | VERIFIED |
| Simulation above 60 Hz | PARTIAL: not started | PARTIAL: not started | PARTIAL: not started | PARTIAL: not started |

Next action: audit the fight loop of one title for frame-counted state
(hit-stun, invulnerability, combo windows, ki charge, round clock, CPU opponent
decision timers, camera, particles) and decide per subsystem whether it can run on a
fixed step above 60 Hz without changing frame data. Fighting-game frame data
is gameplay, so attack windows keep their 60 Hz cadence unless a retimed
version is proven equal by replayed inputs. Online rollback keeps its 60 Hz
tick and protocol.

### 06 Textures

| Item | Status | Evidence / next action |
|---|---|---|
| Texture decoding, CLUT, alpha | VERIFIED for Budokai 2 GS tests | GPU and CPU renderers compare video memory across drawing, transfers and palettes |
| HD texture replacement with fallback | IMPLEMENTED_UNVERIFIED | Budokai 1, 1.5, 2, 2.5 and 3. Dump and upscale modes and the F4 toggle ran in Budokai 1 and 3 on Vulkan (lavapipe); no hand-made pack tested outside Budokai 2 |
| Asset IDs and manifest | IMPLEMENTED_UNVERIFIED for Budokai 2 | Texture-pack format in [graphics](docs/graphics.md#making-a-texture-pack) |

### 07 Rendering

| Item | Status | Evidence / next action |
|---|---|---|
| Internal resolution to 4x, Auto | VERIFIED | Budokai 1, 1.5, 2, 2.5 |
| Widescreen | VERIFIED for 3D | Budokai 1, 2 and 3 widen the camera's horizontal projection at one load each (0x13d6d8, 0x1317f0, 0x131f50); a Budokai 3 fight at 16:9 keeps fighter proportions and shows more stage. Budokai 3 (and 2.5 fights) keep the fight HUD's shape: HUD draws are found by their fixed depths (16770000, 167675) and narrowed toward the left edge, centre or right edge; checked on two stages with different fighters. The Budokai 1 and 2 HUD is still stretched |
| FXAA, NFAA, directional edge AA, FSR 1 and filters | VERIFIED | Presentation filter comparison test |
| Screen-space lighting | VERIFIED | Post-process; named as screen-space, not ray tracing |
| HDR output | NOT_APPLICABLE until an HDR output path exists | No HDR swap chain today |
| Ray tracing, DLSS, XeSS, frame generation | NOT_APPLICABLE | Not implemented; not offered |

### 10 Audio

| Item | Status | Evidence / next action |
|---|---|---|
| Crackle from clock drift | VERIFIED fixed | Regression test for clock differences |
| Music failing to load after a fight | BLOCKED | Not reproduced; logs record music restarts and stream starvation. Needs a report with `startup.log` |
| Audio speed tied to frame rate | VERIFIED not tied | Audio follows the game clock, not the display |

### 11 Input

| Item | Status | Evidence / next action |
|---|---|---|
| Keyboard, XInput, remapping, second controller | VERIFIED | Controls page; quick taps kept until the game reads the pad |
| Dropped presses in rapid Budokai 1 punches | IMPLEMENTED_UNVERIFIED | Unit tests only; not confirmed in a real fight here (CPU renderer runs about 10 FPS) |

### 12 Performance

| Item | Status | Evidence / next action |
|---|---|---|
| VU1 run time | VERIFIED | Compiled programs take 0.74 to 1.22 µs a run against 3.25 to 4.44 µs on microVU, over the recorded runs of the three games |
| Frame-time percentiles on a Windows GPU | BLOCKED | No Windows GPU in this environment; needs a run on the user's PC |

### 13 Build before launch

| Item | Status | Evidence / next action |
|---|---|---|
| One-command build with cached stages | PARTIAL | `tools/native/build-native.py` and `cross-windows.py` cache by inputs; the launcher does not build on first run |

### 15 Testing

| Item | Status | Evidence / next action |
|---|---|---|
| Component tests | VERIFIED | CTest suites in `tools/native/attach-game.cmake` and the Python suites under `tests` pass on Linux |
| Two-hour soak per title | BLOCKED | Needs a GPU host; the CPU renderer here is too slow for meaningful soak runs |
| Budokai 2.5 Windows fight engine start | BLOCKED | Needs `startup.log` and `budokai3.log` from v0.9.8 or newer |

### 09 Vehicular combat

NOT_APPLICABLE: no supported title is a vehicle game.

## Open defects

- One Budokai 1 run read a fighter about 180 degrees off for three samples
  after the fighters swapped sides; not reproduced or explained.
- Budokai 2.5 fight engine can stop during start-up on Windows.
- Music may fail to resume after a fight (not reproduced).
