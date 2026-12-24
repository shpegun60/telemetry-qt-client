"""Check real Qt Batch UI and independently decode the emulator's actual replies.

Starts only disposable localhost processes. No physical device, remote CI or
repository mutation is performed. SPDX-License-Identifier: MIT.
"""
import argparse
import json
from pathlib import Path
import re
import struct
import sys
import time
from check_process_lifecycle import Capture, demand, digest, parsed, qt_test_environment


def decode_batch(frame):
    header = parsed(frame)
    demand(header['operation'] == 6 and header['reply'] and header['dispatch'] == 0,
           'Expected a successful outer Batch reply')
    data = frame[32:]
    demand(len(data) >= 2, 'Missing Batch count')
    count = struct.unpack_from('<H', data)[0]
    demand(1 <= count <= 32, 'Unbounded Batch count')
    rows, at = [], 2
    for _ in range(count):
        demand(at + 12 <= len(data), 'Truncated Batch result')
        endpoint, operation, dispatch, status, reserved, size, reserved2 = struct.unpack_from('<IBBBBHH', data, at)
        at += 12
        demand(1 <= operation <= 4 and reserved == reserved2 == 0 and at + size <= len(data),
               'Invalid Batch result metadata')
        rows.append(dict(endpoint=endpoint, operation=operation, dispatch=dispatch,
                         endpointStatus=status, payload=data[at:at + size]))
        at += size
    demand(at == len(data), 'Trailing Batch result data')
    return rows


