#!/usr/bin/env python3
"""Minimal keyboard/mouse injection for the local Wayland session via uinput.

Requires read/write access to /dev/uinput (this machine has an ACL for the
current user). Intended for driving the KRDC window during capture setup.

Examples:
    python3 tools/computer_input.py key ctrl+esc
    python3 tools/computer_input.py type "powershell"
    python3 tools/computer_input.py key enter
"""

from __future__ import annotations

import argparse
import sys
import time

from evdev import UInput, ecodes as e

# US layout: char -> (keycode, needs_shift)
CHARS = {}
for c in "abcdefghijklmnopqrstuvwxyz":
    CHARS[c] = (getattr(e, "KEY_" + c.upper()), False)
    CHARS[c.upper()] = (getattr(e, "KEY_" + c.upper()), True)
for c, code in {
    "1": e.KEY_1, "2": e.KEY_2, "3": e.KEY_3, "4": e.KEY_4, "5": e.KEY_5,
    "6": e.KEY_6, "7": e.KEY_7, "8": e.KEY_8, "9": e.KEY_9, "0": e.KEY_0,
    "-": e.KEY_MINUS, "=": e.KEY_EQUAL, "[": e.KEY_LEFTBRACE,
    "]": e.KEY_RIGHTBRACE, "\\": e.KEY_BACKSLASH, ";": e.KEY_SEMICOLON,
    "'": e.KEY_APOSTROPHE, ",": e.KEY_COMMA, ".": e.KEY_DOT, "/": e.KEY_SLASH,
    "`": e.KEY_GRAVE, " ": e.KEY_SPACE,
}.items():
    CHARS[c] = (code, False)
for c, base in {
    "!": "1", "@": "2", "#": "3", "$": "4", "%": "5", "^": "6", "&": "7",
    "*": "8", "(": "9", ")": "0", "_": "-", "+": "=", "{": "[", "}": "]",
    "|": "\\", ":": ";", '"': "'", "<": ",", ">": ".", "?": "/", "~": "`",
}.items():
    CHARS[c] = (CHARS[base][0], True)
CHARS["\n"] = (e.KEY_ENTER, False)
CHARS["\t"] = (e.KEY_TAB, False)

MODS = {
    "ctrl": e.KEY_LEFTCTRL,
    "control": e.KEY_LEFTCTRL,
    "shift": e.KEY_LEFTSHIFT,
    "alt": e.KEY_LEFTALT,
    "meta": e.KEY_LEFTMETA,
    "win": e.KEY_LEFTMETA,
    "super": e.KEY_LEFTMETA,
}
KEYS = {
    "enter": e.KEY_ENTER, "return": e.KEY_ENTER, "tab": e.KEY_TAB,
    "esc": e.KEY_ESC, "escape": e.KEY_ESC, "space": e.KEY_SPACE,
    "backspace": e.KEY_BACKSPACE, "delete": e.KEY_DELETE,
    "up": e.KEY_UP, "down": e.KEY_DOWN, "left": e.KEY_LEFT, "right": e.KEY_RIGHT,
    "home": e.KEY_HOME, "end": e.KEY_END, "pageup": e.KEY_PAGEUP,
    "pagedown": e.KEY_PAGEDOWN, "f2": e.KEY_F2, "f4": e.KEY_F4,
    "f5": e.KEY_F5, "f12": e.KEY_F12,
}


def make_uinput() -> UInput:
    keys = sorted({code for code, _ in CHARS.values()} | set(KEYS.values()) | set(MODS.values()))
    keys += [e.KEY_LEFTSHIFT, e.KEY_LEFTCTRL, e.KEY_LEFTALT, e.KEY_LEFTMETA]
    return UInput(
        {e.EV_KEY: sorted(set(keys)), e.EV_REL: [e.REL_X, e.REL_Y]},
        name="dsh-virtual-input",
        version=0x1,
    )


def tap(ui: UInput, code: int, mods: list[int] | None = None, delay: float = 0.02) -> None:
    mods = mods or []
    for m in mods:
        ui.write(e.EV_KEY, m, 1)
    ui.syn()
    time.sleep(delay)
    ui.write(e.EV_KEY, code, 1)
    ui.syn()
    time.sleep(delay)
    ui.write(e.EV_KEY, code, 0)
    ui.syn()
    time.sleep(delay)
    for m in reversed(mods):
        ui.write(e.EV_KEY, m, 0)
    ui.syn()
    time.sleep(delay)


def parse_key(spec: str) -> tuple[list[int], int]:
    parts = [p.strip().lower() for p in spec.split("+") if p.strip()]
    if not parts:
        raise ValueError("empty key spec")
    mods = []
    for p in parts[:-1]:
        if p not in MODS:
            raise ValueError(f"unknown modifier: {p}")
        mods.append(MODS[p])
    last = parts[-1]
    if last in MODS:
        # tap a modifier alone
        return [], MODS[last]
    if last in KEYS:
        return mods, KEYS[last]
    if len(last) == 1 and last in CHARS:
        code, shift = CHARS[last]
        if shift:
            mods.append(e.KEY_LEFTSHIFT)
        return mods, code
    if last.startswith("KEY_"):
        return mods, getattr(e, last)
    raise ValueError(f"unknown key: {last}")


def main() -> int:
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    t = sub.add_parser("type")
    t.add_argument("text")
    t.add_argument("--delay", type=float, default=0.012)
    k = sub.add_parser("key")
    k.add_argument("spec")
    s = sub.add_parser("sleep")
    s.add_argument("ms", type=int)
    args = ap.parse_args()

    if args.cmd == "sleep":
        time.sleep(args.ms / 1000.0)
        return 0

    ui = make_uinput()
    try:
        if args.cmd == "type":
            for ch in args.text:
                if ch not in CHARS:
                    print(f"skip unsupported char: {ch!r}", file=sys.stderr)
                    continue
                code, shift = CHARS[ch]
                tap(ui, code, [e.KEY_LEFTSHIFT] if shift else [], args.delay)
        elif args.cmd == "key":
            mods, code = parse_key(args.spec)
            tap(ui, code, mods)
    finally:
        # Release everything to avoid stuck keys.
        for code in list(KEYS.values()) + list(MODS.values()) + [c for c, _ in CHARS.values()]:
            try:
                ui.write(e.EV_KEY, code, 0)
            except Exception:
                pass
        ui.syn()
        ui.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
