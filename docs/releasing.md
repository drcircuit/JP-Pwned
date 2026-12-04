# Publishing JP-Pwned

Source: https://github.com/drcircuit/JP-Pwned

The initial release is `0.1.0a1`; distribution `jp-pwned`, import `jp_pwned`.
Check GitHub Actions and PyPI for actual publication status. A pending publisher
alone does not reserve a package name or create the public PyPI project.

## One-time PyPI setup

In your PyPI account's Publishing page, add a pending GitHub publisher:

| Field | Value |
| --- | --- |
| PyPI project name | `jp-pwned` |
| Owner | `drcircuit` |
| Repository | `JP-Pwned` |
| Workflow filename | `pypirelease.yml` |
| Environment | `pypi` |

The workflow requests a short-lived identity token only in the upload job.
No permanent PyPI token belongs in the repository or workflow.
See [PyPI's pending publisher instructions](https://docs.pypi.org/trusted-publishers/creating-a-project-through-oidc/).

## Release

1. Confirm the Offline checks workflow passes for the intended main commit.
2. Run **Publish Python package** manually on `main`. It rebuilds and tests the
   Python package, validates metadata and creates source archives.
3. The `pypi` job uploads the wheel and sdist through Trusted Publishing. On the
   first successful upload, PyPI creates the project in the publisher's account.
4. After upload, the release job creates the matching GitHub alpha tag/release
   with source zip, wheel, sdist and SHA-256 hashes. If that final job fails,
   retry only that job; do not attempt to upload the same PyPI files twice.
5. Verify a fresh installation from PyPI and update the README publication state.

Publication runs only on a manual workflow dispatch, never on ordinary pushes
or pull requests. Before a later version, update `pyproject.toml`, `__version__`,
CLI version assertions, source-archive version, native app version and the
release workflow's tag/notes together.

## Local checks

```powershell
python -m pip install -e . build twine
python -m unittest discover -s tests -v
python -m build
python -m twine check dist/*.whl dist/*.tar.gz
python scripts/source_archive.py
cmake -S tester -B out/tester -A x64
cmake --build out/tester --config Release --parallel 6
ctest --test-dir out/tester -C Release --output-on-failure
```

The wheel and sdist exclude native tester code. The source zip includes it with
the separate AGPL license. Tests use fixtures and synthetic peers, not devices.
The Python transport's physical-device validation remains pending for this
alpha; publishing does not imply a new hardware test.

The source archive excludes builds, environments, logs and user data. Do not add
KuSuite, manufacturer manuals, music libraries or recordings. If distributing
native binaries later, include the matching worker, license notices and access
to corresponding application/dependency source for the exact build. CMake pins
the official JUCE revision used by the tester.

## Windows portable release

The `v0.1.0a1` release also provides the Windows x64 tester, a corresponding
source archive including the exact JUCE dependency, and
`WINDOWS-SHA256SUMS.txt`. Existing Python artifacts are unchanged.

To recreate this packaging, use a clean checkout of the release tag and the
pinned JUCE checkout. Configure the native build with
`-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded` and build Release. Run CTest and
inspect both executables' dependencies with `dumpbin /dependents`; they should
not import VCRUNTIME/MSVCP redistributable DLLs. Then run the packaging script
from the current repository, pointing it at those exact build/source inputs:

```powershell
python scripts/package_windows.py --source ../jp-pwned-release --juce ../JUCE --build ../jp-pwned-windows-build --output dist/windows
```

Upload the two resulting ZIP files and `WINDOWS-SHA256SUMS.txt` to the matching
release. Keep the application/dependency source download clearly linked next
to the binary. Do not replace the existing wheel/sdist or move an existing tag.
The binary is currently unsigned. Validate extracted contents and checksums;
live device and audio tests remain separate, explicitly requested activities.
