"""Build the English UI pack from the string catalogue.

The catalogue uses STRING(STR_NAME, "English") entries in the order of strings_all.def.
The pack contains a 12-byte ELNG header, a u16 offset for each string, and UTF-8 text.
Offsets start at the end of the table. Each string ends with a NUL byte.
"""
import argparse
import re
import struct
import sys
from pathlib import Path

MAGIC = b"ELNG"
VERSION = 1
HEADER = struct.Struct("<4sHHI")
PACK_LIMIT = 0x2000
INCLUDE = re.compile(r'#include\s+"core/(strings_\w+\.def)"')
ENTRY = re.compile(r'STRING\(\s*(\w+)\s*,\s*"((?:[^"\\]|\\.)*)"\s*\)')
ESCAPES = {"n": b"\n", "t": b"\t", '"': b'"', "\\": b"\\", "'": b"'"}


class PackError(Exception):
    pass


def unescape(text):
    """The bytes a C string literal holds."""
    out = bytearray()
    position = 0
    while position < len(text):
        character = text[position]
        if character != "\\":
            out += character.encode("utf-8")
            position += 1
            continue
        following = text[position + 1]
        if following == "x":
            end = position + 2
            while end < len(text) and text[end] in "0123456789abcdefABCDEF":
                end += 1
            out.append(int(text[position + 2:end], 16))
            position = end
        elif following in ESCAPES:
            out += ESCAPES[following]
            position += 2
        else:
            raise PackError(f"unsupported escape \\{following}")
    return bytes(out)


def read_catalogue(directory):
    """[(id, english text)] in enum order."""
    entries = []
    index = Path(directory) / "strings_all.def"
    for line in index.read_text(encoding="utf-8").splitlines():
        match = INCLUDE.search(line)
        if not match:
            continue
        text = (Path(directory) / match.group(1)).read_text(encoding="utf-8")
        for name, literal in ENTRY.findall(text):
            entries.append((name, unescape(literal).decode("utf-8")))
    names = [name for name, _ in entries]
    duplicates = sorted({name for name in names if names.count(name) > 1})
    if duplicates:
        raise PackError("duplicate string ids: " + ", ".join(duplicates))
    return entries


def build_pack(catalogue):
    body = bytearray()
    offsets = []
    stored = {}
    for _, text in catalogue:
        if text not in stored:
            stored[text] = len(body)
            body += text.encode("utf-8") + b"\0"
        offsets.append(stored[text])
    if len(body) > 0xFFFF:
        raise PackError("the strings are too long for 16-bit offsets")
    table = b"".join(struct.pack("<H", offset) for offset in offsets)
    size = HEADER.size + len(table) + len(body)
    if size > PACK_LIMIT:
        raise PackError(f"the pack is {size:,} bytes, over the {PACK_LIMIT:,} byte limit")
    return HEADER.pack(MAGIC, VERSION, len(catalogue), size) + table + bytes(body)


def parse_arguments():
    parser = argparse.ArgumentParser(description="Build the English UI pack")
    parser.add_argument("--catalogue", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--check", action="store_true",
                        help="fail if the committed English pack differs from a fresh build")
    return parser.parse_args()


def main():
    arguments = parse_arguments()
    try:
        catalogue = read_catalogue(arguments.catalogue)
        pack = build_pack(catalogue)
    except PackError as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    path = arguments.output / "en.bin"
    print(f"en: {len(catalogue)} strings, {len(pack):,} bytes")
    if arguments.check:
        if not path.exists() or path.read_bytes() != pack:
            print(f"error: out of date: {path.name}", file=sys.stderr)
            return 1
    else:
        arguments.output.mkdir(parents=True, exist_ok=True)
        path.write_bytes(pack)
    return 0


if __name__ == "__main__":
    sys.exit(main())
