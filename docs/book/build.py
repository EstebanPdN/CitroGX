"""Make the developer manual. The Markdown chapters become one PDF file.

    python docs/book/build.py [--draft] [output.pdf]

The script also writes the figure and table numbers into the chapters, and compares each
quoted listing with its source file. For the readers on GitHub, it writes the links at the
end of each chapter and the contents in README.md. Chrome or Chromium prints the pages. Set
CHROME to its path if the script does not find it. --draft prints once, without page numbers.
"""

import html
import os
import re
import shutil
import subprocess
import sys
import tempfile
import textwrap
from pathlib import Path
from urllib.parse import quote

from latex2mathml.converter import convert as mathml
from markdown_it import MarkdownIt
from markdown_it.tree import SyntaxTreeNode
from mdit_py_plugins.dollarmath import dollarmath_plugin
from mdit_py_plugins.footnote import footnote_plugin
from pygments import lex
from pygments.lexers import get_lexer_by_name
from pygments.token import Comment, Keyword, Name, Number, String
from pypdf import PdfReader, PdfWriter

import art
import blocks

HERE = Path(__file__).parent
ROOT = HERE.parents[1]
TITLE = "CitroGX Engine 1.1. Developer manual"
LAST = "z"  # The tag of the last page, after the index.
MOST_PAGES = 8
THREE_LINES = 215  # Characters.
PARTS = [
    (1, "Part I", "The machine", "What the console can do, and how many pixels it can do it to."),
    (11, "Part II", "The engine", "How a recorded scene becomes a command list and a picture."),
    (21, "Part III", "The effects", "How six combiner stages make light, water, shadow and glow."),
    (33, "Part IV", "The games", "Real frames, one draw at a time."),
    ("a", "Appendices", "Reference", "Registers, formats, functions and words."),
]
# The guides outside the PDF, below the part that they continue: chapter, name, page, subject.
GUIDES = {
    "Part I": [
        ("3", "Ordered quads", "quads.md", "Sprites and text in the order of the game, once for each eye."),
        ("3", "Tiles and sprites of SNES", "snes.md", "Each operation of the source console and its native replacement."),
        ("3", "Nintendo DS", "../ds.md", "Two engines, two screens and their sound."),
        ("3", "Game Boy Advance", "../gba.md", "Tiles, windows, blends and objects, with [compiled scripts](../gba-flow.md)."),
        ("10", "Lua 5.0 on the 3DS", "../lua50-aot.md", "Compiled control flow and [callbacks](../lua50-host.md), when scripts use the time of the processor."),
    ],
    "Part II": [
        ("11", "Choose a renderer", "../techniques.md", "Which renderer and which method agree with the data of a game."),
        ("15", "Nintendo 64 models", "../../tools/n64/README.md", "Convert the lists of a game on a computer and draw them with `n64::draw()`."),
        ("20", "Validation", "../validation.md", "What each test of version 1.1 checked, and what a console must still show."),
    ],
    "Part III": [
        ("23", "Normals for painted meshes", "../normals.md", "Give directional light to a model that has only colors."),
        ("25", "Stable directional shadows", "../shadows.md", "Bounds of the casters, two maps and the change between them."),
    ],
    "Part IV": [
        ("34", "Doom", "../doom/README.md", "Walls, floors and sprites as native polygons."),
    ],
    "Appendices": [
        ("D", "GX calls", "../gx.md", "The replacement of each function, with its [states](../gx-state.md) and [geometry](../gx-geometry.md)."),
        ("D", "SNES operations", "snes-equivalents.md", "The full index, with the 44 destinations of the Super FX chip."),
        ("D", "Doom operations", "../doom/operations.md", "The full index of the drawing functions."),
    ],
}
FIGURE = re.compile(r"^\*Figure(?: \w+\.\d+)?\. ")
TABLE = re.compile(r"^\*Table(?: \w+\.\d+)?\. ")
IMAGE = re.compile(r"!\[[^\]]*\]\(([^)\s]+)")
NAVIGATION = "<!-- navigation -->"  # The PDF does not contain the lines after this mark.
PDF = "https://github.com/EstebanPdN/CitroGX/releases/download/v1.0/CitroGX-Engine-1.0.pdf"
# Keep these words on one line: a name with its number, a number with its unit, and a product.
PAIRS = [
    re.compile(r"\b(Chapter|Appendix|Table|Figure|Part|Stage|Step) (?=[A-Z0-9]+\b)"),
    re.compile(r"(\d) (?=(?:%|°|(?:ns|µs|ms|MHz|KB|MB|GB|KiB|MiB|MB/s|bits?|bytes|texels|pixels|times)\b))"),
    re.compile(r"(\d|×|/) (?=×|/|\d)"),
]


