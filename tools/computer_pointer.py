#!/usr/bin/env python3
"""Absolute/relative virtual mouse for the local Wayland session via uinput."""

from __future__ import annotations

import argparse
import sys
import time

from evdev import AbsInfo, UInput, ecodes as e

SCREEN_W = 1707  # logical (KWin scale 1.5)
SCREEN_H = 1067
SCALE = 1.5


def make_mouse(direct: bool = True) -> UInput:
    cap = {
        e.EV_ABS: [
            (e.ABS_X, AbsInfo(0, 0, SCREEN_W - 1, 0, 0, 0)),
            (e.ABS_Y, AbsInfo(0, 0, SCREEN_H - 1, 0, 0, 0)),
        ],
        e.EV_KEY: [e.BTN_LEFT, e.BTN_RIGHT, e.BTN_MIDDLE],
        e.EV_REL: [e.REL_X, e.REL_Y],
    }
    return UInput(
        cap,
        name="dsh-virtual-mouse",
        version=1,
        input_props=[e.INPUT_PROP_DIRECT] if direct else None,
    )


def move_abs(ui: UInput, x: int, y: int) -> None:
    x = max(0, min(SCREEN_W - 1, x))
    y = max(0, min(SCREEN_H - 1, y))
    ui.write(e.EV_ABS, e.ABS_X, x)
    ui.write(e.EV_ABS, e.ABS_Y, y)
    ui.syn()


def move_rel(ui: UInput, dx: int, dy: int) -> None:
    ui.write(e.EV_REL, e.REL_X, dx)
    ui.write(e.EV_REL, e.REL_Y, dy)
    ui.syn()


def click(ui: UInput, button: int = e.BTN_LEFT, count: int = 1) -> None:
    for _ in range(count):
        ui.write(e.EV_KEY, button, 1)
        ui.syn()
        time.sleep(0.03)
        ui.write(e.EV_KEY, button, 0)
        ui.syn()
        time.sleep(0.12)


def main() -> int:
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    a = sub.add_parser("abs")
    a.add_argument("x", type=int, help="logical X")
    a.add_argument("y", type=int, help="logical Y")
    a.add_argument("--physical", action="store_true", help="inputs are screenshot pixels")
    r = sub.add_parser("rel")
    r.add_argument("dx", type=int)
    r.add_argument("dy", type=int)
    c = sub.add_parser("click")
    c.add_argument("button", nargs="?", default="left", choices=["left", "right", "middle"])
    c.add_argument("--count", type=int, default=1)
    args = ap.parse_args()

    ui = make_mouse(direct=True)
    try:
        if args.cmd == "abs":
            x, y = args.x, args.y
            if args.physical:
                x = int(round(x / SCALE))
                y = int(round(y / SCALE))
            move_abs(ui, x, y)
        elif args.cmd == "rel":
            move_rel(ui, args.dx, args.dy)
        elif args.cmd == "click":
            btn = {"left": e.BTN_LEFT, "right": e.BTN_RIGHT, "middle": e.BTN_MIDDLE}[args.button]
            click(ui, btn, args.count)
        time.sleep(0.15)
    finally:
        for btn in (e.BTN_LEFT, e.BTN_RIGHT, e.BTN_MIDDLE):
            try:
                ui.write(e.EV_KEY, btn, 0)
            except Exception:
                pass
        ui.syn()
        ui.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
