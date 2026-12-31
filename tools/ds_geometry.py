"""Compile packed Nintendo DS model geometry to indexed triangles on the host.

The result keeps fixed-point coordinates and per-vertex matrix associations.
A caller can partition, skin, deduplicate and export it for its own vertex
layout. No command bytes or display-list reader are needed by the renderer.
"""

import struct
from typing import NamedTuple, Optional, Tuple, Union


class GeometryError(ValueError):
    """The list cannot be converted without guessing missing or unsupported state."""


class State(NamedTuple):
    """Attributes that can carry across consecutive parts of a material."""

    raw_uv: Optional[Tuple[int, int]] = None
    diffuse_override: Optional[int] = None


class Vertex(NamedTuple):
    position: Tuple[int, int, int]  # signed 4.12
    uv: Tuple[int, int]  # signed 12.4
    colour: int  # BGR555
    matrix: int
    role: Union[str, Tuple[str, Optional[int], int]]  # source, or lighting with diffuse and direction
    normal: Optional[Tuple[int, int, int]]  # signed 1.9
    offset: int  # normal coordinates: 0 latched, 1 material offset, 2 explicit TEXCOORD


class Geometry(NamedTuple):
    vertices: Tuple[Vertex, ...]
    triangles: Tuple[Tuple[int, int, int], ...]
    state: State


# Parameter counts for the subset suitable for a static model. Four command
# bytes precede the parameters of those commands, in little-endian order.
_WORDS = {
    0x14: 1,  # MTX_RESTORE
    0x20: 1,  # COLOR
    0x21: 1,  # NORMAL
    0x22: 1,  # TEXCOORD
    0x23: 2,  # VTX_16
    0x24: 1,  # VTX_10
    0x25: 1,  # VTX_XY
    0x26: 1,  # VTX_XZ
    0x27: 1,  # VTX_YZ
    0x28: 1,  # VTX_DIFF
    0x30: 1,  # DIF_AMB
    0x40: 1,  # BEGIN_VTXS
    0x41: 0,  # END_VTXS
}
_ARGUMENTS = (struct.Struct("<"), struct.Struct("<I"), struct.Struct("<II"))


def iter_commands(stream):
    """Yield (command, tuple of unsigned words) for an asset audit, omitting NOPs.

    This iterator checks framing. Use compile_geometry for vertex state and
    primitive validation. Unknown commands are rejected before reading operands.
    """
    data = memoryview(stream).cast("B")
    if len(data) % 4:
        raise GeometryError("geometry length must be a multiple of four bytes")
    cursor = 0
    while cursor < len(data):
        group = cursor
        cursor += 4
        for at in range(group, cursor):
            code = data[at]
            if not code:
                continue
            if code not in _WORDS:
                raise GeometryError(f"unsupported geometry command 0x{code:02x} at byte {at}")
            layout = _ARGUMENTS[_WORDS[code]]
            if cursor + layout.size > len(data):
                raise GeometryError(f"missing parameters for 0x{code:02x} at byte {at}")
            yield code, layout.unpack_from(data, cursor)
            cursor += layout.size


def _signed(value, bits):
    sign = 1 << (bits - 1)
    return (value & (sign - 1)) - (value & sign)


def _xyz(word):
    return tuple(_signed(word >> shift, 10) for shift in (0, 10, 20))


def _pair(word):
    return _signed(word, 16), _signed(word >> 16, 16)


def _position(code, args, previous):
    if code == 0x23:
        return (*_pair(args[0]), _signed(args[1], 16))
    if code == 0x24:
        return tuple(c * 64 for c in _xyz(args[0]))
    if previous is None:
        raise GeometryError("partial or relative vertex before an absolute position")
    if code == 0x28:
        return tuple(_signed(c + d, 16) for c, d in zip(previous, _xyz(args[0])))
    a, b = _pair(args[0])
    if code == 0x25:
        return a, b, previous[2]
    if code == 0x26:
        return a, previous[1], b
    return previous[0], a, b


