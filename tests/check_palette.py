#!/usr/bin/env python3
"""The C++ application palette equals the Theme roles it names. MIT.

    python tests/check_palette.py [--theme <Theme.qml>]

app/App.cpp repeats Theme values, because Qt 6.4 cannot read a QML singleton
from C++. Each entry names its role; this check reads Theme.qml - from
--theme, or from the telemetry-ux checkout or build tree it finds - and fails
on a value that differs or a role that does not exist. Standard library only.
"""
import argparse
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]


def theme_file(given):
    if given:
        return pathlib.Path(given)
    candidates = list(ROOT.parent.glob('telemetry-ux*/lib/qml/Telemetry/UX/Theme.qml'))
    candidates += list(ROOT.parent.glob('.build/*/_deps/telemetryux-src/lib/qml/Telemetry/UX/Theme.qml'))
    candidates = [c for c in candidates if 'theme' in c.read_text(encoding='utf-8').lower()]
    if not candidates:
        sys.exit('Theme.qml not found: pass --theme')
    return max(candidates, key=lambda c: len(re.findall(r'property color', c.read_text(encoding='utf-8'))))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--theme', help='Telemetry.UX Theme.qml to compare with')
    arguments = parser.parse_args()
    path = theme_file(arguments.theme)
    roles = dict(re.findall(r'property color (\w+):\s*"(#[0-9a-fA-F]{6})"', path.read_text(encoding='utf-8')))
    entries = re.findall(r'\{QPalette::(\w+), "(\w+)", "(#[0-9a-fA-F]{6})"\}',
                         (ROOT / 'app/App.cpp').read_text(encoding='utf-8'))
    if not entries:
        sys.exit('No palette entries found in app/App.cpp')
    problems = []
    for palette_role, theme_role, value in entries:
        if theme_role not in roles:
            problems.append(f'{palette_role}: no Theme role {theme_role}')
        elif roles[theme_role].lower() != value.lower():
            problems.append(f'{palette_role}: {value} but Theme.{theme_role} is {roles[theme_role]}')
    for problem in problems:
        print('FAIL', problem)
    print(f'{len(entries) - len(problems)} of {len(entries)} palette entries equal their Theme role ({path})')
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
