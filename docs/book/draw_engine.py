"""The diagrams of Part II."""

from flat import *

VIOLET, SOFT, FAINT = "#7a69df", "#cbc3fb", "#ded8fd"


# Chapter 11


def engine_map():
    """Show the four units of the engine and the buffers between them."""
    units = [
        ("Game thread", ["beginStep()", "mesh(), batch()", "endStep()"]), ("Worker thread", ["tests the view", "writes commands", "fills the cache"]),
        ("GPU", ["draws", "copies", "moves the picture"]), ("LCD", ["reads one buffer", "60 pictures", "each second"]),
    ]
    stores = [("3 records", "1,536 KiB each", 3), ("4 lists", "640 KiB each", 4), ("3 LCD buffers", "281 KiB each", 3)]
    out, wide, gap = "", 164, (WIDE - 4 * 164) / 3
    for n, (name, work) in enumerate(units):
        x = n * (wide + gap)
        out += box(x, 6, wide, 118, PURPLE if n < 3 else INK, r=4) + text(x + 16, 38, name, 15.5, WHITE, SANS, 700)
        out += words(x + 16, 64, work, 19, size=13, fill="#dcd6fa", font=SANS, weight=400)
    for n, (name, size, count) in enumerate(stores):
        x = wide + gap / 2 + n * (wide + gap)
        for k in range(count):
            out += plane(x, 78 - 15 * k, 1.9, 1.15, RED if k == count - 1 else [LIGHT, SOFT, FAINT][k % 3], DARKRED if k == count - 1 else VIOLET, 5)
        out += arrow([(x - gap / 2 + 5, 65), (x - 52, 65)], INK, 1.8) + arrow([(x + 52, 65), (x + gap / 2 - 4, 65)], INK, 1.8)
        out += text(x, 138, name, anchor="middle", **NAME) + text(x, 156, size, anchor="middle", **SMALL)
    return svg(WIDE, 162, out)


def step_memory():
    """Show the record of a real scene. The two ends grow into the free part."""
    whole, entries, corners = 1536 * 1024, 9328, 235744
    left, right = COLUMN * entries / whole, COLUMN * (1 - corners / whole)
    out = box(0, 34, COLUMN, 46, "#f3f0fd", LINE, 3) + box(0, 34, left, 46, RED, r=1) + box(right, 34, COLUMN - right, 46, PURPLE, r=3)
    out += arrow([(left + 8, 57), (left + 74, 57)], RED, 2) + arrow([(right - 8, 57), (right - 74, 57)], PURPLE, 2)
    out += text(COLUMN / 2, 62, "Free", anchor="middle", **SMALL)
    out += line([(2, 34), (2, 18), (12, 18)], RED, 1.4) + text(18, 22, "Entries, matrices, surfaces: 9 KiB", 13.5, INK, SANS, 600)
    out += text(COLUMN, 22, "Vertices: 230 KiB", 13.5, INK, SANS, 600, "end")
    out += text(0, 100, "Low end", **SMALL) + text(COLUMN, 100, "High end", anchor="end", **SMALL)
    return svg(COLUMN, 106, out)


# Chapter 12


