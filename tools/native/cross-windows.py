#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Cross-compile an OpenKai2 game executable for 64-bit Windows from Linux with llvm-mingw."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
PIN = 'eb8688b2fd191129f103a39543002c005b33409c'
GAMES = {
    'budokai2': ('SLUS_207.79', '431568221bb744a6affc47dc91144b24892839d4d1ab8236bee1e03d83e6b898',
                 'translation-entries.py', 'OpenKai2.exe'),
    'budokai3': ('SLUS_209.98', 'c9e0dc83c434edd6021d88ab38f1b5d2c3cdc2f34e4f438c658e34259699d1b1',
                 'game-translation.py', 'OpenKai2-Budokai3.exe'),
    'budokai1': ('SLUS_205.91', 'd1bb8ab8063ae97ec05fa2fe52f173b8d944805e500094ed1082b8176dc4bd9b',
                 'game-translation.py', 'OpenKai2-Budokai1.exe'),
}


def run(*command, log=None, env=None):
    print('+', ' '.join(str(part) for part in command), flush=True)
    if log:
        with open(log, 'w') as stream:
            subprocess.run([str(part) for part in command], check=True, stdout=stream, stderr=subprocess.STDOUT, env=env)
    else:
        subprocess.run([str(part) for part in command], check=True, env=env)


