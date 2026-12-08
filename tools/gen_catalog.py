#!/usr/bin/env python3
"""Generate include/catalog.rh from ui/block-catalog.json.

The Pocket Up palette is lowered into generated lookup functions
(match on i64 -> str / i64). UI-side labels live in the native HUD
(PocketCatCatalog.java, emitted by the same JSON); the .rn core only
needs the engine mappings (ctrl/act) and index arithmetic.

Usage:
    python3 tools/gen_catalog.py            # write include/catalog.rh
    python3 tools/gen_catalog.py --check    # fail if the file is stale
"""

from __future__ import annotations

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CATALOG_JSON = ROOT / "ui" / "block-catalog.json"
OUTPUT = ROOT / "include" / "catalog.rh"
OUTPUT_C = ROOT / "include" / "catalog.h"

# Pocket Up control-flow block ids -> engine control codes.
CTRL = {
    "repeat": 1,
    "for": 2,
    "foreach": 3,
    "cycleForever": 4,
    "repeatIsTrue": 5,
    "waitIfTrue": 6,
    "waitIfTrue2": 6,
    "if": 7,
    "if (2)": 7,
    "ifElse (2)": 8,
    "else": 9,
    "endIf": 10,
    "endRepeat": 11,
    "endCycleForever": 12,
    "endFor": 13,
    "endForeach": 14,
    "endWait": 15,
}

# Pocket Up behaviour ids -> engine action codes (mirrors src/scene.rs).
ACT = {
    "setPosition": 1,
    "setPositionX": 2,
    "setPositionY": 3,
    "editPositionX": 4,
    "editPositionY": 5,
    "goSteps": 6,
    "jump": 7,
    "jumpX": 8,
    "jumpY": 9,
    "jumpYIf": 10,
    "speedStepsToSecoond": 11,
    "setGravityAllObjects": 12,
    "setGravityScale": 13,
    "setSize": 20,
    "editSize": 21,
    "setAlpha": 22,
    "editAlpha": 23,
    "setBrightness": 24,
    "editBrightness": 25,
    "setColor": 26,
    "editColor": 27,
    "setRotate": 28,
    "editRotateLeft": 29,
    "editRotateRight": 30,
    "rotateLeftForever": 31,
    "rotateRightForever": 32,
    "nextImage": 33,
    "previousImage": 34,
    "hide": 35,
    "show": 36,
    "setVariable": 40,
    "fbSetValue": 41,
    "editVariable": 42,
    "deleteVariable": 43,
    "setVariableToRandom": 44,
    "addElementArray": 45,
    "deleteElementArray": 46,
    "deleteAllElementsArray": 47,
    "pasteElementArray": 48,
    "replaceElementArray": 49,
    "deleteClone": 50,
    "deleteAllClones": 51,
    "clone": 52,
    "startClone": 53,
}

BLOCKS_PER_PAGE = 3
CATS_PER_PAGE = 3

# Event-category ids that only switch the active event (no brick is added).
TOUCH_EVENT_IDS = {"touchObject", "touchScreen", "onTouchObject", "onTouchScreen"}


def c_str(value: str) -> str:
    out = value.replace('\\', '\\\\').replace('"', '\\"')
    return '"' + out + '"'


def rn_str(value: str) -> str:
    out = value.replace("\\", "\\\\").replace('"', '\\"')
    out = out.replace("\n", "\\n").replace("\t", "\\t").replace("\r", "\\r")
    return f'"{out}"'


def color_int(hex_color: str) -> int:
    return int(hex_color.strip().lstrip("#"), 16)


def match_str_fn(name: str, param: str, cases: list[tuple[int, str]], fallback: str) -> str:
    lines = [f"fn {name}({param}: i64) -> str {{", f"    return match {param} {{"]
    for key, value in cases:
        lines.append(f"        {key} => {rn_str(value)},")
    lines.append(f"        _ => {rn_str(fallback)},")
    lines.append("    };")
    lines.append("}")
    return "\n".join(lines)


def match_int_fn(name: str, param: str, cases: list[tuple[int, int]], fallback: int) -> str:
    lines = [f"fn {name}({param}: i64) -> i64 {{", f"    return match {param} {{"]
    for key, value in cases:
        lines.append(f"        {key} => {value},")
    lines.append(f"        _ => {fallback},")
    lines.append("    };")
    lines.append("}")
    return "\n".join(lines)


