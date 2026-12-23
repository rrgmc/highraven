#!/usr/bin/env python3
"""Makes resources/icons/icons.tsv, the icons that a pill can have, from favdir's icon set.

    python3 tools/icons/make_icons.py <favdir>/resources/actionicons/icons.tsv

Run it to update the icons, and commit what it writes; the build does not run it. Then bring the
versions in licenses/icons.txt up to date. docs/pills.md says what the fields are.

Every shape becomes path data, so that a program needs no SVG reader. The flags of arcs are written
apart ("0 0 1 5 5" for "0 015 5"), since not every reader of path data takes them joined. Every path
begins with an absolute move, since the shapes of an icon are joined into one.
"""

import re
import sys
from pathlib import Path

ELEMENT = re.compile(r"<(\w+)((?:\s[\w-]+=\"[^\"]*\")*)\s*/>")
ATTRIBUTE = re.compile(r'([\w-]+)="([^"]*)"')
NUMBER = re.compile(r"[\s,]*([-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?)")
FLAG = re.compile(r"[\s,]*([01])")
COMMAND = re.compile(r"[\s,]*([MmLlHhVvCcSsQqTtAaZz])")
COUNTS = {"m": 2, "l": 2, "h": 1, "v": 1, "c": 6, "s": 4, "q": 4, "t": 2, "a": 7, "z": 0}


def number(value):
    text = f"{value:.4f}".rstrip("0").rstrip(".")
    return "0" if text == "-0" else text


def plain(data):
    """The same path, to be joined to another, with a space around every flag of an arc."""
    out = []
    at = 0
    while data[at:].strip():
        found = COMMAND.match(data, at)
        if not found:
            raise ValueError(f"no command at {at}: {data[at:at + 20]!r}")
        command = found[1]
        at = found.end()
        count = COUNTS[command.lower()]
        if not count:
            out.append(command)
            continue
        numbers = []
        while True:
            pattern = FLAG if command in "Aa" and len(numbers) % 7 in (3, 4) else NUMBER
            found = pattern.match(data, at)
            if not found:
                break
            numbers.append(found[1])
            at = found.end()
        if not numbers or len(numbers) % count:
            raise ValueError(f"{command} has {len(numbers)} numbers")
        if command == "m" and not out:
            # The first move is absolute whatever its letter, but what follows it is relative.
            out.append("M" + " ".join(numbers[:2]))
            if len(numbers) == 2:
                continue
            command, numbers = "l", numbers[2:]
        out.append(command + " ".join(numbers))
    return "".join(out)


def ellipse(cx, cy, rx, ry):
    radii = f"{number(rx)} {number(ry)}"
    return (f"M{number(cx - rx)} {number(cy)}"
            f"A{radii} 0 1 0 {number(cx + rx)} {number(cy)}"
            f"A{radii} 0 1 0 {number(cx - rx)} {number(cy)}Z")


def rectangle(x, y, width, height, rx, ry):
    # SVG: one that is missing is as the other, and neither is more than half of its side.
    rx, ry = (ry if rx is None else rx) or 0, (rx if ry is None else ry) or 0
    rx, ry = min(rx, width / 2), min(ry, height / 2)
    if not rx or not ry:
        return f"M{number(x)} {number(y)}h{number(width)}v{number(height)}h{number(-width)}Z"
    across, down = number(width - 2 * rx), number(height - 2 * ry)
    radii, a, b = f"{number(rx)} {number(ry)} 0 0 1", number(rx), number(ry)
    return (f"M{number(x + rx)} {number(y)}h{across}a{radii} {a} {b}v{down}"
            f"a{radii} -{a} {b}h-{across}a{radii} -{a} -{b}v-{down}a{radii} {a} -{b}Z")


def path_of(shape, attributes):
    def value(name, default=0.0):
        return float(attributes[name]) if name in attributes else default

    if shape == "path":
        return plain(attributes["d"])
    if shape == "circle":
        return ellipse(value("cx"), value("cy"), value("r"), value("r"))
    if shape == "ellipse":
        return ellipse(value("cx"), value("cy"), value("rx"), value("ry"))
    if shape == "rect":
        return rectangle(value("x"), value("y"), value("width"), value("height"),
                         value("rx", None), value("ry", None))
    if shape == "line":
        start = f"M{number(value('x1'))} {number(value('y1'))}"
        end = f"L{number(value('x2'))} {number(value('y2'))}"
        # The round pen makes a dot of a line with no length, but not every reader draws one.
        return start + ("h.01" if start[1:] == end[1:] else end)
    if shape in ("polyline", "polygon"):
        points = NUMBER.findall(attributes["points"])
        return "M" + " ".join(points) + ("Z" if shape == "polygon" else "")
    raise ValueError(f"unexpected shape {shape}")


def convert(line):
    icon_id, title, colour, keywords, markup = line.split("\t")
    if ELEMENT.sub("", markup).strip():
        raise ValueError("unexpected markup")
    rule, lines, fill = "", "", ""
    for shape, rest in ELEMENT.findall(markup):
        attributes = dict(ATTRIBUTE.findall(rest))
        path = path_of(shape, attributes)
        if attributes.get("fill-rule") == "evenodd":
            rule = "evenodd"
        # A logo is filled. A line icon is drawn with a pen, and a few of its dots are filled too.
        if not colour:
            lines += path
        if colour or attributes.get("fill", "none") != "none":
            fill += path
    return "\t".join([icon_id, title, colour, keywords, rule, lines, fill])


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    made = []
    for line in Path(sys.argv[1]).read_text(encoding="utf-8").splitlines():
        try:
            made.append(convert(line))
        except (ValueError, KeyError) as error:
            raise SystemExit(f"{line.split(chr(9))[0]}: {error}") from error
    out = Path(__file__).resolve().parents[2] / "resources/icons/icons.tsv"
    out.parent.mkdir(parents=True, exist_ok=True)
    with open(out, "w", encoding="utf-8", newline="\n") as file:
        file.write("\n".join(made) + "\n")
    print(f"wrote {len(made)} icons, {out.stat().st_size / 1e6:.1f} MB")


main()
