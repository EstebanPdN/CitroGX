"""Check that the images work as separate files on GitHub, and that every local link has a target."""

import re
import sys
from pathlib import Path
from xml.etree import ElementTree

root = Path(__file__).resolve().parents[1]
errors = []
for image in (root / "docs").rglob("*.svg"):
    try:
        ElementTree.parse(image)
    except ElementTree.ParseError as error:
        errors.append(f"{image.relative_to(root)}: {error}")


def anchors(page, known={}):
    """The names that GitHub gives to the headings of a page."""
    if page not in known:
        names, count = set(), {}
        for title in re.findall(r"^#{1,6} (.+)", re.sub(r"^```.*?^```", "", page.read_text("utf-8"), flags=re.S | re.M), re.M):
            title = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", title)
            name = re.sub(r"[^\w\- ]", "", title.strip().lower()).replace(" ", "-")
            names.add(f"{name}-{count[name]}" if name in count else name)
            count[name] = count.get(name, 0) + 1
        known[page] = names
    return known[page]


folders = ["docs", "examples", "hd", "host", "include", "src", "tests", "tools"]
pages = [*root.glob("*.md"), *(page for folder in folders for page in (root / folder).rglob("*.md"))]
links = 0
for page in sorted(pages):
    text = re.sub(r"^```.*?^```", "", page.read_text("utf-8"), flags=re.S | re.M)
    for link in re.finditer(r'\]\(([^)\s]+)\)|\b(?:src|srcset|href)="([^"]+)"', text):
        link = link[1] or link[2]
        if re.match(r"[a-z]+:", link):
            continue
        links += 1
        path, _, anchor = link.partition("#")
        target = page.parent / path if path else page
        if not target.exists():
            errors.append(f"{page.relative_to(root)}: missing {link}")
        elif anchor and target.suffix == ".md" and anchor not in anchors(target):
            errors.append(f"{page.relative_to(root)}: no heading for {link}")

if errors:
    sys.exit("\n".join(errors))
print(f"{links} links and images on {len(pages)} pages")