def triangle_space():
    """Show the triangle of the example in the space of the GPU and on the screen."""
    corners = [(0.48 * math.sin(a), 0.8 * math.cos(a)) for a in (0, 2.0943951, 4.1887902)]
    paint, names = ["#ff2020", "#20c040", "#2040ff"], ["A", "B", "C"]
    side, x0, y0 = 232, 30, 20
    out = box(x0, y0, side, side, PALE, LIGHT, 0)
    space = [(x0 + (x + 1) / 2 * side, y0 + (1 - y) / 2 * side) for x, y in corners]
    out += line([(x0 + side / 2, y0), (x0 + side / 2, y0 + side)], LINE, 1) + line([(x0, y0 + side / 2), (x0 + side, y0 + side / 2)], LINE, 1)
    out += shape(space, "#cfc6fb", PURPLE, 1.8)
    out += text(x0 - 8, y0 + 10, "1", 13, GRAY, anchor="end") + text(x0 - 8, y0 + side, "−1", 13, GRAY, anchor="end") + text(x0 + side, y0 + side + 18, "1", 13, GRAY, anchor="end")
    wide, high, x1, y1 = 386.7, 232, COLUMN - 386.7, 20
    out += box(x1, y1, wide, high, "#101526", r=0)
    screen = [(x1 + (x + 1) / 2 * wide, y1 + (1 - y) / 2 * high) for x, y in corners]
    out += shape(screen, "#4b3fa3", LIGHT, 1.8)
    out += text(x1, y1 + high + 18, "0", 13, GRAY) + text(x1 + wide, y1 + high + 18, "400", 13, GRAY, anchor="end")
    out += text(x1 + wide / 2, y1 + high + 18, "pixels", anchor="middle", **SMALL)
    out += arrow([(x0 + side + 18, 136), (x1 - 40, 136)], RED, 2.4)
    for points, ink in ((space, INK), (screen, WHITE)):
        for (x, y), fill, name in zip(points, paint, names):
            out += dot(x, y, 6, fill) + text(x + (-14 if name == "C" else 14), y + 5, name, 14, ink, anchor="end" if name == "C" else "start")
    return svg(COLUMN, 274, out)


# Chapter 13


def cube_corners():
    """Show the cube of the example with 8 places, then its faces with 4 vertices each."""
    top, left, right = "#ffe070", "#ff7858", "#48c8ff"

    def face(points, x, y, fill, more=0.0):
        p = move([spot(*at) for at in points], x, y)
        return shape(p, fill, WHITE, 1.4) + "".join(dot(px, py, 4.6, INK) for px, py in p)

    s = 1.3
    a = [(-s, -s, 2 * s), (-s, s, 2 * s), (s, s, 2 * s), (s, -s, 2 * s)]
    b = [(-s, -s, 0), (-s, -s, 2 * s), (s, -s, 2 * s), (s, -s, 0)]
    c = [(s, -s, 0), (s, -s, 2 * s), (s, s, 2 * s), (s, s, 0)]
    out = grid(150, 150, 150, 120) + face(a, 150, 178, top) + face(b, 150, 178, left) + face(c, 150, 178, right)
    out += arrow([(292, 140), (352, 140)], RED, 2.4)
    x, y = 530, 178
    out += grid(x, 140, 210, 130) + face(a, x, y - 28, top) + face(b, x - 36, y + 8, left) + face(c, x + 36, y + 8, right)
    out += text(150, 266, "8 places", anchor="middle", **NAME) + text(x, 266, "3 of the 6 faces, 4 vertices each", anchor="middle", **NAME)
    for corner, name in (((-s, -s, 0), "(0, 0)"), ((-s, -s, 2 * s), "(0, 1)")):
        fx, fy = move([spot(*corner)], x - 36, y + 8)[0]
        out += text(fx - 11, fy + 5, name, 12.5, GRAY, weight=400, anchor="end")
    return svg(COLUMN, 272, out)


def depth_curve():
    """Show the depth of each distance for the camera of the cube."""
    left, low, wide, high = 46, 200, COLUMN - 170, 176
    at = lambda d: (left + (d - 1) / 9 * wide, low - (10 / d - 1) / 9 * high)
    out = ""
    for value in (0, 0.5, 1):
        y = low - value * high
        out += line([(left, y), (left + wide, y)], LINE, 1) + text(left - 10, y + 5, f"{value:g}", 13, GRAY, weight=400, anchor="end")
    for d in range(1, 11):
        out += text(at(d)[0], low + 20, str(d), 13, GRAY, weight=400, anchor="middle")
    out += line([at(1 + n * 0.1) for n in range(91)], PURPLE, 3)
    for d, name, right, up in ((1, "near plane", 34, -20), (3.284, "nearest corner of the cube", 14, 30), (10, "far plane", 14, 0)):
        x, y = at(d)
        if up > 0:
            out += line([(x, y - 8), (x, y - up), (x + 8, y - up)], RED, 1.3)
        out += dot(x, y, 6, RED) + text(x + right, y + 5 - up, name, 13.5, INK, SANS, 600)
        out += text(x + right + 8 + len(name) * 6.9, y + 5 - up, f"{(10 / d - 1) / 9:.3g}", 13, GRAY, weight=400)
    out += text(0, 12, "Depth", **SMALL) + text(left + wide / 2, low + 40, "Distance from the camera", anchor="middle", **SMALL)
    return svg(COLUMN, 244, out)


