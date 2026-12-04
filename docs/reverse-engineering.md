# JP-Pwned: giving the JamJum JP-1 application-controlled RGB feedback

By **JP-Pwned contributors**

We wanted a pad controller to reflect a live arranger's state: available song
sections, the section currently playing, and the section queued next. The
JamJum JP-1 already had colorful pads. The missing piece was making those colors
respond to our application.

That grew into JP-Pwned: a standalone Windows tester, a Python library and an
evidence-backed description of the messages we use. The rainbow spectrum was
the fun integration test. The useful result is an interface other projects can
use without inheriting the whole arranger.

## Start with prior work, then test the actual unit

[Kira's JP-1 investigation](https://kirajav.dev/en/projects/jamjum-jp1/) was our
starting point. Finding existing community work let us spend our time on the
controller in front of us: its current preset, port behavior, lighting updates
and failure handling. This is a continuation of that exploration, not a claim
to have discovered an untouched protocol.

We used the manufacturer's KuSuite 5.2 editor as a reference. The useful method
was deliberately small changes: save a baseline, change a color, record the
message, change one more color, compare. We also compared the device's preset
reply with an exported configuration. The 822 decoded configuration bytes
matched. That gave us a stronger anchor than merely finding plausible-looking
RGB triples in a large packet.

The source release contains small captures and our implementation. It does not
redistribute KuSuite, its disassembly, firmware or the manufacturer's manual.

## Performance input and configuration are separate conversations

Our Windows device exposed a primary `JP-1 Pad` input, a secondary performance
mirror and a configuration pair named `MIDIIN3 (JP-1 Pad)` / `MIDIOUT3 (JP-1 Pad)`.
Listening on the performance port tells you which pad was hit. Changing pad
colors uses the configuration conversation.

Keeping those roles separate mattered. Combining mirrored inputs can turn one
physical gesture into two application events. Sending to the wrong output can
look like a protocol failure. The implementation therefore resolves exact
names and fails explicitly if it cannot find a unique match.

## The packet was a bitstream, not a row of RGB values

The observed configuration messages pack eight-bit raw data into seven-bit
SysEx data as one continuous LSB-first bitstream. Once that was decoded, the
color frame became straightforward: a command header, a selector, sixteen pad
colors, two indicator colors and a complement checksum. Colors are GRB on the
wire, although the public Python API accepts ordinary `0xRRGGBB` values.

One detail caused a useful early failure. Selector zero means Pad 1, not “all
pads.” Supplying a full palette with that selector does not make the selector
irrelevant. Our default now sends addressed updates for the changed pads.
KuSuite also contains an `FF` bulk path, which we expose as an opt-in trial.

The successful later tester session used individual-pad mode. That establishes
a working default; it does not by itself prove every alternative selector or
firmware behaves identically. The [protocol notes](protocol.md) keep that
distinction visible.

## Ask the knobs what they send

We initially treated the knobs as if they might use relative increments. That
made them feel like binary switches. A recorded sweep was more useful than
another guess: 726 CC events included both increasing and decreasing values,
with endpoints at 0 and 127. For the captured preset, the knob position is
simply `value / 127`.

We also tested the top-panel controls rather than assuming every button emits
a distinct message. FULL LEVEL made the tested hits velocity 127. With 16 LEVEL,
the physical pads emitted the same note at a ladder of velocities from 8 to
127. That contradicted our brief suspicion that “16” meant quantization.

SHIFT did not change the tested transport messages. The manual's legends
explain local pad-setting combinations. Long presses on PREV and PLAY produced
different CCs in their dedicated tests. These findings belong to the tested
preset, so the Python decoder only attaches reference transport labels when
explicitly requested.

## Build observability into the tester

The tester separates input connection, signal generation and pad output. You
can inspect incoming messages and watch a synthetic spectrum without sending
RGB frames. Solid colors test the output path; lower-knob columns test amplitude
mapping; the spectrum adds audio analysis; the all-bank sweep exercises bank
changes.

That separation also taught us a UI lesson. In one test the on-screen spectrum
moved but no lights changed. We asked whether START PAD OUTPUT had switched to
its active state. It had not. Output was still disabled. That report was not
evidence of a newly broken checksum or bulk selector. The user's next test
confirmed that everything worked once output was enabled.

Clear output state, a submission counter and raw event logging are part of the
debugging interface. A driver-completion count remains a submission count; it
does not imply an LED acknowledgement that the protocol has not supplied.

## Treat the driver boundary as a failure boundary

An earlier reconnect coincided with input/focus trouble in Chromium-based apps.
Other programs stayed usable; restarting the affected apps recovered them. We
do not know the cause, and cannot honestly describe it as a fixed firmware bug.

We can make our own failure handling more explicit. The native tester uses an
isolated worker, watchdog, shared state invalidation and a Windows job object.
The Python library puts Mido/RtMidi calls in a spawned process with bounded
response waits. Both require an explicit reconnect after failure. Neither
claims to cure an OS-level USB problem.

During healthy operation, color sessions retain the original configuration,
confirm bank changes, limit updates and attempt restoration on normal stop.
After unplugging, there may be no device left to restore. Reporting that limit
is more useful than silently promising that temporary colors can never stick.

## A small library, with reproducible evidence

The Python codec has no MIDI dependency. Tests reconstruct captured packets
byte for byte, reject malformed status messages and replay the knob recording.
Synthetic transports exercise bank confirmation, coalescing and restoration;
synthetic child processes exercise startup failure, disconnect and timeout.
Those tests open no hardware ports.

The library adds optional hardware access through Mido/RtMidi and a CLI with
dry-run color commands. Its Python distribution is MIT-licensed. The standalone
JUCE tester is AGPL-3.0-only. The Python port still needs its own physical-device
validation; the confirmed hardware result belongs to the preceding C++ tester.

For the live arranger, colors can now express performance state. For other
projects, the same interface could display a sequencer position, activity meter
or status grid. Start with the fixtures and solid colors, then make the pads
mean something useful in your application.
