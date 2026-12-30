# Purpose: Compile one keyboard specification to native constant tables.
import json
import string
from pathlib import Path
from palette import SLOTS, palette

spec = json.loads(Path("shared/layout.json").read_text())
directions = ["nw", "ne", "sw", "se", "w", "e", "n", "s"]
columns = len(spec["rows"][0])
keys = []
for row, tokens in enumerate(spec["rows"]):
    x = 0
    for token in tokens:
        center = token[0]
        flicks = token[1] if len(token) > 1 else {}
        width = token[2] if len(token) > 2 else 1
        if type(width) is not int or width < 1 or (row < 3 and width != 1):
            raise ValueError(f"Invalid column span: {token}")
        if set(flicks) - set(directions):
            raise ValueError(f"Invalid key {token}")
        values = [center] + [flicks.get(d, "") for d in directions]
        labels = [spec["labels"].get(v, v) for v in values]
        keys.append((x, row, width, values, labels))
        x += width
    if x != columns:
        raise ValueError(f"Invalid row width: {row}")

chars = {c for key in keys for c in key[3] if len(c) == 1}
shifted = spec["shifted"]
if not shifted.keys() <= {k[3][0] for k in keys}:
    raise ValueError("Shift mapping requires a center key")
chars.update(shifted.values())
missing = set(string.printable[:-6]) - chars - set(string.ascii_uppercase)
if missing or len(spec["rows"]) != 4:
    raise ValueError(f"Incomplete layout: {missing}")


def neighbors(index):
    x, y, width = keys[index][:3]
    # Use the left middle column on even spans.
    column = x + (width - 1) // 2
    line = [i for i, k in enumerate(keys) if k[1] == y]
    pos = line.index(index)
    yield line[pos - 1]
    yield line[(pos + 1) % len(line)]
    for step in (-1, 1):
        yield next(
            i
            for i, k in enumerate(keys)
            if k[1] == (y + step) % 4 and k[0] <= column < k[0] + k[2]
        )


def array(values):
    return "{" + ", ".join(json.dumps(v, ensure_ascii=False) for v in values) + "}"


c = [f"#define COLUMNS {columns}", "static const Key keys[] = {"]
java = [
    "package wine.dawn.padboard;",
    "final class Layout {",
    f"static final int COLUMNS = {columns};",
    "static final Key[] KEYS = {",
]
for index, (x, row, width, values, labels) in enumerate(keys):
    args = f"{x}, {row}, {width}, "
    moves = array(neighbors(index))
    c.append("{" + args + array(values) + ", " + array(labels) + ", " + moves + "},")
    # Android has neither a left-stick pointer mode nor slide mode.
    desktop = {"comb", "slide"}
    labels = ["" if v in desktop else s for v, s in zip(values, labels)]
    values = ["" if v in desktop else v for v in values]
    java.append(
        "new Key("
        + args
        + "new String[]"
        + array(values)
        + ", new String[]"
        + array(labels)
        + ", new int[]"
        + moves
        + "),"
    )
c.append("};")
java.append("};")
for method, table in [("shifted", "shifted"), ("compact", "compact_labels")]:
    c.append("static const char *const " + table + "[][2] = {")
    java.append("static String " + method + "(String key) { switch(key) {")
    for base, value in spec[method].items():
        c.append(array([base, value]) + ",")
        java.append(f"case {json.dumps(base)}: return {json.dumps(value)};")
    c.append("};")
    java.append("default: return key; }}")
start = next(i for i, k in enumerate(keys) if k[3][0] == "g")
for key in ("space", "nav"):
    index = next(i for i, k in enumerate(keys) if k[3][0] == key)
    c.append(f"#define {key.upper()}_INDEX {index}")
    java.append(f"static final int {key.upper()}_INDEX = {index};")
c.append(f"#define START {start}")
java.append(f"static final int START = {start};")
defaults = ",".join("0x" + channel for channel in palette(20))
header = [
    "#pragma once",
    "extern unsigned colors[7];",
    "#define DEFAULT_COLORS {" + defaults + "}",
]
for i, name in enumerate(SLOTS):
    header.append(f"#define {name.upper()}_RGB colors[{i}]")
    java.append(f"static final int {name.upper()} = {i};")
Path("build/palette.h").write_text("\n".join(header) + "\n")
java.append("static final int[][] COLORS = {")
for hue in range(360):
    java.append("{" + ",".join("0xff" + color for color in palette(hue)) + "},")
java.append("};")
java.append("}")
for name, lines in [("layout.h", c), ("Layout.java", java)]:
    Path("build", name).write_text("\n".join(lines) + "\n")