# Chapter 14


def look_surface():
    """Show the three parts of a material and what each part sets."""
    parts = [
        ("Look", "how to calculate", ["six combiner stages", "source of each coordinate", "which color is a constant"], PURPLE),
        ("Surface", "with what", ["the look", "three images and matrices", "colors, lights, fog"], VIOLET),
        ("Pixel state", "what to keep", ["alpha and depth tests", "blend factors", "culling and marks"], INK),
    ]
    out, step = "", WIDE / 3
    for n, (name, note, lines, fill) in enumerate(parts):
        x = n * step
        out += box(x, 4, step - 40, 124, fill, r=4) + text(x + 18, 36, name, 18, WHITE, SANS, 700)
        out += text(x + step - 58, 36, note, 13, "#dcd6fa", SANS, 400, "end")
        out += words(x + 18, 66, lines, 22, size=14, fill=WHITE, font=SANS, weight=500)
        if n:
            out += arrow([(x - 34, 66), (x - 6, 66)], RED, 2)
    return svg(WIDE, 132, out)


# Chapter 15


def model_file():
    """Show the order of the parts of a model file."""
    cpu = [("Model", 64, RED), ("Joints", 74, VIOLET), ("Shapes", 78, VIOLET), ("Groups", 78, VIOLET), ("Matrix table", 78, VIOLET), ("Clusters", 84, VIOLET), ("Materials", 90, VIOLET), ("Looks", 74, VIOLET), ("Images", 74, VIOLET)]
    gpu = [("Vertices", 150), ("Indices", 90), ("Texels", 172)]
    out, x, places = "", 0, {}
    for name, w, fill in cpu:
        out += box(x, 40, w - 2, 50, fill, r=2)
        out += "".join(text(x + (w - 2) / 2, 70 + (k - (len(name.split()) - 1) / 2) * 15, part, 12.5, WHITE, SANS, 600, "middle") for k, part in enumerate(name.split()))
        places[name], x = x + w / 2, x + w
    edge = x
    for n, (name, w) in enumerate(gpu):
        out += box(x + 2, 40, w - 2, 50, [INK, "#3a3566", "#4d4880"][n], r=2) + text(x + w / 2, 70, name, 13.5, WHITE, SANS, 600, "middle")
        places[name], x = x + w / 2, x + w

    def jump(a, b, side, depth):
        """Draw an offset from one record to the next."""
        y, far = (40, 40 - depth) if side else (90, 90 + depth)
        return arrow([(places[a], y), (places[a], far), (places[b], far), (places[b], y + (-1 if side else 1))], RED if a == "Model" else GRAY, 1.5)

    out += jump("Model", "Shapes", 1, 20)
    out += jump("Shapes", "Groups", 0, 14) + jump("Shapes", "Clusters", 0, 26) + jump("Shapes", "Vertices", 0, 38)
    out += jump("Materials", "Looks", 1, 12) + jump("Images", "Texels", 1, 22)
    out += line([(0, 146), (edge - 6, 146)], VIOLET, 3) + line([(edge + 4, 146), (WIDE, 146)], INK, 3)
    out += text(0, 166, "The processor reads these records.", **NAME) + text(edge + 4, 166, "The GPU reads this part. It starts at gpuStart.", **NAME)
    return svg(WIDE, 174, out)


