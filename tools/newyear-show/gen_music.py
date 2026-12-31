#!/usr/bin/env python3
"""Synthesize the original New Year 2027 show track (214 s, 120 BPM, C major).

Pure numpy (no scipy). ffmpeg on the PATH is used for the final mp3.
Run it from tools/newyear-show:   python gen_music.py     (takes a few minutes, needs ~2 GB RAM)
Writes tools/newyear-show/sound.wav and server/events/newyear/sound.mp3.

Structure (one bar = 2 s, show second 150 = real midnight = bar 75):
    0-8      calm intro (bell arpeggio over a pad swell)
    8-128    build through the eight slides (layers join slide by slide)
    128-140  GET READY: drums thin out, riser starts
    140-150  tense countdown: ticks on 10..1, heartbeat, snare roll, riser, a 0.22 s vacuum
    150      BIG MIDNIGHT HIT + twelve-stroke bell chime (150 .. 155.5)
    150-160  celebration, '2027' sparkle at 152.2 (digits wipe in until 153.8, fade 158.2-160.7)
    160-192  Auld Lang Syne (public domain): verse 1 gentle, verse 2 full band
    192-204  finale (fast ALS fanfare, supersaws, final chord at 202)
    204-214  outro: music-box ALS ending, fade out

Keep MIDNIGHT, DUR, SLIDE_* and VOLLEYS in sync with NewYearBuild.cs and Sky.shader.
"""
import shutil
import subprocess
import wave
from functools import lru_cache
from pathlib import Path

import numpy as np

SR = 44100
MIDNIGHT = 150.0   # must match NewYearBuild.Midnight
DUR = 214.0        # must match the show end (NewYearBuild: Midnight + 64)
N = int(SR * DUR)
M = MIDNIGHT
BAR = 2.0
rng = np.random.default_rng(2027)

OUT = Path(__file__).resolve().parents[2] / "server" / "events" / "newyear"
OUT.mkdir(parents=True, exist_ok=True)
WAV = Path(__file__).resolve().parent / "sound.wav"

# The edit after midnight. Must match NewYearBuild.cs (SlideStart, SlideLength, FastStart, TitleStart, OwnerStart)
# and the beat flashes in Sky.shader. Every cut is on the 0.5 s beat grid.
SLIDE_START, SLIDE_LEN, SLIDE_COUNT = MIDNIGHT + 10.0, 2.0, 8      # round 1: 8 slides, 2 s each (160-176)
FAST_START, FAST_LEN = SLIDE_START + SLIDE_COUNT * SLIDE_LEN, 1.0  # round 2: same 8 slides, 1 s each (176-184)
TITLE_START = FAST_START + SLIDE_COUNT * FAST_LEN                  # 184 title slam
OWNER_START = MIDNIGHT + 40.5                                      # 190.5 THE OWNER OF BLOODED.AC
SLIDE_STARTS = [SLIDE_START + i * SLIDE_LEN for i in range(SLIDE_COUNT)]
FAST_STARTS = [FAST_START + i * FAST_LEN for i in range(SLIDE_COUNT)]

# Volleys, copied from Sky.shader: (name, start, spacing, count, level).
# The burst happens at start + k*spacing; the rocket launches 0.75 s earlier.
VOLLEYS = [
    ("quiet", 7.0, 4.5, 14, 0.55),
    ("warm", 69.0, 2.5, 16, 0.65),
    ("rise", 110.0, 1.2, 16, 0.75),
    ("ready", 131.5, 0.6, 12, 0.80),
    ("count", M - 10.0, 0.9, 11, 0.8),
    ("midnight", M, 0.28, 26, 1.0),
    ("party", M + 8.0, 0.9, 42, 0.8),
    ("finale", M + 42.0, 0.18, 52, 0.55),
    ("outro", M + 55.0, 2.4, 6, 0.6),
]
LAUNCH = 0.75


# ----------------------------------------------------------------------- buses
class Bus:
    def __init__(self):
        self.l = np.zeros(N, dtype=np.float32)
        self.r = np.zeros(N, dtype=np.float32)


BUS = {k: Bus() for k in ("drums", "mus", "bass", "lead", "fx")}
SEND_HALL = Bus()    # long reverb send
SEND_PLATE = Bus()   # short reverb send
SEND_DELAY = Bus()   # ping-pong delay send
KICKS = []           # (time, depth) for the sidechain


def _pan(pan):
    return np.float32(np.sqrt(0.5 * (1.0 - pan)) * 1.4142), np.float32(np.sqrt(0.5 * (1.0 + pan)) * 1.4142)


def add(bus, start, x, gain=1.0, pan=0.0, hall=0.0, plate=0.0, delay=0.0):
    """Mix a mono (n,) or stereo (2, n) array into a bus at `start` seconds, with reverb/delay sends."""
    i0 = int(round(start * SR))
    ln = x.shape[-1]
    if i0 >= N or i0 + ln <= 0:
        return
    s0 = max(0, -i0)
    i0 = max(0, i0)
    n = min(ln - s0, N - i0)
    if n <= 0:
        return
    if x.ndim == 1:
        gl, gr = _pan(pan)
        wl = x[s0:s0 + n] * np.float32(gain) * gl
        wr = x[s0:s0 + n] * np.float32(gain) * gr
    else:
        wl = x[0, s0:s0 + n] * np.float32(gain)
        wr = x[1, s0:s0 + n] * np.float32(gain)
    b = BUS[bus]
    b.l[i0:i0 + n] += wl
    b.r[i0:i0 + n] += wr
    for amt, snd in ((hall, SEND_HALL), (plate, SEND_PLATE), (delay, SEND_DELAY)):
        if amt > 0.0:
            snd.l[i0:i0 + n] += wl * np.float32(amt)
            snd.r[i0:i0 + n] += wr * np.float32(amt)


def hz(midi):
    return float(440.0 * 2.0 ** ((midi - 69.0) / 12.0))


def tt(n):
    return np.arange(n, dtype=np.float64) / SR


def env_ar(n, attack, release):
    e = np.ones(n, dtype=np.float64)
    a = min(int(attack * SR), n)
    r = min(int(release * SR), n)
    if a > 0:
        e[:a] = 0.5 - 0.5 * np.cos(np.linspace(0, np.pi, a))
    if r > 0:
        e[-r:] *= 0.5 + 0.5 * np.cos(np.linspace(0, np.pi, r))
    return e


def smooth(x, k):
    """Moving average (a cheap low-pass) via cumulative sum."""
    if k <= 1:
        return x
    c = np.cumsum(np.insert(x, 0, 0.0))
    idx = np.arange(len(x))
    h = k // 2
    lo = np.clip(idx - h, 0, len(x))
    hi = np.clip(idx - h + k, 0, len(x))
    return (c[hi] - c[lo]) / np.maximum(hi - lo, 1)


def highpass(x, k):
    return x - smooth(x, k)


def bandish(x, lo_k, hi_k):
    return smooth(highpass(x, hi_k), lo_k)


def noise(n):
    return rng.standard_normal(n)


# --------------------------------------------------------------------- drums
@lru_cache(maxsize=None)
def kick(hard=1):
    n = int(0.5 * SR)
    t = tt(n)
    f = 44.0 + 120.0 * np.exp(-t * 38.0) + 40.0 * np.exp(-t * 160.0)
    ph = 2 * np.pi * np.cumsum(f) / SR
    body = np.sin(ph) * np.exp(-t * (7.5 if hard else 10.0))
    click = highpass(noise(n), 6) * np.exp(-t * 400.0) * (0.35 if hard else 0.15)
    return (np.tanh((body + click) * (1.6 if hard else 1.1)) * 0.9).astype(np.float32)


