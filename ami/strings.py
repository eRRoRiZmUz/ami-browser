#!/usr/bin/env python3
"""Say "Ami Browser" instead of "Chromium" in the interface, keeping every translation.

A translation is found by a number made from the English text, so changing that text alone
would lose it. This works out the new numbers and moves the translations over.
Messages that credit the Chromium project or its authors are left alone. Safe to run again.

usage: strings.py <chromium src>
"""
import re, sys
from pathlib import Path

src = Path(sys.argv[1]).resolve()
# grit always comes from the full source, src may be a partial copy.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "build/src/tools/grit"))
from grit import grd_reader  # noqa: E402
from grit.node import message  # noqa: E402

# The English texts, and where their translations are.
SETS = [("chrome/app/chromium_strings.grd", "resources/chromium_strings_*.xtb"),
        ("components/components_chromium_strings.grd", "strings/components_chromium_strings_*.xtb")]
KEEP = re.compile(r"Chromium ?OS|Chromium Authors|Chromium open|Chromium project|Chromium closed|Chromium iOS|Chromium developers"
                  r"|made possible by")
NAME = re.compile(r"\bChromium\b")
BODY = re.compile(r"(<message\b[^>]*>)(.*?)(</message>)", re.S)


def settings(files):
    """Every build setting named in the files, all off: messages for all settings are read anyway."""
    names = set()
    for f in files:
        for expr in re.findall(r'<if expr="([^"]+)"', f.read_text()):
            names.update(re.findall(r"[A-Za-z_]\w*", expr))
    return {n: False for n in names if not n.startswith("is_")}


def ids(grd, files):
    root = grd_reader.Parse(str(grd), defines=settings(files), target_platform="darwin")
    found = []
    for node in root.Preorder():
        if isinstance(node, message.MessageNode):
            found.append((node.attrs["name"], [c.GetMessage().GetId() for c in node.GetCliques()]))
    return found


def rename(match):
    body = match[2]
    return match[0] if KEEP.search(body) else match[1] + NAME.sub("Ami Browser", body) + match[3]


def run(grd, xtbs):
    files = [grd] + sorted({grd.parent / f for f in re.findall(r'<part file="([^"]+)"', grd.read_text())})
    before = ids(grd, files)
    texts = {f: f.read_text() for f in files}
    try:
        for f in files:
            f.write_text(BODY.sub(rename, texts[f]))
        after = ids(grd, files)
        assert [n for n, _ in before] == [n for n, _ in after], "messages moved"
        moved = {a: b for (_, x), (_, y) in zip(before, after) for a, b in zip(x, y) if a != b}
    except BaseException:
        for f, text in texts.items():
            f.write_text(text)
        raise

    changed = 0
    for xtb in sorted(grd.parent.glob(xtbs)):
        text = xtb.read_text()
        seen = set(re.findall(r'<translation id="(\d+)"', text))

        def move(match):
            nonlocal changed
            new = moved.get(match[1])
            # The new number can already be there when two messages differ only by name.
            if new is None or new in seen:
                return match[0]
            changed += 1
            seen.add(new)
            return f'<translation id="{new}">' + NAME.sub("Ami Browser", match[2]) + "</translation>"

        xtb.write_text(re.sub(r'<translation id="(\d+)">(.*?)</translation>', move, text, flags=re.S))
    print(f"{len(moved)} messages renamed, {changed} translations moved")


for name, xtbs in SETS:
    run(src / name, xtbs)
