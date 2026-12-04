"""MIT: package a tested Windows Release build and its complete source inputs.

Run after CMake/CTest with -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded.
Source and JUCE checkouts must be clean. Does not launch the app or touch MIDI.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import zipfile

VERSION = '0.1.0a1'
JUCE_COMMIT = '654bdbc7a9db0dae90849b44abe91f339e9f0768'
RELEASE = f'https://github.com/drcircuit/JP-Pwned/releases/download/v{VERSION}/'


def git(folder, *args):
    return subprocess.check_output(['git', '-C', str(folder), *args], text=True).strip()


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def amd64(path):
    data = path.read_bytes()
    assert data[:2] == b'MZ', 'Missing PE header'
    offset = struct.unpack_from('<I', data, 0x3c)[0]
    assert data[offset:offset + 4] == b'PE\0\0'
    assert struct.unpack_from('<H', data, offset + 4)[0] == 0x8664, 'Expected AMD64 build'


def zip_folder(folder, destination):
    with zipfile.ZipFile(destination, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as out:
        for path in sorted(folder.rglob('*')):
            if path.is_file():
                out.write(path, path.relative_to(folder.parent).as_posix())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', required=True, type=Path)
    parser.add_argument('--juce', required=True, type=Path)
    parser.add_argument('--build', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    for folder in (args.source, args.juce):
        assert not git(folder, 'status', '--porcelain'), f'Uncommitted source: {folder}'
    commit = git(args.source, 'rev-parse', 'HEAD')
    assert commit == git(args.source, 'rev-parse', f'v{VERSION}^{{commit}}'), 'Build release tag source'
    assert git(args.juce, 'rev-parse', 'HEAD') == JUCE_COMMIT
    cache = (args.build / 'CMakeCache.txt').read_text(encoding='utf-8')
    assert re.search(r'CMAKE_MSVC_RUNTIME_LIBRARY:\w+=MultiThreaded\s*$', cache, re.M)
    compiler_files = list((args.build / 'CMakeFiles').glob('*/CMakeCXXCompiler.cmake'))
    compiler_text = compiler_files[0].read_text(encoding='utf-8')
    compiler = re.search(r'set\(CMAKE_CXX_COMPILER_VERSION "([^"]+)"', compiler_text)[1]
    args.output.mkdir(parents=True, exist_ok=True)
    binary_name = f'JP-Pwned-Tester-{VERSION}-windows-x64'
    source_name = f'JP-Pwned-Tester-{VERSION}-corresponding-source'
    source_url = RELEASE + source_name + '.zip'
    manifest = dict(version=VERSION, architecture='windows-x64', configuration='Release',
        application_commit=commit, juce_commit=JUCE_COMMIT, compiler='MSVC ' + compiler,
        runtime='MultiThreaded (/MT)', signed=False, corresponding_source=source_url)
    with tempfile.TemporaryDirectory(prefix='jp-pwned-package-') as temp:
        temp = Path(temp)
        package = temp / binary_name
        package.mkdir()
        binaries = args.build / 'jp_pwned_tester_artefacts/Release'
        for name in ('JP-Pwned Tester.exe', 'jp_pwned_worker.exe'):
            amd64(binaries / name)
            shutil.copy2(binaries / name, package / name)
        licenses = package / 'licenses'
        licenses.mkdir()
        shutil.copy2(args.source / 'tester/LICENSE', licenses / 'AGPL-3.0.txt')
        shutil.copy2(args.source / 'tester/JUCE-LICENSE.md', licenses / 'JUCE-LICENSE.md')
        # Preserve upstream standalone license/notice files. Inline notices are
        # retained in full in the accompanying JUCE source archive.
        for path in args.juce.rglob('*'):
            if not path.is_file() or '.git' in path.parts:
                continue
            if path.name.upper().startswith(('LICENSE', 'COPYING', 'NOTICE', 'OFL')):
                target = licenses / 'upstream' / path.relative_to(args.juce)
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(path, target)
        jpeg = args.juce / 'modules/juce_graphics/image_formats/jpglib/README'
        shutil.copy2(jpeg, licenses / 'IJG-JPEG-README.txt')
        (package / 'THIRD-PARTY-NOTICES.txt').write_text(
            'JP-Pwned Tester uses JUCE under AGPLv3. See licenses/ and the full\n'
            'corresponding source for dependency copyright/license notices.\n'
            'This software is based in part on the work of the Independent JPEG Group.\n'
            'The C/C++ runtime is statically linked from Microsoft Visual C++ 2026.\n'
            'The separate Python library is MIT-licensed and is not part of this executable.\n', encoding='utf-8')
        readme = f'''JP-Pwned Tester {VERSION} - Windows x64 portable build

Extract this entire folder. Run JP-Pwned Tester.exe and keep jp_pwned_worker.exe
beside it. No compiler, Python or separate Visual C++ runtime install is needed.
Target: Windows 10/11 x64. This unsigned build has not been tested on every OS.

Close KuSuite/other JP-1 configuration clients. CONNECT INPUT starts monitoring;
START PAD LIGHTS separately enables RGB output. DEMO SIGNAL needs no audio.
LISTEN TO WINDOWS OUTPUT visualizes the default playback endpoint, including
other applications' sounds. The app does not alter playback/equalization.
Use absolute knob mode with the captured preset. Stop/restore before unplugging.

License: AGPL-3.0-only. See licenses/AGPL-3.0.txt and THIRD-PARTY-NOTICES.txt.
Matching application/dependency source and build instructions, at no charge:
{source_url}
Application commit: {commit}
JUCE revision: {JUCE_COMMIT}

This binary passed offline native tests and import/package checks. No fresh
live UI, hardware or audio test was performed during packaging.
Docs: https://github.com/drcircuit/JP-Pwned/blob/main/docs/windows-tester.md
'''
        (package / 'README.txt').write_text(readme, encoding='utf-8')
        (package / 'BUILD-INFO.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
        (package / 'SHA256SUMS.txt').write_text(''.join(f'{sha(p)}  {p.name}\n' for p in sorted(package.glob('*.exe'))), encoding='utf-8')
        zip_folder(package, args.output / (binary_name + '.zip'))
        rebuild = f'''# Corresponding source for JP-Pwned Tester {VERSION}

This archive contains the exact application source and full JUCE source used
for the Windows x64 portable binaries, including upstream dependency notices.
Application: {commit}
JUCE: {JUCE_COMMIT}
Compiler used: MSVC {compiler}; Visual Studio 2026; C++20; Release; /MT.

From this extracted directory, in a Visual Studio C++ developer PowerShell:

```powershell
cmake -S JP-Pwned/tester -B out -A x64 -DJUCE_SOURCE_DIR="$((Resolve-Path JUCE).Path)" -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
cmake --build out --config Release --parallel 6
ctest --test-dir out -C Release --output-on-failure
```

The GUI and worker are in out/jp_pwned_tester_artefacts/Release/. Keep them
together. The source is unmodified from the listed commits. Build timestamps
and toolchain differences can change binary hashes; byte-identical builds are
not claimed. CMake, Visual Studio and the Windows SDK are standard build tools
and are not included. The application/dependency sources retain their licenses.
'''
        with zipfile.ZipFile(args.output / (source_name + '.zip'), 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as out:
            for label, folder in (('JP-Pwned', args.source), ('JUCE', args.juce)):
                archive = temp / (label + '.zip')
                subprocess.run(['git', '-C', str(folder), 'archive', '--format=zip',
                    '--output=' + str(archive), 'HEAD'], check=True)
                with zipfile.ZipFile(archive) as incoming:
                    for item in incoming.infolist():
                        if item.is_dir(): continue
                        item.filename = source_name + '/' + label + '/' + item.filename
                        original_name = item.filename.split('/' + label + '/', 1)[1]
                        out.writestr(item, incoming.read(original_name))
            out.writestr(source_name + '/REBUILD.md', rebuild)
            out.writestr(source_name + '/BUILD-INFO.json', json.dumps(manifest, indent=2))
        names = (binary_name + '.zip', source_name + '.zip')
        (args.output / 'WINDOWS-SHA256SUMS.txt').write_text(''.join(f'{sha(args.output / name)}  {name}\n' for name in names), encoding='utf-8')
        for name in names:
            print(f'{name}: {(args.output / name).stat().st_size:,} bytes')


if __name__ == '__main__': main()
