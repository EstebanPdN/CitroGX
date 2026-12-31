"""Synthetic inputs for the two offline control readers."""

import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import ds_controls as controls


class Dialogue(unittest.TestCase):
    def test_relative_controls_and_boundaries(self):
        data = bytes([0, 1, 0xFE, 4, 3, 0xFF, 0xFE, 3, 9, 2, 0xFD, 0xFF, 0xFF, 0])
        lines = controls.dialogue_lines(data, [1, 12], lambda raw: raw[2])
        self.assertEqual(lines, (
            controls.Line(10, 0xFD, ((8, 4, 3), (4, 3, 9))),
            controls.Line(11, 0xFF, ()),
            controls.Line(12, 0xFF, ()),
        ))

    def test_custom_markers_and_limit(self):
        data = bytes([2, 3, 11, 1, 0, 3])
        result = controls.dialogue_lines(data, [0], bytes, limit=5, markers=(1, 2, 0))
        self.assertEqual(result[0].controls, ((3, 3, data[:3]),))
        self.assertEqual(result[1].offset, 4)
        with self.assertRaises(ValueError):
            controls.dialogue_lines(data, [0], bytes, limit=4, markers=(1, 2, 0))

    def test_malformed(self):
        for data in [[], [1, 2], [0xFD], [0xFE], [0xFE, 0], [0xFE, 1], [0xFE, 4, 0xFF]]:
            with self.subTest(data=data), self.assertRaises(ValueError):
                controls.dialogue_lines(bytes(data), [0], bytes)
        for entries in [[], [-1], [3], [0, 0], [0, 2]]:
            with self.subTest(entries=entries), self.assertRaises(ValueError):
                controls.dialogue_lines(bytes([0xFF] * 3), entries, bytes)
        with self.assertRaises(ValueError):
            controls.dialogue_lines(bytes([1]), [0], bytes, markers=(0, 1, 1))


class Timeline(unittest.TestCase):
    @staticmethod
    def width(opcode):
        return 7 if opcode == 3 else 6

    def test_signed_overlap_and_live_operand(self):
        first = struct.pack("<BBhhBB", 8, 3, -1, 8, 4, 0)
        second = struct.pack("<BBhh", 6, 5, 4, -1)
        data = bytes([17]) + first + second + bytes([0, 0, 0, 0, 18])
        result = controls.timeline(data, 1, 19, self.width, mutable={0, 8, 17, 19}.__contains__)
        self.assertEqual(result, (
            controls.Cue(1, 8, 3, -1, 8, 7),
            controls.Cue(9, 6, 5, 4, -1, 6),
        ))

    def test_header_mutation_and_padding(self):
        data = struct.pack("<BBhhBB", 7, 3, 0, 1, 0, 0)
        for changed in range(len(data)):
            with self.subTest(changed=changed), self.assertRaises(ValueError):
                controls.timeline(data, 0, len(data), self.width, mutable=lambda i: i == changed)
        self.assertEqual(controls.timeline(bytes(1), 0, 1, self.width, max_padding=0), ())

    def test_malformed(self):
        for data in [[], [0, 1], [0] * 5, [1], [5, 1, 2, 3, 4, 0], [6, 3, 0, 0, 0, 0, 0],
                     [6, 1, 0, 0, 0, 0], [7, 1, 0, 0, 0, 0, 0]]:
            with self.subTest(data=data), self.assertRaises(ValueError):
                controls.timeline(bytes(data), 0, len(data), self.width)
        for start, stop in [(-1, 1), (1, 1), (0, 2)]:
            with self.subTest(start=start, stop=stop), self.assertRaises(ValueError):
                controls.timeline(bytes(1), start, stop, self.width)


if __name__ == "__main__":
    unittest.main()
