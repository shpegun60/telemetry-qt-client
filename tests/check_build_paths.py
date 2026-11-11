#!/usr/bin/env python3
"""The Windows build-path guard is still measured right.

cmake/BuildPathLength.cmake stops configuration when the build directory is too
long for the deepest object the build writes, which it records by hand. When a
library renames a target or adds files, that record can become too short and
the guard lets a mid-build failure back in. This reads build.ninja and fails
when any object is deeper than the recorded one. MIT."""
import argparse
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent


def recorded() -> str:
    text = (HERE.parent / 'cmake' / 'BuildPathLength.cmake').read_text(encoding='utf-8')
    found = re.search(r'set\(TELEMETRY_CLIENT_DEEPEST_OBJECT\s+"([^"]+)"\)', text)
    if not found:
        sys.exit('cmake/BuildPathLength.cmake records no deepest object')
    return found[1]


def shortest_form(path: str) -> str:
    """The object as CMake places it under a build directory long enough to
    matter: the folders between "<target>.dir/" and the file become one
    32-digit hash when that is shorter (seen in a 110-character build:
    "..._autogen/mocs_compilation.cpp.obj" became "82600be7.../mocs_..."). A
    short build directory keeps the long form, so measure what CMake cannot
    shorten."""
    marker = path.find('.dir/')
    if marker < 0:
        return path
    head, rest = path[:marker + len('.dir/')], path[marker + len('.dir/'):]
    if '/' not in rest:
        return path
    hashed = 'h' * 32 + '/' + rest.rsplit('/', 1)[1]
    return head + (hashed if len(hashed) < len(rest) else rest)


def deepest(build: Path) -> str:
    ninja = (build / 'build.ninja').read_text(encoding='utf-8', errors='replace')
    longest = ''
    for line in ninja.splitlines():
        if not line.startswith('build '):
            continue
        # "build <outputs> [| <implicit outputs>]: rule <inputs>"; "$:" and "$ "
        # are escaped characters inside a path.
        outputs = line[len('build '):]
        outputs = re.split(r'(?<!\$):', outputs, maxsplit=1)[0]
        for path in re.split(r'(?<!\$) ', outputs.replace(' | ', ' ')):
            path = path.replace('$:', ':').replace('$ ', ' ')
            if not path.endswith(('.obj', '.o')) or Path(path).is_absolute():
                continue
            path = shortest_form(path)
            if len(path) > len(longest):
                longest = path
    return longest


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--build', type=Path, required=True, help='A configured Ninja build directory')
    arguments = parser.parse_args()
    if not (arguments.build / 'build.ninja').is_file():
        sys.exit('Not a Ninja build directory: ' + str(arguments.build))
    record, measured = recorded(), deepest(arguments.build)
    print(f'recorded {len(record)}: {record}')
    print(f'measured {len(measured)}: {measured}')
    if len(measured) > len(record):
        print('FAIL: an object is deeper than cmake/BuildPathLength.cmake records; record the measured one')
        return 1
    print('PASS: no object is deeper than the recorded one')
    return 0


if __name__ == '__main__':
    sys.exit(main())
