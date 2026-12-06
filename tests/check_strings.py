#!/usr/bin/env python3
"""Every string the program shows goes through qsTr, whole. MIT.

    python tests/check_strings.py

Scans the program's QML and JavaScript string literals ("...", '...', `...`):

- On a line that sets a visible property - text, title, placeholderText,
  ToolTip.text, Accessible.name, caption, detail, description - every literal
  with a letter must be the single argument of qsTr, whatever its case.
- Elsewhere, a literal that reads as words (a space, a capital, a menu
  mnemonic &) must be in qsTr; a lower-case single token ("ready", "tcp",
  "hh:mm:ss") is an identifier and passes.
- qsTr takes one literal: qsTr("a" + b), qsTr(variable) and qsTr("a" "b") fail,
  and so does a literal that holds "qsTr(" or starts with ")" - the trace of a
  broken rewrite.

Never looked at: imports, objectName, uniqueName, font.family, shortcut
sequences, resource sources and colours. A line may opt out with a trailing
`// untranslated: <why>`; the reason is required. Standard library only.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
SKIP_LINE = re.compile(r'^\s*(import\b|//|\*)')
IDENTIFIER_PROPERTY = re.compile(r'(objectName|uniqueName|sequence|shortcut|font\.family|source)\s*:\s*("(?:[^"\\]|\\.)*"|\'(?:[^\'\\]|\\.)*\')')
# The views' title by its key: workspaceViews in the window, host.views in a
# dock of its own (DS-2c).
VIEW_TITLE_LOOKUP = re.compile(r'(?:workspaceViews|\bhost\.views)\.titleFor\(\s*(?:"[a-z][a-z0-9-]*"|\'[a-z][a-z0-9-]*\')\s*\)')
VISIBLE_PROPERTY = re.compile(r'^\s*(text|title|placeholderText|ToolTip\.text|Accessible\.name|caption|detail|description)\s*:')
LITERAL = re.compile(r'"((?:[^"\\]|\\.)*)"|\'((?:[^\'\\]|\\.)*)\'|`((?:[^`\\]|\\.)*)`')
QSTR_CALL = re.compile(r'qsTr\(\s*(?P<arg>"(?:[^"\\]|\\.)*")\s*(?P<next>[,)])')
QSTR_ANY = re.compile(r'qsTr\(')
COLOUR = re.compile(r'^#[0-9a-fA-F]{3,8}$')
OPT_OUT = re.compile(r'//\s*untranslated:\s*\S')


def words(literal: str) -> bool:
    return ' ' in literal or literal[:1].isupper() or '&' in literal


def check_line(line: str):
    """Yield a problem for each literal that should be, or is wrongly, in qsTr."""
    code = IDENTIFIER_PROPERTY.sub('', line)
    # The registry translates each visible name once; this argument is its
    # stable lookup key, not a second occurrence of the displayed title.
    code = VIEW_TITLE_LOOKUP.sub('', code)
    # Every qsTr( must be followed by exactly one literal and then , or ).
    calls = list(QSTR_CALL.finditer(code))
    if len(calls) != len(QSTR_ANY.findall(code)):
        yield 'qsTr takes one string literal'
    for call in calls:
        text = call.group('arg')[1:-1]
        if 'qsTr(' in text or text.startswith(')'):
            yield f'broken qsTr literal {call.group("arg")}'
    stripped = QSTR_CALL.sub('qsTr(', code)
    visible_line = bool(VISIBLE_PROPERTY.match(line))
    for match in LITERAL.finditer(stripped):
        literal = next(group for group in match.groups() if group is not None)
        if not re.search(r'[A-Za-z]', literal) or COLOUR.match(literal):
            continue
        if visible_line or words(literal):
            yield f'"{literal}" is not in qsTr()'


def main() -> int:
    problems = []
    files = sorted(list((ROOT / 'app').rglob('*.qml')) + list((ROOT / 'app').rglob('*.js')))
    for path in files:
        for number, line in enumerate(path.read_text(encoding='utf-8').splitlines(), 1):
            if OPT_OUT.search(line) or SKIP_LINE.match(line):
                continue
            for problem in check_line(line):
                problems.append(f'{path.relative_to(ROOT).as_posix()}:{number}: {problem}')
    for problem in problems:
        print(problem)
    print(f'{len(problems)} problem(s) with visible strings' if problems else 'every visible string is in qsTr()')
    return 1 if problems else 0


def self_test() -> None:
    """The cases that once slipped through, and ordinary ones that must pass."""
    bad = ['text: "yes"', 'text: x ? "yes" : "no"', 'title: qsTr("&%1…qsTr(").arg(a) : ")"',
           'text: qsTr("Found " + n)', 'text: qsTr(name)', "text: 'Hello'", 'foo("Open file")',
           'title: "Watchlist"', 'title: workspaceViews.titleFor("tree") + " untranslated"',
           'title: dock.host.views.titleFor("tree") + " untranslated"', 'title: titleFor("tree")']
    good = ['text: qsTr("yes")', 'text: x ? qsTr("&Stop") : qsTr("&Start")', 'objectName: "Startcard"',
            'state === "ready"', 'text: qsTr("%n day(s)", "", n)', 'color: "#ffffff"', 'key: "recent:" + index',
            'title: workspaceViews.titleFor("tree")', 'title: dock.host.views.titleFor("tree")', 'shortcut: "Ctrl+K"']
    for line in bad:
        assert list(check_line(line)), f'should fail: {line}'
    for line in good:
        assert not list(check_line(line)), f'should pass: {line} -> {list(check_line(line))}'


if __name__ == '__main__':
    self_test()
    sys.exit(main())