def toolchain_file(toolchain, path):
    bin_dir = toolchain / 'bin'
    path.write_text('\n'.join([
        'set(CMAKE_SYSTEM_NAME Windows)',
        'set(CMAKE_SYSTEM_PROCESSOR x86_64)',
        f'set(CMAKE_C_COMPILER "{(bin_dir / "x86_64-w64-mingw32-clang").as_posix()}")',
        f'set(CMAKE_CXX_COMPILER "{(bin_dir / "x86_64-w64-mingw32-clang++").as_posix()}")',
        f'set(CMAKE_RC_COMPILER "{(bin_dir / "x86_64-w64-mingw32-windres").as_posix()}")',
        f'set(CMAKE_FIND_ROOT_PATH "{(toolchain / "x86_64-w64-mingw32").as_posix()}")',
        'set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)',
        'set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)',
        'set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE BOTH)',
        'set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)', '']))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game', choices=sorted(GAMES), required=True)
    parser.add_argument('--elf', type=Path, required=True, help='Owned USA game executable from the disc')
    parser.add_argument('--upstream', type=Path, required=True, help=f'PS2Recomp checkout at {PIN}')
    parser.add_argument('--toolchain', type=Path, required=True, help='Extracted llvm-mingw release')
    parser.add_argument('--work-dir', type=Path, required=True)
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--disc', type=Path, help='Owned USA disc image whose IOP modules are compiled to native code')
    args = parser.parse_args()
    name, digest, configurer, product = GAMES[args.game]
    if hashlib.sha256(args.elf.read_bytes()).hexdigest() != digest:
        parser.error(f'Expected the USA {name} executable')
    upstream = args.upstream.resolve()
    head = subprocess.check_output(['git', '-C', str(upstream), 'rev-parse', 'HEAD'], text=True).strip()
    if head != PIN:
        parser.error(f'PS2Recomp must be checked out at {PIN}')
    run('git', '-C', upstream, 'diff', '--exit-code')
    compiler = args.toolchain.resolve() / 'bin/x86_64-w64-mingw32-clang++'
    version = subprocess.check_output([str(compiler), '--version'], text=True)
    major = int(version.split('clang version ', 1)[1].split('.', 1)[0])
    if major < 21:
        parser.error('Use llvm-mingw with LLVM 21 or newer: older libc++ file streams wrap seeks at 4 GB on Windows, '
                     'which breaks reading the 4.6 GB Budokai 3 ISO')
    work = args.work_dir.resolve()
    work.mkdir(parents=True, exist_ok=True)
    tools = work / 'build-recomp'
    if not (tools / 'ps2xRecomp/ps2_recomp').is_file():
        run('cmake', '-S', upstream, '-B', tools, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release',
            '-DPS2X_BUILD_RUNTIME=OFF', '-DPS2X_BUILD_STUDIO=OFF', '-DPS2X_BUILD_TEST=OFF',
            '-DPS2X_BUILD_RECOMP=ON', '-DPS2X_BUILD_ANALYZER=ON', '-DCMAKE_PROJECT_TOP_LEVEL_INCLUDES=')
        run('cmake', '--build', tools, '--target', 'ps2_analyzer', 'ps2_recomp', '--parallel', args.jobs)
    native = work / f'{args.game}-native'
    output = native / 'output'
    if not (output / 'register_functions.cpp').is_file():
        output.mkdir(parents=True, exist_ok=True)
        config = native / 'native.toml'
        run(tools / 'ps2xAnalyzer/ps2_analyzer', args.elf.resolve(), native / 'analyzer.toml', log=native / 'analyzer.log')
        text = (native / 'analyzer.toml').read_text()
        text = text.replace('patch_cop0 = true', 'patch_cop0 = false').replace('patch_cache = true', 'patch_cache = false')
        text = text.replace('single_file_output = false', 'single_file_output = false\nlow_memory_mode = true\noutput_worker_threads = 2')
        start = text.index('[patches]')
        text = text[:start] + '[patches]\ninstructions = []\n\n' + text[text.index('[performance]', start):]
        text = text.replace('output = "./output/"', f'output = "{output.as_posix()}/"')
        config.write_text(text)
        run(sys.executable, ROOT / 'tools/native' / configurer, '--config', config, '--elf', args.elf.resolve())
        run(tools / 'ps2xRecomp/ps2_recomp', config, log=native / 'recompile.log')
        if args.game == 'budokai2':
            run(sys.executable, ROOT / 'tools/native/translation-entries.py', '--verify-generated', output)
    build = work / f'windows-{args.game}'
    toolchain = work / 'llvm-mingw.cmake'
    toolchain_file(args.toolchain.resolve(), toolchain)
    env = dict(os.environ, OPENKAI2_GAME=args.game, OPENKAI2_WORK_DIR=work.as_posix())
    run('cmake', '-S', upstream, '-B', build, '-G', 'Ninja', f'-DCMAKE_TOOLCHAIN_FILE={toolchain}',
        '-DCMAKE_BUILD_TYPE=RelWithDebInfo', '-DCMAKE_CXX_FLAGS_RELWITHDEBINFO=-O2 -DNDEBUG',
        '-DCMAKE_C_FLAGS_RELWITHDEBINFO=-O2 -DNDEBUG', '-DCMAKE_C_FLAGS=-msse4.1', '-DCMAKE_CXX_FLAGS=-msse4.1',
        '-DPS2X_BUILD_RUNTIME=ON', '-DPS2X_BUILD_STUDIO=OFF', '-DPS2X_BUILD_TEST=OFF',
        '-DPS2X_BUILD_RECOMP=OFF', '-DPS2X_BUILD_ANALYZER=OFF', '-DPS2X_ENABLE_DEBUG_UI=OFF',
        '-DPS2X_ENABLE_AGRESSIVE_LOGS=OFF', '-DPS2X_ENABLE_SCCACHE=OFF', '-DPS2X_ENABLE_FFMPEG=ON',
        '-DPS2X_IOP_BUILD_TESTS=OFF', '-DOPENKAI2_RUNTIME_TESTS_ONLY=OFF',
        '-DPS2X_ENABLE_RUNNER_UNITY_BUILD=ON', '-DPS2X_RUNNER_UNITY_BUILD_BATCH_SIZE=32',
        f'-DCMAKE_PROJECT_TOP_LEVEL_INCLUDES={(ROOT / "tools/native/attach-game.cmake").as_posix()}',
        f'-DOPENKAI2_GAME_DISC={args.disc.resolve().as_posix() if args.disc else ""}', env=env)
    run('cmake', '--build', build, '--target', 'ps2EntryRunner', '--parallel', args.jobs, env=env)
    executable = build / 'ps2xRuntime/ps2EntryRunner.exe'
    print(f'Built {product}: {executable}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
