"""Bounded localhost socket checks against an independently built Qt emulator.

Wire fixtures follow SDK lib/wire/EncodedWire.hpp and resource/protocol/Wire.hpp;
this is an independent test helper, never production protocol code.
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
                    help='Serve the Basic model without ReadMany (and so without Mixed Batch): no session file, '
                         'the session bound by the first TEQ1 request')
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
# Native Qt runtime discovery is deliberately the caller's responsibility.
env['QT_QPA_PLATFORM'] = 'offscreen'
events = []
checks = 0
expected_writes = 0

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

def frame(op, rid, endpoint=0, payload=b'', expected=0, session=71):
    return struct.pack('<4sBBBBIIIIIB3x', b'TEQ1', 1, 0, op, 0,
                       session, rid, endpoint, len(payload), expected, 0) + payload

def reply(peer, op, rid, endpoint=0, expected=0, session=71, prefix=b''):
    header = prefix + exact(peer, 32 - len(prefix))
    h = struct.unpack('<4sBBBBIIIIIB3x', header)
    check(h[:4] == (b'TEQ1', 1, 1, op), f'correlated reply magic/version/op request {rid}')
    check(h[4:8] == (0, session, rid, endpoint), f'correlated dispatch/session/id/endpoint request {rid}')
    check(h[9:] == (expected, 0) and h[8] == expected,
          f'exact DTO size and endpoint success request {rid}')
    return exact(peer, h[8])

binds = 0

def bind_session(peer):
    """The device selects the TEQ1 session for a new connection with one
    Resource WRITE to its session file (index 1) before any TEQ1 request.
    Without ReadMany there is no session file: the first TEQ1 request binds
    its session, and nothing is written here.
    Returns False only when the listener refused the connection outright."""
    global binds
    if args.no_read_many:
        return True
    peer.sendall(struct.pack('<BIQBH', 4, 1, 0, 1, 4) + struct.pack('<I', 71))
    first = peer.recv(1)
    if not first:
        return False
    check(struct.unpack('<BQIB', first + exact(peer, 13)) == (0, 4, 4, 1),
          'Resource WRITE selects session 71 for this connection')
    binds += 1
    return True

def opened(port):
    peer = socket.create_connection(('127.0.0.1', port), timeout=2)
    peer.settimeout(2)
    peer.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    check(bind_session(peer), 'Session selected on the first connection')
    return peer

def retired(peer):
    peer.close()

def fresh_config(port):
    """Wait for old socket retirement using only the required Config read.

    A listener may refuse a replacement until its Qt owner processes old FIN.
    Retry only an empty/reset refusal before any reply byte. A partial response,
    timeout, or invalid frame remains a failure; writes are never retried.
    """
    deadline = time.monotonic() + 8
    while True:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise TimeoutError('Previous connection did not retire within eight seconds')
        candidate = socket.create_connection(('127.0.0.1', port), timeout=min(2, remaining))
        candidate.settimeout(min(2, remaining))
        candidate.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        try:
            if not bind_session(candidate):
                candidate.close()
                continue
            candidate.sendall(frame(4, 1, 65536, expected=9))
            prefix = candidate.recv(1)
        except ConnectionResetError:
            candidate.close()
            continue
        except BaseException:
            candidate.close()
            raise
        if prefix:
            try:
                config = struct.unpack('<f?I', reply(candidate, 4, 1, 65536,
                                                     expected=9, prefix=prefix))
                return candidate, config
            except BaseException:
                candidate.close()
                raise
        candidate.close()

stdout_path = HERE / 'emulator.stdout.log'
stderr_path = HERE / 'emulator.stderr.log'
started = time.monotonic()
process = None
peer = None
result = None
try:
    with stdout_path.open('x', encoding='utf-8') as out, stderr_path.open('x', encoding='utf-8') as err:
        profile = ['--profile', 'basic'] + (['--no-read-many'] if args.no_read_many else [])
        process = subprocess.Popen([str(EXE), *profile, '--port', '0', '--quit-after', '30000'],
                                   stdout=out, stderr=err, env=env,
                                   creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
        port = None
        while time.monotonic() - started < 8:
            for line in stdout_path.read_text(encoding='utf-8').splitlines():
                if line.startswith('{'):
                    item = json.loads(line)
                    if item.get('ready'):
                        port = item['port']
            if port:
                break
            if process.poll() is not None:
                raise RuntimeError('Emulator exited before ready')
            time.sleep(0.01)
        check(port is not None, 'Emulator ready on ephemeral localhost port')
        peer = opened(port)
        # Fragmented Resource LIST; no complete frame means no response.
        resource_list = struct.pack('<BQ', 1, 0)
        peer.sendall(resource_list[:1])
        check(not select.select([peer], [], [], 0.02)[0], 'Partial Resource LIST has no early response')
        peer.sendall(resource_list[1:])
        resource_header = exact(peer, 12)
        resource_size = struct.unpack_from('<H', resource_header, 10)[0]
        resource_body = exact(peer, resource_size)
        check(resource_header[0] == 0 and b'/telemetry/descriptor.bin' in resource_body,
              'Resource LIST discovers the real Descriptor file')
        profile_files = [name in resource_body for name in
                         (b'/telemetry/session.bin', b'/telemetry/read-many.bin', b'/telemetry/batch.bin')]
        if args.no_read_many:
            check(not any(profile_files), 'Without ReadMany the list has no session, ReadMany or Batch file')
        else:
            check(all(profile_files), 'The list has the session, ReadMany and Batch files')
        peer.sendall(struct.pack('<BI', 2, 0))
        stat = exact(peer, 6)
        descriptor_size = struct.unpack_from('<I', stat, 1)[0]
        check(stat[0] == 0 and descriptor_size >= 64, 'Resource STAT returns Descriptor extent')
        peer.sendall(struct.pack('<BIQ', 3, 0, 0))
        chunk_header = exact(peer, 12)
        chunk = exact(peer, struct.unpack_from('<H', chunk_header, 10)[0])
        check(chunk_header[0] == 0 and len(chunk) == descriptor_size, 'Resource READ owns a complete Descriptor')
        rid = 1
        for split in range(1, 32):
            request = frame(4, rid, expected=4)
            peer.sendall(request[:split])
            check(not select.select([peer], [], [], 0.005)[0], f'No early TEQ1 reply before header byte {split}')
            peer.sendall(request[split:])
            value = struct.unpack('<f', reply(peer, 4, rid, expected=4))[0]
            check(value == 230.0, f'FieldRead completes after split {split}')
            rid += 1
        gain = 1.0
        for split in (1, 4, 31, 32, 33, 40):
            gain += 0.25
            payload = struct.pack('<f?I', gain, True, 100)
            request = frame(1, rid, 65536, payload)
            peer.sendall(request[:split])
            check(not select.select([peer], [], [], 0.01)[0], f'Incomplete FieldWrite has no reply at split {split}')
            peer.sendall(request[split:])
            check(reply(peer, 1, rid, 65536) == b'', f'FieldWrite completes once after split {split}')
            expected_writes += 1
            rid += 1
        # Two requests in one socket write exercise retained unconsumed suffix.
        peer.sendall(frame(4, rid, 0, expected=4) + frame(4, rid + 1, 1, expected=4))
        check(struct.unpack('<f', reply(peer, 4, rid, expected=4))[0] == 230.0,
              'Concatenated first request completed')
        check(struct.unpack('<f', reply(peer, 4, rid + 1, 1, expected=4))[0] == 2.0,
              'Retained second request completed after socket TX retirement')
        rid += 2
        # Disconnect a write one byte before completion; callback must not run.
        peer.sendall(frame(1, rid, 65536, struct.pack('<f?I', 8.0, True, 100))[:-1])
        retired(peer)
        peer, config = fresh_config(port)
        check(config == (gain, True, 100), 'Incomplete disconnected Write never executes; fresh client retains prior Config')
        # Oversize body advertised in the header must close before any callback.
        malformed = bytearray(frame(1, 2, 65536))
        struct.pack_into('<I', malformed, 20, 8193)
        peer.sendall(malformed)
        try:
            closed = peer.recv(1) == b''
        except ConnectionResetError:
            closed = True
        check(closed, 'Oversize advertised length closes the connection')
        retired(peer)
        peer, config = fresh_config(port)
        check(config == (gain, True, 100), 'Malformed length never mutates Model and next fresh client works')
        retired(peer)
        process.wait(timeout=35)
    check(process.returncode == 0, 'Emulator exits gracefully')
    records = [json.loads(line) for line in stdout_path.read_text(encoding='utf-8').splitlines() if line.startswith('{')]
    final = next(item for item in records if item.get('summary'))
    check(final['writes'] == expected_writes and final['commands'] == 0 and
          final['services'] == 0 and final['requests'] == 44 + binds,
          'Native counters prove incomplete/malformed/reconnect paths add no mutations')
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
                      scope='Native Qt localhost socket adapter; no hardware or protocol changes')
        (HERE / 'summary.json').write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
        print(json.dumps({key: value for key, value in result.items() if key != 'events'}))
sys.exit(0 if result and result['passed'] else 1)
