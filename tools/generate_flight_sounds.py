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
    """Broadband detonation, two diffuse reflections, and a low rolling tail."""
    rng = random.Random(23)
    deep = mid = 0.0
    burst = []
    for i in range(round(RATE * duration)):
        t = i / RATE
        low, high = next(noise)
        deep += 0.014 * (low - deep)
        mid += 0.18 * (high - mid)
        attack = min(1.0, t / 0.002)
        front = (0.55 * high + 1.25 * mid) * math.exp(-32.0 * t)
        roar = 2.0 * low * math.exp(-6.0 * t) + 3.4 * deep * math.exp(-2.8 * t)
        burst.append(attack * (front + roar))
        echo = sum(burst[i - lag] * gain for lag, gain in ((3267, .32), (7381, .21)) if i >= lag)
        yield 0.74 * math.tanh(burst[-1] + echo + rng.uniform(-.03, .03) * attack * math.exp(-4*t)) * min(1.0, (duration - t) / .15)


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
    write_sound(output / "Impact.wav", impact(1.48, noise_stream()))


if __name__ == "__main__":
    main()
