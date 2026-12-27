#!/usr/bin/env python3
"""Generate the original flight sound effects as Skyrim-compatible PCM WAVs."""

import argparse
import math
from pathlib import Path
import random
import struct
import wave


RATE = 44100


def noise_stream():
    random_source = random.Random(49)
    low = 0.0
    while True:
        white = random_source.uniform(-1.0, 1.0)
        low += 0.042 * (white - low)
        yield low, white - low


def wind(duration, noise, gust=False):
    for i in range(round(RATE * duration)):
        t = i / RATE
        low, high = next(noise)
        envelope = math.sin(math.pi * t / duration)
        if gust:
            envelope *= 1.35 * (1.0 - t / duration)
        yield envelope * (0.72 * low + 0.13 * high) * (0.79 + 0.21 * math.sin(math.tau * 5.3 * t))


def boom(duration, noise):
    for i in range(round(RATE * duration)):
        t = i / RATE
        low, high = next(noise)
        envelope = min(1.0, t / 0.003, (duration - t) / 0.045)
        low_pressure = 0.42 * math.sin(math.tau * (104.0 - 45.0 * t) * t) * math.exp(-12.0 * t)
        upper_pressure = 0.14 * math.sin(math.tau * (218.0 - 74.0 * t) * t) * math.exp(-23.0 * t)
        crack = 0.22 * high * math.exp(-48.0 * t)
        tail = 0.56 * low * math.exp(-5.2 * t)
        yield envelope * (low_pressure + upper_pressure + crack + tail)


def impact(duration, noise):
    """A short pressure thump with a scattering of grit and a decaying rumble."""
    rng = random.Random(23)
    grains = [(rng.uniform(0.035, 0.38), rng.uniform(0.025, 0.085)) for _ in range(24)]
    for i in range(round(RATE * duration)):
        t = i / RATE
        low, high = next(noise)
        envelope = min(1.0, t / 0.002, (duration - t) / 0.07)
        thump = math.sin(math.tau * 57.0 * t + 3.6 * (1.0 - math.exp(-135.0 * t)))
        grit = sum(gain * math.exp(-185.0 * (t - start)) for start, gain in grains if t >= start)
        crack = high * (0.24 * math.exp(-68.0 * t) + grit)
        rumble = low * (0.85 * math.exp(-6.5 * t) + 0.22 * math.exp(-3.8 * t))
        yield envelope * (0.36 * thump * math.exp(-13.0 * t) + crack + rumble)


def write_sound(path, samples):
    with wave.open(str(path), "wb") as output:
        output.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        output.writeframes(b"".join(struct.pack("<h", round(sample * 32767)) for sample in samples))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data", type=Path)
    args = parser.parse_args()
    output = args.data / "Sound/FX/SkyrimVRFlightArmor"
    output.mkdir(parents=True, exist_ok=True)
    write_sound(output / "Wind.wav", wind(0.62, noise_stream()))
    write_sound(output / "Gust.wav", wind(0.44, noise_stream(), gust=True))
    write_sound(output / "Boom.wav", boom(0.78, noise_stream()))
    write_sound(output / "Impact.wav", impact(0.84, noise_stream()))


if __name__ == "__main__":
    main()
