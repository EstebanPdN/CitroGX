"""Draw a figure from the text of a fenced block. GitHub shows the same block as plain text.

    stages   one combiner stage per line:  equation   # note
    passes   one screen pass per line:     name   240x400   # note
    bits     one field of a word per line:  31-28   name   # note
    bars     one bar per line:             name   value [value]   after "bars ms | series | series"
    parts    one bar of parts per line:    name   value value …   after "parts ms | part | part"

Two or more spaces separate the columns. A column drawing is 760 units wide. A wide drawing
is 1108 units wide. One unit is 0.44 points in both.
"""

import html
import re

from iso import GRAY, INK, LIGHT, LINE, PALE, PURPLE, RED, SANS, WHITE, dot, line, number, shape, svg, text

COLUMN, WIDE = 760, 1108
SCREEN = 240 * 400


def rows(code):
    """Split the lines into columns. The note after # is the last column."""
    for entry in code.split("\n"):
        if entry.strip():
            fields, _, note = entry.partition("#")
            yield [part.strip() for part in re.split(r"\s{2,}", fields.strip())], note.strip()


def lozenge(x, y, label, fill=PURPLE):
    """Draw the numbered marker of a step."""
    return shape([(x - 19, y), (x, y - 11), (x + 19, y), (x, y + 11)], fill) + text(
        x, y + 4.6, str(label), 13, WHITE, anchor="middle"
    )


def stages(code, _):
    """Show the six combiner stages. Empty stages keep their place."""
    out, used = "", list(rows(code))
    for n in range(6):
        if n >= len(used):
            out += f'<div class="stage empty"><i>{n}</i></div>'
            continue
        fields, note = used[n]
        lines = "".join(f"<code>{html.escape(field)}</code>" for field in fields)
        out += f'<div class="stage"><i>{n}</i>{lines}<span>{html.escape(note)}</span></div>'
    return f'<div class="stages">{out}</div>', True


def passes(code, _):
    """Show the targets of a chain of passes. All targets have the same scale."""
    step, cells, total = WIDE / 8, "", 0
    listed = re.findall(r"^(.+?)\s+(\d+)[x×](\d+)[ ]*(?:#[ ]*(.*))?$", code, re.M)
    scale = min(76 / max(int(p[1]) for p in listed), (step - 24) / max(int(p[2]) for p in listed))
    for n, (name, width, height, note) in enumerate(listed):
        width, height = int(width), int(height)
        total += width * height
        x, y = n % 8 * step, n // 8 * 178
        # The buffers stand on their side. Show them as the player sees them.
        w, h = height * scale, width * scale
        cells += shape([(x, y + 82 - h), (x + w, y + 82 - h), (x + w, y + 82), (x, y + 82)], PURPLE if n else LIGHT)
        if n % 8:
            cells += shape([(x - 17, y + 76), (x - 7, y + 82), (x - 17, y + 88)], RED)
        cells += text(x, y + 104, f"{n + 1}  {name}", 14, INK) + text(x, y + 122, f"{width}×{height}", 13, GRAY, weight=400)
        for k, words in enumerate(wrap(note, 20)):
            cells += text(x, y + 139 + 15 * k, words, 13, GRAY, SANS, 400)
    height = (len(listed) + 7) // 8 * 178
    cells += line([(0, height), (WIDE, height)], LINE, 1)
    cells += text(0, height + 22, f"{total:,} pixels", 15, INK)
    cells += text(160, height + 22, f"{total / SCREEN:.2f} screens of 240×400", 15, GRAY, weight=400)
    return svg(WIDE, height + 30, cells), True


def wrap(words, limit):
    """Break a note into lines."""
    out = [""]
    for word in words.split():
        if len(out[-1]) + len(word) >= limit:
            out.append("")
        out[-1] = f"{out[-1]} {word}".strip()
    return out


def bits(code, _):
    """Show the fields of a word, then name them. The first field has the highest bit."""
    listed, body = list(rows(code)), ""
    width = int(listed[0][0][0].split("-")[0]) + 1
    cell = COLUMN / width
    for n, (fields, note) in enumerate(listed):
        ends = [int(v) for v in fields[0].split("-")]
        high, low = ends[0], ends[-1]
        x, wide = (width - 1 - high) * cell, (high - low + 1) * cell
        name = fields[1] if len(fields) > 1 else ""
        fill = [PURPLE, LIGHT][n % 2] if name else "#eeeaf9"
        body += shape([(x + 1, 20), (x + wide - 1, 20), (x + wide - 1, 58), (x + 1, 58)], fill)
        if wide > 15:
            body += text(x + 3, 13, str(high), 11, GRAY, weight=400)
        if low != high and wide > 40:
            body += text(x + wide - 3, 13, str(low), 11, GRAY, weight=400, anchor="end")
        letter = name if len(name) * 8.6 < wide - 8 else str(n + 1)
        if name:
            body += text(x + wide / 2, 44, letter, 14, WHITE if n % 2 == 0 else INK, anchor="middle")
        y = 86 + 21 * n
        body += text(0, y, str(n + 1), 13, PURPLE) + text(28, y, fields[0], 13, GRAY, weight=400)
        body += text(100, y, name or "—", 13, INK) + text(330, y, note, 14, GRAY, SANS, 400)
        body += line([(0, y + 6), (COLUMN, y + 6)], LINE, 0.8)
    return svg(COLUMN, 86 + 21 * len(listed) - 8, body), False


