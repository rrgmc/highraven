#!/usr/bin/env python3
"""task gcc-check: reads with GCC, on a Mac, the sources that changed since origin/next and every
one that includes what changed, to find what else only CI's Linux job reports, and the hidden
members that only MSVC does. It makes no object file, links nothing and runs no test.

    python3 scripts/gcc-check.py [--all] [--base origin/next] [--jobs 8] [--build build/macos]

The build folder must be up to date: it says how each source is compiled and what it includes. GXX
in the environment names the compiler when it is not a g++-<version> on the PATH.
"""

import argparse
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Options of Apple's clang that GCC does not know, or that make files: with a value, and alone.
WITH_VALUE = {"-arch", "-isysroot", "-o", "-MF", "-MT", "-MQ"}
ALONE = {"-c", "-MD", "-fobjc-arc", "-fcolor-diagnostics", "-Winvalid-pch"}

# -Wshadow is for hides_member(). -Wno-psabi: no notes on how an ARM processor passes arguments.
ADDED = ["-fsyntax-only", "-fmax-errors=10", "-fdiagnostics-color=never", "-Wshadow",
         "-Wno-error=shadow", "-Wno-psabi"]


def output(command, folder=ROOT):
    return subprocess.run(command, cwd=folder, check=True, stdout=subprocess.PIPE, text=True).stdout


def find_gcc():
    names = [os.environ["GXX"]] if os.environ.get("GXX") else []
    if not names:
        found = set()
        for folder in os.environ.get("PATH", "").split(os.pathsep):
            if os.path.isdir(folder):
                found.update(re.findall(r"^g\+\+-\d+$", "\n".join(os.listdir(folder)), re.M))
        names = sorted(found, key=lambda name: -int(name.split("-")[1]))
    for name in names:
        path = shutil.which(name)
        # On a Mac, g++ alone is Apple's clang.
        if path and "Free Software Foundation" in output([path, "--version"]):
            return path
    sys.exit("GCC was not found. Install it (brew install gcc), or set GXX to its g++.")


def count_time_as_linux(gcc, folder):
    """A folder with a copy of GCC's own header in which times count in `long`, as on Linux. On a
    Mac it is `long long`, which is also qint64, so a mix of the two types compiles only there."""
    includes = subprocess.run([gcc, "-std=c++20", "-x", "c++", "-M", "-"], check=True, text=True,
                              input="#include <chrono>", stdout=subprocess.PIPE).stdout
    header = next((word for word in includes.split() if word.endswith("/bits/chrono.h")), None)
    if header:
        with open(header, encoding="utf-8") as file:
            text = file.read()
        text = re.sub(r"(#\s*define\s+_GLIBCXX_CHRONO_INT64_T)\s.*", r"\1 long", text)
        os.makedirs(os.path.join(folder, "bits"), exist_ok=True)
        with open(os.path.join(folder, "bits", "chrono.h"), "w", encoding="utf-8") as file:
            file.write(text)
    test = ("#include <chrono>\n#include <type_traits>\n"
            "static_assert(std::is_same_v<std::chrono::milliseconds::rep, long>);\n")
    if subprocess.run([gcc, "-std=c++20", "-I" + folder, "-fsyntax-only", "-x", "c++", "-"],
                      input=test, text=True, stderr=subprocess.DEVNULL).returncode:
        sys.exit("This GCC has another <chrono>: change count_time_as_linux() in " + __file__)
    return folder


def in_repository(path, build):
    """The path from the root of a source of ours, or None."""
    path = os.path.normpath(os.path.join(build, path))
    if path.startswith(build + os.sep) or not path.startswith(ROOT + os.sep):
        return None
    return os.path.relpath(path, ROOT)


def read_build(build):
    """How each source is compiled, and what it includes."""
    ninja = shutil.which("ninja")
    if not ninja:
        sys.exit("ninja was not found. Install it (brew install ninja).")
    rules = "build-Release.ninja"
    if not os.path.exists(os.path.join(build, rules)):
        sys.exit("There is no build in " + build + ": run task build first.")
    commands = {}
    objects = {}
    for entry in json.loads(output([ninja, "-f", rules, "-t", "compdb"], build)):
        source = in_repository(entry["file"], build)
        # What only a Mac compiles is no concern of GCC.
        if source and source.endswith(".cpp") and not source.endswith("_mac.cpp") \
                and entry["output"].endswith(".o") and source not in commands:
            commands[source] = entry["command"]
            objects[entry["output"]] = source
    includes = {source: {source} for source in commands}
    source = None
    for line in output([ninja, "-f", rules, "-t", "deps"], build).splitlines():
        if line.startswith(" "):
            path = in_repository(line.strip(), build) if source else None
            if path:
                includes[source].add(path)
        else:
            source = objects.get(line.split(": #deps")[0])
    return commands, includes


