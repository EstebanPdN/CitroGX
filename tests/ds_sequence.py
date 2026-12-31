"""Synthetic control-only inputs for the offline DS block builder."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import ds_sequence as sequence


class SequenceControl(unittest.TestCase):
    def test_mask_and_conditional_override(self):
        # A skipped variable assignment includes its operand prefix.
        data = bytes((0xFE, 0, 0, 0xA2, 0xA1, 0xB0, 0, 0, 0xFF))
        plan = sequence.analyze(data)
        self.assertEqual(plan.required_bytes, len(data))
        self.assertEqual(plan.entries, ((0, 3, ()),))
        self.assertEqual(plan.blocks, (
            (3, ((4, 0xA2),)),
            (4, ((0xA1, 0xB0),)),
            (8, ((0xFF,),)),
        ))

    def test_call_in_loop(self):
        # The inner return resumes at the loop boundary. Both the repeat
        # edge and exit edge must have their own native entry point.
        data = bytes((0xD4, 2, 0x95, 8, 0, 0, 0xFC, 0xFF, 0xFD))
        plan = sequence.analyze(data)
        self.assertEqual([pc for pc, _ in plan.blocks], [0, 2, 6, 7, 8])

    def test_multiple_entries_and_track(self):
        data = bytes((
            0x93, 0, 6, 0, 0, 0xFF,  # Start a second track at offset 6.
            0x81, 0x80, 0, 0xFF,      # Static program operand at offset 7.
            0xA1, 0x81, 0, 0xFF,      # Dynamic program selection.
        ))
        plan = sequence.analyze(data, (10, 0, 10))
        self.assertEqual(plan.entries, ((0, 0, (7,)), (10, 10, None)))
        self.assertEqual([pc for pc, _ in plan.blocks], [0, 6, 10])

    def test_cycle_and_unused_tail(self):
        plan = sequence.analyze(bytes((0x94, 0, 0, 0, 0xA0)), state_limit=1)
        self.assertEqual(plan.blocks, ((0, ((0x94,),)),))
        self.assertEqual(plan.required_bytes, 4)

    def test_boundaries_are_reusable(self):
        data = bytes((0xD6, 0)) * 8 + bytes((0xFF,))
        code, starts, _ = sequence.graph(data, (0,))
        pieces = list(sequence.blocks(code, starts, chunk=3))
        self.assertEqual([(pc, len(shape)) for pc, shape in pieces], [(0, 3), (6, 3), (12, 3)])
        self.assertEqual(starts, {0})
        self.assertEqual(len(list(sequence.blocks(code, starts, chunk=9))), 1)

    def test_invalid_input(self):
        for data in ((), (0xFE,), (0xA1,), (0xA2,), (0x94, 42, 0, 0), (0x95, 1, 2),
                     (0x81, 128), (0x81, 128, 128, 128, 128), (0xA0, 0x94)):
            with self.subTest(data=data), self.assertRaises(ValueError):
                sequence.analyze(bytes(data))
        for options in (dict(entries=()), dict(entries=(-1,)), dict(chunk=0), dict(state_limit=0)):
            with self.subTest(options=options), self.assertRaises(ValueError):
                sequence.analyze(bytes((0xFF,)), **options)


if __name__ == "__main__":
    unittest.main()