def vertex_layouts():
    """Show the bytes of the vertex types."""
    names = {"P": ("position", PURPLE), "M": ("movement", RED), "N": ("normal, matrix", RED), "T": ("s, t", LIGHT), "U": ("s1, t1", SOFT), "C": ("color", INK)}
    rows = [
        ("PlainVertex", [("P", 12), ("C", 4)]), ("Vertex", [("P", 12), ("T", 8), ("C", 4)]), ("MovingVertex", [("P", 12), ("M", 8), ("T", 8), ("C", 4)]),
        ("MovingVertex2", [("P", 12), ("M", 8), ("T", 8), ("U", 8), ("C", 4)]), ("Model, small", [("P", 12), ("N", 8), ("T", 4)]), ("Model, largest", [("P", 12), ("N", 8), ("T", 8), ("U", 8), ("C", 4)]),
    ]
    left, out = 150, ""
    unit = (COLUMN - left - 62) / 40
    for n in range(0, 41, 4):
        x = left + n * unit
        out += line([(x, 20), (x, 24 + len(rows) * 38)], LINE, 1) + text(x, 12, str(n), 12, GRAY, weight=400, anchor="middle")
    for r, (name, fields) in enumerate(rows):
        x, y = left, 28 + r * 38
        out += text(0, y + 19, name, 13.5, INK, SANS, 600)
        for key, size in fields:
            label, fill = names[key]
            out += box(x + 1, y, size * unit - 2, 28, fill, r=2)
            light = fill in (LIGHT, SOFT)
            if len(label) * 7.2 < size * unit:
                out += text(x + size * unit / 2, y + 19, label, 12.5, INK if light else WHITE, SANS, 600, "middle")
            x += size * unit
        out += text(x + 10, y + 19, f"{sum(s for _, s in fields)} B", 13, GRAY, weight=400)
    return svg(COLUMN, 28 + len(rows) * 38, out)


# Chapter 16


def clusters():
    """Show a field of 8 x 5 clusters from above and the clusters that a camera needs."""
    size, x0, y0 = 46, 96, 4
    eye, spread, facing = (-1.3, 3.6), 0.46, -0.13
    sides = [facing - spread, facing + spread]
    normals = [(-math.sin(sides[0]), math.cos(sides[0])), (math.sin(sides[1]), -math.cos(sides[1]))]

    def away(plane_, p):
        return (p[0] - eye[0]) * plane_[0] + (p[1] - eye[1]) * plane_[1]

    def state(a, b, w, h):
        corners = [(a, b), (a + w, b), (a, b + h), (a + w, b + h)]
        found = 2
        for plane_ in normals:
            values = [away(plane_, p) for p in corners]
            if max(values) < 0:
                return 0
            if min(values) < 0:
                found = 1
        return found

    out, drawn = "", 0
    for b in range(5):
        for a in range(8):
            kind = state(a, b, 1, 1)
            x, y = x0 + a * size, y0 + b * size
            if kind == 1:
                for k in range(4):  # The four runs of a cluster.
                    seen = state(a, b + k / 4, 1, 0.25)
                    out += box(x + 1, y + k * size / 4 + 0.6, size - 2, size / 4 - 1.2, LIGHT if seen else "#efebfc", r=1)
            else:
                out += box(x + 1, y + 1, size - 2, size - 2, PURPLE if kind else "#efebfc", r=2)
            drawn += kind > 0
    ex, ey = x0 + eye[0] * size, y0 + eye[1] * size
    for angle in sides:
        out += line([(ex, ey), (ex + 9.6 * size * math.cos(angle), ey + 9.6 * size * math.sin(angle))], RED, 2)
    clip = f'<defs><clipPath id="field"><rect x="0" y="0" width="{x0 + 8 * size + 8}" height="{5 * size + 8}"/></clipPath></defs>'
    out = f'{clip}<g clip-path="url(#field)">{out}</g>' + dot(ex, ey, 7, RED) + text(ex - 4, ey + 24, "camera", anchor="middle", **SMALL)
    x = x0 + 8 * size + 34
    for n, (fill, name, note) in enumerate([(PURPLE, "Fully in the view", "one test"), (LIGHT, "On the edge", "test four runs"), ("#efebfc", "Not in the view", "no commands")]):
        out += box(x, 32 + n * 56, 16, 16, fill, LINE if n == 2 else None, 2) + text(x + 28, 45 + n * 56, name, **NAME) + text(x + 28, 63 + n * 56, note, **SMALL)
    return svg(COLUMN, 5 * size + 8, out)


