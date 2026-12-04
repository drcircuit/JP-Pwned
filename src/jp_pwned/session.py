"""Bounded configuration transactions with best-effort color restoration."""
from __future__ import annotations
import math
import threading
import time
import warnings
from .protocol import (HELLO, GOODBYE, STATUS_QUERY, PRESET_QUERY, ProtocolError,
                       decode_status, decode_preset, select_pad_bank, palette,
                       color_packets, integer)
from .transport import MidiTransport, TransportError, TransportTimeout


class RestorationError(TransportError):
    """A normal close could not restore the original color/bank state."""


class JP1:
    """One configuration session, used as a context manager.

    Construction is inert; entering sends the editor handshake and reads the
    preset and status. set_colors() changes live colors, never flash-saves.
    Banks are zero-based. Keep other editors/output clients disconnected.
    """
    def __init__(self, transport=None, *, timeout=1.0, restore=True, bulk=False):
        if not math.isfinite(timeout) or not 0 < timeout <= 10:
            raise ValueError("timeout must be finite and between 0 and 10 seconds")
        self.transport = transport if transport is not None else MidiTransport()
        self.timeout, self.restore, self.bulk = timeout, restore, bulk
        self.original = self.initial_status = None
        self._opened = self._closed = self._failed = False
        self._touched = set()
        self._last = {}
        self._last_frame = -math.inf
        self._lock = threading.RLock()
        self.rgb_packets = 0  # submitted successfully; not an LED acknowledgement

    def _ready(self):
        if not self._opened or self._closed or self._failed:
            raise TransportError("Session is not healthy/open; create a new session")

    def _exchange(self, request, decoder):
        try:
            # Drain only a bounded number of stale replies before issuing a query.
            for _ in range(128):
                if self.transport.receive(0) is None:
                    break
            else:
                raise TransportError("Configuration input is flooded")
            self.transport.send(request)
            deadline = time.monotonic() + self.timeout
            while time.monotonic() < deadline:
                data = self.transport.receive(max(0, deadline - time.monotonic()))
                if data is None:
                    break
                try:
                    return decoder(data)
                except ProtocolError:
                    continue
            raise TransportTimeout("No valid JP-1 reply before the deadline")
        except (TransportError, OSError):
            self._failed = True
            raise

    def __enter__(self):
        with self._lock:
            if self._opened or self._closed:
                raise TransportError("Session objects cannot be reopened")
            try:
                self.transport.open()
                self._opened = True
                self.transport.send(HELLO)
                self.original = self._exchange(PRESET_QUERY, decode_preset)
                self.initial_status = self._exchange(STATUS_QUERY, decode_status)
                return self
            except BaseException:
                self._failed = self._closed = True
                self.transport.close()
                raise

    def status(self):
        with self._lock:
            self._ready()
            return self._exchange(STATUS_QUERY, decode_status)

    def _select(self, state, bank):
        if state.pad_bank == bank:
            return state
        try:
            self.transport.send(select_pad_bank(state, bank))
            deadline = time.monotonic() + self.timeout
            while time.monotonic() < deadline:
                state = self._exchange(STATUS_QUERY, decode_status)
                if state.pad_bank == bank:
                    return state
                time.sleep(0.02)
            raise TransportTimeout("Pad bank change was not confirmed")
        except (TransportError, OSError):
            self._failed = True
            raise

    def _write(self, state, colors, previous=None):
        packets = color_packets(colors, self.original.knob_colors[state.knob_bank],
                                self.original.bank_colors[state.pad_bank],
                                previous=previous, bulk=self.bulk)
        for packet in packets:
            # Mark before sending: an exception may occur after the driver accepted it.
            self._touched.add(state.pad_bank)
            self.transport.send(packet)
            self.rgb_packets += 1

    def set_colors(self, colors, *, bank=None):
        """Apply 16 RGB integers to a fresh/confirmed bank, at most 10 frames/s."""
        colors = palette(colors)
        if bank is not None:
            integer(bank, 0, 2, "bank")
        with self._lock:
            self._ready()
            time.sleep(max(0.0, 0.1 - (time.monotonic() - self._last_frame)))
            try:
                state = self.status()
                if bank is not None:
                    state = self._select(state, bank)
                # Force when knob-bank indicator changes, even if pad colors do not.
                old = self._last.get(state.pad_bank)
                previous = old[1] if old is not None and old[0] == state.knob_bank else None
                self._write(state, colors, previous)
                self._last[state.pad_bank] = (state.knob_bank, colors)
                self._last_frame = time.monotonic()
            except (TransportError, OSError):
                self._failed = True
                raise

    def set_pad(self, pad, color, *, bank=None):
        """Change one pad while retaining the session's other known colors."""
        integer(pad, 0, 15, "pad")
        integer(color, 0, 0xFFFFFF, "RGB color")
        if bank is not None:
            integer(bank, 0, 2, "bank")
        with self._lock:
            self._ready()
            if bank is None:
                bank = self.status().pad_bank
            old = self._last.get(bank)
            colors = list(old[1] if old else self.original.colors[bank * 16:bank * 16 + 16])
            colors[pad] = color
            self.set_colors(colors, bank=bank)

    def close(self):
        with self._lock:
            if self._closed:
                return
            error = None
            try:
                if self._opened and not self._failed:
                    if self.restore and self.original is not None and self._touched:
                        for bank in sorted(self._touched):
                            state = self._select(self.status(), bank)
                            self._write(state, self.original.colors[bank * 16:bank * 16 + 16])
                        self._select(self.status(), self.initial_status.pad_bank)
                    self.transport.send(GOODBYE)
            except (TransportError, OSError) as cause:
                error = RestorationError(f"Could not finish/restore the JP-1 session: {cause}")
            finally:
                self._closed = True
                self.transport.close()
            if error is not None:
                raise error

    def __exit__(self, exc_type, exc, tb):
        try:
            self.close()
        except RestorationError as error:
            if exc is None:
                raise
            warnings.warn(str(error), RuntimeWarning, stacklevel=2)
