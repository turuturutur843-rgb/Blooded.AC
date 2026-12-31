#!/usr/bin/env python3
"""Synthesize the original New Year 2027 show track (about 128 s, 120 BPM)."""
import wave
from pathlib import Path

import numpy as np

SR = 48000
MIDNIGHT = 150.0   # must match NewYearBuild.Midnight
DUR = MIDNIGHT + 64.0
N = int(SR * DUR)
rng = np.random.default_rng(2027)

OUT = Path(__file__).resolve().parents[2] / "server" / "events" / "newyear"
OUT.mkdir(parents=True, exist_ok=True)
WAV = Path(__file__).resolve().parent / "sound.wav"

L = np.zeros(N, dtype=np.float32)
R = np.zeros(N, dtype=np.float32)

CHORDS = {
    "C": (36, [60, 64, 67]),
    "G": (43, [59, 62, 67]),
    "Am": (45, [57, 60, 64]),
    "F": (41, [57, 60, 65]),
    "Dm": (38, [57, 62, 65]),
}


def hz(midi):
    return 440.0 * 2.0 ** ((midi - 69) / 12.0)


def add(start, mono, gain=1.0, pan=0.0):
    i0 = int(round(start * SR))
    if i0 >= N or i0 + len(mono) <= 0:
        return
    s0 = max(0, -i0)
    i0 = max(0, i0)
    n = min(len(mono) - s0, N - i0)
    if n <= 0:
        return
    part = (mono[s0:s0 + n] * gain).astype(np.float32)
    gl = np.float32(np.sqrt(0.5 * (1.0 - pan)))
    gr = np.float32(np.sqrt(0.5 * (1.0 + pan)))
    L[i0:i0 + n] += part * gl * 1.4142
    R[i0:i0 + n] += part * gr * 1.4142


def envelope(n, attack, release):
    e = np.ones(n, dtype=np.float64)
    a = min(int(attack * SR), n)
    r = min(int(release * SR), n)
    if a > 0:
        e[:a] = 0.5 - 0.5 * np.cos(np.linspace(0, np.pi, a))
    if r > 0:
        e[-r:] *= 0.5 + 0.5 * np.cos(np.linspace(0, np.pi, r))
    return e


def tone(freq, dur, kind="sine", detune=0.0, vib=0.0):
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR
    f = freq * (1.0 + detune)
    if vib:
        phase_mod = vib * np.sin(2 * np.pi * 5.0 * t) / (2 * np.pi * 5.0)
    else:
        phase_mod = 0.0
    if kind == "sine":
        return np.sin(2 * np.pi * f * t + 2 * np.pi * f * phase_mod)
    if kind == "tri":
        w = np.zeros(n)
        for k, amp in [(1, 1.0), (3, -1 / 9.0), (5, 1 / 25.0), (7, -1 / 49.0)]:
            w += amp * np.sin(2 * np.pi * f * k * t + 2 * np.pi * f * k * phase_mod)
        return w
    if kind == "saw":
        w = np.zeros(n)
        for k in range(1, 9):
            w += (1.0 / k) * np.sin(2 * np.pi * f * k * t + 2 * np.pi * f * k * phase_mod)
        return w * 0.55
    return np.sin(2 * np.pi * f * t)


def bell(freq, dur=1.2, decay=3.6):
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR
    w = (np.sin(2 * np.pi * freq * t) * np.exp(-t * decay)
         + 0.38 * np.sin(2 * np.pi * freq * 2.76 * t) * np.exp(-t * decay * 2.2)
         + 0.20 * np.sin(2 * np.pi * freq * 5.4 * t) * np.exp(-t * decay * 3.4))
    atk = int(0.004 * SR)
    w[:atk] *= np.linspace(0, 1, atk)
    return w


