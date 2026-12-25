#!/usr/bin/env python3
"""Tubez skin: writes skins/ (TUI.json, Q-Links.json, every PNG) from the baked panels, plus page previews.

EQ and MIDS are two faces of one rack (two units per page, the lower one the same on both), rendered in Blender by
tools/dyn_plates.py: the panels and every position of every knob. This file adds what moves: the knobs, the numbers in their
windows, toggle and lamp, ivory keys, and the curve on the glass. BENT is the family's circuit board (tools/bent_board.py +
bent_spec.py).

Usage:  make_skin.py [<build/params.json> [<out skins dir>]] [--preview <dir>]
After a change to panel_geom.py or panel_paint.py:  python tools/panel_paint.py, then blender -b -P tools/dyn_plates.py
After a change to the engine's curve:  build/screen_test --demo tools/demo.json (what the previews show)
"""
import argparse
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import dyn_skin as D  # noqa: E402
import panel_geom as G  # noqa: E402
import panel_paint as PP  # noqa: E402
import bent_board  # noqa: E402
import bent_spec  # noqa: E402

CHASSIS = os.path.join(HERE, "chassis")
WARM = (250, 240, 220)
IVORY = (255, 244, 214)
FOCUS = (255, 190, 92)
COLUMNS, BARS, BAR_N = 136, 29, 21
CAP = (14, 40, 90, 170, 255, 255, 255, 170, 90, 40, 14)
SEL = {k: len(v) for k, v in G.MARKS.items()}


def qcols(page):
    """the Q-Link columns, top to bottom: the upper unit, then the lower"""
    cols = [[], [], [], ["Works On", "Match"]]
    for k, (c, r, _) in sorted(G.PANEL[page].items(), key=lambda t: t[1][:2]):
        cols[c].append(k)
    for k, (c, _) in G.LOWER.items():
        cols[c].append(k)
    cols[2].append("EQ In")
    return cols


def soft_edges(im, n):
    """the shadow of a knob fades out before its square ends"""
    k = im.width
    a = np.asarray(im).astype(np.float32).copy()
    c = (k - 1) / 2.0
    y, x = np.mgrid[0:k, 0:k]
    f = np.clip((k / 2.0 - np.hypot(x - c, y - c)) / (k * 0.10), 0, 1)
    f = f * f * (3 - 2 * f)
    a[..., 3] *= np.tile(f, (n, 1))
    return Image.fromarray(np.clip(a + 0.5, 0, 255).astype(np.uint8), "RGBA")


def key_stack(off, lit, rects, box):
    """three keys as one picture per choice"""
    fr = []
    for i in range(len(rects)):
        im = off.crop(box)
        p = D.grow(rects[i], 5)
        im.paste(lit.crop(p), (p[0] - box[0], p[1] - box[1]))
        fr.append(im.convert("RGBA"))
    return D.strip_of(fr)


# ---- the screen
def line_cap():
    """a 3 px piece of the line, soft at its edges, with a little glow that closes the gaps where the curve is steep"""
    im = Image.new("RGBA", (3, len(CAP)))
    for y, a in enumerate(CAP):
        for x in range(3):
            im.putpixel((x, y), IVORY + (a,))
    return im


def under_fill():
    """the blue under the line, uncovered up to the value"""
    h = G.PLOT[3] - G.PLOT[1]
    im = Image.new("RGBA", (3, h))
    for y in range(h):
        t = y / (h - 1.0)
        c = tuple(int(round(a + (b - a) * t)) for a, b in zip((52, 104, 160), (18, 45, 84)))
        for x in range(3):
            im.putpixel((x, y), c + (255,))
    return im


def grid():
    """printed on the inside of the glass: a line every 6 dB, one at every labelled frequency"""
    w, h, S = G.PLOT[2] - G.PLOT[0], G.PLOT[3] - G.PLOT[1], 3
    big = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    for db in (-18, -12, -6, 0, 6, 12, 18):
        y = (PP.db_y(db) - G.PLOT[1]) * S
        d.line([0, y, w * S, y], fill=(222, 234, 246, 96 if db == 0 else 30), width=S)
    for hz, _ in PP.PLOT_LINES:
        x = (PP.hz_x(hz) - G.PLOT[0]) * S
        d.line([x, 0, x, h * S], fill=(222, 234, 246, 30), width=S)
    return big.resize((w, h), Image.LANCZOS)


def bar_strip(w):
    """one bar of what comes in: light on the glass behind the line"""
    h = 200
    fr = []
    for f in range(BAR_N):
        im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        for r in range(f):
            y1 = h - r * 10 - 1
            d.rectangle([1, y1 - 7, w - 2, y1 - 1], fill=(150, 204, 244, 62 + 2 * r))
        fr.append(im)
    return D.strip_of(fr)


