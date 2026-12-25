"""panel_paint.py - Tubez's print (3x screen pixels) and the list of parts for tools/dyn_plates.py.

    python tools/panel_paint.py          writes build/chassis/print_*.png, key pictures and scene.json

Blue-grey satin enamel with white engraved lettering, after the best known passive tube equalizer of the 1950s; black fluted
knobs, bar pointers, a bat toggle, a jewel lamp. Our own names, our own layout, the Greasy.wtf mark (tools/gc_mark.py), no maker or
product name.
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gc_mark  # noqa: E402
import panel_geom as G  # noqa: E402

S = 3
BLUE, DEEP = (74, 103, 122), (50, 70, 86)                         # the equalizer; the companion unit under it
WHITE = (242, 240, 232)
SOFT = (206, 214, 218)
IVORY = (222, 211, 186)
INK = (38, 32, 28)
AMBER = (255, 168, 54)
OUT = os.path.join(os.path.dirname(HERE), "build", "chassis")
FONTS = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf", "bold": "TitilliumWeb-Bold.ttf",
         "black": "TitilliumWeb-Black.ttf"}


def font(size, kind="semi"):
    return ImageFont.truetype(os.path.join(HERE, "fonts", FONTS[kind]), int(round(size * S)))


def text(d, x, y, s, size, fill=WHITE, anchor="mm", track=0.6, kind="semi"):
    f = font(size, kind)
    w = sum(f.getlength(c) for c in s) / S + track * (len(s) - 1)
    cx = x - w / 2.0 if anchor[0] == "m" else x - w if anchor[0] == "r" else x
    for c in s:
        d.text((cx * S, y * S), c, font=f, fill=fill, anchor="l" + anchor[1])
        cx += f.getlength(c) / S + track
    return w


def polar(cx, cy, r, deg):
    a = math.radians(deg)
    return cx + r * math.sin(a), cy - r * math.cos(a)


def dot(d, x, y, r, a, rr, fill=WHITE):
    px, py = polar(x, y, r, a)
    d.ellipse([(px - rr) * S, (py - rr) * S, (px + rr) * S, (py + rr) * S], fill=fill)


def dial(d, x, y, r, marks, minor=2, size=18):
    """numbers round the knob, a dot at each, small dots between (dots: a short line beside a number reads as a minus)"""
    n = (len(marks) - 1) * minor
    for i in range(n + 1):
        major = i % minor == 0
        dot(d, x, y, r + 5, -G.SWEEP / 2 + G.SWEEP * i / n, 1.7 if major else 1.0, WHITE if major else SOFT)
    for i, m in enumerate(marks):
        px, py = polar(x, y, r + 16.5, -G.SWEEP / 2 + G.SWEEP * i / (len(marks) - 1))
        text(d, px, py, m, size, track=0)


def selector_dial(d, x, y, r, marks, size=19):
    n = len(marks)
    for i, m in enumerate(marks):
        a = (i - (n - 1) / 2.0) * G.STEP[n]
        dot(d, x, y, r + 3.8, a, 2.1)
        px, py = polar(x, y, r + 17 + (5 if len(m) > 2 and abs(a) > 40 else 0), a)
        text(d, px, py, m, size, track=0)


def enamel():
    """satin enamel over steel: a very fine orange-peel, no wear"""
    rng = np.random.default_rng(56)
    h, w = G.H * S, G.W * S
    im = np.empty((h, w, 3), np.float32)
    cut = int((G.UNIT1[3] + 3) * S)
    im[:cut], im[cut:] = BLUE, DEEP
    v = np.zeros((h, w), np.float32)
    for k, a in ((5, 0.030), (2, 0.018)):
        n = Image.fromarray((rng.random((h // k, w // k)) * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC)
        v += (np.asarray(n.filter(ImageFilter.GaussianBlur(k * 0.5)), np.float32) - 127) * a
    return Image.fromarray(np.clip(im + v[..., None], 0, 255).astype(np.uint8))


def key_face(size, lit, label):
    """an ivory key: a moulded cap with its word and a lamp slit"""
    w, h = int(size[0] * S), int(size[1] * S)
    g = np.linspace(1.06, 0.92, h, dtype=np.float32)[:, None, None]
    im = Image.fromarray(np.clip(np.broadcast_to(np.array(IVORY, np.float32) * g * (0.97 if lit else 1.0), (h, w, 3)), 0, 255).astype(np.uint8))
    d = ImageDraw.Draw(im)
    text(d, size[0] / 2, size[1] / 2 - 7, label, 22, INK, kind="bold", track=0.6)
    y, sw = size[1] - 13, 50
    d.rounded_rectangle([(size[0] / 2 - sw / 2) * S, (y - 3) * S, (size[0] / 2 + sw / 2) * S, (y + 3) * S], radius=3 * S, fill=AMBER if lit else (92, 80, 66))
    return im


TEN = [str(i) for i in range(11)]
DIALS = {"Output": (["-24", "-12", "0", "+12"], 4), "Mix": (["0", "20", "40", "60", "80", "100"], 2)}
WORDS = {"EQ": ("PASSIVE TUBE EQUALIZER", "PROGRAM SECTION"), "MIDS": ("PASSIVE TUBE EQUALIZER", "MID-RANGE SECTION")}


def names(d, p, lines):
    if len(p["name"]) == 1:
        text(d, *p["name"][0], " ".join(lines), 25, WHITE, track=0.6)
        return
    text(d, *p["name"][0], lines[0], 21, SOFT, anchor="lm", track=0.5)
    text(d, *p["name"][1], lines[1], 25, WHITE, anchor="lm", track=0.4)


def paint(page):
    im = enamel()
    d = ImageDraw.Draw(im)
    r = G.R_EQ if page == "EQ" else G.R_MID
    for k, (_c, _r, lines) in G.PANEL[page].items():
        p = G.parts(G.cell(page, k), r)
        if k in G.MARKS:
            selector_dial(d, *p["knob"], r, G.MARKS[k])
        else:
            dial(d, *p["knob"], r, *DIALS.get(k, (TEN, 2)))
        names(d, p, lines)
    b = G.parts(G.cell("EQ", "Bandwidth"), r)["knob"]
    if page == "EQ":
        text(d, b[0] - 40, b[1] + 58, "SHARP", 15, SOFT, track=0.2)
        text(d, b[0] + 40, b[1] + 58, "BROAD", 15, SOFT, track=0.2)
    for k, (_c, lines) in G.LOWER.items():
        p = G.parts(G.low_cell(k), G.R_LOW)
        dial(d, *p["knob"], G.R_LOW, *DIALS.get(k, (TEN, 2)))
        names(d, p, lines)
    # hairlines between the columns of the upper unit
    for x in (286, 522, 758):
        d.line([x * S, 26 * S, x * S, 418 * S], fill=(128, 154, 170), width=S)
    # the toggle and its lamp
    x, y = G.TOGGLE
    text(d, x, y - 56, "EQ IN", 23, track=0.5)
    text(d, x, y + 58, "OUT", 21, SOFT, track=0.5)
    # the keys
    text(d, 772, 480, "WORKS", 23, anchor="lm", track=0.4)
    text(d, 772, 504, "ON", 23, anchor="lm", track=0.4)
    text(d, 772, 570, "LEVEL", 23, anchor="lm", track=0.4)
    text(d, 772, 594, "MATCH", 23, anchor="lm", track=0.4)
    text(d, 1006, 571, "AS LOUD OUT AS IN,", 20, SOFT, anchor="lm", track=0.3)
    text(d, 1006, 594, "SO YOU JUDGE THE TONE", 20, SOFT, anchor="lm", track=0.3)
    # under the glass: the name, the mark
    y = G.NAME_Y
    text(d, 774, y - 8, "TUBEZ", 54, anchor="lm", track=5.0, kind="black")
    text(d, 776, y + 32, WORDS[page][0], 21, SOFT, anchor="lm", track=1.0)
    m = gc_mark.mask(132 * S)
    im.paste(Image.new("RGB", m.size, WHITE), (int(1080 * S), int((y - 8) * S - m.size[1] / 2)), m)
    text(d, 1213, y + 32, WORDS[page][1], 21, SOFT, anchor="rm", track=0.4)
    im.save(os.path.join(OUT, "print_%s.png" % page.lower()))


def scene():
    pages = []
    for page in G.PANEL:
        pic = "print_%s.png" % page.lower()
        parts = [dict(kind="print", picture=pic, q=G.UNIT1, side=[44, 62, 74], bevel=0.035, mat=dict(rough=0.42, spec=0.35)),
                 dict(kind="print", picture=pic, q=G.UNIT2, side=[32, 46, 56], bevel=0.035, mat=dict(rough=0.42, spec=0.35))]
        for x, y in G.EARS:
            parts.append(dict(kind="hole", q=(x - 15, y - 8, x + 15, y + 8)))
            parts.append(dict(kind="screw", x=x, y=y, r=11))
        r = G.R_EQ if page == "EQ" else G.R_MID
        for q, rr in [(G.cell(page, k), r) for k in G.PANEL[page]] + [(G.low_cell(k), G.R_LOW) for k in G.LOWER]:
            parts.append(dict(kind="window", q=G.parts(q, rr)["window"]))
        parts.append(dict(kind="glass", q=G.GLASS, picture="glass.png", emit=0.35))
        parts.append(dict(kind="toggle", x=G.TOGGLE[0], y=G.TOGGLE[1]))
        parts.append(dict(kind="jewel", x=G.JEWEL[0], y=G.JEWEL[1], r=24))
        for i, n in enumerate(("stereo", "mid", "side")):
            parts.append(dict(kind="key", q=G.works_key(i), picture="key_%s.png" % n, lit="key_%s_lit.png" % n, side=[196, 184, 158]))
        parts.append(dict(kind="key", q=G.MATCH_KEY, picture="key_match.png", lit="key_match_lit.png", side=[196, 184, 158]))
        pages.append(dict(name=page.lower(), parts=parts))
    turn = [-G.SWEEP / 2 + G.SWEEP * i / 100 for i in range(101)]
    strips = [dict(name="knob_%d" % r, style="fluted", r=r, size=G.SIZE[r], angles=turn) for r in (G.R_EQ, G.R_MID, G.R_LOW)]
    for r, ns in ((G.R_EQ, (3, 4, 7)), (G.R_MID, (5, 11))):
        strips += [dict(name="bar_%d" % n, style="bar", r=r, size=G.SIZE[r], angles=[(i - (n - 1) / 2.0) * G.STEP[n] for i in range(n)]) for n in ns]
    look = dict(sky=(0.20, 0.21, 0.23), sky_power=0.6, exposure=0.30, lights=[
        [(-8, 6, 15), 900, (1.0, 0.97, 0.92), 9, 6], [(2, -12, 9), 380, (1.0, 0.98, 0.96), 14, 4],
        [(12, 2, 7), 300, (0.90, 0.95, 1.0), 4, 8], [(0, 10, 7), 320, (1.0, 0.95, 0.88), 13, 1.2]])
    return dict(look=look, pages=pages, strips=strips)


NAVY, UNDER = (13, 33, 62), (27, 64, 108)                         # the screen above and below the curve
PLOT_LINES = [(50, "50"), (100, "100"), (200, "200"), (500, "500"), (1000, "1K"), (2000, "2K"), (5000, "5K"), (10000, "10K")]


def hz_x(hz):
    return G.PLOT[0] + (G.PLOT[2] - G.PLOT[0]) * math.log10(hz / 20.0) / 3.0


def db_y(db):
    return (G.PLOT[1] + G.PLOT[3]) / 2.0 - db * (G.PLOT[3] - G.PLOT[1]) / 40.0


def glass():
    x0, y0, x1, y1 = G.GLASS
    im = Image.new("RGB", ((x1 - x0) * S, (y1 - y0) * S), NAVY)
    d = ImageDraw.Draw(im)
    d.rectangle([0, (G.PLOT[3] - y0) * S, im.width, im.height], fill=(8, 21, 41))
    text(d, 8, G.PLOT[3] - y0 + 16, "20", 19, (206, 208, 196), anchor="lm", track=0)
    for hz, n in PLOT_LINES:
        text(d, hz_x(hz) - x0, G.PLOT[3] - y0 + 16, n, 19, (206, 208, 196), track=0)
    px = G.PLOT[2] - x0                                            # the scale has its own margin, right of the picture
    d.rectangle([px * S, 0, im.width, im.height], fill=(8, 21, 41))
    for db in (18, 12, 6, 0, -6, -12, -18):
        text(d, x1 - x0 - 5, db_y(db) - y0, "%+d" % db if db else "0", 19, (206, 208, 196), anchor="rm", track=0)
    text(d, x1 - x0 - 5, G.PLOT[3] - y0 + 16, "dB", 19, (206, 208, 196), anchor="rm", track=0)
    im.save(os.path.join(OUT, "glass.png"))


def main():
    os.makedirs(OUT, exist_ok=True)
    glass()
    for page in G.PANEL:
        paint(page)
    q = G.MATCH_KEY
    for lit in (False, True):
        for n in ("stereo", "mid", "side", "match"):
            key_face((q[2] - q[0], q[3] - q[1]), lit, n.upper()).save(os.path.join(OUT, "key_%s%s.png" % (n, "_lit" if lit else "")))
    with open(os.path.join(OUT, "scene.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(scene(), f, indent=1)
    print("panel_paint: prints, keys and scene.json in build/chassis")


if __name__ == "__main__":
    main()
