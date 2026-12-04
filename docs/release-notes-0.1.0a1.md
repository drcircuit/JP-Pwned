Initial JP-Pwned alpha: a Python library and standalone Windows tester for the JamJum JP-1.

- MIT Python codec, optional isolated Mido/RtMidi transport and CLI.
- RGB pad control, bank confirmation, best-effort restoration and event monitoring.
- AGPL-3.0-only JUCE tester source with knob gauges, RGB sweeps and rainbow spectrum.
- Captured protocol fixtures, technical writeup and offline failure tests.

Install: `python -m pip install "jp-pwned[midi]==0.1.0a1"`

The Python wheel/sdist do not include the tester. The source zip includes both components and their licenses; native dependencies are fetched at the pinned revision by CMake.

The predecessor C++ tester was confirmed working on our physical JP-1. This Python port has offline tests but still needs its own hardware validation. Bulk RGB mode, other firmware and complete hot-unplug/power-cycle behavior remain unverified. No manufacturer software or firmware is bundled.
