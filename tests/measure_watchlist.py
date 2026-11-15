"""Measure the Watchlist at 32 to 8192 values (WL-6, WL-7).

For every combination of values (32, 256, 1024, 4096, 8192), kind (scalars only, or mixed:
whole structs and arrays first) and interval (1000 ms, 250 ms, continuous),
starts the standalone device with its --watch-load profile and runs the
client's --watch-measure against it: a 3 s warm-up, then the measured run.
Each run's JSON line is kept, and a Markdown table of the results is written
beside them. Not part of run_all: it takes minutes. Nothing touches hardware;
the device is the windowless demo device on 127.0.0.1.
SPDX-License-Identifier: MIT
"""
import argparse
import json
from pathlib import Path
import platform
import sys
import time
from check_process_lifecycle import Capture, demand, digest, qt_test_environment


def device_ready(peer, started):
    while time.monotonic() - started < 10:
        peer.refresh()
        ready = [r for r in peer.records if r.get('ready')]
        if ready:
            return ready[0]['port']
        demand(peer.process.poll() is None, 'Device ended before readiness')
        time.sleep(0.01)
    raise AssertionError('No device readiness within ten seconds')


def one(emulator, client, folder, environment, rows, mixed, interval, seconds, scroll=False, cache_buffer=None):
    started = time.monotonic()
    captures = []
    try:
        peer = Capture('device', [str(emulator), '--watch-load', '--port', '0',
                                  '--quit-after', str((seconds + 15) * 1000)], folder, environment)
        captures.append(peer)
        port = device_ready(peer, started)
        arguments = [str(client), '--watch-measure', '--host', '127.0.0.1', '--port', str(port),
                     '--rows', str(rows), '--interval', str(interval), '--seconds', str(seconds)]
        if mixed:
            arguments.append('--mixed')
        if scroll:
            arguments.append('--scroll')
        if cache_buffer is not None:
            arguments += ['--cache-buffer', str(cache_buffer)]
        actual = Capture('client', arguments, folder, environment)
        captures.append(actual)
        while actual.process.poll() is None and time.monotonic() - started < seconds + 30:
            peer.refresh(); actual.refresh()
            time.sleep(0.05)
        actual.refresh()
        lines = [json.loads(line) for line in actual.lines if line.startswith('{"measure"')]
        demand(len(lines) == 1, f'No measurement for {rows} {"mixed" if mixed else "scalars"} at {interval} ms')
        result = lines[0]['measure']
        result['clientExit'] = actual.process.poll()
        return result
    finally:
        for capture in captures:
            capture.stop_owned(); capture.refresh()


def table(results):
    head = ('| Values | Kind | Interval | Cycle (median) | Period achieved | Behind | Exchanges a cycle '
            '| Cycles/s | Client processor | GUI lag p95 / max | Frames/s |')
    rule = '|' + '---|' * 11
    rows = [head, rule]
    for r in results:
        if 'error' in r:
            rows.append(f"| {r['rows']} | {'mixed' if r['mixed'] else 'scalars'} | {r['intervalMs']} ms | "
                        f"error: {r['error']} |  |  |  |  |  |  |  |")
            continue
        exchanges = []
        for key, word in (('readMany', 'ReadMany'), ('batch', 'Batch'), ('fieldRead', 'FieldRead')):
            if r.get(key):
                exchanges.append(f"{r[key]} {word}")
        interval = 'continuous' if r['intervalMs'] == 0 else f"{r['intervalMs']} ms"
        kind = ('mixed' if r['mixed'] else 'scalars') + (f", {r['scrollPasses']} scroll passes" if 'scrollPasses' in r else '')
        kind += f", cacheBuffer {r['cacheBufferPx']}" if r.get('cacheBufferPx', -1) >= 0 else ''
        rows.append(
            f"| {r['rows']} | {kind} | {interval} | {r['medianCycleMs']:.0f} ms | "
            f"{r['achievedPeriodMs']:.0f} ms | {'yes' if r['behind'] else 'no'} | {', '.join(exchanges)} | "
            f"{r['cyclesPerSecond']:.2f} | {100 * r['clientProcessorShare']:.1f} % | "
            f"{r['guiLagP95Ms']:.0f} / {r['guiLagMaxMs']:.0f} ms | {r['frames'] * 1000 / r['wallMs']:.1f} |")
    return '\n'.join(rows) + '\n'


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
    sizes = [32] if args.quick else args.rows or [32, 256, 1024, 4096, 8192]
    intervals = [1000] if args.quick else [1000, 250, 0]
    seconds = 3 if args.quick else args.seconds
    results = []
    for rows in sizes:
        for mixed in (False, True):
            for interval in intervals:
                # Repeats and cache buffers alternate, so a busy moment on the
                # host falls on both sides of a comparison.
                for repeat in range(args.repeat):
                    for buffer in args.cache_buffer or [None]:
                        folder = output/(f"{rows}-{'mixed' if mixed else 'scalars'}-{interval}" +
                                         (f"-buffer{buffer}" if buffer is not None else '') +
                                         (f"-{repeat + 1}" if args.repeat > 1 else ''))
                        folder.mkdir()
                        try:
                            results.append(one(emulator, client, folder, environment, rows, mixed, interval, seconds,
                                               args.scroll, buffer))
                        except Exception as error:
                            results.append(dict(rows=rows, mixed=mixed, intervalMs=interval,
                                                error=f'{type(error).__name__}: {error}'))
                        print(json.dumps(results[-1]), flush=True)
    summary = dict(schema='telemetry-watchlist-measure-v1', hardware=False, seconds=seconds, scroll=args.scroll,
                   host=dict(system=platform.system(), release=platform.release(), machine=platform.machine(),
                             processor=platform.processor()),
                   binaries=[dict(path=p.name, sha256=digest(p)) for p in (emulator, client)],
                   runnerSha256=digest(Path(__file__)), results=results)
    (output/'results.json').write_text(json.dumps(summary, indent=2) + '\n', encoding='utf-8')
    (output/'results.md').write_text(table(results), encoding='utf-8')
    print(table(results))
    return 0 if all('error' not in r for r in results) else 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--emulator', type=Path, required=True)
    parser.add_argument('--client', type=Path, required=True)
    parser.add_argument('--output-dir', type=Path, required=True)
    parser.add_argument('--seconds', type=int, default=20, help='Measured seconds a run, after a 3 s warm-up')
    parser.add_argument('--quick', action='store_true', help='One size and interval, 3 s: a smoke run')
    parser.add_argument('--rows', type=int, action='append', choices=(32, 256, 1024),
                        help='Only this many values; repeat for several (default: 32, 256 and 1024)')
    parser.add_argument('--scroll', action='store_true',
                        help='Scroll the Watchlist through its rows and back during every measured run')
    parser.add_argument('--cache-buffer', type=int, action='append',
                        help="The Watchlist's cacheBuffer in px instead of its own; repeat to alternate several")
    parser.add_argument('--repeat', type=int, default=1, help='Runs of each combination (default 1)')
    args = parser.parse_args()
    try:
        return run(args)
    except (OSError, AssertionError) as error:
        parser.error(str(error))


if __name__ == '__main__':
    sys.exit(main())
