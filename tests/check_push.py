"""Device-pushed values from the emulated device over a localhost socket.

The emulator serves /telemetry/subscribe.bin (SDK doc/DevicePushedValues.md):
its capability is read, an Every subscription written, its pushes taken
between FieldRead replies, a Changed subscription's heartbeat seen, a struct
Field refused, and the stop ends them. Wire fixtures follow the SDK's
SubscribeWire.hpp, EncodedWire.hpp and resource/protocol/Wire.hpp; an
independent test helper, never production protocol code.
SPDX-License-Identifier: MIT
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import select
import socket
import struct
import subprocess
import sys
import time
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'third-party/telemetry-ux/tests/support'))
import own_names

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--emulator', type=Path, required=True,
                    help='Built emulator executable; compatible Qt runtime must be available')
parser.add_argument('--output-dir', type=Path, required=True,
                    help='Fresh external directory for logs and summary; existing paths refused')
parser.add_argument('--no-read-many', action='store_true',
                    help='Serve the Basic model without ReadMany: no session file, the session bound by the '
                         'first TEQ1 request')
args = parser.parse_args()
EXE = args.emulator.expanduser().resolve()
HERE = args.output_dir.expanduser().resolve()
workspace = Path(__file__).resolve().parents[2]
if not EXE.is_file():
    parser.error(f'Emulator executable not found: {EXE}')
if HERE == workspace or workspace in HERE.parents:
    parser.error('Output must be outside the source workspace')
if HERE.exists() or HERE.is_symlink():
    parser.error('Output directory must be fresh; existing paths are never overwritten')
HERE.mkdir(parents=True)
env = os.environ.copy()
env['QT_QPA_PLATFORM'] = 'offscreen'
events = []
checks = 0
SESSION = 71
TSB1 = 0x31425354
PUSH_FIELDS = 256
PUSH_BYTES = 32 + 2 + PUSH_FIELDS * 16


def check(condition, message):
    global checks
    checks += 1
    if not condition:
        raise AssertionError(message)
    events.append(message)


def exact(peer, count):
    result = b''
    while len(result) < count:
        chunk = peer.recv(count - len(result))
        if not chunk:
            raise AssertionError(f'EOF after {len(result)} of {count} bytes')
        result += chunk
    return result


def request(op, rid, endpoint=0, payload=b'', expected=0):
    return struct.pack('<4sBBBBIIIIIB3x', b'TEQ1', 1, 0, op, 0,
                       SESSION, rid, endpoint, len(payload), expected, 0) + payload


def teq1(peer, first=b''):
    """One TEQ1 frame: (flags, requestId or sequence, payload)."""
    header = first + exact(peer, 32 - len(first))
    magic, version, flags, op, dispatch, session, rid, endpoint, size, expected, status = \
        struct.unpack('<4sBBBBIIIIIB3x', header)
    check(magic == b'TEQ1' and version == 1 and session == SESSION, 'a TEQ1 frame of the session')
    return flags, op, rid, exact(peer, size)


def push_items(body):
    """A push body's records: [(id, status, value bytes)]."""
    count = struct.unpack_from('<H', body, 0)[0]
    items, at = [], 2
    for _ in range(count):
        ident, status, zero, length = struct.unpack_from('<IBBH', body, at)
        at += 8
        items.append((ident, status, body[at:at + length]))
        at += length
    check(at == len(body), 'a push body holds exactly its records')
    return items


def resource_write(peer, index, payload):
    """One final Resource WRITE at cursor 0; its reply's status. Pushes that
    come first on the stream are counted and passed over."""
    peer.sendall(struct.pack('<BIQBH', 4, index, 0, 1, len(payload)) + payload)
    while True:
        first = exact(peer, 1)
        if first == b'T':
            flags, op, rid, body = teq1(peer, first)
            check(flags == 2 and op == 8, 'only a push may come before a Resource reply')
            continue
        status, _next, written, complete = struct.unpack('<BQIB', first + exact(peer, 13))
        return status


def subscription(mode, period, heartbeat, lease, ids):
    return struct.pack('<IHBBIIIHH', TSB1, 1, mode, 0, period, heartbeat, lease, len(ids), 0) + \
        b''.join(struct.pack('<I', i) for i in ids)


def frames_for(peer, seconds):
    """Every frame that arrives within seconds: [(flags, op, rid, payload)]."""
    found, deadline = [], time.monotonic() + seconds
    while True:
        remaining = deadline - time.monotonic()
        if remaining <= 0 or not select.select([peer], [], [], remaining)[0]:
            return found
        found.append(teq1(peer))


