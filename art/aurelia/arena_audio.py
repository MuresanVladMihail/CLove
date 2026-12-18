"""Small deterministic mono effects. Each voice sweeps from start Hz to end Hz."""

import math
import random
import struct
import wave
from pathlib import Path

SAMPLE_RATE = 24000
VOICES = {
    # seconds, attack frequency, tail frequency, noise mix, peak
    "riveter": (0.092, 480, 64, 0.48, 0.53),
    "arc": (0.27, 1540, 130, 0.09, 0.3),
    "bolt": (0.12, 735, 180, 0.14, 0.13),
    "shell": (0.12, 225, 85, 0.58, 0.38),
    "shield": (0.22, 590, 1200, 0.04, 0.23),
    "break": (0.55, 1260, 42, 0.37, 0.44),
    "restore": (0.43, 330, 880, 0.01, 0.19),
    "pulse": (0.3, 93, 46, 0.01, 0.4),
    "mag": (0.28, 132, 294, 0.59, 0.25),
    "charge": (0.35, 285, 710, 0.09, 0.12),
    "jam": (0.33, 225, 80, 0.16, 0.29),
}


def write(name, duration, start, end, noise, peak):
    rng = random.Random(name)
    count = int(duration * SAMPLE_RATE)
    data = bytearray()
    for i in range(count):
        t = i / count
        phase = math.tau * duration * (start * t + (end - start) * t * t / 2)
        voice = 0.71 * math.sin(phase) + 0.29 * math.sin(phase * 2.03)
        signal = (1 - noise) * voice + noise * rng.uniform(-1, 1)
        gain = min(1, i / 32) * (1 - t) ** 2 * peak
        data.extend(struct.pack("<h", round(signal * gain * 32767)))
    with wave.open(str(Path(__file__).resolve().parents[2] / "opt/examples/fh/aurelia/audio" / f"duel_{name}.wav"), "wb") as file:
        file.setparams((1, 2, SAMPLE_RATE, 0, "NONE", "NONE"))
        file.writeframes(data)


if __name__ == "__main__":
    for key, params in VOICES.items():
        write(key, *params)
