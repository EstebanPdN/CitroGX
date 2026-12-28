"""Isometric drawing in SVG. One projection serves the header, the cover and the figures.

Units: i goes right and down, j goes right and up, k goes up. One unit moves 32 x 18 pixels.
Two units are one tile of the grid. Each function returns SVG text. svg() makes the file.
"""

import base64
import html
import math
from pathlib import Path

INK, BODY, GRAY = "#272449", "#322f48", "#6b6690"
DARK, PURPLE, LIGHT = "#362483", "#5442b9", "#988bff"
RED, DARKRED, WHITE = "#eb2847", "#a81733", "#ffffff"
PAPER, PALE, LINE = "#f4f0ff", "#e6deff", "#cbbffa"
X, Y, Z = 32, 18, 36  # Pixels per unit: right, down, up.
MONO = "'JetBrains Mono', ui-monospace, Menlo, monospace"
SANS = "Inter, -apple-system, 'Segoe UI', sans-serif"

_serial = 0


def unique(name):
    """Make an id for a definition. Several drawings share one page."""
    global _serial
    _serial += 1
    return f"{name}{_serial}"


def spot(i, j, k=0):
    """Project one point to pixels."""
    return (i + j) * X, (i - j) * Y - k * Z


def move(points, x, y):
    return [(px + x, py + y) for px, py in points]


def between(a, b, part):
    """Mix two colors."""
    ends = [[int(c[n : n + 2], 16) for n in (1, 3, 5)] for c in (a, b)]
    return "#%02x%02x%02x" % tuple(round(x + (y - x) * part) for x, y in zip(*ends))


def number(value):
    return f"{value:.2f}".rstrip("0").rstrip(".") if value % 1 else str(int(value))


def path(points, close=True):
    steps = "L".join(f"{number(x)} {number(y)}" for x, y in points)
    return "M" + steps + ("Z" if close else "")


# Flat shapes


def shape(points, fill="none", stroke=None, width=1.5, more=""):
    edge = f' stroke="{stroke}" stroke-width="{width}" stroke-linejoin="round"' if stroke else ""
    return f'<path d="{path(points)}" fill="{fill}"{edge}{more}/>'


def line(points, stroke=PURPLE, width=1.5, dash=None, more=""):
    dashes = f' stroke-dasharray="{dash}"' if dash else ""
    return (
        f'<path d="{path(points, False)}" fill="none" stroke="{stroke}" stroke-width="{width}"'
        f' stroke-linejoin="round"{dashes}{more}/>'
    )


def dot(x, y, r=6, fill=INK):
    return f'<circle cx="{number(x)}" cy="{number(y)}" r="{r}" fill="{fill}"/>'


def text(x, y, words, size=15, fill=INK, font=MONO, weight=700, anchor="start", more=""):
    more += ' xml:space="preserve"' if "  " in words else ""
    return (
        f'<text x="{number(x)}" y="{number(y)}" font-family="{font}" font-size="{size}"'
        f' font-weight="{weight}" fill="{fill}" text-anchor="{anchor}"{more}>{html.escape(words)}</text>'
    )


def arrow(points, stroke=PURPLE, width=2, dash=None):
    """Draw a line that ends with a head. The head follows the last segment."""
    (x0, y0), (x1, y1) = points[-2:]
    length = ((x1 - x0) ** 2 + (y1 - y0) ** 2) ** 0.5 or 1
    ux, uy = (x1 - x0) / length, (y1 - y0) / length
    size = 4.5 * width
    base = (x1 - ux * size, y1 - uy * size)
    half = size * 0.55
    head = [(x1, y1), (base[0] - uy * half, base[1] + ux * half), (base[0] + uy * half, base[1] - ux * half)]
    return line([*points[:-1], base], stroke, width, dash) + shape(head, stroke)


# Isometric shapes


def plane(x, y, w, d, fill=WHITE, side=None, thick=0, cells=0, ink=LIGHT, width=1.4, edge=None):
    """Draw a lying plane with its centre at (x, y). w runs along i, d runs along j."""
    a, b, c, e = (move([spot(i, j)], x, y)[0] for i, j in
                  [(-w / 2, -d / 2), (-w / 2, d / 2), (w / 2, d / 2), (w / 2, -d / 2)])
    out = ""
    if thick:
        lower = [a, e, c, (c[0], c[1] + thick), (e[0], e[1] + thick), (a[0], a[1] + thick)]
        out += shape(lower, side or DARK)
    out += shape([a, b, c, e], fill, edge, width)
    if cells:
        for n in range(int(w / cells) + 1):
            i = -w / 2 + n * cells
            out += line(move([spot(i, -d / 2), spot(i, d / 2)], x, y), ink, width)
        for n in range(int(d / cells) + 1):
            j = -d / 2 + n * cells
            out += line(move([spot(-w / 2, j), spot(w / 2, j)], x, y), ink, width)
    return out


def block(x, y, w, d, h, top=LIGHT, left=PURPLE, right=DARK, edge=None):
    """Draw a box. (x, y) is the centre of its base."""
    def at(i, j, k):
        px, py = spot(i, j, k)
        return px + x, py + y

    a, b, c, e = (-w / 2, -d / 2), (-w / 2, d / 2), (w / 2, d / 2), (w / 2, -d / 2)
    return (
        shape([at(*a, 0), at(*e, 0), at(*e, h), at(*a, h)], left, edge, 1.2)
        + shape([at(*e, 0), at(*c, 0), at(*c, h), at(*e, h)], right, edge, 1.2)
        + shape([at(*a, h), at(*b, h), at(*c, h), at(*e, h)], top, edge, 1.2)
    )


