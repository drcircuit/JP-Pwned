# JP-Pwned

**Make the JamJum JP-1's RGB pads part of your application.**

JP-Pwned is an independent protocol library and Windows controller tester,
developed while connecting a JP-1 to a live arranger application. It includes
a small Python package, a rainbow spectrum tester, captured MIDI fixtures, and
a technical account of how the controller's messages were decoded.

**Published alpha: [0.1.0a1 on PyPI](https://pypi.org/project/jp-pwned/0.1.0a1/).**
[GitHub release and downloads](https://github.com/drcircuit/JP-Pwned/releases/tag/v0.1.0a1).
The tester's predecessor worked on our physical unit. This extracted release
and the new Python port have offline tests; the Python transport still needs
its own physical-device validation. Other firmware revisions are unverified.

## What's here

| Component | What it does |
| --- | --- |
| Python `jp_pwned` | Encode RGB messages, decode preset/status replies, monitor MIDI, manage color sessions |
| `tester/` | Windows GUI with pad display, knob gauges, event log, RGB sweep and rainbow spectrum |
| `docs/reverse-engineering.md` | GitHub writeup: investigation, evidence and lessons |
| `docs/protocol.md` | Byte layout, checksums, port roles and verification limits |
| `docs/medium-article.md` | Article draft with places for photos |

## Python quick start

Install the published alpha from PyPI:

```powershell
python -m pip install "jp-pwned[midi]==0.1.0a1"
```

The [release workflow](https://github.com/drcircuit/JP-Pwned/actions/workflows/pypirelease.yml)
shows publication status. Source installation is available immediately:

Requires Python 3.10 or newer. Clone the repository and enter its root:

```powershell
git clone https://github.com/drcircuit/JP-Pwned.git
cd JP-Pwned
python -m venv .venv
.venv\Scripts\python -m pip install ".[midi]"
.venv\Scripts\python -m jp_pwned --help
.venv\Scripts\python -m jp_pwned color FF00FF
```

The last command is a **dry run**. It opens no MIDI ports. The pure codec has no
third-party dependencies; `[midi]` adds Mido and python-rtmidi. An installed
package also provides the `jp-pwned` command.

For a deliberate hardware session, close KuSuite and other JP-1 output clients:

```powershell
jp-pwned ports
jp-pwned status
jp-pwned monitor --seconds 20
jp-pwned color FF00FF --bank 1 --seconds 3 --send
jp-pwned rainbow --seconds 15 --send
```

`monitor` opens only the performance input. `status` uses the configuration
handshake and reads the preset and banks, without changing colors. The color
commands try to restore original colors and the original pad bank on exit.
Restoration cannot be guaranteed after unplugging, a worker timeout or a crash.

Default Windows port names are `JP-1 Pad`, `MIDIIN3 (JP-1 Pad)` and
`MIDIOUT3 (JP-1 Pad)`. `--input`/`--output` let you select exact alternative names.
There is no silent fallback to a different device. Port naming and transport
behavior on macOS/Linux have not been validated.

### Use it in your project

```python
import time
from jp_pwned import JP1

def main():
    with JP1() as pad:
        pad.set_colors([0xFF00FF] * 16, bank=0)
        time.sleep(3)

if __name__ == "__main__":
    main()
```

The main guard is required for the spawned MIDI helper on Windows. Python banks
and pad indices are **zero-based**; CLI bank numbers are **1, 2, 3**. RGB values
are ordinary `0xRRGGBB` integers; the library handles the on-wire GRB ordering.
`set_pad(0, 0x00FF00)` changes one pad while retaining the other known colors.

`JP1` reads the original preset, checks fresh bank status before updates,
confirms requested bank changes, coalesces unchanged pads and limits frames to
10 Hz. The default sends addressed pad updates. The `bulk=True` / `--bulk`
option exposes the `FF` selector as an experimental alternative.

MIDI backend calls run in a subprocess with bounded response waits. A transport
failure closes that session; create a new one for an explicit reconnect.
Only one configuration client should control the device at a time. The Python
library does not enforce a cross-process ownership lock and cannot repair an
OS-level USB/MIDI failure.

No high-level API writes presets to flash. Low-level `MidiTransport.send()` is
general MIDI access: callers are responsible for messages they supply.

## Desktop tester

**[Download the Windows x64 portable ZIP](https://github.com/drcircuit/JP-Pwned/releases/download/v0.1.0a1/JP-Pwned-Tester-0.1.0a1-windows-x64.zip).**
Extract the entire ZIP, then run `JP-Pwned Tester.exe`. Keep
`jp_pwned_worker.exe` beside it. Python, JUCE and a compiler are not required.
The build is unsigned; the release page also provides checksums and the exact
source/dependency bundle. See [Windows instructions](docs/windows-tester.md).

See `tester/README.md` for the standalone CMake build. It needs Windows, Visual
Studio's C++ desktop tools, CMake and Git; it does not need the arranger, ASIO,
VSTs, Toontrack products or Python.

1. Connect input to see pad events and knob gauges.
2. Choose a pad mode: spectrum, lower-four-knob columns, RGB sweep or solid color.
3. Press **START PAD LIGHTS** to enable device output explicitly.
4. For spectrum, choose **DEMO SIGNAL** or **LISTEN TO WINDOWS OUTPUT**.
5. Stop/restore before disconnecting normally.

The spectrum uses Windows output loopback. It can visualize Spotify or other
audio playing through that output, including system sounds; it is not a Spotify
API integration or an audio equalizer. The tester does not modify that audio.

The captured knobs are absolute 0–127 controls, despite their encoder-like feel.
Use absolute mode for this preset. FULL LEVEL and 16 LEVEL are local velocity
features; 16 LEVEL makes the pads share a note, so turn it off for distinct pad
assignments. Mappings can differ with another hardware preset.

## Offline verification

```powershell
python -m pip install -e .
python -m unittest discover -s tests -v
python -m pip install build twine
python -m build
python -m twine check dist/*
```

Tests use capture fixtures and synthetic processes, never MIDI or audio devices.
They check byte-for-byte encoding, malformed packets, bank confirmation,
restoration, coalescing, worker failure/timeout, CLI dry runs and absolute knobs.
Native tests additionally cover spectrum analysis and the Windows supervisor.

## Credits and licenses

**Building your own controller app or DAW integration?** The Python package is
MIT-licensed and may be used in commercial and closed-source applications with
its copyright and permission notice retained. It has no JUCE dependency and
does not include the AGPL tester. See [integration examples](docs/integrating.md)
and the [license scope](LICENSING.md).

Our starting point was [Kira's JamJum JP-1 investigation](https://kirajav.dev/en/projects/jamjum-jp1/),
followed by KuSuite comparisons and interactive tests on our controller.

Python and original documentation: **MIT**. Desktop tester: **AGPL-3.0-only**,
using JUCE's open-source option. See `LICENSING.md`. Credit:
**JP-Pwned contributors**. This project is not affiliated with the manufacturer.