# The words that each draw of the island scene writes: 38 numbers for each group of registers.
# The last column ends the list. build-book has the program that counts them.
ISLAND_WORDS = {
    "Vertex program": "576 0*2 4 0*2 4 2 0*20 4 0*5 4 0*3",
    "Vertex format": "114 14 2*4 14*2 2*18 26 2 14 2*9",
    "Constants": "50 32 16 60 0*2 48 16 0*18 20 0 68 0*5 32 0*3",
    "Matrices": "16*37 0",
    "Stages": "42 6*2 26 0*2 18 24 6 0*17 2*2 26 0*5 24 0*3",
    "Textures": "8 0 12 26 4*2 14 10 2 0*19 16 8 6*3 0 14 0*3",
    "Pixel state": "34 14 10 12 0*2 4 10 16 6*17 16 14*2 0*9",
    "Target, window": "50 32 4*2 0*3 4*2 0*17 4*3 0*8 8",
    "Draw": "30*37 0",
}


def state_words():
    """Show what each draw of a scene writes. A dark cell has many words."""
    rows = {name: [int(value) for run in line_.split() for value in [run.split("*")[0]] * int((run + "*1").split("*")[1])] for name, line_ in ISLAND_WORDS.items()}
    left, out, columns = 150, "", 37
    cell = (WIDE - left - 78) / columns
    tone = lambda v: "#f3f0fd" if not v else ["#d5cdfc", "#b0a4fa", "#8a7bf0", "#5442b9", "#362483"][min(4, sum(v > limit for limit in (4, 12, 24, 60)))]
    for r, (name, values) in enumerate(rows.items()):
        y = 26 + r * 27
        out += text(0, y + 17, name, 13.5, INK, SANS, 600)
        for n in range(columns):
            out += box(left + n * cell, y, cell - 2, 24, tone(values[n]), r=2)
        out += text(WIDE, y + 17, f"{sum(values):,}", 13, GRAY, weight=400, anchor="end")
    for n in range(0, columns, 4):
        out += text(left + n * cell + cell / 2 - 1, 15, str(n), 12, GRAY, weight=400, anchor="middle")
    out += text(0, 15, "Draw", **SMALL) + text(WIDE, 15, "Words", anchor="end", **SMALL)
    y, x = 26 + len(rows) * 27 + 16, left
    for fill, name in zip(["#f3f0fd", "#d5cdfc", "#b0a4fa", "#8a7bf0", "#5442b9", "#362483"], ["0", "1 to 4", "5 to 12", "13 to 24", "25 to 60", "more"]):
        out += box(x, y, 14, 14, fill, r=2) + text(x + 21, y + 12, name, **SMALL)
        x += 52 + len(name) * 7
    return svg(WIDE, y + 18, out)


# Chapter 17