def fail(text):
    sys.exit(f"book: {text}")


def slug(text):
    """Make the anchor that GitHub makes for a heading."""
    return re.sub(r"[^\w\- ]", "", re.sub(r"[`*]", "", text).lower()).replace(" ", "-")


# Numbers


def renumber(files):
    """Write the numbers of figures and tables into the chapters. Return the figure numbers."""
    figures, texts = {}, {}
    for file in files:
        tag, count, tables, last = file.stem.split("-")[0].lstrip("0").upper() or "0", 0, 0, []
        lines = file.read_text().split("\n")
        for n, line in enumerate(lines):
            if IMAGE.search(line):
                last += IMAGE.findall(line)
            elif FIGURE.match(line):
                count += 1
                lines[n] = FIGURE.sub(f"*Figure {tag}.{count}. ", line)
                figures.update({name: f"{tag}.{count}" for name in last})
                last = []
            elif TABLE.match(line):
                tables += 1
                lines[n] = TABLE.sub(f"*Table {tag}.{tables}. ", line)
        texts[file] = "\n".join(lines)

    def cite(match):
        if match[2] not in figures:
            fail(f"no figure shows {match[2]}")
        return f"[{match[1]} {figures[match[2]]}]({match[2]})"

    for file, text in texts.items():
        text = re.sub(r"(?<!!)\[(Figure)[^\]]*\]\((img/[^)]+)\)", cite, text)
        if text != file.read_text():
            file.write_text(text)
    return figures


# Pages of GitHub


def title(file):
    return re.search(r"^# (.+)$", file.read_text(), re.M)[1]


def navigate(files):
    """Write the links to the chapter before, the contents and the chapter after."""
    for n, file in enumerate(files):
        links = ["[Contents](README.md)"]
        if n:
            links.insert(0, f"[← {title(files[n - 1])}]({files[n - 1].name})")
        if n + 1 < len(files):
            links.append(f"[{title(files[n + 1])} →]({files[n + 1].name})")
        text = file.read_text().partition(NAVIGATION)[0].rstrip("\n")
        text += f"\n\n{NAVIGATION}\n\n---\n\n{' · '.join(links)}\n"
        if text != file.read_text():
            file.write_text(text)


def guides(part):
    """List the guides that continue the chapters of a part."""
    rows = "".join(f"| {chapter} | [{name}]({page}) | {subject} |\n" for chapter, name, page, subject in GUIDES[part[1]])
    return f"\n| Continues | Guide | Subject |\n|---:|:---|:---|\n{rows}" if rows else ""


def write_contents(files):
    """Write README.md: the parts, their chapters and the first sentence of each summary."""
    starts = {str(first): f"## {name}. {title_}\n\n{text}" for first, name, title_, text in PARTS}
    out = (
        '<p align="center">\n  <img src="../images/book.webp" width="100%" alt="The cover of the book and four pages">\n</p>\n\n'
        "# Developer manual\n\n**How the Nintendo 3DS draws a picture, and how to get more from it than its age suggests.**\n\n"
        f"[Download the 1.0 PDF]({PDF}) · [About this book](00-about.md) · [The repository](../../README.md)\n"
    )
    for file in files:
        tag = file.stem.split("-")[0].lstrip("0")
        if tag in starts:
            part = list(starts).index(tag)
            out += guides(PARTS[part - 1]) if part else ""
            out += f"\n{starts[tag]}\n\n| | Chapter | Subject |\n|---:|:---|:---|\n"
        if tag and tag != LAST:
            summary = re.search(r"^\*\*(.+?)\*\*$", file.read_text(), re.M)[1]
            first = re.match(r".+?[.?](?= [A-Z]|$)", summary)[0]
            out += f"| {tag.upper()} | [{title(file)}]({file.name}) | {first} |\n"
    out += guides(PARTS[-1])
    out += f"\n[Credits]({files[-1].name})\n"
    (HERE / "README.md").write_text(out)