def generate() -> str:
    catalog = json.loads(CATALOG_JSON.read_text(encoding="utf-8"))
    if not isinstance(catalog, list) or not catalog:
        raise SystemExit("block-catalog.json must be a non-empty list")

    flat: list[tuple[int, dict, dict]] = []
    cat_first: list[int] = []
    cat_size: list[int] = []
    offset = 0
    for cat_index, category in enumerate(catalog):
        blocks = category.get("blocks") or []
        if not blocks:
            raise SystemExit(f"category {category.get('id')} has no blocks")
        cat_first.append(offset)
        cat_size.append(len(blocks))
        for block in blocks:
            flat.append((cat_index, category, block))
        offset += len(blocks)

    total = len(flat)
    cat_pages = (len(catalog) + CATS_PER_PAGE - 1) // CATS_PER_PAGE

    parts: list[str] = []
    parts.append(
        "// GENERATED FILE — run `python3 tools/gen_catalog.py` after editing\n"
        "// ui/block-catalog.json. Lowers the Pocket Up palette into Ran lookup\n"
        "// functions for the .rn core (engine mappings + index arithmetic).\n"
    )

    parts.append(match_str_fn("cat_title", "c", [
        (i, category["title"]) for i, category in enumerate(catalog)
    ], "Категория"))
    parts.append("")
    parts.append(match_int_fn("cat_color", "c", [
        (i, color_int(category["color"])) for i, category in enumerate(catalog)
    ], 0x607D8B))
    parts.append("")
    parts.append(match_int_fn("cat_first", "c", [
        (i, first) for i, first in enumerate(cat_first)
    ], 0))
    parts.append("")
    parts.append(match_int_fn("cat_size", "c", [
        (i, size) for i, size in enumerate(cat_size)
    ], 0))
    parts.append("")
    parts.append(f"fn cat_count() -> i64 {{ return {len(catalog)}; }}")
    parts.append(f"fn cat_pages() -> i64 {{ return {cat_pages}; }}")
    parts.append(f"fn block_count() -> i64 {{ return {total}; }}")
    parts.append("")

    parts.append(match_str_fn("block_title", "i", [
        (index, block["title"]) for index, (_, _, block) in enumerate(flat)
    ], "Блок"))
    parts.append("")
    parts.append(match_str_fn("block_id", "i", [
        (index, block["id"]) for index, (_, _, block) in enumerate(flat)
    ], ""))
    parts.append("")
    parts.append(match_int_fn("block_cat", "i", [
        (index, cat_index) for index, (cat_index, _, _) in enumerate(flat)
    ], -1))
    parts.append("")
    parts.append(match_int_fn("block_ctrl", "i", [
        (index, CTRL[block["id"]])
        for index, (_, _, block) in enumerate(flat)
        if block["id"] in CTRL
    ], 0))
    parts.append("")
    parts.append(match_int_fn("block_act", "i", [
        (index, ACT[block["id"]])
        for index, (_, _, block) in enumerate(flat)
        if block["id"] in ACT
    ], 0))
    parts.append("")

    return "\n".join(parts)


def generate_c() -> str:
    catalog = json.loads(CATALOG_JSON.read_text(encoding="utf-8"))
    flat: list[tuple[int, dict, dict]] = []
    cat_first: list[int] = []
    cat_size: list[int] = []
    offset = 0
    for cat_index, category in enumerate(catalog):
        blocks = category.get("blocks") or []
        cat_first.append(offset)
        cat_size.append(len(blocks))
        for block in blocks:
            flat.append((cat_index, category, block))
        offset += len(blocks)

    lines: list[str] = []
    lines.append("/* GENERATED FILE — run `python3 tools/gen_catalog.py` after editing")
    lines.append("   ui/block-catalog.json. C-side catalog for the shared raylib UI. */")
    lines.append("#ifndef POCKETCAT_CATALOG_H")
    lines.append("#define POCKETCAT_CATALOG_H")
    lines.append("")
    lines.append(f"#define PC_CAT_COUNT {len(catalog)}")
    lines.append(f"#define PC_BLOCK_COUNT {len(flat)}")
    lines.append("")
    lines.append("static const char *const PC_CAT_TITLE[PC_CAT_COUNT] = {")
    for _, category in enumerate(catalog):
        lines.append(f"    {c_str(category['title'])},")
    lines.append("};")
    lines.append("")
    lines.append("static const int PC_CAT_COLOR[PC_CAT_COUNT] = {")
    for category in enumerate(catalog):
        lines.append(f"    0x{color_int(category[1]['color']):06x},")
    lines.append("};")
    lines.append("")
    lines.append("static const int PC_CAT_FIRST[PC_CAT_COUNT] = {")
    lines.append("    " + ", ".join(str(v) for v in cat_first) + ",")
    lines.append("};")
    lines.append("")
    lines.append("static const int PC_CAT_SIZE[PC_CAT_COUNT] = {")
    lines.append("    " + ", ".join(str(v) for v in cat_size) + ",")
    lines.append("};")
    lines.append("")
    lines.append("static const char *const PC_BLOCK_TITLE[PC_BLOCK_COUNT] = {")
    for _, _, block in flat:
        lines.append(f"    {c_str(block['title'])},")
    lines.append("};")
    lines.append("")
    lines.append("static const int PC_BLOCK_CAT[PC_BLOCK_COUNT] = {")
    nums = [str(ci) for ci, _, _ in flat]
    for i in range(0, len(nums), 12):
        lines.append("    " + ", ".join(nums[i:i + 12]) + ",")
    lines.append("};")
    lines.append("")
    lines.append("#endif /* POCKETCAT_CATALOG_H */")
    return "\n".join(lines) + "\n"


def main() -> int:
    text = generate()
    text_c = generate_c()
    if "--check" in sys.argv:
        ok = True
        for path, want in ((OUTPUT, text), (OUTPUT_C, text_c)):
            current = path.read_text(encoding="utf-8") if path.exists() else ""
            if current != want:
                print(f"{path} is stale — run python3 tools/gen_catalog.py", file=sys.stderr)
                ok = False
        if not ok:
            return 1
        print(f"{OUTPUT}: OK")
        print(f"{OUTPUT_C}: OK")
        return 0
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    OUTPUT.write_text(text, encoding="utf-8")
    OUTPUT_C.write_text(text_c, encoding="utf-8")
    print(f"wrote {OUTPUT} ({len(text.splitlines())} lines)")
    print(f"wrote {OUTPUT_C} ({len(text_c.splitlines())} lines)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
