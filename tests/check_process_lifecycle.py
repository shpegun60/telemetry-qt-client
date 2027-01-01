"""Check real Qt client/emulator process retirement through a bounded TCP proxy.

The proxy forwards the existing Resource/Encoded bytes unchanged. It retains a
real Command reply, supervises termination of its own emulator, and introduces
old-session Encoded replies only after the replacement session is admitted.
No hardware, production fault switches or additional Telemetry client are used.
SPDX-License-Identifier: MIT
"""
import argparse
from collections import deque
import hashlib
import json
import os
from pathlib import Path
import selectors
import socket
import struct
import subprocess
import sys
import time
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'third-party/telemetry-ux/tests/support'))
import own_names


MAX_FRAME = 65568
MAX_LOG = 4 * 1024 * 1024
HEADER = struct.Struct('<4sBBBBIIIIIB3x')
# Resource requests after admission (the Device files dock lists and examines
# the device's files): operation byte, then a fixed body. Their replies are a
# 12-byte header with the body's size at offset 10, except Stat's 6 bytes.
RESOURCE_REQUEST = {1: 9, 2: 5, 3: 13}  # List, Stat, Read
RESOURCE_REPLY_HEADER = 12
RESOURCE_STAT_REPLY = 6


def resource_reply_size(operation, buffered):
    """The size of the Resource reply at the front of buffered, or None."""
    if operation == 2:
        return RESOURCE_STAT_REPLY if len(buffered) >= RESOURCE_STAT_REPLY else None
    if len(buffered) < RESOURCE_REPLY_HEADER:
        return None
    return RESOURCE_REPLY_HEADER + struct.unpack_from('<H', buffered, 10)[0]
PHASES = ('admitted', 'command-submitted', 'reply-withheld',
          'outcome-unknown', 'readmitted', 'passed')


def demand(condition, message):
    if not condition:
        raise AssertionError(message)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def qt_test_environment():
    environment = os.environ.copy()
    environment.update(QT_QPA_PLATFORM='offscreen', QT_QUICK_BACKEND='software', QSG_RENDER_LOOP='basic')
    # os.environ is case-insensitive on Windows, but its dict copy is not.
    system_root = environment.get('SYSTEMROOT') or environment.get('SystemRoot')
    if os.name == 'nt' and system_root:
        fonts = Path(system_root) / 'Fonts'
        if fonts.is_dir():
            # The Windows offscreen plugin needs an explicit system font path.
            environment.setdefault('QT_QPA_FONTDIR', str(fonts))
    return environment


def atomic_json(path, value):
    temporary = path.with_name(path.name + '.tmp')
    with temporary.open('x', encoding='utf-8') as output:
        json.dump(value, output)
        output.write('\n')
    os.replace(temporary, path)


def parsed(frame):
    demand(len(frame) >= HEADER.size, 'Complete Encoded header required')
    values = HEADER.unpack_from(frame)
    magic, version, flags, operation, dispatch, session, request, endpoint, size, expected, status = values
    demand(magic == b'TEQ1' and version == 1 and flags in (0, 1),
           'Invalid Encoded magic/version/flags')
    demand(session != 0 and request != 0 and 1 <= operation <= 6,
           'Invalid Encoded operation or identity')
    demand(frame[29:32] == b'\0\0\0' and len(frame) == HEADER.size + size,
           'Invalid Encoded reserved bytes or frame size')
    return dict(reply=bool(flags), operation=operation, dispatch=dispatch,
                session=session, requestId=request, endpoint=endpoint,
                payloadBytes=size, expectedResponseBytes=expected,
                endpointStatus=status)


