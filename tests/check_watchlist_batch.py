"""The Watchlist's struct and array Fields read in one Batch (WL-6).

Runs the client's --watch-batch-test against the standalone device's
--watch-load profile twice: with Batch, and with --read-many-only. The
device's own trace of its replies, decoded here, must show for one read of
the Watchlist one ReadMany of the two scalars, then one Batch of FieldReads of
the five struct and array Fields, then one FieldRead of the 6 KiB array that no
Batch reply can carry; without Batch, six FieldReads instead of the Batch.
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

# Field ids are a group's position over an entry's: (group << 16) | entry.
# The load profile has 128 groups of values (WL-7), then the structs and arrays.
STRUCTS, ARRAYS = 128 << 16, 129 << 16
BATCHED = [STRUCTS + 0, STRUCTS + 1, STRUCTS + 2, ARRAYS + 0, ARRAYS + 1]
BATCHED_BYTES = [64, 64, 64, 256, 256]
BIG = ARRAYS + 8
SCALARS = [0, 1]


def many(frame):
    payload = frame[32:]
    count = struct.unpack_from('<H', payload)[0]
    ids, at = [], 2
    for _ in range(count):
        field, status, reserved, size = struct.unpack_from('<IBBH', payload, at)
        demand(status == 0 and reserved == 0, 'A ReadMany item was refused')
        ids.append(field)
        at += 8 + size
    demand(at == len(payload), 'Trailing ReadMany bytes')
    return ids


def batch(frame):
    """The items of a Batch reply: id, operation, dispatch, endpoint status, length."""
    payload = frame[32:]
    count = struct.unpack_from('<H', payload)[0]
    items, at = [], 2
    for _ in range(count):
        field, operation, dispatch, endpoint, reserved, size, tail = struct.unpack_from('<IBBBBHH', payload, at)
        demand(reserved == 0 and tail == 0, 'Batch item reserved bytes must be zero')
        items.append(dict(id=field, operation=operation, dispatch=dispatch, endpoint=endpoint, bytes=size))
        at += 12 + size
    demand(at == len(payload), 'Trailing Batch bytes')
    return items


def one_run(emulator, client, output, environment, with_batch):
    captures, started = [], time.monotonic()
    name = 'batch' if with_batch else 'read-many-only'
    folder = output/name
    folder.mkdir()
    try:
        command = [str(emulator), '--watch-load', '--port', '0', '--trace-encoded', '--quit-after', '15000']
        if not with_batch:
            command.append('--read-many-only')
        peer = Capture('device', command, folder, environment)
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
        arguments = [str(client), '--watch-batch-test', '--host', '127.0.0.1', '--port', str(port)]
        if not with_batch:
            arguments.append('--expect-no-batch')
        actual = Capture('client', arguments, folder, environment)
        captures.append(actual)
        while actual.process.poll() is None and time.monotonic() - started < 14:
            peer.refresh(); actual.refresh()
            time.sleep(0.01)
        demand(actual.process.poll() == 0, f'{name}: the client check did not pass')
        actual.refresh()
        reports = [re.fullmatch(r'Watchlist Batch passed: ([0-9]+) checks; rows=102; batch=([01])', line)
                   for line in actual.lines]
        reports = [match for match in reports if match]
        demand(len(reports) == 1 and reports[0][2] == ('1' if with_batch else '0'), f'{name}: missing client result')
        demand([line for line in actual.lines if line.startswith('QML warnings:')] == ['QML warnings: 0'],
               f'{name}: QML warnings must remain zero')
        demand(peer.process.wait(timeout=20) == 0, f'{name}: the device must exit normally')
        peer.refresh()
        native = [r for r in peer.records if r.get('summary')]
        demand(len(native) == 1 and all(native[0].get(k) == 0 for k in ('writes', 'commands', 'services')),
               f'{name}: reading the Watchlist must change nothing on the device')
        trace = [r for r in peer.records if r.get('encoded')]
        demand(all(r['operation'] in (4, 5, 6) and r['dispatch'] == 0 for r in trace),
               f'{name}: only successful reads on the wire')
        frames = {r['requestId']: bytes.fromhex(r['replyHex']) for r in trace}
        for r in trace:
            demand(parsed(frames[r['requestId']])['operation'] == r['operation'], 'Trace and reply disagree')
        reads = [(r['operation'], r) for r in trace]
        manys = [many(frames[r['requestId']]) for op, r in reads if op == 5]
        demand(manys == [SCALARS], f'{name}: the two scalars in one ReadMany, got {manys}')
        singles = [r['endpoint'] for op, r in reads if op == 4]
        batches = [batch(frames[r['requestId']]) for op, r in reads if op == 6]
        if with_batch:
            demand(len(batches) == 1, f'{name}: one Batch for the five Fields, got {len(batches)}')
            items = batches[0]
            demand([i['id'] for i in items] == BATCHED and all(i['operation'] == 4 for i in items),
                   f'{name}: the Batch reads the five Fields in row order, got {items}')
            demand([i['bytes'] for i in items] == BATCHED_BYTES and
                   all(i['dispatch'] == 0 and i['endpoint'] == 0 for i in items),
                   f'{name}: every Field of the Batch answered whole')
            demand(singles == [BIG], f'{name}: only the 6 KiB array read on its own, got {singles}')
            order = [op for op, r in reads]
            demand(order == [5, 6, 4], f'{name}: ReadMany, then the Batch, then the large array; got {order}')
        else:
            demand(not batches, f'{name}: no Batch without one advertised')
            demand(singles == BATCHED + [BIG], f'{name}: one FieldRead a Field, in row order, got {singles}')
        return dict(name=name, passed=True, clientChecks=int(reports[0][1]), operations=[op for op, _ in reads],
                    loadReads=native[0].get('loadReads'))
    finally:
        for capture in captures:
            capture.stop_owned(); capture.refresh()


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
    summary = dict(schema='telemetry-watchlist-batch-v1', passed=False, hardware=False, runs=[])
    started = time.monotonic()
    try:
        for with_batch in (True, False):
            summary['runs'].append(one_run(emulator, client, output, environment, with_batch))
        summary['passed'] = True
    except Exception as error:
        summary['error'] = f'{type(error).__name__}: {error}'
    finally:
        summary.update(seconds=time.monotonic()-started,
                       binaries=[dict(path=str(p), sha256=digest(p)) for p in (emulator, client)],
                       runnerSha256=digest(Path(__file__)))
        (output/'summary.json').write_text(json.dumps(summary, indent=2)+'\n', encoding='utf-8')
        print(json.dumps({k: summary.get(k) for k in ('passed', 'runs', 'error')}))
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
