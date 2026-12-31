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


def main():
    clock_assets()
    # Intro (0-3 s)
    card("card_intro", (1400, 600), "DECEMBER 31, 2026", "NEW YEAR 2027",
         "BLOODED.AC  \u2022  A LOOK BACK AT 2026", big_size=104, sub_size=46)

    # Countdown digits
    for n in range(1, 11):
        digit(f"digit{n}", str(n))

    # Main title (13-21 s)
    card("card_title", (1900, 1000), "BLOODED.AC PRESENTS", "BLOODED.AC", ["THE BEST OF 2026"],
         big_size=210, sub_size=76)

    # Highlights
    card("card_bloodbot", (1700, 860), "2026 HIGHLIGHT  \u2022  01", "BLOOD BOT",
         ["SPAWN ITEMS  \u2022  VOICE COMMANDS", "AND MORE"], big_size=190, sub_size=52)
    card("card_inventions", (1700, 860), "2026 HIGHLIGHT  \u2022  02", "INVENTIONS",
         ["THEMES  \u2022  EMOTE WHEEL  \u2022  PLUGINS"], big_size=190, sub_size=52)
    card("card_carmode", (1700, 860), "2026 HIGHLIGHT  \u2022  03", "CAR MODE",
         ["GET IN AND DRIVE ANYWHERE"], big_size=190, sub_size=52)
    card("card_community", (1700, 860), "2026 HIGHLIGHT  \u2022  04", "COMMUNITY",
         ["BUILT TOGETHER WITH YOU"], big_size=190, sub_size=52)
    card("card_menu", (1700, 860), "2026 HIGHLIGHT  \u2022  05", "MENU",
         ["EVERYTHING IN ONE PLACE"], big_size=190, sub_size=52)

    # Finale build (81-93 s)
    card("card_2027", (1500, 860), "GET READY", "2027", ["THE FINAL MOMENTS OF 2026"],
         big_size=260, sub_size=52)

    # Midnight (93-109 s)
    card("card_happy", (1900, 1000), None, "HAPPY NEW YEAR!", ["2027  \u2022  BLOODED.AC"],
         big_size=170, sub_size=66)

    # Outro (109-125 s)
    card("card_thanks", (1900, 1000), None, "THANK YOU", ["FOR AN INCREDIBLE 2026!", "SEE YOU IN 2027  \u2022  BLOODED.AC"],
         big_size=210, sub_size=58)
    print("images done")


if __name__ == "__main__":
    main()
