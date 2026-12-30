#!/usr/bin/env python3
"""Synthesize the original New Year 2027 show track (about 128 s, 120 BPM)."""
import wave
from pathlib import Path

import numpy as np

SR = 48000
DUR = 128.0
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
# bars: (start, end, chord)
BARS = []


def section(start, chords):
    for i, name in enumerate(chords):
        BARS.append((start + i * 2.0, start + (i + 1) * 2.0, name))


section(0.0, ["C", "G"])                     # intro 0-3 handled below (cut at 3)
section(3.0, ["Am", "Am", "F", "G", "Am"])   # countdown 3-13
section(13.0, ["C", "G", "Am", "F"])         # title 13-21
section(21.0, ["C", "G", "Am", "F", "C", "G"])      # blood bot
section(33.0, ["F", "C", "G", "Am", "F", "G"])      # inventions
section(45.0, ["Am", "F", "C", "G", "Am", "G"])     # car mode
section(57.0, ["C", "Am", "F", "G", "C", "G"])      # community
section(69.0, ["G", "C", "Am", "F", "G", "C"])      # menu
section(81.0, ["Am", "F", "C", "G", "Am", "G"])     # finale build
section(93.0, ["C", "G", "Am", "F", "C", "G", "F", "G"])   # happy new year
section(109.0, ["F", "C", "G", "Am", "F", "C", "G", "C"])  # thanks
BARS.append((125.0, 128.0, "C"))

# Pad everywhere (soft intro, stronger later)
for start, end, name in BARS:
    bass, notes = CHORDS[name]
    is_intro = start < 3.0
    is_outro = start >= 109.0
    is_countdown = 3.0 <= start < 13.0
    g = 0.085 if is_intro else (0.075 if is_countdown else (0.095 if is_outro else 0.11))
    dur = end - start
    atk = 0.7 if is_intro else (0.35 if is_countdown else 0.18)
    rel = 0.6 if (is_outro or start >= 125) else 0.28
    chord = [notes[0] - 12, notes[0], notes[1], notes[2], notes[2] + 12]
    add(start, pad(chord, dur + 0.1, atk, rel, 0.45 if is_outro else 0.6), g, -0.25)
    add(start, pad(chord, dur + 0.1, atk, rel, 0.45 if is_outro else 0.6), g, 0.25)

# Intro swell
add(0.0, pad([72, 76, 79, 84], 3.2, 1.6, 0.6, 0.8), 0.12, 0.0)
for i, m in enumerate([72, 76, 79, 84, 88]):
    add(0.25 + i * 0.42, bell(hz(m), 1.2, 4.0), 0.085, (-0.5 if i % 2 else 0.5))

# Countdown: ticks each second, heartbeat, snare roll, riser
for k in range(10):
    t = 3.0 + k
    add(t, tick(1300.0 + k * 55.0, 0.55 + k * 0.035), 0.42, -0.2 if k % 2 else 0.2)
    if k >= 4:
        add(t, kick(0.5 + 0.06 * (k - 4)), 0.55, 0.0)
add(3.0, pad([57, 64, 69], 10.0, 0.4, 0.2, 0.7), 0.07, 0.0)
add(9.0, riser(4.0), 0.32, 0.0)
for i in range(24):
    add(11.0 + i * 0.083, snare(0.25 + 0.03 * i), 0.42, 0.15 * np.sin(i))