class Capture:
    """Retain actual child output; file polling also works on Windows pipes."""
    def __init__(self, name, command, output, environment):
        self.name, self.command = name, command
        self.stdout = output / (name + '.stdout.log')
        self.stderr = output / (name + '.stderr.log')
        self.lines, self.records, self.events = [], [], deque()
        self.position, self.tail = 0, b''
        self.started = time.monotonic()
        with self.stdout.open('xb') as out, self.stderr.open('xb') as err:
            self.process = subprocess.Popen(
                command, stdout=out, stderr=err, env=environment,
                creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))

    def refresh(self):
        demand(self.stdout.stat().st_size <= MAX_LOG and self.stderr.stat().st_size <= MAX_LOG,
               self.name + ' exceeded its output budget')
        with self.stdout.open('rb') as source:
            source.seek(self.position)
            data = source.read()
            self.position += len(data)
        pieces = (self.tail + data).split(b'\n')
        self.tail = pieces.pop()
        for raw in pieces:
            line = raw.decode('utf-8', errors='replace').rstrip('\r')
            self.lines.append(line)
            demand(len(self.lines) <= 1000, self.name + ' exceeded its line budget')
            if line.startswith('{'):
                record = json.loads(line)
                self.records.append(record)
                self.events.append(record)

    def stop_owned(self):
        if self.process.poll() is None:
            self.process.terminate()
            try:
                self.process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait(timeout=5)


