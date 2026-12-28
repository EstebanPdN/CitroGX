"""Build the PDF from manual.md, the original logo and the two emulator captures."""

import re
from pathlib import Path
from xml.sax.saxutils import escape

from reportlab.graphics import renderPDF
from reportlab.lib.colors import HexColor
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase.pdfmetrics import stringWidth
from reportlab.pdfgen.canvas import Canvas
from reportlab.platypus import Paragraph
from svglib.svglib import svg2rlg

ROOT = Path(__file__).resolve().parent
TAG = "https://github.com/EstebanPdN/CitroGX/blob/v1.0/"
W, H, M = 600, 830, 48
WIDTH = W - 2 * M
INK, PURPLE, RED = "#272449", "#5442b9", "#da2040"
PAPER, LINE, LIGHT, WHITE = "#f5f4ff", "#dbd8ef", "#988bff", "#ffffff"
BODY, GRAY = "#322f48", "#5e5a7b"
BOLD, MONO = "Helvetica-Bold", "Courier-Bold"


def text(x, y, value, size=10, color=INK, font=BOLD, right=False):
    pdf.setFillColor(HexColor(color))
    pdf.setFont(font, size)
    draw = pdf.drawRightString if right else pdf.drawString
    draw(x, H - y, value)


def box(x, y, w, h, color):
    pdf.setFillColor(HexColor(color))
    pdf.rect(x, H - y - h, w, h, fill=1, stroke=0)


def line(x, y, end_x, end_y, color=LINE, width=0.7):
    pdf.setStrokeColor(HexColor(color))
    pdf.setLineWidth(width)
    pdf.line(x, H - y, end_x, H - end_y)


def polygon(points, color):
    path = pdf.beginPath()
    for i, (x, y) in enumerate(points):
        (path.lineTo if i else path.moveTo)(x, H - y)
    path.close()
    pdf.setFillColor(HexColor(color))
    pdf.drawPath(path, fill=1, stroke=0)


def logo(x, y, width):
    art = svg2rlg(str(ROOT / "brand/CitroGX-Engine.svg"))
    scale = width / art.width
    pdf.saveState()
    pdf.translate(x, H - y - art.height * scale)
    pdf.scale(scale, scale)
    renderPDF.draw(art, pdf, 0, 0)
    pdf.restoreState()


def link(label, target, x, y, width):
    bounds = (x, H - y - 5, x + width, H - y + 12)
    if target.startswith("https://"):
        pdf.linkURL(target, bounds, relative=0)
    else:
        pdf.linkRect(label, target, bounds, relative=0, thickness=0)


def cover():
    box(0, 0, W, H, PAPER)
    logo(32, 33, 390)
    text(550, 77, "1.0", 21, PURPLE, MONO, True)
    line(48, 184, 552, 184, PURPLE)
    text(46, 242, "Developer manual", 47)
    text(49, 278, "Native graphics for Nintendo 3DS", 19, PURPLE, "Helvetica")
    # The three planes correspond to the record, command list and display buffer.
    for y, fill, edge in [(626, "#362483", INK), (552, PURPLE, "#362483"), (478, WHITE, LIGHT)]:
        polygon([(99, y), (300, y + 108), (501, y), (501, y + 12), (300, y + 120), (99, y + 12)], edge)
        polygon([(99, y), (300, y - 108), (501, y), (300, y + 108)], fill)
    for i in range(9):
        x, d = i * 201 / 8, i * 108 / 8
        line(99 + x, 478 - d, 300 + x, 586 - d, LIGHT)
        line(99 + x, 478 + d, 300 + x, 370 + d, LIGHT)
    vertices = [(199.5, 478), (375.375, 437.5), (300, 532)]
    polygon(vertices, RED)
    for x, y in vertices:
        pdf.setDash(3, 4)
        line(x, y, x, y + 148, INK, 1.5)
        pdf.setDash()
        pdf.setFillColor(HexColor(INK))
        pdf.circle(x, H - y, 4, fill=1, stroke=0)
    for x, y, label in [(50, 399, "01  RECORD"), (480, 533, "02  COMMANDS"), (50, 698, "03  DISPLAY")]:
        text(x, y, label, 10, PURPLE, MONO)
    line(115, 396, 248, 396, PURPLE)
    line(476, 530, 442, 530, INK)
    line(119, 695, 212, 695, PURPLE)
    box(0, 772, W, 58, INK)
    text(M, 806, "ESTEBANPDN", 11, WHITE, MONO)
    text(W - M, 806, "ARM11   /   PICA200", 11, WHITE, MONO, True)
    pdf.showPage()


