# JamJum JP-1 protocol notes

This describes captures from one JP-1 and KuSuite 5.2, plus controlled physical
tests. It is an interoperability reference, not a manufacturer specification.
Unknown fields are preserved. No firmware modification is involved.

## Ports and session

| Windows name in our setup | Observed role |
| --- | --- |
| `JP-1 Pad` | Primary performance input: pads, knobs, transport |
| `MIDIIN2 (JP-1 Pad)` | Secondary performance mirror in captures |
| `MIDIIN3 (JP-1 Pad)` | Configuration replies |
| `MIDIOUT3 (JP-1 Pad)` | Configuration requests and color updates |

Do not merge the primary and mirror inputs blindly: this can duplicate events.
Names are OS/backend-dependent. Do not infer a configuration port from its
position in an enumeration. These are USB observations; Bluetooth is untested.

Captured wire messages, including SysEx delimiters:

```text
HELLO        F0 78 32 45 00 00 00 40 7F F7
GOODBYE      F0 78 32 55 03 00 00 40 7F F7
STATUS_QUERY F0 78 32 19 03 00 00 40 7F F7
PRESET_QUERY F0 78 32 1D 0B 00 00 00 00 7F 01 F7
```

The high-level sequence is: open the configuration pair, send HELLO, request the
preset, request status, then send bounded live updates. Use fresh status to
preserve unrelated controls when selecting a bank. Confirm the requested bank
with a status reply before writing colors. On normal exit restore touched banks
and the initial selection, then send GOODBYE. A missing device cannot restore
itself: stop writing and require an explicit new connection.

## Eight-bit payloads in seven-bit MIDI

The raw packet is packed as a continuous LSB-first bitstream. Raw bit `i*8+k`
becomes bit `(i*8+k)%7` of wire data byte `(i*8+k)//7`. Surround those seven-bit
bytes with `F0` and `F7`. This includes the raw header, rather than packing only
the RGB values. It is not the common scheme with a separate high-bit mask for
each group of seven bytes.

```python
from jp_pwned.protocol import pack_7bit, unpack_7bit

raw = bytes.fromhex("78 59 51 37 00 00")
assert unpack_7bit(pack_7bit(raw), len(raw)) == raw
```

## Status / bank selection

47 wire bytes decode to 39 raw bytes:

| Raw offset | Meaning |
| --- | --- |
| 0–5 | `78 59 50 20 00 00` |
| 6–7 | Tempo bytes in the captured status; preserved |
| 8 | Pad bank, 0–2 |
| 9 | Knob bank, 0–2 |
| 10–37 | Other status fields; preserved |
| 38 | Complement checksum |

The sum of raw bytes 6 through 38 modulo 256 is 255. To select a pad bank, change
only raw byte 8, recompute raw byte 38 as `(255 - sum(raw[6:38])) & 255`, repack
and request confirmation. The fixtures contain independent selections of all
three pad banks and are reproduced exactly by the Python and native codecs.

## RGB update

73 wire bytes decode to 62 raw bytes:

| Raw offset | Meaning |
| --- | --- |
| 0–5 | `78 59 51 37 00 00` |
| 6 | Pad selector 0–15; `FF` is the bulk candidate |
| 7–54 | Sixteen RGB colors, three bytes each in **G, R, B** order |
| 55–57 | Knob-bank indicator color, GRB |
| 58–60 | Pad-bank indicator color, GRB |
| 61 | `(255 - sum(raw[6:61])) & 255` |

The selector chooses a **pad within the active pad bank**, not the bank itself.
Even a single-pad update contains the full palette. The default implementation
emits selectors 0–15, retaining original indicator colors. Later frames send
only changed pads. The `FF` bulk path is present in KuSuite's color-write logic;
it remains opt-in because the successful final user test used individual-pad
mode and did not isolate bulk-mode behavior.

Six captured color messages use selector 0. Rebuilding them provides independent
golden tests for framing, packing, GRB order and checksum. Switching selector 0
to `FF` requires a corresponding checksum adjustment; retaining the old checksum
is incorrect. Driver acceptance does not confirm that an LED physically changed.

## Preset reply

The observed reply is 952 wire bytes. Its wire command bytes at indices 3–5 are
`1D 43 33`. After whole-packet unpacking, the 822-byte configuration starts at
raw offset 7. The decoded configuration matched an independently exported
KuSuite `.jpp` configuration byte for byte.

