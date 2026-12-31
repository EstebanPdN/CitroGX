"""Generated values exercise packet boundaries. No GPU executes these words."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from ds_program import constant, vertex_upload, write


class Program(unittest.TestCase):
    def test_word_order(self):
        self.assertEqual(constant(95, 0x123456, 0x789abc, 0xdef012, 0x345678),
                         (95, 0x803f02c0, 0x345678de, 0xf012789a, 0xbc123456, 0))
        self.assertEqual(write(0x200, 1, 2, mask=10), (1, 0x001a0200, 2, 0))

    def test_code_chunk_boundary(self):
        words = vertex_upload(range(129), (0x36f,))
        self.assertEqual(words[8:10], (0, 0x07ff02cc))
        self.assertEqual(words[136:140], (127, 0, 128, 0x000f02cc))
        self.assertEqual(len(words) % 2, 0)
        self.assertIn(0x0b0a0908, words)
        plain = vertex_upload([1], [2], colour=False)
        self.assertNotIn(0x0b0a0908, plain)
        # Position is bit 0, colour bit 1 and texture coordinate 0 bit 8.
        for packet, clocks in ((words, 0x103), (plain, 0x101)):
            self.assertEqual(packet[packet.index(0x000f006f) - 1], clocks)

    def test_invalid_ranges(self):
        for f, args in [(constant, (96, 0, 0, 0, 0)), (constant, (0, -1, 0, 0, 0)),
                        (vertex_upload, (range(513), [0])), (vertex_upload, ([0], range(129))),
                        (write, (0x300, 0)), (write, (4,))]:
            with self.assertRaises(ValueError):
                f(*args)
        with self.assertRaises(ValueError):
            write(0x2ff, 0, 0, increment=True)


if __name__ == "__main__":
    unittest.main()
