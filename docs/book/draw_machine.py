"""The diagrams of Part I."""

from flat import *

# Chapter 1


def timeline():
    ms, left, out = 14.2, 100, ""
    lanes = [
        ("GAME", [(0, 21, "step N", LIGHT), (33.3, 21, "step N + 1", "#d8d1fb")]),
        ("LIST", [(21, 4, "", LIGHT), (25, 5, "", PURPLE), (54.3, 4, "", "#d8d1fb"), (58.3, 5, "", "#d8d1fb")]),
        ("GPU", [(25, 9, "middle", LIGHT), (34, 10, "N", PURPLE), (58.3, 8.4, "", "#d8d1fb")]),
        ("SCREEN", [(0, 16.7, "N − 1, middle", "#eeeaf9"), (16.7, 16.7, "N − 1", "#eeeaf9"), (33.3, 16.7, "N, middle", LIGHT), (50, 16.7, "N", PURPLE)]),
    ]
    for n in range(5):
        x = left + n * 16.67 * ms
        out += line([(x, 22), (x, 232)], GRAY, 1.2, "5 5") + text(x, 14, f"{n * 16.67:.1f} ms" if n else "0", 12, GRAY, weight=400, anchor="middle" if n < 4 else "end")
    for r, (name, spans) in enumerate(lanes):
        y = 34 + r * 50
        out += text(0, y + 22, name, **TAG)
        for start, length, label, fill in spans:
            out += box(left + start * ms, y, length * ms - 2, 34, fill, r=3)
            if label:
                out += text(left + (start + length / 2) * ms, y + 22, label, 13, WHITE if fill == PURPLE else INK, SANS, 600, "middle")
    return svg(WIDE, 240, out)


# Chapter 2


def memory_paths():
    out = ""
    units = [("ARM11", "cores", 0, 30), ("Cache", "L1 and L2", 200, 30), ("Linear memory", "vertices, textures, lists", 400, 30)]
    for name, note, x, y in units:
        w = 130 if x < 400 else 260
        out += box(x, y, w, 62, WHITE if x != 400 else PALE, PURPLE) + text(x + w / 2, y + 27, name, anchor="middle", **NAME)
        out += text(x + w / 2, y + 46, note, anchor="middle", **SMALL)
    out += box(0, 190, 330, 62, PURPLE) + text(165, 217, "PICA200", 14.5, WHITE, SANS, 600, "middle")
    out += text(165, 236, "draws, copies, transfers", 13, "#dcd6fa", SANS, 400, "middle")
    out += box(400, 190, 260, 62, PALE, PURPLE) + text(530, 217, "VRAM", anchor="middle", **NAME) + text(530, 236, "targets, cached textures", anchor="middle", **SMALL)
    out += arrow([(130, 61), (198, 61)], INK) + arrow([(330, 61), (398, 61)], RED)
    out += text(364, 48, "flush", 13, RED, anchor="middle")
    out += arrow([(460, 92), (300, 188)], PURPLE) + text(368, 128, "reads", 13, PURPLE, anchor="end")
    out += arrow([(330, 212), (398, 212)], PURPLE) + arrow([(400, 232), (332, 232)], PURPLE)
    out += arrow([(560, 92), (560, 188)], PURPLE, 2, "6 5") + text(572, 145, "copy by the GPU", 13, PURPLE)
    return svg(COLUMN, 256, out)


def vram_map():
    """Show the buffers in the order of their addresses. The allocator takes the bank with more free memory."""
    kib = 1024
    a = [("Color target", 409600), ("Soft copy", 131072), ("Depth copy", 524288), ("LCD buffer", 288000), ("LCD buffer", 288000), ("Glow", 163840)]
    b = [("Depth target", 409600), ("Sharp copy", 524288), ("Silhouettes", 262144), ("LCD buffer", 288000), ("Mist", 32768), ("Glow", 163840)]
    tones = {"Color target": PURPLE, "Depth target": PURPLE, "Glow": RED, "Mist": INK, "LCD buffer": "#ded8fd", "Silhouettes": "#cbc3fb"}
    scale, out = (WIDE - 90) / (3 * kib * kib), ""
    for r, (name, parts) in enumerate([("BANK A", a), ("BANK B", b)]):
        x, y = 90, 10 + r * 92
        out += text(0, y + 32, name, **TAG)
        for label, size in parts:
            w = size * scale
            fill = tones.get(label, LIGHT)
            out += box(x, y, w - 2, 50, fill, r=2)
            if w > 72:
                out += text(x + 8, y + 22, label, 13, WHITE if fill == PURPLE else INK, SANS, 600)
                out += text(x + 8, y + 40, f"{size / kib:,.0f} KiB", 12, WHITE if fill == PURPLE else DARK, weight=400)
            else:
                end = label == "Mist"
                out += text(x + (w - 2 if end else 8), y + 68, f"{label}, {size / kib:,.0f} KiB", 12, GRAY, SANS, 400, "end" if end else "start")
            x += w
        free = 3 * kib * kib - sum(size for _, size in parts)
        out += box(x, y, WIDE - x - 1, 50, "none", LINE, 2) + text(x + 10, y + 22, "Free for textures and models", 13, GRAY, SANS, 600)
        out += text(x + 10, y + 40, f"{free / kib:,.0f} KiB", 12, GRAY, weight=400)
    return svg(WIDE, 176, out)


