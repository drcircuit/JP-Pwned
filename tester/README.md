# JP-Pwned Tester

A standalone Windows tester extracted from the working JP-1 integration.
Its GUI includes a 4×4 pad view, eight knob gauges, MIDI event logging, a control
guide, RGB sweep across three banks and rainbow spectrum visualization.

## Run without compiling

Download the [Windows x64 ZIP](https://github.com/drcircuit/JP-Pwned/releases/download/v0.1.0a1/JP-Pwned-Tester-0.1.0a1-windows-x64.zip),
extract everything, and run `JP-Pwned Tester.exe` with `jp_pwned_worker.exe`
beside it. The portable build includes its C++ runtime. See
[Windows instructions](../docs/windows-tester.md) for startup controls, license,
checksums and matching source downloads.

## Build

Install Visual Studio C++ desktop tools, CMake 3.24+ and Git. From the repository
root, in a developer terminal:

```powershell
cmake -S tester -B out/tester -A x64
cmake --build out/tester --config Release --parallel 6
ctest --test-dir out/tester -C Release --output-on-failure
```

CMake fetches the pinned JUCE source revision. To use an existing checkout at
that revision, add `-DJUCE_SOURCE_DIR=C:/path/to/JUCE` when configuring. No
arranger code, WebView2, VST SDK or audio interface is required.

Run `out/tester/jp_pwned_tester_artefacts/Release/JP-Pwned Tester.exe`.
Keep the sibling `jp_pwned_worker.exe` with it. The worker handles MIDI and
Windows loopback capture. Both must come from the same build.

## Controls

Close KuSuite and any other configuration client first. CONNECT INPUT reads
the device preset and starts event monitoring. It does **not** enable RGB
updates. Press START PAD LIGHTS separately, then select a solid color, rainbow
spectrum, four knob columns or the all-bank RGB sweep. The on-screen spectrum
can move while hardware output is off; check the output state before diagnosing
color encoding. The packet counter records completed driver submissions, not
acknowledgements from the LEDs.

DEMO SIGNAL needs no audio stream. LISTEN TO WINDOWS OUTPUT captures the default
Windows playback endpoint, including other applications' sounds. It generates
no audio and does not change Spotify playback or equalization.

Absolute knob mode matches the captured preset. Relative interpretation is an
experimental option for differently configured devices. The lower four knob
column mode lets you check amplitude-to-pad mapping independently of audio.

Normal stop attempts to restore all touched banks and the original selection.
USB loss or a stalled worker invalidates cached state and requires a new manual
connection. The Windows job object bounds child lifetime. This does not prove
that hot-unplug problems in Windows or other applications have been eliminated.
The shared output-ownership mutex intentionally retains its original internal
name so this tester and the arranger cannot both own their C++ output workers.

## Offline only

CTest uses synthetic worker peers before any device APIs. A render-only preview
is also available; it uses synthetic display data without opening device ports
or an audio stream:

```powershell
& 'out/tester/jp_pwned_tester_artefacts/Release/JP-Pwned Tester.exe' --render-preview preview.png
```

This release is an extraction/rebrand of the predecessor tested on our unit.
Repeating the hardware matrix on a second unit/firmware remains useful. See
`../docs/protocol.md` for the evidence limits.

## License

AGPL-3.0-only; see `LICENSE`. JUCE licensing and dependency notices are preserved
in `JUCE-LICENSE.md` and the fetched dependency source. The Python package is a
separate MIT component and is not needed to run this tester.
