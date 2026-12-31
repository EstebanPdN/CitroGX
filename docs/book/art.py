"""Draw the header of the repository, the cover and the full pages of the book."""

import math
import re
from pathlib import Path
from xml.etree import ElementTree

from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont

import plates
from iso import *
from plates import CARDS, PLATES

HERE = Path(__file__).parent
BRAND = HERE.parent / "brand"
_fonts = {}


def outline(x, y, words, size, fill, font="JetBrainsMono-Bold", spacing=0.0):
    """Write text as curves. A web page then needs no font for the picture."""
    if font not in _fonts:
        _fonts[font] = TTFont(HERE / "fonts" / f"{font}.woff2")
    face = _fonts[font]
    glyphs, names, scale = face.getGlyphSet(), face.getBestCmap(), size / face["head"].unitsPerEm
    pen = SVGPathPen(glyphs, ntos=lambda v: number(round(v, 2)))
    for letter in words:
        glyph = glyphs[names[ord(letter)]]
        glyph.draw(TransformPen(pen, (scale, 0, 0, -scale, x, y)))
        x += glyph.width * scale + spacing
    return f'<path d="{pen.getCommands()}" fill="{fill}"/>'


def logo(x, y, scale):
    """Place the logo file."""
    body = re.search(r"</title>(.*)</svg>", (BRAND / "CitroGX-Engine.svg").read_text(), re.S)[1]
    body = re.sub(r' id="\w+"', "", body)
    return f'<g transform="translate({x} {y}) scale({scale})">{body}</g>'


def stack(x, y, size, gap, thick, cells=1, drop=2):
    """Draw the three layers of the cover: record, command list and display."""
    layers = [(DARK, INK), (PURPLE, DARK), (WHITE, LIGHT)]
    out = "".join(
        plane(x, y + gap * (1 - n), size, size, fill, side, thick) for n, (fill, side) in enumerate(layers[:2])
    )
    top = y - gap
    out += plane(x, top, size, size, WHITE, LIGHT, thick, cells, LIGHT, 1.6)
    return out + triangle(x, top, size / 6, drop * gap)


def header():
    """Draw the header of the README file."""
    card = (
        '<defs><linearGradient id="ground" x1="0" y1="0" x2="1" y2="1"><stop stop-color="#f3eeff"/>'
        '<stop offset="1" stop-color="#e2d8ff"/></linearGradient>'
        '<clipPath id="card"><rect width="1280" height="440" rx="30"/></clipPath></defs>'
        '<rect width="1280" height="440" fill="url(#ground)"/>'
    )
    words = (
        outline(70, 336, "NINTENDO 3DS", 18, PURPLE, spacing=2)
        + outline(280, 336, "PICA200", 18, PURPLE, spacing=2)
        + outline(426, 336, "V1.1", 18, RED, spacing=2)
    )
    x, y = 985, 213
    # The grid ends before it gets to the edges of the card.
    body = (
        card + grid(975, 220, 314, 227, "#b9a6fb", 1.3, 0.5, (x, y)) + logo(45, 82, 0.73) + words
        + stack(x, y, 6, 48, 14)
    )
    return svg(1280, 440, f'<g clip-path="url(#card)">{body}</g>', "CitroGX Engine 1.1").replace(
        ' width="1280" height="440" viewBox', ' width="100%" viewBox', 1
    )


def cover():
    """Draw the front cover. The size is 210 x 280 mm at 96 dots per inch."""
    x, y = 397, 702
    labels = (
        tag(64, 516, "01  RECORD", x - 95) + tag(64, 916, "03  DISPLAY", x - 73)
        + tag(730, 672, "02  COMMANDS", x + 191, anchor="end")
    )
    footer = (
        f'<rect y="985" width="794" height="74" fill="{INK}"/>'
        + text(64, 1027, "ESTEBANPDN", 15, WHITE)
        + text(730, 1027, "ARM11  /  PICA200", 15, WHITE, anchor="end")
    )
    return svg(794, 1059, (
        ground(794, 1059) + grid(x, y - 40, 470, 430, "#bfaefa", 1.3, 0.3, (x, y))
        + logo(42, 44, 0.65) + text(730, 104, "1.1", 27, PURPLE, anchor="end")
        + line([(64, 246), (730, 246)], PURPLE, 1.5)
        + text(61, 326, "Developer manual", 64, INK, "'Inter Display', Inter, sans-serif", 700, more=' letter-spacing="-1.2"')
        + text(64, 372, "Native graphics for Nintendo 3DS", 25, PURPLE, SANS, 500)
        + stack(x, y, 8, 100, 16) + labels + footer
    ), "CitroGX Engine 1.1. Developer manual")


def ground(width, height, top="#f7f4ff", low="#e6deff"):
    """Fill a page with the paper colour."""
    name = unique("paper")
    return (
        f'<defs><linearGradient id="{name}" x1="0" y1="0" x2="0" y2="1"><stop stop-color="{top}"/>'
        f'<stop offset="1" stop-color="{low}"/></linearGradient></defs>'
        f'<rect width="{width}" height="{height}" fill="url(#{name})"/>'
    )


def opener(tag):
    """Draw the first page of a chapter. The plate shows the layers of the subject."""
    plate = PLATES[tag]() if tag in PLATES else stack(0, 0, 8, 100, 16)
    return svg(794, 1059, (
        ground(794, 1059) + grid(397, 700, 470, 420, "#c3b4fa", 1.3, 0.3)
        + f'<g transform="translate(397 700)">{plate}</g>'
    ))


