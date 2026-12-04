"""Small, opt-in hardware commands. --help and dry runs never load Mido."""
import argparse
import colorsys
import json
import math
import time
from . import __version__, JP1, MidiTransport, TransportError, decode_event, list_ports
from .protocol import color_packet
from .transport import CONFIG_INPUT, CONFIG_OUTPUT, PERFORMANCE_INPUT


def _duration(text):
    value = float(text)
    if not math.isfinite(value) or not 0 < value <= 3600:
        raise argparse.ArgumentTypeError("duration must be between 0 and 3600 seconds")
    return value


def _color(text):
    try:
        value = int(text.removeprefix("#"), 16)
        if not 0 <= value <= 0xFFFFFF:
            raise ValueError()
        return value
    except ValueError as error:
        raise argparse.ArgumentTypeError("color must be an RGB hex value, e.g. FF00FF") from error


def parser():
    p = argparse.ArgumentParser(prog="jp-pwned", description="JamJum JP-1 protocol and RGB tools")
    p.add_argument("--version", action="version", version=__version__)
    sub = p.add_subparsers(dest="command", required=True)
    sub.add_parser("ports", help="list MIDI ports in an isolated helper")
    monitor = sub.add_parser("monitor", help="input-only event capture; no output port")
    monitor.add_argument("--input", default=PERFORMANCE_INPUT)
    monitor.add_argument("--seconds", type=_duration, default=30)
    monitor.add_argument("--captured-preset-labels", action="store_true")
    status = sub.add_parser("status", help="read bank/preset state; does not change colors")
    for item in (status,):
        item.add_argument("--input", default=CONFIG_INPUT)
        item.add_argument("--output", default=CONFIG_OUTPUT)
    for command in ("color", "rainbow"):
        item = sub.add_parser(command, help="dry run unless --send; restores on normal exit")
        if command == "color":
            item.add_argument("rgb", type=_color)
        item.add_argument("--send", action="store_true", help="open MIDI and change live pad colors")
        item.add_argument("--bank", type=int, choices=(1, 2, 3), help="one-based bank; default: active")
        item.add_argument("--seconds", type=_duration, default=5)
        item.add_argument("--bulk", action="store_true", help="trial FF selector instead of individual pads")
        item.add_argument("--input", default=CONFIG_INPUT)
        item.add_argument("--output", default=CONFIG_OUTPUT)
    return p


def main(argv=None):
    args = parser().parse_args(argv)
    try:
        if args.command in ("color", "rainbow") and not args.send:
            print("DRY RUN: no ports opened. Add --send to change live colors; original colors are restored on normal exit.")
            if args.command == "color":
                print("Example packet with placeholder indicator colors (do not send directly):")
                print(color_packet([args.rgb] * 16, 0, 0, selector=255 if args.bulk else 0).hex(" ").upper())
            return 0
        if args.command == "ports":
            print(json.dumps(list_ports(), indent=2))
        elif args.command == "monitor":
            with MidiTransport(args.input, None) as midi:
                deadline = time.monotonic() + args.seconds
                while time.monotonic() < deadline:
                    data = midi.receive(min(0.1, max(0, deadline - time.monotonic())))
                    if data:
                        event = decode_event(data, captured_preset=args.captured_preset_labels)
                        print(json.dumps({"time": time.time(), "kind": event.kind, "channel": event.channel,
                            "number": event.number, "value": event.value, "reference": event.reference_label,
                            "hex": data.hex(" ").upper()}), flush=True)
        else:
            transport = MidiTransport(args.input, args.output)
            with JP1(transport, bulk=getattr(args, "bulk", False)) as jp:
                if args.command == "status":
                    state = jp.status()
                    print(json.dumps({"pad_bank": state.pad_bank + 1, "knob_bank": state.knob_bank + 1,
                                      "preset_checksum_verified": jp.original.checksum_verified}, indent=2))
                else:
                    bank = args.bank - 1 if args.bank is not None else None
                    deadline = time.monotonic() + args.seconds
                    if args.command == "color":
                        jp.set_colors([args.rgb] * 16, bank=bank)
                        time.sleep(max(0, deadline - time.monotonic()))
                    else:
                        while time.monotonic() < deadline:
                            colors = []
                            for i in range(16):
                                rgb = colorsys.hsv_to_rgb((time.monotonic() * 0.15 + i / 16) % 1, 1, 0.7)
                                r, g, b = (round(v * 255) for v in rgb)
                                colors.append((r << 16) | (g << 8) | b)
                            jp.set_colors(colors, bank=bank)
                    print(f"Submitted {jp.rgb_packets} RGB packets before restoration; driver submission is not LED confirmation.")
        return 0
    except KeyboardInterrupt:
        return 130
    except (TransportError, OSError, ValueError) as error:
        print(f"jp-pwned: {error}", file=__import__("sys").stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
