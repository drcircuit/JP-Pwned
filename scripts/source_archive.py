"""Build a reproducible source-only zip; never include local builds or user data."""
from pathlib import Path
import hashlib
import zipfile

ROOT = Path(__file__).resolve().parents[1]
VERSION = '0.1.0a1'
TOP_FILES = {'.gitignore', 'pyproject.toml', 'MANIFEST.in', 'README.md', 'LICENSE',
             'LICENSING.md', 'CHANGELOG.md'}
TREES = {'src', 'tests', 'examples', 'docs', 'tester', 'scripts', '.github'}
SKIP = {'__pycache__', '.git', '.deps', '.venv', 'build', 'dist', 'out'}
SUFFIXES = {'.py', '.typed', '.md', '.txt', '.json', '.syx', '.cpp', '.h', '.yml', '.toml'}


def main():
    output = ROOT / 'dist'
    output.mkdir(exist_ok=True)
    archive = output / f'JP-Pwned-{VERSION}-source.zip'
    files = []
    for path in ROOT.rglob('*'):
        if not path.is_file(): continue
        relative = path.relative_to(ROOT)
        if any(part in SKIP or part.endswith('.egg-info') for part in relative.parts): continue
        if len(relative.parts) == 1:
            if relative.name not in TOP_FILES: continue
        elif relative.parts[0] not in TREES:
            continue
        elif path.suffix not in SUFFIXES and path.name not in {'LICENSE', 'CMakeLists.txt'}:
            continue
        files.append(path)
    with zipfile.ZipFile(archive, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zipped:
        for path in sorted(files):
            name = f'JP-Pwned-{VERSION}/' + path.relative_to(ROOT).as_posix()
            item = zipfile.ZipInfo(name, (2026, 12, 4, 0, 0, 0))
            item.compress_type = zipfile.ZIP_DEFLATED
            item.external_attr = 0o100644 << 16
            zipped.writestr(item, path.read_bytes())
    print(f'{archive.name}: {len(files)} source files')
    hashes = []
    for path in sorted(output.iterdir()):
        if path.suffix in {'.zip', '.whl', '.gz'}:
            hashes.append(f'{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}')
    (output / 'SHA256SUMS.txt').write_text('\n'.join(hashes) + '\n', encoding='utf-8')


if __name__ == '__main__': main()
