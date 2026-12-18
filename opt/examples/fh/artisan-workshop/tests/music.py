"""Record only the game's actual SDL bus to a disposable disk device. No mic or system sound."""
from pathlib import Path
import array, os, re, shutil, subprocess, sys, tempfile, wave, math

root=Path(__file__).resolve().parents[1]
engine=root.parents[3]
(root/'captures').mkdir(exist_ok=True)
mode="wrap" if "--wrap" in sys.argv else "demo"
with tempfile.TemporaryDirectory() as temp:
    game=Path(temp)/"game"
    shutil.copytree(root/"game",game)
    for name in ('music','route'):
        shutil.copyfile(root/'tests'/f'{name}.fh',game/f'{name}.fh')
    main=game/'main.fh'
    main.write_text('include "route.fh"\ninclude "music.fh"\n'+main.read_text().replace(
        '    return g;', '    musicTest(g);\n    return g;').replace(
        '    if (g.hold!="")', '    musicFrame(g);\n    if (g.hold!="")'))
    raw=Path(temp)/'bus.raw'
    env=dict(os.environ,ATELIER_VIEW=mode,SDL_AUDIO_DRIVER='disk',SDL_AUDIODRIVER='disk',
        SDL_AUDIO_DISK_OUTPUT_FILE=str(raw),CLOVE_NO_ERROR_SCREEN="1",
        CLOVE_SCREENSHOT_FRAME="100000",CLOVE_SCREENSHOT=str(Path(temp)/'end.png'))
    r=subprocess.run([engine/'build/clove'],cwd=game,env=env,stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,text=True,timeout=44)
    print(r.stdout,flush=True)
    assert 'MUSIC_OK' in r.stdout and not r.returncode
    fmt,channels,rate=re.search(r'format=(\w+) channels=(\d+) freq=(\d+)',r.stdout).groups()
    rate=int(rate)
    assert channels=='2' and fmt in ('F32LE','F32','S16LE','S16')
    samples=array.array('f' if 'F32' in fmt else 'h',raw.read_bytes())
    if samples.typecode=='h': samples=array.array('f',(x/32768 for x in samples))
    peak=max(map(abs,samples))
    assert 0.001<peak<.98,peak
    print('Duration, seconds',len(samples)/(rate*2),'Peak dBFS',20*math.log10(peak))
    if mode=='demo':
        # Trim device startup silence and give the excerpt short fades and playback gain.
        index=next(i for i,v in enumerate(samples) if abs(v)>0.0001)
        samples=samples[max(0,index//2-100)*2:]
        gain=.77/peak
        pcm=array.array('h',(round(v*32767*gain*min(1,i/(.1*rate),(len(samples)-i)/(2.4*rate)))
                            for i,v in enumerate(samples)))
        with wave.open(str(root/'captures/atelier-mix.wav'),'wb') as out:
            out.setparams((2,2,rate,len(pcm)//2,'NONE',''))
            out.writeframes(pcm.tobytes())
