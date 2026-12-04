import time
import unittest
from jp_pwned import MidiTransport, TransportError, TransportTimeout


def fake_worker(conn, incoming, outgoing, backend):
    """Separate process, deliberately no MIDI import or API calls."""
    if backend == 'startup_error':
        conn.send(('error', 'synthetic startup error')); return
    conn.send(('ok', None))
    while True:
        command, value = conn.recv()
        if command == 'close': return
        if backend == 'hang': time.sleep(60)
        if backend == 'die': conn.close(); return
        result = b'\xb0\x22\x7f' if command == 'receive' else None
        if command == 'ports': result = {'inputs': ['fake'], 'outputs': ['fake']}
        conn.send(('ok', result))


class TransportTests(unittest.TestCase):
    def make(self, backend='ok'):
        t = MidiTransport(timeout=3, backend=backend, _worker_target=fake_worker)
        self.addCleanup(t.close)
        return t

    def test_rpc_and_normal_shutdown(self):
        t = self.make()
        with t:
            t.send(b'\x90\x3c\x7f')
            self.assertEqual(t.receive(0), b'\xb0\x22\x7f')
            self.assertEqual(t.list_ports()['inputs'], ['fake'])
        self.assertFalse(t._process.is_alive())
        with self.assertRaises(TransportError): t.open()

    def test_startup_failure(self):
        t = self.make('startup_error')
        with self.assertRaisesRegex(TransportError, 'synthetic'): t.open()
        self.assertFalse(t._process.is_alive())

    def test_hung_worker_terminated(self):
        t = self.make('hang'); t.open(); t.timeout = .05
        started = time.monotonic()
        with self.assertRaises(TransportTimeout): t.send(b'\xf8')
        self.assertLess(time.monotonic() - started, 3)
        self.assertFalse(t._process.is_alive())
        with self.assertRaises(TransportError): t.receive(0)

    def test_worker_exit(self):
        t = self.make('die'); t.open()
        with self.assertRaises(TransportError): t.send(b'\xf8')
        self.assertFalse(t._process.is_alive())

    def test_validation_before_worker(self):
        t = self.make()
        for data in (b'', b'\x01' * 4097):
            with self.assertRaises(ValueError): t.send(data)
        for timeout in (-1, float('nan'), 31):
            with self.assertRaises(ValueError): t.receive(timeout)
        with self.assertRaises(TransportError): t.send(b'\xf8')
        self.assertIsNone(t._process)


if __name__ == '__main__': unittest.main()