def bars(code, options):
    """Compare values. The value stands at the tip of each bar."""
    unit, *series = [part.strip() for part in options.split("|")]
    listed = [(fields, note) for fields, note in rows(code)]
    limits = [(float(f[1]), note) for f, note in listed if f[0] == "limit"]
    amount = lambda v: (float(v.replace(",", "")), f"{int(v):,} {unit}" if v.isdigit() else f"{v} {unit}")
    items = [(f[0], [amount(v) for v in f[1:]]) for f, _ in listed if f[0] != "limit"]
    count = max(len(values) for _, values in items)
    left = min(330, 14 + max(len(name) + sum(c.isupper() for c in name) * 0.35 for name, _ in items) * 7.9)
    top = max([value for _, values in items for value, _ in values] + [value for value, _ in limits])
    tip = max(74, 12 + 7.8 * max(len(label) for _, values in items for _, label in values))
    scale, thick, y = (COLUMN - left - tip) / top, 12 if count > 1 else 14, 6
    colors = [PURPLE] if count == 1 else ["#8a7bf0", PURPLE, RED][:count]
    body, tips = "", ""
    if count > 1:
        x = left
        for color, name in zip(colors, series):
            body += shape([(x, 4), (x + 12, 4), (x + 12, 16), (x, 16)], color) + text(x + 19, 15, name, 14, INK, SANS, 500)
            x += 40 + len(name) * 7.6
        y = 34
    start = y
    for name, values in items:
        body += text(left - 12, y + (thick + 2) * count / 2 + 4, name, 14.5, INK, SANS, 500, "end")
        for (value, label), color in zip(values, colors):
            end = left + max(value * scale, 1.5)
            r = min(4, end - left)
            body += (
                f'<path d="M{number(left)} {y}H{number(end - r)}Q{number(end)} {y} {number(end)} {y + r}'
                f'V{y + thick - r}Q{number(end)} {y + thick} {number(end - r)} {y + thick}H{number(left)}Z" fill="{color}"/>'
            )
            tips += shape([(end + 4, y - 1), (end + 10 + len(label) * 7.8, y - 1), (end + 10 + len(label) * 7.8, y + thick + 1), (end + 4, y + thick + 1)], WHITE)
            tips += text(end + 7, y + thick - 1.5, label, 13, INK, weight=400)
            y += thick + 2
        y += 12
    for value, note in limits:
        x = left + value * scale
        body += line([(x, start - 4), (x, y - 4)], GRAY, 1.5, "6 4")
        body += text(x, y + 12, f"{note}  {value:g} {unit}", 13, GRAY, weight=400, anchor="end")
        y += 18
    return svg(COLUMN, y, line([(left, start - 4), (left, y - 8)], "#b9b2dc", 1) + body + tips), False


def parts(code, options):
    """Show each total as a row of parts. The last part is the rest and has a neutral color."""
    unit, *names = [part.strip() for part in options.split("|")]
    items = [(f[0], [float(v) for v in " ".join(f[1:]).split()]) for f, _ in rows(code)]
    colors = PART_COLORS[: len(names) - 1] + [GRAY]
    digits = 0 if unit == "%" else 1
    left = 14 + max(len(name) for name, _ in items) * 7.9
    scale = (WIDE - left - (8 if unit == "%" else 86)) / max(sum(values) for _, values in items)
    body, x, y, thick = "", left, 40, 22
    for color, name in zip(colors, names):
        body += shape([(x, 4), (x + 12, 4), (x + 12, 16), (x, 16)], color) + text(x + 19, 15, name, 14, INK, SANS, 500)
        x += 40 + len(name) * 7.6
    for name, values in items:
        x = left
        body += text(left - 12, y + 16, name, 14.5, INK, SANS, 500, "end")
        for value, color in zip(values, colors):
            wide = value * scale
            body += f'<rect x="{number(x)}" y="{y}" width="{number(max(wide - 2, 0.6))}" height="{thick}" rx="1.5" fill="{color}"/>'
            if wide > 44:
                body += text(x + wide / 2 - 1, y + 15.5, f"{value:.{digits}f}", 12.5, WHITE, weight=400, anchor="middle")
            x += wide
        if unit != "%":
            body += text(x + 8, y + 16, f"{sum(values):.1f} {unit}", 13.5, INK)
        y += thick + 13
    return svg(WIDE, y - 8, body), True


# The order was checked for color blindness: neighbors differ by at least 12.
PART_COLORS = [PURPLE, "#da2040", "#8a7bf0", "#0a84a5", "#c97a12"]

KINDS = {"stages": stages, "passes": passes, "bits": bits, "bars": bars, "parts": parts}
