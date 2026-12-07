#!/usr/bin/env python3
"""Lightweight static checks for the PocketCat Ran sources.

The real gate is `rn check` in CI; this linter catches the mechanical
mistakes that otherwise waste a CI round-trip:

  * unbalanced () {} [] / unterminated strings
  * arity mismatches on our own fn definitions vs call sites
  * button()/label() with a non-literal caption (Ran requires literals)
  * import "include/..." targets that do not exist
  * main.rn drifting from the Android startup shim test/capsule_shooter.rn
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCES = [ROOT / "main.rn"] + sorted((ROOT / "include").glob("*.rh"))

KEYWORDS = {
    "fn", "let", "mut", "if", "else", "while", "for", "match", "return",
    "break", "continue", "print", "import", "imp", "spawn", "defer", "game",
    "true", "false", "unsafe", "struct", "enum", "as",
}
BUILTINS = {
    "button", "label", "pixel_rect", "image", "play_sound", "play_music",
    "stop_music", "joystick", "tick", "game", "scene3d", "box3d", "camera3d",
    "snake", "alloc_array", "array_len", "itoa", "imod", "iclamp",
    "now_ms", "time_ms", "file_exists", "read_file", "write_file",
    "json_has", "json_get_i64", "json_get_f64", "json_get_bool",
    "json_get_str", "json_get_raw", "json_number",
}


class Tok:
    __slots__ = ("kind", "value", "line")

    def __init__(self, kind: str, value: str, line: int) -> None:
        self.kind = kind  # ident | punct | string | number
        self.value = value
        self.line = line

    def __repr__(self) -> str:  # pragma: no cover
        return f"{self.kind}:{self.value}@{self.line}"


def tokenize(text: str, path: Path) -> list[Tok]:
    toks: list[Tok] = []
    i = 0
    line = 1
    n = len(text)
    while i < n:
        ch = text[i]
        if ch == "\n":
            line += 1
            i += 1
            continue
        if ch in " \t\r":
            i += 1
            continue
        if ch == "/" and i + 1 < n and text[i + 1] == "/":
            while i < n and text[i] != "\n":
                i += 1
            continue
        if ch == '"':
            start_line = line
            i += 1
            buf: list[str] = []
            closed = False
            while i < n:
                c = text[i]
                if c == "\\" and i + 1 < n:
                    nxt = text[i + 1]
                    if nxt in 'ntr"\\':
                        buf.append(nxt)
                        i += 2
                        continue
                    raise SystemExit(f"{path}:{line}: unknown escape \\{nxt}")
                if c == '"':
                    i += 1
                    closed = True
                    break
                if c == "\n":
                    raise SystemExit(f"{path}:{line}: unterminated string")
                buf.append(c)
                i += 1
            if not closed:
                raise SystemExit(f"{path}:{start_line}: unterminated string")
            toks.append(Tok("string", "".join(buf), start_line))
            continue
        if ch.isdigit():
            start = i
            while i < n and (text[i].isalnum() or text[i] == "."):
                i += 1
            toks.append(Tok("number", text[start:i], line))
            continue
        if ch.isalpha() or ch == "_":
            start = i
            while i < n and (text[i].isalnum() or text[i] == "_"):
                i += 1
            toks.append(Tok("ident", text[start:i], line))
            continue
        # multi-char punctuation we care about
        for op in ("->", "=>", "==", "!=", "<=", ">=", "&&", "||", "<<", ">>"):
            if text.startswith(op, i):
                toks.append(Tok("punct", op, line))
                i += len(op)
                break
        else:
            toks.append(Tok("punct", ch, line))
            i += 1
    return toks


def match_paren(toks: list[Tok], open_idx: int) -> int:
    depth = 0
    for j in range(open_idx, len(toks)):
        v = toks[j].value
        if toks[j].kind == "punct" and v in "([{":
            depth += 1
        elif toks[j].kind == "punct" and v in ")]}":
            depth -= 1
            if depth == 0:
                return j
    raise SystemExit(f"unbalanced brackets starting at line {toks[open_idx].line}")


def check_balance(text: str, path: Path) -> None:
    stack: list[tuple[str, int]] = []
    i = 0
    line = 1
    n = len(text)
    pairs = {")": "(", "]": "[", "}": "{"}
    while i < n:
        ch = text[i]
        if ch == "\n":
            line += 1
            i += 1
            continue
        if ch == "/" and i + 1 < n and text[i + 1] == "/":
            while i < n and text[i] != "\n":
                i += 1
            continue
        if ch == '"':
            i += 1
            while i < n:
                if text[i] == "\\":
                    i += 2
                    continue
                if text[i] == '"':
                    i += 1
                    break
                if text[i] == "\n":
                    raise SystemExit(f"{path}:{line}: newline in string")
                i += 1
            continue
        if ch in "([{":
            stack.append((ch, line))
        elif ch in ")]}":
            if not stack or stack[-1][0] != pairs[ch]:
                raise SystemExit(f"{path}:{line}: unmatched {ch}")
            stack.pop()
        i += 1
    if stack:
        ch, ln = stack[-1]
        raise SystemExit(f"{path}:{ln}: unclosed {ch}")


def collect_fns(toks: list[Tok]) -> dict[str, tuple[int, bool, int]]:
    fns: dict[str, tuple[int, bool, int]] = {}
    for i, tok in enumerate(toks):
        if tok.kind == "ident" and tok.value == "fn":
            if i + 2 >= len(toks) or toks[i + 1].kind != "ident":
                raise SystemExit(f"line {tok.line}: malformed fn")
            name = toks[i + 1].value
            if toks[i + 2].value != "(":
                raise SystemExit(f"line {tok.line}: expected ( after fn {name}")
            close = match_paren(toks, i + 2)
            depth = 0
            params = 0
            for j in range(i + 3, close):
                v = toks[j].value
                if toks[j].kind == "punct" and v in "([{":
                    depth += 1
                elif toks[j].kind == "punct" and v in ")]}":
                    depth -= 1
                elif v == "," and depth == 0:
                    params += 1
            if close > i + 3:
                params += 1
            returns = close + 1 < len(toks) and toks[close + 1].value == "-"
            fns[name] = (params, returns, tok.line)
    return fns


def check_calls(toks: list[Tok], fns: dict[str, tuple[int, bool, int]]) -> None:
    for i, tok in enumerate(toks):
        if tok.kind != "ident" or tok.value not in fns:
            continue
        if i > 0 and toks[i - 1].kind == "ident" and toks[i - 1].value == "fn":
            continue
        if i + 1 >= len(toks) or toks[i + 1].value != "(":
            continue
        close = match_paren(toks, i + 1)
        depth = 0
        args = 0
        for j in range(i + 2, close):
            v = toks[j].value
            if toks[j].kind == "punct" and v in "([{":
                depth += 1
            elif toks[j].kind == "punct" and v in ")]}":
                depth -= 1
            elif v == "," and depth == 0:
                args += 1
        if close > i + 2:
            args += 1
        want = fns[tok.value][0]
        if args != want:
            raise SystemExit(
                f"line {tok.line}: {tok.value}() called with {args} args, defined with {want}"
            )


def check_unknown_calls(toks: list[Tok], fns: dict[str, tuple[int, bool, int]]) -> None:
    known = set(fns) | BUILTINS | KEYWORDS
    for i, tok in enumerate(toks):
        if tok.kind != "ident" or tok.value not in known:
            continue
        if i + 1 >= len(toks) or toks[i + 1].value != "(":
            continue
        if i > 0 and toks[i - 1].kind == "ident" and toks[i - 1].value == "fn":
            continue
        if i > 0 and toks[i - 1].kind == "punct" and toks[i - 1].value == ":":
            continue  # enum variant path
    # collect every `ident (` occurrence and report names that are neither a
    # defined function, a builtin, nor a keyword
    for i, tok in enumerate(toks):
        if tok.kind != "ident" or i + 1 >= len(toks) or toks[i + 1].value != "(":
            continue
        if i > 0 and toks[i - 1].kind == "ident" and toks[i - 1].value == "fn":
            continue
        if i > 0 and toks[i - 1].kind == "punct" and toks[i - 1].value == ":":
            continue
        if tok.value not in known:
            raise SystemExit(f"line {tok.line}: unknown function {tok.value}()")


def check_captions(toks: list[Tok]) -> None:
    for i, tok in enumerate(toks):
        if tok.kind == "ident" and tok.value in ("button", "label"):
            if i + 1 >= len(toks) or toks[i + 1].value != "(":
                continue
            nxt = toks[i + 2] if i + 2 < len(toks) else None
            if nxt is None or nxt.kind != "string":
                raise SystemExit(
                    f"line {tok.line}: {tok.value}() caption must be a string literal"
                )


def check_imports(path: Path) -> None:
    for m in re.finditer(r'^\s*import\s+"([^"]+)"\s*;', path.read_text(encoding="utf-8"), re.M):
        target = m.group(1)
        if target in ("json", "fs", "math", "time"):
            continue
        if not (ROOT / target).exists():
            raise SystemExit(f"{path.name}: import target missing: {target}")


def main() -> int:
    errors = 0
    all_toks: list[Tok] = []
    for path in SOURCES:
        text = path.read_text(encoding="utf-8")
        try:
            check_balance(text, path)
            toks = tokenize(text, path)
            check_captions(toks)
            check_imports(path)
            all_toks.extend(toks)
        except SystemExit as exc:
            print(exc, file=sys.stderr)
            errors += 1
    if errors:
        return 1
    fns = collect_fns(all_toks)
    try:
        check_calls(all_toks, fns)
    except SystemExit as exc:
        print(exc, file=sys.stderr)
        return 1
    shim = ROOT / "test" / "capsule_shooter.rn"
    if not shim.exists():
        print("test/capsule_shooter.rn missing (Android startup shim)", file=sys.stderr)
        return 1
    if shim.read_text(encoding="utf-8") != (ROOT / "main.rn").read_text(encoding="utf-8"):
        print(
            "test/capsule_shooter.rn differs from main.rn — copy main.rn over it",
            file=sys.stderr,
        )
        return 1
    print(f"lint OK: {len(SOURCES)} files, {len(fns)} functions")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
