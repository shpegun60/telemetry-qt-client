#!/usr/bin/env python3
"""The program configures without a CMake warning.

A library's change can make CMake warn in the client alone - a Qt module the
library finds in its own directory, a script Qt reads as no library - and a
build that writes its configuration to a log shows it to nobody. This
configures the build directory again, which changes nothing in it, and fails on
any warning. MIT."""
import argparse
import re
import subprocess
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'third-party/telemetry-ux/tests/support'))
import own_names


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cmake', default='cmake')
    parser.add_argument('--build', type=Path, required=True)
    arguments = parser.parse_args()
    result = subprocess.run([arguments.cmake, str(arguments.build)], stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, timeout=600)
    text = result.stdout.decode('utf-8', errors='replace')
    if result.returncode:
        sys.exit('configuring failed:\n' + text[-4000:])
    warnings = re.findall(r'^CMake (?:Deprecation )?Warning.*?(?=^\S|\Z)', text, re.M | re.S)
    if warnings:
        sys.exit(f'{len(warnings)} CMake warnings:\n' + '\n'.join(warnings)[:6000])
    print('PASS: configured without a warning')


if __name__ == '__main__':
    main()