def job_line():
    """Show the jobs of two pictures and the interrupts between them."""
    out, scale, left = "", 27, 96
    jobs = [("load", 0.5, 0.6, INK), ("list", 1.1, 8.2, PURPLE), ("transfer", 9.3, 0.6, RED), ("list", 9.9, 9.1, PURPLE), ("transfer", 19.0, 0.6, RED)]
    for ms, length in ((0, 16.7), (16.7, 16.7)):
        x = left + ms * scale
        out += line([(x, 18), (x, 178)], GRAY, 1.2, "5 5") + text(x, 12, f"{ms:g} ms" if ms else "0", 12, GRAY, weight=400, anchor="middle")
    out += line([(left + 33.4 * scale, 18), (left + 33.4 * scale, 178)], GRAY, 1.2, "5 5") + text(left + 33.4 * scale, 12, "33.4 ms", 12, GRAY, weight=400, anchor="middle")
    out += text(0, 52, "JOBS", **TAG) + text(0, 106, "INTERRUPTS", 11.5, PURPLE) + text(0, 160, "LCD", **TAG)
    for n, (name, start, length, fill) in enumerate(jobs):
        x, w = left + start * scale, length * scale
        out += box(x, 30, w - 1.5, 36, fill, r=3)
        if w > 60:
            out += text(x + w / 2, 53, f"{name} {'N' if n < 2 else 'N + 1'}", 13, WHITE, SANS, 600, "middle")
        out += line([(x + w, 66), (x + w, 92)], LINE, 1.2) + shape([(x + w - 7, 101), (x + w, 94), (x + w + 7, 101), (x + w, 108)], fill)
    for ms in (0, 16.7, 33.4):
        out += dot(left + ms * scale, 101, 5, GRAY)
    x = left + 24.5 * scale
    out += shape([(x - 7, 101), (x, 94), (x + 7, 101), (x, 108)], PURPLE) + text(x + 14, 106, "end of a job", **SMALL) + dot(x + 120, 101, 5, GRAY) + text(x + 132, 106, "refresh", **SMALL)
    out += box(left, 138, 16.7 * scale - 2, 34, "#eeeaf9", r=3) + text(left + 8.35 * scale, 160, "N − 1", 13, INK, SANS, 600, "middle")
    out += box(left + 16.7 * scale, 138, 16.7 * scale - 2, 34, LIGHT, r=3) + text(left + 25 * scale, 160, "N", 13, INK, SANS, 600, "middle")
    return svg(WIDE, 182, out)


def lcd_buffers():
    """Show the states of the three LCD buffers."""
    names = [("Free", "no picture", SOFT), ("Fill", "the transfer writes it", RED), ("Ready", "waits for the LCD", VIOLET), ("Next", "the LCD has its address", PURPLE), ("Shown", "the LCD reads it", INK)]
    out, step = "", (COLUMN + 24) / 5
    for n, (name, note, fill) in enumerate(names):
        x = n * step
        out += box(x, 24, step - 24, 48, fill, r=4) + text(x + (step - 24) / 2, 53, name, 15, INK if n == 0 else WHITE, SANS, 700, "middle")
        out += words(x + (step - 24) / 2, 92, [note] if len(note) < 18 else [note[: note.rfind(" ", 0, 18)], note[note.rfind(" ", 0, 18) + 1 :]], 16, anchor="middle", **SMALL)
        if n:
            out += arrow([(x - 22, 48), (x - 3, 48)], RED, 2)
    last = 4 * step + (step - 24) / 2
    out += arrow([(last, 22), (last, 8), ((step - 24) / 2, 8), ((step - 24) / 2, 22)], GRAY, 1.6)
    return svg(COLUMN, 114, out)


# Chapter 18


