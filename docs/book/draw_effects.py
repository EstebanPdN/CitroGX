"""The diagrams of Parts III and IV."""

import csv

from flat import *

VIOLET, SOFT, FAINT = "#7a69df", "#cbc3fb", "#ded8fd"


def chart(left, top, wide, high, across, up, names=("", "")):
    """Draw the lines and the numbers of a chart. Return them with a function for the points."""
    (x0, x1, xs), (y0, y1, ys) = across, up
    at = lambda x, y: (left + (x - x0) / (x1 - x0) * wide, top + high - (y - y0) / (y1 - y0) * high)
    out = ""
    for value, name in ys:
        y = at(x0, value)[1]
        out += line([(left, y), (left + wide, y)], LINE, 1) + text(left - 10, y + 5, name, 13, GRAY, weight=400, anchor="end")
    for value, name in xs:
        out += text(at(value, y0)[0], top + high + 20, name, 13, GRAY, weight=400, anchor="middle")
    out += text(0, top - 10, names[1], **SMALL) + text(left + wide / 2, top + high + 40, names[0], anchor="middle", **SMALL)
    return out, at


# Chapter 21


def fog_curves():
    """Show the share of the fog for each distance with three curves."""
    out, at = chart(52, 24, COLUMN - 230, 170, (0, 60, [(d, f"{d}") for d in range(0, 61, 10)]), (0, 1, [(0, "0 %"), (0.5, "50 %"), (1, "100 %")]),
                    ("Distance from the camera, meters", "Fog"))
    share = lambda d: min(1, max(0, (d - 14) / 34))
    curves = [("Linear", PURPLE, lambda t: t), ("Squared", RED, lambda t: t * t), ("Exponential", "#0a84a5", lambda t: (1 - math.exp(-3 * t)) / (1 - math.exp(-3)))]
    for x, name in ((14, "start"), (48, "end")):
        px, py = at(x, 0)
        out += line([(px, py), (px, at(0, 1)[1] - 4)], GRAY, 1.2, "5 4") + text(px, at(0, 1)[1] - 10, name, 13, GRAY, weight=400, anchor="middle")
    for n, (name, color, f) in enumerate(curves):
        out += line([at(d / 4, f(share(d / 4))) for d in range(0, 241)], color, 3)
        out += box(COLUMN - 150, 40 + 26 * n, 13, 13, color, r=2) + text(COLUMN - 128, 51.5 + 26 * n, name, 14, INK, SANS, 600)
    return svg(COLUMN, 240, out)


def fog_round():
    """Show the lines of equal fog from above, for a flat and for a round distance."""
    out, wide = "", 330
    for n, (name, note) in enumerate((("Flat distance", "A turn of the camera changes the fog of the tree."), ("Round distance", "The tree keeps its fog in all directions."))):
        x0 = n * (COLUMN - wide)
        cx, cy, half = x0 + wide / 2, 206, 0.62
        edge = lambda a, r: (cx + r * math.sin(a), cy - r * math.cos(a))
        clip = unique("fan")
        fan = [(cx, cy)] + [edge(-half + 2 * half * k / 24, 196) for k in range(25)]
        out += f'<defs><clipPath id="{clip}"><path d="{path(fan)}"/></clipPath></defs>' + shape(fan, "#f3f0fd")
        body = ""
        for k in range(6):
            r = 96 + 20 * k
            color = f'stroke-opacity="{0.25 + 0.14 * k:.2f}"'
            points = [(x0, cy - r), (x0 + wide, cy - r)] if n == 0 else [edge(-half - 0.1 + (2 * half + 0.2) * j / 30, r) for j in range(31)]
            body += line(points, PURPLE, 7, more=" " + color)
        out += f'<g clip-path="url(#{clip})">{body}</g>'
        tree = edge(0.52, 128)
        out += arrow([(cx, cy), (cx, cy - 58)], INK, 1.8) + line([(cx, cy), tree], RED, 1.6, "5 4") + dot(*tree, 9, RED) + dot(cx, cy, 6)
        out += text(tree[0] + 16, tree[1] + 5, "tree", 13, RED) + text(cx - 12, cy + 5, "camera", 13, INK, anchor="end")
        out += text(x0, 236, name, **NAME) + text(x0, 255, note, **SMALL)
    return svg(COLUMN, 262, out)


def air_colors():
    """Show the fog colors of five frames as tiles of the grid."""
    frames = [("House of Link", "evening", (75, 80, 85), "9 %"), ("Faron Woods", "dusk", (171, 142, 112), "19 %"), ("Castle gate", "Twilight", (182, 120, 88), "3 %"),
              ("Spring", "day, trees", (30, 35, 40), "10 %"), ("House of Link", "day", (196, 203, 202), "13 %")]
    out, step = "", COLUMN / 5
    for n, (name, hour, (r, g, b), share) in enumerate(frames):
        x = step * (n + 0.5)
        dark = "#%02x%02x%02x" % tuple(int(v * 0.72) for v in (r, g, b))
        out += plane(x, 38, 1.9, 1.9, "#%02x%02x%02x" % (r, g, b), dark, 9)
        out += text(x, 100, name, anchor="middle", **NAME) + text(x, 119, hour, anchor="middle", **SMALL)
        out += text(x, 139, f"{r}, {g}, {b}", 12.5, GRAY, weight=400, anchor="middle") + text(x, 159, share, 14, PURPLE, anchor="middle")
    return svg(COLUMN, 164, out)


# Chapter 22


