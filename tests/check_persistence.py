"""Run actual emulator processes and TEQ1 requests against an opt-in host store.

All files/logs are created under a new caller-provided external directory.
This verifies host restart behavior, not MCU Flash or power-loss safety. MIT.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import time

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--emulator', type=Path, required=True)
parser.add_argument('--output-dir', type=Path, required=True)
parser.add_argument('--baseline', type=Path, help='Optional earlier emulator to compare unchanged default Descriptors')
args = parser.parse_args()
exe = args.emulator.resolve()
output = args.output_dir.resolve()
workspace = Path(__file__).resolve().parents[2]
if (not exe.is_file() or (args.baseline and not args.baseline.resolve().is_file()) or
    output.exists() or output.is_symlink() or output == workspace or workspace in output.parents):
    parser.error('Supply an existing executable and a new directory outside the source workspace')
output.mkdir(parents=True)
store_dir = output / 'store'
store_dir.mkdir()
config = store_dir / 'config.json'
env = os.environ.copy()
env['QT_QPA_PLATFORM'] = 'offscreen'
checks = []
processes = []

def check(value, message):
    if not value:
        raise AssertionError(message)
    checks.append(message)

def start(name, path=config, legacy=True, executable=exe, lifetime_ms=1800):
    out = (output / f'{name}.out').open('w', encoding='utf-8')
    err = (output / f'{name}.err').open('w', encoding='utf-8')
    command = [str(executable), '--pause', '--port', '0', '--quit-after', str(lifetime_ms)]
    if legacy:
        command.append('--legacy-profile')
    elif executable == exe:
        # The Basic model, which a configuration file needs; a baseline
        # build from before the models serves it without being told.
        command.extend(['--profile', 'basic'])
    if path is not None:
        command.extend(['--config-file', str(path)])
    process = subprocess.Popen(command,
                               stdout=out, stderr=err, env=env,
                               creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
    processes.append((process, out, err))
    deadline = time.monotonic() + 8
    while time.monotonic() < deadline:
        lines = (output / f'{name}.out').read_text(encoding='utf-8').splitlines()
        for line in lines:
            if line.startswith('{'):
                record = json.loads(line)
                if record.get('ready'):
                    return process, record['port']
        if process.poll() is not None:
            break
        time.sleep(.01)
    raise RuntimeError(f'{name} failed to start: {(output / f"{name}.err").read_text(encoding="utf-8")}')

def done(process, name, writes, commands):
    check(process.wait(timeout=8) == 0, 'Emulator stopped normally')
    records = [json.loads(line) for line in (output/f'{name}.out').read_text(encoding='utf-8').splitlines()
               if line.startswith('{')]
    summaries = [value for value in records if value.get('summary')]
    check(len(summaries) == 1 and summaries[0]['writes'] == writes and
          summaries[0]['commands'] == commands and summaries[0]['services'] == 0,
          f'{name}: only explicitly requested mutations ran')

def exact(peer, size):
    result = b''
    while len(result) < size:
        chunk = peer.recv(size-len(result))
        if not chunk:
            raise EOFError('Short reply')
        result += chunk
    return result

def call(peer, operation, rid, endpoint, payload=b'', expected=0):
    request = struct.pack('<4sBBBBIIIIIB3x', b'TEQ1', 1, 0, operation, 0,
                          71, rid, endpoint, len(payload), expected, 0) + payload
    peer.sendall(request)
    header = struct.unpack('<4sBBBBIIIIIB3x', exact(peer, 32))
    check(header[:8] == (b'TEQ1', 1, 1, operation, 0, 71, rid, endpoint),
          f'Correlated response {rid}')
    body = exact(peer, header[8])
    return header[10], body

def connection(port):
    peer = socket.create_connection(('127.0.0.1', port), timeout=3)
    peer.settimeout(3)
    return peer

def descriptor(peer):
    peer.sendall(struct.pack('<BIQ', 3, 0, 0))
    header = exact(peer, 12)
    count = struct.unpack_from('<H', header, 10)[0]
    check(header[0] == 0 and header[9] == 1 and count > 0, 'Descriptor was discovered')
    return exact(peer, count)

def read(peer, rid):
    status, body = call(peer, 4, rid, 65536, expected=9)
    check(status == 0 and len(body) == 9, 'Configuration read succeeded')
    return struct.unpack('<f?I', body)

def write(peer, rid, gain):
    status, body = call(peer, 1, rid, 65536, struct.pack('<f?I', gain, True, 100))
    check(status == 0 and not body, 'Live-only configuration write applied')

try:
    p, port = start('default-profile', path=None)
    with connection(port) as peer:
        default_legacy = descriptor(peer)
        check(b'CommitConfiguration' not in default_legacy, 'No persistent endpoint without opt-in')
    done(p, 'default-profile', 0, 0)
    if args.baseline:
        p, port = start('baseline-legacy', path=None, executable=args.baseline.resolve())
        with connection(port) as peer:
            check(descriptor(peer) == default_legacy, 'Opt-out legacy Descriptor exactly matches baseline')
        done(p, 'baseline-legacy', 0, 0)
        p, port = start('baseline-extended', path=None, legacy=False, executable=args.baseline.resolve())
        with connection(port) as peer:
            baseline_extended = descriptor(peer)
        done(p, 'baseline-extended', 0, 0)
        p, port = start('default-extended', path=None, legacy=False)
        with connection(port) as peer:
            check(descriptor(peer) == baseline_extended, 'Opt-out extended Descriptor exactly matches baseline')
        done(p, 'default-extended', 0, 0)
    p, port = start('unsaved')
    with connection(port) as peer:
        check(b'CommitConfiguration' in descriptor(peer), 'Opt-in Descriptor advertises CommitConfiguration')
        check(read(peer, 1) == (1.0, True, 100), 'Missing file starts with defaults')
        write(peer, 2, 3.5)
        check(read(peer, 3)[0] == 3.5 and not config.exists(), 'Write changes RAM only')
    done(p, 'unsaved', 1, 0)
    p, port = start('committed')
    with connection(port) as peer:
        check(read(peer, 1)[0] == 1.0, 'Unsaved value does not survive process restart')
        write(peer, 2, 2.5)
        status, body = call(peer, 2, 3, 2)
        check(status == 0 and not body, 'Explicit CommitConfiguration executed')
        check(config.is_file(), 'Commit created the configured file')
    done(p, 'committed', 1, 1)
    committed = config.read_bytes()
    p, port = start('restart')
    with connection(port) as peer:
        check(read(peer, 1)[0] == 2.5, 'Committed configuration survived process restart')
        write(peer, 2, 4.5)
        # Make target inaccessible without relying on platform permission bits.
        parked = output / 'store-parked'
        store_dir.rename(parked)
        store_dir.write_text('not a directory', encoding='utf-8')
        status, body = call(peer, 2, 3, 2)
        check(status == 7 and not body, 'Failed commit returns CommandResult::Failed')
        store_dir.unlink()
        parked.rename(store_dir)
        check(config.read_bytes() == committed, 'Failed commit preserved prior file bytes')
        check(read(peer, 4)[0] == 4.5, 'Failed commit does not roll back live configuration')
    done(p, 'restart', 1, 1)
    p, port = start('after-failed-save')
    with connection(port) as peer:
        check(read(peer, 1)[0] == 2.5, 'Restart loads last successful commit after failure')
    done(p, 'after-failed-save', 0, 0)
    # Reset returns to the stored configuration, not factory defaults, so
    # Reset followed by Commit cannot replace the file with defaults.
    p, port = start('reset-stored')
    with connection(port) as peer:
        write(peer, 1, 7.5)
        status, body = call(peer, 2, 2, 0)
        check(status == 0 and not body, 'Reset executed')
        check(read(peer, 3)[0] == 2.5, 'Reset restores the stored configuration')
        status, body = call(peer, 2, 4, 2)
        check(status == 0 and not body, 'Commit after Reset executed')
    done(p, 'reset-stored', 1, 2)
    check(json.loads(config.read_text(encoding='utf-8'))['gainBits'] ==
          struct.unpack('<I', struct.pack('<f', 2.5))[0], 'Reset then Commit keeps the stored value')
    p, port = start('extended-profile', legacy=False)
    with connection(port) as peer:
        check(b'CommitConfiguration' in descriptor(peer), 'Extended profile advertises CommitConfiguration')
        # The current TRM1/TBM1 profile requires its Resource session handshake.
        peer.sendall(struct.pack('<BIQBH', 4, 1, 0, 1, 4) + struct.pack('<I', 71))
        check(struct.unpack('<BQIB', exact(peer, 14)) == (0, 4, 4, 1),
              'Extended profile bound the requested session')
        check(read(peer, 1)[0] == 2.5, 'Extended profile reads the committed value')
        # The extended profile is a group tree: control is its fourth group,
        # so control/CommitConfiguration is 0x30002; device/Config stays 0x10000.
        status, body = call(peer, 2, 2, 0x30002)
        check(status == 0 and not body, 'Extended profile supports explicit commit')
    done(p, 'extended-profile', 0, 1)
    p, port = start('lost-reply', lifetime_ms=6000)
    with connection(port) as peer:
        write(peer, 1, 6.25)
        # Send exactly one Command but intentionally do not consume its reply.
        peer.sendall(struct.pack('<4sBBBBIIIIIB3x', b'TEQ1', 1, 0, 2, 0,
                                 71, 2, 2, 0, 0, 0))
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline and config.read_bytes() == committed:
            time.sleep(.01)
        check(config.read_bytes() != committed, 'Command may have executed without the reply being consumed')
    done(p, 'lost-reply', 1, 1)
    p, port = start('after-lost-reply')
    with connection(port) as peer:
        check(read(peer, 1)[0] == 6.25, 'Explicit read determines state after an unconsumed reply')
    done(p, 'after-lost-reply', 0, 0)

    # Version 1 remains readable for files written by earlier builds.
    config.write_text('{"version":1,"gain":2.75,"enabled":true,"samplePeriodMs":100}', encoding='utf-8')
    p, port = start('version-one')
    with connection(port) as peer:
        check(read(peer, 1)[0] == 2.75, 'Version 1 configuration remains readable')
    done(p, 'version-one', 0, 0)

    # Include negative zero and the smallest positive subnormal. Comparing the
    # wire bits detects losses that floating-point equality would hide.
    for bits in (0x80000000, 0x00000001, 0x3f9e0652, 0x41200000):
        name = f'f32-{bits:08x}'
        gain = struct.unpack('<f', struct.pack('<I', bits))[0]
        p, port = start(name + '-commit')
        with connection(port) as peer:
            write(peer, 1, gain)
            check(struct.pack('<f', read(peer, 2)[0]) == struct.pack('<I', bits),
                  f'{name}: live F32 bits preserved')
            status, body = call(peer, 2, 3, 2)
            check(status == 0 and not body, f'{name}: explicit commit succeeded')
        done(p, name + '-commit', 1, 1)
        saved = json.loads(config.read_text(encoding='utf-8'))
        check(saved['version'] == 2 and saved['gainBits'] == bits,
              f'{name}: version 2 stores exact F32 bits')
        p, port = start(name + '-restart')
        with connection(port) as peer:
            check(struct.pack('<f', read(peer, 1)[0]) == struct.pack('<I', bits),
                  f'{name}: restart preserves exact F32 bits')
        done(p, name + '-restart', 0, 0)

    config.write_bytes(b'{broken')
    out = (output / 'corrupt.out').open('w', encoding='utf-8')
    err = (output / 'corrupt.err').open('w', encoding='utf-8')
    p = subprocess.Popen([str(exe), '--legacy-profile', '--port', '0', '--config-file', str(config)],
                         stdout=out, stderr=err, env=env,
                         creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
    processes.append((p, out, err))
    check(p.wait(timeout=8) != 0, 'Corrupt configuration rejects startup')
    out.flush(); err.flush()
    check('Configuration load failed' in (output/'corrupt.err').read_text(encoding='utf-8'),
          'Corrupt configuration reports the load error')
    check(config.read_bytes() == b'{broken', 'Invalid input is not overwritten')
    for name, data in [('bad-version', b'{"version":3,"gain":1,"enabled":true,"samplePeriodMs":100}'),
                       ('bad-value', b'{"version":1,"gain":11,"enabled":true,"samplePeriodMs":100}'),
                       ('bad-bits-nan', b'{"version":2,"gainBits":2143289344,"enabled":true,"samplePeriodMs":100}'),
                       ('bad-bits-negative', b'{"version":2,"gainBits":3212836864,"enabled":true,"samplePeriodMs":100}'),
                       ('bad-bits-overflow', b'{"version":2,"gainBits":4294967296,"enabled":true,"samplePeriodMs":100}'),
                       ('bad-bits-fraction', b'{"version":2,"gainBits":1.5,"enabled":true,"samplePeriodMs":100}')]:
        config.write_bytes(data)
        out = (output/f'{name}.out').open('w', encoding='utf-8')
        err = (output/f'{name}.err').open('w', encoding='utf-8')
        p = subprocess.Popen([str(exe), '--profile', 'basic', '--port', '0', '--config-file', str(config)],
                             stdout=out, stderr=err, env=env,
                             creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
        processes.append((p, out, err))
        check(p.wait(timeout=8) != 0, f'{name} rejects startup')
        check(config.read_bytes() == data, f'{name} input is not overwritten')
    # A store path whose directory does not exist is refused at startup.
    missing = output / 'no-such-directory' / 'config.json'
    out = (output/'missing-directory.out').open('w', encoding='utf-8')
    err = (output/'missing-directory.err').open('w', encoding='utf-8')
    p = subprocess.Popen([str(exe), '--profile', 'basic', '--port', '0', '--config-file', str(missing)],
                         stdout=out, stderr=err, env=env,
                         creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
    processes.append((p, out, err))
    check(p.wait(timeout=8) != 0, 'A missing store directory rejects startup')
    out.flush(); err.flush()
    check('does not exist' in (output/'missing-directory.err').read_text(encoding='utf-8'),
          'A missing store directory is reported')
    check(not missing.parent.exists(), 'No directory is created for the store')
    result = {'passed': True, 'checks': len(checks), 'events': checks,
              'executable_sha256': hashlib.sha256(exe.read_bytes()).hexdigest(),
              'scope': 'Opt-in host file and TCP process restart; not MCU Flash qualification'}
except Exception as error:
    result = {'passed': False, 'checks': len(checks), 'events': checks,
              'error': f'{type(error).__name__}: {error}'}
finally:
    for process, out, err in processes:
        if process.poll() is None:
            process.terminate()
            try: process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill(); process.wait(timeout=5)
        out.close(); err.close()
    (output/'summary.json').write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print(json.dumps({k: v for k, v in result.items() if k != 'events'}))
sys.exit(0 if result['passed'] else 1)
