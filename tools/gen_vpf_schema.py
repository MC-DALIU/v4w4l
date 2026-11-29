#!/usr/bin/env python3
"""Generate schema/vpf_schema.json from the V4W control panel .NET metadata.

This is a development-time tool. It needs `dnfile` (the project's research
venv has it) and the original V4W control panel, which is not distributed
with this project.

Usage:
    research/pyvenv/bin/python tools/gen_vpf_schema.py \
        --panel "/path/to/ViPER4WindowsCtrlPanel.exe" \
        --out schema/vpf_schema.json
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path

import dnfile

MAGIC = "ViPER4WindowsX"
HEADER_SIZE = 18  # 14-byte magic + 4-byte mode/version flags

MODE_META = {
    "_ParamOfMusicMode": ("music", 1, 740, [0, 1, 0, 0]),
    "_ParamOfMovieMode": ("movie", 2, 744, [0, 0, 1, 0]),
    "_ParamOfFreestyle": ("freestyle", 3, 796, [0, 0, 0, 1]),
}
BASE_TYPE = "_ParamOfBaseSystem"
BASE_SIZE = 368
LOCAL_PRESET_SIZE = 18 + BASE_SIZE + 740 + 744 + 796  # 2666


def cint(buf: bytes, i: int = 0) -> tuple[int, int]:
    """Read a .NET compressed unsigned integer."""
    x = buf[i]
    if x & 0x80 == 0:
        return x, i + 1
    if x & 0xC0 == 0x80:
        return ((x & 0x3F) << 8) | buf[i + 1], i + 2
    if x & 0xE0 == 0xC0:
        return ((x & 0x1F) << 24) | (buf[i + 1] << 16) | (buf[i + 2] << 8) | buf[i + 3], i + 4
    raise ValueError(f"bad compressed integer at {i}: {x:#x}")


def field_type(field) -> tuple[str, int, int | None, str | None]:
    """Return (kind, byte_size, count, element_kind) for a field row."""
    sig = field.Signature.value
    et = sig[1]

    if et == 0x08:
        return "i32", 4, None, None
    if et == 0x09:
        return "u32", 4, None, None
    if et == 0x0C:
        return "f32", 4, None, None

    if et == 0x1D:  # SZARRAY
        native = MARSHAL[id(field)]
        count, pos = cint(native, 1)
        elem = native[pos]
        if elem == 0x06 and count == 260:
            return "wchar_array", count * 2, count, "wchar"
        if elem == 0x0B:
            return "f32_array", count * 4, count, "f32"
        raise ValueError(f"unsupported array: field={field.Name} count={count} elem={elem:#x}")

    raise ValueError(f"unsupported field type: field={field.Name} et={et:#x}")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument(
        "--panel",
        default="C:/Program Files/ViPER4Windows/ViPER4WindowsCtrlPanel.exe",
        help="path to ViPER4WindowsCtrlPanel.exe",
    )
    ap.add_argument("--out", default="schema/vpf_schema.json")
    args = ap.parse_args()

    pe = dnfile.dnPE(args.panel)
    tables = pe.net.mdtables

    global MARSHAL
    MARSHAL = {}
    for row in tables.FieldMarshal.rows:
        try:
            MARSHAL[id(row.Parent.row)] = row.NativeType.value
        except Exception:
            pass

    modes = {}
    base_fields = []
    for typedef in tables.TypeDef.rows:
        name = str(typedef.TypeName)
        if name != BASE_TYPE:
            continue
        offset = 0
        for field_index in typedef.FieldList:
            field = field_index.row
            kind, size, count, elem = field_type(field)
            base_fields.append(
                {
                    "name": str(field.Name),
                    "offset": offset,
                    "type": kind,
                    "size": size,
                    **({"count": count} if count is not None else {}),
                    **({"element": elem} if elem is not None else {}),
                }
            )
            offset += size
        if offset != BASE_SIZE:
            raise SystemExit(f"{BASE_TYPE}: computed size {offset}, expected {BASE_SIZE}")

    for typedef in tables.TypeDef.rows:
        name = str(typedef.TypeName)
        if name not in MODE_META:
            continue
        mode, mode_id, expected_size, header = MODE_META[name]
        fields = []
        offset = 0
        for field_index in typedef.FieldList:
            field = field_index.row
            kind, size, count, elem = field_type(field)
            fields.append(
                {
                    "name": str(field.Name),
                    "offset": offset,
                    "type": kind,
                    "size": size,
                    **({"count": count} if count is not None else {}),
                    **({"element": elem} if elem is not None else {}),
                }
            )
            offset += size

        if offset != expected_size:
            raise SystemExit(f"{name}: computed size {offset}, expected {expected_size}")

        modes[mode] = {
            "id": mode_id,
            "payload_size": expected_size,
            "header_flags": header,
            "fields": fields,
        }

    schema = {
        "format": "v4w-vpf",
        "magic": MAGIC,
        "header_size": HEADER_SIZE,
        "base": {
            "size": BASE_SIZE,
            "fields": base_fields,
        },
        "local_preset": {
            "size": LOCAL_PRESET_SIZE,
            "layout": ["base", "music", "movie", "freestyle"],
        },
        "modes": modes,
    }

    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(schema, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"wrote {out} ({sum(len(m['fields']) for m in modes.values())} fields)")


if __name__ == "__main__":
    main()
