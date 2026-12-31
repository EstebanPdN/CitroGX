"""Build-time validation of byte-marked dialogue and length-prefixed cues.

Inputs are byte buffers. Every offset is relative to the supplied buffer.
The caller handles containers, control semantics and native code generation.
"""

from dataclasses import dataclass
import struct


@dataclass(frozen=True)
class Line:
    """Position and value of a terminator, with controls in source order.

    Each control is (distance back from the terminator, width, class).
    This permits sharing native handlers across lines with different glyphs.
    """

    offset: int
    terminator: int
    controls: tuple


def dialogue_lines(data, offsets, classify, *, limit=None, markers=(0xFD, 0xFE, 0xFF)):
    """Read contiguous messages with absolute start offsets in ascending order.

    markers gives newline, escape and message end. An escape's second byte
    counts the whole control, including both header bytes. classify receives
    the complete control and returns its class or raises ValueError. Markers
    inside the control belong to its payload. Stop after the final message
    even when the bank has padding before the exclusive limit.
    """
    if limit is None:
        limit = len(data)
    if not 0 <= limit <= len(data):
        raise ValueError("Invalid dialogue limit")
    if len(markers) != 3 or len(set(markers)) != 3 or any(not 0 <= b <= 255 for b in markers):
        raise ValueError("Expected three distinct byte markers")
    newline, escape, finish = markers
    lines = []
    expected = None
    for at in offsets:
        if not 0 <= at < limit or (expected is not None and at != expected):
            raise ValueError(f"Invalid message boundary at {at}")
        actions = []
        while at < limit:
            code = data[at]
            if code == escape:
                if limit - at < 2:
                    raise ValueError(f"Missing control length at {at}")
                size = data[at + 1]
                if size < 2 or size > limit - at:
                    raise ValueError(f"Invalid control size at {at}")
                actions.append((at, size, classify(bytes(data[at:at + size]))))
                at += size
                continue
            if code == newline or code == finish:
                controls = tuple((at - pos, size, kind) for pos, size, kind in actions)
                lines.append(Line(at, code, controls))
                actions.clear()
            at += 1
            if code == finish:
                expected = at
                break
        else:
            raise ValueError("Missing message terminator")
    if expected is None:
        raise ValueError("No message offsets")
    return tuple(lines)


@dataclass(frozen=True)
class Cue:
    """One scheduled record. Both times are signed little-endian halfwords."""

    offset: int
    size: int
    opcode: int
    begin: int
    end: int
    header_size: int


def timeline(data, start, stop, header_size, *, mutable=None, max_padding=3):
    """Validate records in [start, stop) and retain their original order.

    Each record starts with total size, opcode, begin and end. header_size(opcode)
    returns the number of fixed bytes, at least six. The other bytes remain live
    operands. If supplied, mutable(offset) must be false for each fixed byte
    and for the zero terminator. Up to max_padding zero bytes may follow it.
    """
    if not 0 <= start < stop <= len(data) or max_padding < 0:
        raise ValueError("Invalid timeline bounds")
    at = start
    cues = []
    while at < stop and data[at]:
        size = data[at]
        if size < 6 or size >= stop - at:
            raise ValueError(f"Invalid cue size at {at}")
        opcode, begin, end = struct.unpack_from("<Bhh", data, at + 1)
        fixed = header_size(opcode)
        if not isinstance(fixed, int) or not 6 <= fixed <= size:
            raise ValueError(f"Invalid cue header at {at}")
        if mutable is not None and any(mutable(i) for i in range(at, at + fixed)):
            raise ValueError(f"Mutable cue header at {at}")
        cues.append(Cue(at, size, opcode, begin, end, fixed))
        at += size
    if at >= stop or stop - at - 1 > max_padding or any(data[at:stop]):
        raise ValueError(f"Invalid timeline terminator at {at}")
    if mutable is not None and mutable(at):
        raise ValueError(f"Mutable terminator at {at}")
    return tuple(cues)