def toon_coordinate():
    """Show the light of three vertices, the ramp, and the border inside the triangle."""
    out, limit, cell, high = "", 0.42, 9.5, 216
    corners = [(8, high - 10), (204, high - 52), (104, 12)]
    light = [0.10, 0.86, 0.36]

    def amount(x, y):
        (ax, ay), (bx, by), (cx, cy) = corners
        whole = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay)
        u = ((bx - x) * (cy - y) - (cx - x) * (by - y)) / whole
        v = ((cx - x) * (ay - y) - (ax - x) * (cy - y)) / whole
        return None if min(u, v, 1 - u - v) < 0 else u * light[0] + v * light[1] + (1 - u - v) * light[2]

    def mixed(t):
        dark, bright = (70, 55, 155), (228, 222, 255)
        return "#%02x%02x%02x" % tuple(round(a + (b - a) * t) for a, b in zip(dark, bright))

    for left, hard in ((0, False), (COLUMN - 212, True)):
        n, rows_ = 0, int(high / cell)
        for j in range(rows_):
            for i in range(23):
                s = amount((i + 0.5) * cell, (j + 0.5) * cell)
                if s is not None:
                    out += box(left + i * cell, j * cell, cell - 0.8, cell - 0.8, mixed(float(s > limit) if hard else s), r=1)
        for (x, y), v, (dx, dy, end) in zip(corners, light, ((0, 22, "start"), (8, 5, "start"), (12, 5, "start"))):
            out += dot(left + x, y, 4.5, RED)
            if not hard:
                out += text(left + x + dx, y + dy, f"{v:.2f}", 13, RED, anchor=end)
    x0, wide = 288, 184
    for k in range(46):
        t = (k + 0.5) / 46
        out += box(x0 + k * wide / 46, 84, wide / 46 + 0.4, 46, mixed(min(1, max(0, (t - limit) / 0.05 + 0.5))), r=0)
    at = x0 + limit * wide
    out += line([(at, 72), (at, 142)], RED, 1.8) + text(at, 62, f"{limit:.2f}", 13, RED, anchor="middle")
    out += text(x0, 150, "0", 13, GRAY, weight=400) + text(x0 + wide, 150, "1", 13, GRAY, weight=400, anchor="end")
    out += arrow([(236, 107), (276, 107)], INK, 2) + arrow([(484, 107), (524, 107)], INK, 2)
    for x, name, note in ((0, "Light at the vertices", "The GPU interpolates the amount."), (x0, "Ramp", "Each pixel reads one texel."), (COLUMN - 212, "Result", "The border crosses the triangle.")):
        out += text(x, 250, name, **NAME) + text(x, 269, note, **SMALL)
    return svg(COLUMN, 276, out)


# Chapter 23


def four_lights():
    """Show the places of four lights, one light in a register and then one axis in a register."""
    tones, out, w, h = [RED, PURPLE, "#0a84a5", "#c97a12"], "", 54, 36
    for n in range(4):
        y = 28 + n * (h + 7)
        out += text(0, y + 23, f"Light {n}", **SMALL)
        for a, axis in enumerate("xyz"):
            out += box(62 + a * (w + 3), y, w, h, tones[n], r=3) + text(62 + a * (w + 3) + w / 2, y + 23, f"{axis}{n}", 14.5, WHITE, anchor="middle")
    out += arrow([(262, 112), (330, 112)], INK, 2.2)
    x0 = 400
    for a, axis in enumerate("xyz"):
        y = 28 + a * (h + 7)
        out += text(x0 - 44, y + 23, f"All {axis}", **SMALL)
        for n in range(4):
            out += box(x0 + n * (w + 3), y, w, h, tones[n], r=3) + text(x0 + n * (w + 3) + w / 2, y + 23, f"{axis}{n}", 14.5, WHITE, anchor="middle")
        out += text(x0 + 4 * (w + 3) + 12, y + 23, "1 instruction", 13, PURPLE)
    y = 28 + 3 * (h + 7)
    out += text(x0, y + 24, "Distance, angle and cone:", **SMALL) + text(x0, y + 42, "the same instruction for four lights", **SMALL)
    out += text(62, 16, "One light in a register", **NAME) + text(x0, 16, "Four lights in a register", **NAME)
    return svg(COLUMN, 208, out)


# Chapter 24


def mark_rays():
    """Show three rays from the camera and the sides of a shadow block that they cross."""
    out = ""
    ground = [(150, 212), (330, 212), (330, 196), (452, 196), (452, 212), (COLUMN, 212)]
    level = lambda x: 196 if 330 <= x <= 452 else 212
    top = [(336, 62), (404, 62)]
    lean = 0.42  # Movement of the block to the right for one unit down.
    deep = 252
    low = [(top[0][0] + lean * (deep - 62), deep), (top[1][0] + lean * (deep - 62), deep)]
    out += shape([top[0], top[1], low[1], low[0]], LIGHT, more=' fill-opacity="0.42"')
    out += shape(ground + [(COLUMN, 258), (150, 258)], "#efecfb", more=' fill-opacity="0.86"')
    out += line(ground, INK, 2.2)
    inside = [(x, level(x)) for x in range(150, COLUMN) if top[0][0] + lean * (level(x) - 62) < x < top[1][0] + lean * (level(x) - 62)]
    first, last = inside[0], inside[-1]
    walk = [first] + [p for p in ground if first[0] < p[0] < last[0]] + [last]
    out += line(walk, RED, 6)
    out += line([top[0], low[0]], RED, 2.4) + line([top[1], low[1]], INK, 2.4)
    out += box(top[0][0] - 3, 48, 74, 15, PURPLE, r=3) + text(top[0][0] + 34, 38, "caster", 13, PURPLE, anchor="middle")
    eye = (28, 40)
    side = lambda a, b, p, q: ((p[0] - a[0]) * (q[1] - a[1]) - (p[1] - a[1]) * (q[0] - a[0]))

    def cross(p, q, a, b):
        """Find the point where the line from p to q crosses the line from a to b."""
        d = (q[0] - p[0]) * (b[1] - a[1]) - (q[1] - p[1]) * (b[0] - a[0])
        t = ((a[0] - p[0]) * (b[1] - a[1]) - (a[1] - p[1]) * (b[0] - a[0])) / d
        return (p[0] + t * (q[0] - p[0]), p[1] + t * (q[1] - p[1])) if 0 < t < 1 else None

    def chip(x, y, words, fill):
        return shape([(x - 19, y), (x, y - 12), (x + 19, y), (x, y + 12)], fill) + text(x, y + 4.6, words, 13, WHITE, anchor="middle")

    for x, result in ((258, "0"), (442, "+1"), (664, "0")):
        end = (x, level(x))
        out += line([eye, end], GRAY, 1.6, "6 5")
        for (a, b), words, fill in (((top[0], low[0]), "+1", RED), ((top[1], low[1]), "−1", INK)):
            hit = cross(eye, end, a, b)
            if hit and hit[1] < level(hit[0]):
                out += chip(*hit, words, fill)
        out += dot(*end, 5.5, RED if result == "+1" else INK) + text(x, end[1] + 24, result, 15, RED if result == "+1" else INK, anchor="middle")
    out += dot(*eye, 7) + text(28, 24, "camera", 13, INK, anchor="middle")
    out += arrow([(500, 18), (520, 66)], "#c97a12", 2.2) + text(490, 24, "sun", 13, "#c97a12", anchor="end")
    return svg(COLUMN, 262, out)