| Configuration offset | Content |
| --- | --- |
| 0–119 | 24 knob records, 5 bytes each (three banks × eight) |
| 120–311 | 48 pad records, 4 bytes each (three banks × sixteen) |
| 312–455 | 48 pad colors, GRB |
| 456–479 | Six normal key records, 4 bytes each |
| 480–503 | Six long-press key records, 4 bytes each |
| 504–512 | Three knob-bank colors, GRB |
| 513–521 | Three pad-bank colors, GRB |
| 522–821 | SysEx storage region |

Record mode bits are not fully documented; the Python API retains raw records.
The reply's complete checksum/integrity scheme is **not identified**. The parser
checks length, framing and canonical packing, but reports
`checksum_verified=False`. It does not claim corruption detection for every
modified configuration byte.

The `.jpp` export inspected during research starts with the eight-byte signature
`JP-1 Pad`, a four-byte big-endian uncompressed size, then zlib-compressed XML.
The release does not implement a `.jpp` writer, preset upload or flash save.

## Captured performance mapping

These are preset-specific observations, not hard-coded universal assignments.
Channels in this table use human-readable 1–16 numbering.

| Control | Observed mapping |
| --- | --- |
| Pads, banks 1 / 2 / 3 | Channel 10 notes 36–51 / 52–67 / 68–83 |
| Knobs, banks 1 / 2 | Channel 1 CC 30–37 / 38–45; absolute 0–127 |
| Knobs, bank 3 | Preset records indicate CC 46–53; physical sweeps not verified |
| PREV / BT / NEXT | Channel 1 CC 19 / 20 / 21 |
| PLAY / STOP / RECORD | Channel 1 CC 22 / 23 / 24 |
| Long PREV / long PLAY | Channel 1 CC 25 / 27 in the dedicated hold test |

The reference fixture has 726 knob CC events with both rising and falling
sequences. Treating 0 and 127 as direction tokens gives the wrong result for
this preset: use `value / 127`. Physical encoder construction is not evidence
of a relative MIDI encoding. Python transport labels are therefore opt-in via
`decode_event(..., captured_preset=True)`.

FULL LEVEL produced velocity 127 for the tested hits. In the 16 LEVEL test,
the sixteen pads played the same note with velocities 8, 16, 24, 32, 40, 48,
56, 64, 72, 80, 88, 96, 104, 112, 120 and 127. This observation supports a velocity
ladder, not sixteenth-note quantization. Turn it off for distinct section pads.

SHIFT plus transport matched ordinary transport messages in the recorded test.
The manual describes SHIFT as a local settings modifier for pad legends, and
SHIFT + NOTE REPEAT for the second set of legends. HOLD denotes long presses;
it is not a separate physical button. These local controls need not emit their
own standalone MIDI message.

## Evidence and remaining checks

| Claim | Evidence / limit |
| --- | --- |
| Runtime colors can be changed without KuSuite | Controlled magenta/orange and magenta/green probes, then user-confirmed working tester |
| All-bank preset/bank layout | Independent captures; all 48 physical pad notes recorded |
| Final per-pad spectrum/knob operation | User confirmation of the predecessor tester; not a new hardware test of this extraction |
| Python encoding/session logic | Captured golden vectors and synthetic I/O tests; physical Python transport test still pending |
| `FF` bulk selector | KuSuite code path plus codec checks; not separately confirmed in the final hardware session |
| Restoration and disconnect behavior | Offline state-machine/process tests; complete cold-start/unplug matrix still pending |
| Flash persistence | Unknown; no deliberate flash save in our lighting probes |
| Other units, firmware, Bluetooth, macOS/Linux | Not verified |

An earlier reconnect coincided with focus/input trouble in Chrome and the chat
app; other Windows applications remained usable. Restarting the affected apps
recovered them. The cause is unresolved. Process isolation is defensive design,
not evidence that this OS-level behavior has been fixed.

## Sources

- [Kira's JP-1 investigation](https://kirajav.dev/en/projects/jamjum-jp1/): the community starting point.
- [Manufacturer JP-1 page](https://www.kuwee.cn/jp1): product/manual/editor context.
- `../tests/fixtures/`: deliberately small captures from our own test session.
- `../src/jp_pwned/protocol.py` and `../tester/src/JamJumProtocol.h`: executable descriptions of the supported messages.
