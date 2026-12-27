import math
import struct
import sys
import wave
import zlib

import numpy as np
from PIL import Image, ImageDraw, ImageFont

RATE = 24000
FONT_SIZE = 56
ATLAS = (1024, 512)
PAD = 3
WHITE = 16


def text(value):
    data = value.encode("utf-8")
    return struct.pack("<i", len(data)) + data


def bake_font(path):
    font = ImageFont.truetype(path, FONT_SIZE)
    ascent, descent = font.getmetrics()
    letters = list(range(32, 127)) + list(range(161, 256)) + [0x2022, 0x2026, 0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D]
    atlas = Image.new("L", ATLAS, 0)
    atlas.paste(255, (0, 0, WHITE, WHITE))
    x, y, row = WHITE + PAD, 0, 0
    glyphs = []
    for code in letters:
        letter = chr(code)
        advance = font.getlength(letter)
        left, top, right, bottom = font.getbbox(letter, anchor="ls")
        width, height = right - left, bottom - top
        if width <= 0 or height <= 0:
            glyphs.append((code, advance, (0, 0, 0, 0), (0, 0, 0, 0)))
            continue
        cell = (width + 2 * PAD, height + 2 * PAD)
        if x + cell[0] > ATLAS[0]:
            x, y, row = 0, y + row, 0
        if y + cell[1] > ATLAS[1]:
            raise SystemExit("the atlas is too small")
        tile = Image.new("L", cell, 0)
        ImageDraw.Draw(tile).text((PAD - left, PAD - top), letter, font=font, fill=255, anchor="ls")
        atlas.paste(tile, (x, y))
        box = (left - 1, -top + 1, right + 1, -bottom - 1)
        uv = ((x + PAD - 1) / ATLAS[0], (y + PAD - 1) / ATLAS[1], (x + PAD + width + 1) / ATLAS[0], (y + PAD + height + 1) / ATLAS[1])
        glyphs.append((code, advance, box, uv))
        x += cell[0]
        row = max(row, cell[1])
    out = struct.pack("<ii4fi", ATLAS[0], ATLAS[1], FONT_SIZE, ascent, descent, ascent + descent, len(glyphs))
    for code, advance, box, uv in glyphs:
        out += struct.pack("<if4f4f", code, advance, *box, *uv)
    return out + atlas.tobytes()


def tone(seconds, start, end=None, shape="sine"):
    count = int(seconds * RATE)
    end = start if end is None else end
    pitch = np.geomspace(start, end, count)
    phase = 2 * np.pi * np.cumsum(pitch) / RATE
    if shape == "square":
        return np.sign(np.sin(phase))
    if shape == "triangle":
        return 2 / np.pi * np.arcsin(np.sin(phase))
    return np.sin(phase)


def noise(seconds, seed, smooth=1):
    values = np.random.default_rng(seed).uniform(-1, 1, int(seconds * RATE))
    if smooth > 1:
        values = np.convolve(values, np.ones(smooth) / smooth, mode="same")
    return values


def fade(wave, attack, release, curve=2.0):
    count = len(wave)
    time = np.arange(count) / RATE
    rise = np.clip(time / max(attack, 1e-4), 0, 1)
    fall = np.clip((count / RATE - time) / max(release, 1e-4), 0, 1) ** curve
    return wave * rise * fall


def mix(*parts):
    length = max(start + len(wave) for start, wave in parts)
    out = np.zeros(length)
    for start, wave in parts:
        out[start:start + len(wave)] += wave
    return out


def at(seconds):
    return int(seconds * RATE)


def finish(wave, level):
    peak = float(np.max(np.abs(wave))) or 1.0
    return np.round(wave / peak * level * 32767).astype("<i2")


