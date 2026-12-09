"""Bake the Cutter's two-stage ignition cue to stereo PCM for desktop and Vita."""
from array import array
from math import exp, pi, sin
from pathlib import Path
from random import Random
import sys
import wave

RATE = 48000
CUE_SECONDS = 1.36
ROOT = Path(__file__).resolve().parents[1]


def envelope(t, rise, fall, duration):
    return min(1.0, max(0.0, t / rise), max(0.0, (duration - t) / fall))


def samples():
    random = Random(1977)
    noise = phase = turbine = 0.0
    pcm = array("h")
    for frame in range(round(RATE * CUE_SECONDS)):
        t = frame / RATE
        noise += (random.uniform(-1, 1) - noise) * .11
        ignition = max(0, t - .16)
        power = 1.0 - exp(-ignition * 3.7)
        phase += 2 * pi * (35 + 59 * power) / RATE
        turbine += 2 * pi * (143 + 330 * power) / RATE
        motor = power * (.52 * sin(phase) + .17 * sin(2 * phase) + .05 * sin(3 * phase))
        whine = power * (.105 * sin(turbine) + .038 * sin(2 * turbine))
        air = noise * power * .27
        relay = .10 * envelope(t, .003, .13, .14) * (noise + .57 * sin(2 * pi * 115 * t))
        pulse = envelope(t, .015, .42, CUE_SECONDS) * (motor + air + relay)
        for channel in (.92, 1.0):
            pcm.append(int(21800 * max(-1, min(1, pulse + channel * whine *
                                                 envelope(t, .06, .46, CUE_SECONDS)))))
    if sys.byteorder == "big":
        pcm.byteswap()
    return pcm


if __name__ == "__main__":
    with wave.open(str(ROOT / "assets" / "cutter-engine.wav"), "wb") as track:
        track.setparams((2, 2, RATE, 0, "NONE", "not compressed"))
        track.writeframes(samples())