def journey(emulator, client, output, mode):
    output.mkdir()
    env = qt_test_environment()
    captures, started = [], time.monotonic()
    result = dict(mode=mode, passed=False)
    try:
        # The Basic model: the tree this check counts.
        options = ['--profile', 'basic'] + ([] if mode == 'mixed' else ['--read-many-only'])
        peer = Capture('emulator', [str(emulator), *options, '--pause', '--trace-encoded',
                       '--port', '0', '--quit-after', '25000' if mode == 'mixed' else '15000'], output, env)
        captures.append(peer)
        port = None
        while time.monotonic() - started < 10:
            peer.refresh()
            ready = [record for record in peer.records if record.get('ready')]
            if ready:
                demand(len(ready) == 1 and ready[0]['host'] == '127.0.0.1', 'Unexpected peer readiness')
                port = ready[0]['port']
                break
            demand(peer.process.poll() is None, 'Peer ended before readiness')
            time.sleep(0.01)
        demand(port is not None, 'Peer did not become ready')
        options = [] if mode == 'mixed' else ['--expect-no-batch']
        # The mixed run shows the Batch expanded, its item pane drawn for every
        # item it selects, with a picture of each (BA-4, BA-5): a warning the
        # pane gives only when it is drawn - BA-6 - fails here too.
        client_env = dict(env, TELEMETRY_BATCH_SHOTS=str(output/'shots')) if mode == 'mixed' else env
        actual = Capture('client', [str(client), '--batch-test', *options, '--host', '127.0.0.1',
                         '--port', str(port), '--screenshot', str(output/'client.png')], output, client_env)
        captures.append(actual)
        while actual.process.poll() is None and time.monotonic() - started < 24:
            actual.refresh(); peer.refresh()
            time.sleep(0.01)
        demand(actual.process.poll() == 0, 'Real client Batch test failed or exceeded deadline')
        actual.refresh()
        reports = [re.fullmatch(r'Batch passed: ([0-9]+) checks; mode=(mixed|unsupported)', line) for line in actual.lines]
        reports = [match for match in reports if match]
        demand(len(reports) == 1 and reports[0][2] == ('mixed' if mode == 'mixed' else 'unsupported'),
               'Missing real client check result')
        expected_checks = 80 if mode == 'mixed' else 4
        demand(int(reports[0][1]) == expected_checks,
               f'Client Batch check count {reports[0][1]}, expected {expected_checks}')
        demand([line for line in actual.lines if line.startswith('QML warnings:')] == ['QML warnings: 0'],
               'QML warnings must remain zero')
        demand((output/'client.png').read_bytes().startswith(b'\x89PNG\r\n\x1a\n'), 'Missing real QML capture')
        demand(peer.process.wait(timeout=35) == 0, 'Peer did not end normally')
        peer.refresh()
        summaries = [record for record in peer.records if record.get('summary')]
        demand(len(summaries) == 1, 'Missing native counter summary')
        native = summaries[0]
        trace = [record for record in peer.records if record.get('encoded')]
        if mode == 'mixed':
            # The first Batch runs twice: again after its Service item's factor
            # was set on the item (BA-4a). The second's write goes once its
            # out-of-range Gain is brought in (VL-3b refuses the run before
            # sending). BA-5 adds a refused Service and its resumed call, and
            # the resumed run's Command; the stopped run's Command was never sent.
            demand(native['writes'] == 3 and native['commands'] == 5 and native['services'] == 6,
                   'Unexpected mutation count or automatic replay')
            batches = [record for record in trace if record['operation'] == 6]
            demand(len(batches) == 12, 'Only the explicit Batch transfers may execute')
            decoded = [decode_batch(bytes.fromhex(record['replyHex'])) for record in batches]
            first, edited, second, by_path, typed, folds = decoded[:6]
            # DT-1's fold memory: two reads of Config, so the Batch pane has
            # two items with the same rows to fold one and not the other.
            demand([(row['operation'], row['endpoint']) for row in folds] == [(4, 65536), (4, 65536)] and
                   all(row['dispatch'] == row['endpointStatus'] == 0 for row in folds),
                   'The fold-memory Batch read something else')
            # BA-5: seventy reads as three transfers of 32, 32 and 6, in order.
            seventy = decoded[6:9]
            demand([len(rows) for rows in seventy] == [32, 32, 6] and
                   all((row['operation'], row['endpoint']) == (4, 2) and row['dispatch'] == row['endpointStatus'] == 0
                       for rows in seventy for row in rows),
                   'Seventy reads did not run as transfers of 32, 32 and 6')
            # A Service refused as item 40 (the eighth of transfer 2): the device
            # went on within the transfer, and transfer 3 was never sent.
            stopped = decoded[9:11]
            demand([len(rows) for rows in stopped] == [32, 32] and
                   (stopped[1][7]['operation'], stopped[1][7]['endpoint']) == (3, 196608) and
                   stopped[1][7]['endpointStatus'] != 0 and
                   all(row['endpointStatus'] == 0 for index, row in enumerate(stopped[1]) if index != 7),
                   'The refused transfer did not stop the run before transfer 3')
            # "Execute again from item 40": items 40-70 in one fresh transfer, the
            # Service now taken and the Command of transfer 3 run.
            resumed = decoded[11]
            demand(len(resumed) == 31 and (resumed[0]['operation'], resumed[0]['endpoint']) == (3, 196608) and
                   (resumed[26]['operation'], resumed[26]['endpoint']) == (2, 196609) and
                   all(row['dispatch'] == row['endpointStatus'] == 0 for row in resumed),
                   'Execute again from item 40 did not run items 40-70 in order')
            # The default profile is a group tree (descriptor v3.1): control
            # is its fourth group, so control/SetEnabled is 0x30001 (196609)
            # and control/Scale 0x30000 (196608); measure/Power stays 2 and
            # device/Config 0x10000 (65536).
            demand(struct.unpack('<f', edited[3]['payload'])[0] == 8,
                   'The item edited after the first run did not reach the device as edited')
            # The fourth was added by name with its values set on the items
            # (BA-4b): SetEnabled false, so Power reads 0 after it and Config's
            # Enabled is off, and Scale 2.5 by 3 is 7.5.
            demand([(row['operation'], row['endpoint']) for row in typed] == [(2, 196609), (4, 2), (3, 196608), (4, 65536)] and
                   all(row['dispatch'] == row['endpointStatus'] == 0 for row in typed) and
                   typed[0]['payload'] == b'' and
                   struct.unpack('<f', typed[1]['payload'])[0] == 0 and
                   struct.unpack('<f', typed[2]['payload'])[0] == 7.5 and
                   struct.unpack('<f?I', typed[3]['payload']) == (2.5, False, 100),
                   'The typed values did not reach the device as typed')
            # The third, after the reconnect, was built by path (BA-1): a read
            # of Power and of Config, as the device holds them now.
            demand([(row['operation'], row['endpoint']) for row in by_path] == [(4, 2), (4, 65536)] and
                   all(row['dispatch'] == row['endpointStatus'] == 0 for row in by_path) and
                   struct.unpack('<f', by_path[0]['payload'])[0] == 1150 and
                   struct.unpack('<f?I', by_path[1]['payload']) == (2.5, True, 100),
                   'The Batch added by path read something else')
            demand([(row['operation'], row['endpoint']) for row in first] == [(1, 65536), (2, 196609), (4, 2), (3, 196608)],
                   'First Batch order or endpoint changed')
            demand(all(row['dispatch'] == row['endpointStatus'] == 0 for row in first),
                   'First Batch contains an endpoint error')
            demand(first[0]['payload'] == first[1]['payload'] == b'' and
                   struct.unpack('<f', first[2]['payload'])[0] == 0 and
                   struct.unpack('<f', first[3]['payload'])[0] == 6, 'Read/Service result bytes differ from actual ordered execution')
            demand([(row['operation'], row['endpoint']) for row in second] ==
                   [(1, 65536), (2, 196609), (3, 196608), (4, 2), (4, 65536)], 'Second Batch order changed')
            demand(all(row['dispatch'] == 0 for row in second) and
                   [bool(row['endpointStatus']) for row in second] == [False, False, True, False, False],
                   'Endpoint refusals must be independent from following successful steps')
            demand(second[0]['payload'] == second[1]['payload'] == second[2]['payload'] == b'' and
                   struct.unpack('<f', second[3]['payload'])[0] == 1150 and
                   struct.unpack('<f?I', second[4]['payload']) == (2.5, True, 100),
                   'The in-range Write did not hold Config, or following operations were skipped')
            singles = [record for record in trace if record['operation'] == 4]
            # Three the check asks for, and the one Details makes by itself of
            # its picked Config when the device is back (telemetry-ux DE-5).
            demand(len(singles) == 4 and all(record['endpoint'] == 65536 for record in singles),
                   'Only reads of Config may supplement Batch')
            sessions = sorted({record['session'] for record in trace})
            demand(len(sessions) == 2 and sessions[1] > sessions[0] and
                   all(record['session'] == sessions[0] for record in batches[:3]) and
                   all(record['session'] == sessions[1] for record in batches[3:]),
                   'Reconnect replayed Batch or reused admission')
            result.update(portions=[len(first), len(second), len(by_path), len(typed)],
                          transfers=[len(rows) for rows in decoded[6:]], sessions=sessions,
                          endpointStatuses=[[row['endpointStatus'] for row in values]
                                            for values in (first, second, by_path, typed)])
        else:
            demand(not trace and all(native[key] == 0 for key in ('writes', 'commands', 'services')),
                   'Unsupported Batch must not fall back to ordinary operations')
        result.update(passed=True, clientChecks=int(reports[0][1]), qmlWarnings=0, native=native, trace=trace)
    except Exception as error:
        result['error'] = f'{type(error).__name__}: {error}'
    finally:
        cleanup_errors = []
        for capture in captures:
            try:
                capture.stop_owned()
                capture.refresh()
            except Exception as error:
                cleanup_errors.append(f'{capture.name}: {type(error).__name__}: {error}')
        if cleanup_errors:
            result.update(passed=False, cleanupErrors=cleanup_errors)
        result['seconds'] = time.monotonic() - started
        (output/'summary.json').write_text(json.dumps(result, indent=2)+'\n', encoding='utf-8')
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--emulator', type=Path, required=True)
    parser.add_argument('--client', type=Path, required=True)
    parser.add_argument('--output-dir', type=Path, required=True)
    args = parser.parse_args()
    output = args.output_dir.expanduser().resolve()
    workspace = Path(__file__).resolve().parents[2]
    demand(not output.exists() and not args.output_dir.is_symlink() and workspace not in output.parents,
           'Output must be fresh and outside source workspace')
    binaries = [path.expanduser().resolve() for path in (args.emulator, args.client)]
    demand(all(path.is_file() for path in binaries), 'Both built programs are required')
    output.mkdir(parents=True)
    results = []
    for mode in ('mixed', 'read-many-only'):
        results.append(journey(*binaries, output/mode, mode))
        if not results[-1]['passed']:
            break
    summary = dict(schema='telemetry-batch-pair-v1', passed=len(results) == 2 and all(row['passed'] for row in results),
                   hardware=False, tests=results,
                   binaries=[dict(path=str(path), sha256=digest(path)) for path in binaries],
                   runnerSha256=digest(Path(__file__)),
                   supportHelperSha256=digest(Path(__file__).with_name('check_process_lifecycle.py')),
                   files=[dict(path=path.relative_to(output).as_posix(),sha256=digest(path))
                          for path in sorted(output.rglob('*')) if path.is_file()])
    (output/'summary.json').write_text(json.dumps(summary, indent=2)+'\n', encoding='utf-8')
    print(json.dumps(dict(passed=summary['passed'],modes=[dict(mode=row['mode'],passed=row['passed'],
                     checks=row.get('clientChecks'),error=row.get('error')) for row in results])))
    return 0 if summary['passed'] else 1


if __name__ == '__main__':
    sys.exit(main())
