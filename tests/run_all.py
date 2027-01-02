#!/usr/bin/env python3
"""Run every check of the program against a build directory. MIT.

    python tests/run_all.py --build <build dir> --output-dir <dir outside the repository>

The build directory must hold telemetry-qt-client-checks and
telemetry-demo-device (TELEMETRY_CLIENT_BUILD_CHECKS=ON). Every
check starts its own disposable emulated device; nothing contacts real hardware.
The full suite needs a desktop. Use the native Windows platform, or a
real/Xvfb display on Linux. Do not force the offscreen platform: the suite also
checks floating-window activation and rendered frames.

    --offscreen        without a desktop, as on GitHub: every check that is true there, several at a time. What only a
                       desktop can judge is left out, by NEEDS_DESKTOP below, and named with its reason at the end.
    --part build       only what looks at the sources and at the whole build tree
    --part 1/2         one of two parts of all the others, so that two computers share them

Exit code 0 only when every check passed that was to be run.
"""
import argparse
import json
import locale
import os
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import NamedTuple
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'third-party/telemetry-ux/tests/support'))
import own_names

HERE = Path(__file__).resolve().parent

# What only a desktop can judge, by the argument that names the check: --offscreen leaves these out, and nothing else.
MENU = 'a menu is a window of its own, and without a desktop nobody gives the keys back to the row when it closes'
NEEDS_DESKTOP = {
    '--bottom-panel-check': MENU,
    '--row-menus-check': MENU,
    '--project-check': MENU,
    '--file-lifecycle-check': 'the tooltip of a button that is off does not come up without a desktop',
}


# The folder where what each check has said is kept whole.
LOGS = []


class Check(NamedTuple):
    title: str
    command: list
    timeout: int = 600
    # The device that has to listen before it begins: its port is added to the command.
    device: Path | None = None
    # It looks at the sources or at the whole build tree, and not at a program alone.
    of_build: bool = False

    @property
    def needs_desktop(self) -> str:
        return next((why for name, why in NEEDS_DESKTOP.items() if name in self.command), '')


def program(build: Path, name: str) -> Path:
    for candidate in (build / name, build / (name + '.exe')):
        if candidate.is_file():
            return candidate
    sys.exit(f'{name} not found in {build}')


def configured_tool(build: Path, key: str, fallback: str) -> str:
    """Reuse the build's tools even when Qt Creator did not put them on PATH."""
    try:
        lines = (build / 'CMakeCache.txt').read_text(encoding='utf-8', errors='replace').splitlines()
    except OSError:
        return fallback
    for line in lines:
        name, separator, value = line.partition('=')
        if separator and name.partition(':')[0] == key:
            return value if value and value != 'NOTFOUND' and not value.endswith('-NOTFOUND') else fallback
    return fallback


def output_text(output: bytes) -> str:
    # Nested Python runners use UTF-8, while native printf on Windows can
    # still use the system code page even with PYTHONUTF8 set on this runner.
    try:
        return output.decode('utf-8')
    except UnicodeDecodeError:
        return output.decode(locale.getencoding(), errors='replace')


def run(title: str, command: list, timeout: int = 600) -> bool:
    started = time.monotonic()
    try:
        result = subprocess.run([str(part) for part in command], stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, timeout=timeout)
        code, output = result.returncode, output_text(result.stdout)
    except subprocess.TimeoutExpired as late:
        code, output = f'not over after {timeout} s', output_text(late.stdout or b'')
    tail = output.strip().splitlines()[-1:] if output.strip() else ['']
    verdict = 'PASS' if code == 0 else f'FAIL ({code})'
    text = f'{verdict:10} {title} [{time.monotonic() - started:.1f} s] {tail[0][:160]}\n'
    if LOGS:
        name = ''.join(letter if letter.isalnum() else '-' for letter in title[:60]).strip('-')
        (LOGS[0] / f'{name}.txt').write_text(f'{[str(part) for part in command]}\n{verdict}\n\n{output}', encoding='utf-8')
    if code != 0:
        # Of a long one the lines that say what fell, wherever they stand.
        fell = [line for line in output[:-4000].splitlines() if 'FAIL' in line]
        text += '\n'.join([*fell[:40], output[-4000:], ''])
    # One write, so the lines of checks that run together never mix.
    sys.stdout.write(text)
    sys.stdout.flush()
    return code == 0


