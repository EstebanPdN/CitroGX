"""Draw the plate of each chapter: the layers of its subject, around the point (0, 0)."""

from pathlib import Path

from iso import *

IMG = Path(__file__).parent / "img"
TONES = (INK, DARK, PURPLE, LIGHT)


# Parts


def at(i, j, y=0, k=0):
    """Return a point of a lying plane that has its centre at (0, y)."""
    px, py = spot(i, j, k)
    return px, py + y


def tile(i, j, w, d, y=0, fill=PURPLE, edge=None):
    """Draw a small rectangle on the plane at the height y. (i, j) is its centre."""
    return plane(*at(i, j, y), w, d, fill, edge=edge)


def label(n, words, y, right=False, to=150, x=330):
    """Write the number and the name of a layer at the side of the plate."""
    words = f"{n:02d}  {words}"
    return tag(x, y, words, to, 13, anchor="end") if right else tag(-x, y, words, -to, 13)


def layers(names, gap=118, size=(8, 4.8), thick=9, draw=None, low=34, up=False):
    """Stack planes from the bottom to the top. draw(n, y) adds the content of a plane.
    Number them from the top, or from the bottom if up is set."""
    out, count = "", len(names)
    for n, name in enumerate(names):
        y = gap * ((count - 1) / 2 - n) + 10
        top = n == count - 1
        out += plane(0, y, *size, WHITE if top else TONES[(n + 1) % 3], LIGHT if top else INK, thick)
        out += draw(n, y) if draw else ""
        out += label(n + 1 if up else count - n, name, y + low, n % 2 == 1)
    return out


def pictures(names, labels, size=(8, 4.8), gap=118, thick=7):
    """Stack real pictures as lying planes. The first picture is at the bottom."""
    out, count = "", len(names)
    for n, name in enumerate(names):
        y, right = gap * ((count - 1) / 2 - n) + 20, n % 2 == 1
        out += plane(0, y, *size, WHITE, TONES[n % 4], thick)
        out += lying(IMG / name, 0, y, *size, edge=TONES[n % 4])
        out += label(n + 1, labels[n], y + (28 if right else 34), right)
    return out


def inside(i, j, corners):
    """Test a point against a triangle in plane units."""
    signs = [
        (bi - ai) * (j - aj) - (bj - aj) * (i - ai)
        for (ai, aj), (bi, bj) in zip(corners, corners[1:] + corners[:1])
    ]
    return min(signs) >= 0 or max(signs) <= 0


HERO = [(-1.5, -1.5), (0.5, 2.5), (1.5, -2.5)]  # The corners of the cover triangle.


# Part I


def one_picture():
    def content(n, y):
        if n == 0:
            return lying(IMG / "tp-woods.jpg", 0, y, 8, 4.8, edge=INK)
        if n == 1:
            rows = [(3, 1), (2, 2), (4, 1), (1, 3), (3, 2)]
            return "".join(
                tile(-3.3 + 1.0 * k, -1.9 + 0.95 * r, 0.8, 0.6, y, RED if k == 0 else LIGHT)
                for r, (a, b) in enumerate(rows) for k in range(a + b)
            )
        return plane(0, y, 8, 4.8, "none", cells=0.8, ink=LIGHT) + triangle(0, y - 4, 0.8, 0, r=5)

    return layers(["DISPLAY", "COMMANDS", "RECORD"], 160, draw=content)


def memory():
    out = block(-70, 90, 9, 9, 0.8, PALE, LIGHT, PURPLE)
    for a in range(9):
        out += line([at(a - 4.5, -4.5, 90, 0.8), at(a - 4.5, 4.5, 90, 0.8)], LINE, 1)
        out += line([at(-4.5, a - 4.5, 90, 0.8), at(4.5, a - 4.5, 90, 0.8)], LINE, 1)
    out = f'<g transform="translate(-6 30)">{out}</g>'
    out += block(-108, -150, 2, 1, 0.8, RED, DARKRED, DARKRED) + block(-26, -196, 2, 1, 0.8, RED, DARKRED, DARKRED)
    out += block(150, -120, 0.5, 0.5, 0.6, INK, INK, DARK)
    out += line([(-108, -146), (-108, 20)], INK, 1.6, "6 6") + line([(-26, -192), (-26, -26)], INK, 1.6, "6 6")
    out += line([(150, -112), (150, 60)], INK, 1.6, "6 6")
    return (
        out + label(1, "CACHES  8 KB", -140, True, 170) + label(2, "VRAM  2 × 3 MB", -178, False, 168)
        + label(3, "FCRAM  128 MB", 268, False, 130)
    )


def command_lists():
    rows = [3, 5, 2, 7, 4, 6, 3]
    out = plane(0, 40, 9, 8, WHITE, LIGHT, 14)
    for r, count in enumerate(rows):
        for k in range(8):
            i, j = -3.9 + k * 1.12, 3.4 - r * 1.12
            fill = "#efeafd" if k >= count else {0: PURPLE, 1: RED}.get(k, LIGHT)
            out += tile(i, j, 0.98, 0.98, 40, fill)
    tall = block(*at(-2.78, 3.4, 40), 0.98, 0.98, 1.6, RED, DARKRED, DARKRED)
    out += tall + block(*at(-3.9, 3.4, 40), 0.98, 0.98, 1.6, PURPLE, DARK, DARK)
    return (
        out + label(1, "PARAMETER", -128, False, 40) + label(2, "HEADER", -92, True, -5)
        + label(3, "MORE PARAMETERS", 214, True, 60)
    )


def height(i, j):
    return 1.3 + 0.9 * math.cos(i * 0.9) * math.cos(j * 0.8 + 0.4) + 0.12 * i


