"""Re-link only the CLove SDL test hook. Keep the release executable and game intact."""
import os, shlex, shutil, tempfile, subprocess
from pathlib import Path
root = Path(__file__).resolve().parents[1]
engine=root.parents[3]
(root/'captures').mkdir(exist_ok=True)
build = engine/'build'
target=build/'CMakeFiles/clove.dir'
flags=[]
for row in (target/'flags.make').read_text().splitlines():
    if row.startswith(('C_DEFINES =','C_INCLUDES =','C_FLAGS =')):
        flags.extend(shlex.split(row.split('=',1)[1]))
link=shlex.split((target/'link.txt').read_text())
with tempfile.TemporaryDirectory() as work:
    work=Path(work)
    obj=str(work/'activity.o')
    shim=str(work/'events.o')
    exe=str(work/'atelier-test')
    for path,o in [(engine/'src/fh_mainactivity.c',obj),(root/'tests/events.c',shim)]:
        subprocess.run([link[0],*flags,'-DCLOVE_TEST_INPUT','-c',path,'-o',o],cwd=build,check=True)
    pos=link.index('CMakeFiles/clove.dir/src/fh_mainactivity.c.o')
    link[pos:pos+1]=[obj,shim]
    link[link.index('-o')+1]=exe
    subprocess.run(link,cwd=build,check=True)
    game=work/'game'
    shutil.copytree(root/'game',game)
    src=game/'main.fh'
    src.write_text(src.read_text().replace('fn love_draw(g) {','''fn love_draw(g) {
    # SDL dispatch runs after presentation. Test the first frame after dispatch.
    if (g.dispatched==true) {
    assert(g.stage=="fit", "Creative mode via SDL");
    let parts=g.doc_data.pieces;
    assert(parts[1].slot==0 && parts[1].tone[0]==67, "Drag and stain via SDL");
    assert(parts[0].slot==1 && parts[0].turn==2, "Rotate and tap via SDL");
    println("SDL_OK");
    }
    g.dispatched=true;'''))
    env=dict(os.environ,SDL_AUDIODRIVER='dummy',CLOVE_NO_ERROR_SCREEN='1',
             CLOVE_SCREENSHOT_FRAME='26',CLOVE_SCREENSHOT=str(root/'captures/sdl.png'))
    r=subprocess.run([exe],cwd=game,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=30)
    print(r.stdout)
    assert r.returncode==0 and 'SDL_OK' in r.stdout
