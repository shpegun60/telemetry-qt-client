#!/usr/bin/env python3
"""Run every check of the program against a build directory. MIT.

    python tests/run_all.py --build <build dir> --output-dir <dir outside the repository>

The build directory must hold telemetry-qt-client-checks and
telemetry-demo-device (TELEMETRY_CLIENT_BUILD_CHECKS=ON). Every
check starts its own disposable emulated device; nothing contacts real hardware.
The full suite needs a desktop. Use the native Windows platform, or a
real/Xvfb display on Linux. Do not force the offscreen platform: the suite also
checks floating-window activation and rendered frames.
Exit code 0 only when every check passed.
"""
import argparse
import json
import locale
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'third-party/telemetry-ux/tests/support'))
import own_names

HERE = Path(__file__).resolve().parent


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
    result = subprocess.run([str(part) for part in command], stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, timeout=timeout)
    output = output_text(result.stdout)
    tail = output.strip().splitlines()[-1:] if output.strip() else ['']
    verdict = 'PASS' if result.returncode == 0 else f'FAIL ({result.returncode})'
    text = f'{verdict:10} {title} [{time.monotonic() - started:.1f} s] {tail[0][:160]}\n'
    if result.returncode != 0:
        text += output[-4000:] + '\n'
    # One write, so the lines of checks that run together never mix.
    sys.stdout.write(text)
    sys.stdout.flush()
    return result.returncode == 0


def run_together(jobs: list) -> list:
    """Checks that open no window and share nothing - each has its own device on
    a free port and its own output directory - and mostly wait. They run at the
    same time; the checks with windows need the focus and run one by one."""
    with ThreadPoolExecutor(max_workers=len(jobs)) as pool:
        return list(pool.map(lambda job: run(*job), jobs))