# Chapter 25


def shadow_moves():
    """Show the two movements of a shadow point: to the sun, then to the camera."""
    out = ""
    ground = [(150 + 6 * n, 206 + 2.2 * math.sin(n * 1.7) + 1.8 * math.sin(n * 0.6)) for n in range(103)]
    out += shape(ground + [(COLUMN, 246), (150, 246)], "#efecfb") + line(ground, INK, 2.2)
    eye, start = (40, 52), (490, 206)
    lift, near = 46, 104
    toward = lambda p, q, d: (p[0] + (q[0] - p[0]) * d / math.dist(p, q), p[1] + (q[1] - p[1]) * d / math.dist(p, q))
    first = toward(start, (555, 0), lift)
    second = toward(first, eye, near)
    out += line([eye, first], GRAY, 1.6, "6 5")
    out += arrow([(555, 0), toward(start, (555, 0), lift + 84)], "#c97a12", 2.2) + text(568, 18, "sun", 13, "#c97a12")
    out += arrow([start, toward(start, first, lift - 7)], RED, 3) + arrow([first, toward(first, second, near - 8)], PURPLE, 3)
    out += dot(*start, 6, INK) + dot(*first, 6, RED) + dot(*second, 6, PURPLE)
    out += text(start[0] + 14, start[1] + 26, "point on the ground", 13, INK)
    out += text(first[0] + 16, first[1] - 6, "1  To the sun", 13.5, RED, SANS, 600)
    out += text(first[0] + 16, first[1] + 12, "All triangles move the same distance.", **SMALL)
    out += text(second[0] - 14, second[1] + 18, "2  To the camera", 13.5, PURPLE, SANS, 600, "end")
    out += text(second[0] - 14, second[1] + 36, "The point stays on its pixel.", anchor="end", **SMALL)
    out += dot(*eye, 7) + text(eye[0], eye[1] - 16, "camera", 13, INK, anchor="middle")
    return svg(COLUMN, 250, out)


# Chapter 27


def corner_mean():
    """Compare the depth of a pixel with the mean of its neighbors on a plane, in a corner and at an outline."""
    out, wide = "", 236
    cases = (
        ("A plane", "The mean is equal to the middle.", lambda t: 0.30 + 0.42 * t),
        ("A corner", "The mean is nearer: shade.", lambda t: 0.36 + max(0, t - 0.5) * 0.9),
        ("An object in front", "More than 5 % nearer: no shade.", lambda t: 0.24 if t < 0.6 else 0.84),
    )
    for n, (name, note, depth) in enumerate(cases):
        x0, top, high = n * (COLUMN - wide) / 2, 52, 150
        at = lambda t, d: (x0 + 14 + t * (wide - 28), top + high - d * high)
        out += box(x0, top, wide, high + 8, "#f6f4fd") + text(x0, 18, name, 14.5, INK, SANS, 600) + text(x0, 38, note, **SMALL)
        steps = [k / 60 for k in range(61)]
        if n == 2:
            out += line([at(t, 0.24) for t in (0, 0.6)], PURPLE, 3) + line([at(t, 0.84) for t in (0.6, 1)], PURPLE, 3)
        else:
            out += line([at(t, depth(t)) for t in steps], PURPLE, 3)
        one, mid, two = (at(t, depth(t)) for t in (0.24, 0.5, 0.76))
        mean = ((one[0] + two[0]) / 2, (one[1] + two[1]) / 2)
        out += line([one, two], GRAY, 1.4, "5 5")
        for x, y in (one, mid, two):
            out += line([(x, top + high + 8), (x, y)], LINE, 1.2, "3 4") + dot(x, y, 6, INK)
        if mid[1] - mean[1] > 3:
            out += line([mid, mean], RED, 4)
        out += shape([(mean[0], mean[1] - 8), (mean[0] + 8, mean[1]), (mean[0], mean[1] + 8), (mean[0] - 8, mean[1])], RED)
        for (x, _), word in ((one, "−3"), (mid, "0"), (two, "+3")):
            out += text(x, top + high + 28, word, 13, GRAY, weight=400, anchor="middle")
    out += text(COLUMN, 266.5, "Texels from the pixel. Up is near.", anchor="end", **SMALL)
    out += dot(8, 262, 6, INK) + text(22, 266.5, "depth of a pixel", **SMALL) + shape([(158, 254), (166, 262), (158, 270), (150, 262)], RED) + text(174, 266.5, "mean of the two neighbors", **SMALL)
    return svg(COLUMN, 276, out)


def depth_ranges():
    """Show the middle depth byte and the two ranges for each distance."""
    left, right = math.log2(80), math.log2(2600)
    ticks = [(math.log2(z), f"{z:,}") for z in (128, 256, 512, 1024, 2048)]
    out, at = chart(52, 26, COLUMN - 200, 170, (left, right, ticks), (0, 255, [(0, "0"), (128, "128"), (255, "255")]), ("Distance, as a multiple of the near distance", "Value of the byte"))
    x0, x1 = at(left, 0)[0], at(math.log2(128), 0)[0]
    out += box(x0, at(0, 255)[1], x1 - x0, 170, "#f3dfe4", r=0) + text(x0 + 30, at(0, 72)[1], "no", 13, RED, SANS, 600, "middle") + text(x0 + 30, at(0, 72)[1] + 16, "shade", 13, RED, SANS, 600, "middle")
    curve = lambda f: [at(e, 255 * f(256 / 2 ** e)) for e in (left + (right - left) * k / 900 for k in range(901))]
    out += line(curve(lambda d: min(1, d)), PURPLE, 5) + line(curve(lambda d: min(1, max(0, d - 1))), RED, 5)
    part = []
    for p in curve(lambda d: d % 1):  # The byte starts at zero again: cut the line.
        if part and abs(p[1] - part[-1][1]) > 90:
            out += line(part, INK, 1.6, "5 4")
            part = []
        part.append(p)
    out += line(part, INK, 1.6, "5 4")
    for n, (name, color) in enumerate((("Far range", PURPLE), ("Near range", RED), ("Middle byte", INK))):
        out += line([(COLUMN - 122, 48 + 26 * n), (COLUMN - 100, 48 + 26 * n)], color, 5 if n < 2 else 1.6, None if n < 2 else "5 4") + text(COLUMN - 90, 53 + 26 * n, name, 14, INK, SANS, 600)
    return svg(COLUMN, 244, out)


