"""MIT example: explicit JP-1 -> existing DAW MIDI output route.

Without --send, runs a tiny offline routing demo and opens no ports.
"""
import argparse
from collections import Counter
from jp_pwned import MidiTransport, TransportError, decode_event


class ChannelRouter:
    def __init__(self, send):
        self.send = send
        self.notes = Counter()
        self.sustain = set()

    def forward(self, raw):
        event = decode_event(raw)
        if event.channel is None:
            return False
        self.send(raw)
        key = (event.channel - 1, event.number)
        if event.kind == 'note_on':
            self.notes[key] += 1
        elif event.kind == 'note_off':
            if self.notes[key] > 1:
                self.notes[key] -= 1
            else:
                self.notes.pop(key, None)
        elif event.kind == 'cc' and event.number == 64:
            if event.value >= 64:
                self.sustain.add(event.channel - 1)
            else:
                self.sustain.discard(event.channel - 1)
        return True

    def cleanup(self):
        # Individual note-offs, not all-notes-off on unrelated channels.
        for (channel, note), count in tuple(self.notes.items()):
            for _ in range(count):
                self.send(bytes((0x80 | channel, note, 0)))
        for channel in sorted(self.sustain):
            self.send(bytes((0xB0 | channel, 64, 0)))
        self.notes.clear()
        self.sustain.clear()


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--send', action='store_true')
    parser.add_argument('--input', default='JP-1 Pad')
    parser.add_argument('--output', help='Exact existing DAW/virtual MIDI output name')
    args = parser.parse_args(argv)
    if not args.send:
        print('DRY RUN: sample events only; no MIDI ports opened.')
        router = ChannelRouter(lambda raw: print('forward:', raw.hex(' ')))
        for raw in (bytes((0x99, 36, 100)), bytes((0xB0, 30, 64)), bytes((0xF8,))):
            router.forward(raw)
        router.cleanup()
        return 0
    if not args.output:
        parser.error('--send requires an explicit --output port')
    try:
        with MidiTransport(args.input, args.output) as midi:
            router = ChannelRouter(midi.send)
            try:
                print('Routing channel messages; Ctrl+C to stop.')
                while True:
                    raw = midi.receive(.05)
                    if raw is not None:
                        router.forward(raw)
            except KeyboardInterrupt:
                pass
            finally:
                try:
                    router.cleanup()
                except TransportError:
                    print('Output unavailable; release notes in the DAW if needed.')
    except TransportError as error:
        print(f'Route stopped: {error}')
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