# Listings


def check_listing(code, name, where):
    """Compare a quoted listing with its file. A line with `...` stands for left-out lines."""
    source = ROOT / name
    if not source.exists():
        fail(f"{where}: no file {name}")
    lines = [line.strip() for line in source.read_text().split("\n") if line.strip()]
    at = 0
    for part in re.split(r"^.*\.\.\.\s*$", code, flags=re.M):
        want = [line.strip() for line in part.split("\n") if line.strip()]
        found = next((n for n in range(at, len(lines)) if lines[n : n + len(want)] == want), None)
        if found is None:
            odd = next((line for line in want if line not in lines), want[0])
            fail(f"{where}: {name} does not contain: {odd}")
        at = found + len(want)


def paint(code, language):
    """Colour a listing."""
    names = [(Comment, "c"), (Keyword.Type, "t"), (Keyword, "k"), (String, "s"), (Number, "m"), (Name.Class, "t")]
    out = ""
    for kind, text in lex(code, get_lexer_by_name(language, stripnl=False)):
        style = next((mark for token, mark in names if kind in token), None)
        out += f'<span class="{style}">{html.escape(text)}</span>' if style else html.escape(text)
    return out


# Chapters


class Chapter:
    """One Markdown file as HTML."""

    def __init__(self, file):
        self.file, self.source = file, file.read_text().partition(NAVIGATION)[0]
        self.tag = file.stem.split("-")[0].lstrip("0") or "about"
        self.id = f"c{self.tag}"
        self.title = re.search(r"^# (.+)$", self.source, re.M)[1]
        self.heads, self.lead, self.notes = [], "", {}
        self.md = MarkdownIt("commonmark", {"typographer": True}).enable(["table", "replacements", "smartquotes"])
        self.md.use(footnote_plugin).use(dollarmath_plugin)
        self.md.add_render_rule("math_inline", lambda s, t, i, o, e: mathml(t[i].content))
        self.md.add_render_rule("footnote_ref", lambda s, t, i, o, e: f"<sup>{t[i].meta['id'] + 1}</sup>")
        self.md.add_render_rule("link_open", lambda r, t, i, o, e: self.link(t[i].attrs["href"]))
        self.nodes = SyntaxTreeNode(self.md.parse(self.source, {})).children
        self.body = self.convert()

    def link(self, to):
        """Point a link to a place in the book, or to the web."""
        if to.startswith("img/"):
            to = "#" + slug(to)
        elif match := re.match(r"(\d\d|[a-z])-[\w-]+\.md(?:#(.+))?$", to):
            to = f"#c{match[1].lstrip('0') or 'about'}" + (f"-{match[2]}" if match[2] else "")
        elif to.startswith("#"):
            to = f"#{self.id}-{to[1:]}"
        return f'<a href="{html.escape(to)}">'

    def inline(self, node):
        text = self.md.renderer.render(node.to_tokens(), self.md.options, {})
        for pair in PAIRS:
            text = pair.sub("\\1\u00a0", text)
        return text

    def words(self, node):
        """Render a paragraph without its tags."""
        return re.sub(r"^<p>|</p>\s*$", "", self.inline(node))

    def convert(self):
        out, nodes, n = [], self.nodes, 0
        for node in nodes:
            if node.type == "footnote_block":
                for note in node.children:
                    self.notes[note.meta["id"]] = "".join(self.inline(child) for child in note.children)
        while n < len(nodes):
            node = nodes[n]
            follower = nodes[n + 1] if n + 1 < len(nodes) else None
            caption = self.caption(follower)
            made = self.block(node, caption)
            out.append(made)
            n += 2 if caption and node.type in ("paragraph", "table", "fence") and "<figcaption>" in made else 1
        return "\n".join(out)

    def caption(self, node):
        """Return the caption if the node is a paragraph in italics with a number."""
        if node is None or node.type != "paragraph":
            return None
        match = re.match(r"^<p><em>((?:Figure|Table)\s\w+\.\d+)\.\s(.*)</em></p>\s*$", self.inline(node), re.S)
        return match and (match[1], match[2])

    def block(self, node, caption):
        """Convert one block."""
        kind = node.type
        if kind == "footnote_block":
            return ""
        if kind == "heading":
            return self.heading(node)
        if kind == "fence":
            return self.fence(node, caption)
        if kind == "table":
            return self.table(node, caption)
        if kind == "blockquote":
            return self.note(node)
        if kind == "paragraph":
            parts = node.children[0].children
            images = [part for part in parts if part.type == "image"]
            if images and all(part.type in ("image", "softbreak") for part in parts):
                return self.figure(images, caption)
            if not self.lead and len(parts) == 3 and parts[1].type == "strong":
                self.lead = self.words(node)
                return ""
            marks = re.findall(r"\[\^", node.children[0].content)
            asides = "".join(self.footnote(part.meta["id"]) for part in parts if part.type == "footnote_ref") if marks else ""
            return asides + self.paragraph(node)
        return self.inline(node)

    def paragraph(self, node):
        """Give a class to a short paragraph, and to one that ends with a colon. The style keeps them on one page."""
        text = self.inline(node)
        words = re.sub(r"<[^>]+>", "", text).strip()
        marks = ["short"] * (len(words) < THREE_LINES) + ["intro"] * words.endswith(":")
        return text.replace("<p>", f'<p class="{" ".join(marks)}">', 1) if marks else text

    def footnote(self, number):
        body = re.sub(r'\s*<a href="#[^"]*" class="footnote-backref">.*?</a>', "", self.notes[number])
        return f'<aside><b class="kind">Note {number + 1}</b>{body}</aside>'

    def heading(self, node):
        text = self.words(node)
        text = re.sub(r"</?h\d>\s*", "", text).strip()
        if node.tag == "h1":
            return ""
        anchor = f"{self.id}-{slug(node.children[0].content)}"
        if node.tag == "h3":
            return f'<h4 id="{anchor}">{text}</h4>'
        self.heads.append((anchor, text))
        mark = "" if self.tag in ("about", LAST) else f'<span class="n">{self.tag.upper()}.{len(self.heads)}</span>'
        return f'<h3 id="{anchor}">{mark}{text}</h3>'

    def note(self, node):
        body = self.inline(node)
        match = re.match(r"<blockquote>\s*<p>\[!(\w+)\]\s*(.*)</blockquote>", body, re.S)
        if not match:
            return body
        kind = match[1].lower()
        return f'<aside class="{kind}"><b class="kind">{kind}</b><p>{match[2]}</aside>'

    def image(self, node):
        """Place a picture. A drawing goes into the page as curves and text."""
        name, alt = node.attrs["src"], html.escape(node.content)
        file = HERE / name
        if not file.exists():
            fail(f"{self.file.name}: no picture {name}")
        if not alt:
            print(f"book: {self.file.name}: no text for the picture {name}")
        if file.suffix != ".svg":
            return f'<img src="{file.as_uri()}" alt="{alt}">', 0
        body = file.read_text().replace('role="img"', f'role="img" aria-label="{alt}"', 1)
        wide = float(re.search(r'viewBox="\S+ \S+ (\S+)', body)[1])
        prefix = slug(name)
        body = re.sub(r'\bid="', f'id="{prefix}-', body)
        body = re.sub(r"url\(#", f"url(#{prefix}-", body)
        return re.sub(r' width="[^"]+" height="[^"]+"', "", body, count=1), wide

    def figure(self, images, caption):
        name = images[0].attrs["src"]
        if re.match(r"img/open-", name):
            return ""
        body, wide = self.image(images[0])
        style = ' class="wide"' if wide > 760 else ""
        return self.framed(f'<div id="{slug(name)}">{body}</div>', caption, style)

    def framed(self, body, caption, style=""):
        text = f'<figcaption><b class="kind">{caption[0]}</b>{caption[1]}</figcaption>' if caption else ""
        return f'<figure role="group"{style}>{body}{text}</figure>'  # The picture in it has the text for a screen reader.

    def table(self, node, caption):
        head, body = node.children
        rows = [[cell for cell in row.children] for row in body.children]
        kinds = [{node.type for cell in row for node in cell.children[0].children if node.type != "text" or node.content} for row in rows]
        if {"image"} in kinds and all(kind in ({"image"}, {"strong"}) for kind in kinds):
            return self.panes([head.children[0].children] + rows, caption)
        made = re.sub(r' style="text-align:right"', ' class="r"', self.inline(node))
        if not caption:
            return f'<figure role="group" class="table wide">{made}</figure>' if len(rows[0]) > 4 else made
        style = ' class="table wide' + (" long" if len(rows) > 14 else "") + '"'
        return self.framed(made, caption, style)

    def panes(self, rows, caption):
        """Show a table of pictures as one figure. A row of words gives the labels of the pictures after it."""
        def is_pictures(row):
            return row[0].children[0].children[0].type == "image"

        out, labels = "", []
        for n, row in enumerate(rows):
            if not is_pictures(row):
                labels = [re.sub(r"</?(th|td|strong)[^>]*>\s*", "", self.words(cell)).strip() for cell in row]
                continue
            last = n + 1 == len(rows) or not is_pictures(rows[n + 1])
            for cell, words in zip(row, labels):
                picture = cell.children[0].children[0]
                label = f'<div class="label">{words}</div>' if last and words else ""
                out += f'<div id="{slug(picture.attrs["src"])}">{self.image(picture)[0]}{label}</div>'
        columns = f"grid-template-columns: repeat({len(rows[0])}, 1fr)"
        return self.framed(f'<div class="panes" style="{columns}">{out}</div>', caption, ' class="wide"')

    def fence(self, node, caption):
        language, _, rest = node.info.partition(" ")
        code = node.content.rstrip("\n")
        if language == "math":
            return f'<div class="math">{mathml(code, display="block")}</div>'
        if language in blocks.KINDS:
            body, wide = blocks.KINDS[language](code, rest)
            if caption:
                name = html.escape(html.unescape(re.sub(r"<[^>]+>", "", caption[1])))
                body = body.replace('role="img"', f'role="img" aria-label="{name}"', 1)
            return self.framed(body, caption, ' class="wide"' if wide else "")
        if rest:
            check_listing(code, rest, self.file.name)
        wide = " wide" if max(map(len, code.split("\n"))) > 74 else ""
        file = f'<div class="file">{html.escape(rest)}</div>' if rest else ""
        body = paint(textwrap.dedent(code), language) if language else html.escape(code)
        return f'<div class="code{wide}">{file}<pre>{body}</pre></div>'


