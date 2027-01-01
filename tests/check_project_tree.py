#!/usr/bin/env python3
"""The project's tree in Qt Creator follows the disk, and an ordinary build
leaves the slow load profile out.

Qt Creator draws its Projects view from CMake's file API, so what it would show
wrong can be read there without it. This configures the program twice in a
temporary directory, with the checks off and on, with the tools of the build
directory given; nothing is compiled. It holds that:

- no file of ours stands under "Source Files" or "Header Files", the groups Qt
  and CMake give a file that has none;
- no target of ours is put in a folder of the tree, which would take it out of
  its directory. "qtc_runnable" is no folder to Qt Creator: it marks the one
  program Run offers by itself, the client;
- every source in demo-device/ belongs to a target. Qt Creator greys one that
  does not, and knows no include path for it;
- the default build has the device's own program, and LoadProfile.cpp, minutes
  to compile, only with the checks.

Ninja only, as check_build_paths.py. MIT."""
import argparse
import json
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path, PurePosixPath
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'third-party/telemetry-ux/tests/support'))
import own_names

ROOT = Path(__file__).resolve().parents[1]
CLIENT = 'telemetry-qt-client'
RUNNABLE = 'qtc_runnable'
# What the two configurations take over from the build directory given.
KEPT = ('CMAKE_BUILD_TYPE', 'CMAKE_C_COMPILER', 'CMAKE_CXX_COMPILER', 'CMAKE_MAKE_PROGRAM', 'CMAKE_PREFIX_PATH', 'COBS_ROOT',
        'FETCHCONTENT_SOURCE_DIR_KDDOCKWIDGETS', 'FETCHCONTENT_SOURCE_DIR_TELEMETRYSDK',
        'FETCHCONTENT_SOURCE_DIR_TELEMETRYUX', 'Qt6_DIR', 'TELEMETRY_CLIENT_SERIAL')


def cached(build: Path) -> dict:
    values = {}
    for line in (build / 'CMakeCache.txt').read_text(encoding='utf-8', errors='replace').splitlines():
        name, separator, value = line.partition('=')
        if separator and not line.startswith(('#', '//')):
            values[name.partition(':')[0]] = value
    return values


def configure(cmake: str, cache: dict, build: Path, checks: bool) -> None:
    query = build / '.cmake/api/v1/query'
    query.mkdir(parents=True)
    (query / 'codemodel-v2').touch()
    command = [cmake, '-S', ROOT, '-B', build, '-G', 'Ninja', '-DTELEMETRY_CLIENT_EMULATED_DEVICE=ON',
               f'-DTELEMETRY_CLIENT_BUILD_CHECKS={"ON" if checks else "OFF"}']
    command += [f'-D{name}={cache[name]}' for name in KEPT if cache.get(name)]
    # A compiler started for the first time may need its own directory on PATH.
    environment = dict(os.environ)
    environment['PATH'] = os.pathsep.join([str(Path(cache['CMAKE_CXX_COMPILER']).parent), environment.get('PATH', '')])
    result = subprocess.run([str(part) for part in command], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            env=environment, timeout=600)
    if result.returncode:
        sys.exit('configuring failed:\n' + result.stdout.decode('utf-8', errors='replace')[-4000:])


def own_targets(build: Path) -> list:
    """The targets of our own directories that Qt Creator shows: (directory, target)."""
    reply = build / '.cmake/api/v1/reply'
    index = json.loads(sorted(reply.glob('index-*.json'))[-1].read_text(encoding='utf-8'))
    model = json.loads((reply / index['reply']['codemodel-v2']['jsonFile']).read_text(encoding='utf-8'))
    configuration = model['configurations'][0]
    found = []
    for entry in configuration['targets']:
        directory = configuration['directories'][entry['directoryIndex']]['source']
        target = json.loads((reply / entry['jsonFile']).read_text(encoding='utf-8'))
        if not directory.startswith('third-party') and target['type'] != 'UTILITY':
            found.append((directory, target))
    return found


def problems(build: Path, ninja: str, checks: bool) -> list:
    found = []
    named = set()
    runnable = []
    for directory, target in own_targets(build):
        name = target['name']
        # Sources in the project are relative to it; the build's are not.
        sources = [source['path'] for source in target.get('sources', [])]
        named.update(sources)
        for group in target.get('sourceGroups', []):
            # A check that compiles sources of app/ has them in these groups
            # too; Qt Creator shows those under "Other Locations".
            inside = [sources[index] for index in group['sourceIndexes']
                      if PurePosixPath(sources[index]).is_relative_to(directory)]
            if group['name'].startswith(('Source Files', 'Header Files')) and inside:
                found.append(f'{name}: under "{group["name"]}": {", ".join(inside)}')
        folder = target.get('folder', {}).get('name')
        if folder == RUNNABLE:
            runnable.append(name)
        elif folder:
            found.append(f'{name}: in the folder "{folder}", not in {directory}/')
    if runnable != [CLIENT]:
        found.append(f'Run offers by itself {", ".join(runnable) or "every program"}, not {CLIENT} alone')
    device = [path.relative_to(ROOT).as_posix() for path in sorted((ROOT / 'demo-device').rglob('*'))
              if path.suffix in ('.cpp', '.hpp')]
    if missing := [path for path in device if path not in named]:
        found.append('in no target: ' + ', '.join(missing))
    commands = subprocess.run([ninja, '-C', str(build), '-t', 'commands', 'all'], stdout=subprocess.PIPE,
                              check=True, timeout=120).stdout.decode('utf-8', errors='replace')
    if 'demo-device/main.cpp' not in commands:
        found.append("the default build leaves out the device's own program (demo-device/main.cpp)")
    if ('demo-device/LoadProfile.cpp' in commands) != checks:
        found.append('the default build ' + ('leaves out' if checks else 'compiles') + ' demo-device/LoadProfile.cpp')
    return found


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--cmake', default='cmake')
    parser.add_argument('--build', type=Path, required=True, help='A configured Ninja build directory')
    arguments = parser.parse_args()
    if not (arguments.build / 'build.ninja').is_file():
        sys.exit('Not a Ninja build directory: ' + str(arguments.build))
    cache = cached(arguments.build)
    states = {'off': False, 'on': True}
    # A short path: cmake/BuildPathLength.cmake limits it.
    with tempfile.TemporaryDirectory(prefix='tree-', ignore_cleanup_errors=True) as scratch:
        builds = {name: Path(scratch).resolve() / name for name in states}
        with ThreadPoolExecutor() as pool:
            list(pool.map(lambda name: configure(arguments.cmake, cache, builds[name], states[name]), states))
        found = {name: problems(builds[name], cache['CMAKE_MAKE_PROGRAM'], checks) for name, checks in states.items()}
    for name, lines in found.items():
        for line in lines:
            print(f'checks {name}: {line}')
    count = sum(map(len, found.values()))
    print(f'FAIL: {count} places where the tree or the default build is wrong' if count else
          'PASS: the tree follows the disk and the default build is right, with the checks off and on')
    return 1 if count else 0


if __name__ == '__main__':
    sys.exit(main())
