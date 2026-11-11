#!/usr/bin/env python3
"""Every string the program shows goes through qsTr. MIT.

    python tests/check_strings.py

Scans the program's QML and JavaScript for string literals outside qsTr(...)
that read as words a person sees: a literal with a letter that holds a space,
starts with a capital or carries a menu mnemonic (&). Internal identifiers are
lower-case single words ("ready", "emulated", "primary") and pass. Never looked
at: imports, objectName, uniqueName, font.family, shortcut sequences, resource
sources, colours and time formats. A line may opt out with a trailing
`// untranslated: <why>`. Standard library only.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
SKIP_LINE = re.compile(r'^\s*(import\b|objectName\s*:|uniqueName\s*:|font\.family\s*:|sequence\s*:|source\s*:|//|\*)')
QSTR = re.compile(r'qsTr\(\s*"(?:[^"\\]|\\.)*"')
LITERAL = re.compile(r'"((?:[^"\\]|\\.)*)"')
COLOUR = re.compile(r'^#[0-9a-fA-F]{3,8}$')
TIME_FORMAT = re.compile(r'^[hHmsapAP:. ]+$')


def visible(literal: str) -> bool:
    if not re.search(r'[A-Za-z]', literal) or COLOUR.match(literal) or TIME_FORMAT.match(literal):
        return False
    return ' ' in literal or literal[:1].isupper() or '&' in literal or literal.startswith('\\n')


def main() -> int:
    problems = []
    files = sorted(list((ROOT / 'app').rglob('*.qml')) + list((ROOT / 'app').rglob('*.js')))
    for path in files:
        for number, line in enumerate(path.read_text(encoding='utf-8').splitlines(), 1):
            if '// untranslated:' in line or SKIP_LINE.match(line):
                continue
            code = QSTR.sub('qsTr(', line)
            code = re.sub(r'(objectName|uniqueName|sequence|font\.family|source)\s*:\s*"(?:[^"\\]|\\.)*"', '', code)
            for match in LITERAL.finditer(code):
                if visible(match.group(1)):
                    problems.append(f'{path.relative_to(ROOT).as_posix()}:{number}: "{match.group(1)}"')
    for problem in problems:
        print(problem)
    print(f'{len(problems)} visible string(s) outside qsTr()' if problems else 'every visible string is in qsTr()')
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
