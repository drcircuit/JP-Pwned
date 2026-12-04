import json
from pathlib import Path
import random
import unittest
from jp_pwned import (ProtocolError, decode_status, decode_preset, color_packet,
    color_packets, select_pad_bank, absolute_knob, decode_event)
from jp_pwned.protocol import pack_7bit, unpack_7bit

FIXTURES = Path(__file__).parent / "fixtures"


class ProtocolTests(unittest.TestCase):
    def test_independent_color_captures(self):
        for path in FIXTURES.glob("color-*.syx"):
            wire = path.read_bytes()
            raw = unpack_7bit(wire, 62)
            palette = [(raw[8 + i * 3] << 16) | (raw[7 + i * 3] << 8) | raw[9 + i * 3] for i in range(18)]
            self.assertEqual(color_packet(palette[:16], *palette[16:], selector=0), wire)

    def test_independent_bank_captures(self):
        original = decode_status((FIXTURES / "bank3-724.syx").read_bytes())
        for bank, name in enumerate(("bank1-39.syx", "bank2-592.syx", "bank3-724.syx")):
            self.assertEqual(select_pad_bank(original, bank), (FIXTURES / name).read_bytes())

    def test_preset_layout(self):
        p = decode_preset((FIXTURES / "preset.syx").read_bytes())
        self.assertEqual(len(p.data), 822)
        self.assertEqual(p.colors[0], 0xFF6A00)
        self.assertEqual(p.colors[16], 0x00FF00)
        self.assertEqual(p.pad_records[32][:2], bytes([9, 68]))
        self.assertEqual(p.knob_records[0][:2], bytes([0, 30]))
        self.assertFalse(p.checksum_verified)

    def test_truncated_and_corrupt_packets(self):
        for name, decoder in (("preset.syx", decode_preset), ("bank3-724.syx", decode_status)):
            wire = (FIXTURES / name).read_bytes()
            for size in range(len(wire)):
                with self.assertRaises(ProtocolError):
                    decoder(wire[:size])
            broken = bytearray(wire); broken[20] = 128
            with self.assertRaises(ProtocolError):
                decoder(broken)
        broken = bytearray((FIXTURES / "bank3-724.syx").read_bytes()); broken[10] ^= 2
        with self.assertRaises(ProtocolError):
            decode_status(broken)

    def test_all_pad_selectors_and_checksums(self):
        colors = tuple(0x100001 + i * 123 for i in range(16))
        packets = color_packets(colors, 0xFFFFFF, 0)
        self.assertEqual(len(packets), 16)
        for selector, packet in enumerate(packets):
            raw = unpack_7bit(packet, 62)
            self.assertEqual(raw[6], selector)
            self.assertEqual(sum(raw[6:]) & 255, 255)
        self.assertEqual(color_packets(colors, 0, 0, previous=colors), ())
        old = list(colors); old[7] = 0
        changed = color_packets(colors, 0, 0, previous=old)
        self.assertEqual(len(changed), 1)
        self.assertEqual(unpack_7bit(changed[0], 62)[6], 7)
        self.assertEqual(unpack_7bit(color_packets(colors, 0, 0, bulk=True)[0], 62)[6], 255)

    def test_invalid_arguments(self):
        for colors in ([], [0] * 15, [0] * 17, [-1] * 16, [0x1000000] * 16, [True] * 16):
            with self.assertRaises(ValueError):
                color_packet(colors, 0, 0)
        for selector in (-1, 16, 256, True):
            with self.assertRaises(ValueError):
                color_packet([0] * 16, 0, 0, selector=selector)

    def test_bit_packing_boundaries(self):
        rng = random.Random(42)
        for length in (0, 1, 6, 7, 8, 39, 62, 831):
            for _ in range(5):
                raw = bytes(rng.randrange(256) for _ in range(length))
                self.assertEqual(unpack_7bit(pack_7bit(raw), length), raw)
        with self.assertRaises(ProtocolError):
            unpack_7bit(bytes.fromhex("F0 00 40 F7"), 1)

    def test_knob_capture_is_bidirectional_absolute(self):
        events = json.loads((FIXTURES / "absolute-knobs.json").read_text(encoding="utf-8-sig"))["events"]
        self.assertEqual(len(events), 726)
        last = {}; rises = falls = 0
        for cc, value in events:
            if cc in last:
                rises += absolute_knob(value) > absolute_knob(last[cc])
                falls += absolute_knob(value) < absolute_knob(last[cc])
            last[cc] = value
        self.assertGreater(rises, 100); self.assertGreater(falls, 100)
        self.assertEqual(absolute_knob(0), 0); self.assertEqual(absolute_knob(127), 1)

    def test_input_events_and_opt_in_reference_labels(self):
        self.assertEqual(decode_event(bytes.fromhex("99 44 7F")).value, 127)
        self.assertEqual(decode_event(bytes.fromhex("99 44 00")).kind, "note_off")
        self.assertIsNone(decode_event(bytes.fromhex("B0 19 7F")).reference_label)
        self.assertEqual(decode_event(bytes.fromhex("B0 19 7F"), captured_preset=True).reference_label, "PREV HOLD")
        self.assertIsNone(decode_event(bytes.fromhex("B1 19 7F"), captured_preset=True).reference_label)
        self.assertEqual(decode_event(b"\xfa").kind, "start")
        self.assertEqual(decode_event(bytes.fromhex("E0 00 40")).value, 0)
        self.assertEqual(decode_event(bytes.fromhex("D0 40")).kind, "channel_pressure")
        for raw in (b"", b"\x40", b"\x90\x01", b"\xb0\x01\x80", b"\xf0\x80\xf7"):
            with self.assertRaises(ProtocolError):
                decode_event(raw)
