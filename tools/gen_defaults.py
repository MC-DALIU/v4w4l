#!/usr/bin/env python3
"""Extract default parameter values from V4W control panel IL.

Writes schema/defaults.json. Development-time tool; requires dnfile.
"""

from __future__ import annotations

import json
import re
import sys
from pathlib import Path

from dncil.cil.body import CilMethodBody
from dncil.cil.body.reader import CilMethodBodyReaderBytes

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ildump import DEFAULT_PANEL, Dumper  # noqa: E402


def const_value(insn):
    op = insn.opcode.name
    if op.startswith("ldc.i4"):
        if op == "ldc.i4.m1":
            return -1
        if op == "ldc.i4.s" or op == "ldc.i4":
            return int(insn.operand)
        if len(op) == 8 and op[-1].isdigit():
            return int(op[-1])
        return None
    if op == "ldc.r4":
        return float(insn.operand)
    return None


def main() -> None:
    d = Dumper(DEFAULT_PANEL)
    schema = json.loads(Path("schema/vpf_schema.json").read_text(encoding="utf-8"))

    def defaults_for(fields):
        out = {}
        for f in fields:
            if f["type"] in ("i32", "u32"):
                out[f["name"]] = 0
            elif f["type"] == "f32":
                out[f["name"]] = 0.0
            elif f["type"] == "wchar_array":
                out[f["name"]] = ""
            elif f["type"] == "f32_array":
                out[f["name"]] = [0.0] * f["count"]
            else:
                raise SystemExit(f"unknown type {f['type']}")
        return out

    out = {
        "base": defaults_for(schema["base"]["fields"]),
        "music": defaults_for(schema["modes"]["music"]["fields"]),
        "movie": defaults_for(schema["modes"]["movie"]["fields"]),
        "freestyle": defaults_for(schema["modes"]["freestyle"]["fields"]),
    }

    for tname, method in d.methods():
        if tname != "Parameters" or str(method.Name) != "LoadDefaultParameter":
            continue
        off = d.pe.get_offset_from_rva(method.Rva)
        body = CilMethodBody(CilMethodBodyReaderBytes(d.pe.__data__[off : off + 300000]))
        insns = body.instructions

        # Determine which struct this overload initializes.
        owner = None
        for insn in insns:
            if insn.opcode.name == "stfld":
                resolved = d.resolve(insn.operand)
                if "::" in resolved:
                    owner = resolved.split("::", 1)[0].lstrip(".")
                    break
        if owner is None:
            continue
        mode = {
            "ParamOfBaseSystem": "base",
            "ParamOfMusicMode": "music",
            "ParamOfMovieMode": "movie",
            "ParamOfFreestyle": "freestyle",
        }.get(owner.replace("_", ""))
        if mode is None:
            print(f"skip unknown owner {owner}", file=sys.stderr)
            continue

        values = out[mode]
        for i, insn in enumerate(insns):
            if insn.opcode.name == "stfld":
                field = d.resolve(insn.operand).split("::", 1)[-1]
                prev = insns[i - 1] if i else None
                val = const_value(prev) if prev is not None else None
                if val is not None:
                    values[field] = val
            elif insn.opcode.name == "stelem.r4" and i >= 3:
                field_insn = insns[i - 3]
                idx_insn = insns[i - 2]
                val_insn = insns[i - 1]
                if field_insn.opcode.name != "ldfld":
                    continue
                idx = const_value(idx_insn)
                val = const_value(val_insn)
                if idx is None or val is None:
                    continue
                field = d.resolve(field_insn.operand).split("::", 1)[-1]
                current = values.get(field)
                if isinstance(current, dict):
                    current[str(idx)] = val
                elif isinstance(current, list):
                    current = {str(i): v for i, v in enumerate(current) if v != 0.0}
                    current[str(idx)] = val
                    values[field] = current
                else:
                    values[field] = {str(idx): val}

        # Arrays are emitted as dicts of index->value; fill the schema-sized list.
        expected = {f["name"]: f for f in schema["base"]["fields"]} if mode == "base" else {
            f["name"]: f for f in schema["modes"][mode]["fields"]
        }
        for key, val in list(values.items()):
            if isinstance(val, dict):
                count = expected[key]["count"]
                values[key] = [val.get(str(j), 0.0) for j in range(count)]

    path = Path("schema/defaults.json")
    path.write_text(json.dumps(out, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"wrote {path}")
    for mode, vals in out.items():
        print(mode, len(vals), "fields")


if __name__ == "__main__":
    main()
