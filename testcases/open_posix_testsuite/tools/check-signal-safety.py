#!/usr/bin/env python3
"""Reject new Spicule signal-safety findings in POSIX interface fixtures."""

import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from difflib import SequenceMatcher
from functools import cache
from pathlib import Path
import re
import runpy
import shlex
import subprocess
import sys
from tempfile import TemporaryDirectory


SUITE = Path("testcases/open_posix_testsuite")
INTERFACES = SUITE / "conformance/interfaces"
MARKER = "[spicule.SignalSafety]"
OTHER_DIAGNOSTIC = re.compile(r"^.+?:\d+:\d+: (?:warning|error): ")
PREPROCESSOR_ERROR = re.compile(
    r"^.*?:\d+:\d+: error: .*\n[^\n]*\|\s*#\s*error\b", re.MULTILINE)
MACRO_NOTE = re.compile(r"^(.*?):(\d+):(\d+): note: expanded from macro (.*)$")


def git(*args):
    return subprocess.check_output(["git", *args])


def paths(output):
    return {Path(name.decode()) for name in output.split(b"\0") if name}


def fixtures(revision):
    files = paths(git("ls-tree", "-rz", "--name-only", revision, "--", str(INTERFACES)))
    return {file for file in files if file.suffix == ".c"}


def snapshot(revision, directory):
    directory.mkdir()
    with subprocess.Popen(["git", "archive", revision, str(SUITE)],
                          stdout=subprocess.PIPE) as archive:
        subprocess.run(["tar", "xf", "-", "-C", directory], stdin=archive.stdout,
                       check=True)
        if archive.wait():
            raise RuntimeError(f"Cannot export {revision}")


def compiler_flags(spicule, generated):
    return [
        "--target=aarch64-unknown-linux-gnu", "-std=c99", "-nostdinc", "-fno-builtin",
        "-D_GNU_SOURCE", "-DSPICULE_OWNERSHIP_ANALYSIS",
        f"-I{spicule / 'arch/aarch64'}", f"-I{spicule / 'arch/generic'}",
        f"-I{generated}", f"-I{spicule / 'include'}",
    ]


def llvm_config(*args):
    return shlex.split(subprocess.check_output(["llvm-config-18", *args], text=True))


def build_plugin(spicule, temporary):
    plugin = temporary / "signal-safety.so"
    libdir = Path(subprocess.check_output(["llvm-config-18", "--libdir"], text=True).strip())
    library = next(iter(sorted(libdir.glob("libclang-cpp.so.18*"))), None)
    if library is None:
        raise RuntimeError(f"Cannot find Clang 18 shared library in {libdir}")
    subprocess.run([
        "clang++-18", "-fPIC", "-shared", *llvm_config("--cxxflags"),
        str(spicule / "tools/clang/SignalSafetyChecker.cpp"), "-o", str(plugin),
        str(library), *llvm_config("--ldflags", "--libs", "--system-libs"),
    ], check=True)
    return plugin


@dataclass(frozen=True)
class Location:
    path: Path
    line: int
    column: int


@dataclass(frozen=True)
class Finding:
    location: Location
    reason: tuple
    macro_notes: tuple


class CompilationError(RuntimeError):
    pass


def compile_source(args, source, workdir):
    process = subprocess.run(["clang-18", *args, str(source)], cwd=workdir,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             text=True)
    if process.returncode:
        raise CompilationError(f"{source} failed to compile in {workdir}\n{process.stdout}")
    return process.stdout


def source_path(file, directory):
    file = (directory / file).resolve()
    return file.relative_to(directory) if file.is_relative_to(directory) else file


def collect(output, diagnostic, directory):
    def location(match):
        return Location(source_path(match[1], directory), int(match[2]), int(match[3]))

    found = []
    notes = None
    for line in output.splitlines():
        if MARKER in line:
            match = diagnostic.fullmatch(line)
            if not match:
                raise RuntimeError(f"Unrecognized signal-safety diagnostic: {line}")
            notes = []
            found.append((location(match), match.groups()[3:], notes))
        elif OTHER_DIAGNOSTIC.match(line):
            notes = None
        elif notes is not None and (note := MACRO_NOTE.fullmatch(line)):
            notes.append((location(note), note[4]))
    return [Finding(place, reason, tuple(notes)) for place, reason, notes in found]