def menu_sounds():
    clips = {}
    clips["softOpen"] = mix((0, fade(tone(0.09, 520), 0.004, 0.08)), (at(0.07), fade(tone(0.16, 780), 0.004, 0.15)))
    clips["softClose"] = mix((0, fade(tone(0.09, 780), 0.004, 0.08)), (at(0.07), fade(tone(0.14, 520), 0.004, 0.13)))
    chime = lambda pitch, seconds: fade(tone(seconds, pitch) + 0.35 * tone(seconds, pitch * 2.01) + 0.15 * tone(seconds, pitch * 3.02), 0.003, seconds, 3.0)
    clips["chimeOpen"] = mix((0, chime(660, 0.35)), (at(0.09), chime(880, 0.35)), (at(0.18), chime(1320, 0.45)))
    clips["chimeClose"] = mix((0, chime(1320, 0.3)), (at(0.09), chime(880, 0.3)), (at(0.18), chime(660, 0.4)))
    clips["popOpen"] = fade(tone(0.11, 240, 900), 0.002, 0.07)
    clips["popClose"] = fade(tone(0.11, 900, 240), 0.002, 0.07)
    clips["glassOpen"] = mix((0, fade(tone(0.5, 1568) + 0.5 * tone(0.5, 2349) + 0.25 * tone(0.5, 3136), 0.002, 0.5, 4.0)), (0, fade(noise(0.02, 1), 0.001, 0.02) * 0.4))
    clips["glassClose"] = mix((0, fade(tone(0.4, 1175) + 0.5 * tone(0.4, 1760), 0.002, 0.4, 4.0)), (0, fade(noise(0.02, 2), 0.001, 0.02) * 0.4))
    step = lambda pitch: fade(tone(0.06, pitch, shape="square"), 0.002, 0.02)
    clips["retroOpen"] = mix((0, step(392)), (at(0.06), step(523)), (at(0.12), step(784)))
    clips["retroClose"] = mix((0, step(784)), (at(0.06), step(523)), (at(0.12), step(392)))
    sweep = lambda low, high: fade(noise(0.28, 3, 12) * np.linspace(low, high, at(0.28)), 0.05, 0.2)
    clips["breezeOpen"] = mix((0, sweep(0.3, 1.0)), (at(0.1), fade(tone(0.2, 700, 1100), 0.02, 0.18) * 0.5))
    clips["breezeClose"] = mix((0, sweep(1.0, 0.3)), (0, fade(tone(0.2, 1100, 700), 0.02, 0.18) * 0.5))

    clips["tick"] = mix((0, fade(noise(0.012, 4), 0.0005, 0.012)), (0, fade(tone(0.03, 1900), 0.0005, 0.03) * 0.6))
    clips["pop"] = fade(tone(0.06, 520, 180), 0.001, 0.05)
    clips["click"] = mix((0, fade(noise(0.006, 5), 0.0003, 0.006)), (at(0.004), fade(tone(0.02, 3200), 0.0005, 0.02) * 0.5), (at(0.004), fade(tone(0.03, 240), 0.001, 0.03)))
    clips["bubble"] = fade(tone(0.09, 380, 1100), 0.004, 0.04)
    clips["blip"] = fade(tone(0.05, 988, shape="square"), 0.001, 0.02)
    clips["thud"] = mix((0, fade(tone(0.09, 150, 70), 0.001, 0.08)), (0, fade(noise(0.01, 6, 6), 0.0005, 0.01) * 0.5))
    clips["key"] = mix((0, fade(noise(0.02, 7, 3), 0.0005, 0.02) * 0.8), (at(0.002), fade(tone(0.035, 1250, 900), 0.0005, 0.035) * 0.5))
    clips["drop"] = fade(tone(0.12, 1400, 500, "triangle"), 0.002, 0.1)
    clips["notify"] = mix((0, chime(988, 0.25)), (at(0.11), chime(1319, 0.4)))
    levels = {"softOpen": 0.5, "softClose": 0.5, "chimeOpen": 0.55, "chimeClose": 0.55, "glassOpen": 0.5, "glassClose": 0.5, "retroOpen": 0.3, "retroClose": 0.3,
              "blip": 0.3, "breezeOpen": 0.6, "breezeClose": 0.6, "notify": 0.5}
    return [(name, finish(wave, levels.get(name, 0.6))) for name, wave in clips.items()]