def _triangles(mode, start, stop):
    count = stop - start
    if count < (4 if mode & 1 else 3) or (mode == 0 and count % 3) or (
        mode == 1 and count % 4
    ) or (mode == 3 and count % 2):
        raise GeometryError(f"incomplete primitive {mode} with {count} vertices")
    if mode == 0:
        for i in range(start, stop, 3):
            yield i, i + 1, i + 2
    elif mode == 1:
        for i in range(start, stop, 4):
            yield i, i + 1, i + 2
            yield i, i + 2, i + 3
    elif mode == 2:
        for i in range(start, stop - 2):
            # Winding restarts at the beginning of each strip.
            yield (i + 1, i, i + 2) if (i - start) & 1 else (i, i + 1, i + 2)
    else:
        for i in range(start, stop - 2, 2):
            yield i, i + 1, i + 3
            yield i, i + 3, i + 2


def compile_geometry(stream, matrices=tuple(range(32)), *, diffuse=0, emission=0, light_mask=0,
                     textured=False, normal_uv=False, state=State()) -> Geometry:
    """Convert one complete model list. Indices refer to vertices in emission order.

    matrices maps up to 32 RESTORE slots to matrix IDs. None denotes a hole.
    diffuse and emission are DIF_AMB and SPE_EMI words. A normal before the
    first RESTORE can inherit the first palette basis for normal-generated
    coordinates, or the last resolved basis for ordinary lighting. Positions
    always require an explicit RESTORE. Pass the result's state to the next
    part for the same material. The input state is never modified.
    """
    palette = tuple(matrices)
    if len(palette) > 32 or any(m is not None and (not isinstance(m, int) or m < 0) for m in palette):
        raise GeometryError("invalid matrix palette")
    if normal_uv:
        direction = palette[0] if palette else None
    else:
        direction = next((m for m in reversed(palette) if m is not None), None)
    raw_uv, override = state
    for value in (diffuse, emission, light_mask, override if override is not None else 0):
        if not isinstance(value, int) or not 0 <= value <= 0xffffffff:
            raise GeometryError("invalid material word")
    if raw_uv is not None:
        raw_uv = tuple(raw_uv)
        if len(raw_uv) != 2 or any(not isinstance(c, int) or not -32768 <= c <= 32767 for c in raw_uv):
            raise GeometryError("invalid inherited texture coordinates")
    colour = (diffuse & 0x7fff) if diffuse & 0x8000 else None
    role = "diffuse"
    uv = None if textured else (0, 0)
    offset = 1
    mode = matrix = position = normal = None
    vertices, triangles = [], []

    for code, args in iter_commands(stream):
        if code == 0x41:
            if mode is None:
                raise GeometryError("END without BEGIN")
            triangles.extend(_triangles(mode, first, len(vertices)))
            mode = None
            continue
        word = args[0]
        if code == 0x40:
            if mode is not None:
                raise GeometryError("nested BEGIN")
            mode, first = word & 3, len(vertices)
        elif code == 0x14:
            slot = word & 31
            if slot >= len(palette) or palette[slot] is None:
                raise GeometryError(f"unresolved matrix slot {slot}")
            matrix = direction = palette[slot]
        elif code == 0x20:
            colour, role = word & 0x7fff, "literal"
        elif code == 0x30:
            override = word
            if word & 0x8000:
                colour, role = word & 0x7fff, "literal"
        elif code == 0x22:
            uv = raw_uv = _pair(word)
            if normal_uv:
                offset = 2
        elif code == 0x21:
            if light_mask:
                if direction is None:
                    raise GeometryError("normal has no direction matrix")
                colour, role = 0x7fff, ("lighting", override, direction)
            else:
                colour, role = (emission >> 16) & 0x7fff, "emission"
            if normal_uv or light_mask:
                normal = _xyz(word)
            if normal_uv:
                uv = raw_uv if raw_uv is not None else (0, 0)
                offset = int(raw_uv is None)
        else:
            if mode is None:
                raise GeometryError("vertex outside BEGIN/END")
            if matrix is None or colour is None or uv is None or (normal_uv and normal is None and offset != 2):
                raise GeometryError(f"missing matrix, colour or texture state at vertex {len(vertices)}")
            position = _position(code, args, position)
            vertices.append(Vertex(position, uv, colour, matrix, role, normal, offset))

    if mode is not None or not triangles:
        raise GeometryError("unclosed or empty geometry")
    return Geometry(tuple(vertices), tuple(triangles), State(raw_uv, override))
