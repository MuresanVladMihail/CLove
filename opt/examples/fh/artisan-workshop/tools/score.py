"""Vals de arțar / Maple Waltz. An original through-arranged loop for Artisan Workshop.

Run from anywhere using Python 3 and NumPy. No external patches, MIDI or samples.
One row is a bar of 3/4. The right hand moves between felt piano and nylon.
The tune's rising third and sixth return over different bass notes. The cello
answers in the lower octave. The last suspended dominant leads back into bar 1.
"""
import math
from pathlib import Path
import wave
import numpy as np

RATE = 32000
TAU = math.tau
rng = np.random.default_rng(41386)
# Bass, three inner notes, four-note right hand at most, cello, dynamics.
# Numbers in the tune give the eighth-note offset. Flats are written b.
BARS = [
    # Prelude
    ('D2 A2 E3 F#3', '3A4 5E4', '-', .74),
    ('G2 D3 F#3 B3', '0F#4 3D4', '-', .72),
    ('F#2 A2 D3 A3', '2A3 4D4', '-', .71),
    ('A2 E3 G3 D4', '0E4', '-', .62),
    # A. Bright, then a soft descent
    ('D2 A2 E3 C#4', '0F#4 3A4 4D5', '-', .93),
    ('B2 F#3 A3 D4', '0C#5 2B4 5A4', '-', .91),
    ('G2 D3 G3 B3', '0B4 3A4 4F#4', 'D3', .83),
    ('F#2 A2 D3 E3', '0A4', 'D3', .76),
    ('E2 B2 D3 G3', '0G4 3B4 4E5', 'E3', .92),
    ('A2 E3 G3 C#4', '0D5 2C#5 4B4', 'G3', .89),
    ('D2 A2 D3 F#3', '0A4 3F#4 4E4', 'F#3', .74),
    ('A2 E3 G3 C#4', '2E4', 'E3', .61),
    # A' in the plucked voice, turning toward B minor
    ('D2 A2 D3 E3', '0F#4 3A4 4D5', 'D3', .87),
    ('C#3 E3 A3 C#4', '0E5 3C#5 5A4', '-', .89),
    ('B2 F#3 A3 D4', '0B4 2F#4 4D4', 'F#3', .81),
    ('A2 D3 F#3 B3', '0E4 3F#4', 'A3', .74),
    ('G2 D3 F#3 B3', '0D5 3B4 4A4', 'B3', .93),
    ('E2 B2 G3 D4', '0G4 2F#4 4E4', 'G3', .85),
    ('F#2 C#3 F#3 B3', '0C#4 3F#4 5B4', 'F#3', .74),
    ('F#2 C#3 E3 A#3', '0A#4', 'C#3', .63),
    # B. Walking bass with a breath before the borrowed C major harmony
    ('B2 F#3 A3 D4', '0B4 2D5 3C#5 4B4', 'B3', .89),
    ('A2 C#3 F#3 A3', '0A4 3F#4', 'C#4', .87),
    ('G2 D3 G3 B3', '0G4 2B4 3A4 4G4', 'D4', .82),
    ('F#2 A2 D3 A3', '0F#4 3E4', 'A3', .76),
    ('E2 B2 D3 G3', '0E4 4B3', 'G3', .71),
    ('D2 B2 F#3 B3', '0D4', 'F#3', .63),
    ('C2 G2 E3 B3', '2G4 4B4', 'E3', .80),
    ('A2 E3 G3 D4', '0A4 3E4 4C#4', 'G3', .75),
    # A short reply in the left hand
    ('E2 B2 D3 G3', '0B3 3E4 5G4', 'E3', .76),
    ('F#2 A2 D3 A3', '0F#4 3D4', 'F#3', .78),
    ('G2 D3 F#3 B3', '0B4 3A4 4G4', 'G3', .91),
    ('A2 E3 G3 C#4', '0E4', 'A3', .70),
    # A'' with the upper neighbour and a longer cadence
    ('D2 A2 E3 C#4', '0F#4 3A4 4D5', 'A3', .96),
    ('B2 F#3 A3 D4', '0C#5 2B4 4A4 5B4', 'F#3', .91),
    ('G2 D3 F#3 B3', '0D5 3B4 4A4', 'G3', .92),
    ('F#2 A2 D3 E3', '0F#4 4A4', 'A3', .82),
    ('E2 B2 D3 G3', '0G4 3B4 4E5', 'B3', .98),
    ('A2 E3 G3 C#4', '0D5 2C#5 5B4', 'A3', .91),
    ('D2 A2 D3 F#3', '0A4 3F#4 4E4', 'F#3', .80),
    ('D2 A2 E3 F#3', '0D4', 'D3', .69),
    # Coda, piano falling away
    ('F#2 A2 D3 A3', '2A3 4D4', '-', .72),
    ('G2 D3 F#3 B3', '0B4 3A4 4F#4', '-', .76),
    ('E2 B2 G3 D4', '0G4 3D4', '-', .65),
    ('A2 E3 G3 D4', '0E4 3C#4', '-', .60),
]
# Sway, ritardando at phrase endings. Keep the loop exactly 120 seconds.
weight = np.array([1.13 if i in (3, 11, 19, 27, 31, 39, 43)
                   else 1 + .022 * math.sin(i * 1.8) for i in range(len(BARS))])
