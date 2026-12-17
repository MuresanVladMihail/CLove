"""Small deterministic mono effects. Each voice sweeps from start Hz to end Hz."""
import math
import random
import struct
import wave
from pathlib import Path

SAMPLE_RATE = 24000
VOICES = {
    # seconds, attack frequency, tail frequency, noise mix, peak
    "riveter": (.092, 480, 64, .48, .53),
    "arc": (.27, 1540, 130, .09, .3),
    "bolt": (.12, 735, 180, .14, .13),
    "shell": (.12, 225, 85, .58, .38),
    "shield": (.22, 590, 1200, .04, .23),
    "break": (.55, 1260, 42, .37, .44),
    "restore": (.43, 330, 880, .01, .19),
    "pulse": (.3, 93, 46, .01, .4),
    "mag": (.28, 132, 294, .59, .25),
    "charge": (.35, 285, 710, .09, .12),
    "jam": (.33, 225, 80, .16, .29),
}


def write(name, duration, start, end, noise, peak):
    rng = random.Random(name)
    count = int(duration * SAMPLE_RATE)
    data = bytearray()
    for i in range(count):
        t = i / count
        phase = math.tau * duration * (start * t + (end - start) * t * t / 2)
        voice = .71 * math.sin(phase) + .29 * math.sin(phase * 2.03)
        signal = (1 - noise) * voice + noise * rng.uniform(-1, 1)
        gain = min(1, i / 32) * (1 - t) ** 2 * peak
        data.extend(struct.pack("<h", round(signal * gain * 32767)))
    with wave.open(str(Path(__file__).with_name(f"duel_{name}.wav")), "wb") as file:
        file.setparams((1, 2, SAMPLE_RATE, 0, "NONE", "NONE"))
        file.writeframes(data)


if __name__ == "__main__":
    for key, params in VOICES.items():
        write(key, *params)