def with_device(title: str, checks: Path, device: Path, mode: str) -> bool:
    """For checks that need a device already listening: one on a free port."""
    peer = subprocess.Popen([str(device), '--profile', 'basic', '--port', '0'], stdout=subprocess.PIPE, text=True)
    try:
        line = peer.stdout.readline()
        port = json.loads(line)['port'] if line.startswith('{') else None
        if not port:
            print(f'FAIL       {title}: the device printed no ready line ({line.strip()!r})')
            return False
        return run(title, [checks, mode, '--port', port])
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


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--build', type=Path, required=True, help='The CMake build directory')
    parser.add_argument('--output-dir', type=Path, required=True, help='New directory for results; outside the source workspace')
    parser.add_argument('--libraries', type=Path, help='The folder with the installed SDK and UX: a program is made and built with them')
    arguments = parser.parse_args()
    output = arguments.output_dir.resolve()
    workspace = HERE.parent.parent
    if workspace in output.parents or output == workspace:
        sys.exit('The output directory must be outside the source workspace')
    if output.exists() or arguments.output_dir.is_symlink():
        sys.exit('The output directory must be new and not a symlink')
    output.mkdir(parents=True)
    checks = program(arguments.build, 'telemetry-qt-client-checks')
    device = program(arguments.build, 'telemetry-demo-device')
    cmake = configured_tool(arguments.build, 'CMAKE_COMMAND', 'cmake')
    git = configured_tool(arguments.build, 'GIT_EXECUTABLE', 'git')
    python = sys.executable
    layout = output / 'layout.json'
    results = run_together([
        ('Dependency preparation: pinned sources and preserved local library work',
            [python, HERE / 'check_dependencies.py', '--cmake', cmake, '--git', git,
             '--output-dir', output / 'dependencies']),
        ('Configuration: no CMake warning, ours or a library\'s',
            [python, HERE / 'check_configure.py', '--cmake', cmake, '--build', arguments.build]),
        ('Project tree in Qt Creator follows the disk; the load profile only with the checks',
            [python, HERE / 'check_project_tree.py', '--cmake', cmake, '--build', arguments.build]),
        ('Lifecycle: the device exits after a Command',
            [python, HERE / 'check_process_lifecycle.py', '--emulator', device, '--client', checks, '--output-dir', output / 'lifecycle']),
        ('Lifecycle: the device exits after a Batch',
            [python, HERE / 'check_process_lifecycle.py', '--emulator', device, '--client', checks, '--output-dir', output / 'lifecycle-batch', '--batch']),
        ('Device TCP boundaries, with ReadMany and Batch',
            [python, HERE / 'check_tcp.py', '--emulator', device, '--output-dir', output / 'tcp']),
        ('Device TCP boundaries, without ReadMany',
            [python, HERE / 'check_tcp.py', '--emulator', device, '--output-dir', output / 'tcp-no-read-many',
             '--no-read-many']),
        ('Device-pushed values: subscribe.bin, pushes between replies, Changed, the stop',
            [python, HERE / 'check_push.py', '--emulator', device, '--output-dir', output / 'push']),
        ('Device-pushed values without ReadMany: the session bound by the first request',
            [python, HERE / 'check_push.py', '--emulator', device, '--output-dir', output / 'push-no-read-many',
             '--no-read-many']),
        ('Device configuration persistence',
            [python, HERE / 'check_persistence.py', '--emulator', device, '--output-dir', output / 'persistence']),
    ])
    results += [
        run('Every visible string goes through qsTr', [python, HERE / 'check_strings.py']),
        run('One place says what a device is called', [python, HERE / 'check_device_names.py']),
        run('Emulated device model validation', [device, '--self-test']),
        run('Emulated device files: Basic lists its Modbus map, Rich and Large list no modbus.bin',
            [program(arguments.build, 'telemetry-demo-modbus-file-checks')]),
        run('Emulated device thread: its Counter keeps advancing through a 500 ms stall of the GUI thread',
            [program(arguments.build, 'telemetry-demo-thread-checks')]),
        run('Build paths: no object deeper than the Windows guard records',
            [python, HERE / 'check_build_paths.py', '--build', arguments.build]),
        run('Native diagnostics: failed QML incubation is rejected even at Info severity',
            [program(arguments.build, 'telemetry-native-warnings-checks')]),
        run('Emulated device: start card, connect, its window, 23.5 and 23,5 in its inputs, close on disconnect', [checks, '--demo-device-check']),
        run('Two devices of one kind, one after the other by the form, Recent and a project: nothing typed for the first comes to the second',
            [checks, '--one-kind-check']),
        run('Device names: Rename the device of one that keeps its name and of one that keeps none, the sign beside a name that does not tell, and nothing over a broken list',
            [checks, '--device-names-check', '--screenshot', output / 'device-names.png']),
        run('Kept map: whose Modbus map Device exports without a connection and from when, with an ID and without one, in a copied project and in one of an earlier version',
            [checks, '--kept-map-check']),
        run('A recorded device that goes: looked for by itself with pauses that grow, until it is back or somebody stops it; ten times, for good, another one, one without an ID',
            [checks, '--look-again-check']),
        run('Start card and connection panel by keyboard, the failed device marked, a double click in Recent',
            [checks, '--start-keys-check']),
        run('Window words: the Log\'s filter, an & in a name, why a command is off, where a problem leads, a download refused',
            [checks, '--window-words-check']),
        run('Bottom panel: Problems, Log filtering and captured export, one connection-failure report',
            [checks, '--bottom-panel-check']),
        run('Log lines: the start-up warning and its resolution, a Command, a refused write, a Service; severity never from words',
            [checks, '--log-lines-check', '--screenshot', output / 'log-lines.png']),
        run('Log and Problems: all a person can do with them, one log in the window, a Batch\'s line, a transfer cancelled or tried again on another connection',
            [checks, '--log-and-problems-check', '--screenshot', output / 'log-and-problems.png']),
        run('Files-only: missing/malformed Descriptor keeps List and Read connected',
            [checks, '--files-only-check']),
        run('Workspace: shared Actions and all named Views', [checks, '--workspace-check']),
        run('Command palette: real keys, live Actions, disabled execution and floating-window focus',
            [checks, '--command-palette-check']),
        run('Keyboard and contrast: Tab and Shift+Tab walk every perspective and every pane open - named, visible, enabled stops, no trap; every text drawn meets WCAG contrast',
            [checks, '--keyboard-walk-check']),
        run('Kinds: every kind glyph in every window sits on a row that says its kind - group, Command, Service, Field; every row\'s text inside its row',
            [checks, '--kind-words-check']),
        run('Row menus: every window\'s opens at its row from the keyboard, stops only on items on show, Copy path and Properties alike',
            [checks, '--row-menus-check']),
        # Never on the desktop: a drag that begins there is the system's, with its own mouse.
        run('Plot drops: a value dragged from the Device tree and from the Watchlist, as a list and as a tree, is drawn; + Value is offered; the tree keeps its units',
            [checks, '-platform', 'offscreen', '--plot-drops-check']),
        # Offscreen like the drops: it types into the window and takes no focus from the desktop.
        run('Arrays: an array of the device as a picture from the three row menus, its step kept in the project, nothing read behind another tab, a layout of before',
            [checks, '-platform', 'offscreen', '--arrays-check']),
        run('Value limits and the Modbus map: the device\'s units, ranges and defaults in Details - the unit slot, the range line, the header; where a master reads each value, exported',
            [checks, '--value-limits-check', '--screenshot', output / 'value-limits.png']),
        run('Endpoint requests: a row of the open descriptor leads to Details, the Device tree, the Watchlist and the Plot, and says why it cannot',
            [checks, '--endpoint-requests-check']),
        run('Endpoint selection: real TCP, independent input ownership and refusal',
            [checks, '--endpoint-selection-check']),
        run('Endpoint activation: native menu ordering, Cancel focus, discard and independent panels',
            [checks, '--endpoint-selection-ui-check']),
        run('Details: client style, unread schema, request/response geometry and one Service',
            [program(arguments.build, 'telemetry-details-ui-checks'), output / 'details-ui']),
        run('Project file: the .tproj in its folder, New, Open, rename and one writer',
            [program(arguments.build, 'telemetry-project-state-checks')]),
        run('Project conversion: older projects once, safe to repeat or interrupt, a deep recording kept',
            [program(arguments.build, 'telemetry-project-migration-checks')]),
        run('Project import: asynchronous copy, cancellation and shutdown',
            [program(arguments.build, 'telemetry-project-import-checks')]),
        run('Save project as: a whole copy, its exclusions, Cancel and a failed read leaving nothing, a deep target',
            [program(arguments.build, 'telemetry-project-copy-checks')]),
        run('New project: the disk asked once the typing rests, never in the window\'s thread; a disk that is slow',
            [program(arguments.build, 'telemetry-project-plan-checks')]),
        run('Recent projects: one list for two windows, a file another program holds, a drive that does not answer',
            [program(arguments.build, 'telemetry-recent-projects-checks')]),
        run('Your own Qt program, without its window: what the computer has, the plan, one made by the script, the programs against a device, one file changed and undone',
            [program(arguments.build, 'telemetry-own-program-checks'), '--python', python]),
        # Offscreen, all of them: they type into windows and take no focus from the desktop.
        run('Your own Qt program, its window: every state with its words and what its buttons ask for, the list, the keys, no word cut at three widths',
            [program(arguments.build, 'telemetry-own-program-window-checks'), '-platform', 'offscreen', '--pictures', output / 'own-program']),
        run('Your own Qt program in the client: where it starts, nothing asked before it is opened, it follows the client, Qt Creator after the question',
            [checks, '-platform', 'offscreen', '--own-program-check', '--screenshot', output / 'own-program.png']),
        run('Your own Qt program: the client closed while the files are made ends, with no window left',
            [checks, '-platform', 'offscreen', '--own-program-close-check']),
        run('Trend traces: runs, whole reads, a zoomed view in full, the changes of a state, Follow and the saved Trend',
            [program(arguments.build, 'telemetry-recorded-traces-checks')]),
        run('Watch recording: real TCP, prepare-before-read, drain and storage refusal',
            [program(arguments.build, 'telemetry-watch-recording-checks'), output / 'watch-recording']),
        run('Recording window: project choice, native Start/Stop and close after flush',
            [checks, '--recording-window-check']),
        run('Closing while another program holds the recording\'s file: said, waited for, closed when it is saved',
            [checks, '--close-while-saving-check', 'wait']),
        run('Closing while another program holds the recording\'s file: Close now',
            [checks, '--close-while-saving-check', 'now']),
        run('Closing while another program holds the recording\'s file for good: the loss is said first',
            [checks, '--close-while-saving-check', 'lost']),
        run('Trend composition: one header row, run picker, + Value, empty states, narrow docks',
            [program(arguments.build, 'telemetry-history-content-checks'), output / 'history-content']),
        run('Trend analysis: real SQLite on the component of the Plot, Measure, copy, box zoom, find, saved Trend',
            [program(arguments.build, 'telemetry-history-multi-checks'), output / 'history-multi']),
        run('Project window: New and Open, conversion, rename, files, import, saved state and switching',
            [checks, '--project-check']),
        run('Project at start: one open elsewhere is refused in its own window, no main window',
            [checks, '--project-start-check']),
        run('Project presentation: saved watch names, local documents and admission',
            [checks, '--project-presentation-check']),
        run('Project native Close: cancellation, refused save and pre-teardown layout',
            [checks, '--project-close-check']),
        run('Project data: a project not restored keeps its file, Save as, Close project, the Watchlist offline, a close that cannot write',
            [checks, '--project-data-check']),
        run('A double click on a recent project opens it and connects to nothing that comes under the pointer',
            [checks, '--recent-double-click-check']),
        run('Close during a write to the device: asked first, waits for the write to end, stays open when it was not written',
            [checks, '--close-during-write-check']),
        run('Close during a write, a Command, a Service or a Batch: waits for the answer, asks when it takes long, stays open when it is lost',
            [checks, '--close-during-call-check']),
        *[run('Close over several things at once: ' + words, [checks, '--close-together-check', what]) for what, words in (
            ('file+call', 'a file being written and a Service'),
            ('call+recording', 'a Service and polling that is recorded'),
            ('file+recording+held', 'a file being written and a recording whose file is held'),
            ('call+recording+held', 'a Service and a recording whose file is held'),
            ('file+call+recording+held', 'all three; each asked about once, Cancel takes the answers back'),
            ('missing+recording+held', "the project's file gone and a recording whose file is held"),
            ('file+call+document+missing+recording+held', 'every question of the close'),
            ('write-wait', 'a value written: waited for, and closed when it is answered'))],
        run('Writes to the device that end with a question: one at a time, each about its own file, none dropped in silence',
            [checks, '--write-questions-check']),
        run('Perspectives: independent saved arrangements, failures and restart',
            [python, HERE / 'check_perspectives.py', '--client', checks, '--output-dir', output / 'perspectives']),
        run('Retired panel: layouts saved with "Your own panel" open without it, everything else in place',
            [python, HERE / 'check_retired_panels.py', '--client', checks, '--output-dir', output / 'retired-panels']),
        run('Device files: the list, Open as a table and as hex in the Viewer, Download of every file',
            [checks, '--files-check']),
        run('File lifecycle: Files buttons say why not; descriptor in words; protocol files read-only; replace asked; state line and marks; firmware changed',
            [checks, '--file-lifecycle-check', '--screenshot', output / 'file-lifecycle.png']),
        run('File questions: several opened at once, edits not saved, downloads into a folder that has them or of the copies',
            [checks, '-platform', 'offscreen', '--file-questions-check', '--screenshot', output / 'file-questions.png']),
        run('Viewer tabs: every way to change and close one, its menu, the tabs a project of 1.6.0 saved, and what else is done with files',
            [checks, '-platform', 'offscreen', '--viewer-tabs-check', '--screenshot', output / 'viewer-tabs.png']),
        run('Menus of files: the tab or the row goes while its menu is open, the shortcuts of the window stay',
            [checks, '-platform', 'offscreen', '--file-menus-check']),
        with_device('Connection: selector, panel, forms, Recent kept across a restart', checks, device, '--connection-check'),
        with_device('Smoke test: read, edit, write, Command, Service, reconnect', checks, device, '--smoke-test'),
        run('Watchlist: 65 Fields, Stop, individual reads, reconnect',
            [python, HERE / 'check_watchlist.py', '--emulator', device, '--client', checks, '--output-dir', output / 'watchlist']),
        run('Watchlist Batch: struct Fields in one Batch, and one by one without it (load profile)',
            [python, HERE / 'check_watchlist_batch.py', '--emulator', device, '--client', checks,
             '--output-dir', output / 'watchlist-batch']),
        run('Watchlist push: as many values as the device\'s push frame holds, the rest polled',
            [python, HERE / 'check_push_fit.py', '--emulator', device, '--client', checks,
             '--output-dir', output / 'push-fit']),
        run('Batch: ordered Mixed Batch, refusal without Batch',
            [python, HERE / 'check_batch.py', '--emulator', device, '--client', checks, '--output-dir', output / 'batch']),
    ]
    # A program is made, built and connected: this needs the libraries as a person installs them.
    if arguments.libraries:
        results.append(run('Your own Qt program from end to end: made, built, started, connected; the firmware changed, refused, updated, built, connected',
                           [checks, '-platform', 'offscreen', '--own-program-build-check', arguments.libraries.resolve(), '--python', python,
                            '--screenshot', output / 'own-program.png'], timeout=2400))
    else:
        print('NOT RUN    Your own Qt program from end to end: say where the libraries are, --libraries <what install_packages.py made>')
    # A device on a serial port. Its ports are inside the check, at the pace of
    # a real line; the program draws its windows offscreen by itself.
    if configured_tool(arguments.build, 'TELEMETRY_CLIENT_SERIAL', 'ON').upper() in ('OFF', '0', 'NO', 'FALSE'):
        print('NOT BUILT  Serial: this build was configured with TELEMETRY_CLIENT_SERIAL=OFF')
    else:
        serial = program(arguments.build, 'telemetry-serial-checks')
        parts = [
            ('Serial: settings, labels and refusals in words, one spelling of a port', 'method'),
            ('Serial form: the ports with their descriptions, typed ones, the baud rate, all by keys', 'form'),
            ('Serial form opened again: the port it offers is the one Connect uses; one the user cleared stays empty', 'offer'),
            ('Serial session: tree, Details, Watchlist, a file, Batch, the cable out and in, the project', 'session'),
            ('Serial session with values the device pushes', 'pushes'),
            ('Serial at 115,200 baud: what connecting, the Watchlist, the Plot, Batch and a file say of the pace', 'slow'),
        ]
        results += [run(title, [serial, part]) for title, part in parts]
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
    passed = sum(results)
    print(f'{passed}/{len(results)} checks passed')
    return 0 if passed == len(results) else 1


if __name__ == '__main__':
    sys.exit(main())
