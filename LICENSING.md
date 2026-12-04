# Licensing and credits

Copyright (c) 2026 JP-Pwned contributors.

| Scope | License |
| --- | --- |
| `src/jp_pwned`, Python tests, examples, scripts and original documentation | MIT; see `LICENSE` |
| `tester` application and its native tests | AGPL-3.0-only; see `tester/LICENSE` |
| JUCE, obtained separately by CMake | See `tester/JUCE-LICENSE.md` and the licenses in the pinned JUCE source tree |

The Python distribution contains no JUCE or tester code. The repository-wide
source archive contains both separately licensed components. The root MIT
license does not relicense the tester or JUCE.

## Using the Python package in your own application

You may use, modify, bundle and distribute `jp_pwned` in your own controller
software, DAW integrations and commercial or closed-source products under the
MIT license. Include its copyright and MIT permission notice with copies or
substantial portions you distribute (for example in your third-party notices).
Using this Python package does not require publishing your application's source
code. See the [MIT license text](https://opensource.org/license/mit).

The Python package has no JUCE dependency. Installing `jp-pwned` does not import
or link the AGPL tester, and its wheel contains only the MIT Python component.
Optional MIDI dependencies retain their own licenses. If you reuse the native
tester code instead, its AGPL-3.0-only terms apply; it is not covered by the
Python package's MIT permission.

See [integration guidance](docs/integrating.md) and the MIT examples in
`examples/` for backend adapters, MIDI routing and application feedback.

The tester uses JUCE under its AGPLv3 option. The upstream license text is
included as `tester/JUCE-LICENSE.md`; dependency source and bundled third-party
notices remain in the JUCE checkout. CMake pins the official JUCE repository to
`654bdbc7a9db0dae90849b44abe91f339e9f0768`.

Kira's [JamJum JP-1 writeup](https://kirajav.dev/en/projects/jamjum-jp1/) was an
important starting point. This release contains our implementation, captured
protocol fixtures and test work; it does not bundle that article, KuSuite, the
manufacturer's manual or firmware. JamJum, JP-1, KuSuite, JUCE and other product
names belong to their respective owners. This is an independent project.
