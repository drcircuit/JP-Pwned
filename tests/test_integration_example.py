import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location('daw_bridge', Path(__file__).parents[1] / 'examples/daw_bridge.py')
bridge = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bridge)


class IntegrationExampleTests(unittest.TestCase):
    def test_configuration_and_clock_are_not_forwarded(self):
        sent = []; router = bridge.ChannelRouter(sent.append)
        for packet in (b'\xf0\x01\xf7', b'\xf8', b'\xfa'):
            self.assertFalse(router.forward(packet))
        self.assertEqual(sent, [])

    def test_cleanup_tracks_note_layers_channels_and_sustain(self):
        sent = []; router = bridge.ChannelRouter(sent.append)
        for packet in (b'\x90\x3c\x64', b'\x90\x3c\x50', b'\x91\x3c\x64',
                       b'\x90\x3c\x00', b'\xb1\x40\x7f'):
            router.forward(packet)
        sent.clear(); router.cleanup()
        self.assertEqual(sent, [b'\x80\x3c\x00', b'\x81\x3c\x00', b'\xb1\x40\x00'])
        sent.clear(); router.cleanup(); self.assertEqual(sent, [])


if __name__ == '__main__': unittest.main()
