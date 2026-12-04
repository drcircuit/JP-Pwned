# Windows tester: download and run

[Download JP-Pwned Tester 0.1.0a1 for Windows x64](https://github.com/drcircuit/JP-Pwned/releases/download/v0.1.0a1/JP-Pwned-Tester-0.1.0a1-windows-x64.zip).

1. Extract the **whole ZIP** to a folder.
2. Open `JP-Pwned Tester.exe`. Keep `jp_pwned_worker.exe` beside it.
3. Close KuSuite and other JP-1 configuration clients, then choose CONNECT INPUT.
4. Choose a pad mode and press START PAD LIGHTS. Connecting input alone does not
   turn on RGB output.
5. Choose DEMO SIGNAL for the synthetic spectrum, or LISTEN TO WINDOWS OUTPUT
   to visualize audio playing through the default Windows output.

No Python, JUCE installation, compiler or separate Visual C++ runtime installer
is required. Both executables include the MSVC runtime; inspected imports are
Windows system libraries. The target is 64-bit Windows (Windows 10/11); this
release has not been tested on every Windows version or on ARM64 emulation.

The ZIP is a portable app, not an installer. This build is unsigned, so Windows
may display an unknown-publisher warning. Download from the project's official
GitHub release and compare the ZIP's SHA-256 with `WINDOWS-SHA256SUMS.txt` there.

Stop/restore before unplugging normally. Loss of the USB device can prevent
restoration, and a failed session needs a fresh explicit connection. The tester
does not change audio playback or equalization; loopback visualization includes
all sound on the selected Windows output.

## Source and license

The tester is AGPL-3.0-only. Its ZIP contains the license, dependency notices,
build identity and a link to the matching corresponding-source archive on the
same release page. That archive includes the application source, exact JUCE
revision and rebuild instructions; it is available at no additional charge.

The separate MIT Python package is designed for reuse in other apps, including
commercial and closed-source controller/DAW projects. See [integration guidance](integrating.md).

## Validation

This portable binary is built from release tag `v0.1.0a1` with static MSVC
runtime linkage. Native offline tests passed for this build, and its package
contents and DLL imports were checked. No fresh live UI, MIDI-device or audio
test was performed when preparing the ZIP. The predecessor tester was confirmed
working on our physical JP-1; other devices/firmware remain unverified.
