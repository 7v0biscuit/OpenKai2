#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Create a portable Windows development bundle and check its DLL dependencies."""
import argparse
import hashlib
import json
import re
from pathlib import Path, PurePosixPath
import shutil
import struct
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[2]
COMPANION_RUNNERS = ('OpenKai2-Budokai1.exe', 'OpenKai2-Budokai3.exe')
COMPANION_DIR = 'companions'
SYSTEM_DLLS = set('''advapi32 avicap32 bcrypt cfgmgr32 comctl32 comdlg32 crypt32
    d3d11 d3d12 d3dcompiler_47 dbghelp dnsapi dsound dwmapi dxgi gdi32 gdiplus glu32
    imm32 iphlpapi kernel32 kernelbase mf mfplat mfreadwrite mfuuid mpr msacm32
    msvcrt ncrypt ntdll ole32 oleaut32 opengl32 powrprof propsys psapi rpcrt4
    secur32 setupapi shell32 shlwapi user32 userenv usp10 uxtheme version winhttp
    wininet winmm winscard winspool ws2_32 wtsapi32'''.split())


def binary_source_revision(path):
    """Read the contiguous runtime log marker retained in the PE payload."""
    revisions = set(re.findall(rb'\[build\] source_revision=([0-9a-f]{40})(?= renderer=)',
                               Path(path).read_bytes()))
    if len(revisions) != 1:
        raise ValueError('Native build revision marker is missing or ambiguous; rebuild the runtime')
    return revisions.pop().decode('ascii')


