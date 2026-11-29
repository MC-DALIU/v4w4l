#!/usr/bin/env python3
"""Read/write ViPER4Windows `.vpf` presets.

The `.vpf` container is:

    14 bytes   ASCII "ViPER4WindowsX"
     4 bytes   mode/version flags (one byte is 1: music/movie/freestyle)
     N bytes   a raw native struct (Marshal.StructureToPtr output)

Payload size identifies the mode:

    music      740 bytes  (39 fields)
    movie      744 bytes  (40 fields)
    freestyle  796 bytes  (53 fields)

Field offsets/types are generated from the V4W control panel metadata by
`gen_vpf_schema.py` and stored in `schema/vpf_schema.json`.

Usage:
    python3 tools/vpf_codec.py decode preset.vpf
    python3 tools/vpf_codec.py decode preset.vpf --json > preset.json
    python3 tools/vpf_codec.py encode preset.json out.vpf
    python3 tools/vpf_codec.py roundtrip "Presets/*.vpf"
"""

from __future__ import annotations

import argparse
import glob
import json
import struct
import sys
from pathlib import Path

SCHEMA_PATH = Path(__file__).resolve().parent.parent / "schema" / "vpf_schema.json"


def load_schema(path: Path = SCHEMA_PATH) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def mode_from_header(flags: bytes, schema: dict) -> str | None:
    for mode, meta in schema["modes"].items():
        if list(flags) == meta["header_flags"]:
            return mode
    # Older writers may use a different byte position; accept a single 1 byte.
    ones = [i for i, b in enumerate(flags) if b == 1]
    if len(ones) == 1 and 1 <= ones[0] <= 3:
        for mode, meta in schema["modes"].items():
            if meta["id"] == ones[0]:
                return mode
    return None


def mode_from_size(payload_size: int, schema: dict) -> str:
    for mode, meta in schema["modes"].items():
        if meta["payload_size"] == payload_size:
            return mode
    raise ValueError(f"unsupported payload size: {payload_size}")


def decode_bytes(data: bytes, schema: dict | None = None) -> dict:
    schema = schema or load_schema()
    magic = schema["magic"].encode("ascii")
    header_size = schema["header_size"]

    if len(data) < header_size:
        raise ValueError(f"file too short: {len(data)} bytes")
    if data[: len(magic)] != magic:
        raise ValueError(f"bad magic: {data[: len(magic)]!r}")
    if data[len(magic) : header_size].strip(b"\x00"):
        # The 4 flag bytes are normally 0/1; anything else is suspicious but
        # still preserved so a decode/encode round-trip is lossless.
        pass

    flags = data[len(magic) : header_size]
    payload = data[header_size:]
    mode = mode_from_header(flags, schema) or mode_from_size(len(payload), schema)
    meta = schema["modes"][mode]

    if len(payload) < meta["payload_size"]:
        raise ValueError(
            f"{mode}: payload {len(payload)} < expected {meta['payload_size']}"
        )
    if len(payload) > meta["payload_size"]:
        # Preserve trailing bytes (future fields) instead of silently dropping.
        trailing = payload[meta["payload_size"] :]
    else:
        trailing = b""

    values: dict[str, object] = {}
    for field in meta["fields"]:
        name = field["name"]
        off = field["offset"]
        kind = field["type"]
        if kind == "f32":
            values[name] = struct.unpack_from("<f", payload, off)[0]
        elif kind == "i32":
            values[name] = struct.unpack_from("<i", payload, off)[0]
        elif kind == "u32":
            values[name] = struct.unpack_from("<I", payload, off)[0]
        elif kind == "wchar_array":
            raw = payload[off : off + field["count"] * 2]
            text = raw.decode("utf-16le", "replace").split("\x00", 1)[0]
            values[name] = text
        elif kind == "f32_array":
            values[name] = list(
                struct.unpack_from("<" + "f" * field["count"], payload, off)
            )
        else:
            raise ValueError(f"{name}: unsupported type {kind}")

    return {
        "format": "v4w-vpf",
        "magic": schema["magic"],
        "header_flags": list(flags),
        "mode": mode,
        "mode_id": meta["id"],
        "payload_size": meta["payload_size"],
        "values": values,
        "trailing_hex": trailing.hex(),
    }


def encode_bytes(obj: dict, schema: dict | None = None) -> bytes:
    schema = schema or load_schema()
    mode = obj["mode"]
    if mode not in schema["modes"]:
        raise ValueError(f"unknown mode: {mode}")
    meta = schema["modes"][mode]
    values = obj["values"]

    payload = bytearray(meta["payload_size"])
    for field in meta["fields"]:
        name = field["name"]
        if name not in values:
            raise ValueError(f"missing value: {name}")
        off = field["offset"]
        kind = field["type"]
        val = values[name]
        if kind == "f32":
            struct.pack_into("<f", payload, off, float(val))
        elif kind == "i32":
            struct.pack_into("<i", payload, off, int(val))
        elif kind == "u32":
            struct.pack_into("<I", payload, off, int(val))
        elif kind == "wchar_array":
            raw = str(val).encode("utf-16le")
            max_bytes = field["count"] * 2
            if len(raw) > max_bytes - 2:
                raw = raw[: max_bytes - 2]
                # Do not end on a half code unit.
                if len(raw) % 2:
                    raw = raw[:-1]
            payload[off : off + len(raw)] = raw
            payload[off + len(raw) : off + len(raw) + 2] = b"\x00\x00"
        elif kind == "f32_array":
            if len(val) != field["count"]:
                raise ValueError(
                    f"{name}: expected {field['count']} values, got {len(val)}"
                )
            struct.pack_into("<" + "f" * field["count"], payload, off, *map(float, val))
        else:
            raise ValueError(f"{name}: unsupported type {kind}")

    flags = obj.get("header_flags", meta["header_flags"])
    if len(flags) != 4:
        raise ValueError("header_flags must be 4 bytes")
    return schema["magic"].encode("ascii") + bytes(flags) + bytes(payload)