def middle_axes():
    """Show the mean of two turned axes and its correction."""
    out, size = "", 116
    turn = math.radians(78)
    panels = [("Two poses of an axis", 0), ("The mean is too short", 1), ("Correct the length", 2)]
    for n, (name, kind) in enumerate(panels):
        x, y = 60 + n * 264, 150
        first, last = (1, 0), (math.cos(turn), math.sin(turn))
        mean = ((first[0] + last[0]) / 2, (first[1] + last[1]) / 2)
        length = math.hypot(*mean)
        point = lambda v, s=size: (x + v[0] * s, y - v[1] * s)
        arc = [point((math.cos(turn * k / 24), math.sin(turn * k / 24))) for k in range(25)]
        out += line(arc, LINE, 1.6)
        for v, label in ((first, "step N − 1"), (last, "step N")):
            out += arrow([(x, y), point(v)], LIGHT if kind else PURPLE, 2.4)
        if kind == 0:
            out += text(point(first)[0], y + 20, "step N − 1", 13, GRAY, SANS, 400, "end") + text(point(last)[0] - 10, point(last)[1] + 8, "step N", 13, GRAY, SANS, 400, "end")
        if kind == 1:
            out += line([point(first), point(last)], RED, 1.6, "5 4") + arrow([(x, y), point(mean)], RED, 2.8) + text(x + mean[0] * size * 0.5, y - mean[1] * size * 0.5 - 18, f"{length:.2f}", 14, RED, anchor="middle")
        if kind == 2:
            out += arrow([(x, y), point((mean[0] / length, mean[1] / length))], RED, 2.8) + text(point(mean)[0] + 22, point(mean)[1] - 30, "1.00", 14, RED)
        out += dot(x, y, 5) + text(x - 8, y + 46, name, **NAME)
    return svg(COLUMN, 204, out)


def cadence_rule():
    """Show the three limits of the rule for one or two pictures."""
    left, wide, out = 0, COLUMN, ""
    at = lambda ms: left + (ms - 10) / 16 * wide
    spans = [(10, 14, "Six steps: change to two pictures", PURPLE), (14, 15.8, "No change", SOFT), (15.8, 21, "Two steps: change to one picture", VIOLET), (21, 26, "One step: change to one picture", RED)]
    for a, b, name, fill in spans:
        out += box(at(a), 30, at(b) - at(a) - 2, 54, fill, r=3)
        parts = name.split(": ")
        for k, part in enumerate(parts):
            out += text((at(a) + at(b)) / 2 - 1, (53 if len(parts) > 1 else 62) + 18 * k, part, 12.5 if k else 13.5, INK if fill == SOFT else WHITE, SANS, 500 if k else 700, "middle")
    for ms in (14, 15.8, 21):
        out += line([(at(ms) - 1, 20), (at(ms) - 1, 92)], INK, 1.6) + text(at(ms), 14, f"{ms:g} ms", 13, INK, anchor="middle")
    out += text(0, 108, "Time of one picture: the larger of processor and GPU", **SMALL)
    return svg(COLUMN, 114, out)


# Chapter 19


def cache_cycle():
    """Show the life of a copy in the texture cache."""
    parts = [
        ("Picture N", "The draw reads main memory.", "The cache writes a wish.", LIGHT), ("Picture N + 1", "A copy job moves the data.", "The draw reads VRAM.", PURPLE),
        ("Next pictures", "Each use writes the number", "of the picture.", PURPLE), ("60 pictures idle", "The space can be used", "for a different copy.", INK),
    ]
    out, step = "", (WIDE + 26) / 4
    for n, (name, a, b, fill) in enumerate(parts):
        x = n * step
        out += box(x, 4, step - 26, 92, fill, r=4) + text(x + 16, 32, name, 15.5, INK if fill == LIGHT else WHITE, SANS, 700)
        out += words(x + 16, 58, [a, b], 19, size=13.5, fill=INK if fill == LIGHT else "#e6deff", font=SANS, weight=400)
        if n:
            out += arrow([(x - 23, 50), (x - 3, 50)], RED, 2)
    return svg(WIDE, 100, out)


# Chapter 20


