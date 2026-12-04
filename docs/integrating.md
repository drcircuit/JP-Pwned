# Using JP-Pwned in a controller application or DAW integration

The Python library is intended for reuse. Install the published alpha:

```shell
python -m pip install "jp-pwned[midi]==0.1.0a1"
```

Use `jp-pwned==0.1.0a1` without the MIDI extra if your application already owns
the MIDI backend. Pure encoders/decoders have no third-party dependencies and
perform no device I/O on import.

## License boundary

The Python code and examples are MIT-licensed: commercial use, modification and
redistribution in closed-source applications are permitted with the copyright
and permission notice retained. See [LICENSE](../LICENSE). The separately built
JUCE tester is AGPL-3.0-only and is not imported or linked by the Python package.
Installing the Python wheel does not bring the tester's license into your app.
Optional dependencies keep their own notices and licenses.

## Choose the layer that fits your application

| Layer | Integration point |
| --- | --- |
| `decode_event(raw)` | Turn a complete MIDI message into a note/CC/pressure/transport event |
| `decode_status`, `decode_preset`, `color_packet` | Use the JP-1 protocol with your own MIDI I/O |
| `JP1(transport)` | Supply an adapter with `open`, `send`, `receive`, `close` |
| `JP1()` | Use the included isolated Mido/RtMidi backend for RGB sessions |
| `MidiTransport(input_name, output_name)` | Monitor or route MIDI through explicitly selected ports |

The protocol-specific parts target the **JamJum JP-1**. They do not implement a
universal RGB protocol for unrelated controllers. MIDI event decoding is generic;
reference transport labels and the example channel/note assignments are
preset-specific. No particular DAW, plug-in API or virtual MIDI driver is bundled.

## Route performance MIDI to a DAW

[`examples/daw_bridge.py`](../examples/daw_bridge.py) forwards complete MIDI
channel messages from the primary JP-1 input to an explicitly selected output.
The default is an offline demonstration; `--send` is required for actual I/O:

```shell
python examples/daw_bridge.py
python examples/daw_bridge.py --send --output "Your existing DAW MIDI port"
```

First list ports with `jp-pwned ports`. Enable the destination input in your DAW
and select the appropriate instrument or control-surface mapping there. On
Windows, create the virtual MIDI route using your preferred routing tool first;
this example does not create virtual ports. See the
[Mido RtMidi backend documentation](https://mido.readthedocs.io/en/stable/backends/rtmidi.html).

This is an application-level routing example, not a low-latency DAW driver.
It forwards notes, controllers, pressure, programs and pitch bend. SysEx and
system messages are deliberately excluded. In particular, it does not forward
the JP-1 configuration conversation into an instrument. Its final cleanup sends
individual note-offs for notes it forwarded and releases sustain on channels
where it forwarded sustain-on. A disconnected output can prevent cleanup.

Avoid loops: do not route the DAW output back into the same input being bridged.
Do not also enable the controller directly in the DAW if that would duplicate
the bridge's notes. Select one primary performance input, rather than merging
the primary port with its mirror. Close other configuration clients before using
RGB output.

## Respond to your application's state with colors

```python
from jp_pwned import JP1

def show_state():
    with JP1() as controller:
        colors = [0x080808] * 16
        colors[0] = 0x00FF80  # playing
        colors[1] = 0xFF8000  # queued
        controller.set_colors(colors, bank=0)
        input("Press Enter to restore and stop... ")

if __name__ == "__main__":
    show_state()
```

Send these updates when the DAW confirms its state, rather than assuming every
pad press caused the requested action. The library preserves original bank
indicator colors, confirms bank changes and coalesces unchanged pads. Bank and
pad indices in Python are zero-based. The session attempts restoration on exit.

Your app decides the meanings, note/CC mappings, palette and transport behavior.
There is no automatic DAW discovery or synchronization; connect this feedback
to the state/events exposed by your chosen DAW API.

## Bring your own MIDI backend

The adapter interface is documented by `jp_pwned.transport.Transport`:

```python
class YourConfigPortAdapter:
    def open(self): ...
    def send(self, data: bytes): ...
    def receive(self, timeout: float) -> bytes | None: ...
    def close(self): ...
```

Pass an implementation to `JP1(adapter)`. `send` accepts a complete MIDI/SysEx
message including `F0`/`F7`. `receive` must return one complete message or `None`
within its timeout; `receive(0)` must poll without blocking. Reassemble backend
fragments before returning them. Use `TransportError` or `OSError` for failures.
The session invokes `open` and `close`; make those methods respect your app's
ownership of shared ports. A custom adapter is responsible for its own bounded
driver calls and thread/process safety.

For a host that already provides MIDI callbacks, enqueue configuration replies
and read them from a non-audio worker. Do not call blocking `JP1` methods from an
audio callback: they can wait for device replies and rate-limit frames. Likewise,
Python subprocess routing is not a replacement for a real-time native MIDI path.
Use the codecs with the host's own scheduling facilities when timing matters.

The default backend uses multiprocessing. Standalone Windows scripts need an
`if __name__ == "__main__"` guard. Embedded Python hosts may need a custom adapter
instead of spawning the backend. Only one configuration owner should write to
the controller; the Python library does not provide a cross-process ownership
lock. A timed-out session requires an explicit new connection.

## Compatibility status

The library's encoders and session logic are checked against captures and
synthetic failures. The predecessor native tester was confirmed on the physical
unit. The Python transport and this bridge example still need dedicated device/
DAW validation. Treat `0.1.0a1` as an alpha and test your own preset, host and
routing configuration before relying on it live.
