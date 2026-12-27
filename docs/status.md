# Development status

OpenKai2 boots the USA game ISO and runs the intro, menus, versus fights and
Dragon World. Gameplay has been verified through completion in playtesting,
including all nine Dragon World stages and the ending. Current playtesting
reaches roughly 60 FPS through the game.

Music playback and mod imports have outstanding issues. Experimental online
play and the Budokai 3 development build have their own limits.
[Known issues and workarounds](known-issues.md) · [Dragon World validation](dragon-world-validation.md)

## Current priorities

1. Prevent music pops and tracks failing to resume after fights or scene
   changes.
2. Match imported Budokai 3 moveset buttons to the correct moves and extend
   support for moving stage objects, stage-wide effects and capsule imports.

## Runtime

The game runs its recompiled EE code through PS2Recomp. Thread scheduling,
interrupts, DMA and the IOP preserve the console's execution model. Guest
instruction and callback checks use the supported executable as their reference.

When the recompiler splits a function right after a branch, the branch's delay
slot begins the next function and was left out of the branch. The build copies
that instruction back into the branch from the game's executable. In Budokai 1
the missing slot was in `atan2f`, which returned angles with the wrong sign for
one quadrant, so the battle camera aimed at a mirrored point and lost one
fighter. In Budokai 3 it dropped the argument of one start-up call.

The IOP modules on each disc (the IRX files for sound, streaming, memory cards
and controllers) are compiled to native code when the build is given the disc
image. Every instruction in their code sections becomes its own native
function, with relocated address fields taken from the loaded word. The
runtime checks each instruction word before running its native function, so
modified or unknown code runs on the IOP interpreter. A component test runs
every generated function against the interpreter from random states, and
600 frames of Budokai 2 replayed from one save point gave the same machine
state on every frame with either path.

The VU1 microprograms on the disc are compiled to native code too, and games
use that code by default. The build finds every microprogram in the disc's
files and turns each one into a C++ function with its pipeline timing worked
out ahead of time. The runtime compares a program with the code it was built
from before running it; programs the build did not see run on PCSX2's microVU
recompiler. Of 16,573 program runs recorded from the three games, 16,572 ran compiled
and 16,569 matched PCSX2's VU1 interpreter exactly. The other three differed
only in the sticky divide-by-zero status bit, where the result matches microVU.
The compiled programs took 23 to 29 percent of microVU's time. See [Vector execution](vector-runtime.md) for the
implementation and diagnostics.

Direct3D 12 and Vulkan render GS primitives on the GPU, with a CPU fallback. Tests
compare video memory across drawing, transfers, palettes, depth tests and
presentation. Depth-enable coverage includes 512 known-output cases across
primitive types, framebuffer and depth formats, comparisons and write masks.
See [Graphics](graphics.md) for renderer settings and supported upscalers.

## Audio

PCSX2's SPU2 core mirrors the console's register writes and transfers and mixes
voices, sound effects and music at 48 kHz. Host output includes volume control
and time stretching for slow frames.

A crackle that started a few seconds into playback and then persisted is
fixed: when the game's audio rate and the sound card's clock differed slightly,
the resampler lost its previous sample each time its buffer was tidied and
produced a small click many times a second. A regression test covers clock
differences in both directions. Music may still fail to load after a fight or
when returning to character selection; this has not been reproduced, and
`startup.log` now records when the music stream resumes after silence and
whether the sound chip ran out of stream data.

## Validation and releases

Routine checks cover Python tooling, compiled guest callbacks, rendering,
movies, input, audio and persistent saves. Quick local checks are:

```sh
python -m unittest discover -s tests
python tools/probes/run.py --skip-retail
```

Packaged runtime checks exercise the executable's self-test, audio, GPU and
display paths. The release workflow checks portable launch, update recovery,
installation and uninstall on Windows before publication. Payload checksums
and embedded source revisions identify each build.

CI runs without a game disc. The full-game completion record comes from
playtesting with an owned ISO; automated checks cover specific runtime and
launcher behavior.

See [Building](building.md), [Windows setup](windows.md) and
[Release packaging](releases.md) for the build and release procedures.
