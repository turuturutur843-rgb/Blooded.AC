#!/usr/bin/env python3
"""Rebuild Assets/Show.prefab, the card materials and Assets/timeline.bytes without opening Unity.

This mirrors Assets/Editor/NewYearBuild.cs (node order, card positions and timings, haptics, timeline format).
Keep the two in sync: if you change the show in one, change it in the other.

It does NOT build the AssetBundle. The bundle (quest-<hash>.bundle) still has to be built in Unity
(Blooded > Build New Year Android Bundle, or the batch command in README-NEWYEAR.md), which also compiles the
shaders into it. Unity re-creates the same files itself when it builds, so this script is for keeping the repo's
committed prefab/timeline/materials in step with the build script.

Usage (from tools/newyear-show):  python regen_assets.py
"""
import hashlib
import re
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parent
ASSETS = ROOT / "Assets"

# ------------------------------------------------------------------ the show (mirror of NewYearBuild.cs)
MIDNIGHT = 150.0
END = MIDNIGHT + 64.0
HIDE_FROM = 0.2
HIDE_TO = END - 1.4

SLIDE_COUNT = 8
SLIDE_LEN = 2.0
FAST_LEN = 1.0
SLIDE_START = MIDNIGHT + 10.0                     # 160
FAST_START = SLIDE_START + SLIDE_COUNT * SLIDE_LEN   # 176
TITLE_START = FAST_START + SLIDE_COUNT * FAST_LEN    # 184
OWNER_START = MIDNIGHT + 40.5                     # 190.5
THANKS_START = OWNER_START + 13.0                 # 203.5
GET_READY_START = 128.0
SLIDE_NAMES = ["fly", "items", "themes", "emotes", "plugins", "search", "bot", "more"]


def card(node, tex, w, h, pos, start, end, fade_in=0.55, fade_out=0.5, rise=0.10, punch=0.0):
    return dict(node=node, tex=tex, w=w, h=h, pos=pos, start=start, end=end,
                fade_in=fade_in, fade_out=fade_out, rise=rise, punch=punch)


def card_list():
    lst = [
        card("intro", "card_intro", 7.4, 3.17, (0, 5.2, 8.5), 0.15, 12.0, 0.5, 0.4),
        card("year2027", "card_2027", 9.8, 5.62, (0, 6.6, 12.0), GET_READY_START, MIDNIGHT - 10.5, 0.7, 0.6),
        card("happy", "card_happy", 12.6, 6.63, (0, 6.9, 13.0), MIDNIGHT, SLIDE_START, 0.35, 0.08, 0.18),
    ]
    for i in range(SLIDE_COUNT):
        t0 = SLIDE_START + i * SLIDE_LEN
        lst.append(card(f"slide{i + 1}", f"card_s{i + 1}_{SLIDE_NAMES[i]}", 8.9, 5.0, (0, 6.65, 11.5),
                        t0, t0 + SLIDE_LEN, 0.05, 0.05, 0.0, 1.0 if i % 2 == 0 else -1.0))
    for i in range(SLIDE_COUNT):
        t0 = FAST_START + i * FAST_LEN
        lst.append(card(f"fast{i + 1}", f"card_s{i + 1}_{SLIDE_NAMES[i]}", 8.9, 5.0, (0, 6.65, 11.5),
                        t0, t0 + FAST_LEN, 0.04, 0.04, 0.0, -1.3 if i % 2 == 0 else 1.3))
    lst.append(card("title", "card_title", 12.0, 6.32, (0, 6.9, 12.5), TITLE_START, OWNER_START, 0.05, 0.05, 0.0, 1.6))
    lst.append(card("owner", "card_owner", 11.4, 6.0, (0, 6.8, 12.5), OWNER_START, THANKS_START + 0.4, 0.08, 0.8, 0.0, 1.6))
    lst.append(card("thanks", "card_thanks", 12.0, 6.32, (0, 6.9, 12.5), THANKS_START, MIDNIGHT + 62.5, 0.12, 0.9, 0.0, 1.2))
    return lst


