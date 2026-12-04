# JP-Pwned: turning a MIDI pad controller into a rainbow display

*What started as a live-performance feature became a controller tester, a bit
of protocol archaeology, and a Python library.*

By **JP-Pwned contributors**

> Editorial draft: add your photographs at the markers below and replace the
> release-link markers after publishing. The Python package is prepared locally,
> not yet on PyPI. Keep the hardware-validation distinction when editing.

I was building a live arranger for musicians. The idea was to conduct a backing
band while playing: choose a verse, request a fill, repeat a chorus, or let a
song follow its default structure. A controller with colored pads seemed like
a natural companion. Its colors could show what was available, what was playing
and what would happen next.

I already owned a JamJum JP-1. It had sixteen illuminated pads, eight knobs and
several banks. What I wanted was simple to describe: let the app drive the
lights. Making that happen took a little more work.

**[PHOTO 1: Your JP-1 beside the live arranger. Caption: The original goal was
clear performance feedback without reaching for the mouse.]**

## Someone had already opened the door

The best early discovery was [Kira's writeup about the JP-1](https://kirajav.dev/en/projects/jamjum-jp1/).
There was already community research to learn from. We used it as a starting
point for experiments on my unit, rather than assuming we had to discover
everything ourselves.

I also found the manufacturer's KuSuite editor. That gave us a reference:
change a setting in a program known to support the controller, then inspect
what happened. We saved a baseline and made small, deliberate changes. Red.
Green. Blue. A different pad bank. The smaller the change, the easier it was to
see which bytes mattered.

This became a collaboration between physical observations and code. I pressed
buttons, turned knobs and reported what the LEDs actually did. The software
captured messages and compared them. A plausible packet was only a hypothesis
until the device responded.

**[PHOTO 2: KuSuite and a short MIDI capture, with personal paths cropped out.
Caption: Change one thing, capture the result, compare with the baseline.]**

## The controller had more than one conversation going on

On this Windows setup, the controller exposed several MIDI ports. The main
performance input delivered notes and control changes. A separate configuration
pair carried the editor conversation. Another input mirrored performance data.

That distinction mattered immediately. Reading pad hits is not the same job as
changing pad colors. Listening to both a primary input and its mirror can also
make one press appear twice. We started resolving the intended ports explicitly
instead of treating every port with “JP-1” in its name as interchangeable.

The color messages were MIDI SysEx, but the raw configuration bytes were packed
into seven-bit chunks. MIDI needs that packing; ordinary RGB bytes can use all
eight bits. Once we unpacked the continuous bitstream, the frame had a sensible
shape: a header, a selector, the pad colors, two indicator colors and a checksum.

Even the color order had a small twist: green, red, blue on the wire. The library
hides that detail so application code can use familiar RGB values.

## Why only Pad 1 changed

One early version could send colors, but only the first pad changed. We were
sending a full palette, so it was tempting to assume that the palette alone
described the operation.

It did not. The message also had a selector. Zero selected Pad 1.

The working default now sends addressed updates for the individual pads that
changed. We also found a bulk-color path in KuSuite and exposed it as an
experimental option, but kept the demonstrated path as the default. A working
test of one path should not magically certify every other path.

When the first deliberate magenta and orange changes appeared on the hardware,
the project stopped being an abstract packet exercise. We could make the device
reflect something happening in our own software.

**[PHOTO 3: A controlled solid-color test, preferably magenta/orange.
Caption: A physical result is stronger evidence than a successful send call.]**

## The knobs fooled us too

The knobs initially behaved badly in our visualization. Turning them could look
like flipping a switch. We had tried interpreting their MIDI values as relative
movement: this value means up, that value means down.

A systematic capture settled the question. We recorded full sweeps in both
directions. The values climbed and fell through a range from 0 to 127. For this
preset, they were absolute positions. The correct gauge mapping was the most
ordinary one possible: divide the incoming value by 127.

The capture included 726 control-change events. That became a test fixture, so
the next change to the decoder could not quietly reintroduce the same mistake.

We tried the less obvious buttons as well. FULL LEVEL made the tested hits
arrive at velocity 127. At one point I wondered whether 16 LEVEL might mean
sixteenth-note quantization. Pressing the pads answered that: they all played
the same note, with a staircase of velocities from 8 up to 127. It was a velocity
feature in the tested mode.

SHIFT and the printed pad legends also deserved more care than guessing from
the panel. Some functions change local controller behavior rather than emitting
an extra MIDI message. Long presses on PREV and PLAY gave us separate CCs in the
hold tests. We documented what we saw without assuming every preset uses the
same assignments.

## A tester was more useful than another one-off script

By then we had several questions to answer repeatedly: was input connected, was
the knob interpretation right, was the active bank known, and were color
messages being submitted?

So the side project became a desktop tester. It shows a pad grid, knob gauges,
incoming events and a control guide. Solid colors exercise the simplest output
path. Four lower knobs can paint four pad columns from empty to full, like four
frequency-band meters. An RGB sweep steps through pads and banks.

Then we added the fun part: a rainbow spectrum.

The tester can generate a demo signal or analyze the default Windows audio
output using loopback capture. Play a song in Spotify, enable listening, and
the spectrum can drive the four columns of pads. There is no Spotify API
integration; other sound on that Windows output is part of the signal too.
It visualizes audio rather than changing the equalization or playback.

**[PHOTO 4: The tester and physical pads displaying the rainbow spectrum.
Caption: Four columns of hardware light, driven by the Windows output signal.]**

## One of our bugs was an off switch

At one point I reported that the on-screen spectrum moved but the hardware
lights did not. Input worked. The knob gauges worked. The spectrum worked.

The useful question turned out to be whether the output button had changed
state. It had not. Pad output was still disabled.

Once I enabled it, everything worked. That was a reminder to make operational
state visible before inventing a new protocol explanation. The tester now makes
the distinction explicit: connecting input does not enable lights. It also
shows output activity. Even there, a completed driver submission is not the
same as an acknowledgement from an LED.

## Disconnects deserve their own design

Not every observation was as satisfying. During an earlier reconnect, Chrome
and the chat application developed focus/input problems while other Windows
applications remained usable. Restarting the affected applications recovered
them. We do not know why it happened.

We could still improve our side of the boundary. The native tester moves device
work into a supervised process. If the worker disappears or stops responding,
the app invalidates its device state and requires an explicit reconnect. It
does not blindly keep sending based on the last bank it remembers.

Normal sessions save the original colors and try to restore touched banks when
stopping. Unplugging or killing a process can prevent restoration, so temporary
colors may remain until the device is reconfigured. We have not established
every persistence behavior across power cycles.

These measures make our application easier to reason about. They are not proof
that an unexplained Windows or USB issue has been fixed.

## Making the work useful outside our app

We called the extracted project **JP-Pwned**. The name is playful; the project
is about interoperating with a controller we own. It does not exploit a device
or modify its firmware.

The release has two parts. The Windows tester source uses JUCE and is
AGPL-3.0-only. The small Python library is independent of JUCE and MIT-licensed.
The pure packet codec has no MIDI dependencies. Optional Mido/RtMidi support
adds device access through an isolated helper process.

An application can request a palette with a short context-managed session:

```python
import time
from jp_pwned import JP1

def main():
    with JP1() as controller:
        controller.set_colors([0xFF00FF] * 16, bank=0)
        time.sleep(3)

if __name__ == "__main__":
    main()
```

The main guard matters for the Python helper on Windows. The context manager
handles the session and attempts restoration on normal exit. The command-line
tool also supports a dry run before any color message is sent.

We kept captured messages as golden test vectors and added simulated failures.
Those checks verify the Python implementation without opening hardware ports.
The successful physical result belongs to the preceding C++ tester; the new
Python transport still needs its own device test. The release notes state that
plainly.

**[RELEASE LINKS: Add the public GitHub repository and PyPI project after they
exist. Until then, describe the package as an upcoming alpha and link the source
installation instructions.]**

The rainbow display was a good excuse to explore. What I wanted from the start
was a controller that could tell me something useful while I played. Now the
pads can express our application's state, and the protocol work can be reused
by someone building a very different instrument, sequencer or visualizer.