@lru_cache(maxsize=None)
def snare(bright=1):
    n = int(0.3 * SR)
    t = tt(n)
    tone = np.sin(2 * np.pi * 185.0 * t) * np.exp(-t * 26.0) * 0.5 + np.sin(2 * np.pi * 330.0 * t) * np.exp(-t * 34.0) * 0.25
    sn = highpass(noise(n), 5) * np.exp(-t * (16.0 if bright else 24.0)) * 0.65
    return (tone + sn).astype(np.float32)


@lru_cache(maxsize=None)
def clap():
    n = int(0.4 * SR)
    t = tt(n)
    x = bandish(noise(n), 2, 14)
    e = np.zeros(n)
    for off in (0.0, 0.012, 0.025):
        i = int(off * SR)
        e[i:] += np.exp(-t[:n - i] * 120.0)
    e += np.exp(-np.maximum(t - 0.035, 0.0) * 18.0) * (t > 0.035) * 0.8
    return (x * e * 1.6).astype(np.float32)


@lru_cache(maxsize=None)
def hat(kind=0):
    # 0 closed, 1 open, 2 ghost
    n = int((0.28 if kind == 1 else 0.07) * SR)
    t = tt(n)
    x = highpass(noise(n), 3) * np.exp(-t * (16.0 if kind == 1 else 90.0))
    return (x * (0.6 if kind == 2 else 1.0)).astype(np.float32)


@lru_cache(maxsize=None)
def shaker():
    n = int(0.12 * SR)
    t = tt(n)
    x = bandish(noise(n), 2, 8)
    return (x * np.sin(np.pi * np.minimum(t / 0.1, 1.0)) ** 2 * np.exp(-t * 14.0) * 1.4).astype(np.float32)


@lru_cache(maxsize=None)
def tom(freq):
    n = int(0.45 * SR)
    t = tt(n)
    f = freq * (1.0 + 0.6 * np.exp(-t * 30.0))
    return (np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t * 8.0)).astype(np.float32)


@lru_cache(maxsize=None)
def crash(dur=3.2):
    n = int(dur * SR)
    t = tt(n)
    b = highpass(noise(n), 12) * np.exp(-t * 1.1) * 0.5
    st = np.stack([highpass(noise(n), 4) * np.exp(-t * 2.4) + b, highpass(noise(n), 4) * np.exp(-t * 2.4) + b * 0.9])
    return (st * 0.7).astype(np.float32)


def reverse_crash(dur):
    n = int(dur * SR)
    p = tt(n) / dur
    e = p ** 2.4 * (1.0 - np.exp(-(1.0 - p) * 200.0))
    return (np.stack([highpass(noise(n), 4), highpass(noise(n), 4)]) * e * 0.8).astype(np.float32)


def riser(dur, lo=200.0, hi=2400.0):
    n = int(dur * SR)
    p = tt(n) / dur
    nz = np.stack([highpass(noise(n), 5), highpass(noise(n), 5)])
    sw = np.sin(2 * np.pi * np.cumsum(lo + (hi - lo) * p ** 2.2) / SR)
    sw2 = np.sin(2 * np.pi * np.cumsum(1.005 * (lo * 1.5 + (hi - lo) * p ** 2.2)) / SR)
    e = p ** 2.0
    return (nz * 0.5 * e + np.stack([sw, sw2]) * 0.18 * e).astype(np.float32)


@lru_cache(maxsize=None)
def impact(big=1):
    n = int(5.0 * SR)
    t = tt(n)
    boom_ = np.sin(2 * np.pi * np.cumsum(34.0 + 70.0 * np.exp(-t * 5.0)) / SR) * np.exp(-t * (1.3 if big else 2.6))
    sub = np.sin(2 * np.pi * 55.0 * t) * np.exp(-t * 2.4) * 0.6
    body = smooth(noise(n), 18) * np.exp(-t * 3.2) * 2.0
    tail = highpass(noise(n), 8) * np.exp(-t * 2.8) * 0.3
    return np.tanh((boom_ + sub + body + tail) * 0.9).astype(np.float32)


# ---------------------------------------------------------------- fireworks
@lru_cache(maxsize=None)
def whoosh(variant):
    n = int(LAUNCH * SR)
    p = tt(n) / LAUNCH
    r = np.random.default_rng(900 + variant)
    x = r.standard_normal(n)
    x = smooth(x, 6) * (0.4 + p) + highpass(x, 5) * p ** 2
    whistle = np.sin(2 * np.pi * np.cumsum(500.0 + 1700.0 * p ** 1.5 + 80.0 * variant) / SR) * 0.06 * p
    e = np.sin(np.pi * np.minimum(p ** 0.8, 1.0)) ** 0.7 * p ** 0.8
    return ((x * 0.5 + whistle) * e * 0.55).astype(np.float32)


@lru_cache(maxsize=None)
def boom(variant, size):
    """size 0 small pop, 1 medium, 2 big"""
    r = np.random.default_rng(700 + variant * 10 + size)
    n = int((0.9 + 0.5 * size) * SR)
    t = tt(n)
    f0 = [150.0, 105.0, 80.0][size] * (0.9 + 0.1 * (variant % 3))
    thump = np.sin(2 * np.pi * np.cumsum(f0 * np.exp(-t * 9.0) + 35.0) / SR) * np.exp(-t * (14.0 - 3 * size))
    body = smooth(r.standard_normal(n), [6, 12, 20][size]) * np.exp(-t * (9.0 - 2 * size)) * 3.0
    crack = highpass(r.standard_normal(n), 5) * np.exp(-t * 55.0) * 0.5
    dens = 40.0 + 60.0 * size
    sparks = (r.random(n) < (dens / SR) * np.exp(-t * 2.2)).astype(np.float64) * r.choice([-1.0, 1.0], n)
    sparks = np.convolve(sparks, np.hanning(7), mode="same") * 4.0 * np.exp(-t * 1.4) * np.minimum(t * 20.0, 1.0)
    return (np.tanh((thump + body + crack) * 1.2) + sparks * 0.5).astype(np.float32)


def fountain(dur, gain=1.0):
    n = int(dur * SR)
    base = highpass(noise(n), 4) * 0.35
    cr = (rng.random(n) < 70.0 / SR).astype(np.float64) * rng.choice([-1.0, 1.0], n)
    cr = np.convolve(cr, np.hanning(5), mode="same") * 3.0
    return ((base + cr) * env_ar(n, min(1.5, dur / 3), dur * 0.35) * gain).astype(np.float32)


# ---------------------------------------------------------------- pitched
@lru_cache(maxsize=None)
def bell(freq, dur=1.6, decay=3.2, bright=1.0):
    n = int(dur * SR)
    t = tt(n)
    parts = [(1.0, 1.0, 1.0), (2.0, 0.55, 1.6), (2.76, 0.42 * bright, 2.2), (5.4, 0.22 * bright, 3.4), (8.93, 0.10 * bright, 5.0)]
    w = np.zeros(n)
    for ratio, amp, dm in parts:
        if freq * ratio > 12000.0:
            continue
        w += amp * np.sin(2 * np.pi * freq * ratio * t + ratio) * np.exp(-t * decay * dm)
    w += 0.25 * np.sin(2 * np.pi * freq * 1.003 * t) * np.exp(-t * decay * 0.8)   # beating
    atk = int(0.003 * SR)
    w[:atk] *= np.linspace(0, 1, atk)
    w *= env_ar(n, 0.0, 0.05)
    return (w * 0.5).astype(np.float32)