def pad(freqs, dur, attack=0.25, release=0.45, bright=0.5):
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR
    out = np.zeros(n)
    for i, f0 in enumerate(freqs):
        f = hz(f0)
        for d in (-0.0025, 0.0, 0.0025):
            ph = rng.uniform(0, 2 * np.pi)
            out += np.sin(2 * np.pi * f * (1 + d) * t + ph)
            out += bright * 0.35 * np.sin(2 * np.pi * 2 * f * (1 + d) * t + ph * 1.3)
            out += bright * 0.18 * np.sin(2 * np.pi * 3 * f * (1 + d) * t + ph * 0.7)
    out /= (len(freqs) * 3.0)
    return out * envelope(n, attack, release)


def kick(gain=1.0):
    n = int(0.30 * SR)
    t = np.arange(n, dtype=np.float64) / SR
    f = 46.0 + 115.0 * np.exp(-t * 32.0)
    phase = 2 * np.pi * np.cumsum(f) / SR
    w = np.sin(phase) * np.exp(-t * 9.5)
    click = rng.standard_normal(n) * np.exp(-t * 220.0) * 0.25
    return (w + click) * gain


def noise(n):
    return rng.standard_normal(n)


def soften(x, k):
    kernel = np.ones(k) / k
    return np.convolve(x, kernel, mode="same")


def snare(gain=1.0):
    n = int(0.22 * SR)
    t = np.arange(n, dtype=np.float64) / SR
    body = np.sin(2 * np.pi * 190.0 * t) * np.exp(-t * 28.0) * 0.55
    crack = noise(n)
    crack = crack - soften(crack, 6)
    crack *= np.exp(-t * 19.0) * 0.55
    return (body + crack) * gain


def hat(gain=1.0, open_=False):
    n = int((0.22 if open_ else 0.06) * SR)
    t = np.arange(n, dtype=np.float64) / SR
    h = noise(n)
    h = h - soften(h, 4)
    h *= np.exp(-t * (14.0 if open_ else 95.0))
    return h * gain


def crash(gain=1.0):
    n = int(2.2 * SR)
    t = np.arange(n, dtype=np.float64) / SR
    c = noise(n)
    c = c - soften(c, 5)
    c *= np.exp(-t * 2.6)
    return c * gain


def impact(gain=1.0):
    n = int(3.0 * SR)
    t = np.arange(n, dtype=np.float64) / SR
    boom = np.sin(2 * np.pi * (38.0 + 50.0 * np.exp(-t * 6.0)) * t) * np.exp(-t * 2.1)
    sub = np.sin(2 * np.pi * 55.0 * t) * np.exp(-t * 3.2) * 0.5
    c = noise(n)
    c = c - soften(c, 7)
    c *= np.exp(-t * 3.0) * 0.45
    return (boom + sub + c) * gain


def riser(dur, gain=1.0):
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR
    p = t / dur
    nz = noise(n)
    nz = nz - soften(nz, 3)
    sw = np.sin(2 * np.pi * np.cumsum(180.0 + 1400.0 * p ** 2) / SR)
    w = (nz * 0.55 + sw * 0.35) * (p ** 2.2)
    return w * gain


def tick(freq=1500.0, gain=1.0):
    n = int(0.12 * SR)
    t = np.arange(n, dtype=np.float64) / SR
    w = (np.sin(2 * np.pi * freq * t) + 0.4 * np.sin(2 * np.pi * freq * 2.4 * t)) * np.exp(-t * 38.0)
    return w * gain


# ---------------------------------------------------------------- arrangement
M = MIDNIGHT
# Must match NewYearBuild.SlideStart / SlideLength / SlideCount (the eight 'best of 2026' slides)
SLIDE_START, SLIDE_LEN, SLIDE_COUNT = 8.0, 15.0, 8
SLIDE_STARTS = [SLIDE_START + i * SLIDE_LEN for i in range(SLIDE_COUNT)]
BARS = []


def section(start, end, chords):
    n = int(round((end - start) / 2.0))
    for i in range(n):
        BARS.append((start + i * 2.0, start + (i + 1) * 2.0, chords[i % len(chords)]))


