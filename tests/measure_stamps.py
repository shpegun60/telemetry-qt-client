"""How late a Watchlist reading's time stamp is against the device's clock (PL-2 a).

Starts the windowless demo device (rich profile) and runs the client's
--stamp-measure against it for each interval, with the Plot drawing the 16
waves and without it. The device's waves/Ramp is its clock, so a reading
stamped late sits above the ramp's line by its delay. Two stamps are measured:
the reply handled (what every reading is plotted at) and the request sent.
Each run's JSON line is kept, and a Markdown table is written beside them.
Not part of run_all. Nothing touches hardware; the device runs on 127.0.0.1.
SPDX-License-Identifier: MIT
"""
import argparse
import json
import os
from pathlib import Path
import time
from check_process_lifecycle import Capture, demand, digest, qt_test_environment


def device_port(peer, started):
    while time.monotonic() - started < 10:
        peer.refresh()
        ready = [r for r in peer.records if r.get('ready')]
        if ready:
            return ready[0]['port']
        demand(peer.process.poll() is None, 'Device ended before readiness')
        time.sleep(0.01)
    raise AssertionError('No device readiness within ten seconds')


def one(emulator, client, folder, environment, interval, seconds, plot):
    started = time.monotonic()
    captures = []
    try:
        peer = Capture('device', [str(emulator), '--port', '0', '--quit-after', str((seconds + 20) * 1000)],
                       folder, environment)
        captures.append(peer)
        port = device_port(peer, started)
        arguments = [str(client), '--stamp-measure', '--host', '127.0.0.1', '--port', str(port),
                     '--interval', str(interval), '--seconds', str(seconds)]
        if not plot:
            arguments.append('--no-plot')
        actual = Capture('client', arguments, folder, environment)
        captures.append(actual)
        while actual.process.poll() is None and time.monotonic() - started < seconds + 40:
            peer.refresh(); actual.refresh()
            time.sleep(0.05)
        actual.refresh()
        lines = [json.loads(line) for line in actual.lines if line.startswith('{"stamps"')]
        demand(len(lines) == 1, f'No measurement at {interval} ms, plot {plot}')
        result = lines[0]['stamps']
        result['clientExit'] = actual.process.poll()
        return result
    finally:
        for capture in captures:
            capture.stop_owned(); capture.refresh()


def table(results):
    rows = ['| Interval | Plot | Reads/s | Frames/s | Round trip p50 / p95 / max ms | '
            'Reply stamp late p95 / p99 / max ms (>5 ms) | Request stamp late p95 / p99 / max ms (>5 ms) | '
            'Sync p95 / max ms (>5 ms) | GUI lag p99 / max ms (>5 ms) |',
            '|---:|:---:|---:|---:|---:|---:|---:|---:|---:|']
    for r in results:
        if 'error' in r:
            rows.append(f"| {r.get('intervalMs')} | {'yes' if r.get('plot') else 'no'} | {r['error']} | | | | | | |")
            continue
        def late(s):
            return f"{s['p95Ms']:.2f} / {s['p99Ms']:.2f} / {s['maxMs']:.2f} ({s['over5Ms']} of {s['readings']})"
        rows.append(f"| {r['intervalMs']} | {'yes' if r['plot'] else 'no'} | {r['readsPerSecond']:.1f} | "
                    f"{r['framesPerSecond']:.1f} | {r['roundTripMedianMs']:.2f} / {r['roundTripP95Ms']:.2f} / "
                    f"{r['roundTripMaxMs']:.2f} | {late(r['completed'])} | {late(r['started'])} | "
                    f"{r['syncP95Ms']:.2f} / {r['syncMaxMs']:.2f} ({r['syncsOver5Ms']}) | "
                    f"{r['guiLagP99Ms']:.2f} / {r['guiLagMaxMs']:.2f} ({r['guiLagsOver5Ms']}) |")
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
    # The program as people run it: a native window, the platform's graphics
    # and its threaded render loop. --offscreen measures the checks' own
    # setting instead (software, everything on the GUI thread).
    environment = qt_test_environment()
    if not args.offscreen:
        environment = {k: v for k, v in os.environ.items()
                       if k.upper() not in ('QT_QPA_PLATFORM', 'QT_QUICK_BACKEND', 'QSG_RENDER_LOOP', '__COMPAT_LAYER')}
    results = []
    for interval in args.interval or [10, 100]:
        # With and without the Plot in turn, so a busy moment on the host
        # falls on both sides of the comparison.
        for repeat in range(args.repeat):
            for plot in (True, False):
                folder = output/(f"{interval}-{'plot' if plot else 'noplot'}" +
                                 (f"-{repeat + 1}" if args.repeat > 1 else ''))
                folder.mkdir()
                try:
                    results.append(one(emulator, client, folder, environment, interval, args.seconds, plot))
                except Exception as error:
                    results.append(dict(intervalMs=interval, plot=plot, error=f'{type(error).__name__}: {error}'))
                print(json.dumps(results[-1]), flush=True)
    summary = dict(schema='telemetry-stamp-measure-v1', hardware=False, seconds=args.seconds, offscreen=args.offscreen,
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
    parser.add_argument('--seconds', type=int, default=10, help='Measured seconds a run, after a 2 s warm-up')
    parser.add_argument('--interval', type=int, action='append',
                        help='Polling interval in ms; repeat for several (default: 10 and 100)')
    parser.add_argument('--repeat', type=int, default=1, help='Runs of each combination (default 1)')
    parser.add_argument('--offscreen', action='store_true',
                        help="The checks' offscreen software setting instead of a native window")
    args = parser.parse_args()
    try:
        return run(args)
    except (OSError, AssertionError) as error:
        parser.error(str(error))


if __name__ == '__main__':
    raise SystemExit(main())