# Chapter 28


def focus_taps():
    """Show the weight of each of 16 pixels in the mean of three linear reads."""
    out, cell, left, top = "", 46, 6, 8
    share = [[0.0] * 4 for _ in range(4)]
    for first, low, high in ((0, 0.75, 0.25), (1, 0.5, 0.5), (2, 0.25, 0.75)):
        for i, a in ((first, low), (first + 1, high)):
            for j, b in ((first, low), (first + 1, high)):
                share[j][i] += a * b / 3
    for j in range(4):
        for i in range(4):
            x, y = left + i * cell, top + j * cell
            out += box(x + 1, y + 1, cell - 2, cell - 2, between("#f6f4fd", PURPLE, share[j][i] / 0.1875), r=2)
            out += text(x + cell / 2, y + cell / 2 + (15 if i == j else 5), f"{100 * share[j][i]:.0f}", 12.5, INK if share[j][i] < 0.12 else WHITE, SANS, 600, "middle")
        out += text(left + 4 * cell + 12, top + j * cell + cell / 2 + 5, "25 %", 13, GRAY, weight=400)
        out += text(left + j * cell + cell / 2, top + 4 * cell + 20, "25 %", 13, GRAY, weight=400, anchor="middle")
    for n, c in enumerate((0.75, 2, 3.25)):
        out += dot(left + c * cell, top + c * cell, 6.5, RED)
    x0 = 292
    out += dot(x0 + 7, 34, 6.5, RED) + text(x0 + 26, 39, "One read of a texture. The linear filter gives a mean of 4 pixels.", **SMALL)
    out += box(x0, 62, 14, 14, SOFT, r=2) + text(x0 + 26, 74, "One pixel of the screen with its share in the result, in percent.", **SMALL)
    out += words(x0, 116, ("Each row and each column has the same share.", "Thus a line of one pixel keeps its weight when the camera moves."), **NAME)
    return svg(COLUMN, 222, out)


def focus_ramp():
    """Show the opacity of the soft picture for each distance and three constants."""
    left, right = math.log2(400), math.log2(9000)
    ticks = [(math.log2(z), f"{z:,}") for z in (512, 1024, 2048, 4096, 8192)]
    out, at = chart(52, 44, COLUMN - 190, 160, (left, right, ticks), (0, 1, [(0, "0 %"), (0.5, "50 %"), (1, "100 %")]), ("Distance, as a multiple of the near distance", "Opacity"))
    for z, name in ((569, "Link"), (812, "Ilia"), (1550, "hedge"), (3571, "gate")):
        x, base = at(math.log2(z), 0)
        out += line([(x, base), (x, 34)], LINE, 1.4, "4 4") + text(x, 26, name, 13, INK, SANS, 600, "middle")
    for n, (c, color) in enumerate(((135, "#0a84a5"), (75, PURPLE), (35, RED))):
        opacity = lambda e: min(1, max(0, 4 * (c - 65536 / 2 ** e)) / 255)
        out += line([at(e, opacity(e)) for e in (left + (right - left) * k / 400 for k in range(401))], color, 3.5)
        out += line([(COLUMN - 112, 60 + 26 * n), (COLUMN - 90, 60 + 26 * n)], color, 4) + text(COLUMN - 80, 65 + 26 * n, f"c = {c}", 14, INK, SANS, 600)
    return svg(COLUMN, 250, out)


# Chapter 29


def shine_lines():
    """Show the product of two waves at three moments and the lines that a limit makes from it."""
    out, wide, high, top, limit = "", 236, 120, 34, 0.255
    for n in range(3):
        x0, now = n * (COLUMN - wide) / 2, 0.16 * n
        first = lambda t: 0.60 + 0.34 * math.sin(math.tau * (1.15 * t - now) + 0.4)
        second = lambda t: 0.55 + 0.42 * math.sin(math.tau * (3.2 * t + 1.7 * now) + 1.1)
        at = lambda t, v: (x0 + 10 + t * (wide - 20), top + high - 6 - v * (high - 16))
        steps = [k / 160 for k in range(161)]
        out += text(x0, 18, ("Moment 1", "Moment 2", "Moment 3")[n], **NAME) + box(x0, top, wide, high, "#f6f4fd")
        out += line([at(t, first(t) * second(t)) for t in steps], PURPLE, 2.6)
        out += line([(x0 + 10, at(0, limit)[1]), (x0 + wide - 10, at(0, limit)[1])], GRAY, 1.4, "5 5")
        out += box(x0, top + high + 10, wide, 30, "#8a7bf0")
        run = []
        for t in steps + [2]:
            if t <= 1 and first(t) * second(t) <= limit:
                run.append(t)
            elif run:
                out += line([at(s, first(s) * second(s)) for s in run], RED, 4.5)
                left, right = at(run[0], 0)[0], at(run[-1], 0)[0]
                out += box(left, top + high + 10, right - left, 30, WHITE, r=0)
                run = []
    y = top + high + 68
    out += line([(0, y - 4), (24, y - 4)], PURPLE, 2.6) + text(32, y, "product of the two waves", **SMALL)
    out += line([(212, y - 4), (236, y - 4)], GRAY, 1.4, "5 5") + text(244, y, "limit: 65 of 255", **SMALL)
    out += line([(362, y - 4), (386, y - 4)], RED, 4.5) + text(394, y, "this part passes the test", **SMALL)
    out += box(570, y - 12, 15, 15, WHITE, LINE) + text(594, y, "light on the water", **SMALL)
    return svg(COLUMN, y + 8, out)


