"""Generate periodic room tone and gesture-driven foley. The score lives in score.py."""
from pathlib import Path
import numpy as np
import wave

RATE = 32000
OUT = Path(__file__).resolve().parents[1] / 'game/sound'
rng = np.random.default_rng(358)


def write(name, signal, rms, headroom=.72):
    signal -= signal.mean(axis=0)
    signal *= min(rms/np.sqrt(np.mean(signal**2)), headroom/np.max(np.abs(signal)))
    with wave.open(str(OUT / (name+'.wav')), 'wb') as f:
        f.setparams((1 if signal.ndim == 1 else 2, 2, RATE, len(signal), 'NONE', ''))
        f.writeframes(np.rint(signal * 32767).astype('<i2').tobytes())


def band(n, centre, width):
    """Octave bandwidth. FFT shaping makes the texture cyclic without a seam fade."""
    hz = np.fft.rfftfreq(n, 1/RATE)
    response = np.exp(-.5 * (np.log2(np.maximum(1e-4,hz)/centre)/width)**2)
    response[0] = 0
    data = np.fft.irfft(np.fft.rfft(rng.normal(size=n))*response, n)
    return data/data.std()


def drift(n, knots):
    control = rng.uniform(-1,1,knots)
    u = np.arange(n) * knots / n
    i = u.astype(int)
    return control[i]+(control[(i+1)%knots]-control[i])*(.5-.5*np.cos((u-i)*np.pi))


def grain(n, brush):
    # Sparse individual catches over a denser bed of fibres.
    hits = np.zeros(n)
    idx = rng.integers(0,n,int(n*(.012 if brush else .063)))
    hits[idx] = rng.normal(size=len(idx))*(.5+.45*drift(n,62)[idx])
    t = np.arange(330)/RATE
    pulse = np.exp(-t*(620 if brush else 1350))*np.sin(t*(4100 if brush else 11900))
    sound = np.fft.irfft(np.fft.rfft(hits)*np.fft.rfft(pulse,n),n)
    return sound/sound.std()


def friction(brush):
    n = RATE * 4
    if brush:
        body = band(n,435,.73) + .58*band(n,1220,.63) + .17*band(n,3600,.55)
        detail = .20*grain(n,True)
    else:
        body = band(n,850,.96) + .66*band(n,2450,.72) + .19*band(n,6100,.49)
        detail = .32*grain(n,False)
    bed = body * (1+.10*drift(n,41)+.09*drift(n,316)) + detail
    base = 'brush' if brush else 'sand'
    write(base+'Loop', bed.copy(), .088 if brush else .10)
    for i in range(3):
        length = (.26 if brush else .155)+i*.017
        u = np.arange(round(length*RATE))/(length*RATE)
        # One quiet contact at touch-down. Continuous texture takes over in motion.
        env = np.sin(np.pi * u**(.65 if brush else .55))**1.7
        first = int((.31+i*1.1)*RATE)
        write(base+str(i), bed[first:first+len(u)]*env, .071 if brush else .067)


def lid():
    # Short, inharmonic panel modes underneath the recorded contact, not a reward tone.
    n=int(.26*RATE)
    t=np.arange(n)/RATE
    impulse=np.zeros_like(t)
    for freq, strength, decay in [(141,.8,.049),(238,1,.034),(367,.64,.029),
                                   (590,.34,.022),(852,.24,.016),(1433,.14,.012)]:
        impulse+=strength*np.exp(-t/decay)*np.sin(2*np.pi*freq*t)
    impulse+=.34*band(n,670,1.1)*np.exp(-t/.031)
    impulse*=(1-np.exp(-t/.0014))*np.clip((t[-1]-t)/.036,0,1)
    write('lid',impulse,.066)


def room():
    # A distant air current with narrow window resonances and diffuse stereo sides.
    n = 23*RATE
    shared = (.68*band(n,164,.57)+.26*band(n,326,.29)+.17*band(n,805,.93))
    shared *= 1+.17*drift(n,11)+.09*drift(n,29)
    def side():
        return (.36*band(n,252,.71)+.11*band(n,1570,.75))*(1+.18*drift(n,14))
    write('air',np.column_stack((shared+side(),shared+side())),.023)


if __name__ == '__main__':
    friction(False)
    friction(True)
    room()
    lid()