def vertices():
    out = plane(0, 150, 8, 8, WHITE, LIGHT, 12, 1)
    spots = {(a, b): at(a * 1.5 - 3, b * 1.5 - 3, -60, height(a * 1.5 - 3, b * 1.5 - 3) * 1.5) for a in range(5) for b in range(5)}
    for a in (0, 2, 4):
        for b in (0, 2, 4):
            low = at(a * 1.5 - 3, b * 1.5 - 3, 150)
            out += line([spots[a, b], low], INK, 1.4, "5 6") + dot(*low, 4, RED)
    for a in range(4):
        for b in range(3, -1, -1):
            p, q, r, s = spots[a, b], spots[a, b + 1], spots[a + 1, b + 1], spots[a + 1, b]
            rise = height(a * 1.5 - 3, b * 1.5 - 3) - height(a * 1.5 - 1.5, b * 1.5 - 3)
            tones = [LIGHT, "#b5abff"] if rise > 0 else [PURPLE, "#6a57d6"]
            out += shape([p, q, r], tones[1], WHITE, 1.3) + shape([p, r, s], tones[0], WHITE, 1.3)
    out += "".join(dot(*p, 4.5) for p in spots.values())
    return out + label(1, "MODEL", -170, False, 150) + label(2, "VERTEX PROGRAM", 24, True, 140) + label(3, "SCREEN", 232, False, 110)


def triangles():
    corners = [(i * 1.35, j * 1.35) for i, j in HERO]
    out = plane(0, 60, 10, 10, WHITE, LIGHT, 16)
    for a in range(20):
        for b in range(20):
            i, j = a * 0.5 - 4.75, b * 0.5 - 4.75
            if inside(i, j, corners):
                out += tile(i, j, 0.5, 0.5, 60, LIGHT)
    out += plane(0, 60, 10, 10, "none", cells=0.5, ink="#cfc6fb", width=1)
    lifted = [at(i, j, -110) for i, j in corners]
    out += "".join(line([p, (p[0], p[1] + 170)], INK, 1.8, "6 6") for p in lifted)
    out += shape(lifted, RED) + "".join(dot(*p, 7) for p in lifted)
    out += "".join(dot(*at(i, j, 60), 4, INK) for i, j in corners)
    return out + label(1, "TRIANGLE", -130, False, 60) + label(2, "PIXELS", 190, True, 60)


def morton(n):
    """Return the column and the row of a texel in an 8 x 8 tile."""
    return tuple(sum((n >> (2 * b + axis) & 1) << b for b in range(3)) for axis in (0, 1))


def textures():
    ramp = ["#efeafd", "#cfc6fb", "#b0a4ff", LIGHT, "#7a69df", PURPLE, DARK, INK]

    def content(n, y):
        cells = [2, 4, 8][n]
        size, out = 6.4 / cells, ""
        for a in range(cells):
            for b in range(cells):
                shade = int((math.sin(a * 8 / cells * 0.7) + math.cos(b * 8 / cells * 0.55) + 2) / 4 * 7.99)
                out += tile((a + 0.5) * size - 3.2, (b + 0.5) * size - 3.2, size * 0.95, size * 0.95, y, ramp[shade])
        if n == 2:
            curve = [at((c + 0.5) * size - 3.2, (r + 0.5) * size - 3.2, y) for c, r in map(morton, range(64))]
            out += line(curve, RED, 2.4) + dot(*curve[0], 5, RED) + dot(*curve[-1], 5, RED)
        return out

    return layers(["LEVEL 2", "LEVEL 1", "LEVEL 0"], 150, (6.8, 6.8), draw=content, low=60)


def combiners():
    names = ["STAGE 0", "STAGE 1", "STAGE 2", "STAGE 3", "STAGE 4", "STAGE 5"]
    ramp = ["#efeafd", "#cfc6fb", LIGHT, PURPLE, DARK, RED]
    out = ""
    for n, name in enumerate(names):
        y = 190 - 74 * n
        out += plane(0, y, 7, 7, ramp[n], INK if n < 5 else DARKRED, 8)
        out += label(n, name, y + 66, n % 2 == 1, 104)
    for i, j in [(-2, 0), (2, 0), (0, 2), (0, -2)]:
        x, y = at(i, j, 190 - 74 * 5)
        out += line([(x, y), (x, y - 74)], INK, 1.6, "6 6") + dot(x, y - 74, 6)
    return f'<g transform="translate(0 20)">{out}</g>'


def tests():
    kept = [lambda a, b: True, lambda a, b: (a * 7 + b * 3) % 5 != 0, lambda a, b: (a * 7 + b * 3) % 5 != 0 and a + b < 15,
            lambda a, b: (a * 7 + b * 3) % 5 != 0 and a + b < 15 and b > 3]
    corners = [(i * 1.15, j * 1.15) for i, j in HERO]

    def content(n, y):
        out = plane(0, y, 7, 7, "none", cells=0.5, ink=LINE if n == 3 else "#7a69df", width=0.8)
        for a in range(14):
            for b in range(14):
                i, j = a * 0.5 - 3.25, b * 0.5 - 3.25
                if inside(i, j, corners) and kept[3 - n](a, b):
                    out += tile(i, j, 0.44, 0.44, y, RED)
        return out

    return layers(["BLEND", "DEPTH", "STENCIL", "ALPHA"], 122, (7, 7), draw=content, low=64)


def copies():
    out = plane(0, 200, 8, 4.8, INK, "#000", 10) + lying(IMG / "tp-woods.jpg", 0, 200, 7.6, 4.4)
    out += plane(0, 40, 8, 5.12, PALE, PURPLE, 8, edge=PURPLE) + tile(0, -0.16, 8, 4.8, 40, LIGHT)
    out += "".join(line([at(-4 + n * 0.8, -2.56, 40), at(-4 + n * 0.8, 2.24, 40)], WHITE, 1) for n in range(1, 10))
    out += "".join(line([at(-4, -2.56 + n * 0.8, 40), at(4, -2.56 + n * 0.8, 40)], WHITE, 1) for n in range(1, 6))
    out += plane(-70, -120, 2.56, 1.28, LIGHT, DARK, 8) + plane(90, -150, 1.28, 0.64, LIGHT, DARK, 8)
    out += arrow([(-70, 0), (-70, -84)], RED, 2.4) + arrow([(-6, -140), (50, -148)], RED, 2.4) + arrow([(0, 96), (0, 144)], RED, 2.4)
    return (
        out + label(1, "FILL", 60, False, 170) + label(2, "COPY", -110, False, 130) + label(3, "SMALL COPY", -186, True, 100)
        + label(4, "TRANSFER TO THE LCD", 296, True, 60)
    )