def lake_ranges():
    """Compare a sum that starts again at 0 with a sum that stops, and show the two draws."""
    out, wide, high, top = "", 216, 170, 58
    names = (("GameCube", "The sum starts again at 0."), ("PICA200, one draw", "The sum stops at 255."), ("PICA200, two draws", "Each draw makes one range."))
    for n, (name, note) in enumerate(names):
        x0 = 30 + n * (COLUMN - 30 - wide) / 2
        at = lambda p, v: (x0 + p / 255 * wide, top + high - v / 255 * high)
        out += text(x0, 18, name, **NAME) + text(x0, 38, note, **SMALL) + box(x0, top, wide, high, "#f6f4fd", r=0)
        out += box(x0, at(0, 255)[1], wide, 15 / 255 * high, "#dcd5fe", r=0) + box(x0, at(0, 90)[1], wide, 90 / 255 * high, "#dcd5fe", r=0)
        thin, thick = (lambda pts: line([at(*q) for q in pts], INK, 1.6)), (lambda pts, color=RED: line([at(*q) for q in pts], color, 5))
        if n == 0:
            out += thin([(0, 191), (49, 240)]) + thick([(49, 240), (64, 255)]) + line([at(64.5, 255), at(64.5, 0)], INK, 1.2, "3 4") + thick([(65, 0), (155, 90)]) + thin([(155, 90), (255, 190)])
        elif n == 1:
            out += thin([(0, 191), (49, 240)]) + thick([(49, 240), (64, 255), (255, 255)])
        else:
            out += thin([(0, 189), (49, 238)]) + thick([(49, 240), (64, 253)], "#0a84a5") + line([at(65, 253), at(65, 0)], "#0a84a5", 1.2, "3 4")
            out += thick([(0, 0), (65, 0), (155, 90)]) + thin([(155, 90), (255, 190)])
        for v, name in ((0, "0"), (90, "90"), (240, "240")):
            out += text(x0 - 6, at(0, v)[1] + 5, name, 12, GRAY, weight=400, anchor="end") if n == 0 or v != 0 else ""
        for p, name, anchor in ((0, "0", "start"), (65, "65", "middle"), (155, "155", "middle"), (255, "255", "end")):
            out += text(at(p, 0)[0], top + high + 18, name, 12, GRAY, weight=400, anchor=anchor)
    out += text(30 + wide / 2, top + high + 40, "Product P of the two waves", anchor="middle", **SMALL)
    out += box(300, top + high + 28, 15, 15, "#dcd5fe", r=2) + text(324, top + high + 40, "values that the test keeps", **SMALL)
    return svg(COLUMN, top + high + 50, out)


def sea_gap():
    """Show a small and a large cell that share an edge, with a gap and without it."""
    out, scale = "", 74
    at = lambda x0, i, j, k: (x0 + (i + j) * 0.9 * scale, 142 + (i - j) * 0.38 * scale - k * scale)
    for n, (name, note) in enumerate((("B with its own height", "The sky shows through the red area."), ("B at the mean of A and C", "The two edges are the same line."))):
        x0 = 68 + n * 400
        a, b, c = (0, 0, 0.30), (1, 0, -0.22 if n == 0 else 0.34), (2, 0, 0.38)
        back, front = [(2, 1.7, 0.42), (0, 1.7, 0.22)], [(0, -1, 0.10), (1, -1, 0.02), (2, -1, 0.20)]
        put = lambda *points: [at(x0, *q) for q in points]
        out += text(x0 - 68, 18, name, **NAME) + text(x0 - 68, 38, note, **SMALL)
        out += shape(put(a, c, *back), "#cbc3fb", PURPLE, 1.6) + (shape(put(a, b, c), RED) if n == 0 else "")
        out += shape(put(front[0], front[1], b, a), "#7a69df", INK, 1.6) + shape(put(front[1], front[2], c, b), PURPLE, INK, 1.6)
        for q, letter, side in ((a, "A", -16), (b, "B", 0), (c, "C", 18)):
            x, y = at(x0, *q)
            out += dot(x, y, 6, RED if letter == "B" else INK) + text(x + side, y + (22 if letter == "B" else 5), letter, 14, WHITE if letter == "B" else INK, SANS, 600, "middle")
        x, y = at(x0, 1, 0.9, 0.36)
        out += text(x, y + 5, "large cell", 13, INK, SANS, 600, "middle")
        x, y = at(x0, 0.5, -0.5, 0)
        out += text(x, y + 6, "small", 12, WHITE, SANS, 600, "middle")
    return svg(COLUMN, 250, out)


# Chapter 30


def read_through():
    """Show the path from an image to a coordinate. The PICA200 does not have it."""
    out = ""
    for n, (name, note) in enumerate((("GameCube", "Image A moves the position where the GPU reads image B."), ("PICA200", "A coordinate comes only from the corners of the triangle."))):
        y = 58 + n * 172
        block_ = lambda x, dy, w, words_, fill=WHITE, ink=INK: box(x, y + dy, w, 42, fill, PURPLE if fill == WHITE else None) + text(x + w / 2, y + dy + 26, words_, 13.5, ink, SANS, 600, "middle")
        out += text(0, y - 40, name, **NAME) + text(0, y - 21, note, **SMALL)
        out += block_(1, 58, 123, "corners") + block_(376, 58, 124, "image B", PURPLE, WHITE) + block_(612, 58, 147, "color")
        out += block_(176, -4, 124, "image A", PURPLE, WHITE)
        x, dy = 238, 79
        out += dot(x, y + dy, 15, "#efeaff") + text(x, y + dy + 6, "+", 18, PURPLE, SANS, 700, "middle") if n == 0 else ""
        if n == 0:
            out += arrow([(124, y + dy), (x - 17, y + dy)]) + arrow([(x + 17, y + dy), (374, y + dy)]) + arrow([(x, y + 38), (x, y + dy - 17)])
            out += text(x + 10, y + 56, "offset", 12.5, GRAY, weight=400)
        else:
            out += arrow([(124, y + dy), (374, y + dy)]) + line([(x, y + 38), (x, y + dy - 4)], RED, 2.4, "5 5")
            out += line([(x - 9, y + 46), (x + 9, y + 64)], RED, 3) + line([(x + 9, y + 46), (x - 9, y + 64)], RED, 3)
            out += arrow([(300, y + 17), (686, y + 17), (686, y + 56)], GRAY, 1.6)
        out += arrow([(500, y + dy), (610, y + dy)]) + text(148, y + dy + 22, "s, t", 12.5, GRAY, weight=400)
    return svg(COLUMN, 336, out)