beats = np.outer(weight, [1.035, .955, 1.01]).ravel()
positions = np.r_[0., beats.cumsum()] * 120 / beats.sum()
N = 120 * RATE
room = np.zeros((2, N))
uniform = rng.uniform

def time(bar, beat):
    return float(np.interp(bar*3 + beat, np.arange(len(positions)), positions))

def freq(note):
    n = 12*(1+int(note[-1])) + {'C':0,'D':2,'E':4,'F':5,'G':7,'A':9,'B':11}[note[0]]
    n += note.count('#') - note.count('b')
    return 440 * 2**((n-69)/12)

def place(start, signal, pan, gain):
    """Wrap note releases and early reflections through the first downbeat."""
    i = round(start * RATE) % N
    k = min(N-i, len(signal))
    for ch, level in enumerate((math.sqrt(1-pan), math.sqrt(1+pan))):
        room[ch,i:i+k] += signal[:k] * (gain*level)
        if k<len(signal):
            room[ch,:len(signal)-k] += signal[k:] * (gain*level)

def noise(t, rate):
    points = int(t[-1]*rate)+2
    return np.interp(t*rate, np.arange(points), rng.normal(size=points))

def play(start, note, duration, level, voice):
    f = freq(note)
    start += uniform(-.014,.016)
    level *= uniform(.94,1.055)
    cello = voice=='c'
    nylon = voice=='n'
    release = .12 if cello else .097
    t = np.arange(int(RATE*(duration+release*7))) / RATE
    if cello:
        # A low bow with a delayed, uneven vibrato and moderate bow noise.
        vib = np.sin(TAU*(uniform(4.4,5.1)*t + .085*np.sin(9*t)))
        phase = TAU*f*(t + .00033*vib*(1-np.exp(-2.3*t))
                       + .00017*np.sin(5.4*t) - .0006*(1-np.exp(-11*t)))
        y = np.zeros_like(t)
        for k, amp in enumerate([1,.66,.42,.29,.12,.17,.13,.06,.085,.055,.033,.031],1):
            y += amp*np.sin(k*phase+uniform(-3,3))*(1+.07*noise(t,6))
        y += .024*noise(t,3400)
        y *= (1-np.exp(-5*t))**2 * (.83+.12*np.sin(2.1*t)+.035*noise(t,6))
        y *= np.exp(-np.maximum(0,t-duration+.33)*4.7)
        y *= np.minimum(1,(t[-1]-t)*10)
        place(start-.075,y,.30,level)
        return
    # Plucked strings versus a pair of steel strings under soft felt.
    # Position excites a different series of partials for each articulation.
    contact = uniform(.165,.23) if nylon else uniform(.121,.168)
    stiffness = .000042 if nylon else .000145+.00017*(f/450)**2
    rate = .75+.0025*f if nylon else .43+.00162*f
    attack = .0017 if nylon else .003
    phase = TAU*f*(t + (.00024 if nylon else .00013)*(1-np.exp(-28*t)))
    pair = uniform(.00095,.0021)
    y = np.zeros_like(t)
    for k in range(1, min(18,int(6200/f))+1):
        harmonic = k*math.sqrt((1+stiffness*k*k)/(1+stiffness))
        amp = math.sin(math.pi*k*contact) / (math.sin(math.pi*contact)*k**(1.64 if nylon else 2.12))
        amp *= uniform(.84,1.12) * (1 if k==1 else (.54+.58*level))
        # Fixed, broad body resonances bring out different notes across the register.
        hz = f*harmonic
        amp *= .83 + .28*math.exp(-((hz-190)/32)**2) + .13*math.exp(-((hz-435)/88)**2)
        theta = harmonic*phase + (k-1)*.52*math.sin(1.34*k+f*.029)
        osc = np.sin(theta)
        if not nylon:
            osc = .64*osc + .36*np.sin(theta*(1+pair))
        decay = rate + (k-1)*(.59 if nylon else .38)
        bloom = 1+.17*math.sin(k*1.6+f*.041)
        y += amp*osc*(.58*np.exp(-decay*t)+.42*np.exp(-(decay+3.1)*t))*bloom
        # A felt hammer lights up high partials briefly, then leaves the
        # coupled low modes ringing. The two strings decay at different rates.
        if not nylon:
            h=t[:int(.23*RATE)]
            y[:len(h)] += amp*osc[:len(h)]*(.2+.63*k)*np.exp(-(17+2*k)*h)
    y *= (1-np.exp(-t/attack)) * np.exp(-np.maximum(0,t-duration)/release)
    # A short, damped soundboard response to each finger or hammer.
    h = t[:int(.093*RATE)]
    thud = sum(np.sin(TAU*r*h)*np.exp(-h*decay) for r,decay in [(122,53),(226,67),(419,98)])
    y[:len(h)] += (1-np.exp(-900*h))*(.14*thud+(.11 if nylon else .086)*noise(h,5000)*np.exp(-64*h))
    pan = (-.29 if nylon else .05) + .085*math.log2(f/260) + uniform(-.04,.04)
    if note=="G4": level*=.76
    place(start, y, pan, level*(1 if nylon else .92))

