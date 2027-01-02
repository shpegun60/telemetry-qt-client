"""Runs a command and says how long it took and the least memory that was free meanwhile. Python alone. MIT.

    python peak.py <file.json> -- <command ...>
"""
import ctypes
import json
import subprocess
import sys
import threading
import time
from pathlib import Path


def free_and_whole() -> tuple:
    """In MiB, what programs can still have and all there is."""
    if sys.platform == 'win32':
        class Status(ctypes.Structure):
            _fields_ = [('length', ctypes.c_ulong), ('load', ctypes.c_ulong)] + [
                (name, ctypes.c_ulonglong) for name in ('whole', 'free', 'page', 'freePage', 'virtual', 'freeVirtual', 'extended')]
        status = Status()
        status.length = ctypes.sizeof(status)
        ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status))
        return status.free >> 20, status.whole >> 20
    said = dict(line.split(':') for line in Path('/proc/meminfo').read_text().splitlines())
    return tuple(int(said[name].split()[0]) >> 10 for name in ('MemAvailable', 'MemTotal'))


def main() -> int:
    target, command = Path(sys.argv[1]), sys.argv[sys.argv.index('--') + 1:]
    before, whole = free_and_whole()
    least, over = [before], threading.Event()

    def watch() -> None:
        while not over.wait(0.5):
            least[0] = min(least[0], free_and_whole()[0])

    threading.Thread(target=watch, daemon=True).start()
    started = time.monotonic()
    code = subprocess.run(command).returncode
    over.set()
    said = {'seconds': round(time.monotonic() - started), 'used_at_most_mib': before - least[0], 'free_at_least_mib': least[0], 'whole_mib': whole}
    target.write_text(json.dumps(said))
    print(said)
    return code


if __name__ == '__main__':
    sys.exit(main())