def software_steps():
    """Show the parts of the software PICA200 and the places where a program can look."""
    parts = [("List", "registers"), ("Vertices", "programs"), ("Triangles", "clip, cull"), ("Pixels", "coverage, depth"), ("Texels", "filter, levels"), ("Stages", "six, 8 bits"), ("Tests, blend", "color buffer")]
    hooks = {0: "onDraw", 2: "onTriangle", 5: "onFragment"}
    out, step = "", (WIDE + 22) / len(parts)
    for n, (name, note) in enumerate(parts):
        x, w = n * step, step - 22
        out += box(x, 4, w, 62, PURPLE, r=4) + text(x + w / 2, 31, name, 14.5, WHITE, SANS, 700, "middle") + text(x + w / 2, 50, note, 12.5, "#dcd6fa", SANS, 400, "middle")
        if n:
            out += arrow([(x - 20, 35), (x - 3, 35)], RED, 1.9)
        if n in hooks:
            out += line([(x + w / 2, 68), (x + w / 2, 88)], INK, 1.4) + shape([(x + w / 2 - 6, 88), (x + w / 2, 82), (x + w / 2 + 6, 88), (x + w / 2, 94)], INK)
            out += text(x + w / 2, 111, hooks[n], 13, INK, anchor="middle")
    return svg(WIDE, 116, out)


# Appendix E


def call_map():
    """Put the main functions at the time when a game calls them."""
    calls = lambda x, y, names, fill: "".join(text(x, y + 21 * n, f"{name}()", 13, fill, weight=400) for n, name in enumerate(names))
    head = lambda x, y, name, fill=INK: text(x, y, name, 15, fill, SANS, 700)
    before, step, after = ["start", "fileLoaded", "useVideoMemory", "blendLevels", "auditLists"], [
        ("Set the view", ["clearColor", "camera", "flat", "viewport", "scissor"]), ("Draw", ["mesh", "copies", "batch", "quads", "mistQuads"]),
        ("Copy and mark", ["copyPicture", "silhouette", "picture", "zone", "keepPicture"]), ("Complete", ["post", "readPicture", "readMarks", "askDepth"]),
    ], ["refreshes", "waitRefresh", "drawn", "depthAnswer", "numbers"]
    left, wide, right = 190, 700, 920
    out = box(0, 30, 160, 158, PALE, LIGHT, 4) + head(16, 58, "Before the loop") + calls(16, 84, before, GRAY)
    out += box(left, 4, wide, 210, PURPLE, r=5) + text(left + 18, 32, "beginStep()", 15, WHITE) + text(left + wide - 18, 32, "endStep()", 15, WHITE, anchor="end")
    out += line([(left + 124, 27), (left + wide - 112, 27)], "#8a7bf0", 1.4)
    for n, (name, names) in enumerate(step):
        x = left + 18 + n * 172
        out += head(x, 66, name, WHITE) + calls(x, 90, names, "#ded8ff")
    out += text(left + 18, 201, "Memory:", 13, WHITE, SANS, 700) + text(left + 80, 201, "keep()   keepSurface()   vertices()   keepImage()", 13, "#ded8ff", weight=400)
    out += box(right, 30, WIDE - right, 158, PALE, LIGHT, 4) + head(right + 16, 58, "Between two steps") + calls(right + 16, 84, after, GRAY)
    out += text(0, 212, "After the loop:", 13, INK, SANS, 700) + text(98, 212, "stop()", 13, GRAY, weight=400)
    out += arrow([(162, 109), (left - 3, 109)], RED, 2) + arrow([(left + wide + 3, 109), (right - 3, 109)], RED, 2)
    middle = right + (WIDE - right) / 2
    out += arrow([(middle, 190), (middle, 238), (left + 60, 238), (left + 60, 217)], RED, 2) + text((left + right) / 2 + 40, 257, "the next step", anchor="middle", **SMALL)
    return svg(WIDE, 264, out)


DRAWINGS = {
    "engine-map": engine_map, "step-memory": step_memory, "triangle-space": triangle_space, "cube-corners": cube_corners, "depth-curve": depth_curve,
    "look-surface": look_surface, "model-file": model_file, "vertex-layouts": vertex_layouts, "clusters": clusters, "state-words": state_words,
    "job-line": job_line, "lcd-buffers": lcd_buffers, "middle-axes": middle_axes, "cadence-rule": cadence_rule, "cache-cycle": cache_cycle,
    "software-steps": software_steps,
    "call-map": call_map,
}
