"""The Watchlist's push within the device's largest push frame (SUB-1).

Runs the client's --watch-push-fit-test against the standalone device with
--push-frame-bytes. The device still names 256 Fields in its subscribe.bin,
but a push holds only that many bytes, and it refuses a watch whose push would
not fit - then nothing would be pushed at all. 182 bytes are the 32-byte
header, the 2-byte count and ten values: Voltage, Current and Power (f32, 12
bytes each), Counter (u64, 16) and Signal01 to Signal06 (f64, 16 each). The
client must ask for exactly those ten, in row order, and poll the other 55.
SPDX-License-Identifier: MIT
"""
import argparse
import json
from pathlib import Path
import re
import sys
import time
from check_process_lifecycle import Capture, demand, digest, qt_test_environment

FRAME, EXPECTED = 182, 10


def run(args):
    requested = args.output_dir.expanduser()
    demand(not requested.exists() and not requested.is_symlink(), 'Output path must be fresh')
    output = requested.resolve()
    workspace = Path(__file__).resolve().parents[2]
    demand(output != workspace and workspace not in output.parents, 'Output must be outside sources')
    emulator, client = (p.expanduser().resolve() for p in (args.emulator, args.client))
    demand(emulator.is_file() and client.is_file(), 'Both built programs are required')
    output.mkdir(parents=True)
    environment = qt_test_environment()
    captures, started = [], time.monotonic()
    summary = dict(schema='telemetry-push-fit-v1', passed=False, hardware=False, frame=FRAME, expected=EXPECTED)
    try:
        peer = Capture('device', [str(emulator), '--profile', 'basic', '--port', '0', '--pause',
                                  '--push-frame-bytes', str(FRAME), '--quit-after', '20000'], output, environment)
        captures.append(peer)
        port = None
        while time.monotonic() - started < 10:
            peer.refresh()
            ready = [r for r in peer.records if r.get('ready')]
            if ready:
                port = ready[0]['port']
                break
            demand(peer.process.poll() is None, 'Device ended before readiness')
            time.sleep(0.01)
        demand(port is not None, 'No device readiness within ten seconds')
        actual = Capture('client', [str(client), '--watch-push-fit-test', '--expect-pushed', str(EXPECTED),
                                    '--host', '127.0.0.1', '--port', str(port)], output, environment)
        captures.append(actual)
        while actual.process.poll() is None and time.monotonic() - started < 19:
            peer.refresh(); actual.refresh()
            time.sleep(0.01)
        actual.refresh()
        demand(actual.process.poll() == 0, 'The client check did not pass: ' + ' | '.join(actual.lines[-5:]))
        reports = [re.fullmatch(r'Watch push fit passed: ([0-9]+) checks; pushed=([0-9]+) polled=([0-9]+)', line)
                   for line in actual.lines]
        reports = [match for match in reports if match]
        demand(len(reports) == 1 and int(reports[0][2]) == EXPECTED and int(reports[0][3]) == 65 - EXPECTED,
               'Missing client result')
        demand([line for line in actual.lines if line.startswith('QML warnings:')] == ['QML warnings: 0'],
               'QML warnings must remain zero')
        demand(peer.process.wait(timeout=25) == 0, 'The device must exit normally')
        peer.refresh()
        native = [r for r in peer.records if r.get('summary')]
        demand(len(native) == 1 and all(native[0].get(k) == 0 for k in ('writes', 'commands', 'services')),
               'Watching must change nothing on the device')
        summary.update(passed=True, clientChecks=int(reports[0][1]), pushed=EXPECTED, polled=65 - EXPECTED)
    except Exception as error:
        summary['error'] = f'{type(error).__name__}: {error}'
    finally:
        for capture in captures:
            capture.stop_owned(); capture.refresh()
        summary.update(seconds=time.monotonic() - started,
                       binaries=[dict(path=str(p), sha256=digest(p)) for p in (emulator, client)],
                       runnerSha256=digest(Path(__file__)),
                       files=[dict(path=p.name, sha256=digest(p)) for p in sorted(output.iterdir()) if p.is_file()])
        (output/'summary.json').write_text(json.dumps(summary, indent=2) + '\n', encoding='utf-8')
        print(json.dumps({k: summary.get(k) for k in ('passed', 'clientChecks', 'pushed', 'polled', 'error')}))
    return 0 if summary['passed'] else 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--emulator', type=Path, required=True)
    parser.add_argument('--client', type=Path, required=True)
    parser.add_argument('--output-dir', type=Path, required=True)
    sys.exit(run(parser.parse_args()))


if __name__ == '__main__':
    main()
