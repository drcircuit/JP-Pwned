import unittest
from pathlib import Path
from unittest.mock import patch
from jp_pwned import JP1, TransportError, TransportTimeout
from jp_pwned.protocol import (HELLO, GOODBYE, STATUS_QUERY, PRESET_QUERY,
    decode_status, decode_preset, unpack_7bit)
from jp_pwned.session import RestorationError

FIXTURES = Path(__file__).parent / 'fixtures'


class Device:
    """Synthetic peer: no MIDI modules, ports or device APIs."""
    def __init__(self):
        self.state = (FIXTURES / 'bank3-724.syx').read_bytes()
        self.preset = (FIXTURES / 'preset.syx').read_bytes()
        self.colors = list(decode_preset(self.preset).colors)
        self.queue, self.sent = [], []
        self.opened = self.closed = self.fail = self.ignore_bank = self.silent = False

    def open(self): self.opened = True
    def close(self): self.closed = True
    def receive(self, timeout): return self.queue.pop(0) if self.queue else None
    def send(self, data):
        if self.fail: raise TransportError('synthetic disconnect')
        self.sent.append(data)
        if self.silent: return
        if data == PRESET_QUERY: self.queue.append(self.preset)
        elif data == STATUS_QUERY: self.queue.append(self.state)
        elif len(data) == 47:
            decode_status(data)
            if not self.ignore_bank: self.state = data
        elif len(data) == 73:
            raw = unpack_7bit(data, 62)
            bank = decode_status(self.state).pad_bank
            for pad in (range(16) if raw[6] == 255 else (raw[6],)):
                g, r, b = raw[7 + pad * 3:10 + pad * 3]
                self.colors[bank * 16 + pad] = (r << 16) | (g << 8) | b


class SessionTests(unittest.TestCase):
    def setUp(self):
        self.sleep = patch('jp_pwned.session.time.sleep', return_value=None)
        self.sleep.start()
        self.addCleanup(self.sleep.stop)

    def test_constructor_is_inert(self):
        d = Device(); jp = JP1(d)
        self.assertFalse(d.opened); self.assertEqual(d.sent, [])
        with self.assertRaises(TransportError): jp.status()
        jp.close(); self.assertTrue(d.closed)
        with self.assertRaises(TransportError): jp.__enter__()

    def test_hidden_banks_and_original_selection_restored(self):
        d = Device(); original = d.colors[:]
        with JP1(d) as jp:
            jp.set_colors([0xFF00FF] * 16, bank=0)
            jp.set_colors([0x00FF00] * 16, bank=1)
            self.assertEqual(d.colors[:32], [0xFF00FF] * 16 + [0x00FF00] * 16)
        self.assertEqual(d.colors, original)
        self.assertEqual(decode_status(d.state).pad_bank, 2)
        self.assertEqual(d.sent[0], HELLO); self.assertEqual(d.sent[-1], GOODBYE)
        self.assertTrue(d.closed)

    def test_changed_pad_coalescing_and_preservation(self):
        d = Device(); original = d.colors[:]
        with JP1(d, restore=False) as jp:
            jp.set_pad(7, 0x102030, bank=0)
            self.assertEqual(jp.rgb_packets, 16)
            jp.set_pad(7, 0x102030, bank=0)
            self.assertEqual(jp.rgb_packets, 16)
            jp.set_pad(8, 0x405060, bank=0)
            self.assertEqual(jp.rgb_packets, 17)
        original[7] = 0x102030; original[8] = 0x405060
        self.assertEqual(d.colors, original)

    def test_bulk_is_explicit(self):
        d = Device()
        with JP1(d, bulk=True, restore=False) as jp:
            jp.set_colors([1] * 16)
            self.assertEqual(jp.rgb_packets, 1)
        self.assertEqual(d.colors[32:], [1] * 16)

    def test_invalid_input_does_not_touch_transport(self):
        d = Device()
        with JP1(d) as jp:
            count = len(d.sent)
            for colors, bank in (([0] * 15, 0), ([0] * 16, 3), ([-1] * 16, 0)):
                with self.assertRaises(ValueError): jp.set_colors(colors, bank=bank)
            self.assertEqual(count, len(d.sent))

    def test_no_color_before_bank_confirmation(self):
        d = Device(); d.ignore_bank = True
        with self.assertRaises(TransportTimeout):
            with JP1(d, timeout=.01) as jp: jp.set_colors([0] * 16, bank=0)
        self.assertFalse(any(len(x) == 73 for x in d.sent)); self.assertTrue(d.closed)

    def test_disconnect_latches_and_skips_further_writes(self):
        d = Device(); jp = JP1(d).__enter__()
        jp.set_colors([0] * 16)
        d.fail = True
        with self.assertRaises(TransportError): jp.status()
        count = len(d.sent)
        with self.assertRaises(TransportError): jp.set_colors([1] * 16)
        jp.close(); self.assertEqual(count, len(d.sent)); self.assertTrue(d.closed)

    def test_query_timeout_cleans_up(self):
        d = Device(); d.silent = True
        with self.assertRaises(TransportTimeout): JP1(d).__enter__()
        self.assertTrue(d.closed)

    def test_restore_failure_reported(self):
        d = Device(); jp = JP1(d).__enter__(); jp.set_colors([0] * 16)
        d.fail = True
        with self.assertRaises(RestorationError): jp.close()
        self.assertTrue(d.closed)

    def test_body_error_not_masked_by_restore_error(self):
        d = Device()
        with self.assertWarns(RuntimeWarning), self.assertRaisesRegex(ValueError, 'body'):
            with JP1(d) as jp:
                jp.set_colors([0] * 16); d.fail = True
                raise ValueError('body')


if __name__ == '__main__': unittest.main()
