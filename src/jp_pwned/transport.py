"""Optional Mido/RtMidi I/O in a subprocess with bounded parent-side waits.

No MIDI backend is imported in the calling process. A timed-out transport is
closed permanently; create a new instance for an explicit reconnect.
"""
from __future__ import annotations
import math
import multiprocessing as mp
import threading
import time
from typing import Protocol

CONFIG_INPUT = "MIDIIN3 (JP-1 Pad)"
CONFIG_OUTPUT = "MIDIOUT3 (JP-1 Pad)"
PERFORMANCE_INPUT = "JP-1 Pad"


class TransportError(RuntimeError):
    pass


class TransportTimeout(TransportError):
    pass


class Transport(Protocol):
    def open(self) -> None: ...
    def send(self, data: bytes) -> None: ...
    def receive(self, timeout: float) -> bytes | None: ...
    def close(self) -> None: ...


def _worker(connection, input_name, output_name, backend_name):
    incoming = outgoing = None
    try:
        import mido
        backend = mido.Backend(backend_name)
        if input_name is not None:
            names = backend.get_input_names()
            if names.count(input_name) != 1:
                raise TransportError(f"Expected one exact input named {input_name!r}; available: {names!r}")
            incoming = backend.open_input(input_name)
        if output_name is not None:
            names = backend.get_output_names()
            if names.count(output_name) != 1:
                raise TransportError(f"Expected one exact output named {output_name!r}; available: {names!r}")
            outgoing = backend.open_output(output_name, autoreset=False)
        connection.send(("ok", None))
        while True:
            command, argument = connection.recv()
            if command == "close":
                break
            if command == "ports":
                result = {"inputs": backend.get_input_names(), "outputs": backend.get_output_names()}
            elif command == "send":
                if outgoing is None:
                    raise TransportError("No output was opened")
                outgoing.send(mido.Message.from_bytes(argument))
                result = None
            elif command == "receive":
                if incoming is None:
                    raise TransportError("No input was opened")
                deadline = time.monotonic() + argument
                result = None
                while True:
                    message = incoming.poll()
                    if message is not None:
                        result = bytes(message.bytes())
                        if len(result) > 4096:
                            raise TransportError("Oversized MIDI packet")
                        break
                    if time.monotonic() >= deadline:
                        break
                    time.sleep(0.002)
            else:
                raise TransportError("Unknown worker command")
            connection.send(("ok", result))
    except EOFError:
        pass
    except Exception as error:
        try:
            connection.send(("error", f"{type(error).__name__}: {error}"))
        except (BrokenPipeError, EOFError, OSError):
            pass
    finally:
        # Parent timeout can terminate a worker stuck in a backend close.
        try:
            try:
                if outgoing is not None:
                    outgoing.close()
            finally:
                if incoming is not None:
                    incoming.close()
        finally:
            connection.close()


class MidiTransport:
    """Isolated, optional Mido backend; exact port matching, no silent fallback.

    Use within an 'if __name__ == "__main__"' guard in scripts on Windows.
    Thread calls are serialized. Device removal or an RPC timeout ends the
    session. The helper cannot repair an OS-level MIDI/USB driver issue.
    """
    def __init__(self, input_name: str | None = CONFIG_INPUT,
                 output_name: str | None = CONFIG_OUTPUT, *,
                 timeout: float = 3.0, backend: str = "mido.backends.rtmidi",
                 _worker_target=None):
        if not math.isfinite(timeout) or not 0 < timeout <= 30:
            raise ValueError("timeout must be finite and between 0 and 30 seconds")
        self.input_name, self.output_name = input_name, output_name
        self.timeout, self.backend = timeout, backend
        self._target = _worker_target or _worker
        self._process = self._connection = None
        self._closed = False
        self._lock = threading.RLock()

    def _reply(self, timeout):
        if not self._connection.poll(timeout):
            self._terminate()
            raise TransportTimeout("MIDI worker timed out; transport closed")
        try:
            kind, value = self._connection.recv()
        except (EOFError, OSError) as error:
            self._terminate()
            raise TransportError("MIDI worker disconnected") from error
        if kind != "ok":
            self._terminate()
            raise TransportError(str(value))
        return value

    def open(self):
        with self._lock:
            if self._closed:
                raise TransportError("Transport is closed; reconnect with a new instance")
            if self._process is not None:
                return
            context = mp.get_context("spawn")
            self._connection, child = context.Pipe()
            self._process = context.Process(target=self._target,
                args=(child, self.input_name, self.output_name, self.backend), daemon=True)
            try:
                self._process.start()
                child.close()
                self._reply(self.timeout)
            except BaseException:
                child.close()
                self._terminate()
                raise

    def _request(self, command, argument=None, *, wait=None):
        with self._lock:
            if self._closed or self._process is None:
                raise TransportError("Transport is not open")
            try:
                self._connection.send((command, argument))
                return self._reply(self.timeout if wait is None else wait)
            except (BrokenPipeError, EOFError, OSError) as error:
                self._terminate()
                raise TransportError("MIDI worker disconnected") from error

    def send(self, data):
        data = bytes(data)
        if not data or len(data) > 4096:
            raise ValueError("MIDI packets must contain 1..4096 bytes")
        self._request("send", data)

    def receive(self, timeout=0.0):
        if not math.isfinite(timeout) or not 0 <= timeout <= 30:
            raise ValueError("receive timeout must be 0..30 seconds")
        return self._request("receive", timeout, wait=timeout + self.timeout)

    def list_ports(self):
        return self._request("ports")

    def _terminate(self):
        self._closed = True
        if self._process is not None and self._process.pid is not None:
            if self._process.is_alive():
                self._process.terminate()
            self._process.join(0.5)
            if self._process.is_alive():
                self._process.kill()
                self._process.join(0.5)
        if self._connection is not None:
            self._connection.close()

    def close(self):
        with self._lock:
            if self._closed:
                return
            if self._process is not None and self._process.is_alive():
                try:
                    self._connection.send(("close", None))
                except (BrokenPipeError, EOFError, OSError):
                    pass
                self._process.join(min(self.timeout, 1.0))
            self._terminate()

    def __enter__(self):
        self.open()
        return self

    def __exit__(self, *args):
        self.close()


def list_ports(*, timeout=3.0, backend="mido.backends.rtmidi"):
    """Enumerate in a helper without opening input/output ports."""
    with MidiTransport(None, None, timeout=timeout, backend=backend) as transport:
        return transport.list_ports()