# Pages


def contents(chapters, pages):
    """Write the table of contents."""
    def row(anchor, tag, text, style=""):
        page = pages.get(anchor, "")
        mark = f'<span class="n">{tag}</span>' if tag else ""
        return f'<a class="{style}" href="#{anchor}">{mark}<span>{text}</span><span class="p">{page}</span></a>'

    out, starts = "", {str(first): (name, title) for first, name, title, _ in PARTS}
    for chapter in chapters:
        if chapter.tag == LAST:
            rows = row("index", "", "Index", "top") + row(chapter.id, "", chapter.title, "top")
            out += f'<div class="chapter">{rows}</div>'
            continue
        head = ""
        if chapter.tag in starts:
            head = "<b>{}. {}</b>".format(*starts[chapter.tag])
        front = chapter.tag == "about"
        rows = row(chapter.id, "" if front else chapter.tag.upper(), chapter.title, "top")
        rows += "" if front else "".join(row(anchor, "", text) for anchor, text in chapter.heads)
        out += f'<div class="chapter">{head}{rows}</div>'
    return f'<section class="front"><h1 id="contents">Contents</h1><div class="contents">{out}</div></section>'


def index(pages_text):
    """List the pages that use each term of index.txt most."""
    out, letter = "", ""
    for line in sorted((HERE / "index.txt").read_text().splitlines(), key=str.lower):
        if not line.strip():
            continue
        term, _, forms = line.partition(":")
        forms = [form.strip() for form in (forms or re.escape(term)).split(",")]
        # A form in small letters also finds capitals.
        find = re.compile("|".join(rf"(?i:\b{f}\b)" if f == f.lower() else rf"\b{f}\b" for f in forms))
        count = {n: len(find.findall(text)) for n, text in pages_text}
        found = sorted(sorted((n for n in count if count[n]), key=lambda n: -count[n])[:MOST_PAGES])
        if not found:
            if pages_text:
                print(f"book: no page contains the index term {term}")
            continue
        runs = []
        for n in found:
            if runs and n == runs[-1][1] + 1:
                runs[-1][1] = n
            else:
                runs.append([n, n])
        links = ", ".join(f"{a}" if a == b else f"{a}–{b}" for a, b in runs)
        if term[0].upper() != letter:
            letter = term[0].upper()
            out += f"<b>{letter}</b>"
        out += f"<p>{html.escape(term)}, {links}</p>"
    note = f"The index gives the pages that use a word most: a maximum of {MOST_PAGES} pages for each word."
    return f'<section class="front"><h1 id="index">Index</h1><p>{note}</p><div class="index">{out}</div></section>'


