#!/usr/bin/env python3
"""Dependency preparation preserves library work. Python standard library only.

Runs the real ThirdParty.cmake against disposable local Git repositories, not
the application's dependencies. No compiler, Qt, network or GUI is used. MIT.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'third-party/telemetry-ux/tests/support'))
import own_names

ROOT = Path(__file__).resolve().parents[1]
SDK = 'third-party/telemetry-sdk'
OVERRIDE = 'FETCHCONTENT_SOURCE_DIR_TELEMETRYSDK'
LEGACY = 'TELEMETRY_SDK_GIT_TAG'


def require(condition: bool, message: str):
    if not condition:
        raise AssertionError(message)


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


class Contracts:
    def __init__(self, scratch: Path, output: Path, cmake: str, git: str):
        self.scratch, self.output = scratch, output
        self.cmake, self.git = cmake, git
        self.environment = os.environ.copy()
        # Only these child processes can use local Git origins. Do not change
        # the user's Git configuration or enable file transport globally.
        self.environment.update(GIT_ALLOW_PROTOCOL='file', GIT_TERMINAL_PROMPT='0',
                                GIT_CONFIG_NOSYSTEM='1', GIT_CONFIG_GLOBAL=os.devnull)
        self.origin = scratch / 'origin'
        self.origin.mkdir()
        self.initialize(self.origin)
        (self.origin / 'CMakeLists.txt').write_text(
            'cmake_minimum_required(VERSION 3.25)\nproject(Fixture NONE)\n', encoding='utf-8')
        self.original = b'original library bytes\x00\xff\r\n'
        (self.origin / 'payload.bin').write_bytes(self.original)
        self.git_command(self.origin, 'add', '.')
        self.git_command(self.origin, 'commit', '-m', 'First local fixture revision')
        self.first = self.head(self.origin)
        (self.origin / 'payload.bin').write_bytes(b'second revision\x00\x81\n')
        self.git_command(self.origin, 'commit', '-am', 'Second local fixture revision')
        self.second = self.head(self.origin)

    def command(self, arguments, cwd: Path, success=True):
        result = subprocess.run([str(value) for value in arguments], cwd=cwd,
                                env=self.environment, capture_output=True, text=True,
                                encoding='utf-8', errors='replace', timeout=60)
        with (self.output / 'commands.log').open('a', encoding='utf-8') as stream:
            stream.write(json.dumps([str(value) for value in arguments]) + '\n')
            stream.write(f'cwd={cwd}\nexit={result.returncode}\n')
            stream.write(result.stdout + result.stderr + '\n')
        if success:
            require(result.returncode == 0,
                    f'Command failed: {arguments}\n{result.stdout}{result.stderr}')
        return result

    def git_command(self, cwd: Path, *arguments):
        return self.command([self.git, '--no-optional-locks', '-C', cwd, *arguments], cwd)

    def initialize(self, path: Path):
        self.git_command(path, 'init', '--quiet')
        for key, value in (('user.name', 'Dependency contract fixture'),
                           ('user.email', 'fixture@example.invalid'),
                           ('core.autocrlf', 'false'), ('commit.gpgsign', 'false')):
            self.git_command(path, 'config', key, value)

    def head(self, path: Path) -> str:
        return self.git_command(path, 'rev-parse', 'HEAD').stdout.strip()

    def fixture(self, name: str) -> Path:
        host = self.scratch / name
        (host / 'cmake').mkdir(parents=True)
        self.initialize(host)
        shutil.copyfile(ROOT / 'cmake' / 'ThirdParty.cmake', host / 'cmake' / 'ThirdParty.cmake')
        (host / '.gitmodules').write_text(
            f'[submodule "telemetry-sdk"]\n\tpath = {SDK}\n'
            f'\turl = {self.origin.as_posix()}\n', encoding='utf-8')
        # Record an absent submodule directly: the helper must initialize it.
        self.git_command(host, 'add', '.gitmodules', 'cmake/ThirdParty.cmake')
        self.git_command(host, 'update-index', '--add', '--cacheinfo', f'160000,{self.first},{SDK}')
        self.git_command(host, 'commit', '-m', 'Minimal dependency host')
        (host / 'check.cmake').write_text(
            'cmake_minimum_required(VERSION 3.25)\n'
            'include("${CMAKE_CURRENT_LIST_DIR}/cmake/ThirdParty.cmake")\n'
            f'if(NOT DEFINED DEPENDENCY_PATH)\n  set(DEPENDENCY_PATH "{SDK}")\nendif()\n'
            'telemetry_client_dependency_source(selected "${DEPENDENCY_PATH}"\n'
            f'  {OVERRIDE} {LEGACY})\n'
            'file(WRITE "${CMAKE_CURRENT_LIST_DIR}/selected.txt" "${selected}")\n', encoding='utf-8')
        return host

    def prepare(self, host: Path, *definitions, success=True):
        return self.command([self.cmake, f'-DGIT_EXECUTABLE:FILEPATH={self.git}',
                             *definitions, '-P', host / 'check.cmake'], host, success)

    def initialized(self, name: str) -> Path:
        host = self.fixture(name)
        self.prepare(host)
        return host

    def refusal(self, host: Path, expected: str, *definitions):
        result = self.prepare(host, *definitions, success=False)
        text = result.stdout + result.stderr
        require(result.returncode != 0, 'Preparation unexpectedly succeeded')
        require(expected in ' '.join(text.split()), f'Missing actionable refusal {expected!r}: {text}')
        return text

    def missing(self):
        host = self.fixture('missing')
        source = host / SDK
        require(not source.exists(), 'Fixture must start without dependency sources')
        result = self.prepare(host)
        require('Initializing missing Telemetry dependency' in result.stdout, 'No initialization occurred')
        require((source / '.git').is_file(), 'Missing initialized submodule metadata')
        require(self.head(source) == self.first, 'Initialization did not use the recorded gitlink')
        require((source / 'payload.bin').read_bytes() == self.original, 'Incorrect dependency payload')
        require(Path((host / 'selected.txt').read_text(encoding='utf-8')).resolve() == source.resolve(),
                'CMake selected the wrong source directory')
        again = self.prepare(host, f'-D{LEGACY}={self.first}')
        require('Initializing missing' not in again.stdout, 'Existing checkout was initialized again')

    def dirty(self):
        host = self.initialized('dirty')
        source = host / SDK
        tracked = source / 'payload.bin'
        untracked = source / 'new-work.bin'
        tracked.write_bytes(b'user staged work\x00\x80\xff\r\n')
        self.git_command(source, 'add', 'payload.bin')
        tracked.write_bytes(tracked.read_bytes() + b'unstaged tail\x00')
        untracked.write_bytes(b'user untracked work\x00\xff')
        before = (tracked.read_bytes(), untracked.read_bytes(),
                  self.git_command(source, 'status', '--porcelain').stdout,
                  self.git_command(source, 'ls-files', '--stage').stdout)
        self.prepare(host)
        after = (tracked.read_bytes(), untracked.read_bytes(),
                 self.git_command(source, 'status', '--porcelain').stdout,
                 self.git_command(source, 'ls-files', '--stage').stdout)
        require(before == after, 'Preparation changed staged, unstaged or untracked library work')
        require(self.head(source) == self.first, 'Preparation changed the dirty checkout HEAD')
        return {'tracked_sha256': digest(after[0]), 'untracked_sha256': digest(after[1])}

    def wrong_head(self):
        host = self.initialized('wrong-head')
        source = host / SDK
        self.git_command(source, 'checkout', '--quiet', self.second)
        (source / 'payload.bin').write_bytes(b'work on a different revision\x00\xff')
        before = (source / 'payload.bin').read_bytes()
        self.refusal(host, 'Its checkout was left unchanged')
        require(self.head(source) == self.second, 'Refusal checked out the pinned revision')
        require((source / 'payload.bin').read_bytes() == before, 'Refusal altered library bytes')

    def explicit(self):
        host = self.fixture('explicit')
        source = self.scratch / 'plain sources with spaces'
        source.mkdir()
        (source / 'CMakeLists.txt').write_text('# Local non-Git development sources\n', encoding='utf-8')
        payload = b'non-Git local work\x00\xff'
        (source / 'payload.bin').write_bytes(payload)
        self.prepare(host, f'-D{OVERRIDE}:PATH={source}', f'-D{LEGACY}=an-old-tag')
        require(not (source / '.git').exists(), 'Explicit sources unexpectedly became a Git checkout')
        require(not (host / SDK).exists(), 'Explicit sources still initialized the default submodule')
        require((source / 'payload.bin').read_bytes() == payload, 'Explicit sources changed')
        require(Path((host / 'selected.txt').read_text(encoding='utf-8')).resolve() == source.resolve(),
                'Explicit sources did not take precedence')

    def nonempty(self):
        host = self.fixture('nonempty')
        source = host / SDK
        source.mkdir(parents=True)
        sentinel = source / '.untracked-work'
        sentinel.write_bytes(b'preserve a hidden file\x00\xff')
        before = sentinel.read_bytes()
        self.refusal(host, 'directory contains files')
        require(sentinel.read_bytes() == before, 'Refusal removed or altered existing files')
        require(not (source / '.git').exists(), 'Nonempty directory was initialized despite refusal')

    def legacy(self):
        host = self.fixture('legacy')
        before = self.git_command(host, 'ls-files', '--stage', '--', SDK).stdout
        text = self.refusal(host, 'Dependency revisions now come from Git submodules',
                            f'-D{LEGACY}={self.second}')
        require(LEGACY in text and OVERRIDE in text, 'Migration refusal omits the cache entry or alternative')
        require(not (host / SDK).exists(), 'Mismatched tag initialized dependency sources')
        require(self.git_command(host, 'ls-files', '--stage', '--', SDK).stdout == before,
                'Mismatched tag changed the gitlink')

    def unknown(self):
        host = self.fixture('unknown')
        self.refusal(host, 'Unknown Telemetry dependency', '-DDEPENDENCY_PATH=third-party/unexpected')
        require(not (host / SDK).exists(), 'Unknown path initialized a known dependency')
        require(not (host / 'third-party/unexpected').exists(), 'Unknown dependency directory was created')


def remove_scratch(scratch: Path, temporary_root: Path):
    # Recursive cleanup is allowed only for the exact uniquely generated temp
    # directory. Resolve and verify it immediately before removing anything.
    resolved = scratch.resolve()
    require(resolved.parent == temporary_root.resolve() and resolved.name.startswith('telemetry-dependencies-'),
            f'Refusing cleanup outside the test scratch directory: {resolved}')

    def writable(function, name, exception):
        path = Path(name).resolve()
        require(path == resolved or resolved in path.parents, f'Refusing cleanup outside scratch: {path}')
        os.chmod(name, stat.S_IWRITE)
        function(name)

    shutil.rmtree(resolved, onerror=writable)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cmake', default='cmake', help='CMake executable, otherwise resolved on PATH')
    parser.add_argument('--git', default='git', help='Git executable, otherwise resolved on PATH')
    parser.add_argument('--output-dir', required=True, type=Path, help='New evidence directory outside the client checkout')
    arguments = parser.parse_args()
    cmake, git = shutil.which(arguments.cmake), shutil.which(arguments.git)
    if not cmake or not git:
        parser.error('CMake and Git must be available through the supplied paths or PATH')
    output = arguments.output_dir.resolve()
    if output == ROOT or ROOT in output.parents:
        parser.error('--output-dir must be outside the client source checkout')
    output.mkdir(parents=True, exist_ok=False)
    temporary_root = Path(tempfile.gettempdir()).resolve()
    scratch = Path(tempfile.mkdtemp(prefix='telemetry-dependencies-', dir=temporary_root))
    results = []
    with (output / 'stdout.log').open('w', encoding='utf-8') as log:
        def report(text):
            print(text, flush=True)
            log.write(text + '\n')
            log.flush()

        try:
            contracts = Contracts(scratch, output, cmake, git)
            for name in ('missing', 'dirty', 'wrong_head', 'explicit', 'nonempty', 'legacy', 'unknown'):
                try:
                    evidence = getattr(contracts, name)()
                    results.append({'scenario': name, 'passed': True, 'evidence': evidence})
                    report(f'PASS {name}')
                except (AssertionError, OSError, subprocess.SubprocessError) as error:
                    results.append({'scenario': name, 'passed': False, 'error': str(error)})
                    report(f'FAIL {name}: {error}')
        except (AssertionError, OSError, subprocess.SubprocessError) as error:
            results.append({'scenario': 'fixture', 'passed': False, 'error': str(error)})
            report(f'FAIL fixture: {error}')
        finally:
            remove_scratch(scratch, temporary_root)
        passed = len(results) == 7 and all(result['passed'] for result in results)
        report(f'Dependency contracts: {sum(result["passed"] for result in results)}/7 passed')
        (output / 'summary.json').write_text(json.dumps({
            'passed': passed, 'helper_sha256': digest((ROOT / 'cmake/ThirdParty.cmake').read_bytes()),
            'cmake': cmake, 'git': git, 'scenarios': results,
        }, indent=2) + '\n', encoding='utf-8')
    return 0 if passed else 1


if __name__ == '__main__':
    sys.exit(main())
