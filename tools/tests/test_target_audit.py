import contextlib
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

TOOLS_DIRECTORY = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS_DIRECTORY))
sys.path.insert(0, str(TOOLS_DIRECTORY.parent))

import target_audit as audit
from tools.tests.test_make_image import elf_file, symbol_elf


class RuntimePolicyTest(unittest.TestCase):
    def test_allocating_new_and_delete_variants_are_rejected(self):
        names = ("_Znwj", "_Znwm", "_Znaj", "_ZnwjRKSt9nothrow_t",
                 "_ZnwjSt11align_val_t", "_ZnajSt11align_val_tRKSt9nothrow_t",
                 "_ZdlPv", "_ZdaPv", "_ZdlPvj", "_ZdaPvmSt11align_val_t")
        for name in names:
            with self.subTest(name=name):
                self.assertTrue(audit.elf_problems(symbol_elf([(name, 1, 2, 1)])))

    def test_placement_construction_and_decoder_c_arenas_are_not_heap_violations(self):
        names = ("_ZnwjPv", "_ZnwmPv", "_ZnajPv", "_ZdlPvS_", "malloc", "free")
        data = symbol_elf([(name, 1, 2, 1) for name in names])
        self.assertEqual([], audit.elf_problems(data))

    def test_runtime_initialization_guards_exceptions_and_rtti_are_rejected(self):
        names = ("_GLOBAL__sub_I_owner", "_ZGVZ4stepvE5owner", "__cxa_guard_acquire",
                 "__cxa_atexit", "__aeabi_atexit", "__cxa_throw", "__gxx_personality_v0",
                 "__aeabi_unwind_cpp_pr0", "_Unwind_Resume", "_ZTI5Owner", "_ZTS5Owner")
        for name in names:
            with self.subTest(name=name):
                self.assertTrue(audit.elf_problems(symbol_elf([(name, 1, 2, 0)])))

    def test_initialization_and_exception_sections_are_rejected(self):
        for section in (".init_array", ".init_array.101", ".preinit_array", ".fini_array",
                        ".ctors", ".dtors", ".gcc_except_table", ".eh_frame", ".ARM.exidx"):
            with self.subTest(section=section):
                data = symbol_elf([], extra=[(section, 1, 2, 0, bytes(4), 4)])
                self.assertTrue(audit.elf_problems(data))
        self.assertEqual([], audit.elf_problems(
            symbol_elf([], extra=[(".init_array", 1, 2, 0, b"", 0)])))

    def test_missing_symbol_table_is_not_a_successful_inspection(self):
        with self.assertRaisesRegex(ValueError, "symbol table"):
            audit.elf_problems(elf_file([]))

    def test_every_selected_elf_is_inspected(self):
        with tempfile.TemporaryDirectory() as directory:
            clean = Path(directory) / "main.elf"
            bad = Path(directory) / "overlay.elf"
            clean.write_bytes(symbol_elf([]))
            bad.write_bytes(symbol_elf([("__cxa_atexit", 1, 2, 0)]))
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(1, audit.main(["--elf", str(clean), "--elf", str(bad)]))
            bad.unlink()
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(2, audit.main(["--elf", str(clean), "--elf", str(bad)]))


class SourceBudgetTest(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        self.source = self.root / "src" / "core"
        self.source.mkdir(parents=True)
        self.commands = self.root / "compile_commands.json"
        self.object = self.root / "audit.o"
        self.object.write_bytes(symbol_elf([]))
        self.entries = []

    def entry(self, name, target="echo_core"):
        source = self.source / name
        source.write_text("int state[4];\n")
        self.entries.append({"directory": str(self.root), "file": str(source),
                             "arguments": ["compiler", "-std=c++20", "-DDEVICE=1", "-c", str(source),
                                           "-o", f"{target}.dir/{name}.o"]})
        self.commands.write_text(json.dumps(self.entries))

    def run_audit(self, budget):
        output, errors = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(output), contextlib.redirect_stderr(errors):
            result = audit.main(["--source-root", str(self.root / "src"),
                                 "--compile-commands", str(self.commands),
                                 "--budget-bytes", str(budget)])
        return result, output.getvalue(), errors.getvalue()

    def test_budget_counts_only_portable_objects_once(self):
        self.entry("hash.cpp", "echo_core_plain")
        self.entry("hash.cpp")
        self.entry("state.c")
        (self.root / "src" / "platform" / "device").mkdir(parents=True)
        (self.root / "lib").mkdir()
        self.entry("../platform/device/board.c")
        self.entry("../../lib/decoder.c")
        with mock.patch.object(audit, "compile_object", return_value=self.object), \
             mock.patch.object(audit, "section_bytes", return_value=(4, 16)), \
             mock.patch.object(audit, "object_symbols", return_value=set()):
            self.assertEqual(0, self.run_audit(32)[0])
            self.assertEqual(1, self.run_audit(31)[0])

    def test_portable_c_heap_use_still_fails(self):
        self.entry("state.c")
        with mock.patch.object(audit, "compile_object", return_value=self.object), \
             mock.patch.object(audit, "section_bytes", return_value=(4, 16)), \
             mock.patch.object(audit, "object_symbols", return_value={"malloc"}):
            result, output, _ = self.run_audit(32)
        self.assertEqual(1, result)
        self.assertIn("malloc", output)

    def test_missing_inspection_tools_are_errors(self):
        self.entry("state.cpp")
        for tool in ("size", "nm"):
            with self.subTest(tool=tool), \
                 mock.patch.object(audit, "compile_object", return_value=self.object), \
                 mock.patch.object(audit, "run", side_effect=FileNotFoundError(f"missing {tool}")):
                if tool == "nm":
                    with mock.patch.object(audit, "section_bytes", return_value=(4, 16)):
                        result, _, errors = self.run_audit(32)
                else:
                    result, _, errors = self.run_audit(32)
                self.assertEqual(2, result)
                self.assertIn(tool, errors)

    def test_empty_compile_metadata_is_not_a_successful_source_audit(self):
        self.commands.write_text("[]")
        result, _, errors = self.run_audit(32)
        self.assertEqual(2, result)
        self.assertIn("portable", errors)


if __name__ == "__main__":
    unittest.main()
