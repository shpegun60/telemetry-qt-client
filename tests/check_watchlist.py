"""Run the actual 65-Field Qt Watchlist against the independent native TCP peer.

The emulator's optional trace retains real response bytes; assertions below
independently decode those bytes and verify the three bounded ReadMany portions.
SPDX-License-Identifier: MIT
"""
import argparse
import json
from pathlib import Path
import re
import struct
import sys
import time
from check_process_lifecycle import Capture, demand, digest, parsed, qt_test_environment


def many(frame):
    header = parsed(frame)
    demand(header['operation'] == 5 and header['reply'] and header['dispatch'] == 0,
           'Expected successful real ReadMany reply')
    payload = frame[32:]
    demand(len(payload) >= 2, 'Missing ReadMany count')
    count = struct.unpack_from('<H', payload)[0]
    demand(1 <= count <= 32, 'ReadMany count exceeds the bounded wire operation')
    ids, at = [], 2
    for _ in range(count):
        demand(at + 8 <= len(payload), 'Truncated ReadMany item')
        field, status, reserved, size = struct.unpack_from('<IBBH', payload, at)
        at += 8
        demand(status == 0 and reserved == 0 and size in (4, 8) and at + size <= len(payload),
               'Unexpected item status/size in successful fixture cycle')
        ids.append(field)
        at += size
    demand(at == len(payload), 'Trailing ReadMany bytes')
    return ids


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
    summary = dict(schema='telemetry-watchlist-pair-v1', passed=False, hardware=False)
    try:
        peer = Capture('emulator', [str(emulator), '--profile', 'basic', '--port', '0', '--pause',
                       '--trace-encoded', '--quit-after', '30000'], output, environment)
        captures.append(peer)
        port = None
        while time.monotonic() - started < 10:
            peer.refresh()
            ready = [r for r in peer.records if r.get('ready')]
            if ready:
                demand(len(ready) == 1 and ready[0].get('host') == '127.0.0.1', 'Unexpected readiness')
                port = ready[0]['port']
                break
            demand(peer.process.poll() is None, 'Emulator ended before readiness')
            time.sleep(0.01)
        demand(port is not None, 'No emulator readiness within ten seconds')
        screenshot = output/'client.png'
        actual = Capture('client', [str(client), '--watch-test', '--host', '127.0.0.1',
                         '--port', str(port), '--screenshot', str(screenshot)], output, environment)
        captures.append(actual)
        while actual.process.poll() is None and time.monotonic() - started < 26:
            peer.refresh(); actual.refresh()
            time.sleep(0.01)
        demand(actual.process.poll() == 0, 'Client did not complete the Watchlist check successfully')
        actual.refresh()
        reports = [re.fullmatch(r'Watchlist passed: ([0-9]+) checks; fields=65', line) for line in actual.lines]
        reports = [match for match in reports if match]
        demand(len(reports) == 1 and int(reports[0][1]) >= 30, 'Missing client check result')
        demand([line for line in actual.lines if line.startswith('QML warnings:')] == ['QML warnings: 0'],
               'Actual QML warnings must remain zero')
        demand(screenshot.read_bytes().startswith(b'\x89PNG\r\n\x1a\n'), 'Missing real QML window capture')
        demand(peer.process.wait(timeout=35) == 0, 'Emulator must exit normally')
        peer.refresh()
        native = [r for r in peer.records if r.get('summary')]
        demand(len(native) == 1 and all(native[0].get(k) == 0 for k in ('writes','commands','services')),
               'Read-only Watchlist journey must perform no mutation')
        trace = [r for r in peer.records if r.get('encoded')]
        demand(trace and all(r['operation'] in (4, 5) for r in trace), 'Unexpected mutation on the wire')
        replies = [r for r in trace if r['operation'] == 5]
        portions = [many(bytes.fromhex(r['replyHex'])) for r in replies]
        expected = [0, 1, 2, 3] + [131072 + i for i in range(61)]
        demand([len(p) for p in portions[:3]] == [32, 32, 1] and sum(portions[:3], []) == expected,
               'First 65-Field cycle must be exactly32+32+1 in selected order')
        sessions = sorted({r['session'] for r in trace})
        demand(len(sessions) == 2 and sessions[1] > sessions[0], 'Reconnect must use a newer session')
        fresh_portions = [many(bytes.fromhex(r['replyHex'])) for r in replies if r['session'] == sessions[1]]
        demand([len(p) for p in fresh_portions] == [32, 32, 1] and sum(fresh_portions, []) == expected,
               'Fresh session must publish one explicit65-Field cycle')
        old_portions = [many(bytes.fromhex(r['replyHex'])) for r in replies if r['session'] == sessions[0]]
        demand(len(old_portions) in (4, 5) and old_portions[3] == expected[:32] and
               all(p == expected[:32] for p in old_portions[4:]),
               'Stop must drain its one accepted portion without submitting remaining portions')
        singles = [r['endpoint'] for r in trace if r['operation'] == 4 and r['session'] == sessions[0]]
        demand(singles == [65536] + expected, 'Explicit Individual cycle must use65 ordinary FieldReads in order')
        summary.update(passed=True, clientChecks=int(reports[0][1]), fields=65, qmlWarnings=0,
                       portions=[len(p) for p in portions], sessions=sessions,
                       native=native[0], trace=trace)
    except Exception as error:
        summary['error'] = f'{type(error).__name__}: {error}'
    finally:
        for capture in captures:
            capture.stop_owned(); capture.refresh()
        summary.update(seconds=time.monotonic()-started,
                       binaries=[dict(path=str(p), sha256=digest(p)) for p in (emulator,client)],
                       runnerSha256=digest(Path(__file__)),
                       supportHelperSha256=digest(Path(__file__).with_name('check_process_lifecycle.py')),
                       files=[dict(path=p.name, sha256=digest(p)) for p in sorted(output.iterdir()) if p.is_file()])
        (output/'summary.json').write_text(json.dumps(summary, indent=2)+'\n', encoding='utf-8')
        print(json.dumps({k:summary.get(k) for k in ('passed','clientChecks','fields','qmlWarnings','portions','error')}))
    return 0 if summary['passed'] else 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--emulator', type=Path, required=True)
    parser.add_argument('--client', type=Path, required=True)
    parser.add_argument('--output-dir', type=Path, required=True)
    args = parser.parse_args()
    try:
        return run(args)
    except (OSError, AssertionError) as error:
        parser.error(str(error))


if __name__ == '__main__':
    sys.exit(main())
