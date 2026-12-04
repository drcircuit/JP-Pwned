"""Pure codecs. No ports, threads or optional dependencies are opened on import."""
from __future__ import annotations

from dataclasses import dataclass
from typing import Iterable


class ProtocolError(ValueError):
    """An invalid or unsupported wire packet."""


HELLO = bytes.fromhex("F0 78 32 45 00 00 00 40 7F F7")
GOODBYE = bytes.fromhex("F0 78 32 55 03 00 00 40 7F F7")
STATUS_QUERY = bytes.fromhex("F0 78 32 19 03 00 00 40 7F F7")
PRESET_QUERY = bytes.fromhex("F0 78 32 1D 0B 00 00 00 00 7F 01 F7")


def integer(value: int, low: int, high: int, name: str) -> int:
    if isinstance(value, bool) or not isinstance(value, int) or not low <= value <= high:
        raise ValueError(f"{name} must be an integer from {low} to {high}")
    return value


def palette(values: Iterable[int]) -> tuple[int, ...]:
    result = tuple(values)
    if len(result) != 16:
        raise ValueError("a palette must contain exactly 16 RGB integers")
    return tuple(integer(c, 0, 0xFFFFFF, "RGB color") for c in result)


def pack_7bit(raw: bytes) -> bytes:
    """Pack the entire raw message LSB-first into MIDI-safe seven-bit bytes."""
    out = bytearray((len(raw) * 8 + 6) // 7)
    for i, value in enumerate(raw):
        for k in range(8):
            bit = i * 8 + k
            out[bit // 7] |= ((value >> k) & 1) << (bit % 7)
    return b"\xf0" + out + b"\xf7"


def unpack_7bit(wire: bytes, size: int) -> bytes:
    integer(size, 0, 65536, "raw size")
    if len(wire) != (size * 8 + 6) // 7 + 2:
        raise ProtocolError("incorrect packet length")
    if wire[:1] != b"\xf0" or wire[-1:] != b"\xf7" or any(x > 127 for x in wire[1:-1]):
        raise ProtocolError("invalid SysEx framing or non-seven-bit data")
    raw = bytearray(size)
    for i in range(size):
        for k in range(8):
            bit = i * 8 + k
            raw[i] |= ((wire[1 + bit // 7] >> (bit % 7)) & 1) << k
    # Reject hidden data in the final unused bits.
    if pack_7bit(raw) != wire:
        raise ProtocolError("noncanonical trailing bits")
    return bytes(raw)


def _framed(wire: bytes, length: int, command: bytes) -> None:
    if len(wire) != length or wire[:3] != bytes.fromhex("F0 78 32") or wire[3:6] != command:
        raise ProtocolError("unsupported JP-1 message")


@dataclass(frozen=True)
class Status:
    """Banks are zero-based. The original packet preserves unrelated settings."""
    pad_bank: int
    knob_bank: int
    wire: bytes


def decode_status(wire: bytes) -> Status:
    wire = bytes(wire)
    _framed(wire, 47, bytes.fromhex("41 02 02"))
    raw = unpack_7bit(wire, 39)
    if raw[:6] != bytes.fromhex("78 59 50 20 00 00") or sum(raw[6:]) & 255 != 255:
        raise ProtocolError("invalid status header/checksum")
    if raw[8] > 2 or raw[9] > 2:
        raise ProtocolError("invalid bank")
    return Status(raw[8], raw[9], wire)


def select_pad_bank(status: Status, bank: int) -> bytes:
    """Change only the pad bank in a fresh status packet; never flash-save."""
    integer(bank, 0, 2, "bank")
    current = decode_status(status.wire)
    raw = bytearray(unpack_7bit(current.wire, 39))
    raw[8] = bank
    raw[38] = (255 - sum(raw[6:38])) & 255
    return pack_7bit(raw)


def _rgb(data: bytes, offset: int) -> int:
    green, red, blue = data[offset:offset + 3]
    return (red << 16) | (green << 8) | blue


@dataclass(frozen=True)
class Preset:
    """822 decoded bytes; the dump checksum remains unidentified.

    Record fields are retained raw instead of inventing mode-bit meanings.
    """
    wire: bytes
    data: bytes
    colors: tuple[int, ...]
    knob_colors: tuple[int, ...]
    bank_colors: tuple[int, ...]
    knob_records: tuple[bytes, ...]
    pad_records: tuple[bytes, ...]
    key_records: tuple[bytes, ...]
    long_key_records: tuple[bytes, ...]
    checksum_verified: bool = False


def decode_preset(wire: bytes) -> Preset:
    wire = bytes(wire)
    _framed(wire, 952, bytes.fromhex("1D 43 33"))
    raw = unpack_7bit(wire, 831)
    data = raw[7:829]
    return Preset(
        wire, data,
        tuple(_rgb(data, 312 + i * 3) for i in range(48)),
        tuple(_rgb(data, 504 + i * 3) for i in range(3)),
        tuple(_rgb(data, 513 + i * 3) for i in range(3)),
        tuple(data[i * 5:i * 5 + 5] for i in range(24)),
        tuple(data[120 + i * 4:124 + i * 4] for i in range(48)),
        tuple(data[456 + i * 4:460 + i * 4] for i in range(6)),
        tuple(data[480 + i * 4:484 + i * 4] for i in range(6)),
    )


def color_packet(colors: Iterable[int], knob_color: int, bank_color: int, *, selector: int = 0) -> bytes:
    """73-byte frame. Selector 0..15 addresses one pad; 255 is the bulk trial."""
    colors = palette(colors)
    integer(knob_color, 0, 0xFFFFFF, "knob color")
    integer(bank_color, 0, 0xFFFFFF, "bank color")
    if selector != 255:
        integer(selector, 0, 15, "selector")
    else:
        integer(selector, 255, 255, "selector")
    payload = bytearray([selector])
    for color in (*colors, knob_color, bank_color):
        payload.extend(((color >> 8) & 255, (color >> 16) & 255, color & 255))
    payload.append((255 - sum(payload)) & 255)
    return pack_7bit(bytes.fromhex("78 59 51 37 00 00") + payload)


def color_packets(colors: Iterable[int], knob_color: int, bank_color: int, *,
                  previous: Iterable[int] | None = None, bulk: bool = False) -> tuple[bytes, ...]:
    colors = palette(colors)
    old = palette(previous) if previous is not None else None
    # Validate the preserved indicator colors even when no pad changed.
    integer(knob_color, 0, 0xFFFFFF, "knob color")
    integer(bank_color, 0, 0xFFFFFF, "bank color")
    if old == colors:
        return ()
    selectors = (255,) if bulk else tuple(i for i in range(16) if old is None or old[i] != colors[i])
    return tuple(color_packet(colors, knob_color, bank_color, selector=i) for i in selectors)


def absolute_knob(value: int) -> float:
    return integer(value, 0, 127, "CC value") / 127.0
