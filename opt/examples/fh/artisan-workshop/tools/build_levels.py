"""Generate an entire validated catalog in isolation, then publish its assets."""
import json, os, shutil, subprocess, sys, tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[1]
def build(root,cli):
    cli=Path(cli).expanduser().resolve()
    if not cli.is_file():
        raise SystemExit('Pass sculta.mjs as an argument or set SCULTA_CLI')
    with tempfile.TemporaryDirectory() as work:
        dest=Path(work)
        for folder in ('art','game/models','game/art'):
            (dest/folder).mkdir(parents=True)
        shutil.copytree(root/'levels',dest/'levels')
        for module,extra in [('model',[cli]),('finish',[]),('ui',[])]:
            subprocess.run([sys.executable,'-B',Path(__file__).with_name(module+'.py').resolve(),*extra],
                           cwd=dest,check=True)
        patterns=json.loads((dest/'game/patterns.json').read_text())
        for pattern in patterns:
            name=pattern['id']
            if (dest/f'art/{name}.log').read_text().count('WT=ok NM=0 B=0')!=7:
                raise ValueError('Invalid solid '+name)
        for key in json.loads((dest/'game/sizes.json').read_text()):
            if not (dest/f'game/art/{key}.png').is_file(): raise ValueError('Missing image '+key)
        for folder in ('art','game'):
            shutil.copytree(dest/folder, root/folder, dirs_exist_ok=True)
        print(f"Built {len(patterns)} patterns")
if __name__=='__main__':
    build(root,sys.argv[1] if len(sys.argv)>1 else os.environ.get('SCULTA_CLI',''))
