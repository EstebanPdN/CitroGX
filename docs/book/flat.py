"""Flat drawing: boxes, text styles and curves for the diagrams of the chapters.

A column drawing is 760 units wide and a wide drawing is 1108 units wide, as in blocks.py.
"""

from iso import *
from blocks import COLUMN, WIDE

IMG = Path(__file__).parent / "img"
SMALL = dict(size=13, fill=GRAY, font=SANS, weight=400)
NAME = dict(size=14.5, fill=INK, font=SANS, weight=600)
TAG = dict(size=13, fill=PURPLE)


def box(x, y, w, h, fill=WHITE, stroke=None, r=3, width=1.4):
    edge = f' stroke="{stroke}" stroke-width="{width}"' if stroke else ""
    return f'<rect x="{number(x)}" y="{number(y)}" width="{number(w)}" height="{number(h)}" rx="{r}" fill="{fill}"{edge}/>'


def words(x, y, lines, pitch=17, **style):
    """Write several lines of text."""
    return "".join(text(x, y + n * pitch, entry, **style) for n, entry in enumerate(lines))