def pe_imports(path):
    """Read normal and delay-load DLL imports from a Windows x64 PE image."""
    data = Path(path).read_bytes()

    def unpack(fmt, offset):
        if offset < 0 or offset + struct.calcsize(fmt) > len(data):
            raise ValueError(f'Truncated PE image: {path}')
        return struct.unpack_from(fmt, data, offset)

    if data[:2] != b'MZ':
        raise ValueError(f'Expected a Windows executable: {path}')
    header = unpack('<I', 0x3c)[0]
    if unpack('<4s', header)[0] != b'PE\0\0':
        raise ValueError(f'Invalid PE signature: {path}')
    machine, section_count = unpack('<HH', header + 4)
    optional_size = unpack('<H', header + 20)[0]
    optional = header + 24
    if machine != 0x8664 or unpack('<H', optional)[0] != 0x20b or optional_size < 112:
        raise ValueError(f'Expected an x64 PE32+ image: {path}')
    image_base = unpack('<Q', optional + 24)[0]
    headers_size = unpack('<I', optional + 60)[0]
    directory_count = unpack('<I', optional + 108)[0]
    if directory_count > (optional_size - 112) // 8:
        raise ValueError(f'Invalid PE data directories: {path}')
    sections = []
    for index in range(section_count):
        start = optional + optional_size + index * 40
        virtual_size, rva, size, offset = unpack('<IIII', start + 8)
        sections.append((rva, max(virtual_size, size), offset, size))

    def mapped(rva):
        if rva < min(headers_size, len(data)):
            return rva
        for base, virtual_size, offset, size in sections:
            if base <= rva < base + virtual_size and rva - base < size:
                result = offset + rva - base
                if result < len(data):
                    return result
        raise ValueError(f'Unmapped PE address in {path}')

    imports = set()
    for directory, width, name_field in ((1, 20, 12), (13, 32, 4)):
        if directory >= directory_count:
            continue
        rva, size = unpack('<II', optional + 112 + directory * 8)
        if not rva:
            continue
        terminated = False
        for index in range(min(size // width, 4096)):
            descriptor = mapped(rva + index * width)
            values = unpack('<' + 'I' * (width // 4), descriptor)
            if not any(values):
                terminated = True
                break
            name = values[name_field // 4]
            if directory == 13 and not (values[0] & 1):
                name -= image_base
            offset = mapped(name)
            end = data.find(b'\0', offset, offset + 256)
            if end < 0:
                raise ValueError(f'Invalid DLL name in {path}')
            dll = data[offset:end].decode('ascii').lower()
            if not dll.endswith('.dll') or any(ch in dll for ch in '/\\:'):
                raise ValueError(f'Unsafe DLL name in {path}')
            imports.add(dll)
        if not terminated:
            raise ValueError(f'Unterminated PE imports in {path}')
    return sorted(imports)


def system_dll(name):
    return (name.startswith(('api-ms-win-', 'ext-ms-win-'))
            or name.removesuffix('.dll') in SYSTEM_DLLS)


def dependency_files(binary, directories):
    available = {}
    for directory in directories:
        for path in Path(directory).iterdir():
            if path.is_file() and path.suffix.lower() == '.dll':
                available.setdefault(path.name.lower(), path)
    found = {Path(binary).name.lower(): Path(binary)}
    pending = [Path(binary)]
    while pending:
        for name in pe_imports(pending.pop()):
            if system_dll(name) or name in found:
                continue
            if name not in available:
                raise ValueError(f'Missing runtime DLL: {name}; add its folder with --runtime-dir')
            found[name] = available[name]
            pending.append(available[name])
    return found


def reuse_companion_runners(bundle, expected_hash, root):
    if hashlib.sha256(bundle.read_bytes()).hexdigest() != expected_hash:
        raise ValueError('Previous bundle hash does not match the pinned SHA-256')
    with zipfile.ZipFile(bundle) as archive:
        manifest = json.loads(archive.read('OpenKai2/manifest.json'))
        if manifest['architecture'] != 'windows-x64':
            raise ValueError('Expected a Windows x64 companion bundle')
        hashes = manifest['files_sha256']
        source_dir = PurePosixPath(COMPANION_DIR) if manifest.get('reused_runners') else PurePosixPath('.')
        target_dir = root / COMPANION_DIR
        target_dir.mkdir()
        runners = {}
        for entry, expected in hashes.items():
            path = PurePosixPath(entry)
            name = path.name
            if path.parent != source_dir or any(c in name for c in '\\:\r\n'):
                continue
            if name not in COMPANION_RUNNERS and path.suffix.lower() != '.dll':
                continue
            content = archive.read(f'OpenKai2/{entry}')
            if hashlib.sha256(content).hexdigest() != expected:
                raise ValueError(f'Previous bundle payload hash mismatch: {name}')
            target = target_dir / name
            target.write_bytes(content)
            if name in COMPANION_RUNNERS:
                reused = manifest.get('reused_runners', {}).get(entry, {})
                revision = reused.get('source_revision', manifest['source_revision'])
                if binary_source_revision(target) != revision:
                    raise ValueError(f'Previous bundle source revision mismatch: {name}')
                runners[target.relative_to(root).as_posix()] = {
                    'source_revision': revision, 'version': reused.get('version', manifest['version'])}
        if {PurePosixPath(name).name for name in runners} != set(COMPANION_RUNNERS):
            raise ValueError('The previous bundle must contain both companion game runners')
        return runners


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary', required=True, type=Path)
    parser.add_argument('--runtime-dir', action='append', default=[], type=Path)
    parser.add_argument('--budokai3-binary', type=Path, help='Budokai 3 executable for Budokai 2.5 gameplay')
    parser.add_argument('--budokai1-binary', type=Path, help='Budokai executable for Budokai 1 gameplay')
    parser.add_argument('--lobby-binary', type=Path, help='Include the OpenKai2Lobby server utility')
    parser.add_argument('--reuse-companions', type=Path, help='Reuse the verified Budokai 1 and 3 runners from a previous bundle')
    parser.add_argument('--previous-bundle-sha256', help='Pinned SHA-256 of the bundle passed to --reuse-companions')
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--strip-tool', help='Optional compiler strip tool; the original binary is preserved')
    args = parser.parse_args()
    if args.reuse_companions:
        if args.budokai1_binary or args.budokai3_binary:
            parser.error('--reuse-companions replaces both companion binary arguments')
        if not re.fullmatch(r'[0-9a-f]{64}', args.previous_bundle_sha256 or ''):
            parser.error('--reuse-companions requires --previous-bundle-sha256')
    elif args.previous_bundle_sha256:
        parser.error('--previous-bundle-sha256 requires --reuse-companions')
    source_revision = binary_source_revision(args.binary)
    revision = subprocess.run(['git', 'rev-parse', 'HEAD'], cwd=ROOT,
                              capture_output=True, text=True, check=False)
    if revision.returncode == 0 and source_revision != revision.stdout.strip():
        raise ValueError('Native build revision does not match the source checkout; rebuild the runtime')
    files = dependency_files(args.binary, [args.binary.parent, *args.runtime_dir])
    companions = {}
    for binary, product, game in ((args.budokai3_binary, 'OpenKai2-Budokai3.exe', 'Budokai 3'),
                                  (args.budokai1_binary, 'OpenKai2-Budokai1.exe', 'Budokai')):
        if not binary:
            continue
        if binary_source_revision(binary) != source_revision:
            raise ValueError(f'The {game} executable was built from a different source revision')
        needed = dependency_files(binary, [binary.parent, *args.runtime_dir])
        for name, path in needed.items():
            if name in files and path != binary and files[name].read_bytes() != path.read_bytes():
                raise ValueError(f'Both executables need {name} but their copies differ; build them with one toolchain')
        companions[product] = (binary, needed)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='openkai2-bundle-') as temporary:
        root = Path(temporary) / 'OpenKai2'
        root.mkdir()
        for path in files.values():
            shutil.copy2(path, root / ('OpenKai2.exe' if path == args.binary else path.name))
        for product, (binary, needed) in companions.items():
            for path in needed.values():
                target = root / (product if path == binary else path.name)
                if not target.exists():
                    shutil.copy2(path, target)
        reused_runners = reuse_companion_runners(args.reuse_companions, args.previous_bundle_sha256, root) if args.reuse_companions else {}
        if args.lobby_binary:
            for name, path in dependency_files(args.lobby_binary, [args.lobby_binary.parent, *args.runtime_dir]).items():
                target = root / ('OpenKai2Lobby.exe' if path == args.lobby_binary else path.name)
                if target.exists() and target.read_bytes() != path.read_bytes():
                    raise ValueError(f'The lobby utility needs a different copy of {name}')
                if not target.exists():
                    shutil.copy2(path, target)
            if args.strip_tool:
                subprocess.run([args.strip_tool, '--strip-debug', str(root / 'OpenKai2Lobby.exe')], check=True)
            dependency_files(root / 'OpenKai2Lobby.exe', [root])
        executables = ['OpenKai2.exe', *companions, *reused_runners]
        games = {PurePosixPath(path).name for path in executables}
        for executable in executables:
            runner = root / executable
            if args.strip_tool and executable not in reused_runners:
                subprocess.run([args.strip_tool, '--strip-debug', str(runner)], check=True)
            dependency_files(runner, [runner.parent])
            expected_revision = reused_runners.get(executable, {}).get('source_revision', source_revision)
            if binary_source_revision(runner) != expected_revision:
                raise ValueError('Stripped native build revision changed')
        for name in ('LICENSE', 'NOTICE', 'recomplauncher.json'):
            shutil.copy2(ROOT / name, root / name)
        notices = ROOT / 'third_party/licenses'
        if notices.is_dir():
            shutil.copytree(notices, root / 'licenses')
        (root / 'README.txt').write_text(
            'OpenKai2 Windows x64 development build\n\n'
            'Extract the entire ZIP, then double-click OpenKai2.exe and select your\n'
            'original Budokai 2 USA ISO. Keep the DLL files beside the executable.\n'
            + ('For Budokai 2.5 gameplay, choose your Budokai 3 USA ISO under Import\n'
               'and select Budokai 2.5 on the launcher home screen.\n' if 'OpenKai2-Budokai3.exe' in games else '') +
            ('For Budokai 1, select it on the launcher home screen and choose your\n'
             'Budokai USA ISO the first time.\n' if 'OpenKai2-Budokai1.exe' in games else '') +
            'No Python or compiler is needed to launch this bundle.\n\n'
            'Command line: OpenKai2.exe "D:\\Games\\Budokai 2 USA.iso"\n'
            'The ISO must be present at every launch. Its files are verified before\n'
            'execution. Allow disk space for an extracted copy in\n'
            '%LOCALAPPDATA%\\OpenKai2\\discs.\n\n'
            'Startup log: %LOCALAPPDATA%\\OpenKai2\\logs\\startup.log\n\n'
            'Gameplay has been verified through completion in playtesting. Music\n'
            'playback and mod tools remain in development. Completion records and\n'
            'targeted automated checks are documented in the source repository.\n'
            'Source and build instructions: https://github.com/7v0biscuit/OpenKai2\n',
            encoding='utf-8')
        payload = {}
        for path in sorted(root.rglob('*')):
            if path.is_file():
                payload[path.relative_to(root).as_posix()] = hashlib.sha256(path.read_bytes()).hexdigest()
        version = re.search(r'application_version\[\] = "([^"]+)"',
                            (ROOT / 'src/launcher/version.h').read_text()).group(1)
        manifest = {'architecture': 'windows-x64', 'version': version,
                    'source_revision': source_revision,
                    'gameplay_status': 'playable',
                    'completion_status': 'reported_complete',
                    'completion_reference': 'https://github.com/7v0biscuit/OpenKai2/blob/main/docs/dragon-world-validation.md',
                    'automated_full_playthrough': False, 'files_sha256': payload,
                    'imports': {name: pe_imports(root / name) for name in payload
                                if Path(name).suffix.lower() in ('.exe', '.dll')}}
        if reused_runners:
            manifest['reused_runners'] = reused_runners
        (root / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
        with zipfile.ZipFile(args.output, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
            for path in sorted(root.rglob('*')):
                if path.is_file():
                    archive.write(path, path.relative_to(root.parent))
    digest = hashlib.sha256(args.output.read_bytes()).hexdigest()
    args.output.with_suffix(args.output.suffix + '.sha256').write_text(
        f'{digest}  {args.output.name}\n', encoding='ascii')
    print(f'Bundle: {args.output} ({args.output.stat().st_size:,} bytes)')
    print(f'Checked {len(executables)} executable(s) and {sum(name.endswith(".dll") for name in payload)} runtime DLLs; SHA-256: {digest}')


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error))
