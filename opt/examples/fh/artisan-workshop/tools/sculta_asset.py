"""One strict export path for all workshop solids, without machine-specific timings."""
from pathlib import Path
import re
import subprocess


def evaluate(cli, stem):
    name = Path('art') / stem
    result = subprocess.run([
        'node', cli, 'eval', '--strict', '--scene', '--pivot', 'origin',
        '--out', name.with_suffix('.glb'), '--render', name.with_suffix('.png'),
        '--draw', name.with_suffix('.svg'), name.with_suffix('.sculta')
    ], text=True, stdout=subprocess.PIPE)
    report = re.sub(r'^OK \[[^]]+ms\] ', 'OK ', result.stdout)
    name.with_suffix('.log').write_text(report)
    if result.returncode:
        print(report)
        result.check_returncode()