# Percussion + bass + melody for 13 onwards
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
    if start < 3.0:
        continue
    bass, notes = CHORDS[name]
    is_countdown = start < 13.0
    is_build = 81.0 <= start < 93.0
    is_peak = 93.0 <= start < 109.0
    is_outro = start >= 109.0
    is_tail = start >= 125.0
    if is_tail:
        add(start, impact(0.4), 0.4, 0.0)
        add(start, crash(0.5), 0.35, 0.0)
        for i, m in enumerate([72, 76, 79, 84, 88, 84, 79, 76, 72]):
            add(start + 0.05 + i * 0.22, bell(hz(m), 1.8, 2.6), 0.11 * (1 - i * 0.06), (-0.4 if i % 2 else 0.4))
        continue

    if is_countdown:
        # light pickup arps only
        for i in range(8):
            m = notes[i % 3] + 12 + (12 if (i // 3) % 2 else 0)
            add(start + i * 0.25, bell(hz(m), 0.5, 7.0), 0.055, 0.4 * np.sin(bar_i + i))
        continue

    # Drums
    if is_outro:
        for b in range(4):
            if b in (0, 2):
                add(start + b * 0.5, kick(0.85), 0.62, 0.0)
            if b in (1, 3):
                add(start + b * 0.5, snare(0.55), 0.30, 0.05)
            add(start + b * 0.5 + 0.25, hat(0.45), 0.16, 0.3)
        add(start + 3.5, hat(0.5, True), 0.14, -0.3)
    else:
        for b in range(4):
            add(start + b * 0.5, kick(0.95 if is_peak else 0.9), 0.66, 0.0)
            if b in (1, 3):
                add(start + b * 0.5, snare(0.75 if is_peak else 0.65), 0.36, 0.08)
                if is_peak:
                    add(start + b * 0.5 + 0.01, snare(0.5), 0.26, -0.2)
            add(start + b * 0.5, hat(0.5), 0.15, 0.35)
            add(start + b * 0.5 + 0.25, hat(0.42, (b == 3)), 0.16, -0.35)
        # extra shaker in peak
        if is_peak:
            for i in range(16):
                add(start + i * 0.125, hat(0.3), 0.09, 0.5 * np.sin(i * 1.7))

    # Crash on section starts
    if start in (13.0, 21.0, 33.0, 45.0, 57.0, 69.0, 81.0, 93.0, 109.0):
        add(start, crash(0.9 if start != 93.0 else 1.2), 0.34 if start != 93.0 else 0.45, 0.0)
    if start in (13.0, 93.0):
        add(start, impact(1.0), 0.55, 0.0)

    # Bass line (8ths)
    bmid = bass
    bass_pat = [0, 0, 12, 0, 7, 0, 12, 7]
    for i, off in enumerate(bass_pat):
        f = hz(bmid + off)
        w = tone(f, 0.24, "saw") * envelope(int(0.24 * SR), 0.005, 0.12)
        w += 0.8 * tone(f, 0.24, "sine") * envelope(int(0.24 * SR), 0.005, 0.12)
        g = 0.30 if is_peak else (0.24 if is_outro else 0.27)
        add(start + i * 0.25, w, g, 0.0)

    # Arp pluck (16ths)
    arp_g = 0.075 if is_peak else (0.06 if is_outro else 0.07)
    for i in range(16):
        idx = [0, 1, 2, 1, 0, 2, 1, 2][i % 8]
        m = notes[idx] + 12 + (12 if (i // 8) % 2 else 0)
        w = bell(hz(m), 0.4, 9.0)
        add(start + i * 0.125, w, arp_g, 0.55 * np.sin(i * 0.9 + bar_i))

    # Melody bells (8ths)
    pat = MELODY_PATTERNS[(bar_i + (3 if is_peak else 0)) % len(MELODY_PATTERNS)]
    for i, step in enumerate(pat):
        if is_outro and i % 2 == 1 and start > 112.0:
            continue
        m = notes[0] + 12 + SCALE[step]
        if m > notes[2] + 24:
            m -= 12
        dur = 0.9 if is_outro else 0.65
        w = bell(hz(m), dur, 4.2 if is_outro else 5.0)
        g = 0.13 if is_outro else (0.15 if is_peak else 0.135)
        add(start + i * 0.25, w, g, 0.3 if i % 2 else -0.3)
    # Harmony bell an octave down on 1 and 3
    if not is_outro:
        for b in (0, 2):
            add(start + b * 0.5, bell(hz(notes[0] + 12), 0.8, 5.0), 0.07, 0.0)

# Finale build: snare roll + riser into 93
add(89.0, riser(4.0), 0.36, 0.0)
for i in range(28):
    t = 90.4 + i * (2.6 / 28.0)
    add(t, snare(0.3 + 0.025 * i), 0.34, 0.1 * np.sin(i * 1.3))

# Firework pops (soft) at midnight and big finale
for i in range(14):
    t = 13.05 + i * 0.38
    add(t, impact(0.35), 0.22, 0.6 * np.sin(i * 2.1))
for i in range(18):
    t = 93.05 + i * 0.33
    add(t, impact(0.35), 0.24, 0.6 * np.sin(i * 1.7))
for i in range(6):
    add(101.0 + i * 3.4, impact(0.3), 0.18, 0.5 * np.sin(i * 2.3))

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