def document(chapters, pages, pages_text):
    """Join the cover, the chapters and the index."""
    fonts = "".join(
        f'@font-face{{font-family:"{family}";font-weight:{weight};font-style:{style};'
        f'src:url("{(HERE / "fonts" / file).as_uri()}.woff2")}}'
        for family, weight, style, file in [
            ("Inter", 400, "normal", "Inter-Regular"), ("Inter", 400, "italic", "Inter-Italic"),
            ("Inter", 500, "normal", "Inter-Medium"), ("Inter", 600, "normal", "Inter-SemiBold"),
            ("Inter", 700, "normal", "Inter-Bold"), ("Inter Display", 700, "normal", "InterDisplay-Bold"),
            ("Inter Display", 800, "normal", "InterDisplay-ExtraBold"),
            ("JetBrains Mono", 400, "normal", "JetBrainsMono-Regular"),
            ("JetBrains Mono", 400, "italic", "JetBrainsMono-Italic"),
            ("JetBrains Mono", 700, "normal", "JetBrainsMono-Bold"),
            ("STIX Two Math", 400, "normal", "STIXTwoMath-Regular"),
        ]
    )
    tags = [c.tag for c in chapters if c.tag not in ("about", LAST)]
    firsts = [str(first) for first, *_ in PARTS]
    edges = {tag: art.edge(tags, firsts, tag) for tag in ["about", *tags, LAST]}
    heads = "".join(
        f'@page {c.id}{{@top-left{{content:"{"" if c.tag == "about" else c.tag.upper() + "   "}{c.title.upper()}";'
        f'font:700 6.6pt "JetBrains Mono";color:#6b6690;white-space:pre;letter-spacing:.06em}}'
        f'@right-middle{{content:url("data:image/svg+xml,{quote(edges[c.tag])}");text-align:right}}}}'
        f"section.{c.id}{{page:{c.id}}}"
        for c in chapters
    )
    parts = {str(first): (name, title, text) for first, name, title, text in PARTS}
    plain = lambda drawing: drawing.replace('role="img"', 'aria-hidden="true"', 1)  # A reader does not need these.
    out = f'<div class="bare">{plain(art.cover())}</div>' + contents(chapters, pages)
    for c in chapters:
        if c.tag == "about":
            out += f'<section class="flow front {c.id}" id="{c.id}"><h1>{c.title}</h1>{c.body}</section>'
            continue
        if c.tag == LAST:
            out += index(pages_text)
            out += (
                f'<div class="bare part credits" id="{c.id}">{plain(art.divider())}<h1>{c.title}</h1>'
                f'<span>{c.lead}</span><div>{c.body}</div></div>'
            )
            continue
        if c.tag in parts:
            name, title, text = parts[c.tag]
            out += f'<div class="bare part">{plain(art.divider())}<p>{name}</p><h1>{title}</h1><span>{text}</span></div>'
        if c.tag.isalpha():
            out += (
                f'<section class="flow appendix {c.id}" id="{c.id}"><div class="card wide">{plain(art.card(c.tag))}<p>Appendix</p>'
                f'<i>{c.tag.upper()}</i><h2>{c.title}</h2><span>{c.lead}</span></div>{c.body}</section>'
            )
            continue
        part = [name for first, name, _, _ in PARTS if first != "a" and first <= int(c.tag)][-1]
        out += (
            f'<div class="bare opener" id="{c.id}">{plain(art.opener(c.tag))}{edges[c.tag]}<p>{part}</p>'
            f'<i>{c.tag.upper()}</i><h2>{c.title}</h2><span>{c.lead}</span></div>'
        )
        out += f'<section class="flow {c.id}">{c.body}</section>'
    style = fonts + (HERE / "book.css").read_text() + heads
    return f'<!doctype html><html lang="en"><meta charset="utf-8"><title>{TITLE}</title><style>{style}</style>{out}'