section(0.0, 8.0, ["C", "G"])                                # intro
section(8.0, M - 82.0, ["C", "G", "Am", "F"])                # look back at 2026
section(M - 82.0, M - 10.0, ["Am", "F", "C", "G"])           # night sky, building
section(M - 10.0, M, ["Am", "Am", "F", "G", "Am"])           # countdown
section(M, M + 50.0, ["C", "G", "Am", "F"])                  # midnight and party
section(M + 50.0, M + 62.0, ["F", "C", "G", "Am", "F", "C"]) # outro
BARS.append((M + 62.0, DUR, "C"))


def phase(start):
    if start < 8.0:
        return "intro"
    if start < M - 82.0:
        return "recap"
    if start < M - 10.0:
        return "build"
    if start < M:
        return "count"
    if start < M + 50.0:
        return "peak"
    if start < M + 62.0:
        return "outro"
    return "tail"


LEVEL = {"intro": 0.085, "recap": 0.10, "build": 0.095, "count": 0.075, "peak": 0.11, "outro": 0.095, "tail": 0.09}

# Pads under everything
for start, end, name in BARS:
    bass, notes = CHORDS[name]
    ph = phase(start)
    dur = end - start
    atk = 0.7 if ph == "intro" else (0.35 if ph == "count" else 0.22)
    rel = 0.6 if ph in ("outro", "tail") else 0.28
    chord = [notes[0] - 12, notes[0], notes[1], notes[2], notes[2] + 12]
    bright = 0.45 if ph in ("outro", "tail") else 0.6
    add(start, pad(chord, dur + 0.1, atk, rel, bright), LEVEL[ph], -0.25)
    add(start, pad(chord, dur + 0.1, atk, rel, bright), LEVEL[ph], 0.25)

# Intro swell
add(0.0, pad([72, 76, 79, 84], 5.0, 2.4, 1.0, 0.8), 0.12, 0.0)
for i, m in enumerate([72, 76, 79, 84, 88, 91]):
    add(0.4 + i * 0.6, bell(hz(m), 1.4, 3.8), 0.085, (-0.5 if i % 2 else 0.5))

# Countdown: ticks each second, heartbeat, snare roll, riser (ten seconds before midnight)
for k in range(10):
    t = M - 10.0 + k
    add(t, tick(1300.0 + k * 55.0, 0.55 + k * 0.035), 0.42, -0.2 if k % 2 else 0.2)
    if k >= 4:
        add(t, kick(0.5 + 0.06 * (k - 4)), 0.55, 0.0)
add(M - 10.0, pad([57, 64, 69], 10.0, 0.4, 0.2, 0.7), 0.07, 0.0)
add(M - 14.0, riser(14.0), 0.34, 0.0)
for i in range(24):
    add(M - 2.0 + i * 0.083, snare(0.25 + 0.03 * i), 0.42, 0.15 * np.sin(i))

MELODY_PATTERNS = [
    [0, 2, 4, 2, 5, 4, 2, 0],
    [0, 2, 4, 5, 4, 2, 4, 0],
    [4, 2, 0, 2, 4, 5, 4, 2],
    [0, 4, 2, 5, 4, 2, 0, 2],
    [5, 4, 2, 0, 2, 4, 5, 4],
]
SCALE = [0, 2, 4, 7, 9, 12, 14, 16]