@lru_cache(maxsize=None)
def big_bell(prime, dur=7.0, decay=0.55):
    """Church-style bell: hum, prime, minor third, fifth, nominal ... (partial ratios of a real bell)."""
    n = int(dur * SR)
    t = tt(n)
    parts = [(0.5, 0.7, 0.55), (1.0, 1.0, 0.8), (1.19, 0.55, 1.0), (1.5, 0.45, 1.3), (2.0, 0.8, 1.2),
             (2.51, 0.35, 1.8), (3.0, 0.30, 2.1), (4.0, 0.26, 2.6), (5.33, 0.16, 3.4), (6.8, 0.08, 4.2)]
    w = np.zeros(n)
    for ratio, amp, dm in parts:
        if prime * ratio > 14000.0:
            continue
        w += amp * np.sin(2 * np.pi * prime * ratio * t + 0.7 * ratio) * np.exp(-t * decay * dm)
        w += 0.5 * amp * np.sin(2 * np.pi * prime * ratio * 1.0025 * t) * np.exp(-t * decay * dm * 1.05)
    strike = smooth(noise(n), 4) * np.exp(-t * 90.0) * 0.5
    atk = int(0.002 * SR)
    w[:atk] *= np.linspace(0, 1, atk)
    w *= env_ar(n, 0.0, 0.3)
    return ((w + strike) * 0.32).astype(np.float32)


@lru_cache(maxsize=None)
def pluck(freq, dur=0.5, bright=1.0):
    n = int(dur * SR)
    t = tt(n)
    w = np.zeros(n)
    for k in range(1, 9):
        if freq * k > 9000.0:
            break
        w += (1.0 / k) * np.sin(2 * np.pi * freq * k * t + 0.3 * k) * np.exp(-t * (7.0 + 5.0 * k / bright))
    w += 0.3 * np.sin(2 * np.pi * freq * 0.5 * t) * np.exp(-t * 12.0)
    atk = int(0.002 * SR)
    w[:atk] *= np.linspace(0, 1, atk)
    return (w * env_ar(n, 0.0, 0.04) * 0.55).astype(np.float32)


@lru_cache(maxsize=None)
def bass_note(midi, dur):
    f = hz(midi)
    n = int(dur * SR)
    t = tt(n)
    w = np.sin(2 * np.pi * f * t) + 0.35 * np.sin(2 * np.pi * 2 * f * t) * np.exp(-t * 8.0)
    s = np.zeros(n)
    for k in range(1, 6):
        s += (1.0 / k) * np.sin(2 * np.pi * f * k * t) * np.exp(-t * (4.0 + 6.0 * k))
    w = np.tanh((w * 0.9 + s * 0.7) * 1.3) * env_ar(n, 0.004, min(0.1, dur * 0.4))
    return (w * 0.7).astype(np.float32)


def pad(midis, dur, attack=0.5, release=0.6, bright=0.6, lfo=0.15, voices=3, width=0.004):
    """Warm detuned-saw pad, stereo (2, n). Brightness breathes with a slow LFO."""
    n = int(dur * SR)
    t = tt(n)
    outs = [np.zeros(n), np.zeros(n)]
    mod = 0.65 + 0.35 * np.sin(2 * np.pi * lfo * t + rng.uniform(0, 6.28))
    for m in midis:
        f = hz(m)
        for v in range(voices):
            d = (v - (voices - 1) / 2.0) * width
            for ch in (0, 1):
                ph = rng.uniform(0, 2 * np.pi)
                base = 2 * np.pi * f * (1.0 + d + (0.0012 if ch else -0.0012)) * t + ph
                w = np.sin(base)
                for k in range(2, 11):
                    if f * k > 7000.0:
                        break
                    a = (1.0 / k) * (bright ** (k - 1)) * (mod if k >= 3 else 1.0)
                    w = w + a * np.sin(base * k + k)
                outs[ch] += w
    scale = 1.0 / (len(midis) * voices * 1.2)
    return (np.stack(outs) * env_ar(n, attack, release) * scale).astype(np.float32)


def flute(freq, dur, vib=0.006, breath=0.03):
    n = int(dur * SR)
    t = tt(n)
    vd = vib * np.minimum(t / 0.25, 1.0)
    ph = 2 * np.pi * freq * t + (freq * vd / 5.3) * np.sin(2 * np.pi * 5.3 * t)
    w = np.sin(ph) + 0.32 * np.sin(2 * ph) + 0.10 * np.sin(3 * ph) + 0.04 * np.sin(4 * ph)
    w += breath * smooth(noise(n), 3) * np.minimum(t / 0.05, 1.0)
    return (w * env_ar(n, 0.045, min(0.16, dur * 0.4)) * 0.6).astype(np.float32)


@lru_cache(maxsize=None)
def saw_lead(freq, dur):
    n = int(dur * SR)
    t = tt(n)
    w = np.zeros(n)
    for d in (-0.009, -0.0045, 0.0, 0.0045, 0.009):
        ph = 2 * np.pi * freq * (1.0 + d) * t + rng.uniform(0, 6.28)
        for k in range(1, 15):
            if freq * k > 9000.0:
                break
            w += (1.0 / k) * np.sin(ph * k) * (0.88 ** (k - 1))
    w = np.tanh(w * 0.35) * env_ar(n, 0.012, min(0.12, dur * 0.4))
    return (w * 0.55).astype(np.float32)


@lru_cache(maxsize=None)
def tick(freq=1500.0):
    n = int(0.14 * SR)
    t = tt(n)
    w = (np.sin(2 * np.pi * freq * t) + 0.5 * np.sin(2 * np.pi * freq * 2.4 * t) + 0.25 * np.sin(2 * np.pi * freq * 3.7 * t)) * np.exp(-t * 40.0)
    return (w * 0.6).astype(np.float32)


# --------------------------------------------------------------------- music
CHORDS = {
    # name: (bass midi, chord tones around C4)
    "C": (36, [60, 64, 67]),
    "G": (43, [59, 62, 67]),
    "Am": (45, [57, 60, 64]),
    "F": (41, [57, 60, 65]),
}


def bar_chords(start, end, names):
    return [(start + i * BAR, names[i % len(names)]) for i in range(int(round((end - start) / BAR)))]


ALS_CHORDS = ["C", "G", "C", "F", "C", "G", "F", "C"]   # one per bar of Auld Lang Syne

PLAN = []
PLAN += bar_chords(0.0, 8.0, ["C", "G", "Am", "F"])
PLAN += bar_chords(8.0, 68.0, ["C", "G", "Am", "F"])
PLAN += bar_chords(68.0, 120.0, ["Am", "F", "C", "G"])
PLAN += bar_chords(120.0, 128.0, ["F", "G", "F", "G"])
PLAN += bar_chords(128.0, 140.0, ["F", "G", "F", "G", "Am", "Am"])
PLAN += bar_chords(140.0, 150.0, ["Am", "Am", "F", "F", "G"])
PLAN += bar_chords(150.0, 160.0, ["C", "G", "Am", "F", "C"])
PLAN += [(160.0 + 16.0 * v + BAR * i, c) for v in range(2) for i, c in enumerate(ALS_CHORDS)]
PLAN += bar_chords(192.0, 200.0, ["C", "F", "C", "F"])
PLAN += [(200.0, "G"), (202.0, "C"), (204.0, "C"), (206.0, "C"), (208.0, "G"), (210.0, "F"), (212.0, "C")]
PLAN.sort()

