#!/usr/bin/env python3
"""Fail when the pinned cppcheck include roots in platformio.ini no longer cover the libraries.

`pio check` gets the project's include roots from the build system's generated
`.pio/build/<env>/idedata.json`, and that set is not reproducible: the same commit has reported
"No defects found" locally and 2 high + 17 low in CI, because cppcheck without the project's
include roots cannot see function bodies and reports false
`constParameterReference`/`unreadVariable` defects. `platformio.ini`'s `check_flags` pins the
roots instead, so the analysis resolves identically everywhere.

Two ways the pinned list can go wrong, both checked here:

* a pinned path no longer exists (a library was renamed or removed), and
* a library exists in the tree with no pinned root (it was added and not pinned).

Both turn a broken input into a silent verdict change, so both fail the build instead.
"""

import re
import sys
from pathlib import Path

PROJECT_DIR = Path(__file__).resolve().parent.parent
PLATFORMIO_INI = PROJECT_DIR / "platformio.ini"
PINNED_ROOT = re.compile(r"-I\$\{PROJECT_DIR\}/(\S+)")

# A library is covered when a pinned root lives under it. PlatformIO's library finder builds
# every directory under lib/, plus whatever the freeink-sdk lib_deps name; the rest of
# freeink-sdk ships libraries this firmware does not build.
LIB_DIR = Path("lib")
FREEINK_LIB_DEP = re.compile(r"symlink://(freeink-sdk/libs/[\w/]+)")


def pinned_paths():
    paths = [Path(match) for match in PINNED_ROOT.findall(PLATFORMIO_INI.read_text())]
    if not paths:
        sys.exit("error: platformio.ini check_flags pins no -I${PROJECT_DIR}/ roots")
    return paths


def lib_deps_dirs():
    return [Path(match) for match in FREEINK_LIB_DEP.findall(PLATFORMIO_INI.read_text())]


def libraries():
    libs = [child for child in (PROJECT_DIR / LIB_DIR).iterdir() if child.is_dir()]
    return libs + [PROJECT_DIR / directory for directory in lib_deps_dirs()]


def main():
    pinned = pinned_paths()
    problems = []

    for path in pinned:
        if not (PROJECT_DIR / path).exists():
            problems.append(f"{path}: pinned in platformio.ini but not in the tree")

    for library in libraries():
        relative = library.relative_to(PROJECT_DIR)
        if not any(path.is_relative_to(relative) for path in pinned):
            problems.append(
                f"{relative}: no pinned include root in platformio.ini check_flags; "
                "add its include root(s)"
            )

    for problem in problems:
        print(f"error: {problem}", file=sys.stderr)
    if problems:
        sys.exit(1)

    print(f"cppcheck include roots: {len(pinned)} pinned, all present")


if __name__ == "__main__":
    main()