def _decode_fields(payload: bytes, fields: list[dict]) -> dict:
    values: dict[str, object] = {}
    for field in fields:
        name = field["name"]
        off = field["offset"]
        kind = field["type"]
        if kind == "f32":
            values[name] = struct.unpack_from("<f", payload, off)[0]
        elif kind == "i32":
            values[name] = struct.unpack_from("<i", payload, off)[0]
        elif kind == "u32":
            values[name] = struct.unpack_from("<I", payload, off)[0]
        elif kind == "wchar_array":
            raw = payload[off : off + field["count"] * 2]
            values[name] = raw.decode("utf-16le", "replace").split("\x00", 1)[0]
        elif kind == "f32_array":
            values[name] = list(struct.unpack_from("<" + "f" * field["count"], payload, off))
        else:
            raise ValueError(f"{name}: unsupported type {kind}")
    return values


def decode_local_bytes(data: bytes, schema: dict | None = None) -> dict:
    """Decode LocalPreset.bin (base + all three mode structs)."""
    schema = schema or load_schema()
    magic = schema["magic"].encode("ascii")
    header_size = schema["header_size"]
    if len(data) != schema["local_preset"]["size"]:
        raise ValueError(
            f"LocalPreset size {len(data)} != expected {schema['local_preset']['size']}"
        )
    if data[: len(magic)] != magic:
        raise ValueError("bad magic")

    pos = header_size
    base_size = schema["base"]["size"]
    base = _decode_fields(data[pos : pos + base_size], schema["base"]["fields"])
    pos += base_size

    modes = {}
    for mode in schema["local_preset"]["layout"]:
        if mode == "base":
            continue
        meta = schema["modes"][mode]
        modes[mode] = _decode_fields(data[pos : pos + meta["payload_size"]], meta["fields"])
        pos += meta["payload_size"]

    return {
        "format": "v4w-local-preset",
        "magic": schema["magic"],
        "header_flags": list(data[len(magic) : header_size]),
        "base": base,
        "modes": modes,
    }


def decode_file(path: str | Path, schema: dict | None = None) -> dict:
    return decode_bytes(Path(path).read_bytes(), schema)


def encode_file(obj: dict, path: str | Path, schema: dict | None = None) -> None:
    Path(path).write_bytes(encode_bytes(obj, schema))


def ir_basename(value: str) -> str:
    """Turn a Windows IR path from a preset into a portable file name."""
    return value.replace("\\", "/").rsplit("/", 1)[-1]


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)

    d = sub.add_parser("decode")
    d.add_argument("file")
    d.add_argument("--json", action="store_true", help="print compact JSON")

    e = sub.add_parser("encode")
    e.add_argument("json_file")
    e.add_argument("out")

    l = sub.add_parser("decode-local")
    l.add_argument("file")

    r = sub.add_parser("roundtrip")
    r.add_argument("files", nargs="+")

    args = ap.parse_args(argv)

    if args.cmd == "decode":
        obj = decode_file(args.file)
        print(json.dumps(obj, ensure_ascii=False, indent=None if args.json else 2))
        return 0

    if args.cmd == "decode-local":
        obj = decode_local_bytes(Path(args.file).read_bytes())
        print(json.dumps(obj, ensure_ascii=False, indent=2))
        return 0

    if args.cmd == "encode":
        obj = json.loads(Path(args.json_file).read_text(encoding="utf-8"))
        encode_file(obj, args.out)
        print(f"wrote {args.out}")
        return 0

    if args.cmd == "roundtrip":
        ok = 0
        for pattern in args.files:
            paths = sorted(Path(p) for p in glob.glob(pattern)) if any(c in pattern for c in "*?[") else [Path(pattern)]
            for path in paths:
                original = path.read_bytes()
                obj = decode_bytes(original)
                rebuilt = encode_bytes(obj)
                # Header flags are preserved, so exact bytes are expected.
                if rebuilt == original:
                    print(f"OK   {path} ({obj['mode']}, {len(original)} B)")
                    ok += 1
                else:
                    print(f"DIFF {path} ({obj['mode']})")
                    for i, (a, b) in enumerate(zip(original, rebuilt)):
                        if a != b:
                            print(f"     first diff at 0x{i:x}: {a:02x} != {b:02x}")
                            break
                    return 1
        print(f"{ok} preset(s) round-tripped")
        return 0

    return 2


if __name__ == "__main__":
    sys.exit(main())