def chrome():
    names = ["chromium", "google-chrome", "chrome-headless-shell"]
    paths = ["/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"]
    paths += [str(p) for p in Path.home().glob("Library/Caches/ms-playwright/chromium_headless_shell-*/*/chrome-headless-shell")]
    found = [os.environ.get("CHROME"), *map(shutil.which, names), *paths]
    return next((p for p in found if p and Path(p).exists()), None) or fail("set CHROME to the path of Chrome")


def press(page, output):
    """Print the document with Chrome."""
    with tempfile.TemporaryDirectory() as folder:
        source = Path(folder) / "book.html"
        source.write_text(page)
        subprocess.run([
            chrome(), "--headless", "--disable-gpu", "--no-pdf-header-footer", "--generate-pdf-document-outline",
            "--allow-file-access-from-files", f"--print-to-pdf={output}", source.as_uri(),
        ], check=True, capture_output=True, timeout=600)
    return PdfReader(output)


def places(book):
    """Return the page number of each anchor."""
    ids = {page.indirect_reference.idnum: n + 1 for n, page in enumerate(book.pages)}
    return {
        name.lstrip("/"): ids[target.raw_get("/Page").idnum] if "/Page" in target else book.get_destination_page_number(target) + 1
        for name, target in book.named_destinations.items()
    }


