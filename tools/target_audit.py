import argparse
import json
import re
import shlex
import struct
import subprocess
import sys
import tempfile
from collections import defaultdict
from pathlib import Path

import make_image

HEAP_SYMBOLS = {"malloc", "calloc", "realloc", "free"}
SOURCE_SUFFIXES = {".c", ".cpp", ".cc", ".cxx", ".C"}
CXX_RUNTIME = re.compile(
    r"^(?:_Zn[aw](?![jm]Pv(?:\.|$))|_Zd[al](?!PvS_(?:\.|$))|__cxa_|__aeabi_atexit"
    r"|__aeabi_unwind_cpp_pr|__gxx_personality|_Unwind_|_ZTI|_ZTS|_ZTVN10__cxxabiv1"
    r"|_ZGV|_GLOBAL__sub_[ID])")
RUNTIME_SECTIONS = (".init_array", ".preinit_array", ".fini_array", ".ctors", ".dtors",
                    ".gcc_except_table", ".eh_frame", ".ARM.exidx", ".ARM.extab")


def parse_arguments(argv=None):
    parser = argparse.ArgumentParser(description="Audit portable objects and device ELF runtime use")
    parser.add_argument("--source-root", type=Path)
    parser.add_argument("--budget-bytes", type=int)
    parser.add_argument("--compile-commands", type=Path)
    parser.add_argument("--elf", type=Path, action="append", default=[])
    parser.add_argument("--toolchain-prefix", default="arm-none-eabi-")
    arguments = parser.parse_args(argv)
    if arguments.compile_commands is not None:
        if arguments.source_root is None or arguments.budget_bytes is None:
            parser.error("--compile-commands requires --source-root and --budget-bytes")
        if arguments.budget_bytes < 0:
            parser.error("--budget-bytes must not be negative")
        arguments.source_root = arguments.source_root.resolve()
    elif not arguments.elf:
        parser.error("give --compile-commands or --elf")
    return arguments


def run(command):
    return subprocess.run(command, check=True, capture_output=True, text=True).stdout


def command_of(entry):
    return entry["arguments"] if "arguments" in entry else shlex.split(entry["command"])


def compile_entries(path, source_root):
    entries = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(entries, list) or any(not isinstance(entry, dict) for entry in entries):
        raise ValueError("compile commands must contain a list of objects")
    chosen = {}
    for entry in sorted(entries, key=lambda row: "_plain.dir/" in " ".join(command_of(row))):
        source = (Path(entry["directory"]) / entry["file"]).resolve()
        if (source.suffix in SOURCE_SUFFIXES and source.is_relative_to(source_root)
                and not source.is_relative_to(source_root / "platform")):
            chosen.setdefault(source, entry)
    if not chosen:
        raise ValueError("compile commands contain no portable sources")
    return chosen.items()


def compile_object(entry, output):
    tokens = iter(command_of(entry))
    command = []
    for token in tokens:
        if token in {"-o", "-MF", "-MT", "-MQ"}:
            if next(tokens, None) is None:
                raise ValueError(f"compile command is missing the value of {token}")
        elif token not in {"-MD", "-MMD", "-MP"}:
            command.append(token)
    subprocess.run([*command, "-fno-lto", "-o", str(output)],
                   cwd=entry["directory"], check=True, capture_output=True, text=True)
    return output


def section_bytes(size_tool, object_file):
    data_line = run([size_tool, str(object_file)]).splitlines()[1]
    text, data, bss = (int(value) for value in data_line.split()[:3])
    return text + data, data + bss


def object_symbols(nm_tool, object_file):
    output = run([nm_tool, "--format=posix", str(object_file)])
    return {line.split()[0] for line in output.splitlines() if line.strip()}


def elf_problems(data):
    sections = make_image.elf_sections(data)
    if ".symtab" not in sections or sections[".symtab"].size < 16 or ".strtab" not in sections:
        raise ValueError("ELF has no usable symbol table")
    problems = [f"runtime section {name}" for name, section in sections.items()
                if section.size and any(name == prefix or name.startswith(prefix + ".")
                                        for prefix in RUNTIME_SECTIONS)]
    problems += [f"runtime symbol {name}" for name, _, _, _ in make_image.elf_symbols(data)
                 if CXX_RUNTIME.match(name)]
    return problems


def audit(arguments, output_directory):
    flash_by_module = defaultdict(int)
    ram_by_module = defaultdict(int)
    problems = []
    for index, (source, entry) in enumerate(compile_entries(arguments.compile_commands,
                                                           arguments.source_root)):
        object_file = compile_object(entry, output_directory / f"{index}.o")
        flash, ram = section_bytes(arguments.toolchain_prefix + "size", object_file)
        relative = source.relative_to(arguments.source_root)
        module = relative.parts[0]
        flash_by_module[module] += flash
        ram_by_module[module] += ram
        symbols = object_symbols(arguments.toolchain_prefix + "nm", object_file)
        problems += [f"{relative} uses {symbol}" for symbol in sorted(symbols & HEAP_SYMBOLS)]
        problems += [f"{relative}: {problem}" for problem in elf_problems(object_file.read_bytes())]
    return flash_by_module, ram_by_module, problems


def report(flash_by_module, ram_by_module, problems, budget_bytes):
    total = sum(ram_by_module.values())
    print(f"{'module':<8}{'flash':>12}{'static RAM':>14}")
    for module in sorted(ram_by_module):
        print(f"{module:<8}{flash_by_module[module]:>10,} B{ram_by_module[module]:>12,} B")
    print(f"{'total':<8}{sum(flash_by_module.values()):>10,} B{total:>12,} B"
          f" of {budget_bytes:,} B RAM budget")
    for problem in problems:
        print(f"forbidden: {problem}")
    if total > budget_bytes:
        print("static RAM is over budget")
    return total <= budget_bytes and not problems


def main(argv=None):
    arguments = parse_arguments(argv)
    passed = True
    try:
        if arguments.compile_commands is not None:
            with tempfile.TemporaryDirectory() as directory:
                flash, ram, problems = audit(arguments, Path(directory))
            passed = report(flash, ram, problems, arguments.budget_bytes)
        for path in arguments.elf:
            problems = elf_problems(path.read_bytes())
            for problem in problems:
                print(f"{path}: {problem}")
            passed = passed and not problems
    except subprocess.CalledProcessError as error:
        print(f"audit command failed: {shlex.join(error.cmd)}\n{error.stderr}", file=sys.stderr)
        return 2
    except (OSError, ValueError, KeyError, TypeError, IndexError, struct.error,
            make_image.ImageError) as error:
        print(f"target audit: {error}", file=sys.stderr)
        return 2
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())