class Proxy:
    """A test-only two-connection byte relay, never an operation executor."""
    def __init__(self, mixed_batch=False):
        self.mixed_batch = mixed_batch
        self.selector = selectors.DefaultSelector()
        self.listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.listener.bind(('127.0.0.1', 0))
        self.listener.listen(4)
        self.listener.setblocking(False)
        self.selector.register(self.listener, selectors.EVENT_READ, ('listen', None))
        self.port = self.listener.getsockname()[1]
        self.target, self.current, self.connections = None, None, 0
        self.trace, self.retained_read, self.held_command = [], None, None
        self.command_request, self.old_session, self.new_session = None, None, None
        self.injected, self.new_mutations = 0, 0
        self.command_reply_forwarded_before_termination = 0
        # Resource exchanges after admission, relayed unchanged and outside
        # the Encoded trace: (connection, operation) of each request.
        self.resource_requests = []
        self.bootstrap_bytes = {'1': {'request': 0, 'reply': 0},
                                '2': {'request': 0, 'reply': 0}}

    def entry(self, connection, direction, action, frame):
        demand(len(self.trace) < 100, 'Encoded trace budget exceeded')
        self.trace.append(dict(connection=connection, direction=direction, action=action,
                               header=parsed(frame), frameHex=frame.hex(),
                               sha256=hashlib.sha256(frame).hexdigest()))

    def encode_gate(self, connection):
        demand(self.current is not None and self.current['number'] == connection,
               'Admission did not correspond to the expected proxy connection')
        demand(not self.current['encoded'] and
               not self.current['request'] and not self.current['reply'],
               'Encoded gate requires an empty Resource boundary')
        self.current['encoded'] = True

    def close_current(self):
        if self.current is None:
            return
        for side in ('down', 'up'):
            peer = self.current[side]
            try:
                self.selector.unregister(peer)
            except (KeyError, ValueError):
                pass
            peer.close()
        self.current = None

    def close(self):
        self.close_current()
        self.selector.close()
        self.listener.close()

    def poll(self, timeout=0.01):
        for key, _ in self.selector.select(timeout):
            side, connection = key.data
            if side == 'listen':
                candidate, _ = self.listener.accept()
                try:
                    demand(self.current is None and self.target is not None,
                           'Unexpected extra or premature client connection')
                    self.connections += 1
                    demand(self.connections <= 2, 'Unexpected automatic reconnect')
                    upstream = socket.create_connection(('127.0.0.1', self.target), timeout=2)
                except BaseException:
                    candidate.close()
                    raise
                for peer in (candidate, upstream):
                    peer.settimeout(2)
                    peer.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                self.current = dict(number=self.connections, down=candidate, up=upstream,
                                    encoded=False, request=bytearray(), reply=bytearray(), pending={},
                                    resource=None)
                for endpoint in ('down', 'up'):
                    self.selector.register(self.current[endpoint], selectors.EVENT_READ,
                                           (endpoint, self.current))
                continue
            if connection is not self.current:
                continue
            try:
                chunk = key.fileobj.recv(MAX_FRAME)
            except ConnectionResetError:
                chunk = b''
            if not chunk:
                demand(connection['number'] == 2,
                       'Old connection ended before supervised emulator termination')
                self.close_current()
                continue
            destination = connection['up' if side == 'down' else 'down']
            direction = 'request' if side == 'down' else 'reply'
            if not connection['encoded']:
                self.bootstrap_bytes[str(connection['number'])][direction] += len(chunk)
                destination.sendall(chunk)
                continue
            buffered = connection[direction]
            buffered.extend(chunk)
            demand(len(buffered) <= MAX_FRAME, 'Encoded buffer budget exceeded')
            while buffered:
                if self.resource(connection, direction, buffered):
                    continue
                if len(buffered) < HEADER.size:
                    break
                size = HEADER.size + struct.unpack_from('<I', buffered, 20)[0]
                demand(size <= MAX_FRAME, 'Encoded frame exceeds budget')
                if len(buffered) < size:
                    break
                frame = bytes(buffered[:size])
                del buffered[:size]
                self.frame(connection, direction, frame)

    def resource(self, connection, direction, buffered):
        """Relays one whole Resource request or reply unchanged; True when it
        did. The FIFO carries one request at a time, so a reply belongs to the
        Resource request before it."""
        if direction == 'request':
            operation = buffered[0]
            if operation == b'TEQ1'[0]:  # an Encoded frame
                return False
            demand(operation in RESOURCE_REQUEST, 'Unknown request after admission')
            demand(connection['resource'] is None and not connection['pending'],
                   'More than one operation outstanding on the existing FIFO')
            demand(connection['number'] == 2 or self.held_command is None,
                   'Client transmitted while Command reply was withheld')
            size = RESOURCE_REQUEST[operation]
            if len(buffered) < size:
                return False
            frame = bytes(buffered[:size])
            del buffered[:size]
            connection['resource'] = operation
            self.resource_requests.append((connection['number'], operation))
            connection['up'].sendall(frame)
            return True
        if connection['resource'] is None:
            return False
        size = resource_reply_size(connection['resource'], buffered)
        if size is None or len(buffered) < size:
            return False
        frame = bytes(buffered[:size])
        del buffered[:size]
        connection['resource'] = None
        connection['down'].sendall(frame)
        return True

    def frame(self, connection, direction, frame):
        header = parsed(frame)
        number, pending = connection['number'], connection['pending']
        identity = (header['session'], header['requestId'])
        if direction == 'request':
            demand(not header['reply'] and header['dispatch'] == 0 and
                   header['endpointStatus'] == 0, 'Invalid request direction/status')
            demand(not pending and connection['resource'] is None,
                   'More than one operation outstanding on the existing FIFO')
            if number == 1:
                if self.old_session is None:
                    self.old_session = header['session']
                demand(header['session'] == self.old_session, 'Old session changed unexpectedly')
                demand(self.held_command is None, 'Client transmitted while Command reply was withheld')
            else:
                if header['operation'] in (1, 2, 3, 6):
                    self.new_mutations += 1
                demand(header['operation'] == 4 and self.new_mutations == 0,
                       'Mutation or unexpected operation after reconnect')
                if self.new_session is None:
                    self.new_session = header['session']
                demand(header['session'] == self.new_session and
                       self.new_session > self.old_session, 'Fresh monotonic session required')
            pending[identity] = (header, frame)
            self.entry(number, direction, 'forwarded', frame)
            connection['up'].sendall(frame)
            return
        demand(header['reply'] and identity in pending, 'Uncorrelated real server reply')
        request, request_frame = pending.pop(identity)
        for field in ('operation', 'endpoint', 'expectedResponseBytes'):
            demand(header[field] == request[field], 'Real reply correlation mismatch: ' + field)
        demand(header['dispatch'] == 0 and header['endpointStatus'] == 0,
               'Native operation did not succeed at the emulator')
        demand(header['payloadBytes'] == header['expectedResponseBytes'],
               'Unexpected successful DTO length')
        if number == 1 and header['operation'] == 4 and header['endpoint'] == 65536:
            demand(header['payloadBytes'] == 9, 'Config DTO must contain nine canonical bytes')
            if struct.unpack('<f?I', frame[32:]) == (4.25, True, 100):
                self.retained_read = frame
        if number == 1 and header['operation'] == (6 if self.mixed_batch else 2):
            # The Basic tree's control group is its fourth: control/SetEnabled
            # is 0x30001.
            if self.mixed_batch:
                expected_request = struct.pack('<H', 1) + struct.pack('<IBBH', 0x30001, 2, 0, 1) + b'\0'
                expected_reply = struct.pack('<H', 1) + struct.pack('<IBBBBHH', 0x30001, 2, 0, 0, 0, 0, 0)
                demand(header['endpoint'] == 0 and request_frame[32:] == expected_request and
                       frame[32:] == expected_reply,
                       'Expected one checked SetEnabled(false) Executed result in the real Batch reply')
            else:
                demand(header['endpoint'] == 0x30001 and header['payloadBytes'] == 0 and
                       request_frame[32:] == b'\0', 'Expected SetEnabled(false) Executed reply')
            demand(self.retained_read is not None and self.held_command is None,
                   'Confirmed old Gain readback must precede the Command')
            self.command_request, self.held_command = request_frame, frame
            self.entry(number, direction, 'held-before-termination', frame)
            return  # No byte of this reply reaches the client before termination.
        # The first fresh Config read after reconnecting gets the old session's
        # reply in front of it, carrying the fresh request's ID: the client
        # must refuse it by its session alone. The ID is the fresh one rather
        # than the old one because the client's IDs also number its Resource
        # requests (the files list, the device's identity), so the old ID may
        # never come round again.
        if (number == 2 and not self.injected and self.retained_read is not None and
                header['operation'] == 4 and header['endpoint'] == 65536):
            old = parsed(self.retained_read)
            stale_read = self.retained_read[:12] + frame[12:16] + self.retained_read[16:]
            stale = parsed(stale_read)
            for field in ('operation', 'endpoint', 'requestId', 'payloadBytes', 'expectedResponseBytes'):
                demand(stale[field] == header[field], 'Stale/fresh identity mismatch: ' + field)
            demand(old['session'] != header['session'] and stale['session'] == old['session'] and
                   struct.unpack('<f?I', self.retained_read[32:]) == (4.25, True, 100) and
                   struct.unpack('<f?I', frame[32:]) == (1.0, True, 100),
                   'Only the old session may carry Gain 4.25; fresh device must have Gain 1')
            self.entry(number, direction, 'injected-stale', stale_read)
            self.entry(number, direction, 'injected-stale', self.held_command)
            connection['down'].sendall(stale_read + self.held_command)
            self.injected += 1
        self.entry(number, direction, 'forwarded', frame)
        connection['down'].sendall(frame)