def run_together(checks: list, at_once: int) -> list:
    """Checks that share nothing - each has its own device on a free port and its
    own output directory. On a desktop only those without a window run at the
    same time: the others need the focus and run one by one."""
    with ThreadPoolExecutor(max_workers=max(1, at_once)) as pool:
        return list(pool.map(run_check, checks))


def run_check(check: Check) -> bool:
    if check.device:
        return with_device(check.title, check.command, check.device, check.timeout)
    return run(check.title, check.command, check.timeout)


def with_device(title: str, command: list, device: Path, timeout: int) -> bool:
    """For checks that need a device already listening: one on a free port."""
    peer = subprocess.Popen([str(device), '--profile', 'basic', '--port', '0'], stdout=subprocess.PIPE, text=True)
    try:
        line = peer.stdout.readline()
        port = json.loads(line)['port'] if line.startswith('{') else None
        if not port:
            print(f'FAIL       {title}: the device printed no ready line ({line.strip()!r})')
            return False
        return run(title, [*command, '--port', port], timeout)
    finally:
        peer.terminate()
        try:
            peer.wait(10)
        except subprocess.TimeoutExpired:
            peer.kill()


def with_panel(source: Path, target: Path, name: str, open_tab: bool) -> None:
    """A copy of a saved layout naming one panel more, as a layout saved while
    that panel existed: an open tab beside Batch, or a closed panel."""
    data = json.loads(source.read_text(encoding='utf-8'))
    batch = next(dock for dock in data['allDockWidgets'] if dock['uniqueName'] == 'telemetry.batch')
    data['allDockWidgets'].append(dict(batch, uniqueName=name))
    if open_tab:
        windows = data['mainWindows'] + data.get('floatingWindows', [])
        frames = [frame for window in windows for frame in window['multiSplitterLayout']['frames'].values()
                  if 'telemetry.batch' in frame['dockWidgets']]
        frames[0]['dockWidgets'].append(name)
    else:
        data['closedDockWidgets'].append(name)
    target.write_text(json.dumps(data), encoding='utf-8')