def all_cards():
    """Cards in node order after show, sky, confetti: digits, the card list, clock label."""
    cards = []
    for n in range(10, 0, -1):
        start = MIDNIGHT - 10.0 + (10 - n)
        cards.append(card(f"digit{n}", f"digit{n}", 3.3, 3.3, (0, 6.3, 9.5), start, start + 1.0, 0.14, 0.2, 0.28))
    cards += card_list()
    cards.append(card("clocklabel", "card_clocklabel", 4.6, 0.66, (0, 3.55, 10.8), 0.3, MIDNIGHT + 2.4, 0.9, 1.2, 0.12))
    return cards


def highlight_starts():
    t = [SLIDE_START + i * SLIDE_LEN for i in range(SLIDE_COUNT)]
    t += [FAST_START + i * FAST_LEN for i in range(SLIDE_COUNT)]
    t.append(TITLE_START)
    return t


def build_buzzes():
    b = []
    M = MIDNIGHT
    for k in range(10):
        b.append((M - 10.0 + k, 0.15 + 0.03 * k, 0.08))
    for t in highlight_starts():
        b.append((t, 0.30, 0.10))
    b.append((OWNER_START, 0.45, 0.18))
    b.append((THANKS_START, 0.35, 0.15))
    b.append((M, 1.0, 0.45))
    for k in range(1, 12):
        b.append((M + 0.5 * k, 0.55 - 0.03 * k, 0.08))
    b.append((M + 2.2, 0.35, 0.20))
    b.append((M + 8.0, 0.4, 0.15))
    b.append((M + 10.0, 0.25, 0.12))
    b.append((M + 26.0, 0.35, 0.15))
    b.append((M + 42.0, 0.7, 0.25))
    b.append((M + 52.0, 0.8, 0.30))
    b.append((M + 60.0, 0.3, 0.15))
    b.sort(key=lambda x: x[0])
    return b


# ------------------------------------------------------------------ timeline.bytes
def fnv_names(names):
    h = 2166136261
    for name in names:
        for c in name.encode("ascii"):
            h = ((h ^ c) * 16777619) & 0xFFFFFFFF
        h = ((h ^ ord("/")) * 16777619) & 0xFFFFFFFF
    return h


def write_timeline(node_names, spans, buzzes):
    start = 128 + len(spans) * 12 + len(buzzes) * 12
    out = bytearray()
    out += b"SSHW"
    out += struct.pack("<I", 1)
    out += struct.pack("<f", 0.0)
    out += struct.pack("<f", END)
    out += struct.pack("<f", HIDE_FROM)
    out += struct.pack("<f", HIDE_TO)
    out += struct.pack("<f", 0.0)
    out += struct.pack("<f", 1.0)
    out += struct.pack("<i", len(node_names))
    out += struct.pack("<I", fnv_names(node_names[1:]))
    out += struct.pack("<I", 0)
    out += struct.pack("<I", len(spans))
    out += struct.pack("<I", len(buzzes))
    out += struct.pack("<I", start)
    out += struct.pack("<I", 0)
    out += struct.pack("<I", 0)
    out += struct.pack("<f", 2.0) + struct.pack("<f", 2.0)
    out += struct.pack("<f", 0.0) + struct.pack("<f", 0.0) + struct.pack("<f", 4.0)
    out += struct.pack("<f", 14.45)
    out += bytes(128 - len(out))
    for node, a, b in spans:
        out += struct.pack("<I", node) + struct.pack("<f", a) + struct.pack("<f", b)
    for t, strength, seconds in buzzes:
        out += struct.pack("<f", t) + struct.pack("<f", strength) + struct.pack("<f", seconds)
    return bytes(out)


def read_timeline(data):
    count = struct.unpack_from("<i", data, 32)[0]
    n_spans = struct.unpack_from("<I", data, 44)[0]
    n_buzz = struct.unpack_from("<I", data, 48)[0]
    spans, buzzes = [], []
    o = 128
    for _ in range(n_spans):
        n, a, b = struct.unpack_from("<Iff", data, o)
        spans.append((n, a, b))
        o += 12
    for _ in range(n_buzz):
        buzzes.append(struct.unpack_from("<fff", data, o))
        o += 12
    return count, spans, buzzes