def cost():
    # GPU time of the frame in chapter 33, in milliseconds.
    bars = [("SKY", 3.1), ("WORLD", 4.2), ("FIGURES", 15.6), ("SHADOWS", 11.3), ("EFFECTS", 2.7), ("INTERFACE", 1.8)]
    out = plane(0, 130, 10, 6, WHITE, LIGHT, 12, 1)
    for n, (name, value) in enumerate(bars):
        i = -4 + n * 1.6
        x, y = at(i, 0, 130)
        tones = (RED, DARKRED, DARKRED) if value > 10 else (LIGHT, PURPLE, DARK)
        out += block(x, y, 1, 3, value / 2.6, *tones)
    for n, (name, value) in enumerate(bars):
        x, y = at(-4 + n * 1.6, -3, 130)
        out += line([(x, y), (x, y + 44)], PURPLE, 1.2) + text(x, y + 60, name, 11, PURPLE, anchor="middle")
        out += text(x, y + 76, f"{value} ms", 11, GRAY, weight=400, anchor="middle")
    return f'<g transform="translate(0 20)">{out}</g>'


# Part II


def architecture():
    names = ["PICA200", "LIBCTRU", "CITROGX", "YOUR GAME"]
    modules = [1, 3, 8, 4]

    def content(n, y):
        count = modules[n]
        columns = min(count, 4)
        deep = 1 if count <= 4 else 2
        w, d = 7.2 / columns, 4 / deep
        fill = [PURPLE, "#6a57d6", LIGHT, PALE][n]
        return "".join(
            tile(-3.6 + (c + 0.5) * w, -2 + (r + 0.5) * d, w - 0.2, d - 0.2, y, RED if n == 2 and (c, r) == (1, 1) else fill)
            for c in range(columns) for r in range(deep)
        )

    return layers(names, 126, draw=content)


def first_triangle():
    out = plane(0, 60, 9, 9, WHITE, LIGHT, 16, 1)
    corners = [at(i * 1.5, j * 1.5, 60) for i, j in HERO]
    out += shape(corners, RED)
    for (x, y), name in zip(corners, "ABC"):
        out += line([(x, y), (x, y - 120)], INK, 1.8, "6 6") + dot(x, y, 7)
        out += shape([(x - 26, y - 134), (x, y - 149), (x + 26, y - 134), (x, y - 119)], PURPLE)
        out += text(x, y - 129, name, 15, WHITE, anchor="middle")
    return out


def cube():
    out = plane(0, 150, 9, 9, WHITE, LIGHT, 14, 1)
    out += tile(1.2, 0.6, 4.4, 4.4, 150, "#cfc6fb")
    out += block(0, 120, 4, 4, 4, LIGHT, PURPLE, DARK)
    top, base = [(-2, -2), (-2, 2), (2, 2), (2, -2)], 120
    p = {(i, j, k): at(i, j, base, k) for i, j in top for k in (0, 4)}
    for a, b in [((-2, -2, 4), (2, 2, 4)), ((-2, -2, 4), (2, -2, 0)), ((2, -2, 4), (2, 2, 0))]:
        out += line([p[a], p[b]], WHITE, 1.6)
    seen = [(-2, -2, 4), (-2, 2, 4), (2, 2, 4), (2, -2, 4), (-2, -2, 0), (2, -2, 0), (2, 2, 0)]
    out += "".join(dot(*p[c], 7, RED) for c in seen)
    return out + label(1, "8 CORNERS", -46, False, 118) + label(2, "12 TRIANGLES", 60, True, 66) + label(3, "24 VERTICES", 214, False, 60)


def materials():
    chips = [("TEXTURE", LIGHT), ("LIGHT", "#ffd9a8"), ("CONSTANT", RED), ("FOG", "#cfc6fb")]
    out = "".join(plane(0, 190 - 60 * n, 6, 6, [DARK, PURPLE, "#6a57d6", LIGHT][n], INK, 9) for n in range(4))
    for n, (name, fill) in enumerate(chips):
        y = 190 - 60 * n
        x = -262 if n % 2 == 0 else 262
        turn = -192 if n % 2 == 0 else 192
        out += plane(x, y - 26, 1.7, 1.7, fill, INK, 6, edge=INK, width=1)
        out += line([(x + (54 if x < 0 else -54), y - 26), (turn, y - 26), (turn, y)], INK, 1.6, "5 5")
        out += text(x, y + 26, name, 12, PURPLE, anchor="middle")
    out += triangle(0, -92, 0.75)
    return f'<g transform="translate(0 20)">{out}</g>' + tag(-330, -62, "01  RESULT", -80, 13)


def native_format():
    parts = [("PIXELS", 2.4, INK, "#17152f", "#17152f"), ("IMAGES", 0.4, DARK, INK, INK), ("MATERIALS", 0.8, PURPLE, DARK, DARK),
             ("VERTICES", 1.3, LIGHT, PURPLE, DARK), ("SHAPES", 0.5, "#cfc6fb", LIGHT, PURPLE), ("HEADER", 0.35, RED, DARKRED, DARKRED)]
    out, y = "", 230
    for n, (name, h, top, left, right) in enumerate(parts):
        out += block(0, y, 6, 5, h, top, left, right)
        out += label(6 - n, name, y - h * 18 + 52, n % 2 == 1, 94)
        y -= h * Z + 34
    return out