def contents(sections):
    pdf.bookmarkPage("contents")
    pdf.addOutlineEntry("Contents", "contents")
    logo(41, 26, 160)
    text(550, 54, "DEVELOPER MANUAL    /    1.0", 10, PURPLE, MONO, True)
    text(M, 134, "Contents", 35)
    text(M, 166, "Select a chapter. Select the footer to return here.", 12, GRAY, "Helvetica")
    for i, (number, group, title, _) in enumerate(sections):
        x, y = M + i // 14 * 264, 215 + (i % 14) * 40
        line(x, y - 24, x + 235, y - 24)
        text(x, y, number, 10, RED, MONO)
        text(x + 24, y, title, 11.4)
        text(x + 235, y, str(i + 3), 10, PURPLE, MONO, True)
        link(title, number, x, y, 236)
    text(M, 785, "CODE EXAMPLES    /    C++20", 9, PURPLE, MONO)
    text(W - M, 785, "02", 11, INK, MONO, True)
    pdf.showPage()


def paragraph(value, width, size=11.6, color=BODY, font="Helvetica"):
    value = re.sub(
        r"`([^`]+)`", r'<font name="Courier-Bold" color="#47389e" size="10">\1</font>', escape(value)
    )
    style = ParagraphStyle(
        "manual", fontName=font, fontSize=size, leading=size * 1.38, textColor=HexColor(color)
    )
    item = Paragraph(value, style)
    item.wrap(width, 800)
    return item


def put(item, x, y):
    item.drawOn(pdf, x, H - y - item.height)
    return y + item.height


def table(block, y):
    rows = [[col.strip() for col in row.strip("|").split("|")] for row in block.splitlines()]
    rows.pop(1)
    for i, (key, desc) in enumerate(rows):
        header = i == 0
        left = paragraph(key, 158, 10.3, WHITE if header else INK, BOLD)
        right = paragraph(
            desc, WIDTH - 200, 10.6, WHITE if header else BODY, BOLD if header else "Helvetica"
        )
        h = max(left.height, right.height) + 13
        box(M, y, WIDTH, h, PURPLE if header else PAPER if i % 2 else WHITE)
        put(left, M + 10, y + 6)
        put(right, M + 186, y + 6)
        y += h
    line(M, y, W - M, y)
    return y + 13


def code(block, y):
    lines = block.splitlines()[1:-1]
    size = min(10.6, (WIDTH - 30) / (0.6 * max(map(len, lines))))
    height = len(lines) * 14 + 22
    box(M, y, WIDTH, height, INK)
    box(M, y, 3, height, LIGHT)
    for i, row in enumerate(lines):
        text(M + 14, y + 20 + i * 14, row, size, WHITE, "Courier")
    return y + height + 14


FLOWS = {
    "01": ["Host tools", "Game code", "CitroGX", "PICA200"],
    "06": ["Vertex input", "Transform", "TEV", "EFB"],
    "08": ["Record", "Build list", "Draw", "Present"],
    "15": ["Record B", "Draw A/B", "Draw B", "Present pair"],
    "19": ["Clear", "Draw", "Transfer", "Swap"],
}


def diagram(number, y):
    if number in FLOWS:
        for i, label in enumerate(FLOWS[number]):
            x = M + 130 * i
            box(x, y, 114, 44, INK if i == 0 else PURPLE if i == 3 else PAPER)
            text(
                x + 57 - stringWidth(label, BOLD, 11) / 2,
                y + 26,
                label,
                11,
                WHITE if i in (0, 3) else INK,
            )
            if i < 3:
                polygon([(x + 119, y + 18), (x + 126, y + 22), (x + 119, y + 26)], RED)
        return y + 60
    if number == "25":
        for x, width, label, fill in [
            (M, 69, "SEQ", INK),
            (M + 69, 131, "EXTRA", PURPLE),
            (M + 200, 76, "MASK", RED),
            (M + 276, 228, "REGISTER", INK),
        ]:
            box(x, y, width - 1, 33, fill)
            text(x + 8, y + 20, label, 10, WHITE, MONO)
        for x, label in [(M, "31"), (M + 69, "30"), (M + 200, "19"), (M + 276, "15"), (W - M - 8, "0")]:
            text(x, y + 47, label, 9, GRAY, MONO)
        return y + 61
    if number == "27":
        box(M, y, 200, 120, INK)
        box(M + 20, y, 160, 120, LIGHT)
        box(M + 57, y + 27, 6, 6, RED)
        text(M + 228, y + 32, "A 4:3 view on the top LCD", 14)
        for i, label in enumerate(
            ["400 x 240 pixels on screen", "320 x 240 pixels for the scene", "40 pixels on each side"]
        ):
            text(M + 228, y + 57 + 18 * i, label, 11.6, BODY, "Helvetica")
        return y + 131
    if number == "12":
        for j in range(4):
            for i in range(4):
                n = (i & 1) + (j & 1) * 2 + (i >> 1) * 4 + (j >> 1) * 8
                x, top = M + i * 31, y + (3 - j) * 24
                box(x, top, 30, 23, RED if n == 13 else PAPER)
                text(x + 8, top + 15, f"{n:02}", 10, WHITE if n == 13 else INK, MONO)
        text(M + 151, y + 28, "Lower left part of one tile", 14)
        text(M + 151, y + 54, "Read column 3 from the left.", 11.5, BODY, "Helvetica")
        text(M + 151, y + 72, "Read row 2 from the bottom. Start at zero.", 11.5, BODY, "Helvetica")
        return y + 110
    if number == "16":
        for x, width, label, fill in [
            (M, 192, "Entries and CPU data", INK),
            (M + 192, 120, "Free space", PAPER),
            (M + 312, 192, "GPU input", PURPLE),
        ]:
            box(x, y, width, 38, fill)
            text(x + 10, y + 23, label, 11, INK if fill == PAPER else WHITE)
        text(M, y + 56, "LOW ADDRESS   >>>", 9, PURPLE, MONO)
        text(W - M, y + 56, "<<<   HIGH ADDRESS", 9, PURPLE, MONO, True)
        return y + 73
    return y