# Chapter 3


# The first list of the triangle example. A letter gives the use and a number gives the words.
TRIANGLE_LIST = """
F6 R2 F12 R6 F6 R2 F12 R2 F2 R6 T2 L2 S2 T2 P520 H2 P38 U6 H2 R12 H4 V40 H8 A24 U8 F8 R2 F2 T2 R14 U20 F16 T2 S40
U16 H4 V8 A12 U16 H4 V4 D2 V2 H4 !2 H2 V2 H2 D2 H4 R4 U20 R24 U20 F18 S6 U12 V8 A18 U16 H4 V4 D2 H4 !2 H4 D2 F4 R2 E2
"""


def list_words():
    """Show each word of the list in its order. The color gives its use."""
    uses = [
        ("P", "Vertex program", PURPLE), ("U", "Constants and matrices", "#7a69df"), ("F", "Targets and pixel state", LIGHT),
        ("R", "Rasterizer", "#b5abff"), ("V", "Vertex format", "#cbc3fb"), ("A", "Fixed attributes", "#ded8fd"), ("H", "Program set-up", GRAY),
        ("S", "Combiner stages", INK), ("T", "Textures and light", DARK), ("D", "Draw", RED), ("E", "End", "#c9c6d4"),
    ]
    runs = [(run[0], int(run[1:])) for run in TRIANGLE_LIST.split()]
    order = [{"!": "D", "L": "T"}.get(use, use) for use, count in runs for _ in range(count)]
    fills = {use: fill for use, _, fill in uses}
    columns, size, out = 48, 14.5, ""
    for n, use in enumerate(order):
        out += box(n % columns * size, n // columns * size, size - 1.6, size - 1.6, fills[use], r=1.5)
    x, y = columns * size + 30, 12
    for use, name, fill in uses:
        out += box(x, y - 11, 13, 13, fill, r=2) + text(x + 22, y, name, 13.5, INK, SANS, 500)
        out += text(WIDE, y, str(order.count(use)), 13, GRAY, weight=400, anchor="end")
        y += 26
    out += line([(x, y - 14), (WIDE, y - 14)], LINE, 1) + text(x + 22, y + 6, "Words", 13.5, INK, SANS, 700)
    out += text(WIDE, y + 6, f"{len(order):,}", 13, INK, anchor="end")
    return svg(WIDE, 23 * 14.5 + 2, out)


def register_map():
    parts = [
        (0x000, 0x040, "General", INK), (0x040, 0x080, "Rasterizer", PURPLE), (0x080, 0x0C0, "Texture units", LIGHT), (0x0C0, 0x100, "Combiners", RED),
        (0x100, 0x140, "Framebuffer", PURPLE), (0x140, 0x200, "Lighting", "#cbc3fb"), (0x200, 0x280, "Vertex input", LIGHT), (0x280, 0x2B0, "Geometry program", "#cbc3fb"), (0x2B0, 0x2E0, "Vertex program", PURPLE),
    ]
    out, scale = "", WIDE / 0x2E0
    for n, (first, last, name, fill) in enumerate(parts):
        x, w = first * scale, (last - first) * scale
        out += box(x, 20, w - 2, 34, fill, r=2) + text(x + 1, 12, f"{first:03X}", 12, GRAY, weight=400)
        label = name.split()
        out += words(x + 1, 74, label, 15, size=13, fill=INK, font=SANS, weight=500)
    return svg(WIDE, 94, out)


# Appendix A. The names are from libctru. The other sets are the writes of the engine.
NAMED = (
    "010 040-044 047-056 058 060-068 06A 06D-06F 080-08B 08E-08F 091-096 099-09E 0A8-0AD 0AF-0B7 0C0-0C4 0C8-0CC 0D0-0D4"
    " 0D8-0DC 0E0-0E6 0E8-0F4 0F8-0FD 100-107 110-118 11B-11E 120-126 130 140-147 149-14B 150-157 159-15B 160-167"
    " 169-16B 170-177 179-17B 180-187 189-18B 190-197 199-19B 1A0-1A7 1A9-1AB 1B0-1B7 1B9-1BB 1C0 1C2-1C6 1C8-1D2 1D9"
    " 200-22A 22D-22F 231-235 238-23D 242 244-245 24A 251-254 25E-25F 280-284 289-28D 28F-298 29B-2A3 2A5-2AD 2B0-2B4"
    " 2B9-2BD 2BF-2C8 2CB-2D3 2D5-2DD"
)
WRITTEN = {
    "Draw": (
        "040 080-085 08E 091-096 099-09E 0C0-0C4 0C8-0CC 0D0-0D4 0D8-0DC 0E0 0F0-0F4 0F8-0FD 100-102 104-107 112-115 201-205"
        " 227-22A 22E-22F 231-235 245 253 25E-25F 2B0 2BA 2C0-2C1"
    ),
    "Target": "041-044 065-068 06E 110-111 117 11C-11E",
    "Frame": (
        "047 04D-056 061-062 064 06A 06D 06F 08B 08F 0E1 103 116 118 11B 126 130 1C6 200 206-226 242 244 24A 251-252 254 289"
        " 2B1-2B4 2B9 2BB-2BD 2BF 2CB-2CC 2D5-2D6"
    ),
    "List": "010 063",
}


def register_cells():
    """Show each register as a square. The color tells when the engine writes it."""
    def numbers_of(ranges):
        for part in ranges.split():
            first, _, last = part.partition("-")
            yield from range(int(first, 16), int(last or first, 16) + 1)

    units = [
        "Lists", "Rasterizer", "Texture units", "Stages, fog", "Tests, target", "Lights 0 to 3", "Lights 4 to 7", "Light tables",
        "Vertex buffers", "Draws", "Programs", "Vertex program",
    ]
    fills = {"Draw": "#da2040", "Target": "#0a84a5", "Frame": "#8a7bf0", "List": INK}
    use = {n: "" for n in numbers_of(NAMED)}
    use.update({n: name for name, ranges in WRITTEN.items() for n in numbers_of(ranges)})
    out, left, wide, high = "", 46, 14.2, 21
    for n in range(0, 64, 16):
        out += text(left + n * wide + 1, 12, f"+{n:02X}", 12, GRAY, weight=400)
    for n in range(0x300):
        x, y = left + n % 64 * wide + n % 64 // 16 * 3, 20 + n // 64 * high
        fill = fills.get(use[n], "#cbc3fb") if n in use else "#f3f0fd"
        out += box(x, y, wide - 1.8, high - 4, fill, r=1.5)
    for row, unit in enumerate(units):
        y = 20 + row * high + 13
        out += text(0, y, f"{row * 64:03X}", 13, INK) + text(left + 64 * wide + 24, y, unit, 13.5, INK, SANS, 500)
    x, y = left, 20 + 12 * high + 24
    for name, note in (("Draw", "each draw that changes it"), ("Target", "each change of target"), ("Frame", "one time for each picture"), ("List", "the end of a list"), ("", "not written")):
        count = sum(1 for value in use.values() if value == name)
        out += box(x, y - 11, 13, 13, fills.get(name, "#cbc3fb"), r=2) + text(x + 20, y, f"{name or 'Other'}  {count}", 13, INK)
        out += text(x + 20, y + 17, note, **SMALL)
        x += 212
    return svg(WIDE, y + 24, out)


# Appendix B


def stage_path():
    """Follow the numbers through one stage. The red path is the stage that the appendix decodes."""
    sources = [
        ("0", "Vertex color"), ("1", "Light unit, primary"), ("2", "Light unit, secondary"), ("3", "Image 0"), ("4", "Image 1"), ("5", "Image 2"),
        ("6", "Procedural texture"), ("13", "Buffer"), ("14", "Constant"), ("15", "Stage before"),
    ]
    out, top, step = "", 34, 27
    out += "".join(text(x, 14, name, **TAG) for x, name in ((0, "SOURCE"), (330, "OPERAND"), (560, "FUNCTION"), (786, "SCALE"), (930, "RESULT")))
    y_of = {}
    for n, (code, name) in enumerate(sources):
        y = top + n * step
        y_of[code] = y + 10
        used = code in ("0", "3")
        out += box(0, y, 196, 21, "#fdeef1" if used else PALE, RED if used else None, 2, 1.4)
        out += text(9, y + 15, code, 12.5, RED if used else PURPLE) + text(38, y + 15, name, 13, INK, SANS, 500)
    slots = [("c", "0", 226), ("b", "0", 152), ("a", "3", 78)]
    for name, code, y in slots:
        used = name != "c"
        out += line([(196, y_of[code]), (246, y_of[code]), (284, y), (326, y)], RED if used else "#b5abff", 2.2 if used else 1.6, None if used else "5 5")
        out += box(330, y - 25, 150, 50, WHITE, RED if used else "#b5abff", 3, 1.6)
        out += text(342, y + 6, name, 19, RED if used else GRAY) + text(368, y - 3, "color, a, r, g, b", 12.5, INK, SANS, 500)
        out += text(368, y + 14, "or 1 − the value", 12.5, GRAY, SANS, 400)
        out += line([(480, y), (520, y), (556, 152)], RED if used else "#b5abff", 2.2 if used else 1.6, None if used else "5 5")
    out += box(556, 78, 176, 148, PURPLE) + text(644, 146, "a × b", 27, WHITE, anchor="middle")
    out += text(644, 172, "one of ten", 13.5, "#d9d3f2", SANS, 400, "middle")
    out += arrow([(732, 152), (780, 152)], RED, 2.4)
    out += box(786, 116, 92, 72, WHITE, RED, 3, 1.6) + text(832, 160, "× 4", 21, RED, anchor="middle")
    out += arrow([(878, 152), (924, 152)], RED, 2.4)
    out += box(930, 116, 178, 72, RED) + text(1019, 147, "0 to 255", 19, WHITE, anchor="middle")
    out += text(1019, 169, "to the next stage", 13, "#ffd9df", SANS, 400, "middle")
    out += arrow([(1019, 188), (1019, 236)], PURPLE, 1.8, "5 5") + box(930, 240, 178, 42, PALE, PURPLE, 3, 1.4)
    out += text(1019, 266, "Buffer: stages 0 to 3", 13, INK, SANS, 500, "middle")
    out += words(330, 283, ["Two halves of the stage use the same path at the same time:", "one for red, green and blue, and one for alpha."], 17, **SMALL)
    return svg(WIDE, top + 10 * step + 4, out)


# Chapter 4


def vertex_program():
    """Show the parts of scene.v.pica in the order of their work."""
    parts = [
        ("Movement", ["particles"], 0), ("Matrix", ["model to", "camera"], 0), ("Projection", ["camera to", "screen"], 0), ("Normal", ["turn it,", "length 1"], 1),
        ("Light", ["up to two", "lamps"], 1), ("Fog", ["distance"], 0), ("Channels", ["order of", "R G B A"], 1), ("Coordinates", ["one source", "for each unit"], 1),
    ]
    out, step = "", WIDE / len(parts)
    for n, (name, note, optional) in enumerate(parts):
        x = n * step
        dash = ' stroke-dasharray="5 4"' if optional else ""
        out += box(x, 4, step - 22, 74, "#fff" if optional else PALE, PURPLE).replace("/>", dash + "/>")
        out += text(x + 10, 28, name, 14, INK, SANS, 600) + words(x + 10, 48, note, 16, **SMALL)
        if n:
            out += arrow([(x - 20, 41), (x - 2, 41)], RED, 1.8)
    return svg(WIDE, 82, out)


# Chapter 5


def clip_volume():
    """Show the view volume and the box after the division by w."""
    def cage(corners, x, y, fill):
        p = [(px + x, py + y) for px, py in corners]
        faces = [(0, 1, 2, 3), (4, 5, 6, 7)]
        out = "".join(shape([p[k] for k in f], fill if n == 0 else "none", PURPLE, 1.6) for n, f in enumerate(faces))
        return out + "".join(line([p[k], p[k + 4]], PURPLE, 1.6) for k in range(4))

    near = [spot(0, j, k) for j, k in [(-0.7, -0.45), (0.7, -0.45), (0.7, 0.45), (-0.7, 0.45)]]
    far = [spot(-4.4, j, k) for j, k in [(-2, -1.25), (2, -1.25), (2, 1.25), (-2, 1.25)]]
    out = grid(190, 150, 200, 150) + cage(near + far, 270, 196, "#e6deff")
    out += dot(302, 214, 5, RED) + text(312, 226, "eye", **SMALL)
    out += text(262, 262, "near", **SMALL) + text(38, 74, "far", **SMALL)
    flat = [spot(0, j, k) for j, k in [(-2, -1.4), (2, -1.4), (2, 1.4), (-2, 1.4)]]
    deep = [spot(-2.6, j, k) for j, k in [(-2, -1.4), (2, -1.4), (2, 1.4), (-2, 1.4)]]
    out += arrow([(384, 150), (450, 150)], RED, 2.4) + text(417, 136, "÷ w", 14, RED, anchor="middle")
    out += grid(620, 150, 160, 150) + cage(flat + deep, 640, 168, "#e6deff")
    out += text(640, 290, "z = −1, depth 1", 13, INK, anchor="middle") + text(556, 40, "z = 0, depth 0", 13, INK, anchor="middle")
    return svg(COLUMN, 300, out)


def coverage():
    """Show which pixels a triangle covers, and the order of the pixels in a tile."""
    size, out = 25, ""
    a, b, c = (1.3, 0.8), (10.6, 4.3), (4.2, 11.2)

    def side(p, q, r):
        return (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0])

    for y in range(12):
        for x in range(12):
            m = (x + 0.5, y + 0.5)
            hit = min(side(a, b, m), side(b, c, m), side(c, a, m)) >= 0
            out += box(x * size, y * size, size - 1, size - 1, "#c9c0fb" if hit else "#f3f0fd", r=1)
            out += dot(x * size + size / 2, y * size + size / 2, 2, PURPLE if hit else "#bcb4dd")
    out += shape([(x * size, y * size) for x, y in (a, b, c)], "none", RED, 2.4)
    left, step = 420, 37.5
    order = {}
    for n in range(64):
        x, y = (sum((n >> (2 * bit + axis) & 1) << bit for bit in range(3)) for axis in (0, 1))
        order[n] = (left + (x + 0.5) * step, (y + 0.5) * step)
        out += box(left + x * step, y * step, step - 1.5, step - 1.5, "#f3f0fd" if (x // 4 + y // 4) % 2 else "#e6deff", r=2)
    out += line([order[n] for n in range(64)], RED, 2) + "".join(
        text(order[n][0] - step / 2 + 4, order[n][1] - step / 2 + 13, str(n), 10, GRAY, weight=400) for n in range(64)
    )
    return svg(COLUMN, 300, out)


def turned_screen():
    out = box(0, 22, 400, 240, INK, r=6) + box(8, 30, 384, 224, "#3a3566", r=2)
    out += f'<image href="{picture(IMG / "tp-woods.jpg")}" x="8" y="30" width="384" height="224" preserveAspectRatio="xMidYMid slice"/>'
    out += text(0, 12, "What the player sees: 400 × 240", 13.5, INK, SANS, 600)
    out += arrow([(430, 142), (500, 142)], RED, 2.6)
    out += f'<g transform="translate(540 262) rotate(-90)"><image href="{picture(IMG / "tp-woods.jpg")}" x="0" y="0" width="240" height="144" preserveAspectRatio="none"/></g>'
    out += text(540, 12, "What the GPU draws: 240 × 400", 13.5, INK, SANS, 600)
    out += arrow([(540, 276), (680, 276)], PURPLE, 1.8) + text(690, 281, "x", 13, PURPLE)
    out += arrow([(700, 262), (700, 26)], PURPLE, 1.8) + text(710, 36, "y", 13, PURPLE)
    return svg(COLUMN, 290, out)


# Chapter 6


def texel_filter():
    """Show the four texels of a sample with the weights of the hardware."""
    out, size = "", 118
    texels = [("c", "up", 0, 0, "#cbc3fb"), ("e", "corner", 1, 0, "#e6deff"), ("a", "texel", 0, 1, LIGHT), ("b", "right", 1, 1, "#b5abff")]
    for name, note, x, y, fill in texels:
        out += box(x * size, y * size, size - 2, size - 2, fill, r=3) + dot(x * size + size / 2, y * size + size / 2, 4)
        out += text(x * size + 10, y * size + 22, name, 16, INK) + text(x * size + 28, y * size + 21, note, 12.5, GRAY, SANS, 400)
    ax, ay = size / 2, size * 1.5
    px, py = ax + size * 0.36, ay - size * 0.62
    out += line([(ax, ay), (px, ay), (px, py)], RED, 2, "5 4") + dot(px, py, 6.5, RED)
    out += text(ax + 10, ay + 20, "X", 14, RED) + text(px + 8, py + 44, "Y", 14, RED)
    x = 290
    out += words(x, 22, ["X = floor(64 · u)", "Y = floor(64 · v)", "P = X · Y >> 6"], 23, size=15, fill=INK, weight=400)
    out += words(x, 118, ["r = a", "  + ((b − a) · X >> 6)", "  − ((a − c) · Y >> 6)", "  + ((a − b − c + e) · P >> 6)"], 25, size=15, fill=INK)
    out += text(x, 228, "u and v are the parts of a texel between two centers.", 13.5, GRAY, SANS, 400)
    return svg(COLUMN, 238, out)


def texture_rows():
    """Show the place of the rows in memory and in the space of the coordinates."""
    out, size = "", 26
    out += text(0, 12, "Memory", 13.5, INK, SANS, 600)
    for n in range(8):
        fill = RED if n == 0 else [PURPLE, LIGHT][n % 2] if n < 3 else "#e6deff"
        out += box(0, 26 + n * size, 210, size - 3, fill, r=2)
        name = {0: "first row of tiles", 1: "second row", 7: "last row"}.get(n, "")
        out += text(10, 26 + n * size + 16, name, 13, WHITE if n < 3 else INK, SANS, 500)
    out += arrow([(226, 26), (226, 228)], GRAY, 1.6) + text(236, 132, "address", **SMALL)
    x, y = 420, 26
    out += text(x, 12, "Texture", 13.5, INK, SANS, 600)
    for n in range(8):
        fill = RED if n == 0 else [PURPLE, LIGHT][n % 2] if n < 3 else "#e6deff"
        out += box(x, y + n * size, 205, size - 3, fill, r=2)
    out += box(x, y + 3 * size, 154, 5 * size - 3, WHITE, PURPLE, 2) + text(x + 77, y + 5.4 * size + 4, "small picture", 13, INK, SANS, 600, "middle")
    out += arrow([(x - 14, y + 8 * size), (x - 14, y - 4)], RED, 2) + text(x - 26, y + 10, "t = 1", 13, RED, anchor="end")
    out += arrow([(x, y + 8 * size + 10), (x + 214, y + 8 * size + 10)], RED, 2) + text(x + 222, y + 8 * size + 15, "s = 1", 13, RED)
    out += text(x - 26, y + 8 * size + 14, "0", 13, RED, anchor="end")
    out += line([(x + 180, y + 5 * size), (x + 238, y + 5 * size)], GRAY, 1.4) + words(x + 244, y + 5 * size - 2, ["copies of the", "edge texels"], 16, **SMALL)
    return svg(COLUMN, 256, out)


# The four step pairs of ETC1 for each table number.
ETC1 = [(2, 8), (5, 17), (9, 29), (13, 42), (18, 60), (24, 80), (33, 106), (47, 183)]


def etc1_half(texels, bits):
    """Find the base color and the steps that are nearest to the eight texels of one half."""
    top = (1 << bits) - 1
    base = [round(sum(t[c] for t in texels) / 8 * top / 255) * 255 / top for c in range(3)]
    found = None
    for pair in ETC1:
        loss, steps = 0, []
        for t in texels:
            trial = min((sum((min(255, max(0, base[c] + s)) - t[c]) ** 2 for c in range(3)), s) for s in (-pair[1], -pair[0], *pair))
            loss, steps = loss + trial[0], steps + [trial[1]]
        found = min(found or (loss, steps), (loss, steps))
    return base, *found


def etc1_block():
    """Encode 8 x 8 texels of an own picture as four ETC1 blocks and show each part."""
    def source(x, y):
        if (x - 1.2) * 0.9 < 6.4 - y and 1.1 * x > y - 3.6 and y < 5.2:
            return (226 - 9 * y, 40 + 3 * x, 74 + 4 * x)
        return (150 + 13 * x, 160 + 7 * x + 3 * y, 246 - 4 * y)

    bases, steps, result = {}, {}, {}
    for by in (0, 4):
        for bx in (0, 4):
            trials = []
            for flip in (0, 1):
                parts = ([], [])
                for y in range(4):
                    for x in range(4):
                        parts[(y if flip else x) // 2].append((bx + x, by + y))
                ends = [etc1_half([source(*at) for at in part], 5) for part in parts]
                if any(not -4 <= round((ends[1][0][c] - ends[0][0][c]) * 31 / 255) <= 3 for c in range(3)):
                    ends = [etc1_half([source(*at) for at in part], 4) for part in parts]
                trials.append((sum(e[1] for e in ends), flip, parts, ends))
            _, _, parts, ends = min(trials)
            for part, (base, _, step) in zip(parts, ends):
                for at, s in zip(part, step):
                    bases[at], steps[at] = base, s
                    result[at] = [min(255, max(0, v + s)) for v in base]
    out, size = "", 29
    color = lambda v: "#" + "".join(f"{round(c):02x}" for c in v)
    panels = [
        ("Texels", "192 bytes", lambda x, y: color(source(x, y))), ("Base colors", "one for each half of a block", lambda x, y: color(bases[x, y])),
        ("Steps", "one of four for each texel", lambda x, y: color([170 + steps[x, y] * 0.8] * 3)), ("Result", "32 bytes", lambda x, y: color(result[x, y])),
    ]
    for n, (name, note, paint) in enumerate(panels):
        left = n * (WIDE - 8 * size) / 3
        for y in range(8):
            for x in range(8):
                out += box(left + x * size, y * size, size - 1, size - 1, paint(x, y), r=1)
        for k in (0, 4, 8):
            out += line([(left + k * size, 0), (left + k * size, 8 * size)], INK, 1.6) + line([(left, k * size), (left + 8 * size, k * size)], INK, 1.6)
        out += text(left, 8 * size + 22, f"{n + 1}  {name}", **NAME) + text(left, 8 * size + 41, note, **SMALL)
        if n:
            out += arrow([(left - 42, 4 * size), (left - 14, 4 * size)], RED, 2.2)
    return svg(WIDE, 8 * size + 48, out)


# Chapter 8


def tests_path():
    """Show how many pixels of one frame pass each test. The height of a bar is a number of pixels."""
    counts = [("Triangles", 1413925), ("After the alpha test", 1128414), ("After the depth test", 935206), ("On the screen", 96000)]
    lost = ["285,511 holes", "193,208 hidden", "839,206 covered or mixed"]
    out, scale, step, wide = "", 190 / counts[0][1], (WIDE - 122) / 3, 122
    for n, (name, count) in enumerate(counts):
        x, h = n * step, count * scale
        out += box(x, 200 - h, wide, h, RED if n == 3 else [PURPLE, "#7a69df", LIGHT][n], r=2)
        out += text(x, 222, name, **NAME) + text(x, 241, f"{count:,}", 13, GRAY, weight=400)
        if n < 3:
            down = counts[n + 1][1] * scale
            out += shape([(x + wide + 4, 200 - h), (x + step - 4, 200 - down), (x + step - 4, 200), (x + wide + 4, 200)], "#f0ecfd")
            out += words(x + wide + 14, 186, [lost[n]], 15, size=13, fill=RED, font=SANS, weight=600)
    return svg(WIDE, 246, out)


# Chapter 9


def copy_units():
    """Show the four ways to move or fill a buffer, with the memories that each one reaches."""
    units = [
        ("Fill", "two units", "writes one value", ["VRAM"], ["0.17 ms", "color and depth"]),
        ("Transfer", "one unit", "tiles to rows, half size", ["VRAM", "linear"], ["0.57 ms", "240 × 400 RGBA8"]),
        ("Texture copy", "the same unit", "bytes, with gaps", ["VRAM", "linear"], ["about 0.6 ms", "400 KB"]),
        ("Draw", "the GPU", "all that a stage can do", ["VRAM"], ["0.5 ms", "one full layer"]),
    ]
    out, step = "", WIDE / 4
    for n, (name, count, work, memories, cost) in enumerate(units):
        x = n * step
        out += box(x, 4, step - 26, 178, PALE if n < 3 else WHITE, PURPLE, 4)
        out += text(x + 16, 36, name, 18, INK, SANS, 700) + text(x + 16, 56, count, 13, PURPLE)
        out += text(x + 16, 86, work, 14, INK, SANS, 500) + text(x + 16, 106, "to " + " or ".join(memories), **SMALL)
        out += line([(x + 16, 122), (x + step - 42, 122)], LINE, 1.2)
        out += text(x + 16, 148, cost[0], 17, RED) + text(x + 16, 167, cost[1], **SMALL)
    return svg(WIDE, 186, out)


# Chapter 10


def cost_formula():
    """Show the six numbers that explain the time of a draw."""
    terms = [("58 µs", "for the list"), ("1.8 ns", "for each instruction"), ("24 ns", "for each vertex"), ("143 ns", "for each triangle"), ("5.3 ns", "for each pixel"), ("1.2 ns", "for each byte of texels")]
    out, step = "", WIDE / 6
    for n, (value, name) in enumerate(terms):
        x = n * step
        out += box(x, 4, step - 26, 92, RED if n == 5 else PURPLE, r=4) + text(x + (step - 26) / 2, 46, value, 22, WHITE, anchor="middle")
        out += text(x + (step - 26) / 2, 74, name, 12.5, "#e6deff" if n < 5 else "#ffe3e8", SANS, 500, "middle")
        if n:
            out += text(x - 13, 58, "+", 22, INK, anchor="middle")
    return svg(WIDE, 100, out)


# Appendix C

CHANNELS = {"r": ("#da2040", WHITE), "g": ("#0a84a5", WHITE), "b": (PURPLE, WHITE), "a": (INK, WHITE), "l": ("#cbc3fb", INK)}


def format_bits():
    """Show the bits of a texel in each format. The highest bit is at the left."""
    formats = [
        ("RGBA8", "r8 g8 b8 a8"), ("RGB8", "r8 g8 b8"), ("RGBA5551", "r5 g5 b5 a1"), ("RGB565", "r5 g6 b5"), ("RGBA4", "r4 g4 b4 a4"),
        ("LA8", "l8 a8"), ("HILO8", "r8 g8"), ("L8", "l8"), ("A8", "a8"), ("LA4", "l4 a4"), ("L4", "l4"), ("A4", "a4"), ("ETC1", ""), ("ETC1A4", ""),
    ]
    out, left, cell, high = "", 132, 14.5, 25
    right = left + 32 * cell + 18
    out += text(0, 13, "Code", **SMALL) + text(44, 13, "Name", **SMALL) + text(left, 13, "Bits of one texel", **SMALL) + text(right, 13, "256 × 256 texels", **SMALL)
    for n, (name, fields) in enumerate(formats):
        y, x, total = 22 + n * high, left, 0
        out += text(0, y + 15, str(n), 13, PURPLE) + text(44, y + 15, name, 13, INK)
        for field in fields.split():
            count, (fill, ink) = int(field[1:]), CHANNELS[field[0]]
            for k in range(count):
                out += box(x + k * cell, y, cell - 1.4, high - 5, fill, r=1.5)
            out += text(x + (cell - 1.4) / 2, y + 14.5, field[0].upper(), 12, ink, anchor="middle")
            x, total = x + count * cell, total + count
        if not fields:
            total = 4 if name == "ETC1" else 8
            for k in range(total):
                out += box(x + k * cell, y, cell - 1.4, high - 5, PALE, LIGHT, 1.5, 1)
            note = "a block of 4 × 4 texels has 64 bits" if total == 4 else "64 bits of alpha, then a block of ETC1"
            out += text(x + total * cell + 10, y + 15, note, **SMALL)
        out += text(right, y + 15, f"{256 * 256 * total // 8192} KiB", 13, INK, weight=400)
    return svg(COLUMN, 22 + len(formats) * high, out)


def texel_order():
    """Show the sequence of the texels in a tile, and the sequence of the blocks and texels of ETC1."""
    out, step = "", 37.5
    for part, left in enumerate((0, 420)):
        for n in range(64):
            if part:
                block, k = n // 16, n % 16
                x, y, label = block % 2 * 4 + k // 4, block // 2 * 4 + k % 4, k
            else:
                x, y = (sum((n >> (2 * bit + axis) & 1) << bit for bit in range(3)) for axis in (0, 1))
                label = n
            fill = "#f3f0fd" if (x // 4 + y // 4) % 2 else "#e6deff"
            out += box(left + x * step, 24 + y * step, step - 1.5, step - 1.5, fill, r=2)
            out += text(left + (x + 0.5) * step, 24 + (y + 0.5) * step + 5, str(label), 13, INK, weight=400, anchor="middle")
        if part:
            for block in range(4):
                x, y = left + block % 2 * 4 * step, 24 + block // 2 * 4 * step
                out += box(x + 1, y + 1, 4 * step - 3.5, 4 * step - 3.5, "none", PURPLE, 3, 2)
                out += dot(x + 2 * step - 0.7, y + 2 * step - 0.7, 10, RED) + text(x + 2 * step - 0.7, y + 2 * step + 3.8, str(block), 12.5, WHITE, anchor="middle")
        out += text(left, 13, ["Usual formats: 64 texels in a tile", "ETC1: 4 blocks in a tile, 16 texels in a block"][part], **NAME)
    return svg(COLUMN, 24 + 8 * step, out)


# Appendix D


def tev_stage():
    """Put a stage of the GameCube above a stage of the PICA200. The same steps are in the same columns."""
    steps = [
        ("GX", "16 stages", ["a", "b", "c", "d"], [("d ± mix(a, b, c)", "one equation"), ("+ bias", "−128, 0 or 128"), ("× scale", "½, 1, 2 or 4"), ("limit", "−1,024 to 1,023"), ("four registers", "for all later stages")]),
        ("PICA200", "6 stages", ["a", "b", "c"], [("one of ten functions", "Appendix B"), None, ("limit × scale", "1, 2 or 4"), ("limit", "0 to 255"), ("Before, buffer", "for the next stages")]),
    ]
    lefts, wides, out = [236, 440, 588, 736, 900], [188, 132, 132, 148, 208], ""
    for row, (name, count, inputs, boxes) in enumerate(steps):
        y, fill, ink = 4 + row * 124, [PALE, PURPLE][row], [INK, WHITE][row]
        out += text(0, y + 42, name, 17, INK, SANS, 700) + text(0, y + 62, count, 13, PURPLE)
        for n, key in enumerate(inputs):
            at = y + 46 + (n - (len(inputs) - 1) / 2) * 25
            out += box(122, at - 10, 30, 20, INK, r=3) + text(137, at + 4.5, key, 13, WHITE, anchor="middle")
            out += line([(153, at), (lefts[0] - 32, at), (lefts[0] - 18, y + 46)], LIGHT, 1.6)
        out += arrow([(lefts[0] - 18, y + 46), (lefts[0] - 2, y + 46)], RED, 2)
        end = None
        for n, entry in enumerate(boxes):
            if not entry:
                continue
            x, w = lefts[n], wides[n]
            if end:
                out += arrow([(end + 2, y + 46), (x - 2, y + 46)], RED, 2)
            out += box(x, y + 14, w, 64, fill, LIGHT, 4) + text(x + w / 2, y + 42, entry[0], 14, ink, SANS, 600, "middle")
            out += text(x + w / 2, y + 62, entry[1], 12.5, GRAY if row == 0 else "#d9d2ff", SANS, 400, "middle")
            end = x + w
    return svg(WIDE, 218, out)


DRAWINGS = {
    "timeline": timeline, "memory-paths": memory_paths, "vram-map": vram_map, "list-words": list_words,
    "register-map": register_map, "register-cells": register_cells, "stage-path": stage_path, "vertex-program": vertex_program, "clip-volume": clip_volume, "coverage": coverage, "turned-screen": turned_screen,
    "tests-path": tests_path, "copy-units": copy_units, "cost-formula": cost_formula,
    "texel-filter": texel_filter, "texture-rows": texture_rows, "etc1-block": etc1_block,
    "format-bits": format_bits, "texel-order": texel_order, "tev-stage": tev_stage,
}