def purple_sound():
    def hum(seconds, pitch, wobble, seed):
        count = at(seconds)
        time = np.arange(count) / RATE
        bend = pitch * (1 + 0.012 * np.sin(2 * np.pi * wobble * time))
        phase = 2 * np.pi * np.cumsum(bend) / RATE
        body = np.sin(phase) + 0.5 * np.sin(2 * phase) + 0.25 * np.sin(3.01 * phase)
        return body * (0.8 + 0.2 * np.sin(2 * np.pi * wobble * 2.7 * time)) + 0.08 * noise(seconds, seed, 20)

    red = fade(hum(8.1, 82, 3.0, 11), 0.35, 0.25) * np.linspace(0.45, 1.0, at(8.1))
    blue = fade(hum(6.2, 196, 5.0, 12), 0.35, 0.25) * np.linspace(0.4, 0.9, at(6.2))
    rise = fade(tone(5.2, 110, 440) * np.linspace(0.0, 0.6, at(5.2)) ** 2, 0.5, 0.1)
    merge = fade(tone(1.9, 147) + tone(1.9, 220) + 0.6 * tone(1.9, 294) + 0.4 * tone(1.9, 587), 0.08, 0.5) * np.linspace(0.7, 1.3, at(1.9))
    crack = fade(noise(0.25, 13, 2), 0.002, 0.24, 3.0) * 1.2
    swell = fade(noise(1.7, 14, 30) * np.linspace(0.1, 1.0, at(1.7)) ** 2, 0.3, 0.05)
    blast = fade(noise(3.6, 15, 6), 0.004, 3.5, 2.5) * 1.6
    boom = fade(tone(2.6, 95, 32), 0.004, 2.5) * 1.8
    tail = fade(tone(3.4, 330, 60) + 0.5 * tone(3.4, 495, 90), 0.01, 3.3, 2.0) * 0.7
    wave = mix((at(0.5), red), (at(2.4), blue), (at(3.2), rise), (at(8.6), merge), (at(8.6), crack), (at(8.6), swell), (at(10.3), blast), (at(10.3), boom), (at(10.3), tail))
    return [("Purple Blast", finish(np.tanh(wave * 0.7), 0.8))]


def pack_clips(clips):
    out = struct.pack("<i", len(clips))
    for name, samples in clips:
        out += text(name) + struct.pack("<i", len(samples)) + samples.tobytes()
        out += b"\0" * (-len(out) % 4)
    return out


def jingle(path):
    note = lambda pitch, seconds: fade(tone(seconds, pitch) + 0.4 * tone(seconds, pitch * 2.0) + 0.12 * tone(seconds, pitch * 3.0), 0.004, seconds, 2.5)
    wave_form = mix((0, note(523.25, 0.5)), (at(0.14), note(659.25, 0.5)), (at(0.28), note(783.99, 0.5)), (at(0.42), note(1046.5, 1.1)), (at(0.42), note(1318.5, 1.1) * 0.5))
    with wave.open(path, "wb") as file:
        file.setnchannels(1)
        file.setsampwidth(2)
        file.setframerate(RATE)
        file.writeframes(finish(wave_form, 0.6).tobytes())
    print(path)


def main():
    font_path, target = sys.argv[1], sys.argv[2]
    if len(sys.argv) > 3:
        jingle(sys.argv[3])
    entries = [("font", bake_font(font_path)), ("sounds", pack_clips(menu_sounds())), ("effects", pack_clips(purple_sound()))]
    table = b""
    body = b""
    for name, data in entries:
        packed = zlib.compress(data, 9)
        table += text(name) + text(name) + struct.pack("<iii", len(body), len(packed), len(data))
        body += packed
    with open(target, "wb") as file:
        file.write(b"SLUI" + struct.pack("<i", len(entries)) + table + body)
    print(target, len(b"SLUI") + 4 + len(table) + len(body), "bytes")


main()
