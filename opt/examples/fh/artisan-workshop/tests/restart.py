"""Exercise the same on-disk library across multiple launches inside a fresh directory."""
from pathlib import Path
import tempfile,subprocess,shutil,os,json,sys
from contextlib import ExitStack
root=Path(__file__).resolve().parents[1]
engine=root.parents[3]
(root/'captures').mkdir(exist_ok=True)
def run(game,phase):
    env=dict(os.environ,ATELIER_VIEW=phase,ATELIER_TEST_SAVE="yes",SDL_AUDIODRIVER="dummy",CLOVE_NO_ERROR_SCREEN="1",CLOVE_SCREENSHOT_FRAME="9",CLOVE_SCREENSHOT=str(root/'captures'/f'{phase}.png'))
    result=subprocess.run([engine/'build/clove'],cwd=game,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=30)
    print(phase,result.stdout[-340:],flush=True)
    assert 'LIBRARY_OK' in result.stdout and result.returncode==0
with ExitStack() as stack:
    temp=stack.enter_context(tempfile.TemporaryDirectory())
    game=Path(temp)/'game'
    shutil.copytree(root/'game',game)
    for name in ['route','library']:
        shutil.copyfile(root/'tests'/f'{name}.fh',game/f'check_{name}.fh')
    main=game/'main.fh'
    main.write_text('include "check_route.fh"\ninclude "check_library.fh"\n'+main.read_text().replace('    return g;', '    testSaves(g,viewName);\n    return g;'))
    path=game/'library.json'
    if '--identity' in sys.argv:
        # Exercise the actual macOS PhysFS preference overlay in a disposable identity.
        support=Path.home()/'Library/Application Support'
        isolated=Path(stack.enter_context(tempfile.TemporaryDirectory(dir=support,prefix='Artisan-qa-')))
        lib=game/'library.fh'
        lib.write_text(lib.read_text().replace('os_getenv("CLOVE_SCREENSHOT")==null && !fs.setIdentity("Artisan Workshop"',f'!fs.setIdentity("{isolated.name}"'))
        path=isolated/'library.json'
    run(game,'write')
    assert len(json.loads(path.read_text())['works'])==3
    if '--extra' in sys.argv:
        sys.path.insert(0,str(root/'tools'))
        from build_levels import build
        workspace=Path(temp)
        shutil.copytree(root/'levels',workspace/'levels')
        shutil.copyfile(root/'tests/six.json',workspace/'levels/00-bud.json')
        build(workspace,sys.argv[sys.argv.index('--extra')+1])
        for name in ['atelier','grove','moth']:
            assert (game/f'models/{name}.glb').read_bytes()==(root/f'game/models/{name}.glb').read_bytes()
        run(game,'extension')
        run(game,'reopen')
        sys.exit(0)
    pictures=Path(temp)/'Pictures'
    pictures.mkdir()
    views=game/'views.fh'
    views.write_text(views.read_text().replace('love.filesystem.getHomeDirectory()',json.dumps(temp)))
    first=pictures/'Artisan Workshop - moth - 1.png'
    first.write_bytes(b'preserve me')
    run(game,'photo')
    assert first.read_bytes()==b'preserve me'
    exported=pictures/'Artisan Workshop - moth - 2.png'
    assert exported.read_bytes().startswith(b'\x89PNG')
    shutil.copyfile(exported,root/'captures/portrait.png')
    for phase in ['gallery','detail','bench','read']:
        run(game,phase)
    assert len(json.loads(path.read_text())['works'])==2
    remembered=json.loads(path.read_text())
    remembered.pop("musicRecall",None)
    remembered['vol'][2]=0
    path.write_text(json.dumps(remembered))
    run(game,'legacyMute')
    run(game,'recall')
    assert remembered['works']==json.loads(path.read_text())['works']
    path.write_text('{"truncated":')
    run(game,'corrupt')
    assert path.read_text()=='{"truncated":'