def check_layouts(checks: Path, output: Path) -> list:
    """One after the other: each goes on with the file of the one before."""
    layout = output / 'layout.json'
    results = []
    # The layout comes back after a restart; damaged and missing files fall back.
    layout.unlink(missing_ok=True)
    results.append(run('Layout: prepare a non-default layout', [checks, '--prepare-layout', '--layout-file', layout]))
    results.append(run('Layout: restored after a restart', [checks, '--expect-layout', 'restored', '--layout-file', layout]))
    # CD-1: a layout saved while the Compare dock existed still opens, without
    # it and without a warning, and is saved again without it; a panel that
    # never existed is still refused.
    retired = output / 'layout-with-compare.json'
    for open_tab in (True, False):
        with_panel(layout, retired, 'telemetry.compare', open_tab)
        state = 'open beside Batch' if open_tab else 'closed'
        results.append(run(f'Layout: one saved with the Compare dock {state} still opens',
                           [checks, '--expect-layout', 'restored', '--layout-file', retired]))
    with_panel(layout, output / 'layout-unknown-panel.json', 'telemetry.gone', False)
    results.append(run('Layout: one naming a panel that never existed falls back to the default',
                       [checks, '--expect-layout', 'default', '--layout-file', output / 'layout-unknown-panel.json']))
    resaved = run('Layout: the one with the Compare dock saved again',
                  [checks, '--prepare-layout', '--layout-file', retired])
    forgotten = resaved and 'telemetry.compare' not in retired.read_text(encoding='utf-8')
    results.append(forgotten)
    print(f"{'PASS' if forgotten else 'FAIL':10} Layout: saved again, it no longer names the Compare dock")
    layout.write_text('{ not json', encoding='utf-8')
    results.append(run('Layout: a damaged file falls back to the default', [checks, '--expect-layout', 'default', '--layout-file', layout]))
    layout.unlink()
    results.append(run('Layout: a missing file gives the default', [checks, '--expect-layout', 'default', '--layout-file', layout]))
    results.append(run('Title bar: float the Device tree, maximise and restore it, dock it back', [checks, '--title-bar-check', '--layout-file', output / 'title-bar.json']))
    # Negative control: a restored layout must not be claimed when there is none.
    (output / 'none.json').unlink(missing_ok=True)
    control = subprocess.run([str(checks), '--expect-layout', 'restored', '--layout-file', str(output / 'none.json')],
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
    results.append(control.returncode != 0)
    print(f"{'PASS' if control.returncode != 0 else 'FAIL':10} Negative control: 'restored' refused without a saved layout")
    return results


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--build', type=Path, required=True, help='The CMake build directory')
    parser.add_argument('--output-dir', type=Path, required=True, help='New directory for results; outside the source workspace')
    parser.add_argument('--libraries', type=Path, help='The folder with the installed SDK and UX: a program is made and built with them')
    parser.add_argument('--offscreen', action='store_true', help='No desktop: the checks that are true without one, several at a time')
    parser.add_argument('--part', default='', help='"build", or one of several parts of the others, "1/2"')
    parser.add_argument('--jobs', type=int, default=3, help='How many at a time with --offscreen')
    parser.add_argument('--list', action='store_true', help='Say what would be run, and run nothing')
    arguments = parser.parse_args()
    number, parts = (int(each) for each in arguments.part.split('/')) if '/' in arguments.part else (1, 1)
    if not (1 <= number <= parts) or arguments.part and '/' not in arguments.part and arguments.part != 'build':
        sys.exit('--part is "build", or "1/2" and the like')
    output = arguments.output_dir.resolve()
    workspace = HERE.parent.parent
    if workspace in output.parents or output == workspace:
        sys.exit('The output directory must be outside the source workspace')
    if output.exists() or arguments.output_dir.is_symlink():
        sys.exit('The output directory must be new and not a symlink')
    (output / 'said').mkdir(parents=True)
    LOGS.append(output / 'said')
    checks = program(arguments.build, 'telemetry-qt-client-checks')
    device = program(arguments.build, 'telemetry-demo-device')
    cmake = configured_tool(arguments.build, 'CMAKE_COMMAND', 'cmake')
    git = configured_tool(arguments.build, 'GIT_EXECUTABLE', 'git')
    python = sys.executable
    # What is not run here, and why.
    left = []
    together = [
        Check('Dependency preparation: pinned sources and preserved local library work',
            [python, HERE / 'check_dependencies.py', '--cmake', cmake, '--git', git,
             '--output-dir', output / 'dependencies'], of_build=True),
        Check('Configuration: no CMake warning, ours or a library\'s',
            [python, HERE / 'check_configure.py', '--cmake', cmake, '--build', arguments.build], of_build=True),
        Check('Project tree in Qt Creator follows the disk; the load profile only with the checks',
            [python, HERE / 'check_project_tree.py', '--cmake', cmake, '--build', arguments.build], of_build=True),
        Check('Lifecycle: the device exits after a Command',
            [python, HERE / 'check_process_lifecycle.py', '--emulator', device, '--client', checks, '--output-dir', output / 'lifecycle']),
        Check('Lifecycle: the device exits after a Batch',
            [python, HERE / 'check_process_lifecycle.py', '--emulator', device, '--client', checks, '--output-dir', output / 'lifecycle-batch', '--batch']),
        Check('Device TCP boundaries, with ReadMany and Batch',
            [python, HERE / 'check_tcp.py', '--emulator', device, '--output-dir', output / 'tcp']),
        Check('Device TCP boundaries, without ReadMany',
            [python, HERE / 'check_tcp.py', '--emulator', device, '--output-dir', output / 'tcp-no-read-many',
             '--no-read-many']),
        Check('Device-pushed values: subscribe.bin, pushes between replies, Changed, the stop',
            [python, HERE / 'check_push.py', '--emulator', device, '--output-dir', output / 'push']),
        Check('Device-pushed values without ReadMany: the session bound by the first request',
            [python, HERE / 'check_push.py', '--emulator', device, '--output-dir', output / 'push-no-read-many',
             '--no-read-many']),
        Check('Device configuration persistence',
            [python, HERE / 'check_persistence.py', '--emulator', device, '--output-dir', output / 'persistence']),
    ]
    alone = [
        Check('Every visible string goes through qsTr', [python, HERE / 'check_strings.py'], of_build=True),
        Check('One place says what a device is called', [python, HERE / 'check_device_names.py'], of_build=True),
        Check('Emulated device model validation', [device, '--self-test']),
        Check('Emulated device files: Basic lists its Modbus map, Rich and Large list no modbus.bin',
            [program(arguments.build, 'telemetry-demo-modbus-file-checks')]),
        Check('Emulated device thread: its Counter keeps advancing through a 500 ms stall of the GUI thread',
            [program(arguments.build, 'telemetry-demo-thread-checks')]),
        Check('Build paths: no object deeper than the Windows guard records',
            [python, HERE / 'check_build_paths.py', '--build', arguments.build], of_build=True),
        Check('Native diagnostics: failed QML incubation is rejected even at Info severity',
            [program(arguments.build, 'telemetry-native-warnings-checks')]),
        Check('Emulated device: start card, connect, its window, 23.5 and 23,5 in its inputs, close on disconnect', [checks, '--demo-device-check']),
        Check('Two devices of one kind, one after the other by the form, Recent and a project: nothing typed for the first comes to the second',
            [checks, '--one-kind-check']),
        Check('Device names: Rename the device of one that keeps its name and of one that keeps none, the sign beside a name that does not tell, and nothing over a broken list',
            [checks, '--device-names-check', '--screenshot', output / 'device-names.png']),
        Check('Device places: two boards of one kind at the ports, in Recent, after a break, in Files and over the runs of the Trend, and nobody looks at the other recordings before the list opens',
            [checks, '--device-places-check', '--screenshot', output / 'device-places.png']),
        Check('Kept map: whose Modbus map Device exports without a connection and from when, with an ID and without one, in a copied project and in one of an earlier version',
            [checks, '--kept-map-check']),
        Check('A recorded device that goes: looked for by itself with pauses that grow, until it is back or somebody stops it; ten times, for good, another one, one without an ID',
            [checks, '--look-again-check']),
        Check('Start card and connection panel by keyboard, the failed device marked, a double click in Recent',
            [checks, '--start-keys-check']),
        Check('Window words: the Log\'s filter, an & in a name, why a command is off, where a problem leads, a download refused',
            [checks, '--window-words-check']),
        Check('Bottom panel: Problems, Log filtering and captured export, one connection-failure report',
            [checks, '--bottom-panel-check']),
        Check('Log lines: the start-up warning and its resolution, a Command, a refused write, a Service; severity never from words',
            [checks, '--log-lines-check', '--screenshot', output / 'log-lines.png']),
        Check('Log and Problems: all a person can do with them, one log in the window, a Batch\'s line, a transfer cancelled or tried again on another connection',
            [checks, '--log-and-problems-check', '--screenshot', output / 'log-and-problems.png']),
        Check('Files-only: missing/malformed Descriptor keeps List and Read connected',
            [checks, '--files-only-check']),
        Check('Workspace: shared Actions and all named Views', [checks, '--workspace-check']),
        Check('Command palette: real keys, live Actions, disabled execution and floating-window focus',
            [checks, '--command-palette-check']),
        Check('Keyboard and contrast: Tab and Shift+Tab walk every perspective and every pane open - named, visible, enabled stops, no trap; every text drawn meets WCAG contrast',
            [checks, '--keyboard-walk-check']),
        Check('Kinds: every kind glyph in every window sits on a row that says its kind - group, Command, Service, Field; every row\'s text inside its row',
            [checks, '--kind-words-check']),
        Check('Row menus: every window\'s opens at its row from the keyboard, stops only on items on show, Copy path and Properties alike',
            [checks, '--row-menus-check']),
        # Never on the desktop: a drag that begins there is the system's, with its own mouse.
        Check('Plot drops: a value dragged from the Device tree and from the Watchlist, as a list and as a tree, is drawn; + Value is offered; the tree keeps its units',
            [checks, '-platform', 'offscreen', '--plot-drops-check']),
        # Offscreen like the drops: it presses in the window and takes no focus from the desktop.
        Check('What the device says for a person: asked before a Command, with values or none, and before a Batch; decimals in the rows, whole in the tooltip and where it is copied',
            [checks, '-platform', 'offscreen', '--question-check', '--screenshot', output / 'question.png']),
        # Offscreen like the drops: it types into the window and takes no focus from the desktop.
        Check('Arrays: an array of the device as a picture from the three row menus, its step kept in the project, nothing read behind another tab, a layout of before',
            [checks, '-platform', 'offscreen', '--arrays-check']),
        Check('Value limits and the Modbus map: the device\'s units, ranges and defaults in Details - the unit slot, the range line, the header; where a master reads each value, exported',
            [checks, '--value-limits-check', '--screenshot', output / 'value-limits.png']),
        Check('Endpoint requests: a row of the open descriptor leads to Details, the Device tree, the Watchlist and the Plot, and says why it cannot',
            [checks, '--endpoint-requests-check']),
        Check('Endpoint selection: real TCP, independent input ownership and refusal',
            [checks, '--endpoint-selection-check']),
        Check('Endpoint activation: native menu ordering, Cancel focus, discard and independent panels',
            [checks, '--endpoint-selection-ui-check']),
        Check('Details: client style, unread schema, request/response geometry and one Service',
            [program(arguments.build, 'telemetry-details-ui-checks'), output / 'details-ui']),
        Check('Project file: the .tproj in its folder, New, Open, rename and one writer',
            [program(arguments.build, 'telemetry-project-state-checks')]),
        Check('Project conversion: older projects once, safe to repeat or interrupt, a deep recording kept',
            [program(arguments.build, 'telemetry-project-migration-checks')]),
        Check('Project import: asynchronous copy, cancellation and shutdown',
            [program(arguments.build, 'telemetry-project-import-checks')]),
        Check('Save project as: a whole copy, its exclusions, Cancel and a failed read leaving nothing, a deep target',
            [program(arguments.build, 'telemetry-project-copy-checks')]),
        Check('New project: the disk asked once the typing rests, never in the window\'s thread; a disk that is slow',
            [program(arguments.build, 'telemetry-project-plan-checks')]),
        Check('Recent projects: one list for two windows, a file another program holds, a drive that does not answer',
            [program(arguments.build, 'telemetry-recent-projects-checks')]),
        Check('Your own Qt program, without its window: what the computer has, the plan, one made by the script, the programs against a device, one file changed and undone',
            [program(arguments.build, 'telemetry-own-program-checks'), '--python', python]),
        # Offscreen, all of them: they type into windows and take no focus from the desktop.
        Check('Your own Qt program, its window: every state with its words and what its buttons ask for, the list, the keys, no word cut at three widths',
            [program(arguments.build, 'telemetry-own-program-window-checks'), '-platform', 'offscreen', '--pictures', output / 'own-program']),
        Check('Your own Qt program in the client: where it starts, nothing asked before it is opened, it follows the client, Qt Creator after the question',
            [checks, '-platform', 'offscreen', '--own-program-check', '--screenshot', output / 'own-program.png']),
        Check('Your own Qt program: the client closed while the files are made ends, with no window left',
            [checks, '-platform', 'offscreen', '--own-program-close-check']),
        Check('Trend traces: runs, whole reads, a zoomed view in full, the changes of a state, Follow and the saved Trend',
            [program(arguments.build, 'telemetry-recorded-traces-checks')]),
        Check('Watch recording: real TCP, prepare-before-read, drain and storage refusal',
            [program(arguments.build, 'telemetry-watch-recording-checks'), output / 'watch-recording']),
        Check('Recording window: project choice, native Start/Stop and close after flush',
            [checks, '--recording-window-check']),
        Check('Closing while another program holds the recording\'s file: said, waited for, closed when it is saved',
            [checks, '--close-while-saving-check', 'wait']),
        Check('Closing while another program holds the recording\'s file: Close now',
            [checks, '--close-while-saving-check', 'now']),
        Check('Closing while another program holds the recording\'s file for good: the loss is said first',
            [checks, '--close-while-saving-check', 'lost']),
        Check('Closing over an answer that a full disk did not take, while the recording goes on: what it is and why, and Discard and close',
            [checks, '--close-while-saving-check', 'kept', '--screenshot', output / 'kept-answer.png']),
        Check('Trend composition: one header row, run picker, + Value, empty states, narrow docks',
            [program(arguments.build, 'telemetry-history-content-checks'), output / 'history-content']),
        Check('Trend analysis: real SQLite on the component of the Plot, Measure, copy, box zoom, find, saved Trend',
            [program(arguments.build, 'telemetry-history-multi-checks'), output / 'history-multi']),
        Check('Project window: New and Open, conversion, rename, files, import, saved state and switching',
            [checks, '--project-check']),
        Check('Project at start: one open elsewhere is refused in its own window, no main window',
            [checks, '--project-start-check']),
        Check('Project presentation: saved watch names, local documents and admission',
            [checks, '--project-presentation-check']),
        Check('Project native Close: cancellation, refused save and pre-teardown layout',
            [checks, '--project-close-check']),
        Check('Project data: a project not restored keeps its file, Save as, Close project, the Watchlist offline, a close that cannot write',
            [checks, '--project-data-check']),
        Check('A double click on a recent project opens it and connects to nothing that comes under the pointer',
            [checks, '--recent-double-click-check']),
        Check('Close during a write to the device: asked first, waits for the write to end, stays open when it was not written',
            [checks, '--close-during-write-check']),
        Check('Close during a write, a Command, a Service or a Batch: waits for the answer, asks when it takes long, stays open when it is lost',
            [checks, '--close-during-call-check']),
        *[Check('Close over several things at once: ' + words, [checks, '--close-together-check', what]) for what, words in (
            ('file+call', 'a file being written and a Service'),
            ('call+recording', 'a Service and polling that is recorded'),
            ('file+recording+held', 'a file being written and a recording whose file is held'),
            ('call+recording+held', 'a Service and a recording whose file is held'),
            ('file+call+recording+held', 'all three; each asked about once, Cancel takes the answers back'),
            ('missing+recording+held', "the project's file gone and a recording whose file is held"),
            ('file+call+document+missing+recording+held', 'every question of the close'),
            ('write-wait', 'a value written: waited for, and closed when it is answered'))],
        Check('Writes to the device that end with a question: one at a time, each about its own file, none dropped in silence',
            [checks, '--write-questions-check']),
        Check('Perspectives: independent saved arrangements, failures and restart',
            [python, HERE / 'check_perspectives.py', '--client', checks, '--output-dir', output / 'perspectives']),
        Check('Retired panel: layouts saved with "Your own panel" open without it, everything else in place',
            [python, HERE / 'check_retired_panels.py', '--client', checks, '--output-dir', output / 'retired-panels']),
        Check('Device files: the list, Open as a table and as hex in the Viewer, Download of every file',
            [checks, '--files-check']),
        Check('File lifecycle: Files buttons say why not; descriptor in words; protocol files read-only; replace asked; state line and marks; firmware changed',
            [checks, '--file-lifecycle-check', '--screenshot', output / 'file-lifecycle.png']),
        Check('File questions: several opened at once, edits not saved, downloads into a folder that has them or of the copies',
            [checks, '-platform', 'offscreen', '--file-questions-check', '--screenshot', output / 'file-questions.png']),
        Check('Viewer tabs: every way to change and close one, its menu, the tabs a project of 1.6.0 saved, and what else is done with files',
            [checks, '-platform', 'offscreen', '--viewer-tabs-check', '--screenshot', output / 'viewer-tabs.png']),
        Check('Menus of files: the tab or the row goes while its menu is open, the shortcuts of the window stay',
            [checks, '-platform', 'offscreen', '--file-menus-check']),
        Check('Connection: selector, panel, forms, Recent kept across a restart', [checks, '--connection-check'], device=device),
        Check('Smoke test: read, edit, write, Command, Service, reconnect', [checks, '--smoke-test'], device=device),
        Check('Watchlist: 65 Fields, Stop, individual reads, reconnect',
            [python, HERE / 'check_watchlist.py', '--emulator', device, '--client', checks, '--output-dir', output / 'watchlist']),
        Check('Watchlist Batch: struct Fields in one Batch, and one by one without it (load profile)',
            [python, HERE / 'check_watchlist_batch.py', '--emulator', device, '--client', checks,
             '--output-dir', output / 'watchlist-batch']),
        Check('Watchlist push: as many values as the device\'s push frame holds, the rest polled',
            [python, HERE / 'check_push_fit.py', '--emulator', device, '--client', checks,
             '--output-dir', output / 'push-fit']),
        Check('Batch: ordered Mixed Batch, refusal without Batch',
            [python, HERE / 'check_batch.py', '--emulator', device, '--client', checks, '--output-dir', output / 'batch']),
    ]
    # A program is made, built and connected: this needs the libraries as a person installs them.
    if arguments.libraries:
        alone.append(Check('Your own Qt program from end to end: made, built, started, connected; the firmware changed, refused, updated, built, connected',
                           [checks, '-platform', 'offscreen', '--own-program-build-check', arguments.libraries.resolve(), '--python', python,
                            '--screenshot', output / 'own-program.png'], timeout=2400))
    else:
        left.append(('Your own Qt program from end to end', 'say where the libraries are, --libraries <what install_packages.py made>'))
    # A device on a serial port. Its ports are inside the check, at the pace of
    # a real line; the program draws its windows offscreen by itself.
    if configured_tool(arguments.build, 'TELEMETRY_CLIENT_SERIAL', 'ON').upper() in ('OFF', '0', 'NO', 'FALSE'):
        left.append(('Serial', 'this build was configured with TELEMETRY_CLIENT_SERIAL=OFF'))
    else:
        serial = program(arguments.build, 'telemetry-serial-checks')
        steps = [
            ('Serial: settings, labels and refusals in words, one spelling of a port', 'method'),
            ('Serial form: the ports with their descriptions, typed ones, the baud rate, all by keys', 'form'),
            ('Serial form opened again: the port it offers is the one Connect uses; one the user cleared stays empty', 'offer'),
            ('Serial session: tree, Details, Watchlist, a file, Batch, the cable out and in, the project', 'session'),
            ('Serial session with values the device pushes', 'pushes'),
            ('Serial at 115,200 baud: what connecting, the Watchlist, the Plot, Batch and a file say of the pace', 'slow'),
        ]
        alone += [Check(title, [serial, part]) for title, part in steps]
    # Which of them, and how.
    if arguments.offscreen:
        os.environ.setdefault('QT_QPA_PLATFORM', 'offscreen')
        os.environ.setdefault('QT_QUICK_BACKEND', 'software')
        if sys.platform == 'win32':
            # That platform looks for fonts in Qt's own folder, which has none.
            os.environ.setdefault('QT_QPA_FONTDIR', str(Path(os.environ['SystemRoot']) / 'Fonts'))
        left += [(each.title, each.needs_desktop) for each in alone if each.needs_desktop]
        alone = [each for each in alone if not each.needs_desktop]
    layouts = arguments.part != 'build' and number == parts
    if arguments.part:
        mine = [each for each in together + alone if each.of_build == (arguments.part == 'build')]
        mine = mine[number - 1::parts]
        together, alone = [each for each in together if each in mine], [each for each in alone if each in mine]
        # Said once, by the first of them.
        left = left if number == 1 and arguments.part != 'build' else []
    if arguments.list:
        for each in together + alone:
            print(each.title)
        print('Layouts, one after the other' if layouts else '')
        for title, why in left:
            print(f'NOT RUN    {title}: {why}')
        return 0
    if arguments.offscreen:
        results = run_together(together + alone, arguments.jobs)
    else:
        results = run_together(together, len(together)) + [run_check(each) for each in alone]
    if layouts:
        results += check_layouts(checks, output)
    passed = sum(results)
    for title, why in left:
        print(f'NOT RUN    {title}: {why}')
    said = f'{passed}/{len(results)} checks passed' + (f', {len(left)} not run here' if left else '')
    print(said)
    if summary := os.environ.get('GITHUB_STEP_SUMMARY'):
        with open(summary, 'a', encoding='utf-8') as page:
            page.write(f'### {sys.platform}, part {arguments.part or "all"}: {said}\n\n' + ''.join(f'- not run: {title}: {why}\n' for title, why in left) + '\n')
    return 0 if passed == len(results) else 1


if __name__ == '__main__':
    sys.exit(main())
