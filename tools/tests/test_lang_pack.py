import struct
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS_DIRECTORY = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS_DIRECTORY))

import lang_pack


def write_tree(root, definition):
    catalogue = Path(root) / "catalogue"
    catalogue.mkdir()
    (catalogue / "strings_all.def").write_text('#include "core/strings_one.def"\n', encoding="utf-8")
    (catalogue / "strings_one.def").write_text(definition, encoding="utf-8")
    return catalogue


class CatalogueTest(unittest.TestCase):
    def test_entries_come_in_include_order_with_escapes_decoded(self):
        with tempfile.TemporaryDirectory() as root:
            definition = 'STRING(STR_A, "One")\nSTRING(STR_B, "x\\xC2\\xB7y")\n'
            catalogue = write_tree(root, definition)
            self.assertEqual([("STR_A", "One"), ("STR_B", "x·y")],
                             lang_pack.read_catalogue(catalogue))

    def test_a_duplicate_id_is_an_error(self):
        with tempfile.TemporaryDirectory() as root:
            definition = 'STRING(STR_A, "One")\nSTRING(STR_A, "Two")\n'
            catalogue = write_tree(root, definition)
            with self.assertRaises(lang_pack.PackError):
                lang_pack.read_catalogue(catalogue)


class PackTest(unittest.TestCase):
    def test_a_pack_holds_every_english_string_in_order(self):
        pack = lang_pack.build_pack([("STR_ON", "On"), ("STR_TIMES", "{0} of {1}")])
        magic, version, count, size = lang_pack.HEADER.unpack_from(pack)
        self.assertEqual((b"ELNG", 1, 2, len(pack)), (magic, version, count, size))
        offsets = struct.unpack_from("<2H", pack, lang_pack.HEADER.size)
        base = lang_pack.HEADER.size + 4
        self.assertEqual(b"On\0", pack[base + offsets[0]:base + offsets[0] + 3])
        self.assertEqual(b"{0} of {1}\0", pack[base + offsets[1]:base + offsets[1] + 11])

    def test_shared_text_fits_without_changing_string_lookup(self):
        text = "Playback" * 750
        catalogue = [("STR_A", text), ("STR_B", "Other"), ("STR_C", text), ("STR_D", text)]
        pack = lang_pack.build_pack(catalogue)
        offsets = struct.unpack_from("<4H", pack, lang_pack.HEADER.size)
        base = lang_pack.HEADER.size + 8
        for index, (_, expected) in enumerate(catalogue):
            start = base + offsets[index]
            self.assertEqual(expected, pack[start:pack.index(0, start)].decode("utf-8"))
        self.assertLess(len(pack), lang_pack.PACK_LIMIT)

    def test_an_oversized_pack_is_an_error(self):
        with self.assertRaises(lang_pack.PackError):
            lang_pack.build_pack([("STR_ON", "x" * lang_pack.PACK_LIMIT)])


class CommittedPacksTest(unittest.TestCase):
    def test_the_committed_english_pack_is_current(self):
        root = TOOLS_DIRECTORY.parent
        catalogue = lang_pack.read_catalogue(root / "src" / "core" / "include" / "core")
        pack = lang_pack.build_pack(catalogue)
        committed = root / "src" / "lang" / "packs" / "en.bin"
        self.assertEqual(committed.read_bytes(), pack)


if __name__ == "__main__":
    unittest.main()