# Auld Lang Syne (traditional, public domain) in C major: (midi, beats), 4/4, one-beat pickup first.
# A: Should auld acquaintance be forgot / and never brought to mind
PH_A = [(67, 1), (72, 1.5), (72, .5), (72, 1), (76, 1), (74, 1.5), (72, .5), (74, 1), (76, 1),
        (72, 1.5), (72, .5), (76, 1), (79, 1), (81, 4)]
# B: Should auld acquaintance be forgot / and days of auld lang syne
PH_B = [(81, 1), (79, 1.5), (76, .5), (76, 1), (72, 1), (74, 1.5), (72, .5), (74, 1), (76, 1),
        (72, 1.5), (69, .5), (69, 1), (67, 1), (72, 4)]


def melody_events(notes, start, speed=1.0, trim_last=0.0):
    """(midi, start, duration) for each note; `start` is the time of the pickup. Returns events and end time."""
    ev = []
    t = start
    for i, (m, b) in enumerate(notes):
        if i == len(notes) - 1:
            b -= trim_last
        d = b * 0.5 / speed
        ev.append((m, t, d))
        t += d
    return ev, t


# ----------------------------------------------------------- arrangement helpers
def kick_at(t, gain=1.0, hard=1, depth=0.55):
    add("drums", t, kick(hard), gain * 0.95, 0.0)
    KICKS.append((t, depth))


def drum_bar(start, level, style):
    """One 2 s bar of drums. style: 'half', 'four', 'full', 'peak', 'outro'."""
    for i in range(4):
        tb = start + i * 0.5
        if style == "half":
            if i in (0, 2):
                kick_at(tb, 0.8 * level, 0, 0.35)
            add("drums", tb + 0.25, hat(0), 0.10 * level, -0.35)
        elif style == "four":
            kick_at(tb, 0.9 * level, 1, 0.5)
            if i in (1, 3):
                add("drums", tb, clap(), 0.28 * level, 0.05, plate=0.25, hall=0.06)
            add("drums", tb + 0.25, hat(0), 0.14 * level, 0.35)
            add("drums", tb, hat(2), 0.05 * level, -0.3)
        elif style in ("full", "peak"):
            kick_at(tb, (1.0 if style == "peak" else 0.92) * level, 1, 0.65 if style == "peak" else 0.55)
            if i in (1, 3):
                add("drums", tb, snare(1), 0.34 * level, 0.04, plate=0.3, hall=0.10)
                add("drums", tb, clap(), 0.22 * level, -0.1, plate=0.2)
            add("drums", tb + 0.25, hat(1 if i == 3 else 0), 0.17 * level, 0.35)
            for s in (0.0, 0.125, 0.375):
                add("drums", tb + s, hat(2), 0.07 * level, (-0.4 if s else 0.4))
            if style == "peak":
                add("drums", tb + 0.125, shaker(), 0.10 * level, -0.5)
                add("drums", tb + 0.375, shaker(), 0.10 * level, 0.5)
        elif style == "outro":
            if i in (0, 2):
                kick_at(tb, 0.6 * level, 0, 0.3)
            if i in (1, 3):
                add("drums", tb, snare(0), 0.2 * level, 0.05, plate=0.3, hall=0.1)
            add("drums", tb + 0.25, hat(0), 0.10 * level, 0.3)


BASS_PATTERNS = {
    # (offset in beats, semitones above root, length in beats)
    "sub": [(0.0, 0, 3.8)],
    "pulse": [(i * 0.5, 12 if i == 7 else 0, 0.45) for i in range(8)],
    "off": [(0.25 + i * 0.5, [0, 12, 0, 7][i % 4], 0.22) for i in range(8)],
    "drive": [(i * 0.25, [0, 0, 12, 0, 7, 0, 12, 7, 0, 0, 12, 0, 7, 12, 7, 12][i], 0.2) for i in range(16)],
}


def bass_bar(start, chord, level, style):
    root = CHORDS[chord][0]
    for off, semis, d in BASS_PATTERNS[style]:
        add("bass", start + off * 0.5, bass_note(root + semis, round(d * 0.5, 3)), level, 0.0)