def run(args):
    requested_output = args.output_dir.expanduser()
    demand(not requested_output.exists() and not requested_output.is_symlink(),
           'Output directory must be fresh; existing paths are never overwritten')
    output = requested_output.resolve()
    workspace = Path(__file__).resolve().parents[2]
    demand(output != workspace and workspace not in output.parents,
           'Output directory must be outside the source workspace')
    demand(not output.exists() and not output.is_symlink(),
           'Output directory must be fresh; existing paths are never overwritten')
    emulator, client = (path.expanduser().resolve() for path in (args.emulator, args.client))
    demand(emulator.is_file() and client.is_file(), 'Both built executables are required')
    output.mkdir(parents=True)
    control = output / 'control'
    control.mkdir()
    environment = qt_test_environment()
    proxy, captures = Proxy(args.batch), []
    started = time.monotonic()
    old = fresh = actual_client = None
    phases, phase_records = [], []
    published_hold = False
    termination = None
    passed_at = None
    result = dict(passed=False)
    # The Command's lifecycle runs on a device without ReadMany (one Field per
    # read, the session bound by the first request), the Batch's on one with
    # ReadMany and Batch: the client is checked against both kinds.
    profile = ['--profile', 'basic'] + ([] if args.batch else ['--no-read-many'])
    try:
        old = Capture('emulator-before', [str(emulator), *profile, '--port', '0', '--quit-after', '60000'],
                      output, environment)
        captures.append(old)
        while True:
            now = time.monotonic()
            demand(now - started < 120, 'Global lifecycle deadline exceeded')
            for capture in list(captures):
                capture.refresh()
                while capture.events:
                    event = capture.events.popleft()
                    if event.get('ready'):
                        demand(event.get('host') == '127.0.0.1' and 0 < event.get('port', 0) <= 65535,
                               'Emulator did not bind an ephemeral localhost port')
                        if capture is old:
                            demand(actual_client is None, 'Duplicate old emulator readiness')
                            proxy.target = event['port']
                            actual_client = Capture('client', [str(client), '--batch-lifecycle-test' if args.batch else '--lifecycle-test',
                                '--lifecycle-control', str(control), '--host', '127.0.0.1',
                                '--port', str(proxy.port)], output, environment)
                            captures.append(actual_client)
                        else:
                            demand(capture is fresh, 'Unexpected emulator readiness source')
                            proxy.target = event['port']
                            atomic_json(control / 'restart-ready.json',
                                        {'retainedReadId': parsed(proxy.retained_read)['requestId']})
                    if capture is actual_client and 'lifecycle' in event:
                        phase = event['lifecycle']
                        demand(len(phases) < len(PHASES) and phase == PHASES[len(phases)],
                               'Unexpected or duplicate lifecycle phase: ' + str(phase))
                        phases.append(phase)
                        phase_records.append(dict(event=event, seconds=now - started))
                        if phase == 'admitted':
                            proxy.encode_gate(1)
                            atomic_json(control / 'encoded-ready.json', {})
                        elif phase == 'reply-withheld':
                            demand(published_hold and proxy.held_command is not None and
                                   proxy.command_reply_forwarded_before_termination == 0,
                                   'Client precondition acknowledgement requires a fully withheld reply')
                            demand(old.process.poll() is None, 'Old emulator ended before supervised termination')
                            old.process.kill()
                            returncode = old.process.wait(timeout=5)
                            demand(returncode != 0, 'Expected forced, not graceful, old emulator termination')
                            termination = dict(method='Popen.kill on owned child', pid=old.process.pid,
                                               returncode=returncode, seconds=time.monotonic() - started,
                                               completeExecutedReplyHeld=True,
                                               replyBytesDeliveredToClientBeforeTermination=0)
                            proxy.close_current()
                        elif phase == 'outcome-unknown':
                            demand(termination is not None and fresh is None,
                                   'OutcomeUnknown must follow the supervised process termination')
                            fresh = Capture('emulator-after', [str(emulator), *profile, '--port', '0',
                                            '--quit-after', '30000'], output, environment)
                            captures.append(fresh)
                        elif phase == 'readmitted':
                            demand(fresh is not None and (control / 'restart-ready.json').is_file(),
                                   'New admission requires the fresh real emulator')
                            proxy.encode_gate(2)
                            atomic_json(control / 'readmitted-encoded-ready.json', {})
                        elif phase == 'passed':
                            demand(isinstance(event.get('checks'), int) and event['checks'] > 0 and
                                   proxy.injected == 1 and proxy.new_mutations == 0,
                                   'Client passed without completing all proxy invariants')
                            passed_at = time.monotonic()
            if (proxy.held_command is not None and not published_hold and
                    'command-submitted' in phases):
                demand(parsed(proxy.retained_read)['requestId'] >= 1, 'Retained Config reply has no request ID')
                atomic_json(control / 'reply-held.json', {})
                published_hold = True
            for capture in (old, fresh):
                if capture is not None and not any(record.get('ready') for record in capture.records):
                    demand(capture.process.poll() is None, capture.name + ' exited before ready')
                    demand(now - capture.started < 10, capture.name + ' readiness deadline exceeded')
            if actual_client is not None and actual_client.process.poll() is not None:
                actual_client.refresh()
                if actual_client.events:
                    continue  # Process final complete stdout records before checking exit.
                demand(actual_client.process.returncode == 0 and phases == list(PHASES),
                       'Client exited before a successful lifecycle completion')
                warnings = [line for line in actual_client.lines if line.startswith('QML warnings:')]
                demand(warnings == ['QML warnings: 0'], 'Missing or nonzero actual QML warning count')
                if fresh is not None and fresh.process.poll() is not None:
                    fresh.refresh()
                    summaries = [record for record in fresh.records if record.get('summary')]
                    demand(fresh.process.returncode == 0 and len(summaries) == 1,
                           'Fresh emulator did not exit gracefully with one native summary')
                    native = summaries[0]
                    demand(all(native.get(key) == 0 for key in ('writes', 'commands', 'services')),
                           'Native counters show a mutation after reconnect')
                    demand(proxy.connections == 2 and proxy.new_mutations == 0 and proxy.injected == 1,
                           'Expected exactly two connections, one stale injection, and no replay')
                    result.update(passed=True, clientChecks=phase_records[-1]['event']['checks'],
                                  qmlWarnings=0, freshNativeSummary=native)
                    break
            if passed_at is not None:
                demand(actual_client.process.poll() is not None or now - passed_at < 10,
                       'Client did not exit after reporting completion')
            if fresh is not None:
                demand(fresh.process.poll() is None or passed_at is not None,
                       'Fresh emulator ended before the client completed')
                demand(now - fresh.started < 35, 'Fresh emulator graceful-exit deadline exceeded')
            proxy.poll()
    except Exception as error:
        result.update(error=f'{type(error).__name__}: {error}')
    finally:
        proxy.close()
        cleanup_errors = []
        for capture in captures:
            try:
                capture.stop_owned()
                capture.refresh()
            except Exception as error:
                cleanup_errors.append(f'{capture.name}: {type(error).__name__}: {error}')
        if cleanup_errors:
            result.update(passed=False, cleanupErrors=cleanup_errors)
            result.setdefault('error', 'Owned process cleanup/output capture failed')
        files = []
        for capture in captures:
            for path in (capture.stdout, capture.stderr):
                files.append(dict(path=path.name, size=path.stat().st_size, sha256=digest(path)))
        result.update(schema='telemetry-process-lifecycle-v1', hardware=False,
                      mode='batch' if args.batch else 'command',
                      phases=phase_records, processTermination=termination,
                      executionProof='Complete correlated Executed reply from the real old emulator; not delivered to the client before termination',
                      oldNativeExitSummaryUsed=False,
                      connections=proxy.connections, mutationFramesAfterRestart=proxy.new_mutations,
                      staleReplyInjectionCount=proxy.injected, oldSession=proxy.old_session,
                      newSession=proxy.new_session, encodedPacketTrace=proxy.trace,
                      bootstrapBytes=proxy.bootstrap_bytes, files=files,
                      resourceRequestsAfterAdmission=len(proxy.resource_requests),
                      binaries=[dict(path=str(path), size=path.stat().st_size, sha256=digest(path))
                                for path in (emulator, client)],
                      runner=dict(path=str(Path(__file__).resolve()), sha256=digest(Path(__file__))),
                      python=sys.version, platform=sys.platform, seconds=time.monotonic() - started,
                      scope='Actual separate Qt processes and existing public Session/provider over localhost TCP; no hardware, no mutation replay, no production protocol changes')
        (output / 'summary.json').write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
        print(json.dumps({key: result[key] for key in ('passed', 'schema', 'seconds', 'connections',
                          'mutationFramesAfterRestart', 'staleReplyInjectionCount')}, sort_keys=True))
        if not result['passed']:
            print(result.get('error', 'Lifecycle checks failed'), file=sys.stderr)
    return 0 if result['passed'] else 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--emulator', type=Path, required=True)
    parser.add_argument('--client', type=Path, required=True)
    parser.add_argument('--output-dir', type=Path, required=True,
                        help='Fresh external directory for child logs, barriers, packet trace and summary')
    parser.add_argument('--batch', action='store_true', help='Exercise an executed Mixed Batch with its reply withheld')
    args = parser.parse_args()
    try:
        return run(args)
    except (AssertionError, OSError) as error:
        parser.error(str(error))


if __name__ == '__main__':
    sys.exit(main())
