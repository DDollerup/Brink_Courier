"""Rebuild engine-cues.bin from the original Thrusters and Boost mono WAV."""
import argparse
import struct
from pathlib import Path

import numpy as np
from scipy.io.wavfile import read
from scipy.ndimage import gaussian_filter1d, uniform_filter1d

RATE = 44100
BLOCK = 512


def rms(x):
    return np.sqrt(np.mean(x ** 2))


def reference_loop(source):
    # Reconstruct the approved short loop to measure its level and spectrum.
    overlap = 3072
    length = (len(source) - overlap) // BLOCK * BLOCK
    audio = source[overlap:overlap + length].copy()
    blend = np.linspace(0, 1, overlap)
    audio[-overlap:] = audio[-overlap:] * (1 - blend) + source[:overlap] * blend
    return audio


def extend(source, blocks, seed):
    # A periodic inverse FFT gives the same motor bands with fresh phases
    # across the entire loop. Interpolate power so narrow peaks keep their weight.
    length = blocks * BLOCK
    bins = np.fft.rfftfreq(length, 1 / RATE)
    original_bins = np.fft.rfftfreq(len(source), 1 / RATE)
    power = abs(np.fft.rfft(source)) ** 2
    envelope = np.interp(bins, original_bins, power)
    envelope[bins < 25] = 0
    phase = np.random.default_rng(seed).uniform(-np.pi, np.pi, len(bins))
    audio = np.fft.irfft(np.sqrt(envelope) * np.exp(1j * phase), n=length)
    audio *= rms(source) / rms(audio)
    # Smooth the slow level variation with circular windows to keep the seam clean.
    for _ in range(2):
        energy = uniform_filter1d(audio ** 2, size=round(.095 * RATE), mode="wrap")
        energy = gaussian_filter1d(energy[::32], sigma=.03 * RATE / 32, mode="wrap")
        energy = np.interp(np.arange(length), np.arange(len(energy)) * 32, energy, period=length)
        audio *= np.clip(rms(source) / np.sqrt(energy), .64, 1.55)
    audio = np.tanh(audio * (0.36 / rms(source)))
    audio *= rms(source) / rms(audio)
    # Put the wrap at a quiet point with a small first difference.
    seam = np.argmin(abs(audio) + abs(np.roll(audio, 1)))
    return np.roll(audio, -seam)


def steady_motor(source, phase):
    # Quantize the entire spectrum, including upper partials audible on
    # small speakers. Each 100 ms contains exactly six identical cycles.
    period = RATE // 60
    frequencies = np.fft.rfftfreq(len(source), 1 / RATE)
    harmonic = np.rint(frequencies / 60).astype(int).clip(1, period // 2)
    power = np.bincount(harmonic, weights=abs(np.fft.rfft(source)) ** 2,
                        minlength=period // 2 + 1)
    cycle = np.fft.irfft(np.sqrt(power) * np.exp(1j * phase), n=period)
    cycle *= rms(source) / rms(cycle)
    # End on both a block and a motor boundary, with no splice or padding.
    return np.tile(cycle, BLOCK // np.gcd(period, BLOCK))


def build(recording, output):
    rate, pcm = read(recording)
    if rate != RATE or pcm.dtype != np.int16 or pcm.ndim != 1 or len(pcm) != 13 * RATE:
        raise ValueError("Expected the original 13-second 44.1 kHz PCM16 mono preview")
    source = pcm.astype(float) / 32768
    def segment(start, end):
        return source[round(start * RATE):round(end * RATE)]

    onset = segment(6.01, 6.70).copy()
    onset[-BLOCK:] *= np.linspace(1, 0, BLOCK)
    onset = np.pad(onset, (0, -len(onset) % BLOCK))
    original = [reference_loop(segment(.52, 1.67)), onset,
                reference_loop(segment(3.84, 4.49)), reference_loop(segment(6.78, 8.69))]
    # Keep the original transient and continue the source through the former pad.
    attack = source[round(6.01 * RATE):round(6.01 * RATE) + len(onset)].copy()
    attack *= rms(onset) / rms(attack)
    # Quadrature keeps idle and thrust from cancelling or reinforcing
    # each other at intermediate throttle. Cruise shares thrust's envelope.
    phase = np.random.default_rng(16).uniform(0, 2 * np.pi, RATE // 120 + 1)
    idle = steady_motor(original[0], phase + np.pi / 2)
    thrust = steady_motor(original[2], phase)
    cruise = steady_motor(original[2], phase + np.pi / 4)
    stems = [idle, attack, thrust, extend(original[3], 601, 14), cruise]
    for stem in (idle, thrust, cruise):
        # Check for phase drift through the seam, not just overall loudness.
        if not np.array_equal(stem, np.roll(stem, RATE // 60)):
            raise ValueError("Motor cycle drift")
    bank = bytearray()
    for name, old, new in zip(('idle', 'onset', 'thrust', 'surge', 'cruise'),
                              original + [original[2]], stems):
        if not np.all(np.isfinite(new)) or abs(new).max() >= 1:
            raise ValueError(f'Invalid samples in {name}')
        print(f'{name}: {len(new)//BLOCK} blocks, {len(new)/RATE:.3f}s, '
              f'RMS {20*np.log10(rms(old)):.3f} -> {20*np.log10(rms(new)):.3f} dBFS, '
              f'peak {abs(new).max():.4f}')
        bank.extend(struct.pack('<I', len(new) // BLOCK))
        bank.extend(np.repeat(new.astype('<f4'), 2).tobytes())
    output.write_bytes(bank)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('recording', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    build(args.recording, args.output)