def arp_bar(start, chord, level, step, hall=0.3, delay=0.25, octave=1):
    notes = CHORDS[chord][1]
    seq = [0, 1, 2, 1, 0, 2, 1, 2] if step == 8 else [0, 1, 2, 1, 2, 1, 0, 1, 0, 2, 1, 2, 0, 1, 2, 1]
    dt = BAR / len(seq)
    for i, s in enumerate(seq):
        m = notes[s] + 12 * octave + (12 if (i // 4) % 2 and step == 16 else 0)
        add("mus", start + i * dt, pluck(hz(m), 0.45, 1.0), level, 0.55 * np.sin(i * 0.9 + start), hall=hall, delay=delay)


MOTIFS = [
    [0, 2, 4, 2, 5, 4, 2, 0],
    [0, 2, 4, 5, 4, 2, 4, 0],
    [4, 2, 0, 2, 4, 5, 4, 2],
    [0, 4, 2, 5, 4, 2, 0, 2],
    [5, 4, 2, 0, 2, 4, 5, 4],
]
SCALE = [0, 2, 4, 7, 9, 12, 14, 16]


def motif_bar(start, chord, idx, level, voice="bell", sparse=False):
    notes = CHORDS[chord][1]
    pat = MOTIFS[idx % len(MOTIFS)]
    for i, step in enumerate(pat):
        if sparse and i % 2:
            continue
        m = notes[0] + 12 + SCALE[step]
        if m > notes[2] + 24:
            m -= 12
        t = start + i * 0.25
        f = hz(m)
        pan = 0.3 if i % 2 else -0.3
        if voice == "bell":
            add("lead", t, bell(f, 1.0, 4.2), level, pan, hall=0.4, delay=0.2)
        elif voice == "flute":
            add("lead", t, flute(f, 0.3), level * 1.1, pan, hall=0.3, plate=0.1, delay=0.2)
        else:
            add("lead", t, saw_lead(f, 0.26), level * 0.7, pan, hall=0.25, plate=0.1, delay=0.25)


def pad_bar(start, chord, level, atk=0.3, rel=0.35, bright=0.6, ext=0.15, low=True):
    _, notes = CHORDS[chord]
    chord_notes = ([notes[0] - 12] if low else []) + [notes[0], notes[1], notes[2], notes[2] + 12]
    add("mus", start, pad(chord_notes, BAR + ext, atk, rel, bright), level, hall=0.3)


def offbeat_stabs(t, chord, level, offsets, octave=12, hall=0.2):
    notes = CHORDS[chord][1]
    st = pad([notes[0] + octave, notes[1] + octave, notes[2] + octave], 0.25, 0.01, 0.12, 0.6, 0.0, voices=3, width=0.006)
    for off in offsets:
        add("mus", t + off, st, level, 0.0, hall=hall)


# ---------------------------------------------------------------------- build
def build_music():
    # --- intro 0-8: pad swell and a rising bell arpeggio
    add("mus", 0.0, pad([60, 67, 72, 76, 79], 8.6, 3.0, 0.6, 0.7, 0.1), 0.12, hall=0.6)
    for i, m in enumerate([72, 76, 79, 84, 88, 91, 96, 91]):
        add("lead", 0.5 + i * 0.7, bell(hz(m), 2.0, 2.6), 0.09, (-0.5 if i % 2 else 0.5), hall=0.8, delay=0.35)
    for i, semis in enumerate([0, 7, 12, 7, 4, 7, 12]):
        add("mus", 1.0 + i, pluck(hz(48 + semis), 0.9, 0.5), 0.07, 0.0, hall=0.5)

    # --- 8-150: bar-by-bar arrangement
    for bi, (t, name) in enumerate(PLAN):
        if t < 8.0 or t >= M:
            continue
        sec = float(np.clip((t - 8.0) / 120.0, 0.0, 1.0))
        if t < 128.0:
            pad_bar(t, name, 0.11 + 0.05 * sec, atk=0.4, rel=0.4, bright=0.5 + 0.25 * sec)
            if t < 23.0:
                pass
            elif t < 38.0:
                for i in range(4):
                    add("drums", t + i * 0.5 + 0.25, shaker(), 0.06, 0.3 * (1 if i % 2 else -1))
                bass_bar(t, name, 0.20, "sub")
            elif t < 53.0:
                drum_bar(t, 0.8, "half")
                bass_bar(t, name, 0.24, "sub")
            elif t < 68.0:
                drum_bar(t, 0.85, "four")
                bass_bar(t, name, 0.24, "pulse")
            elif t < 98.0:
                drum_bar(t, 0.95, "full")
                bass_bar(t, name, 0.26, "off" if t < 83.0 else "pulse")
            else:
                drum_bar(t, 1.0, "peak")
                bass_bar(t, name, 0.28, "drive" if t >= 113.0 else "pulse")
            arp_bar(t, name, 0.07 + 0.03 * sec, 8 if t < 53.0 else 16, hall=0.35, delay=0.3)
            if 15.0 <= t < 38.0:
                motif_bar(t, name, bi, 0.10, "bell", sparse=True)
            elif 38.0 <= t < 68.0:
                motif_bar(t, name, bi, 0.11, "bell")
            elif t >= 68.0:
                motif_bar(t, name, bi + 3, 0.11, "flute")
                if t >= 83.0:
                    motif_bar(t, name, bi + 3, 0.05, "bell")
            if t >= 98.0:
                offbeat_stabs(t, name, 0.14, (0.25, 0.75, 1.25, 1.75), hall=0.15)
            if t >= 120.0:   # snare build over the last four bars of the slides
                k = int((t - 120.0) / BAR)
                hits = [8, 8, 12, 16][min(k, 3)]
                for i in range(hits):
                    add("drums", t + i * (BAR / hits), snare(1), 0.16 + 0.06 * (k + i / hits), 0.1 * np.sin(i), plate=0.3)
        elif t < 140.0:   # GET READY: drums thin out, suspended pads
            lv = (t - 128.0) / 12.0
            pad_bar(t, name, 0.14, atk=0.5, rel=0.5, bright=0.7)
            bass_bar(t, name, 0.18 + 0.05 * lv, "sub")
            for i in range(4):
                kick_at(t + i * 0.5, 0.5 + 0.35 * lv, 0, 0.45)
                add("drums", t + i * 0.5 + 0.25, hat(0), 0.08 + 0.05 * lv, 0.3 * (1 if i % 2 else -1))
            if int((t - 128.0) / BAR) % 2 == 1:
                add("drums", t + 1.5, clap(), 0.2, 0.0, plate=0.3)
            arp_bar(t, name, 0.07, 16, hall=0.4, delay=0.35)
            motif_bar(t, name, bi, 0.08, "bell", sparse=True)
        else:             # 140-150: tense countdown, tremolo-ish pad on Am / F / G
            lv = (t - 140.0) / 10.0
            notes = CHORDS[name][1]
            add("mus", t, pad([notes[0] - 12, notes[0], notes[1], notes[2]], BAR + 0.1, 0.6, 0.3, 0.8, 0.5), 0.12 + 0.05 * lv, hall=0.3)
            bass_bar(t, name, 0.20, "sub")

    # tension pieces for 140-150
    add("fx", M - 14.0, riser(14.0), 0.34, 0.0, hall=0.15)
    add("fx", M - 38.0, riser(8.0, 150.0, 1400.0), 0.13, 0.0)
    add("fx", M - 8.0, riser(8.0, 400.0, 3200.0), 0.22, 0.0)
    for k in range(10):   # one tick per digit 10..1 (digits show at M-10+k)
        t = M - 10.0 + k
        add("lead", t, tick(1300.0 + k * 70.0), 0.38 + 0.035 * k, -0.25 if k % 2 else 0.25, plate=0.15)
        add("lead", t + 0.5, tick(900.0 + k * 40.0), 0.15, 0.0)
        if k >= 2:
            kick_at(t, 0.55 + 0.05 * k, 1, 0.4)
        if k >= 5:
            kick_at(t + 0.5, 0.35 + 0.05 * (k - 5), 0, 0.3)
    t, gap, i = M - 4.0, 0.25, 0   # snare roll that speeds up into midnight
    while t < M - 0.05:
        add("drums", t, snare(1), 0.16 + 0.34 * (1.0 - (M - t) / 4.0), 0.12 * np.sin(i), plate=0.3, hall=0.1)
        t += gap
        gap = max(gap * 0.88, 0.045)
        i += 1
    for i, f in enumerate([140.0, 120.0, 100.0, 90.0]):
        add("drums", M - 1.0 + i * 0.25, tom(f), 0.35, [-0.4, -0.1, 0.1, 0.4][i], hall=0.2)

    # --- the big midnight hit at exactly M (a 0.22 s vacuum in master() precedes it)
    add("fx", M, impact(1), 0.9, 0.0, hall=0.12)
    add("fx", M, crash(3.2), 0.55, 0.0, hall=0.25)
    kick_at(M, 1.0, 1, 0.75)
    add("drums", M, snare(1), 0.5, 0.0, plate=0.3, hall=0.3)
    add("drums", M, clap(), 0.35, 0.0, hall=0.3)
    add("mus", M, pad([36, 43, 48, 55, 60, 64, 67, 72, 76], 6.0, 0.005, 1.6, 0.9, 0.2, voices=3, width=0.005), 0.20, hall=0.4)
    for mm, g in ((48, 0.20), (60, 0.20), (67, 0.18), (72, 0.18), (76, 0.14), (79, 0.12), (84, 0.10)):
        add("lead", M, bell(hz(mm), 4.0, 1.2), g, 0.0, hall=0.6)
    for mm in (72, 76, 79, 84):
        add("lead", M, saw_lead(hz(mm), 1.8), 0.12, 0.0, hall=0.4, plate=0.1)
    # twelve strokes, one per beat (150, 150.5 ... 155.5): the first is a big layered bell
    add("lead", M, big_bell(hz(48), 8.0, 0.45), 0.85, 0.0, hall=0.35)
    for k in range(12):
        tk = M + k * 0.5
        add("lead", tk, big_bell(hz(55 if k % 4 == 0 else 60), 6.0, 0.7), 0.55 - 0.012 * k, ((-1) ** k) * 0.15, hall=0.45)
        if k % 2 == 0:
            add("lead", tk, bell(hz(84), 1.4, 3.0), 0.12, ((-1) ** k) * 0.35, hall=0.5)
    add("bass", M, bass_note(36, 1.8), 0.55, 0.0)
    add("bass", M + 2.0, bass_note(43, 1.8), 0.40, 0.0)

    # --- 150-160: celebration
    for bi, (t, name) in enumerate(PLAN):
        if t < M or t >= 160.0:
            continue
        pad_bar(t, name, 0.17, atk=0.08, rel=0.3, bright=0.8)
        drum_bar(t, 1.0, "peak")
        bass_bar(t, name, 0.30, "drive")
        arp_bar(t, name, 0.09, 16, hall=0.3, delay=0.3, octave=1)
        motif_bar(t, name, bi + 3, 0.09, "saw")
        motif_bar(t, name, bi + 1, 0.07, "bell")
        offbeat_stabs(t, name, 0.14, (0.25, 0.75, 1.25, 1.75))
        if t > M and bi % 2 == 0:
            add("fx", t - 1.0, reverse_crash(1.0), 0.18, 0.0)
            add("fx", t, crash(2.5), 0.28, 0.0, hall=0.2)
    # '2027' written in the sky (Year2027 in Sky.shader): the digits wipe in from M+2.2 to M+3.8,
    # hold, then fade out M+8.2 .. M+10.7. One rising bell per digit, then a shimmer.
    for i, mm in enumerate([84, 88, 91, 96]):
        add("lead", M + 2.2 + i * 0.4, bell(hz(mm), 2.0, 2.4), 0.14, (-0.6 + 0.4 * i), hall=0.7, delay=0.4)
    for i, mm in enumerate([79, 83, 86, 91, 95, 98, 103, 107]):
        add("lead", M + 2.2 + i * 0.2, bell(hz(mm), 1.0, 5.0), 0.05, (-0.7 if i % 2 else 0.7), hall=0.7)
    pent = [84, 86, 88, 91, 93, 96, 98, 100]
    r2 = np.random.default_rng(55)
    tc = M + 3.9
    while tc < M + 8.2:
        add("lead", tc, bell(hz(int(r2.choice(pent))), 1.2, 4.0), 0.04, r2.uniform(-0.8, 0.8), hall=0.8, delay=0.4)
        tc += r2.uniform(0.12, 0.35)
    add("fx", M + 9.8, reverse_crash(0.9), 0.22, 0.0, hall=0.2)

    # "BLOODED.AC" written in the sky (BloodedWrite in Sky.shader) at M+11.5 and M+43.5: the letters wipe in over 2.2 s,
    # one soft rising bell per letter (pentatonic, fits the tune), and a small shimmer at the end.
    for ts, lvl in ((M + 11.5, 0.06), (M + 43.5, 0.08)):
        for i, mm in enumerate([84, 86, 88, 91, 93, 96, 98, 100, 103, 108]):
            add("lead", ts + i * 0.22, bell(hz(mm), 1.4, 3.0), lvl, -0.7 + 0.15 * i, hall=0.7, delay=0.4)
        add("fx", ts + 2.4, reverse_crash(0.6), 0.10, 0.0, hall=0.2)

    # --- 160-192 Auld Lang Syne. Pickup at 159.5; bar 1 at 160; phrase B pickup at 167.5; next verse pickup at 175.5.
    for v in range(2):
        vs = 160.0 + 16.0 * v
        ev_a, end_a = melody_events(PH_A, vs - 0.5, 1.0, trim_last=1.0)   # last note 3 beats, then the pickup of B
        ev_b, _ = melody_events(PH_B, end_a, 1.0, trim_last=(1.0 if v == 0 else 0.0))
        for m, tn, d in ev_a + ev_b:
            f = hz(m)
            if v == 0:
                add("lead", tn, flute(f, d * 0.98 + 0.05), 0.30, -0.05, hall=0.4, plate=0.12)
                add("lead", tn, bell(f * 2.0, 1.6, 3.4), 0.06, 0.3, hall=0.6, delay=0.2)
            else:
                add("lead", tn, flute(f, d * 0.98 + 0.05), 0.24, -0.15, hall=0.35, plate=0.1)
                add("lead", tn, saw_lead(f, d * 0.95 + 0.05), 0.11, 0.2, hall=0.3, plate=0.1)
                add("lead", tn, bell(f * 2.0, 1.4, 3.0), 0.07, 0.4, hall=0.5, delay=0.2)
        for i, c in enumerate(ALS_CHORDS):
            bt = vs + i * BAR
            pad_bar(bt, c, 0.13 if v == 0 else 0.17, atk=0.4, rel=0.4, bright=0.55 if v == 0 else 0.7)
            arp_bar(bt, c, 0.07 if v == 0 else 0.08, 8 if v == 0 else 16, hall=0.45, delay=0.35, octave=0)
            if v == 0:
                bass_bar(bt, c, 0.24, "pulse")
                drum_bar(bt, 0.8, "four")      # four on the floor from 160, the edit needs a beat
            else:
                bass_bar(bt, c, 0.28, "pulse")
                drum_bar(bt, 0.9, "full")
        add("bass", vs + 13.5, bass_note(43, 0.5), 0.2, 0.0)   # bar 7: F, then G on beat 4
    add("fx", 176.0 - 2.0, reverse_crash(2.0), 0.28, 0.0, hall=0.2)   # lift into verse 2
    add("fx", 176.0, crash(3.0), 0.35, 0.0, hall=0.25)
    add("fx", 160.0 - 0.6, reverse_crash(0.6), 0.15, 0.0, hall=0.2)
    r3 = np.random.default_rng(77)   # lantern chimes, sparse
    tc = M + 12.0
    while tc < M + 40.0:
        add("lead", tc, bell(hz(int(r3.choice([84, 88, 91, 93, 96]))), 1.4, 3.6), 0.035, r3.uniform(-0.8, 0.8), hall=0.8, delay=0.4)
        tc += r3.uniform(0.7, 1.6)

    # --- 192-204 finale. The M+42 volley runs 192 .. 201.2.
    fs = M + 42.0
    for bi, (t, name) in enumerate(PLAN):
        if t < fs or t >= 202.0:
            continue
        pad_bar(t, name, 0.20, atk=0.05, rel=0.25, bright=0.85)
        drum_bar(t, 1.15, "peak")
        bass_bar(t, name, 0.32, "drive")
        arp_bar(t, name, 0.10, 16, hall=0.25, delay=0.3, octave=1)
        offbeat_stabs(t, name, 0.12, (0.0, 0.5, 1.0, 1.5))
        if int((t - fs) / BAR) % 2 == 0:
            add("fx", t, crash(2.8), 0.34, 0.0, hall=0.2)
        add("fx", t - 0.5, reverse_crash(0.5), 0.12, 0.0)
    # the tune at double speed: A then B (191.75 .. 200.0)
    ev_a, end_a = melody_events(PH_A, fs - 0.25, 2.0, trim_last=1.0)
    ev_b, _ = melody_events(PH_B, end_a, 2.0)
    for m, tn, d in ev_a + ev_b:
        f = hz(m)
        dd = min(d, 0.9)
        add("lead", tn, saw_lead(f, dd * 0.95 + 0.05), 0.22, 0.0, hall=0.3, plate=0.1, delay=0.15)
        add("lead", tn, bell(f * 2.0, 1.2, 3.4), 0.08, 0.3, hall=0.4)
        add("lead", tn, flute(f / 2.0, dd * 0.95 + 0.05), 0.10, -0.3, hall=0.3)
    for i, m in enumerate([72, 76, 79, 84, 88, 91, 96, 100]):   # run up to the last burst
        add("lead", 200.0 + i * 0.125, bell(hz(m), 1.4, 3.0), 0.12, (-0.5 if i % 2 else 0.5), hall=0.6)
    add("fx", 200.0, riser(2.0, 600.0, 3600.0), 0.25, 0.0)
    for i in range(16):
        add("drums", 200.0 + i * 0.125, snare(1), 0.16 + 0.016 * i, 0.1 * np.sin(i), plate=0.3)
    # final chord at 202
    add("fx", 202.0, impact(1), 0.8, 0.0, hall=0.2)
    add("fx", 202.0, crash(4.0), 0.55, 0.0, hall=0.3)
    kick_at(202.0, 1.0, 1, 0.7)
    add("mus", 202.0, pad([36, 48, 55, 60, 64, 67, 72, 76, 79], 4.5, 0.01, 2.0, 0.85, 0.2), 0.22, hall=0.5)
    for mm, g in ((60, 0.20), (72, 0.17), (79, 0.14), (84, 0.12)):
        add("lead", 202.0, bell(hz(mm), 4.0, 1.1), g, 0.0, hall=0.6)
    add("lead", 202.0, big_bell(hz(48), 8.0, 0.45), 0.55, 0.0, hall=0.4)
    for mm in (72, 76, 79, 84):
        add("lead", 202.0, saw_lead(hz(mm), 2.0), 0.12, 0.0, hall=0.4, plate=0.1)
    add("bass", 202.0, bass_note(36, 2.0), 0.5, 0.0)

    # --- outro 204-214: music-box ALS phrase B (pickup A at 205.5, final C held 212 -> 214)
    add("mus", 204.0, pad([48, 55, 60, 64, 67], 10.0, 1.2, 4.0, 0.5, 0.1), 0.11, hall=0.7)
    ev, _ = melody_events(PH_B, 205.5, 1.0)
    for m, tn, d in ev:
        f = hz(m)
        add("lead", tn, bell(f, 3.0 if d > 2.0 else 1.6, 2.2, 0.8), 0.17, 0.0, hall=0.7, delay=0.3)
        add("lead", tn, flute(f, min(d, 2.0) * 0.98 + 0.1), 0.05, 0.0, hall=0.8)
    for i, (t, c) in enumerate([(206.0, "C"), (208.0, "G"), (210.0, "F"), (212.0, "C")]):
        add("bass", t, bass_note(CHORDS[c][0], 1.8), 0.16, 0.0)
        notes = CHORDS[c][1]
        for j in range(8):
            mm = notes[[0, 1, 2, 1][j % 4]] + 12 * (1 + j // 4)
            add("mus", t + j * 0.25, pluck(hz(mm), 0.6, 0.6), 0.04, 0.5 * np.sin(j + i), hall=0.8)
    for i, m in enumerate([96, 100, 103, 108]):
        add("lead", 212.0 + i * 0.3, bell(hz(m), 2.0, 3.0), 0.04, (-0.6 + 0.4 * i), hall=0.9)

    # --- slide cues: reverse crash into each start, bell and soft crash on it
    # Cut cues for the edit: a hit on every cut (whoosh into the 2 s cuts), bigger on the title slam and the owner card
    for i, t0 in enumerate(SLIDE_STARTS):
        add("fx", t0 - 0.3, whoosh(i % 6), 0.08, 0.5 * np.sin(i * 1.7), hall=0.1)
        add("fx", t0, impact(0), 0.10, 0.0, hall=0.1)
        add("lead", t0, bell(hz(88), 1.2, 3.0), 0.04, 0.0, hall=0.5)
    for i, t0 in enumerate(FAST_STARTS):
        add("fx", t0, impact(0), 0.09, 0.0, hall=0.05)
        add("drums", t0, clap(), 0.10, 0.4 * np.sin(i * 2.3), plate=0.2)
    add("fx", TITLE_START - 0.8, reverse_crash(0.8), 0.18, 0.0, hall=0.2)
    add("fx", TITLE_START, crash(2.4), 0.26, 0.0, hall=0.2)
    add("fx", TITLE_START, impact(1), 0.30, 0.0, hall=0.2)
    for i in range(16):   # snare run-up into the finale, 188 to 192
        add("drums", 188.0 + i * 0.25, snare(1), 0.07 + 0.012 * i, 0.1 * np.sin(i), plate=0.3)
    add("fx", OWNER_START - 1.0, reverse_crash(1.0), 0.12, 0.0, hall=0.2)
    add("fx", OWNER_START, crash(2.0), 0.12, 0.0, hall=0.2)
    add("lead", OWNER_START, bell(hz(88), 1.8, 2.8), 0.09, 0.0, hall=0.6)
    add("lead", OWNER_START + 0.12, bell(hz(95), 1.4, 3.2), 0.05, 0.2, hall=0.6)
    add("fx", 128.0 - 1.0, reverse_crash(1.0), 0.18, 0.0)   # GET READY card
    add("fx", 128.0, crash(2.4), 0.20, 0.0, hall=0.3)
    add("lead", 128.0, bell(hz(84), 2.0, 2.4), 0.10, 0.0, hall=0.6)
    add("fx", 140.0 - 0.4, reverse_crash(0.4), 0.10, 0.0)   # digit 10

    # --- fireworks: launch whoosh at burst - 0.75, boom at the burst
    for vi, (name, s0, dt, count, level) in enumerate(VOLLEYS):
        for k in range(count):
            tb = s0 + k * dt
            if name == "midnight" and k == 0:
                size = 2
            elif name in ("midnight", "party", "count", "outro"):
                size = 1
            else:
                size = 1 if k % 4 == 0 else 0
            var = (k * 7 + vi * 3) % 6
            pan = 0.7 * np.sin(k * 2.1 + vi)
            if dt >= 0.5:
                add("fx", tb - LAUNCH, whoosh(var), 0.20 * level, pan, hall=0.1)
            add("fx", tb, boom(var, size), 0.30 * level, pan, hall=0.35 if size > 0 else 0.2)

    # --- fountains ignite at M-10 (half strength), M and M+42 (Fountains() in Sky.shader)
    add("fx", 110.0, fountain(29.5, 0.3), 0.08, 0.0, hall=0.1)   # build-up fountains (110 to M-10.5)
    add("fx", M - 10.0, fountain(9.7, 0.5), 0.12, 0.0, hall=0.1)
    add("fx", M, fountain(24.0, 0.9), 0.14, 0.0, hall=0.1)
    add("fx", M + 42.0, fountain(15.0, 0.9), 0.13, 0.0, hall=0.1)
    # party volley and finale openers
    add("fx", M + 8.0, crash(2.4), 0.25, 0.0, hall=0.25)
    add("fx", M + 42.0, crash(3.0), 0.30, 0.0, hall=0.3)
    add("fx", M + 42.0, impact(0), 0.5, 0.0, hall=0.2)
    kick_at(M + 42.0, 1.0, 1, 0.7)


# ------------------------------------------------------------- processing
def convolve_block(x, h, block=1 << 17):
    nfft = 1
    while nfft < block + len(h):
        nfft <<= 1
    H = np.fft.rfft(h, nfft)
    out = np.zeros(len(x) + len(h), dtype=np.float32)
    for i in range(0, len(x), block):
        seg = x[i:i + block]
        if not np.any(seg):
            continue
        y = np.fft.irfft(np.fft.rfft(seg, nfft) * H, nfft)
        n = min(nfft, len(out) - i)
        out[i:i + n] += y[:n].astype(np.float32)
    return out[:len(x)]


def make_ir(seconds, seed, predelay=0.02):
    r = np.random.default_rng(seed)
    n = int(seconds * SR)
    t = tt(n)
    chans = []
    for ch in range(2):
        x = r.standard_normal(n)
        mid, dark = smooth(x, 5), smooth(x, 14)
        mv = np.clip(t / (seconds * 0.7), 0.0, 1.0)
        y = x * (1 - mv) ** 2 + mid * 2 * mv * (1 - mv) + dark * mv ** 2 * 1.4   # tail darkens over time
        y *= np.exp(-t * (6.9 / seconds)) * np.minimum(t * 40.0, 1.0)
        chans.append(np.concatenate([np.zeros(int(predelay * SR) + ch * 40), y]))
    size = max(len(c) for c in chans)
    chans = [np.pad(c, (0, size - len(c))) for c in chans]
    return [c / np.sqrt(np.sum(c ** 2)) for c in chans]


def pingpong(bus, delay_s=0.375, fb=0.5):
    """Dotted-eighth ping-pong delay (6 taps) of the delay send."""
    d = int(delay_s * SR)
    mono = (bus.l + bus.r) * 0.5
    ol = np.zeros(N, dtype=np.float32)
    orr = np.zeros(N, dtype=np.float32)
    for j in range(1, 7):
        tgt = ol if j % 2 else orr
        tgt[j * d:] += mono[:N - j * d] * np.float32(0.7 * fb ** (j - 1))
    return ol, orr


def sidechain_curve():
    duck = np.ones(N, dtype=np.float32)
    for t, depth in KICKS:
        i0 = int(round(t * SR))
        if i0 >= N:
            continue
        n = min(int(0.32 * SR), N - i0)
        g = (1.0 - depth * np.exp(-(np.arange(n) / SR) / 0.085)).astype(np.float32)
        duck[i0:i0 + n] = np.minimum(duck[i0:i0 + n], g)
    return duck


def master():
    duck = sidechain_curve()
    out_l = np.zeros(N, dtype=np.float32)
    out_r = np.zeros(N, dtype=np.float32)
    for name, b in BUS.items():
        if name in ("mus", "bass"):
            k = duck
        elif name == "lead":
            k = 0.6 + 0.4 * duck
        else:
            k = 1.0
        out_l += b.l * k
        out_r += b.r * k
        b.l = b.r = None
    dl, dr = pingpong(SEND_DELAY)
    out_l += dl * 0.55
    out_r += dr * 0.55
    hall_ir = make_ir(3.6, 11, 0.025)
    plate_ir = make_ir(1.1, 12, 0.008)
    rv = 0.6 + 0.4 * duck
    out_l += convolve_block(SEND_HALL.l, hall_ir[0]) * rv * 0.85
    out_r += convolve_block(SEND_HALL.r, hall_ir[1]) * rv * 0.85
    out_l += convolve_block(SEND_PLATE.l, plate_ir[0]) * 0.55
    out_r += convolve_block(SEND_PLATE.r, plate_ir[1]) * 0.55

    # 0.22 s vacuum right before midnight so the hit lands from near silence; M itself is untouched
    a, b = int((M - 0.22) * SR), int(round(M * SR))
    ramp = int(0.02 * SR)
    vac = np.full(b - a, 0.04, dtype=np.float32)
    vac[:ramp] = np.linspace(1.0, 0.04, ramp)
    out_l[a:b] *= vac
    out_r[a:b] *= vac

    # a touch of extra stereo width
    mid = (out_l + out_r) * 0.5
    side = (out_l - out_r) * 0.5 * 1.25
    out_l, out_r = mid + side, mid - side

    # dynamics plan (dB): calm intro, building slides, countdown, midnight, party, finale, outro
    pts = [(0.0, -3.0), (8.0, -3.5), (38.0, -3.5), (98.0, -1.0), (128.0, -1.5), (140.0, -1.5), (149.0, 0.0),
           (150.0, 2.0), (160.0, 0.0), (176.0, 0.0), (192.0, 2.0), (202.0, 2.0), (204.0, -1.0), (214.0, -3.0)]
    cur = (10.0 ** (np.interp(np.arange(N) / SR, [p[0] for p in pts], [p[1] for p in pts]) / 20.0)).astype(np.float32)
    out_l *= cur
    out_r *= cur

    # limiter: 10 ms peak blocks, fast attack (min over neighbours), slow release
    thr = 0.80
    pk = np.maximum(np.abs(out_l), np.abs(out_r))
    blk = SR // 100
    nb = N // blk
    pb = pk[:nb * blk].reshape(nb, blk).max(axis=1)
    need = np.minimum(1.0, thr / np.maximum(pb, 1e-6))
    need = np.minimum(need, np.minimum(np.roll(need, 1), np.roll(need, -1)))
    sm = need.copy()
    for i in range(1, nb):
        sm[i] = min(need[i], sm[i - 1] + (1.0 - sm[i - 1]) * 0.03)
    for i in range(nb - 2, -1, -1):
        sm[i] = min(sm[i], sm[i + 1] + (1.0 - sm[i + 1]) * 0.5)
    env = np.interp(np.arange(N), (np.arange(nb) + 0.5) * blk, sm).astype(np.float32)
    out_l *= env
    out_r *= env
    out_l = np.tanh(out_l * 1.05) / np.tanh(1.05)
    out_r = np.tanh(out_r * 1.05) / np.tanh(1.05)

    s = 0.708 / max(np.max(np.abs(out_l)), np.max(np.abs(out_r)), 1e-6)   # peak -3 dBFS (leaves room for mp3 overshoot)
    out_l *= s
    out_r *= s
    fi = int(0.05 * SR)
    out_l[:fi] *= np.linspace(0, 1, fi)
    out_r[:fi] *= np.linspace(0, 1, fi)
    fo = int(2.5 * SR)
    ramp = np.linspace(1, 0, fo) ** 1.5
    out_l[-fo:] *= ramp
    out_r[-fo:] *= ramp
    return out_l, out_r


def write_wav(out_l, out_r):
    st = np.empty(2 * N, dtype=np.int16)
    st[0::2] = np.clip(out_l * 32767.0, -32767, 32767).astype(np.int16)
    st[1::2] = np.clip(out_r * 32767.0, -32767, 32767).astype(np.int16)
    with wave.open(str(WAV), "wb") as f:
        f.setnchannels(2)
        f.setsampwidth(2)
        f.setframerate(SR)
        f.writeframes(st.tobytes())


def report(out_l, out_r):
    pk = max(np.max(np.abs(out_l)), np.max(np.abs(out_r)))
    print(f"length {N / SR:.1f} s, peak {20 * np.log10(pk):.1f} dBFS")
    for a, b, label in [(0, 8, "intro"), (8, 128, "slides"), (128, 140, "get ready"), (140, 150, "countdown"),
                        (150, 160, "celebration"), (160, 176, "ALS verse 1"), (176, 192, "ALS verse 2"),
                        (192, 204, "finale"), (204, 214, "outro")]:
        seg = np.concatenate([out_l[int(a * SR):int(b * SR)], out_r[int(a * SR):int(b * SR)]])
        print(f"  {a:>3}-{b:<3} {label:<12} rms {20 * np.log10(np.sqrt(np.mean(seg ** 2)) + 1e-9):6.1f} dBFS")


def main():
    print("composing...")
    build_music()
    print(f"{len(KICKS)} kicks, mixing...")
    out_l, out_r = master()
    write_wav(out_l, out_r)
    print("wav done", WAV)
    report(out_l, out_r)
    if shutil.which("ffmpeg"):
        mp3 = OUT / "sound.mp3"
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(WAV), "-codec:a", "libmp3lame", "-b:a", "192k", str(mp3)], check=True)
        print("mp3 done", mp3, f"{mp3.stat().st_size / 1e6:.2f} MB")
        res = subprocess.run(["ffmpeg", "-hide_banner", "-nostats", "-i", str(mp3), "-af", "ebur128=peak=true", "-f", "null", "-"],
                             capture_output=True, text=True)
        print(res.stderr[res.stderr.rfind("Summary:"):] if "Summary:" in res.stderr else res.stderr[-400:])
    else:
        print("ffmpeg not found: only sound.wav was written")


if __name__ == "__main__":
    main()
