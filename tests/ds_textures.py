"""Synthetic pixel and input contracts for the offline DS texture compiler."""

import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from ds_textures import TextureError, decode_texture, tex_rgb


def words(*values):
    return struct.pack(f"<{len(values)}H", *values)


PALETTE = words(31, 31 << 10, 31 << 5, 0x7FFF)
RED = bytes((255, 0, 0, 255))
BLUE = bytes((0, 0, 255, 255))
GREEN = bytes((0, 255, 0, 255))
WHITE = bytes((255, 255, 255, 255))
CLEAR = bytes(4)


class TextureCompiler(unittest.TestCase):
    def test_palette_order_and_extremes(self):
        expected = (RED + BLUE + GREEN + WHITE) * 16
        for fmt, payload in ((2, bytes([0xE4]) * 16), (3, bytes([0x10, 0x32]) * 16),
                             (4, bytes(range(4)) * 16)):
            with self.subTest(fmt=fmt):
                self.assertEqual(decode_texture(payload, PALETTE, 8, 8, fmt), expected)
                self.assertEqual(decode_texture(payload, PALETTE, 8, 8, fmt, zero_transparent=True),
                                 (CLEAR + BLUE + GREEN + WHITE) * 16)
                retained = decode_texture(payload, PALETTE, 8, 8, fmt, zero_transparent=True,
                                          retain_zero_rgb=True)
                self.assertEqual(retained, (RED[:3] + b"\0" + BLUE + GREEN + WHITE) * 16)
        self.assertEqual(decode_texture(bytes(16), b"", 8, 8, 2, zero_transparent=True), CLEAR * 64)
        self.assertEqual(decode_texture(bytes([255]) * 64, bytes(510) + words(31), 8, 8, 4),
                         RED * 64)

    def test_channel_widening_and_direct_opacity(self):
        self.assertEqual(tex_rgb(0x8000), (0, 0, 0))
        self.assertEqual(tex_rgb(1 | (8 << 5) | (30 << 10)), (12, 69, 247))
        direct = words(0x801F, 0x001F, 0x8000, 0xFFFF) * 16
        self.assertEqual(decode_texture(direct, b"", 8, 8, 7, retain_zero_rgb=True),
                         (RED + CLEAR + bytes((0, 0, 0, 255)) + WHITE) * 16)

    def test_explicit_alpha(self):
        for fmt, shift, alpha in ((1, 5, 109), (6, 3, 24)):
            # Index zero retains its colour, even with an alpha value of zero.
            source = bytes((0, (3 << shift) | 1)) * 32
            result = decode_texture(source, PALETTE, 8, 8, fmt, zero_transparent=True)
            self.assertEqual(result, (RED[:3] + b"\0" + BLUE[:3] + bytes((alpha,))) * 32)

    def test_all_block_modes_and_palette_offset(self):
        # Four distinct descriptors, each with the same four indices per row.
        desc = words(1, 0x4001, 0x8001, 0xC001)
        pixels = decode_texture(bytes([0xE4]) * 16, words(0, 0) + PALETTE, 8, 8, 5, descriptor=desc)
        half = bytes((125, 0, 125, 255))
        left = bytes((158, 0, 93, 255))
        right = bytes((93, 0, 158, 255))
        top = RED + BLUE + GREEN + CLEAR + RED + BLUE + half + CLEAR
        bottom = RED + BLUE + GREEN + WHITE + RED + BLUE + left + right
        self.assertEqual(pixels, top * 4 + bottom * 4)

    def test_padding_is_explicit_and_local_to_blocks(self):
        descriptor = words(0x8000) * 4
        with self.assertRaises(TextureError):
            decode_texture(bytes(16), words(31), 8, 8, 5, descriptor=descriptor)
        result = decode_texture(bytes([0xE4]) * 16, words(31), 8, 8, 5,
                                descriptor=descriptor, pad_missing_blocks=True)
        self.assertEqual(result, (RED + bytes((0, 0, 0, 255)) * 3) * 16)
        with self.assertRaises(TextureError):
            decode_texture(bytes([2]) * 64, words(31), 8, 8, 4, pad_missing_blocks=True)

    def test_invalid_layouts(self):
        for width, height in ((0, 8), (8, 4), (1025, 8), (16, 24)):
            with self.assertRaises(TextureError):
                decode_texture(bytes(16), PALETTE, width, height, 2)
        for fmt, size in ((0, 0), (1, 65), (2, 17), (3, 31), (4, 63), (5, 15), (6, 63), (7, 129)):
            with self.assertRaises(TextureError):
                decode_texture(bytes(size), PALETTE, 8, 8, fmt)
        for descriptor in (None, bytes(7), bytes(9)):
            with self.assertRaises(TextureError):
                decode_texture(bytes(16), PALETTE, 8, 8, 5, descriptor=descriptor)
        with self.assertRaises(TextureError):
            decode_texture(bytes(16), b"\0", 8, 8, 2)
        with self.assertRaises(TextureError):
            decode_texture(bytes(16), PALETTE, 8, 8, 2, zero_transparent=1)


if __name__ == "__main__":
    unittest.main()
