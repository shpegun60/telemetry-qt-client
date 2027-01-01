"""Layouts saved with a panel the program no longer has still open. MIT.

    python tests/check_retired_panels.py --client <checks program> --output-dir <new directory>

Each layout in workspace/saved-with-own-panel/ was saved by the program while it
had "Your own panel" (example.own): closed, a tab in front, a tab behind another,
docked by itself, floating by itself, beside Batch and as a tab of it. A copy is
the Measure and the Diagnose arrangement of a program started for it, once
without a project and once in one. Standard library only.
"""
import argparse
import shutil
import subprocess
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'third-party/telemetry-ux/tests/support'))
import own_names

RETIRED = 'example.own'
SAVED = Path(__file__).resolve().parent / 'workspace' / 'saved-with-own-panel'


def run(command: list, log: Path) -> bool:
    completed = subprocess.run([str(part) for part in command], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                               text=True, encoding='utf-8', errors='replace', timeout=120)
    log.write_text(completed.stdout, encoding='utf-8')
    if completed.returncode:
        print(completed.stdout, end='')
    return completed.returncode == 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--client', type=Path, required=True)
    parser.add_argument('--output-dir', type=Path, required=True)
    arguments = parser.parse_args()
    client, output = arguments.client.resolve(), arguments.output_dir.resolve()
    workspace = Path(__file__).resolve().parents[2]
    if (not client.is_file() or output.exists() or arguments.output_dir.is_symlink() or
            output == workspace or workspace in output.parents):
        parser.error('Supply an existing executable and a new directory outside the source workspace')
    output.mkdir(parents=True)
    layouts = sorted(SAVED.glob('*.json'))
    passed = []
    for saved in layouts:
        for project in (False, True):
            name = f'{saved.stem}{" in a project" if project else ""}'
            folder = output / name.replace(' ', '-')
            folder.mkdir()
            command = [client, '--settings-file', folder / 'settings.ini']
            layout = folder / 'layout.json'
            command += ['--layout-file', layout]
            if project:
                command += ['--project', folder / 'project' / 'project.tproj']
                layout = folder / 'project' / '.telemetry' / 'layout.json'
                # Its first start makes the project; the layout goes in then.
                if not run([*command, '--expect-layout', 'default'], folder / 'made.log'):
                    passed.append(False)
                    print(f'FAIL       {name}: no project to put it in')
                    continue
            shutil.copyfile(saved, layout)
            shutil.copyfile(saved, layout.with_name(layout.name + '.diagnose'))
            ok = run([*command, '--retired-panel-check', saved, '--retired-panel', RETIRED], folder / 'opened.log')
            passed.append(ok)
            print(f'{"PASS" if ok else "FAIL":10} {name}')
    print(f'{sum(passed)} of {len(passed)} layouts saved with {RETIRED} opened as they were, without it')
    return 0 if len(layouts) == 7 and all(passed) else 1


if __name__ == '__main__':
    sys.exit(main())