bar_i = 0
for start, end, name in BARS:
    bar_i += 1
    ph = phase(start)
    bass, notes = CHORDS[name]
    if ph == "intro":
        continue
    if ph == "tail":
        add(start, impact(0.4), 0.4, 0.0)
        add(start, crash(0.5), 0.35, 0.0)
        for i, m in enumerate([72, 76, 79, 84, 88, 84, 79, 76, 72]):
            add(start + 0.05 + i * 0.22, bell(hz(m), 1.8, 2.6), 0.11 * (1 - i * 0.06), (-0.4 if i % 2 else 0.4))
        continue
    if ph == "count":
        for i in range(8):
            m = notes[i % 3] + 12 + (12 if (i // 3) % 2 else 0)
            add(start + i * 0.25, bell(hz(m), 0.5, 7.0), 0.055, 0.4 * np.sin(bar_i + i))
        continue

    rel_t = start
    # drums by phase
    drums = "none"
    if ph == "recap":
        drums = "soft" if start < 20.0 else "full"
    elif ph == "build":
        drums = "none" if start < M - 50.0 else ("soft" if start < M - 26.0 else "full")
    elif ph == "peak":
        drums = "peak"
    elif ph == "outro":
        drums = "outro"
    if drums in ("soft", "full", "peak"):
        for b in range(4):
            if drums == "soft" and b in (1, 3):
                pass
            else:
                add(start + b * 0.5, kick(0.95 if drums == "peak" else 0.85), 0.62 if drums != "soft" else 0.45, 0.0)
            if b in (1, 3) and drums != "soft":
                add(start + b * 0.5, snare(0.75 if drums == "peak" else 0.62), 0.36, 0.08)
                if drums == "peak":
                    add(start + b * 0.5 + 0.01, snare(0.5), 0.26, -0.2)
            add(start + b * 0.5, hat(0.5), 0.15, 0.35)
            add(start + b * 0.5 + 0.25, hat(0.42, (b == 3)), 0.16, -0.35)
        if drums == "peak":
            for i in range(16):
                add(start + i * 0.125, hat(0.3), 0.09, 0.5 * np.sin(i * 1.7))
    elif drums == "outro":
        for b in range(4):
            if b in (0, 2):
                add(start + b * 0.5, kick(0.85), 0.62, 0.0)
            if b in (1, 3):
                add(start + b * 0.5, snare(0.55), 0.30, 0.05)
            add(start + b * 0.5 + 0.25, hat(0.45), 0.16, 0.3)
        add(start + 3.5, hat(0.5, True), 0.14, -0.3)

    if start in (M + 8.0, M + 28.0, M + 50.0):
        add(start, crash(0.8), 0.28, 0.0)
    if start == M:
        add(start, crash(1.2), 0.45, 0.0)
        add(start, impact(1.0), 0.6, 0.0)

    # Bass line (8ths) - quieter in the sky section
    gain_b = {"recap": 0.24, "build": 0.18, "peak": 0.30, "outro": 0.24}[ph]
    if ph == "build" and start < M - 50.0:
        gain_b = 0.12
    for i, off in enumerate([0, 0, 12, 0, 7, 0, 12, 7]):
        f = hz(bass + off)
        w = tone(f, 0.24, "saw") * envelope(int(0.24 * SR), 0.005, 0.12)
        w += 0.8 * tone(f, 0.24, "sine") * envelope(int(0.24 * SR), 0.005, 0.12)
        add(start + i * 0.25, w, gain_b, 0.0)

    # Arp pluck (16ths)
    arp_g = {"recap": 0.07, "build": 0.06, "peak": 0.075, "outro": 0.06}[ph]
    for i in range(16):
        idx = [0, 1, 2, 1, 0, 2, 1, 2][i % 8]
        m = notes[idx] + 12 + (12 if (i // 8) % 2 else 0)
        add(start + i * 0.125, bell(hz(m), 0.4, 9.0), arp_g, 0.55 * np.sin(i * 0.9 + bar_i))

    # Melody bells (8ths)
    pat = MELODY_PATTERNS[(bar_i + (3 if ph == "peak" else 0)) % len(MELODY_PATTERNS)]
    for i, step in enumerate(pat):
        if ph == "outro" and i % 2 == 1 and start > M + 54.0:
            continue
        if ph == "build" and start < M - 50.0 and i % 2 == 1:
            continue
        m = notes[0] + 12 + SCALE[step]
        if m > notes[2] + 24:
            m -= 12
        dur = 0.9 if ph == "outro" else 0.65
        g = 0.13 if ph in ("outro", "build") else (0.15 if ph == "peak" else 0.135)
        add(start + i * 0.25, bell(hz(m), dur, 4.2 if ph == "outro" else 5.0), g, 0.3 if i % 2 else -0.3)
    if ph != "outro":
        for b in (0, 2):
            add(start + b * 0.5, bell(hz(notes[0] + 12), 0.8, 5.0), 0.07, 0.0)

# Snare roll into midnight (the countdown ticks carry it the rest of the way)
add(M - 38.0, riser(8.0), 0.20, 0.0)
add(M - 24.0, riser(10.0), 0.26, 0.0)

# Fireworks pops, in step with the sky shader's volleys
for k in range(29):
    add(7.0 + k * 4.5, impact(0.25), 0.10, 0.6 * np.sin(k * 2.1))
for k in range(11):
    add(M - 10.0 + k * 0.9, impact(0.30), 0.14, 0.6 * np.sin(k * 1.3))
for k in range(26):
    add(M + k * 0.28, impact(0.35), 0.22, 0.6 * np.sin(k * 2.1))
for k in range(0, 42, 2):
    add(M + 8.0 + k * 0.9, impact(0.30), 0.16, 0.6 * np.sin(k * 1.7))
for k in range(0, 52):
    add(M + 42.0 + k * 0.18, impact(0.30), 0.14, 0.6 * np.sin(k * 2.3))
for k in range(6):
    add(M + 55.0 + k * 2.4, impact(0.28), 0.14, 0.5 * np.sin(k * 2.3))

# A soft crash and a bell on every slide change, so the cards feel cued to the music
for t0 in SLIDE_STARTS:
    add(t0, crash(0.6), 0.20, 0.0)
    add(t0, bell(hz(88), 1.6, 3.2), 0.10, 0.0)

# Ground fountains ignite at M-10, M and M+42 (see Fountains() in Sky.shader): a short hiss
def hiss(dur, gain=1.0):
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float64) / SR
    x = noise(n)
    x = x - soften(x, 12)
    return x * envelope(n, 0.15, dur * 0.5) * gain
add(M - 10.0, hiss(9.5, 0.5), 0.07, 0.0)
add(M, hiss(8.0, 0.8), 0.10, 0.0)
add(M + 42.0, hiss(10.0, 0.8), 0.09, 0.0)

# '2027' is written in the sky from M+2.2 (Year2027() in Sky.shader): a rising bell sparkle
for i, m in enumerate([84, 88, 91, 96, 100, 103, 108]):
    add(M + 2.2 + i * 0.23, bell(hz(m), 1.4, 3.4), 0.07, (-0.5 if i % 2 else 0.5))

# Final mix
mix_l = np.tanh(L * 1.15) * 0.9
mix_r = np.tanh(R * 1.15) * 0.9
peak = max(np.max(np.abs(mix_l)), np.max(np.abs(mix_r)), 1e-6)
scale = 0.92 / peak
mix_l *= scale
mix_r *= scale
# Fades
fade_in = int(0.08 * SR)
mix_l[:fade_in] *= np.linspace(0, 1, fade_in)
mix_r[:fade_in] *= np.linspace(0, 1, fade_in)
fade_out = int(2.0 * SR)
mix_l[-fade_out:] *= np.linspace(1, 0, fade_out) ** 1.5
mix_r[-fade_out:] *= np.linspace(1, 0, fade_out) ** 1.5

stereo = np.empty(2 * N, dtype=np.int16)
stereo[0::2] = np.clip(mix_l * 32767.0, -32767, 32767).astype(np.int16)
stereo[1::2] = np.clip(mix_r * 32767.0, -32767, 32767).astype(np.int16)
with wave.open(str(WAV), "wb") as f:
    f.setnchannels(2)
    f.setsampwidth(2)
    f.setframerate(SR)
    f.writeframes(stereo.tobytes())
print("wav done", WAV)

# Compress to mp3 for the server when ffmpeg is on the PATH
import shutil
import subprocess
if shutil.which("ffmpeg"):
    mp3 = OUT / "sound.mp3"
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(WAV), "-codec:a", "libmp3lame", "-b:a", "192k", str(mp3)], check=True)
    print("mp3 done", mp3)