def regressions(before, after, base_dir, head_dir):
    @cache
    def old_lines(path):
        old_file, new_file = base_dir / path, head_dir / path
        if not old_file.is_file() or not new_file.is_file():
            return {}
        old = old_file.read_bytes().splitlines()
        new = new_file.read_bytes().splitlines()
        equal = SequenceMatcher(None, old, new, autojunk=False).get_matching_blocks()
        return {new_line + offset + 1: old_line + offset + 1
                for old_line, new_line, size in equal for offset in range(size)}

    def map_location(place):
        line = old_lines(place.path).get(place.line)
        return Location(place.path, line, place.column) if line is not None else None

    previous = Counter(before)
    for finding in after:
        mapped = Finding(map_location(finding.location), finding.reason,
                         tuple((map_location(place), text)
                               for place, text in finding.macro_notes))
        if previous[mapped]:
            previous[mapped] -= 1
        else:
            yield finding


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--spicule", type=Path, required=True)
    parser.add_argument("--base", required=True)
    parser.add_argument("--head", required=True)
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    spicule = args.spicule.resolve()
    changed = paths(git("diff", "--no-renames", "--name-only", "-z",
                        args.base, args.head, "--", str(SUITE)))
    old_cases = fixtures(args.base)
    new_cases = fixtures(args.head)
    shared = changed - old_cases - new_cases
    # testfrmw includes shared implementation files as well as headers.
    shared |= {file for file in changed if "testfrmw" in file.parts}
    selected = new_cases & changed
    if not selected and not shared:
        print("No changed POSIX interface fixtures")
        return 0

    with TemporaryDirectory(prefix="ltp-signal-safety-") as directory:
        temporary = Path(directory).resolve()
        base_dir, head_dir = temporary / "base", temporary / "head"
        snapshot(args.base, base_dir)
        snapshot(args.head, head_dir)
        generated = temporary / "include"
        (generated / "bits").mkdir(parents=True)
        (generated / "bits/alltypes.h").write_bytes(
            (spicule / "arch/aarch64/bits/alltypes.h.gen").read_bytes()
            + (spicule / "include/alltypes.h.gen").read_bytes())
        plugin = build_plugin(spicule, temporary)
        flags = compiler_flags(spicule, generated)
        plugin_flags = [
            "-fsyntax-only", "-fno-color-diagnostics", "-fmessage-length=0",
            "-fmacro-backtrace-limit=0", "-ferror-limit=0",
            "-Xclang", "-load", "-Xclang", str(plugin),
            "-Xclang", "-add-plugin", "-Xclang", "spicule-signal-safety",
        ]
        checker_path = spicule / "tools/lint-signal-safety.py"
        checker = runpy.run_path(str(checker_path))
        fixture_log = temporary / "plugin-fixtures.log"
        fixture_log.write_text("".join(compile_source(flags + plugin_flags,
                                                      path.relative_to(spicule), spicule)
                                       for path in sorted((spicule / "tools/lint-signal-safety-fixtures").glob("*.c"))))
        checker["check_fixtures"](fixture_log)

        def suite_flags(directory):
            suite = directory / SUITE
            return [*flags, f"-I{suite / 'include'}", f"-I{suite}"]

        def depends_on_shared(directory, case):
            # Dependency mode tolerates missing headers in unrelated cases.
            # Affected cases still have to compile successfully with the plugin.
            process = subprocess.run(
                ["clang-18", *suite_flags(directory), "-w", "-fno-color-diagnostics",
                 "-ferror-limit=0", "-M", "-MG", "-MT", "dependencies", str(case)],
                cwd=directory, capture_output=True, text=True)
            if process.returncode:
                # Clang still emits a complete dependency list for explicitly
                # unsupported configurations guarded by #error. Other failures
                # can truncate that list and must stop the gate.
                errors = re.findall(r"^.*?error: ", process.stderr, re.MULTILINE)
                intentional = PREPROCESSOR_ERROR.findall(process.stderr)
                if process.returncode != 1 or not errors or len(errors) != len(intentional):
                    raise RuntimeError(f"Cannot read dependencies of {case} in {directory}\n"
                                       f"{process.stderr}")
            target, separator, deps = process.stdout.partition(":")
            if target != "dependencies" or not separator:
                raise RuntimeError(f"Cannot read dependencies of {case} in {directory}")
            deps = shlex.split(deps.replace("\\\n", "").replace("$$", "$"))
            return any(source_path(file, directory) in shared for file in deps)

        def affected(case):
            return (depends_on_shared(head_dir, case)
                    or (case in old_cases and depends_on_shared(base_dir, case)))

        def analyze(directory, case):
            output = compile_source(
                [*suite_flags(directory), *plugin_flags, "-Werror=thread-safety"],
                case, directory,
            )
            return collect(output, checker["DIAGNOSTIC"], directory)

        def check(case):
            after = analyze(head_dir, case)
            if not after or case not in old_cases:
                return after
            try:
                before = analyze(base_dir, case)
            except CompilationError:
                # An uncompilable baseline cannot account for any finding.
                return after
            return list(regressions(before, after, base_dir, head_dir))

        failures = 0
        with ThreadPoolExecutor(max_workers=args.jobs) as executor:
            if shared:
                candidates = sorted(new_cases - selected)
                selected.update(case for case, impacted in zip(candidates, executor.map(affected, candidates))
                                if impacted)
            ordered = sorted(selected)
            for case, findings in zip(ordered, executor.map(check, ordered)):
                for finding in findings:
                    place = finding.location
                    reason, handler, expression = finding.reason
                    print(f"{place.path}:{place.line}:{place.column}: {reason} "
                          f"in {handler}: {expression} (fixture {case})")
                    failures += 1
        print(f"Checked {len(selected)} POSIX interface fixtures, {failures} new findings")
        return int(failures != 0)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (RuntimeError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
