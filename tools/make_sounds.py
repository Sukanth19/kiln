#!/usr/bin/env python3
"""Synthesises the sounds of the sample projects. Needs nothing but python.

Run it from the root of the repo: python3 tools/make_sounds.py
"""
import math
import os
import random
import struct
import wave

RATE = 22050


def save(path, seconds, sample):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    count = int(seconds * RATE)
    data = bytearray()
    for i in range(count):
        t = i / RATE
        fade = min(1, t / 0.003, (seconds - t) / 0.01)  # no clicks at the ends
        data += struct.pack("<h", int(max(-1, min(1, sample(t) * fade)) * 32000))
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(bytes(data))


def tone(frequency, t):
    """A sine with a little of the next overtones."""
    a = 2 * math.pi * frequency * t
    return (math.sin(a) + 0.35 * math.sin(2 * a) + 0.12 * math.sin(3 * a)) / 1.47


def glide(start, end, seconds):
    """A tone that moves from one frequency to another."""
    return lambda t: tone(start + (end - start) * t / (2 * seconds), t)


def notes(frequencies, gap, decay):
    def sample(t):
        return sum(tone(f, t - i * gap) * math.exp(-(t - i * gap) * decay) * 0.45
                   for i, f in enumerate(frequencies) if t >= i * gap)
    return sample


rng = random.Random(5)
hiss = [rng.uniform(-1, 1) for _ in range(RATE)]

jump = glide(220, 520, 0.18)
fall = glide(420, 90, 0.5)
throw = glide(500, 180, 0.15)
sounds = {
    "jump": (0.18, lambda t: jump(t) * 0.5 * math.exp(-t * 9)),
    "coin": (0.45, notes([987.8, 1318.5], 0.07, 9)),
    "win": (1.3, notes([523.3, 659.3, 784.0, 1046.5], 0.13, 4)),
    "lose": (0.5, lambda t: fall(t) * 0.5 * math.exp(-t * 3)),
    "hit": (0.16, lambda t: (tone(95, t) * 0.8 + hiss[int(t * RATE)] * 0.25 * math.exp(-t * 60)) * math.exp(-t * 28)),
    "throw": (0.15, lambda t: (throw(t) * 0.25 + hiss[int(t * RATE)] * 0.2) * math.exp(-t * 16)),
}
used = {
    "marble": ["jump", "coin", "win", "lose", "hit"],
    "coins": ["jump", "coin", "win", "lose", "hit"],
    "sandbox": ["hit", "throw"],
}
for project, names in used.items():
    for name in names:
        save(f"projects/{project}/sounds/{name}.wav", *sounds[name])
