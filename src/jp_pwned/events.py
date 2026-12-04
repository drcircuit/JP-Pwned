"""MIDI input decoding; human-facing channels use 1..16."""
from dataclasses import dataclass
from .protocol import ProtocolError

CAPTURED_TRANSPORT = {19: "PREV", 20: "BT", 21: "NEXT", 22: "PLAY", 23: "STOP",
                      24: "RECORD", 25: "PREV HOLD", 27: "PLAY HOLD"}


@dataclass(frozen=True)
class Event:
    kind: str
    channel: int | None
    number: int | None
    value: int | None
    raw: bytes
    reference_label: str | None = None


def decode_event(raw: bytes, *, captured_preset: bool = False) -> Event:
    raw = bytes(raw)
    if not raw or raw[0] < 128:
        raise ProtocolError("missing MIDI status byte")
    status, kind = raw[0], raw[0] & 0xF0
    if status == 0xF0:
        if len(raw) < 2 or raw[-1] != 0xF7 or any(v > 127 for v in raw[1:-1]):
            raise ProtocolError("invalid SysEx")
        return Event("sysex", None, None, None, raw)
    count = (2 if kind in (0xC0, 0xD0) else 3) if status < 0xF0 else {0xF1: 2, 0xF2: 3, 0xF3: 2}.get(status, 1)
    if len(raw) != count or any(v > 127 for v in raw[1:]):
        raise ProtocolError("invalid MIDI message length/data")
    if status >= 0xF0:
        return Event({0xF8: "clock", 0xFA: "start", 0xFB: "continue", 0xFC: "stop",
                      0xFE: "active_sensing", 0xFF: "reset"}.get(status, "system"), None, None, None, raw)
    channel = (status & 15) + 1
    number = raw[1]
    value = raw[2] if count == 3 else raw[1]
    name = {0x80: "note_off", 0x90: "note_on", 0xA0: "poly_pressure", 0xB0: "cc",
            0xC0: "program", 0xD0: "channel_pressure", 0xE0: "pitch_bend"}[kind]
    if kind == 0x90 and value == 0:
        name = "note_off"
    if kind == 0xE0:
        value = ((raw[2] << 7) | raw[1]) - 8192
        number = None
    elif kind in (0xC0, 0xD0):
        number = None
    label = CAPTURED_TRANSPORT.get(raw[1]) if captured_preset and kind == 0xB0 and channel == 1 else None
    return Event(name, channel, number, value, raw, label)