def picture(source):
    """Give the data address of a picture file, for a drawing that must stand alone."""
    kind = {".jpg": "jpeg", ".png": "png", ".webp": "webp"}[Path(source).suffix]
    return f"data:image/{kind};base64," + base64.b64encode(Path(source).read_bytes()).decode()


def lying(source, x, y, w, d, opacity=1, edge=None):
    """Put a picture on a lying plane. Its x axis runs along i, its top is at the back."""
    a, b, c, e = move([spot(-w / 2, d / 2), spot(w / 2, d / 2), spot(w / 2, -d / 2), spot(-w / 2, -d / 2)], x, y)
    out = photo(source, a, b, e, opacity)
    return out + (shape([a, b, c, e], "none", edge, 2) if edge else "")


def photo(source, start, right, down, opacity=1):
    """Map a picture to a parallelogram. The points are its top left, top right and bottom left."""
    axes = [right[0] - start[0], right[1] - start[1], down[0] - start[0], down[1] - start[1], *start]
    clip, corner = unique("clip"), (right[0] + down[0] - start[0], right[1] + down[1] - start[1])
    return (
        f'<defs><clipPath id="{clip}"><path d="{path([start, right, corner, down])}"/></clipPath></defs>'
        f'<g clip-path="url(#{clip})"><image href="{picture(source)}" x="-.004" y="-.004" width="1.008" height="1.008"'
        f' preserveAspectRatio="none" transform="matrix({" ".join(number(v) for v in axes)})" opacity="{opacity}"/></g>'
    )


def pane(source, x, y, w, h, thick=5, side=INK, rise=True):
    """Put a picture on an upright pane. (x, y) is its lower left corner."""
    slope, tall, back = w * (-Y if rise else Y), h * Z, thick * Y / X
    top, right = (x, y - tall), (x + w * X, y - tall + slope)
    left = [top, (x, y), (x - thick, y - back), (x - thick, y - tall - back)]
    cap = [top, right, (right[0] - thick, right[1] - back), left[3]]
    return shape(left, side) + shape(cap, LIGHT) + photo(source, top, right, (x, y))


def triangle(x, y, size=1, drop=0, fill=RED, width=2, r=6):
    """Draw the triangle of the cover. Dashed lines drop to the layers below."""
    corners = move([(px * size, py * size) for px, py in [(-96, 0), (96, -36), (-32, 72)]], x, y)
    out = shape(corners, fill)
    if drop:
        for px, py in corners:
            out += line([(px, py), (px, py + drop)], INK, width, "6 6")
    return out + "".join(dot(px, py, r) for px, py in corners)


def tag(x, y, words, to=None, size=14, fill=PURPLE, anchor="start"):
    """Write a label. A thin line goes from the label to the x position `to`."""
    out = text(x, y, words, size, fill, anchor=anchor)
    if to is not None:
        wide = len(words) * size * 0.6 + 10
        start, level = (x + wide if anchor == "start" else x - wide), y - size * 0.35
        out += line([(start, level), (to, level)], fill, 1.2) + dot(to, level, 2.5, fill)
    return out


def grid(x, y, rx, ry, color=LINE, width=1.2, solid=0.3, at=None):
    """Draw the triangle grid. A line is paler when it is farther from (x, y). `at` is a crossing."""
    cx, cy = at or (x, y)
    shades = {}

    def shade(px, py):
        away = math.hypot((px - x) / rx, (py - y) / ry)
        return round(min(1, max(0, (0.97 - away) / (0.97 - solid))) * 15)

    def walk(px, py, dx, dy, count):
        """Cut one line into pieces that have one shade each."""
        start, last = 0, 0
        for n in range(count + 1):
            now = shade(px + (n + 0.5) * dx, py + (n + 0.5) * dy) if n < count else 0
            if now != last:
                if last:
                    ends = (px + start * dx, py + start * dy, (n - start) * dx, (n - start) * dy)
                    shades.setdefault(last, []).append("M{} {}l{} {}".format(*map(number, ends)))
                start, last = n, now

    left, top = math.floor((x - rx - cx) / X), math.floor((y - ry - cy) / Y)
    wide, tall = math.ceil(2 * rx / X) + 1, math.ceil(2 * ry / Y) + 1
    for column in range(left + left % 2, left + wide + 1, 2):
        walk(cx + column * X, cy + top * Y, 0, Y, tall)
    for row in range(top - wide - top % 2, top + tall + wide + 2, 2):
        walk(cx + left * X, cy + (row + left % 2) * Y, X, Y, wide)
        walk(cx + left * X, cy + (row + left % 2) * Y, X, -Y, wide)
    lines = "".join(f'<path d="{"".join(d)}" stroke-opacity="{number(n / 15)}"/>' for n, d in sorted(shades.items()))
    return f'<g fill="none" stroke="{color}" stroke-width="{width}">{lines}</g>'


def svg(width, height, body, title="", x=0, y=0):
    """Wrap the parts as one drawing."""
    name = f"<title>{html.escape(title)}</title>" if title else ""
    return (
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{number(width)}" height="{number(height)}"'
        f' viewBox="{number(x)} {number(y)} {number(width)} {number(height)}" role="img">{name}{body}</svg>\n'
    )
