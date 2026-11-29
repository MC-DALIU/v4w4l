#!/usr/bin/env python3
"""Dump .NET IL from the V4W control panel with resolved token names.

Development-time tool. Requires `dnfile` (use the research venv) and the
original ViPER4WindowsCtrlPanel.exe, which is not distributed here.

Examples:
    research/pyvenv/bin/python tools/ildump.py --list
    research/pyvenv/bin/python tools/ildump.py --type Parameters --method LoadDefaultParameter
    research/pyvenv/bin/python tools/ildump.py --type frmMain --method SavePreset
"""

from __future__ import annotations

import argparse
import re
import sys

import dnfile
from dncil.cil.body import CilMethodBody
from dncil.cil.body.reader import CilMethodBodyReaderBytes

DEFAULT_PANEL = "C:/Program Files/ViPER4Windows/ViPER4WindowsCtrlPanel.exe"


class Dumper:
    def __init__(self, panel: str):
        self.pe = dnfile.dnPE(panel)
        self.tables = self.pe.net.mdtables
        self.method_type: dict[int, str] = {}
        self.field_type: dict[int, str] = {}
        for typedef in self.tables.TypeDef.rows:
            tname = str(typedef.TypeName)
            for mi in typedef.MethodList:
                self.method_type[id(mi.row)] = tname
            for fi in typedef.FieldList:
                self.field_type[id(fi.row)] = tname

    def type_name(self, row) -> str:
        try:
            return f"{row.TypeNamespace}.{row.TypeName}"
        except Exception:
            return "?"

    def resolve(self, token) -> str:
        if token is None:
            return ""
        try:
            table = token.table
            rid = token.rid
        except Exception:
            value = getattr(token, "value", None)
            if value is None:
                return ""
            table = value >> 24
            rid = value & 0xFFFFFF

        try:
            if table == 0x70:
                return repr(str(self.pe.net.user_strings.get(rid)))
            if table == 0x06:
                row = self.tables.MethodDef.rows[rid - 1]
                owner = self.method_type.get(id(row), "?")
                return f"{owner}::{row.Name}"
            if table == 0x0A:
                row = self.tables.MemberRef.rows[rid - 1]
                owner = ""
                try:
                    cls = row.Class.row
                    owner = self.type_name(cls) if hasattr(cls, "TypeName") else str(getattr(cls, "Name", ""))
                except Exception:
                    pass
                return f"{owner}::{row.Name}"
            if table == 0x04:
                row = self.tables.Field.rows[rid - 1]
                owner = self.field_type.get(id(row), "?")
                return f"{owner}::{row.Name}"
            if table == 0x01:
                return "TypeRef " + self.type_name(self.tables.TypeRef.rows[rid - 1])
            if table == 0x02:
                return "TypeDef " + self.type_name(self.tables.TypeDef.rows[rid - 1])
        except Exception as exc:
            return f"<resolve error: {exc}>"
        return ""

    def methods(self):
        for typedef in self.tables.TypeDef.rows:
            tname = str(typedef.TypeName)
            for mi in typedef.MethodList:
                yield tname, mi.row

    def dump(self, method, max_instructions: int | None = None) -> None:
        offset = self.pe.get_offset_from_rva(method.Rva)
        body = CilMethodBody(
            CilMethodBodyReaderBytes(self.pe.__data__[offset : offset + 300000])
        )
        owner = self.method_type.get(id(method), "?")
        print(f"=== {owner}::{method.Name} rva={method.Rva:#x} size={body.code_size} ===")
        for i, insn in enumerate(body.instructions):
            if max_instructions is not None and i >= max_instructions:
                print(f"... ({len(body.instructions)} instructions)")
                break
            op = insn.opcode.name
            operand = insn.operand
            extra = ""
            if isinstance(operand, float):
                extra = f"  ; {operand}"
            elif operand is not None:
                resolved = self.resolve(operand)
                if resolved:
                    extra = f"  ; {resolved}"
            print(f"{i:4} {op:16} {str(operand):32}{extra}")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--panel", default=DEFAULT_PANEL)
    ap.add_argument("--type", default=None, help="regex for declaring type")
    ap.add_argument("--method", default=None, help="regex for method name")
    ap.add_argument("--list", action="store_true", help="list matching methods only")
    ap.add_argument("--max", type=int, default=None, help="max instructions per method")
    args = ap.parse_args(argv)

    dumper = Dumper(args.panel)
    type_re = re.compile(args.type) if args.type else None
    method_re = re.compile(args.method) if args.method else None

    matched = 0
    for tname, method in dumper.methods():
        if type_re and not type_re.search(tname):
            continue
        if method_re and not method_re.search(str(method.Name)):
            continue
        matched += 1
        if args.list:
            print(f"{tname}::{method.Name}  rva={method.Rva:#x}")
        else:
            dumper.dump(method, args.max)
            print()

    if matched == 0:
        print("no matching methods", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
