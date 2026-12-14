# Building OpenKai2

## Component tests

Requirements: Python 3.10+, CMake 3.16+, and a C++17 compiler. Run commands from
the repository root:

```sh
python -m unittest discover -s tests -v
python tools/probes/run.py --skip-retail
```

The runner builds all 16 probes in `build/probes/`, compares their output with
independent Python models, and writes results to `reports/probes/`. It replaces
the previous component report directory on each run. The unit suite contains
123 tests covering instruction semantics, interrupt transitions, list traversal,
memory aliases, fault handling, source integration, and Windows package dependencies.

To build the probes separately:

```sh
cmake -S . -B build/probes -DCMAKE_BUILD_TYPE=Release
cmake --build build/probes --config Release --parallel 4
```

On Windows, install Python and Visual Studio's C++ build tools with CMake.
Run the same commands, or open `tools/probes/run.cmd` to choose a local game
file. Windows launchers have not been validated in CI.

## Retail comparisons

Supply your extracted USA executable:

```sh
python tools/probes/run.py --game /path/to/SLUS_207.79
```

The runner verifies the executable's SHA-256 before using its instruction
windows:

```text
431568221bb744a6affc47dc91144b24892839d4d1ab8236bee1e03d83e6b898
```

An optional `--trace /path/to/observations.jsonl` compares external CP0
observations. The fixture in `tests/fixtures/` is synthetic test data; it is
not a hardware capture.

Collect reports for a bug report with:

```sh
python tools/probes/collect.py
```

This writes `reports/probe-diagnostics.zip`. Review logs before sharing them.

## Windows runtime

See [Windows build and startup](windows.md). The native application requires
the original USA ISO at every boot and verifies the disc files before starting.

### Cross-compiling from Linux

`tools/native/cross-windows.py` builds a Windows executable on Linux with
[llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (LLVM 21 or newer;
older libc++ file streams wrap seeks at 4 GB on Windows). It translates the
game executable from your own disc, then compiles the runtime:

```
python tools/native/cross-windows.py --game budokai2 --elf SLUS_207.79 \
    --disc Budokai-2-USA.iso \
    --upstream PS2Recomp --toolchain llvm-mingw-20251104-ucrt-ubuntu-22.04-x86_64 \
    --work-dir work
python tools/native/cross-windows.py --game budokai3 --elf SLUS_209.98 \
    --disc Budokai-3-USA.iso \
    --upstream PS2Recomp --toolchain llvm-mingw-20251104-ucrt-ubuntu-22.04-x86_64 \
    --work-dir work
```

`--disc` is optional. With it, the build also compiles the sound, memory card
and controller modules (the IRX files under `MODULES` on the disc) that the
PS2's I/O processor runs, and the VU1 microprograms stored in the disc's files
that draw the 3D scenes. The compiled VU1 handlers are slower than microVU, so
games use them only with `OPENKAI2_VECTOR_BACKEND=programs`. Each instruction
becomes native code, and the runtime
checks every instruction before using it, so a different disc falls back to
the interpreter instead of misbehaving. Linux
builds take the same disc through the CMake option `OPENKAI2_GAME_DISC`.

```
python tools/native/package-windows.py \
    --binary work/windows-budokai2/ps2xRuntime/ps2EntryRunner.exe \
    --budokai3-binary work/windows-budokai3/ps2xRuntime/ps2EntryRunner.exe \
    --runtime-dir llvm-mingw-20251104-ucrt-ubuntu-22.04-x86_64/x86_64-w64-mingw32/bin \
    --strip-tool llvm-mingw-20251104-ucrt-ubuntu-22.04-x86_64/bin/x86_64-w64-mingw32-strip \
    --output dist/OpenKai2-windows-x64.zip
```

The Direct3D 12 renderer is built when `glslangValidator`, `spirv-cross` and
`dxc` (the DirectX Shader Compiler) are found; set `OPENKAI2_DXC_DIR` to the
folder holding `dxc` if it is not on `PATH`. Without them the executable is
built without Direct3D 12 and the other renderers are unchanged.

`--upstream` is a clean PS2Recomp checkout at the pinned revision. Both
executables must come from the same OpenKai2 commit; the packager checks the
revision stamped into each one. See [Budokai 2.5 gameplay](budokai-2.5.md).

## Linux development runtime

The current headless development recipe targets **Debian 13, x86-64**. It needs
Python with `venv`, GCC/G++, Git, APT, `dpkg-deb`, `pkg-config`, and `xdpyinfo`.
Setup downloads dependencies from GitHub, PyPI, and `deb.debian.org`. Debian
packages are verified by APT and extracted into a local sysroot; setup does not
install system packages.

```sh
bash tools/native/setup.sh /path/to/SLUS_207.79
python tools/native/diagnose-startup.py /path/to/Budokai-2-USA.iso
```

Dependencies, generated sources, and the native executable live under
`.local/openkai2/`. To use another working directory, set the same absolute
path for setup and subsequent commands:

```sh
export OPENKAI2_WORK_DIR=/absolute/path/to/openkai2-work
bash tools/native/setup.sh /path/to/SLUS_207.79
python tools/native/diagnose-startup.py /path/to/Budokai-2-USA.iso
```

The extracted ELF above is a compilation input. Runtime startup requires the
complete ISO and prepares its verified disc cache automatically. See the
[Windows guide](windows.md#launch) for the verification rules; Linux uses
`$XDG_CACHE_HOME/openkai2/discs` or `~/.cache/openkai2/discs` for its cache.

Setup pins PS2Recomp to `eb8688b2fd191129f103a39543002c005b33409c`, CMake to
4.4.4, Ninja to 1.13.2, and libarchive-c to 5.3. The validated toolchain uses
GCC 14.2 and Clang 19.1.7. Clang compiles one oversized generated unit; GCC
builds the remaining objects. The refresh command also runs the EE/IOP
original-sector regression and four upstream IOP test groups:

```sh
bash tools/native/refresh-native.sh
```

The launcher uses Xvfb, Mesa software rendering, and a null ALSA output sink.
The startup diagnostic defaults to 180 seconds and bounds retained logs.
It writes `budokai2-native/startup-status.json` and `startup-verified.log` under
the working directory. Exit code **3** means a required disc module is missing;
other unverified startup outcomes return **1**.

See [development status](status.md) before interpreting a successful build as
a playable game.