# Chapter 31


def facing_square():
    """Show a square that is parallel to the screen, with the two directions that make its corners."""
    x0, y0 = 236, 178
    at = lambda i, j, k=0: (lambda p: (p[0] + x0, p[1] + y0))(spot(i, j, k))
    out = plane(x0, y0, 8, 6, "#f3f0fd", LIGHT, 8, 1, "#e0dafb", 1)
    eye = at(-3.0, 0, 1.75)
    for i, j, k, half in ((3.1, 1.9, 1.3, 0.5), (2.6, -2.1, 0.9, 0.42)):
        corners = [at(i, j + a * half, k + b * half) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        out += line([at(i, j - half), at(i, j + half)], "#c9c0fb", 3) + shape(corners, "#cbc3fb", PURPLE, 1.4, ' fill-opacity="0.8"')
    i, j, k, half = 1.0, 0.0, 1.55, 1.1
    corner = lambda a, b: at(i, j + a * half, k + b * half)
    view = [corner(a, b) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    out += line([at(i, j - half), at(i, j + half)], "#c9c0fb", 4)
    for p in view:
        out += line([eye, p], GRAY, 1, "4 4")
    out += shape(view, "#8a7bf0", PURPLE, 2, ' fill-opacity="0.72"')
    middle = at(i, j, k)
    out += arrow([middle, corner(-1, 0)], RED, 3) + arrow([middle, corner(0, 1)], WHITE, 3) + dot(*middle, 5.5)
    out += block(*at(-3.4, 0, 1.35), 0.9, 0.7, 0.7) + text(eye[0] - 20, eye[1] - 38, "camera", 13, INK, SANS, 600, "middle")
    x = 512
    for n, (color, name, note) in enumerate(((RED, "right", "to the side of the screen"), ("#b9adfa", "up", "to the top of the screen"), (INK, "middle", "the position of the particle"))):
        y = 62 + 42 * n
        out += (dot(x + 14, y, 5.5) if n == 2 else arrow([(x, y), (x + 28, y)], color, 3)) + text(x + 42, y - 1, name, **NAME) + text(x + 42, y + 16, note, **SMALL)
    out += words(x, 212, ("corner = middle", "  ± size × right", "  ± size × up"), 18, size=13, fill=PURPLE, weight=600)
    return svg(COLUMN, 318, out)


def shaft_levels():
    """Show the four levels of the image of a shaft with their opacities."""
    out = '<rect width="350" height="275" rx="9" fill="#20284a"/>'
    x = 20
    for level, (size, opacity) in enumerate(((108, 0), (62, 120), (38, 121), (22, 0))):
        y = 160 - size
        out += f'<rect x="{x}" y="{y}" width="{size}" height="{size}" rx="3" fill="{WHITE}" fill-opacity="{opacity / 255:.2f}" stroke="{WHITE}" stroke-width="1.4"' + (' stroke-dasharray="4 4"' if not opacity else "") + "/>"
        out += text(x + size / 2, 190, str(opacity), 19, WHITE, MONO, 700, "middle") + text(x + size / 2, 212, f"level {level}", 11.5, "#b9adfa", MONO, 500, "middle")
        x += size + (22, 24, 34, 0)[level]
    return svg(350, 275, out)


# Chapter 32


def nine_parts():
    """Cut a small box into nine parts and put them around a large one."""
    out, cuts = "", (0, 10, 22, 32)

    def piece(x, y, xs, ys, size, color, i, j):
        left, top = x + xs[i], y + ys[j]
        wide, tall = xs[i + 1] - xs[i], ys[j + 1] - ys[j]
        return f'<rect x="{left}" y="{top}" width="{wide}" height="{tall}" fill="{color}" stroke="{WHITE}" stroke-width="1.6"/>'

    def sheet(x, y, xs, ys, radius):
        """Draw the box, the parts above it and the light edge."""
        name = f"nine{round(x)}"
        wide, tall = xs[3], ys[3]
        body = "".join(
            piece(x, y, xs, ys, wide, (RED if i % 2 == 0 and j % 2 == 0 else LIGHT if i == 1 and j == 1 else PURPLE), i, j)
            for j in range(3)
            for i in range(3)
        )
        return (
            f'<defs><clipPath id="{name}"><rect x="{x}" y="{y}" width="{wide}" height="{tall}" rx="{radius}"/></clipPath></defs>'
            f'<g clip-path="url(#{name})">{body}</g>'
        )

    small = [c * 4.4 for c in cuts]
    out += sheet(10, 46, small, small, 34)
    across, down = [0, 44, 416, 460], [0, 44, 97, 141]
    out += sheet(286, 46, across, down, 34)
    out += arrow([(172, 116), (264, 116)], INK, 2)
    out += text(10, 28, "32 × 32 texels", **NAME) + text(286, 28, "A box of any size", **NAME)
    y = 226
    for x, color, words_ in ((10, RED, "The corners keep their size."), (250, PURPLE, "The sides become longer."), (468, LIGHT, "The middle fills the rest.")):
        out += f'<rect x="{x}" y="{y - 11}" width="13" height="13" rx="2" fill="{color}"/>' + text(x + 21, y, words_, **SMALL)
    return svg(COLUMN, 240, out)


# Chapter 33


def woods_line():
    """Show the measured time of each GPU job in the woods, in four rows of 10 ms."""
    inks = {
        "Sky": "#8a7bf0", "Ground and walls": "#0a84a5", "Plants": "#3aa17e", "Soft edges": "#0a84a5", "Not in view": "#c9c4d8", "Rusl": "#c97a12",
        "Link": RED, "Grass": "#3aa17e", "Shadows": INK, "Bloom": "#e8a33a", "Interface": PURPLE, "Clear": GRAY, "Transfer": GRAY,
    }
    jobs = [entry.split(",") for entry in (Path(__file__).parent / "woods.csv").read_text().splitlines()[1:]]
    left, scale, high, pitch = 46, (WIDE - 50) / 10, 34, 86
    out, now, runs = "", 0.0, []
    for name, time in jobs:
        end = now + float(time)
        if not runs or runs[-1][0] != name:
            runs.append([name, now, end])
        runs[-1][2] = end
        while now < end - 1e-9:  # Cut a job at the end of a row.
            row = int(now / 10 + 1e-9)
            stop = min(end, 10 * (row + 1))
            x, wide = left + (now - 10 * row) * scale, (stop - now) * scale
            out += f'<rect x="{number(x)}" y="{30 + pitch * row}" width="{number(max(wide - 0.9, 0.5))}" height="{high}" fill="{inks[name]}"/>'
            now = stop
    for row in range(4):
        out += text(left - 10, 30 + pitch * row + 22, f"{10 * row}", 13, GRAY, MONO, 500, "end")
    out += text(left - 10, 16, "ms", 13, GRAY, MONO, 500, "end")
    longest = {name: max(e - s for n, s, e in runs if n == name) for name in inks}
    for name, start, end in runs:
        if end - start < longest[name]:  # One label for each group.
            continue
        row = int((start + 1e-6) / 10)
        part = min(end, 10 * (row + 1)) - start
        if end > 10 * (row + 1) and end - 10 * (row + 1) > part:  # Name the longer part of a cut group.
            start, row = 10 * (row + 1), row + 1
            part = min(end, 10 * (row + 1)) - start
        x, y = left + (start - 10 * row) * scale, 30 + pitch * row
        size = len(name) * 7.4
        if part * scale > size:
            out += text(x, y - 8, name, 13, INK, SANS, 600)
        else:
            middle = x + part * scale / 2
            out += line([(middle, y + high + 2), (middle, y + high + 10)], GRAY, 1.2)
            out += text(max(middle, left + size / 2), y + high + 23, name, 12.5, GRAY, SANS, 500, "middle")
    return svg(WIDE, 30 + pitch * 4 - 14, out)


def cost_seen():
    """Compare the cost of 56 groups of draws with the pixels that the player sees."""
    inks = {"world": ("World", "#0a84a5"), "people": ("People and their shadows", RED), "sky": ("Sky", "#8a7bf0")}
    names = {  # The shift of each name from its point, and its anchor.
        "Dusk/Shadows": (12, 5, "start"), "Dusk/Copies for water": (12, 5, "start"), "Woods/Sky": (12, 6, "start"), "Castle/Meshes not in view": (12, 5, "start"),
        "Village/Four far persons": (0, -13, "middle"), "Spring/Shadows": (0, -13, "middle"), "Village/Shadows": (-12, 5, "end"), "Woods/Shadows": (-12, 5, "end"),
        "Spring/Link, Ilia, Epona": (12, 2, "start"), "Woods/Link": (12, 15, "start"), "Dusk/Link": (12, 5, "start"), "Spring/Far trees": (12, 5, "start"), "Spring/Near leaves": (0, -13, "middle"),
        "Dusk/Far leaves": (-12, 5, "end"), "Castle/Castle": (-12, 9, "end"), "Dusk/Rusl": (0, -13, "middle"), "Village/World": (-12, 5, "end"), "Village/Epona": (0, -13, "middle"),
        "Woods/Ground": (12, 5, "start"), "Castle/Sky": (0, -13, "middle"), "Dusk/Near trees": (0, -13, "middle"),
    }
    zero = 0.5  # Points without a pixel stand to the left of the scale.
    place = lambda seen: math.log10(seen) if seen else zero
    marks = [(zero, "0")] + [(k, f"{10 ** k:,}") for k in range(1, 6)]
    out, at = chart(44, 34, WIDE - 150, 370, (0.3, 5, marks), (0, 13, [(k, f"{k}") for k in range(0, 13, 2)]), ("Pixels that the player sees", "ms"))
    x = at(0.74, 0)[0]
    out += box(x - 4, 400, 8, 8, WHITE) + line([(x - 7, 410), (x - 1, 398)], GRAY, 1.4) + line([(x + 1, 410), (x + 7, 398)], GRAY, 1.4)
    rows = list(csv.DictReader((Path(__file__).parent / "groups.csv").open()))
    for ring in (True, False):  # All rings first, thus no ring covers a point.
        for r in rows:
            px, py = at(place(int(r["seen"])), float(r["ms"]))
            out += dot(px, py, 8, WHITE) if ring else dot(px, py, 6, inks[r["type"]][1])
    for r in rows:
        name = f"{r['frame']}/{r['group']}"
        if name in names:
            dx, dy, anchor = names[name]
            px, py = at(place(int(r["seen"])), float(r["ms"]))
            out += text(px + dx, py + dy, f"{r['group']} ({r['frame']})", 12.5, INK, SANS, 600, anchor)
    x = 330
    for name, color in inks.values():
        out += dot(x, 12, 6, color) + text(x + 13, 17, name, 14, INK, SANS, 600)
        x += 60 + 8.2 * len(name)
    return svg(WIDE, 450, out)


# Chapter 36


def find_fault():
    """Show the question that divides all searches: does the software show the fault?"""

    def step(x, y, name, notes, fill):
        ink = INK if fill == SOFT else WHITE
        note = INK if fill == SOFT else "#e6deff"
        return box(x, y, 218, 84, fill, r=4) + text(x + 16, y + 28, name, 15, ink, SANS, 700) + words(x + 16, y + 50, notes, 18, size=13, fill=note, font=SANS, weight=400)

    out, up, low = "", 4, 132
    out += step(0, 68, "Save the frame", ["lists, memory and", "the picture of the LCD"], SOFT) + step(250, 68, "Draw it again", ["with the software", "PICA200"], SOFT)
    out += arrow([(221, 110), (246, 110)], RED, 2)
    middle = [(486, 110), (536, 60), (586, 110), (536, 160)]
    out += arrow([(471, 110), (483, 110)], RED, 2) + shape(middle, RED) + text(536, 107, "Same", 13.5, WHITE, SANS, 700, "middle") + text(536, 123, "fault?", 13.5, WHITE, SANS, 700, "middle")
    for y, side, answer, one, two in (
        (up, 60, "Yes", ("Look in the list", ["Find the draw, then the", "stage or the texture."]), ("Correct the game", ["the program or", "the data"])),
        (low, 160, "No", ("Look in the chip", ["Write a small test", "for the console."]), ("Correct the software", ["Then it shows this", "fault too."])),
    ):
        edge = y + 42
        out += arrow([(536, side), (536, edge), (636, edge)], RED, 2) + text(592, edge - 9, answer, 14, RED, SANS, 700, "middle")
        out += step(640, y, *one, PURPLE) + arrow([(861, edge), (886, edge)], RED, 2) + step(890, y, *two, INK)
    return svg(WIDE, 220, out)


def search_halves():
    """Show the search for one triangle of 38,546: 5 pictures find the draw and 12 more find the triangle."""

    def halves(count, target):
        low, high, rows = 0, count, []
        while high - low > 1:
            middle = (low + high + 1) // 2
            rows.append((low, middle, high, target <= middle))
            low, high = (low, middle) if target <= middle else (middle, high)
        return rows

    out, wide, pitch = "", 512, 27
    for x, count, target, name, most in ((0, 37, 33, "37 draws", 5), (WIDE - wide, 6584, 2017, "6,584 triangles of draw 33", 7)):
        rows, at = halves(count, target), lambda n: x + n / count * wide
        out += text(x, 16, name, **NAME)
        for n, (low, middle, high, there) in enumerate(rows[:most]):
            y = 30 + n * pitch
            out += box(x, y, wide, 19, "#f3f0fd", r=2) + box(at(0), y, at(middle) - x, 19, SOFT, r=2)
            a, b = (low, middle) if there else (middle, high)
            out += box(at(a), y, max(at(b) - at(a), 2.5), 19, PURPLE, r=2) + line([(at(middle), y - 3), (at(middle), y + 22)], RED, 2)
        y = 30 + min(len(rows), most) * pitch
        rest = len(rows) - most
        out += text(x, y + 14, f"Picture {len(rows)}: draw 33" if rest <= 0 else f"{rest} more pictures: triangle 2,017", 13.5, INK, SANS, 600)
    y = 30 + 7 * pitch + 38
    for x, fill, name in ((0, SOFT, "The picture has these parts"), (260, PURPLE, "The fault is in these parts")):
        out += box(x, y - 11, 22, 13, fill, r=2) + text(x + 30, y, name, **SMALL)
    out += line([(522, y - 13), (522, y + 4)], RED, 2) + text(532, y, "The last part of the picture", **SMALL)
    return svg(WIDE, y + 8, out)


FAULTS = [  # Name, chapter, and the share of the pixels that agree with the reference: before and after.
    ("Dark lines of a portal *", 30, 19.6, 75.0), ("Golden barrier without lines", 30, 39.4, 83.3), ("Hard points on far water *", 29, 40.5, 86.0), ("Discs that are almost not there", 31, 43.7, 97.2),
    ("Lake without its light", 29, 48.6, 95.2), ("Brown soil *", 36, 51.2, 83.1), ("Streaks on the ground *", 36, 54.5, 88.0), ("Pale skin", 30, 54.7, 88.4),
    ("White stream", 29, 56.9, 86.4), ("Hard, weak glow", 26, 60.9, 93.4), ("Shaft with a hard edge", 31, 64.8, 88.6), ("Sharp background", 28, 79.6, 99.0),
    ("Boulder without a shadow", 25, 89.1, 93.2), ("Moss without haze", 21, 94.1, 98.0), ("Spikes on far trees", 36, 96.1, 99.1),
]


def faults_alike():
    """Compare 15 faults of one game before and after the correction."""
    left, right, top, pitch = 250, WIDE - 112, 52, 25.5
    at = lambda share: left + share / 100 * (right - left)
    high, out = top + len(FAULTS) * pitch, ""
    for share in range(0, 101, 20):
        out += line([(at(share), top - 8), (at(share), high - 6)], LINE, 1) + text(at(share), high + 14, f"{share} %", 13, GRAY, weight=400, anchor="middle")
    out += text(WIDE, top - 16, "Chapter", anchor="end", **SMALL)
    for n, (name, chapter, before, after) in enumerate(FAULTS):
        y = top + 7 + n * pitch
        out += text(left - 14, y + 5, name, 13.5, INK, SANS, 500, "end") + text(WIDE, y + 5, str(chapter), 13, GRAY, weight=400, anchor="end")
        out += line([(at(before), y), (at(after), y)], LIGHT, 4)
        for share, fill in ((before, RED), (after, PURPLE)):
            out += dot(at(share), y, 7.5, WHITE) + dot(at(share), y, 5.8, fill)
        out += box(at(before) - 45, y - 7, 33, 14) + text(at(before) - 13, y + 4.5, f"{before:.1f}", 12.5, GRAY, weight=400, anchor="end")
        out += box(at(after) + 12, y - 7, 33, 14) + text(at(after) + 13, y + 4.5, f"{after:.1f}", 12.5, INK)
    for x, fill, name in ((left, RED, "Before the correction"), (left + 190, PURPLE, "After it")):
        out += dot(x + 6, 15, 5.8, fill) + text(x + 20, 20, name, 14, INK, SANS, 600)
    return svg(WIDE, high + 22, out)


DRAWINGS = {
    "fog-curves": fog_curves, "fog-round": fog_round, "air-colors": air_colors,
    "toon-coordinate": toon_coordinate, "four-lights": four_lights, "mark-rays": mark_rays, "shadow-moves": shadow_moves,
    "corner-mean": corner_mean, "depth-ranges": depth_ranges,
    "focus-taps": focus_taps, "focus-ramp": focus_ramp,
    "shine-lines": shine_lines, "lake-ranges": lake_ranges, "sea-gap": sea_gap,
    "read-through": read_through, "facing-square": facing_square,
    "shaft-levels": shaft_levels,
    "nine-parts": nine_parts,
    "woods-line": woods_line,
    "cost-seen": cost_seen,
    "find-fault": find_fault, "search-halves": search_halves, "faults-alike": faults_alike,
}
