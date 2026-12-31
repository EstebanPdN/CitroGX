"""Synthetic checks for the offline DS geometry compiler. No asset files required."""

import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from ds_geometry import GeometryError, State, compile_geometry, iter_commands


def pack(*commands):
    data = bytearray()
    for start in range(0, len(commands), 4):
        group = commands[start:start + 4]
        data.extend(bytes(cmd[0] for cmd in group).ljust(4, b"\0"))
        for cmd in group:
            for word in cmd[1:]:
                data.extend(struct.pack("<I", word))
    return bytes(data)


def pair(a, b):
    return a & 65535 | ((b & 65535) << 16)


def triple(a, b, c):
    return a & 1023 | ((b & 1023) << 10) | ((c & 1023) << 20)


START = ((0x14, 0), (0x20, 31))
TRI = ((0x40, 0), (0x24, 0), (0x24, 1), (0x24, 1024), (0x41,))


class GeometryTests(unittest.TestCase):
    def test_primitive_boundaries_and_winding(self):
        commands = list(START)
        for mode, count in enumerate((3, 4, 5, 6)):
            commands.append((0x40, mode))
            commands.extend((0x24, i) for i in range(count))
            commands.append((0x41,))
        mesh = compile_geometry(pack(*commands))
        self.assertEqual(len(mesh.vertices), 18)
        self.assertEqual(mesh.triangles, (
            (0, 1, 2), (3, 4, 5), (3, 5, 6),
            (7, 8, 9), (9, 8, 10), (9, 10, 11),
            (12, 13, 15), (12, 15, 14), (14, 15, 17), (14, 17, 16),
        ))

    def test_absolute_relative_and_partial_positions(self):
        stream = pack(*START, (0x40, 0), (0x23, pair(32767, -32768), 65534),
                      (0x14, 1), (0x28, triple(1, -1, -511)), (0x25, pair(-99, 100)),
                      (0x26, pair(7, -8)), (0x27, pair(12, 20)),
                      (0x24, triple(-512, 511, 0)), (0x41,))
        mesh = compile_geometry(stream, (6, 11))
        self.assertEqual([v.position for v in mesh.vertices], [
            (32767, -32768, -2), (-32768, 32767, -513), (-99, 100, -513),
            (7, 100, -8), (7, 12, 20), (-32768, 32704, 0),
        ])
        self.assertEqual([v.matrix for v in mesh.vertices[:3]], [6, 11, 11])
        self.assertEqual(list(iter_commands(stream))[-1], (0x41, ()))

    def test_lighting_and_inherited_coordinates(self):
        stream = pack((0x21, triple(-1, 2, -3)), (0x14, 1), (0x40, 0), (0x24, 0),
                      (0x22, pair(-16, 32)), (0x24, 1), (0x30, 0x12345678),
                      (0x21, triple(1, -2, 3)), (0x24, 1024), (0x41,))
        mesh = compile_geometry(stream, (4, 8), normal_uv=True, textured=True, light_mask=1)
        a, b, c = mesh.vertices
        self.assertEqual((a.normal, a.offset, a.role, a.matrix),
                         ((-1, 2, -3), 1, ("lighting", None, 4), 8))
        self.assertEqual((b.uv, b.offset), ((-16, 32), 2))
        self.assertEqual((c.normal, c.offset, c.role), ((1, -2, 3), 0, ("lighting", 0x12345678, 8)))
        self.assertEqual(mesh.state, State((-16, 32), 0x12345678))
        part = pack((0x14, 0), (0x21, 0), *TRI)
        next_mesh = compile_geometry(part, (9,), normal_uv=True, light_mask=2, state=mesh.state)
        self.assertEqual(next_mesh.vertices[0].uv, (-16, 32))
        self.assertEqual(next_mesh.vertices[0].role, ("lighting", 0x12345678, 9))

    def test_colour_sources_and_padding(self):
        data = pack((0x14, 0), (0,), (0x40, 0), (0x24, 0), (0x30, 0x8007),
                    (0x24, 1), (0x21, 0), (0x24, 1024), (0x41,))
        mesh = compile_geometry(data, diffuse=0x8001, emission=15 << 16)
        self.assertEqual([(v.role, v.colour) for v in mesh.vertices],
                         [("diffuse", 1), ("literal", 7), ("emission", 15)])
        self.assertEqual(mesh.state.diffuse_override, 0x8007)

    def test_bad_framing_or_state(self):
        for data in (b"", b"\0" * 3, b"\0" * 4, pack((0x23, 0)), pack((0x29, 1)),
                     pack((0x41,)), pack(*START, *TRI[:-1]), pack(*START, (0x40, 0), *TRI),
                     pack(*START, (0x24, 0)), pack((0x14, 0), *TRI), pack((0x20, 0), *TRI),
                     pack(*START, (0x40, 0), (0x28, 0), (0x24, 0), (0x24, 1), (0x41,))):
            with self.subTest(data=data), self.assertRaises(GeometryError):
                compile_geometry(data)
        for mode, count in ((0, 1), (1, 3), (2, 2), (3, 5)):
            data = pack(*START, (0x40, mode), *((0x24, i) for i in range(count)), (0x41,))
            with self.subTest(mode=mode), self.assertRaises(GeometryError):
                compile_geometry(data)
        data = pack(*START, *TRI)
        for kwargs in ({"matrices": (None,)}, {"matrices": ()}, {"matrices": range(33)},
                       {"textured": True}, {"normal_uv": True}):
            with self.subTest(kwargs=kwargs), self.assertRaises(GeometryError):
                compile_geometry(data, **kwargs)


if __name__ == "__main__":
    unittest.main()