def changed_since(base):
    start = output(["git", "merge-base", base, "HEAD"]).strip()
    return set(output(["git", "diff", "--name-only", "--diff-filter=d", start]).splitlines()
               + output(["git", "ls-files", "--others", "--exclude-standard"]).splitlines())


def for_gcc(command, gcc, times):
    # Ninja puts steps before and after some commands.
    words = shlex.split(command.split(" && ")[0] if " && " in command else command)
    while words and not re.search(r"(clang|c)\+\+$", words[0]): # ccache, or "sh -c"
        words.pop(0)
    result = [gcc, "-I" + times]
    rest = iter(words[1:])
    for word in rest:
        if word in WITH_VALUE or word.startswith("-Xarch_"):
            next(rest, None)
        elif word not in ALONE and not word.startswith("-mmacosx-version-min"):
            result.append(word)
    return result + ADDED


def split(text):
    """What GCC says, by error or warning, each with the lines around it that belong to it."""
    parts = []
    before = []
    for line in text.splitlines():
        if re.match(r"In file included from |\s+from |\S.*: (In|At) ", line):
            before.append(line)
        elif re.match(r"\S.*: (fatal error|error|warning): ", line) or not parts:
            parts.append(before + [line])
            before = []
        else:
            parts[-1] += before + [line]
            before = []
    return ["\n".join(part) for part in parts]


def hides_member(part, function):
    """Whether a variable or a parameter has the name of a member of its class: MSVC's C4458, an
    error in our build for Windows. MSVC accepts the other names that GCC calls hidden, such as the
    parameters of a constructor, which stand on a line without a semicolon."""
    found = re.search(r"declaration of .* shadows a member of .*\n\s*\d+ \|(.*)", part)
    return bool(found) and (";" in found[1] or "In constructor" not in function)


def refusals(parts):
    """The messages that count. GCC names the function only above the first message in it."""
    kept = []
    function = ""
    for part in parts:
        named = re.findall(r"^.*: In .*:$", part, re.MULTILINE)
        function = named[-1] if named else function
        if "[-Wshadow]" not in part or hides_member(part, function):
            kept.append(part)
    return kept


def main():
    parser = argparse.ArgumentParser(description="Reads with GCC what changed, as CI's Linux job.")
    parser.add_argument("--all", action="store_true", help="every source, not only what changed")
    parser.add_argument("--base", default="origin/next", help="what counts as unchanged")
    parser.add_argument("--jobs", type=int, default=8)
    parser.add_argument("--build", default=os.path.join(ROOT, "build", "macos"))
    options = parser.parse_args()
    if sys.platform != "darwin":
        sys.exit("This is for a Mac. On Linux the usual build uses GCC; on Windows: task clang-check")

    gcc = find_gcc()
    build = os.path.abspath(options.build)
    commands, includes = read_build(build)
    if options.all:
        sources = sorted(commands)
    else:
        changed = changed_since(options.base)
        if any(re.match(r"cmake/|CMakePresets\.json$|scripts/gcc-check", path) for path in changed):
            print("The build's settings changed too. To check every file: task gcc-check -- --all")
        sources = sorted(source for source in commands if includes[source] & changed)
    if not sources:
        print("No C++ source changed since " + options.base + ".")
        return
    print(f"Reading {len(sources)} source file(s) with {os.path.basename(gcc)}, "
          f"{options.jobs} at once", flush=True)

    times = count_time_as_linux(gcc, os.path.join(build, "gcc-check"))

    def check(source):
        run = subprocess.run(for_gcc(commands[source], gcc, times), cwd=build, text=True,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        parts = split(run.stdout.replace(ROOT + os.sep, ""))
        kept = refusals(parts)
        return source, "\n".join(kept if kept or not run.returncode else parts)

    refused = 0
    with ThreadPoolExecutor(options.jobs) as pool:
        for source, text in pool.map(check, sources):
            if text:
                refused += 1
                print(f"\n--- {source}\n{text.rstrip()}", flush=True)
    if refused:
        sys.exit(f"\nGCC refuses {refused} of {len(sources)} source file(s): see above.")
    print("GCC found nothing.")


if __name__ == "__main__":
    main()