# Inner voices. Triples give eighth-note position, chord index, relative strength.
PATTERNS = [
    [(1,1,.25),(2,2,.29),(4,3,.24)],
    [(2,1,.29),(2.09,3,.24),(5,2,.18)],
    [(1,1,.28),(2,2,.23),(3,3,.22),(5,1,.17)],
    [(2,2,.24),(2.12,3,.22)],
    [(1,1,.19),(3,2,.25),(4,3,.22),(5,2,.18)],
    [(2,1,.24),(2.13,2,.21),(4,3,.20)],
]

def perform():
    for i,(chord,melody,bowed,dyn) in enumerate(BARS):
        voices = chord.split()
        guitar = 12<=i<20 or 28<=i<32 or i>=40
        start = time(i,0)
        end = time(i,3)
        play(start,voices[0],end-start-.05,.51*dyn,'p')
        pattern = (0,1,2,3,4,0,5,3)[i%8]
        if i in (3,11,19,25,31,39,43): pattern=3
        for eighth,k,amp in PATTERNS[pattern]:
            at = time(i,eighth/2)
            play(at,voices[k],end-at+.11,amp*dyn*1.29,'p' if guitar else 'n')
        if bowed!='-':
            play(start,bowed,end-start+.16,dyn*(.13 if 20<=i<32 else .096),'c')
        notes=melody.split()
        for j,s in enumerate(notes):
            offset=int(s[0])
            at = time(i,offset/2)+.026
            nxt = time(i,int(notes[j+1][0])/2) if j+1<len(notes) else end
            dur = nxt-at+uniform(.12,.26)
            accent = 1 if offset==0 else .84 if offset%2==0 else .72
            play(at,s[1:],dur,.82*dyn*accent,'n' if guitar else 'p')
        if i in (6,10,14,23,30,34,38):
            # A quiet, broken third below the lead.
            play(start+.085, {6:'G4',10:'F#4',14:'D4',23:'D4',30:'G4',34:'B4',38:'F#4'}[i],
                 1.14,.28*dyn,'p' if guitar else 'n')

def render():
    perform()
    # Diffuse room, predelay and discrete lateral reflections. Circular
    # convolution keeps the reverberation of the final bar across the seam.
    hz=np.fft.rfftfreq(N,1/RATE)
    eq=(1-np.exp(-(hz/48)**4))/(1+(hz/6000)**4)
    t=np.arange(3*RATE)/RATE
    mono=np.fft.rfft(room.mean(axis=0))
    for ch in range(2):
        impulse = rng.normal(size=len(t))*np.exp(-4.3*t)*np.clip((t-.027)/.045,0,1)
        impulse *= .39/np.linalg.norm(impulse)
        for dt,gain in ((.013,.105),(.021,.088),(.032,.077),(.051,.064),(.076,.036)):
            impulse[round((dt+uniform(-.003,.003))*RATE)] += gain
        ir=np.fft.rfft(impulse,N)/(1+(hz/2900)**2)
        wet=mono*ir
        room[ch]=np.fft.irfft((np.fft.rfft(room[ch])+wet)*eq)
    # Ease the few louder attacks back into the ensemble with a stereo-linked
    # gain ride. Wrap the control signal too, so no room tails are gated.
    energy = np.mean(room.reshape(2,-1,RATE//100)**2,axis=2).max(axis=0)**.5
    ceiling = np.sqrt((room**2).mean())*2.15
    trim = np.minimum(1, ceiling/np.maximum(energy,1e-8))
    trim = np.minimum.reduce([np.roll(trim, offset) for offset in range(-10,14)])
    shape=np.hanning(19)
    trim = np.convolve(np.pad(trim,9,mode="wrap"),shape/shape.sum(),"valid")
    room[:] *= np.interp(np.arange(N),np.arange(len(trim))*RATE/100,trim,period=N)
    # Soft peak rounding. TPDF dither before 16-bit quantization.
    signal=np.tanh(room*.99/abs(room).max())
    signal *= min(.76/abs(signal).max(), .079/np.sqrt((signal**2).mean()))
    dither=rng.random(signal.shape)-rng.random(signal.shape)
    pcm=np.rint(signal*32767+dither).astype('<i2')
    db=lambda x: round(20*np.log10(x),2)
    rms=lambda x: np.sqrt(np.mean(x*x,axis=-1))
    print("seconds",N/RATE,"peak",db(abs(signal).max()),"RMS",db(np.sqrt((signal**2).mean())),
          "loudest 50ms",db(rms(signal.reshape(-1,RATE//20)).max()))
    print("boundary step",np.abs(pcm[:,0]-pcm[:,-1]),"correlation",np.corrcoef(signal)[0,1])
    path=Path(__file__).resolve().parents[1]/'game/sound/atelier.wav'
    with wave.open(str(path),'wb') as out:
        out.setparams((2,2,RATE,N,'NONE',''))
        out.writeframes(pcm.T.tobytes())

if __name__=='__main__':
    render()