def main():
    draft = "--draft" in sys.argv
    names = [a for a in sys.argv[1:] if not a.startswith("--")]
    output = Path(names[0]) if names else ROOT / "build" / "CitroGX-Engine-1.1.pdf"
    output.parent.mkdir(exist_ok=True)
    files = sorted(HERE.glob("[0-9][0-9]-*.md")) + sorted(HERE.glob("[a-z]-*.md"))
    if "--check" in sys.argv:
        # Parse the whole book and verify all quoted source lines without writing files.
        document([Chapter(file) for file in files], {}, [])
        print(f"Checked {len(files)} chapters and appendices")
        return
    renumber(files)
    navigate(files)
    write_contents(files)
    chapters = [Chapter(file) for file in files]
    whole = document(chapters, {}, [])
    for target in sorted(set(re.findall(r'href="#([^"]+)"', whole)) - set(re.findall(r'\bid="([^"]+)"', whole))):
        print(f"book: no place for the link {target}")
    book, pages = press(whole, output), {}
    for _ in range(0 if draft else 3):  # The index has its pages in the second print. This can move the last page.
        pages = places(book)
        text = [(n + 1, page.extract_text()) for n, page in enumerate(book.pages)]
        book = press(document(chapters, pages, text[pages["cabout"] - 1 : pages["cg"] - 1]), output)
        if places(book) == pages:
            break
    else:
        if not draft:
            fail("the page numbers change in each print")
    writer = PdfWriter(clone_from=book)
    writer.add_metadata({"/Author": "EstebanPdN", "/Title": TITLE, "/Subject": "Native graphics for Nintendo 3DS"})
    writer.write(output)
    print(f"{output}: {len(book.pages)} pages")


if __name__ == "__main__":
    main()