stdout_path = HERE / 'emulator.stdout.log'
stderr_path = HERE / 'emulator.stderr.log'
started = time.monotonic()
process = None
peer = None
result = None
try:
    with stdout_path.open('x', encoding='utf-8') as out, stderr_path.open('x', encoding='utf-8') as err:
        profile = ['--profile', 'basic'] + (['--no-read-many'] if args.no_read_many else [])
        process = subprocess.Popen([str(EXE), *profile, '--port', '0', '--quit-after', '8000'],
                                   stdout=out, stderr=err, env=env,
                                   creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
        port = None
        while time.monotonic() - started < 8:
            for line in stdout_path.read_text(encoding='utf-8').splitlines():
                if line.startswith('{') and json.loads(line).get('ready'):
                    port = json.loads(line)['port']
            if port or process.poll() is not None:
                break
            time.sleep(0.01)
        check(port is not None, 'Emulator ready on ephemeral localhost port')
        peer = socket.create_connection(('127.0.0.1', port), timeout=3)
        peer.settimeout(3)
        peer.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)

        # The file list, page by page: subscribe.bin among the SDK's files.
        paths, cursor = [], 0
        while True:
            peer.sendall(struct.pack('<BQ', 1, cursor))
            header = exact(peer, 12)
            status, cursor, eof, size = struct.unpack('<BQBH', header)
            body, at = exact(peer, size), 0
            while at < len(body):
                length = struct.unpack_from('<H', body, at)[0]
                paths.append(body[at + 2:at + 2 + length].decode())
                at += 2 + length
            if eof:
                break
        check('/telemetry/subscribe.bin' in paths, 'The device lists /telemetry/subscribe.bin')
        index = paths.index('/telemetry/subscribe.bin')
        identity = paths.index('/telemetry/identity.bin')
        check(index < identity, 'subscribe.bin is among the SDK files, before the identity and the device\'s own')

        # The session: the profile's file binds it; without one, the first request.
        if args.no_read_many:
            peer.sendall(request(4, 1, 0, expected=4))
            flags, _op, rid, value = teq1(peer)
            check(flags == 1 and rid == 1 and struct.unpack('<f', value)[0] == 230.0,
                  'The first FieldRead binds the session')
        else:
            session_index = paths.index('/telemetry/session.bin')
            check(resource_write(peer, session_index, struct.pack('<I', SESSION)) == 0,
                  'session.bin binds the session')

        # The capability.
        peer.sendall(struct.pack('<BIQ', 3, index, 0))
        header = exact(peer, 12)
        status, _next, eof, size = struct.unpack('<BQBH', header)
        capability = exact(peer, size)
        check(status == 0 and eof == 1 and size == 24, 'subscribe.bin reads as a 24-byte capability')
        magic, version, max_items, min_period, min_lease, max_lease, push_bytes, modes, zero = \
            struct.unpack('<IHHIIIHBB', capability)
        check(magic == TSB1 and version == 1 and max_items == PUSH_FIELDS and push_bytes == PUSH_BYTES and
              modes == 3 and min_period == 10 and min_lease <= 2000 <= max_lease,
              'The capability: 256 Fields, room for all of them, Every and Changed')

        # Every, written before any read on a profile device (its session is bound).
        check(resource_write(peer, index, subscription(1, 20, 0, 2000, [0, 1])) == 0,
              'An Every subscription of two Fields is taken')
        pushes = [frame for frame in frames_for(peer, 0.4) if frame[0] == 2]
        check(len(pushes) >= 5, 'Pushes arrive every period')
        sequences = [frame[2] for frame in pushes]
        check(all(b > a for a, b in zip(sequences, sequences[1:])), 'The push sequence only grows')
        values = [push_items(frame[3]) for frame in pushes]
        check(all([item[0] for item in items] == [0, 1] for items in values),
              'Every push carries both Fields in subscription order')
        check(struct.unpack('<f', values[-1][0][2])[0] == 230.0 and struct.unpack('<f', values[-1][1][2])[0] == 2.0,
              'The pushed values are the device\'s')

        # Requests share the stream: each reply comes with its own id among the pushes.
        rid = 10
        for _ in range(5):
            rid += 1
            peer.sendall(request(4, rid, 0, expected=4))
            while True:
                flags, _op, got, payload = teq1(peer)
                if flags == 2:
                    continue
                check(flags == 1 and got == rid and struct.unpack('<f', payload)[0] == 230.0,
                      f'FieldRead {rid} answered between pushes')
                break

        # Changed: everything first, then heartbeats while nothing changes.
        check(resource_write(peer, index, subscription(2, 20, 200, 2000, [0, 1])) == 0,
              'A Changed subscription replaces it')
        changed = [push_items(frame[3]) for frame in frames_for(peer, 0.7) if frame[0] == 2]
        full = [items for items in changed if len(items) == 2]
        beats = [items for items in changed if not items]
        check(len(full) >= 1 and len(beats) >= 2, 'Changed sends everything once, then a heartbeat each 200 ms')

        # A struct Field cannot be pushed: the write is refused.
        check(resource_write(peer, index, subscription(1, 20, 0, 2000, [65536])) != 0,
              'A struct Field is refused')
        # The stop: mode 0 ends it; nothing is pushed after its reply.
        check(resource_write(peer, index, subscription(0, 0, 0, 0, [])) == 0, 'Mode 0 is taken')
        check(not [frame for frame in frames_for(peer, 0.4) if frame[0] == 2], 'No push after the stop')
        peer.close()
        peer = None
        process.wait(timeout=15)
    check(process.returncode == 0, 'Emulator exits gracefully')
    records = [json.loads(line) for line in stdout_path.read_text(encoding='utf-8').splitlines() if line.startswith('{')]
    final = next(item for item in records if item.get('summary'))
    check(final['pushes'] >= len(pushes) + len(changed), 'The emulator counted its pushes')
    result = {'passed': True, 'native': final}
except Exception as error:
    result = {'passed': False, 'error': f'{type(error).__name__}: {error}'}
finally:
    if peer is not None:
        peer.close()
    if process is not None and process.poll() is None:
        process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=5)
    if result is not None:
        result.update(checks=checks, events=events, emulator=str(EXE),
                      emulator_sha256=hashlib.sha256(EXE.read_bytes()).hexdigest(),
                      runner_sha256=hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
                      python=sys.version, platform=platform.platform(),
                      seconds=time.monotonic() - started,
                      scope='Native Qt localhost socket adapter; pushes from subscribe.bin; no hardware')
        (HERE / 'summary.json').write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
        print(json.dumps({key: value for key, value in result.items() if key != 'events'}))
sys.exit(0 if result and result['passed'] else 1)
