#!/usr/bin/env python3
"""Run every check of the program against a build directory. MIT.

    python tests/run_all.py --build <build dir> --output-dir <dir outside the repository>

The build directory must hold telemetry-qt-client-checks and
telemetry-demo-device (TELEMETRY_CLIENT_BUILD_CHECKS=ON, the default). Every
check starts its own disposable emulated device; nothing contacts real hardware.
On a machine without a display, set QT_QPA_PLATFORM=offscreen.
Exit code 0 only when every check passed.
"""
import argparse
import json
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent


def program(build: Path, name: str) -> Path:
    for candidate in (build / name, build / (name + '.exe')):
        if candidate.is_file():
            return candidate
    sys.exit(f'{name} not found in {build}')


def run(title: str, command: list, timeout: int = 600) -> bool:
    started = time.monotonic()
    result = subprocess.run([str(part) for part in command], stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, timeout=timeout)
    tail = result.stdout.strip().splitlines()[-1:] if result.stdout.strip() else ['']
    verdict = 'PASS' if result.returncode == 0 else f'FAIL ({result.returncode})'
    print(f'{verdict:10} {title} [{time.monotonic() - started:.1f} s] {tail[0][:160]}', flush=True)
    if result.returncode != 0:
        print(result.stdout[-4000:], flush=True)
    return result.returncode == 0


def ux_theme(build: Path):
    """The Theme.qml of the telemetry-ux this build used, from its CMake cache."""
    cache = build / 'CMakeCache.txt'
    if cache.is_file():
        for line in cache.read_text(encoding='utf-8', errors='replace').splitlines():
            for key in ('FETCHCONTENT_SOURCE_DIR_TELEMETRYUX:PATH=', 'TelemetryUX_SOURCE_DIR:STATIC='):
                if line.startswith(key) and line[len(key):].strip():
                    theme = Path(line[len(key):].strip()) / 'lib/qml/Telemetry/UX/Theme.qml'
                    if theme.is_file():
                        return theme
    fetched = build / '_deps/telemetryux-src/lib/qml/Telemetry/UX/Theme.qml'
    return fetched if fetched.is_file() else None


def with_device(title: str, checks: Path, device: Path, mode: str) -> bool:
    """For checks that need a device already listening: one on a free port."""
    peer = subprocess.Popen([str(device), '--port', '0'], stdout=subprocess.PIPE, text=True)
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


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--build', type=Path, required=True, help='The CMake build directory')
    parser.add_argument('--output-dir', type=Path, required=True, help='Where checks write; outside the repository')
    arguments = parser.parse_args()
    output = arguments.output_dir.resolve()
    if HERE.parent in output.parents or output == HERE.parent:
        sys.exit('The output directory must be outside the repository')
    output.mkdir(parents=True, exist_ok=True)
    checks = program(arguments.build, 'telemetry-qt-client-checks')
    device = program(arguments.build, 'telemetry-demo-device')
    python = sys.executable
    layout = output / 'layout.json'
    theme = ux_theme(arguments.build)
    results = [
        run('Every visible string goes through qsTr', [python, HERE / 'check_strings.py']),
        run('The C++ palette equals the Theme roles it names',
            [python, HERE / 'check_palette.py'] + (['--theme', theme] if theme else [])),
        run('Build paths: no object deeper than the Windows guard records',
            [python, HERE / 'check_build_paths.py', '--build', arguments.build]),
        run('Emulated device: start card, connect, its window, close on disconnect', [checks, '--demo-device-check']),
        run('Device files: the list, Open as a table and as hex in the Viewer, Download of every file',
            [checks, '--files-check']),
        with_device('Connection: selector, panel, forms, Recent kept across a restart', checks, device, '--connection-check'),
        with_device('Smoke test: read, edit, write, Command, Service, reconnect', checks, device, '--smoke-test'),
        run('Watchlist: 65 Fields, Stop, individual reads, reconnect',
            [python, HERE / 'check_watchlist.py', '--emulator', device, '--client', checks, '--output-dir', output / 'watchlist']),
        run('Batch: ordered Mixed Batch, refusal without Batch',
            [python, HERE / 'check_batch.py', '--emulator', device, '--client', checks, '--output-dir', output / 'batch']),
        run('Lifecycle: the device exits after a Command',
            [python, HERE / 'check_process_lifecycle.py', '--emulator', device, '--client', checks, '--output-dir', output / 'lifecycle']),
        run('Lifecycle: the device exits after a Batch',
            [python, HERE / 'check_process_lifecycle.py', '--emulator', device, '--client', checks, '--output-dir', output / 'lifecycle-batch', '--batch']),
        run('Device TCP boundaries, default profile',
            [python, HERE / 'check_tcp.py', '--emulator', device, '--output-dir', output / 'tcp']),
        run('Device TCP boundaries, legacy profile',
            [python, HERE / 'check_tcp.py', '--emulator', device, '--output-dir', output / 'tcp-legacy', '--profile', 'legacy']),
        run('Device configuration persistence',
            [python, HERE / 'check_persistence.py', '--emulator', device, '--output-dir', output / 'persistence']),
    ]
    # The layout comes back after a restart; damaged and missing files fall back.
    layout.unlink(missing_ok=True)
    results.append(run('Layout: prepare a non-default layout', [checks, '--prepare-layout', '--layout-file', layout]))
    results.append(run('Layout: restored after a restart', [checks, '--expect-layout', 'restored', '--layout-file', layout]))
    layout.write_text('{ not json', encoding='utf-8')
    results.append(run('Layout: a damaged file falls back to the default', [checks, '--expect-layout', 'default', '--layout-file', layout]))
    layout.unlink()
    results.append(run('Layout: a missing file gives the default', [checks, '--expect-layout', 'default', '--layout-file', layout]))
    results.append(run('Title bar: float and dock the Device tree', [checks, '--title-bar-check', '--layout-file', output / 'title-bar.json']))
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