# ------------------------------------------------------------------ prefab and materials
def fmt(v):
    s = f"{v:.6g}"
    return s


def guid_of(meta_path):
    m = re.search(r"guid: ([0-9a-f]{32})", meta_path.read_text(encoding="utf-8"))
    return m.group(1)


def new_id(name, salt):
    return int(hashlib.sha256(f"{salt}:{name}".encode()).hexdigest()[:15], 16) | (1 << 60)


def parse_docs(text):
    parts = re.split(r"(?m)^(?=--- !u!)", text)
    header, docs = parts[0], parts[1:]
    return header, docs


def doc_info(doc):
    m = re.match(r"--- !u!(\d+) &(\d+)\n(\w+):", doc)
    return int(m.group(1)), int(m.group(2)), m.group(3)


def main():
    prefab_path = ASSETS / "Show.prefab"
    header, docs = parse_docs(prefab_path.read_text(encoding="utf-8"))

    # index existing nodes by name
    nodes = {}
    byid = {}
    for d in docs:
        kind, fid, cls = doc_info(d)
        byid[fid] = d
    for d in docs:
        kind, fid, cls = doc_info(d)
        if cls == "GameObject":
            name = re.search(r"m_Name: (.*)", d).group(1).strip()
            comps = [int(x) for x in re.findall(r"component: \{fileID: (\d+)\}", d)]
            nodes[name] = dict(go=fid, comps=comps)
    root = nodes["Show"]
    root_tr = root["comps"][0]
    keep = {"Show", "sky", "confetti", "clock"}

    # template: a card made from slide5
    tmpl = nodes["slide5"]
    t_docs = [byid[tmpl["go"]], byid[tmpl["comps"][0]], byid[tmpl["comps"][1]], byid[tmpl["comps"][2]]]
    t_ids = [tmpl["go"]] + tmpl["comps"]
    t_name = "slide5"
    t_pos = "m_LocalPosition: {x: 0, y: 6.65, z: 11.5}"
    t_scale = "m_LocalScale: {x: 8.9, y: 5, z: 1}"
    t_mat_guid = guid_of(ASSETS / "Materials" / "slide5.mat.meta")
    card_shader_guid = guid_of(ASSETS / "Shaders" / "Card.shader.meta")
    assert t_pos in t_docs[1] and t_scale in t_docs[1] and t_mat_guid in t_docs[3]

    cards = all_cards()
    node_order = ["show", "sky", "confetti"] + [c["node"] for c in cards[:10]] + [c["node"] for c in cards[10:-1]] + ["clocklabel", "clock"]
    assert node_order[3] == "digit10" and node_order[-2] == "clocklabel"

    # --- materials
    mat_template = (ASSETS / "Materials" / "slide1.mat").read_text(encoding="utf-8")
    mat_meta_template = (ASSETS / "Materials" / "slide1.mat.meta").read_text(encoding="utf-8")
    tex_guid_old = re.search(r"_MainTex:\n        m_Texture: \{fileID: 2800000, guid: ([0-9a-f]{32})", mat_template).group(1)
    new_docs = []
    child_ids = {}
    for c in cards:
        name = c["node"]
        # texture guid (create a meta for textures that have none yet, e.g. the new owner card)
        tex_png = ASSETS / "Textures" / (c["tex"] + ".png")
        tex_meta = tex_png.with_suffix(".png.meta")
        if not tex_meta.exists():
            src = (ASSETS / "Textures" / "card_thanks.png.meta").read_text(encoding="utf-8")
            old = guid_of(ASSETS / "Textures" / "card_thanks.png.meta")
            g = hashlib.md5(("tex:" + c["tex"]).encode()).hexdigest()
            tex_meta.write_text(src.replace(old, g), encoding="utf-8")
        tex_guid = guid_of(tex_meta)

        mat_path = ASSETS / "Materials" / (name + ".mat")
        meta_path = ASSETS / "Materials" / (name + ".mat.meta")
        if meta_path.exists():
            mat_guid = guid_of(meta_path)
        else:
            mat_guid = hashlib.md5(("mat:" + name).encode()).hexdigest()
            old = guid_of(ASSETS / "Materials" / "slide1.mat.meta")
            meta_path.write_text(mat_meta_template.replace(old, mat_guid), encoding="utf-8")
        floats = [("_Bob", 0.008), ("_End", c["end"]), ("_FadeIn", c["fade_in"]), ("_FadeOut", c["fade_out"]),
                  ("_Punch", c["punch"]), ("_Rise", c["rise"]), ("_Start", c["start"])]
        body = mat_template.replace("m_Name: slide1", f"m_Name: {name}")
        body = body.replace(tex_guid_old, tex_guid)
        body = re.sub(r"    m_Floats:\n(?:    - .*\n)+", "    m_Floats:\n" + "".join(f"    - {k}: {fmt(v)}\n" for k, v in floats), body)
        assert card_shader_guid in body
        mat_path.write_text(body, encoding="utf-8")

        # --- prefab documents
        if name in nodes:
            go, tr, mf, mr = nodes[name]["go"], *nodes[name]["comps"]
        else:
            go, tr, mf, mr = (new_id(name, k) for k in ("go", "tr", "mf", "mr"))
        child_ids[name] = tr
        pos = "m_LocalPosition: {x: %s, y: %s, z: %s}" % tuple(fmt(v) for v in c["pos"])
        scale = "m_LocalScale: {x: %s, y: %s, z: 1}" % (fmt(c["w"]), fmt(c["h"]))
        for d, oid, nid in zip(t_docs, t_ids, (go, tr, mf, mr)):
            pass
        for i, d in enumerate(t_docs):
            t = d
            for oid, nid in zip(t_ids, (go, tr, mf, mr)):
                t = t.replace(str(oid), str(nid))
            t = t.replace(f"m_Name: {t_name}\n", f"m_Name: {name}\n")
            t = t.replace(t_pos, pos).replace(t_scale, scale).replace(t_mat_guid, mat_guid)
            new_docs.append(t)

    # --- keep root, sky, confetti, clock; rebuild the root's child list
    kept_docs = []
    for nm in keep:
        for fid in [nodes[nm]["go"]] + nodes[nm]["comps"]:
            d = byid[fid]
            if nm == "Show" and fid == root_tr:
                child_order = ["sky", "confetti"] + [c["node"] for c in cards[:-1]] + ["clocklabel", "clock"]
                # cards[:-1] ends before clocklabel; clocklabel is cards[-1]
                child_order = ["sky", "confetti"] + [c["node"] for c in cards] + ["clock"]
                lines = []
                for nmc in child_order:
                    tid = nodes[nmc]["comps"][0] if nmc in ("sky", "confetti", "clock") else child_ids[nmc]
                    lines.append(f"  - {{fileID: {tid}}}\n")
                d = re.sub(r"  m_Children:\n(?:  - \{fileID: \d+\}\n)+", "  m_Children:\n" + "".join(lines), d)
            kept_docs.append(d)

    # --- node order must be: show, sky, confetti, digits, card list, clocklabel, clock
    order_check = ["show", "sky", "confetti"] + [c["node"] for c in cards] + ["clock"]
    assert order_check == node_order, (order_check[:6], node_order[:6])

    prefab = header + "".join(kept_docs + new_docs)
    prefab_path.write_text(prefab, encoding="utf-8")

    # --- timeline
    spans = []
    idx = {n: i for i, n in enumerate(node_order)}
    spans.append((idx["confetti"], MIDNIGHT - 0.2, END - 1.6))
    for c in cards:
        spans.append((idx[c["node"]], c["start"], c["end"]))
    spans.append((idx["clock"], 0.3, MIDNIGHT + 2.6))
    # C# adds spans in creation order: confetti, digits, card list, clocklabel, clock
    data = write_timeline(node_order, spans, build_buzzes())
    (ASSETS / "timeline.bytes").write_bytes(data)
    print(f"nodes={len(node_order)} spans={len(spans)} buzzes={len(build_buzzes())} timeline={len(data)} bytes")
    print("Now build the bundle in Unity (README-NEWYEAR.md) so the prefab and shaders are packed into quest-<hash>.bundle")


if __name__ == "__main__":
    main()