def painter():
    order = [3, 0, 2, 1, 0, 3, 1, 2, 2, 0, 1, 3, 1, 2, 3, 0, 3, 1, 0, 2]
    tones = [RED, LIGHT, PURPLE, INK]

    def content(n, y):
        shown = sorted(order) if n == 0 else order
        return "".join(
            tile(-3.4 + (k % 5) * 1.7, 1.7 - (k // 5) * 1.12, 1.45, 0.9, y, tones[v]) for k, v in enumerate(shown)
        )

    out = ""
    for n, name in enumerate(["LIST", "RECORD"]):
        y = 130 - 230 * n
        out += plane(0, y, 9, 5.2, WHITE, LIGHT, 14) + content(n, y) + label(2 - n, name, y + 62, n % 2 == 1, 104)
    for i, j in [(-3.4, 1.7), (3.4, -1.66), (0, 0)]:
        x, y = at(i, j, -100)
        out += arrow([(x, y + 40), (x, y + 196)], INK, 1.6, "6 6")
    return out


def device():
    lanes = [("RECORD", [(0, 2.2), (4, 2.4)]), ("LIST", [(2.2, 1.4), (6.4, 1.4)]), ("GPU", [(3.6, 2.9), (7.8, 2.2)]), ("LCD", [(6.5, 2), (8.5, 1.5)])]
    out = ""
    for r, (name, spans) in enumerate(lanes):
        j = 3 - r * 2
        out += plane(*at(0, j, 30), 10, 1.5, WHITE, LIGHT, 9)
        for start, length in spans:
            tones = (RED, DARKRED, DARKRED) if name == "GPU" else (LIGHT, PURPLE, DARK)
            out += block(*at(start + length / 2 - 5, j, 30), length, 1.1, 0.7, *tones)
        x, y = at(-5, j, 30)
        out += text(x - 34, y + 4, name, 13, PURPLE, anchor="end")
    x0, y0 = at(-5, -5, 30)
    x1, y1 = at(5, -5, 30)
    return out + arrow([(x0, y0 + 26), (x1, y1 + 26)], INK, 2) + text(x1 + 12, y1 + 34, "TIME", 13, INK)


def two_pictures():
    out = ""
    for n, (name, solid) in enumerate([("STEP N", 1), ("MIDDLE", 0), ("STEP N + 1", 1)]):
        y = 170 - 160 * n
        out += plane(0, y, 7, 5, WHITE if solid else PALE, LIGHT if solid else LINE, 10, 1, "#ddd5ff" if solid else LINE, edge=LIGHT)
        i = -2 + n * 2
        out += tile(i, 0, 1.4, 1.4, y, LINE)
        x, base = at(i, 0, y)
        tones = (LIGHT, PURPLE, DARK) if solid else ("#ff8c9e", RED, DARKRED)
        out += block(x, base, 1.4, 1.4, 1.4, *tones) + label(n + 1, name, y + 58, n % 2 == 1, 84)
    return out


def texture_cache():
    out = plane(0, 130, 9, 7, PALE, PURPLE, 14, edge=PURPLE)
    picks = {(0, 0), (2, 1), (3, 3), (5, 2), (1, 4), (6, 4), (4, 0)}
    for a in range(7):
        for b in range(5):
            chosen = (a, b) in picks
            out += tile(-3.9 + a * 1.3, -2.8 + b * 1.4, 1.1, 1.15, 130, RED if chosen else "#cfc6fb")
    out += plane(0, -120, 6, 3, WHITE, LIGHT, 12, edge=LIGHT)
    for n, (a, b) in enumerate(sorted(picks)):
        i, j = -2.3 + n % 4 * 1.5, 0.7 - n // 4 * 1.4
        top = at(i, j, -120)
        low = at(-3.9 + a * 1.3, -2.8 + b * 1.4, 130)
        out += line([low, (low[0], low[1] - 40), (top[0], top[1] + 60), top], INK, 1.1, "4 5") if n % 2 == 0 else ""
        out += block(*top, 1.2, 1.1, 0.35, RED, DARKRED, DARKRED)
    return out + label(1, "VRAM", -56, True, 100) + label(2, "LINEAR MEMORY", 252, False, 80)


def software_pica():
    return pictures(
        ["tp-woods.jpg", "tp-woods-depth.jpg", "tp-woods-overdraw.jpg", "tp-woods-wire.jpg"],
        ["PICTURE", "DEPTH", "DRAWS PER PIXEL", "TRIANGLES"],
    )


# Part III


def fog():
    out = plane(0, 120, 4.4, 11, WHITE, LIGHT, 14, 1.1, "#ddd5ff")
    for n in range(5, -1, -1):
        part, j = max(0, n - 0.6) / 5.2, -4.4 + n * 1.76
        out += tile(0, j, 1.9, 1.5, 120, between("#cfc6fb", "#faf8ff", part))
        tones = [between(c, "#efeaff", part) for c in ((RED, DARKRED, "#7d1026") if n == 0 else (LIGHT, PURPLE, DARK))]
        out += block(*at(0, j, 120), 1.2, 1.2, 4.6, *tones)
        x, y = at(2.2, j, 120)
        out += line([(x, y + 14), (x, y + 34)], PURPLE, 1.2) + text(x, y + 50, f"{round(part * 100)} %", 12, PURPLE, anchor="middle")
    return f'<g transform="translate(0 -10)">{out}</g>'


def toon_light():
    cells, border = 12, 5
    out = plane(0, 170, 9, 4.4, WHITE, LIGHT, 14)
    for n in range(cells):
        fill = PURPLE if n < border else "#e3dcff"
        out += tile(-4.125 + n * 0.75, 0, 0.7, 4, 170, fill)
    x, y, r = 0, -72, 118
    clip = unique("ball")
    out += f'<defs><clipPath id="{clip}"><circle cx="{x}" cy="{y}" r="{r}"/></clipPath></defs>'
    out += f'<g clip-path="url(#{clip})"><rect x="{x - r}" y="{y - r}" width="{2 * r}" height="{2 * r}" fill="{PURPLE}"/>'
    out += f'<ellipse cx="{x + 52}" cy="{y - 62}" rx="146" ry="126" fill="#e3dcff" transform="rotate(-28 {x + 52} {y - 62})"/></g>'
    for px, py, n, fill in ((-64, -14, 2, RED), (34, -122, 9, RED)):
        low = at(-4.125 + n * 0.75, 0, 170)
        out += line([(px, py), (px, py + 70), (low[0], low[1] - 46), low], INK, 1.7, "6 6") + dot(px, py, 6.5, fill) + dot(*low, 6.5, fill)
    out += arrow([(214, -214), (150, -166)], INK, 2.2) + text(222, -218, "LIGHT", 13, INK)
    return out + label(1, "SURFACE", -72, False, 122) + label(2, "RAMP", 236, True, 70)


def vertex_light():
    lamp, n = (0.7, 0.9), 8
    out, step = plane(0, 110, 9.6, 9.6, WHITE, LIGHT, 14), 9 / n
    light = lambda i, j: 1 / (1 + 0.55 * ((i - lamp[0]) ** 2 + (j - lamp[1]) ** 2))
    tone = lambda v: between(DARK, LIGHT, min(1, v * 2.2)) if v < 0.45 else between(LIGHT, "#fff3d6", min(1, (v - 0.45) * 1.9))
    for a in range(n):
        for b in range(n - 1, -1, -1):
            i, j = -4.5 + a * step, -4.5 + b * step
            p = [at(i, j, 110), at(i, j + step, 110), at(i + step, j + step, 110), at(i + step, j, 110)]
            v = [light(i, j), light(i, j + step), light(i + step, j + step), light(i + step, j)]
            out += shape([p[0], p[1], p[2]], tone(sum(v[k] for k in (0, 1, 2)) / 3), "#ffffff", 0.7)
            out += shape([p[0], p[2], p[3]], tone(sum(v[k] for k in (0, 2, 3)) / 3), "#ffffff", 0.7)
    top = at(*lamp, 110, 5.2)
    for a, b in ((4, 4), (5, 4), (4, 5), (5, 5), (3, 4), (5, 3), (6, 5)):
        i, j = -4.5 + a * step, -4.5 + b * step
        out += line([top, at(i, j, 110)], RED, 1.2, "5 5") + dot(*at(i, j, 110), 4, INK)
    out += dot(*top, 13, RED) + "".join(line([(top[0] + 19 * math.cos(k * math.pi / 4), top[1] + 19 * math.sin(k * math.pi / 4)), (top[0] + 28 * math.cos(k * math.pi / 4), top[1] + 28 * math.sin(k * math.pi / 4))], RED, 2.4) for k in range(8))
    return out + label(1, "LAMP", -98, False, 24) + label(2, "VERTICES", 262, True, 60)


def marks():
    out = plane(0, 130, 10, 8, WHITE, LIGHT, 14, 1, "#ddd5ff")
    for a in range(3):
        for b in range(3):
            out += tile(-0.1 + a, -1 + b, 0.94, 0.94, 130, RED)
    top = [at(-3.1 + i, j, 130, 6.6) for i, j in ((0, -1.5), (0, 1.5), (3, 1.5), (3, -1.5))]
    low = [at(-0.6 + i, j, 130, 0) for i, j in ((0, -1.5), (0, 1.5), (3, 1.5), (3, -1.5))]
    side = lambda a, b, fill, more: shape([top[a], top[b], low[b], low[a]], fill, PURPLE, 1.6, f' fill-opacity="{more}"')
    out += side(0, 1, LIGHT, 0.10) + side(1, 2, LIGHT, 0.14) + side(3, 0, PURPLE, 0.24) + side(2, 3, PURPLE, 0.34)
    out += shape(top, INK) + shape(move(top, 0, -9), LIGHT)
    for (x, y), words, fill in (((-118, 10), "+1", RED), ((74, -16), "−1", INK)):
        out += shape([(x - 27, y), (x, y - 16), (x + 27, y), (x, y + 16)], fill) + text(x, y + 5.5, words, 15, WHITE, anchor="middle")
    return out + label(1, "CASTER", -196, False, 176) + label(2, "BLOCK", -60, True, 120) + label(3, "MARKED GROUND", 268, True, 60)


def shadows():
    body = ["....##....", "...####...", "..######..", ".########.", ".########.", ".########.", "..######..", "...#..#...", "..##..##.."]
    out = plane(0, 196, 8, 4.8, "#d3cbfb", PURPLE, 10)
    for row, cells in enumerate(body):
        for column, cell in enumerate(cells):
            if cell == "#":  # The ground stretches the body along the direction of the sun.
                i, j = -1.5 + 0.34 * row, -1.2 + 0.24 * column - 0.10 * row
                out += shape([at(i, j, 196), at(i + 0.36, j - 0.10, 196), at(i + 0.36, j + 0.16, 196), at(i, j + 0.26, 196)], INK)
    out += plane(0, 62, 4.4, 4.4, WHITE, LIGHT, 8) + plane(0, 62, 4.4, 4.4, "none", cells=0.44, ink=PALE, width=1)
    for row, cells in enumerate(body):
        for column, cell in enumerate(cells):
            if cell == "#":
                out += tile(-1.76 + 0.44 * row, -1.98 + 0.44 * column, 0.42, 0.42, 62, PURPLE)
    for (i, j), (a, b) in (((-2.2, -2.2), (-1.75, -1.35)), ((2.2, -2.2), (1.7, -2.3)), ((2.2, 2.2), (1.7, 0.45)), ((-2.2, 2.2), (-1.75, 1.45))):
        out += line([at(i, j, 70), at(a, b, 196)], PURPLE, 1.6, "5 6")
    x, y = -30, -86
    for i, j in ((0, -0.95), (0.95, 0)):
        px, py = spot(i, j)
        out += block(x + px * 0.6, y + py * 0.6 + 14, 0.5, 0.5, 0.8, PURPLE, DARK, INK)
    out += block(x, y - 24, 2.2, 1.8, 2.1) + block(x, y - 24 - 2.1 * Z, 1.3, 1.1, 0.55) + block(x, y - 24 - 2.65 * Z, 0.28, 0.28, 0.6, RED, DARKRED, DARKRED)
    for n in range(3):
        out += arrow([(160 + 28 * n, -252 + 16 * n), (82 + 28 * n, -160 + 16 * n)], RED, 2.4)
    return out + label(1, "BODY", -112, False, 112) + label(2, "MAP", 62, True, 148) + label(3, "GROUND", 226, False, 176)


def bloom():
    return pictures(
        ["tp-bloom-scene.jpg", "tp-bloom-bright.jpg", "tp-bloom-blur.jpg", "tp-bloom-with.jpg"],
        ["SCENE", "BRIGHT", "BLUR", "SUM"],
    )


def occlusion():
    """Three surfaces of a corner. Cells near an edge are darker."""
    n, size = 8, 0.92
    half = n * size / 2
    dark = lambda *far: min(0.92, sum(0.62 * math.exp(-0.85 * d) for d in far))
    face = lambda place, base: "".join(
        shape([place(a * size, b * size), place(a * size, (b + 1) * size), place((a + 1) * size, (b + 1) * size), place((a + 1) * size, b * size)],
              between(base, INK, dark((a + 0.5) * size, (b + 0.5) * size)), WHITE, 0.8)
        for a in range(n) for b in range(n))
    y = 108
    out = face(lambda a, b: at(-half + a, half - b, y), "#d3cbfb")  # The floor. a and b are the distances to the two walls.
    out += face(lambda a, b: at(-half, half - b, y, a), "#b9adfa") + face(lambda a, b: at(-half + b, half, y, a), "#8f80f0")
    corner, left, right = at(-half, half, y), at(-half, half - 4.1, y, 1.2), at(-half + 4.1, half, y, 1.2)
    out += shape([(corner[0], corner[1] - 16), (corner[0] + 20, corner[1]), (corner[0], corner[1] + 16), (corner[0] - 20, corner[1])], RED)
    return out + label(1, "WALL", left[1] - 120, False, 128) + label(2, "CORNER", corner[1] + 4, True, 30) + label(3, "FLOOR", y + 96, False, 172)


def focus():
    """One picture in four sizes: the screen and the three targets of the blur."""
    wide, deep, cells = 7.68, 5.12, (0.16, 0.64, 1.28, 2.56)
    corners = [(x * 1.7, z * 0.95) for x, z in HERO]

    def content(n, y):
        step, out = cells[n], ""
        for a in range(round(wide / step)):
            for b in range(round(deep / step)):
                i, j = -wide / 2 + (a + 0.5) * step, -deep / 2 + (b + 0.5) * step
                parts = [inside(i + step * (u - 1.5) / 4, j + step * (v - 1.5) / 4, corners) for u in range(4) for v in range(4)]
                if any(parts):
                    out += tile(i, j, step * 0.94, step * 0.94, y, between("#efeaff", RED if n == 0 else PURPLE, sum(parts) / 16))
        return out + plane(0, y, wide, deep, "none", cells=step, ink=LINE, width=0.9)

    return layers(["SCREEN", "1 / 4", "1 / 8", "1 / 16"], 122, (wide, deep), 9, content, 14, up=True)


def water():
    """A surface of waves above its floor."""
    wide, deep, step = 9, 7, 0.5
    high = lambda i, j: 0.34 * math.sin(1.15 * i + 0.5 * j) + 0.22 * math.sin(1.9 * j - 0.7 * i + 1) + 0.12 * math.sin(3.1 * i + 2.2 * j)
    out = plane(0, 172, wide, deep, "#d3cbfb", PURPLE, 10)
    for ring in range(4):
        r = 0.7 + 0.75 * ring
        out += shape([at(r * math.cos(k / 24 * math.pi), r * math.sin(k / 24 * math.pi), 172) for k in range(48)], "none", LIGHT, 2.2)
    rows, columns = int(wide / step), int(deep / step)
    for a in range(rows):
        for b in range(columns - 1, -1, -1):
            i, j = -wide / 2 + a * step, -deep / 2 + b * step
            p = [(i, j), (i, j + step), (i + step, j + step), (i + step, j)]
            slope = (high(i + step, j) - high(i, j)) / step - 0.6 * (high(i, j + step) - high(i, j)) / step
            fill = WHITE if slope > 0.52 else between(PURPLE, "#c9c0ff", min(1, max(0, 0.42 + slope)))
            out += shape([at(x, z, -52, high(x, z)) for x, z in p], fill, "#8a7bf0", 0.5)
    front = [at(-wide / 2 + n * step, -deep / 2, -52, high(-wide / 2 + n * step, -deep / 2)) for n in range(rows + 1)]
    side = [at(wide / 2, -deep / 2 + n * step, -52, high(wide / 2, -deep / 2 + n * step)) for n in range(columns + 1)]
    out += shape(front + [(x, y + 16) for x, y in reversed(front)], DARK) + shape(side + [(x, y + 16) for x, y in reversed(side)], INK)
    for i, j in ((-wide / 2, -deep / 2), (wide / 2, -deep / 2), (wide / 2, deep / 2)):
        out += line([at(i, j, -30), at(i, j, 172)], PURPLE, 1.5, "5 6")
    return out + label(1, "WAVES", -72, False, 64) + label(2, "FLOOR", 220, True, 120)


def refraction():
    """A copy of the scene below a grid with moved corners."""
    out = plane(0, 176, 9, 5.4, WHITE, INK, 9) + lying(IMG / "tp-castle.jpg", 0, 176, 9, 5.4, edge=INK)
    bend = lambda i, j: (i + 0.24 * math.sin(1.7 * j + 0.6) * math.exp(-0.03 * i * i), j + 0.24 * math.sin(1.5 * i) * math.exp(-0.05 * j * j))
    out += plane(0, -66, 9, 5.4, WHITE, LIGHT, 9)
    straight = [[(-4.5 + n * 0.9, -2.7 + k * 0.18) for k in range(31)] for n in range(11)] + [[(-4.5 + k * 0.3, -2.7 + n * 0.9) for k in range(31)] for n in range(7)]
    for points in straight:
        out += line([at(i, j, -66) for i, j in points], "#d9d0ff", 1.2)
    for points in straight:
        out += line([at(*bend(i, j), -66) for i, j in points], PURPLE, 1.9)
    for i, j in ((-2.7, 0), (0, 0.9), (0.9, -1.8), (2.7, 0.9), (-0.9, -0.9), (1.8, -0.0)):
        a, b = at(i, j, -66), at(*bend(i, j), -66)
        out += dot(*a, 3.2, INK) + dot(*b, 5, RED)
        out += line([b, at(*bend(i, j), 176)], RED, 1.2, "4 7")
    return out + label(1, "GRID", -52, False, 60) + label(2, "SCREEN COPY", 292, True, 110)


def mist():
    """Many thin planes, one behind the other."""
    out = plane(0, 168, 7, 11, WHITE, LIGHT, 12, 1, "#ddd5ff")
    for n in range(9, -1, -1):
        j = -4.7 + n * 1.04
        p = [at(-3, j, 168), at(3, j, 168), at(3, j, 168, 5), at(-3, j, 168, 5)]
        if n == 5:
            x, y = at(0, j - 0.4, 168)
            out += block(x, y, 1.5, 1.5, 3.2, RED, DARKRED, "#7d1026")
        out += shape(p, LIGHT, PURPLE, 1.3, ' fill-opacity="0.17"')
    for k in range(26):
        a, b, c = (math.sin(12.9 * k) * 43758.5) % 1, (math.sin(78.2 * k + 1) * 24634.6) % 1, (math.sin(39.4 * k + 2) * 12345.7) % 1
        out += dot(*at(-2.8 + 5.6 * a, -4.8 + 9.6 * b, 168, 0.4 + 4.3 * c), 2.2 + 2 * c, WHITE if k % 3 else RED)
    return out + label(1, "PLANES", -96, False, 88) + label(2, "FLOOR", 270, True, 90)


def interface():
    """Panels in front of a picture."""
    def content(n, y):
        if n == 0:
            return lying(IMG / "tp-step-glow.jpg", 0, y, 8, 4.8, edge=INK)
        if n == 1:
            return tile(0, -1.55, 7.3, 1.1, y, PURPLE) + tile(-3.2, 1.7, 1.0, 0.9, y, RED) + "".join(tile(3.3 - 0.75 * (k % 2), 1.75 - 0.75 * (k // 2), 0.62, 0.62, y, (PURPLE, LIGHT, DARK, RED)[k]) for k in range(4))
        out, x = "", -3.3
        for wide in (0.9, 0.5, 0.75, 1.1, 0.35, 0.8, 0.6):
            out += tile(x + wide / 2, -1.3, wide, 0.26, y, INK)
            x += wide + 0.2
        x = -3.3
        for wide in (0.6, 1.2, 0.4, 0.9, 0.7):
            out += tile(x + wide / 2, -1.8, wide, 0.26, y, INK)
            x += wide + 0.2
        return out + tile(-2.35, 1.7, 0.5, 0.26, y, INK) + "".join(tile(-0.5 + 0.5 * k, 1.8, 0.4, 0.4, y, RED) for k in range(3))

    return layers(["SCENE", "PANELS", "LETTERS"], 150, draw=content, up=True)


def woods():
    return pictures(["tp-step-sky.jpg", "tp-step-ground.jpg", "tp-step-plants.jpg", "tp-step-link.jpg", "tp-step-hud.jpg"], ["SKY", "GROUND", "PLANTS", "PEOPLE", "INTERFACE"], (7.4, 4.44), 100, 6)


def four_scenes():
    return pictures(["tp-dusk.jpg", "tp-castle.jpg", "tp-spring-large.jpg", "tp-village.jpg"], ["DUSK", "CASTLE", "SPRING", "VILLAGE"], (9, 5.4), 122, 8)


def stronger_sun():
    return pictures(["cg-strong-usual.jpg", "cg-strong-alpha.jpg", "cg-strong-all.jpg"], ["COLOR", "ALPHA", "LIGHT"], (9.4, 5.64), 156, 8)


def failures():
    """A plane of tiles. One part is broken."""
    out, size = "", 1.0
    broken = {(5, 2): (0.5, -0.4, 0.5, 14), (6, 2): (0.9, -0.2, 0.2, -11), (5, 3): (0.2, 0.3, 1.5, 24), (6, 3): (0.8, 0.5, 0.9, -18), (4, 3): (0, 0.2, 2.4, 9), (6, 4): (1.2, 0.8, 0.1, 31), (5, 4): (0.6, 0.9, 1.9, -26)}
    out += plane(0, 130, 9, 7, INK, INK, 12)
    for a in range(9):
        for b in range(6, -1, -1):
            if (a, b) not in broken:
                out += tile(-4 + a * size, -3 + b * size, 0.94, 0.94, 130, WHITE if (a + b) % 2 else "#e3dcff")
    for (a, b), (di, dj, k, turn) in sorted(broken.items(), key=lambda e: (e[0][0] - e[0][1], e[1][2])):
        i, j, c, s = -4 + a + di, -3 + b + dj, math.cos(math.radians(turn)), math.sin(math.radians(turn))
        p = [at(i + 0.47 * (u * c - v * s), j + 0.47 * (u * s + v * c), 130, k + 0.6 * u * s) for u, v in ((-1, -1), (-1, 1), (1, 1), (1, -1))]
        out += shape([(x, y + 7) for x, y in p], DARKRED) + shape(p, RED if (a + b) % 2 else "#ff7f92", WHITE, 1)
    return out + label(1, "RULE", 178, False, 118) + label(2, "FAULT", 20, True, 168)


PLATES = {
    "1": one_picture, "2": memory, "3": command_lists, "4": vertices, "5": triangles, "6": textures, "7": combiners,
    "8": tests, "9": copies, "10": cost, "11": architecture, "12": first_triangle, "13": cube, "14": materials,
    "15": native_format, "16": painter, "17": device, "18": two_pictures, "19": texture_cache, "20": software_pica,
    "21": fog, "22": toon_light, "23": vertex_light, "24": marks, "25": shadows, "26": bloom,
    "27": occlusion, "28": focus, "29": water, "30": refraction, "31": mist, "32": interface, "33": woods, "34": four_scenes, "35": stronger_sun, "36": failures,
}


# Appendices. A card is smaller than a plate: 330 x 200 units around (0, 0).


def sign(x, y, words, size=52, fill=WHITE):
    """Write letters on a lying plane. (x, y) is their centre."""
    turn = f"matrix({number(X / 40)} {number(Y / 40)} {number(X / 40)} {number(-Y / 40)} {number(x)} {number(y)})"
    return f'<g transform="{turn}"><g transform="scale(1 -1)">' + text(0, size * 0.36, words, size, fill, anchor="middle") + "</g></g>"


def bits():
    """One word of 32 bits. Some bits are set."""
    out, word = plane(0, 16, 5, 2.6, WHITE, LIGHT, 10), 0x5D0F28C7
    for n in range(32):
        i, j = -2.1 + n % 8 * 0.6, 0.9 - n // 8 * 0.6
        high = 0.55 if n in (9, 18) else 0.16 if word >> n & 1 else 0
        colors = (RED, DARKRED, DARKRED) if high > 0.5 else (LIGHT, PURPLE, DARK)
        out += block(*at(i, j, 16), 0.52, 0.52, high, *colors) if high else tile(i, j, 0.52, 0.52, 16, "#efeafd")
    return out


def stairs():
    """Six stages. Each one starts at the result of the stage before."""
    out = ""
    for n in range(5, -1, -1):
        x, y = at(0, n * 0.86 - 2.15, 56)
        out += block(x, y, 1.5, 0.8, 0.35 + n * 0.34, *((RED, DARKRED, DARKRED) if n == 5 else (LIGHT, PURPLE, DARK)))
    return out


def depths():
    """Texels of 4, 8, 16, 24 and 32 bits."""
    out = ""
    for n, count in enumerate((4, 8, 16, 24, 32)):
        x, high = -124 + n * 62, count * 0.105
        out += block(x, 82, 0.82, 0.82, high, *((RED, DARKRED, DARKRED) if n == 0 else (LIGHT, PURPLE, DARK)))
        for k in range(4, count, 4):
            level = 82 - k * 0.105 * Z
            out += line([(x - 0.82 * X, level), (x, level + 0.82 * Y), (x + 0.82 * X, level)], WHITE, 0.9, more=' opacity=".55"')
    return out


def sixteen_to_six():
    """The sixteen stages of the GameCube become six."""
    tones = ((PURPLE, INK), (LIGHT, PURPLE), (DARK, INK))
    out = "".join(plane(-88, 74 - n * 8, 1.8, 1.8, *((WHITE, LIGHT) if n == 15 else tones[n % 3]), 4) for n in range(16))
    out += arrow([(-18, 14), (32, 14)], RED, 3)
    return out + "".join(plane(98, 66 - n * 20, 1.8, 1.8, *((WHITE, LIGHT) if n == 5 else tones[n % 3]), 9) for n in range(6))


def sheets():
    """The public headers."""
    out = ""
    for n in range(4):
        x, y = -84 + n * 52, 30 - n * 10
        out += plane(x, y, 3, 2.3, WHITE, TONES[n], 7, edge=LIGHT, width=1)
        for r, lengths in enumerate(((0.5, 1.0, 0.4), (0.3, 0.8), (0.3, 0.5, 0.9), (0.3, 1.2), (0.6, 0.3, 0.7))):
            i = -1.3
            for k, length in enumerate(lengths):
                place = move([spot(i + length / 2, 0.84 - r * 0.42)], x, y)[0]
                out += plane(*place, length, 0.18, (RED if r == n else PURPLE) if k == 0 else "#b5abff")
                i += length + 0.14
    return out


def two_planes():
    """The calculated picture above the real one. One pixel is different."""
    out = ""
    for y, tones in ((44, ("#e3dcff", WHITE)), (-42, (LIGHT, PURPLE))):
        out += plane(0, y, 3, 3, INK, INK, 8)
        out += "".join(
            tile(a * 0.5 - 1.25, b * 0.5 - 1.25, 0.47, 0.47, y, RED if (a, b) == (3, 1) else tones[(a + b) % 2])
            for a in range(6) for b in range(6)
        )
    return out


def letters():
    out = ""
    for n, letter in enumerate("WORD"):
        i, j = n * 1.25 - 1.9, 0.62 if n % 2 else -0.62
        fill, dark = ((RED, DARKRED) if n == 0 else (PURPLE, INK) if n % 2 else (LIGHT, PURPLE))
        out += plane(*at(i, j, 12 - n % 2 * 8), 1.15, 1.15, fill, dark, 14) + sign(*at(i, j, 12 - n % 2 * 8), letter, 34)
    return out


def books():
    out = ""
    for n, (w, d, x, fill, side) in enumerate([
        (2.9, 2.1, 0, INK, "#17152e"), (2.6, 2.0, 8, PURPLE, DARK), (2.8, 1.8, -6, LIGHT, PURPLE), (2.3, 1.7, 4, RED, DARKRED),
    ]):
        y = 44 - n * 30
        out += plane(x, y + 22, w + 0.12, d + 0.12, side, side, 5) + plane(x, y, w, d, WHITE, "#efeafd", 22)
        out += plane(x, y, w + 0.12, d + 0.12, fill, side, 5)
    return out


CARDS = {"a": bits, "b": stairs, "c": depths, "d": sixteen_to_six, "e": sheets, "f": two_planes, "g": letters, "h": books}
