import sys
import tempfile
import unittest
from pathlib import Path

TOOLS_DIRECTORY = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS_DIRECTORY))

import check_no_comments as check


class CppCommentsTest(unittest.TestCase):
    def test_raw_strings_hide_comment_text_but_not_following_comments(self):
        for prefix in ("R", "u8R", "uR", "UR", "LR"):
            with self.subTest(prefix=prefix):
                text = (f'auto text = {prefix}"tag(first // text\n'
                        '/* text */ " )wrong"\nlast)tag"; // actual comment\n')
                self.assertEqual([3], check.c_comment_lines(text))

    def test_empty_delimiters_and_escaped_literals_are_not_comments(self):
        text = 'auto a = R"(// text /* text */)";\nconst char *b = "\\\"//";\n'
        self.assertEqual([], check.c_comment_lines(text))

    def test_numeric_separators_do_not_hide_comments(self):
        text = "auto a = 1'000; /* actual */ auto b = 2'000;\n// second\n"
        self.assertEqual([1, 2], check.c_comment_lines(text))

    def test_multiline_blocks_report_their_start(self):
        self.assertEqual([2, 5], check.c_comment_lines('int n;\n/* first\nnext */\n\n// last\n'))

    def test_cpp_sources_and_headers_are_checked(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "owner.cpp").write_text('int value; // bad\n')
            (root / "owner.hpp").write_text('/* bad */\n')
            (root / "literal.cpp").write_text('auto text = R"(/* not a comment */)";\n')
            self.assertEqual(["owner.cpp:1", "owner.hpp:1"], check.find_violations(root))

    def test_vendor_and_temporary_files_do_not_enter_source_checks(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for folder in ("lib/decoder", "tmp/probe", "src/platform/device"):
                target = root / folder
                target.mkdir(parents=True)
                (target / "driver.c").write_text("/* comment */\n")
            expected = f"{Path('src/platform/device/driver.c')}:1"
            self.assertEqual([expected], check.find_violations(root))


if __name__ == "__main__":
    unittest.main()
