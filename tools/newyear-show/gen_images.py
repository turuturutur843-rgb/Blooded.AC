#!/usr/bin/env python3
"""Generate the New Year 2027 card images for the Unity builder."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ROOT = Path(__file__).resolve().parent
OUT = ROOT / "Assets" / "Textures"
OUT.mkdir(parents=True, exist_ok=True)
FONTS = Path("C:/Windows/Fonts")
LINUX = {
    "georgiab.ttf": ("/usr/share/fonts/truetype/google-fonts/ofl/gelasio/Gelasio[wght].ttf", "Bold"),
    "bahnschrift.ttf": ("/usr/share/fonts/truetype/google-fonts/ofl/montserrat/Montserrat[wght].ttf", "Medium"),
}

GOLD = (255, 217, 138, 255)
GOLD_DEEP = (232, 180, 86, 255)
CREAM = (255, 246, 228, 255)
SOFT = (236, 224, 255, 235)
PLATE = (8, 12, 32, 205)
PLATE_EDGE = (255, 210, 130, 210)


def font(name, size):
    """Windows fonts when present, otherwise look-alike Linux fonts (used when generating off-Windows)."""
    if (FONTS / name).is_file():
        return ImageFont.truetype(str(FONTS / name), size)
    path, variation = LINUX[name]
    f = ImageFont.truetype(path, size)
    try:
        f.set_variation_by_name(variation)
    except Exception:
        pass
    return f


def spaced(draw, cx, y, text, fnt, fill, tracking=0.0, anchor="ma"):
    """Draw text with extra letter spacing, centered on cx. Returns width."""
    widths = [draw.textlength(ch, font=fnt) for ch in text]
    total = sum(widths) + tracking * max(0, len(text) - 1)
    x = cx - total / 2
    for ch, w in zip(text, widths):
        draw.text((x, y), ch, font=fnt, fill=fill, anchor="la")
        x += w + tracking
    return total


def glow_text(base, cx, y, text, fnt, fill, tracking=0.0, glow=(255, 190, 90, 140), blur=18):
    layer = Image.new("RGBA", base.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    spaced(d, cx, y, text, fnt, glow, tracking)
    layer = layer.filter(ImageFilter.GaussianBlur(blur))
    base.alpha_composite(layer)
    d = ImageDraw.Draw(base)
    spaced(d, cx, y, text, fnt, fill, tracking)


def plate(base, box, radius=48, fill=PLATE, edge=PLATE_EDGE, width=5, inner=True):
    d = ImageDraw.Draw(base)
    d.rounded_rectangle(box, radius=radius, fill=fill, outline=edge, width=width)
    if inner:
        inset = 16
        d.rounded_rectangle([box[0] + inset, box[1] + inset, box[2] - inset, box[3] - inset],
                            radius=max(8, radius - 10), outline=(255, 217, 138, 90), width=2)


def divider(d, cx, y, width):
    d.line([cx - width // 2, y, cx - 26, y], fill=GOLD_DEEP, width=4)
    d.line([cx + 26, y, cx + width // 2, y], fill=GOLD_DEEP, width=4)
    d.polygon([(cx, y - 12), (cx + 12, y), (cx, y + 12), (cx - 12, y)], fill=GOLD)


def card(name, size, kicker, big, sub, big_size=170, sub_size=54, plate_box=None):
    w, h = size
    img = Image.new("RGBA", size, (0, 0, 0, 0))
    cx = w // 2
    box = plate_box or [36, 36, w - 36, h - 36]
    plate(img, box)
    d = ImageDraw.Draw(img)
    y = box[1] + 74
    if kicker:
        spaced(d, cx, y, kicker, font("bahnschrift.ttf", 46), GOLD_DEEP, 9.0)
        y += 78
    big_font = font("georgiab.ttf", big_size)
    glow_text(img, cx, y - 8, big, big_font, GOLD, tracking=4.0)
    y += int(big_size * 1.22)
    d = ImageDraw.Draw(img)
    divider(d, cx, y + 4, min(w - 300, 980))
    y += 46
    if isinstance(sub, str):
        sub = [sub]
    for line in sub:
        spaced(d, cx, y, line, font("bahnschrift.ttf", sub_size), CREAM, 5.0)
        y += int(sub_size * 1.45)
    img.save(OUT / f"{name}.png")


def digit(name, text):
    w = h = 640
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    cx = w // 2
    fnt = font("georgiab.ttf", 430 if len(text) == 1 else 380)
    glow_text(img, cx, 60 if len(text) == 1 else 110, text, fnt, (255, 232, 170, 255), tracking=6.0,
              glow=(255, 175, 70, 190), blur=26)
    d = ImageDraw.Draw(img)
    spaced(d, cx, 560, "HAPPY NEW YEAR", font("bahnschrift.ttf", 40), (255, 220, 150, 230), 8.0)
    img.save(OUT / f"{name}.png")


def clock_assets():
    """Glyph atlas for the live clock: 6 columns x 2 rows, cells 320x448 (0-9 then colon)."""
    cw, ch = 320, 448
    atlas = Image.new("RGBA", (cw * 6, ch * 2), (0, 0, 0, 0))
    fnt = font("bahnschrift.ttf", 340)
    try:
        fnt.set_variation_by_name("Bold")   # Montserrat fallback; Bahnschrift keeps its own weight
    except Exception:
        pass
    for g in range(11):
        ch_text = str(g) if g < 10 else ":"
        cell = Image.new("RGBA", (cw, ch), (0, 0, 0, 0))
        layer = Image.new("RGBA", (cw, ch), (0, 0, 0, 0))
        ImageDraw.Draw(layer).text((cw // 2, ch - 90), ch_text, font=fnt, fill=(255, 190, 90, 150), anchor="ms")
        layer = layer.filter(ImageFilter.GaussianBlur(14))
        cell.alpha_composite(layer)
        ImageDraw.Draw(cell).text((cw // 2, ch - 90), ch_text, font=fnt, fill=(255, 255, 255, 255), anchor="ms")
        atlas.alpha_composite(cell, ((g % 6) * cw, (g // 6) * ch))
    atlas.save(OUT / "clock_digits.png")
    label = Image.new("RGBA", (1400, 200), (0, 0, 0, 0))
    glow_text(label, 700, 46, "NEW YEAR 2027 IN", font("bahnschrift.ttf", 84), GOLD, tracking=16.0, glow=(255, 190, 90, 120), blur=14)
    label.save(OUT / "card_clocklabel.png")


import os
# docs/ holds the real menu screenshots: <repo>/docs when this runs from tools/newyear-show, or set BLOODED_DOCS
DOCS = Path(os.environ.get("BLOODED_DOCS") or (ROOT.parent.parent / "docs"))
SLIDE = (2048, 1152)

# crop boxes (pixels) inside the real menu screenshots in docs/
MENU_BOXES = {
    "fly": (168, 98, 968, 610),
    "items": (1032, 98, 1832, 610),
    "search": (168, 1322, 968, 2192),
    "hand": (1030, 1322, 1850, 1900),
}


def shot(path, box=None, fit=(1000, 800), radius=34, border=GOLD_DEEP):
    """Crop a real screenshot, scale it to fit, give it rounded corners, a border and a soft glow."""
    im = Image.open(path).convert("RGBA")
    if box:
        im = im.crop(box)
    k = min(fit[0] / im.width, fit[1] / im.height)
    im = im.resize((max(1, int(im.width * k)), max(1, int(im.height * k))), Image.LANCZOS)
    pad = 40
    out = Image.new("RGBA", (im.width + pad * 2, im.height + pad * 2), (0, 0, 0, 0))
    glow = Image.new("RGBA", out.size, (0, 0, 0, 0))
    ImageDraw.Draw(glow).rounded_rectangle([pad - 6, pad - 6, pad + im.width + 6, pad + im.height + 6],
                                           radius=radius + 6, fill=(255, 170, 70, 120))
    out.alpha_composite(glow.filter(ImageFilter.GaussianBlur(20)))
    mask = Image.new("L", im.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, im.width - 1, im.height - 1], radius=radius, fill=255)
    bg = Image.new("RGBA", im.size, (12, 14, 30, 255))
    bg.alpha_composite(im)
    out.paste(bg, (pad, pad), mask)
    ImageDraw.Draw(out).rounded_rectangle([pad, pad, pad + im.width - 1, pad + im.height - 1],
                                          radius=radius, outline=border, width=4)
    return out


def wrap(draw, text, fnt, width, tracking):
    words, lines, cur = text.split(), [], ""
    for w in words:
        trial = (cur + " " + w).strip()
        tw = sum(draw.textlength(c, font=fnt) for c in trial) + tracking * (len(trial) - 1)
        if tw <= width or not cur:
            cur = trial
        else:
            lines.append(cur)
            cur = w
    if cur:
        lines.append(cur)
    return lines


def slide(name, number, title, lines, images, text_w=760, title_size=122, line_size=50, text_x=96):
    """A 2048x1152 'best of 2026' slide: title and lines on the left, real menu pictures on the right.
    images = list of (PIL image, centre_x, centre_y)."""
    w, h = SLIDE
    img = Image.new("RGBA", SLIDE, (0, 0, 0, 0))
    plate(img, [28, 28, w - 28, h - 28], radius=56)
    d = ImageDraw.Draw(img)
    x = text_x
    y = 118
    d.text((x, y), f"BEST OF BLOODED.AC  \u2022  {number:02d}", font=font("bahnschrift.ttf", 38), fill=GOLD_DEEP, anchor="la")
    y += 74
    tfont = font("georgiab.ttf", title_size)
    for t in wrap(d, title, tfont, text_w, 2):
        layer = Image.new("RGBA", SLIDE, (0, 0, 0, 0))
        ImageDraw.Draw(layer).text((x, y), t, font=tfont, fill=(255, 190, 90, 140), anchor="la")
        img.alpha_composite(layer.filter(ImageFilter.GaussianBlur(14)))
        d = ImageDraw.Draw(img)
        d.text((x, y), t, font=tfont, fill=GOLD, anchor="la")
        y += int(title_size * 1.12)
    y += 22
    d.polygon([(x, y), (x + 14, y + 14), (x, y + 28), (x - 14, y + 14)], fill=GOLD)
    d.line([x + 30, y + 14, x + 330, y + 14], fill=GOLD_DEEP, width=4)
    y += 74
    lfont = font("bahnschrift.ttf", line_size)
    for line in lines:
        parts = wrap(d, line, lfont, text_w - 40, 1)
        d.ellipse([x, y + 17, x + 14, y + 31], fill=GOLD_DEEP)
        for p in parts:
            d.text((x + 38, y), p, font=lfont, fill=CREAM, anchor="la")
            y += int(line_size * 1.3)
        y += 20
    for pic, cx, cy in images:
        img.alpha_composite(pic, (int(cx - pic.width / 2), int(cy - pic.height / 2)))
    img.save(OUT / f"{name}.png")


def blood_drop(size, scale=1.0):
    """Simple original droplet icon, drawn with polygons (used where no screenshot exists)."""
    s = int(size * scale)
    im = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    r = s * 0.30
    cx, cy = s / 2, s * 0.62
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(255, 40, 70, 255))
    d.polygon([(cx, s * 0.06), (cx - r * 0.93, cy - r * 0.35), (cx + r * 0.93, cy - r * 0.35)], fill=(255, 40, 70, 255))
    d.ellipse([cx - r * 0.55, cy - r * 0.2, cx - r * 0.2, cy + r * 0.35], fill=(255, 150, 160, 200))
    return im


def chips(items, width=900, size=52):
    """Stack of rounded 'command' chips (original art, not a screenshot)."""
    fnt = font("bahnschrift.ttf", size)
    gap = 36
    hh = size + 64
    im = Image.new("RGBA", (width + 80, len(items) * (hh + gap) + 40), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    y = 40
    for label, accent in items:
        d.rounded_rectangle([40, y, 40 + width, y + hh], radius=34, fill=(40, 10, 24, 235), outline=accent, width=5)
        d.ellipse([40 + 34, y + hh // 2 - 14, 40 + 62, y + hh // 2 + 14], fill=accent)
        d.text((40 + 100, y + hh // 2), label, font=fnt, fill=CREAM, anchor="lm")
        y += hh + gap
    return im


def slides():
    menu = DOCS / "menu.png"
    right = 1470          # centre x of the picture area
    mid = SLIDE[1] // 2 + 6
    # 1 flying
    slide("card_s1_fly", 1, "FLYING", ["Joystick Fly and Velo Fly", "Head Fly, Iron Man, Up and Down", "Fly Towards Gun"],
          [(shot(menu, MENU_BOXES["fly"], (1160, 860)), right, mid)])
    # 2 items
    slide("card_s2_items", 2, "ITEMS", ["Spawn, edit and loot items", "Item Kit, Bags, Builder, Prefabs", "Goop Builds and Inventions"],
          [(shot(menu, MENU_BOXES["items"], (1160, 860)), right, mid)])
    # 3 themes (big grid, names readable)
    slide("card_s3_themes", 3, "20 THEMES", ["From Blooded Red to Mint", "Dark, neon and light looks", "Pick yours in Settings"],
          [(shot(DOCS / "themes.png", None, (1260, 1020)), 1380, mid)], text_w=560, title_size=104, line_size=44)
    # 4 emote wheel
    slide("card_s4_emotes", 4, "EMOTE WHEEL", ["A wheel of emotes under your thumb", "Dance Moves, Electro Swing, Fresh", "and a lot more"],
          [(shot(DOCS / "emote-wheel.png", None, (860, 900), radius=60), right, mid)])
    # 5 plugins
    pl = DOCS / "plugins.png"
    slide("card_s5_plugins", 5, "PLUGINS", ["Add-ons made by other people", "Hand Lasers, Item Fountain and more", "Only turn on plugins you trust"],
          [(shot(pl, (45, 100, 835, 605), (740, 470)), 1530, 330),
           (shot(pl, (910, 100, 1700, 605), (740, 470)), 1530, 830)], text_w=700, line_size=46)
    # 6 search and hand
    slide("card_s6_search", 6, "SEARCH AND HAND", ["Type to find any mod or setting", "Hold the menu on your hand", "or float it in front of you"],
          [(shot(menu, MENU_BOXES["search"], (600, 760)), 1060, mid),
           (shot(menu, MENU_BOXES["hand"], (500, 430)), 1700, mid)], text_w=600, title_size=92, line_size=42)
    # 7 blood bot (no screenshot exists, so original art)
    slide("card_s7_bot", 7, "BLOOD BOT", ["Spawn items just by asking", "Voice commands and text to speech", "Room-wide item actions"],
          [(chips([("SPAWN ITEMS", (255, 60, 90, 255)), ("VOICE COMMANDS", (255, 190, 90, 255)),
                   ("TEXT TO SPEECH", (255, 60, 90, 255)), ("ROOM-WIDE ITEM ACTIONS", (255, 190, 90, 255))], 960, 50), right, mid),
           (blood_drop(200), 1020, 168)])
    # 8 car mode and more
    slide("card_s8_more", 8, "CAR MODE AND MORE", ["Get in and drive anywhere", "A remote menu that asks for consent", "Plus Joystick Fly and Velo Fly"],
          [(chips([("CAR MODE", (255, 190, 90, 255)), ("CONSENT-BASED REMOTE MENU", (255, 60, 90, 255)),
                   ("JOYSTICK FLY  \u2022  VELO FLY", (255, 190, 90, 255))], 1000, 46), right, mid)], title_size=104)


def owner_card():
    """THE OWNER OF BLOODED.AC, with BLOODEDVR big underneath."""
    size = (1900, 1000)
    img = Image.new("RGBA", size, (0, 0, 0, 0))
    plate(img, [28, 28, size[0] - 28, size[1] - 28], radius=64)
    cx = size[0] // 2
    glow_text(img, cx, 285, "THE OWNER OF BLOODED.AC", font("bahnschrift.ttf", 78), CREAM, tracking=6, glow=(255, 190, 90, 90), blur=10)
    d = ImageDraw.Draw(img)
    divider(d, cx, 430, 640)
    glow_text(img, cx, 490, "BLOODEDVR", font("georgiab.ttf", 205), GOLD, tracking=4)
    img.save(OUT / "card_owner.png")


def main():
    clock_assets()
    # Intro (0-3 s)
    card("card_intro", (1400, 600), "DECEMBER 31, 2026", "NEW YEAR 2027",
         "BLOODED.AC  \u2022  A LOOK BACK AT 2026", big_size=104, sub_size=46)

    # Countdown digits
    for n in range(1, 11):
        digit(f"digit{n}", str(n))

    # Main title (13-21 s)
    card("card_title", (1900, 1000), "BLOODED.AC PRESENTS", "BLOODED.AC", ["THE BEST OF BLOODED.AC"],
         big_size=210, sub_size=76)

    slides()

    # Finale build (81-93 s)
    card("card_2027", (1500, 860), "GET READY", "2027", ["THE FINAL MOMENTS OF 2026"],
         big_size=260, sub_size=52)

    # Midnight (93-109 s)
    card("card_happy", (1900, 1000), None, "HAPPY NEW YEAR!", ["2027  \u2022  BLOODED.AC"],
         big_size=170, sub_size=66)

    # The owner (shown after the best-of slides)
    owner_card()

    # Outro: thanks to the community
    card("card_thanks", (1900, 1000), None, "THANK YOU", ["TO THE BLOODED.AC COMMUNITY", "FOR AN INCREDIBLE 2026!", "SEE YOU IN 2027"],
         big_size=210, sub_size=58)
    print("images done")


if __name__ == "__main__":
    main()
