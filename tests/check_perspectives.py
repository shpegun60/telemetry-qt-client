"""Native window processes verify saved perspectives without user settings. MIT."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'third-party/telemetry-ux/tests/support'))
import own_names

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--client', type=Path, required=True)
parser.add_argument('--output-dir', type=Path, required=True)
args = parser.parse_args()
client = args.client.resolve()
output = args.output_dir.resolve()
workspace = Path(__file__).resolve().parents[2]
if (not client.is_file() or output.exists() or args.output_dir.is_symlink() or
        output == workspace or workspace in output.parents):
    parser.error('Supply an existing executable and a new directory outside the source workspace')
output.mkdir(parents=True)
results = []
project = output / 'project'
project_file = project / 'project.tproj'
for name, mode in [('runtime', ['--perspectives-check']), ('restart', ['--expect-perspective', 'files']),
                   ('another-workspace', ['--expect-layout', 'default']),
                   ('empty-selected', ['--expect-perspective-fallback', 'files']),
                   ('corrupt-selected', ['--expect-perspective-fallback', 'files'])]:
    if name in ('empty-selected', 'corrupt-selected'):
        (project / '.telemetry' / 'layout.json.files').write_bytes(b'' if name == 'empty-selected' else b'{ not json')
    command = [str(client), *mode, '--layout-file', str(output / 'workspace.json'),
               '--settings-file', str(output / 'settings.ini')]
    if name == 'another-workspace':
        command[command.index('--layout-file') + 1] = str(output / 'another-workspace.json')
    else:
        command += ['--project', str(project_file)]
    completed = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                               text=True, timeout=120)
    (output / f'{name}.log').write_text(completed.stdout, encoding='utf-8')
    results.append({'name': name, 'command': command, 'exitCode': completed.returncode})
    if completed.returncode:
        print(completed.stdout, end='')
        break
summary = {'passed': len(results) == 5 and all(item['exitCode'] == 0 for item in results),
           'clientSha256': hashlib.sha256(client.read_bytes()).hexdigest(), 'runs': results,
           'scope': 'Native localhost session and temporary settings/layout files; no hardware or human usability claim'}
(output / 'summary.json').write_text(json.dumps(summary, indent=2), encoding='utf-8')
print(json.dumps(summary))
sys.exit(0 if summary['passed'] else 1)