def section(number, group, title, body):
    pdf.bookmarkPage(number)
    pdf.addOutlineEntry(f"{number}  {title}", number)
    text(M, 44, "CitroGX Engine", 12)
    text(W - M, 44, group.upper() + "    /    " + number, 10, PURPLE, MONO, True)
    line(M, 58, W - M, 58)
    box(M, 82, 5, 27, RED)
    text(M + 16, 106, title, 29)
    blocks = body.strip().split("\n\n")
    if any(block.count(chr(96) * 3) not in (0, 2) for block in blocks):
        raise ValueError("Keep each code block in one paragraph")
    y = put(paragraph(blocks.pop(0), WIDTH, 14, PURPLE), M, 128) + 18
    y = diagram(number, y)
    shot = None
    for block in blocks:
        if block.startswith("[Source]"):
            path = block.split("(")[1][3:-1]
            if not (ROOT.parent / path).is_file():
                raise ValueError(path)
            text(M, 751, "SOURCE", 9, RED, MONO)
            text(M + 52, 751, path, 10, PURPLE, MONO)
            link(path, TAG + path, M, 751, WIDTH)
        elif block.startswith("!["):
            shot = y
            file = ROOT / block.split("(")[1][:-1]
            pdf.drawImage(str(file), M, H - y - 180, 150, 180)
            text(M, y + 194, "AZAHAR   /   " + file.stem.upper(), 9, GRAY, MONO)
        elif block.startswith("### "):
            text(M if shot is None else M + 172, y + 17, block[4:], 14.6)
            y += 25
        elif block.startswith("```"):
            if shot is not None:
                y = max(y, shot + 211)
                shot = None
            y = code(block, y)
        elif block.startswith("|"):
            y = table(block, y)
        elif block.startswith("["):
            name, url = block[1:-1].split("](")
            text(M, y + 12, name, 11, PURPLE)
            link(name, url, M, y + 12, WIDTH)
            y += 23
        elif block.startswith("1. "):
            for row in block.splitlines():
                text(M, y + 12, row[:2], 11, PURPLE, MONO)
                y = put(paragraph(row[3:], WIDTH - 24), M + 24, y) + 6
        else:
            offset = 172 if shot is not None else 0
            y = put(paragraph(block, WIDTH - offset), M + offset, y) + 11
    if y > 745:
        raise ValueError(f"Chapter {number} ends at {y:.1f}")
    line(M, 770, W - M, 770)
    text(M, 795, "CONTENTS   /   CITROGX 1.0", 9, GRAY, MONO)
    link("Contents", "contents", M, 795, 170)
    text(W - M, 795, f"{int(number) + 2:02}", 11, INK, MONO, True)
    pdf.showPage()


if __name__ == "__main__":
    chapters = re.findall(
        r"^## (\d+) / (.*?) / ([^\n]+)\n(.*?)(?=^## |\Z)", (ROOT / "manual.md").read_text(), re.M | re.S
    )
    output = ROOT.parent / "build/CitroGX-Engine-1.0.pdf"
    output.parent.mkdir(exist_ok=True)
    pdf = Canvas(str(output), pagesize=(W, H), invariant=1)
    pdf.setTitle("CitroGX Engine 1.0 | Developer manual")
    pdf.setAuthor("EstebanPdN")
    cover()
    contents(chapters)
    for chapter in chapters:
        section(*chapter)
    pdf.save()