def card(tag):
    """Draw the card at the top of an appendix. The size is 172 x 60 mm."""
    return svg(650, 227, (
        '<defs><clipPath id="round"><rect width="650" height="227" rx="19"/></clipPath></defs><g clip-path="url(#round)">'
        + ground(650, 227) + grid(470, 114, 330, 170, "#bfaefa", 1.3, 0.3)
        + f'<g transform="translate(478 110)">{CARDS[tag]()}</g></g>'
    ))


def edge(tags, firsts, now):
    """Draw the edge mark of a page: one triangle of the grid for each chapter. The red one is `now`."""
    starts = [tags.index(first) for first in firsts if first in tags]
    at = tags.index(now) if now in tags else -1
    first = max((n for n in starts if n <= at), default=0)
    last = min((n for n in starts if n > at), default=len(tags)) if at >= 0 else 0
    high = (len(tags) + 1) * 9
    out = ""
    for n in range(len(tags)):
        a, b = (0, 16) if n % 2 == 0 else (16, 0)
        fill = RED if n == at else "#b5abff" if first <= n < last else "#eae5fc"
        out += shape([(a, n * 9), (b, n * 9 + 9), (a, n * 9 + 18)], fill, WHITE, 0.8)
    return svg(16, high, out).replace("<svg ", '<svg class="edge" aria-hidden="true" ').replace(' role="img"', "")


def divider():
    """Draw the first page of a part."""
    return svg(794, 1059, (
        ground(794, 1059, DARK, INK) + grid(794, 1000, 760, 860, "#6a57d6", 1.3, 0.1)
        + stack(620, 860, 10, 120, 20, drop=2)
    ))


def bare(plate):
    """Draw a plate without its words. They are too small on GitHub."""
    kept = plates.tag, plates.text
    plates.tag = plates.text = lambda *_, **__: ""
    try:
        return plate()
    finally:
        plates.tag, plates.text = kept


def bounds(drawing):
    """Give the left, top, right and bottom of a drawing. A line in it is an M or an L with pairs of numbers."""
    xs, ys = [], []

    def numbers(words):
        return [float(v) for v in re.findall(r"-?[\d.]+", words or "")]

    def walk(node, m):
        for name, words in re.findall(r"(\w+)\(([^)]*)\)", node.get("transform", "")):
            v = numbers(words)
            if name == "rotate":
                angle = math.radians(v[0])
                v = [math.cos(angle), math.sin(angle), -math.sin(angle), math.cos(angle), 0, 0]
            elif name != "matrix":
                v = [v[0], 0, 0, v[-1], 0, 0] if name == "scale" else [1, 0, 0, 1, *v]
            m = (m[0] * v[0] + m[2] * v[1], m[1] * v[0] + m[3] * v[1], m[0] * v[2] + m[2] * v[3],
                 m[1] * v[2] + m[3] * v[3], m[0] * v[4] + m[2] * v[5] + m[4], m[1] * v[4] + m[3] * v[5] + m[5])
        flat = {k: float(v) for k, v in node.items() if re.fullmatch(r"-?[\d.]+", v)}
        x, y, r = flat.get("cx", flat.get("x", 0)), flat.get("cy", flat.get("y", 0)), flat.get("r", 0)
        rx, ry, kind = flat.get("rx", r), flat.get("ry", r), node.tag
        if kind == "path":
            v = numbers(node.get("d"))
            points = list(zip(v[::2], v[1::2]))
        elif kind in ("circle", "ellipse"):
            points = [(x - rx, y - ry), (x + rx, y + ry)]
        elif kind in ("rect", "image"):
            wide, high = flat["width"], flat["height"]
            points = [(x, y), (x + wide, y), (x, y + high), (x + wide, y + high)]
        else:
            points = []
        xs.extend(m[0] * px + m[2] * py + m[4] for px, py in points)
        ys.extend(m[1] * px + m[3] * py + m[5] for px, py in points)
        for child in node:
            if child.tag != "defs":
                walk(child, m)

    walk(ElementTree.fromstring(f"<g>{drawing}</g>"), (1, 0, 0, 1, 0, 0))
    return min(xs), min(ys), max(xs), max(ys)


def banner(tag):
    """Draw the picture at the top of a chapter on GitHub. It has the form of the header."""
    wide, high, free, x, y = 1280, 440, 56, 900, 220
    plate = CARDS[tag]() if tag in CARDS else bare(PLATES.get(tag, lambda: stack(0, 0, 8, 100, 16)))
    left, top, right, bottom = bounds(plate)
    scale = min(1.4, 520 / (right - left), (high - 2 * free) / (bottom - top))
    at = f"translate({number(x - scale * (left + right) / 2)} {number(y - scale * (top + bottom) / 2)}) scale({scale:.3f})"
    return svg(wide, high, (
        f'<defs><clipPath id="card"><rect width="{wide}" height="{high}" rx="30"/></clipPath></defs>'
        f'<g clip-path="url(#card)">{ground(wide, high)}{grid(x, y, 380, 227, "#b9a6fb", 1.3, 0.4, (x, y))}'
        + outline(72, 290, tag.zfill(2) if tag.isdigit() else tag.upper(), 200, PURPLE, spacing=-8)
        + f'<g transform="{at}">{plate}</g></g>'
    ))


if __name__ == "__main__":
    (BRAND / "header.svg").write_text(header())
    (HERE / "img").mkdir(exist_ok=True)
    (HERE / "img" / "cover.svg").write_text(cover())
    for chapter in sorted(HERE.glob("*-*.md")):
        name = chapter.stem.split("-")[0]
        if f"open-{name}.svg" in chapter.read_text():
            (HERE / "img" / f"open-{name}.svg").write_text(banner(name.lstrip("0") or "0"))