def screen(sk, pg):
    x0, y0, x1, y1 = G.PLOT
    sk.asset("cv_under.png", under_fill())
    sk.asset("cv_line.png", line_cap())
    for i in range(COLUMNS):
        pg.reveal("curve %d" % (i + 1), "Curve %d" % (i + 1), "cv_under.png", "cv_line.png", (x0 + i * 3, y0, x0 + i * 3 + 3, y1))
    sk.asset("bar.png", bar_strip(14), BAR_N)
    for i in range(BARS):
        x = x0 + int(round(i * (x1 - x0) / BARS))
        pg.strip("bar %d" % (i + 1), "Bar %d" % (i + 1), "bar.png", (x, y1 - 200, x + 14, y1))
    sk.asset("grid.png", grid())
    pg.still("grid", "grid.png", G.PLOT)
    pg.tap("glass", "Glass 1", G.GLASS)


def rack(sk, page, fkey):
    n = page.lower()
    off = Image.open(os.path.join(CHASSIS, n + ".png")).convert("RGB")
    lit = Image.open(os.path.join(CHASSIS, n + "_lit.png")).convert("RGB")
    pg = sk.page(page, fkey, sk.asset("bg_%s.png" % n, off))

    def turn(p, cell, r):
        q = G.parts(cell, r)
        name, k = ("bar_%d.png" % SEL[p], SEL[p]) if p in SEL else ("knob_%d.png" % r, 101)
        if name not in sk.A:
            sk.asset(name, soft_edges(Image.open(os.path.join(CHASSIS, name)).convert("RGBA"), k), k)
        pg.knob(p, cell, q["knob"], G.SIZE[r], name, q["window"], 26, WARM, FOCUS)

    cols = qcols(page)
    for c in range(3):
        for p in cols[c]:
            if p in G.PANEL[page]:
                turn(p, G.cell(page, p), G.R_EQ if page == "EQ" else G.R_MID)
            elif p in G.LOWER:
                turn(p, G.low_cell(p), G.R_LOW)
    for p, q, name in (("EQ In", G.SWITCH, "toggle"), ("Match", G.MATCH_TOUCH, "match")):
        if p == "Match":
            box = (G.works_key(0)[0] - 7, G.works_key(0)[1] - 7, G.works_key(2)[2] + 7, G.works_key(2)[3] + 7)
            sk.asset("works.png", key_stack(off, lit, [G.works_key(i) for i in range(3)], box), 3)
            pg.strip("works keys", "Works On", "works.png", box)
            for i in range(3):
                pg.pick("works %d" % i, "Works On", i, 3, G.works_touch(i))
        sk.asset(name + "_off.png", off.crop(q))
        sk.asset(name + "_on.png", lit.crop(q))
        pg.switch(p, q, name + "_on.png", name + "_off.png")
    screen(sk, pg)
    for c in range(4):
        pg.column(cols[c], G.qrect(c))


def add_bent(sk):
    board = bent_board.render_page(bent_spec.SPEC).convert("RGB")
    sk.asset("bg_bent.png", board)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        sk.asset(n, im, 127 if n == "knob_bend.png" else 1)
    defs, ch, rects = bent_board.tui_page(bent_spec.SPEC, sk.H)
    sk.defs.update(defs)
    pg = sk.page("BENT", 2, "bg_bent.png")
    pg.ch, pg.rects, pg.cols = list(ch), list(rects), bent_spec.qlink_columns(bent_spec.SPEC)
    for wd in (w for w in bent_board.widgets(bent_spec.SPEC) if w["kind"] == "bseg"):      # the board draws them 40 px high: finger-sized taps on top
        pg.ch.append(D.hit_button("%s tap %d" % (wd["param"], wd["idx"]), wd["idx"], wd["n"], "%d %d %d %d" % (wd["x"] - 2, wd["y"] - 8, wd["w"] + 4, 56),
                                  remap=[("Data", sk.H(wd["param"]))]))
    pg.render = lambda: bent_board.page_with_widgets(board.convert("RGBA"), bent_spec.SPEC, sk.A, bent_spec.DEMO).convert("RGBA")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params", nargs="?", default=os.path.join(PROJ, "build", "params.json"))
    ap.add_argument("out", nargs="?", default=os.path.join(PROJ, "skins"))
    ap.add_argument("--preview", default=os.path.join(PROJ, "docs", "skin-preview"))
    a = ap.parse_args()
    with open(os.path.join(CHASSIS, "scene.json"), encoding="utf-8") as f:
        if json.load(f) != json.loads(json.dumps(PP.scene())):
            sys.exit("make_skin: tools/chassis is out of date: run tools/panel_paint.py, then tools/dyn_plates.py in Blender")
    with open(os.path.join(HERE, "demo.json"), encoding="utf-8") as f:
        demo = json.load(f)
    sk = D.Skin("Tubez", a.params, a.out, demo)
    sk.display = [p for p in sk.P if p.startswith(("Curve ", "Bar ", "Glass "))]
    rack(sk, "EQ", 0)
    rack(sk, "MIDS", 1)
    add_bent(sk)
    sk.write(a.preview, qcols("EQ"))


if __name__ == "__main__":
    main()
