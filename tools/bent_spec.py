"""bent_spec.py - Tubez's BENT page: the equalizer's insides after a circuit bender got to them (drawn by tools/bent_board.py,
the family's shared board; this file only says what is on Tubez's board).

A passive equalizer as we imagine it: the input transformer (T1), the tapped coil (L1) with its capacitors (C3, C4), the two
tubes (V1, V2), the rectifier and its supply cap (V3, C9). The bends:
  RING    the low coil without its damping      -> the low boost rings on at its own note
  SAG     a tired rectifier and a small cap     -> loud notes pull the supply down, it swells back
  BIAS    the cathode resistor swapped          -> the tube sits crooked: lopsided, spitting dirt
  WANDER  loose selector contacts               -> the frequencies drift by themselves
  MICRO   a tube tapped while it plays          -> glass and grid ring along
  HUM     the heater on raw mains               -> hum that follows the sound
  CAPS    fresh / dry / leaky                   -> what seventy years do to a capacitor
  BEND    the toggle that switches all of it in (down = the stock equalizer)
Wedgwood solder mask, a walrus in a swim ring in the copper (tusks, and it floats), REV GC-131.

Q-Links in COLUMNS: left Ring, Sag, Bias, Wander; right Micro, Hum, Caps, BEND. The two-column layout, the mask and the
walrus are registered here at import, so bent_board.py stays byte-identical to the family's master.
"""

import math

import bent_board as bb

# ---- Tubez's own mask and mascot (added to the shared board's tables at import)
bb.MASKS.setdefault("wedgwood", dict(sub=(40, 60, 86), pour=(70, 100, 138), hi=(88, 120, 160), hi2=(118, 150, 188),
                                   hatch=(104, 136, 174), panel=(22, 36, 56), line=(246, 247, 244), dim=(216, 226, 236),
                                   edge=(18, 28, 44), bevel=(112, 144, 182)))

_mascot_mask = bb.mascot_mask


def _walrus_mask(kind, x, y, s=1.0):
    """A walrus afloat in a striped swim ring: a big head, whisker pads, two long tusks, a flipper that waves."""
    if kind != "walrus":
        return _mascot_mask(kind, x, y, s)
    from PIL import Image, ImageDraw
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    extras, dots = [], []

    def T(px, py):
        return (x + px * s, y + py * s)

    def ell(cx, cy, rx, ry, fill=255):
        (ax, ay) = T(cx, cy)
        bb._ell(d, ax, ay, rx * s, ry * s, fill)

    def poly(points, fill=255):
        d.polygon(bb.pts([T(*q) for q in points]), fill=fill)

    # body, then the head on it
    ell(120, 150, 78, 74)
    ell(120, 78, 58, 54)
    # the flipper that waves
    poly([(182, 128), (226, 84), (240, 58), (254, 70), (250, 100), (206, 158)])
    # eyes and brows
    for k in (-1, 1):
        ell(120 + k * 26, 62, 6, 7, 0)
        ell(120 + k * 26 + 2, 60, 2, 2)
        extras.append((bb.bezier(T(120 + k * 14, 44), T(120 + k * 22, 36), T(120 + k * 30, 36), T(120 + k * 38, 44), 20), 1.8))
    # the whisker pads, cut out of the head by a thin line, and the nose
    ell(96, 98, 31, 24, 0)
    ell(144, 98, 31, 24, 0)
    ell(96, 98, 28, 21)
    ell(144, 98, 28, 21)
    ell(120, 80, 14, 9, 0)
    ell(120, 79, 11, 6)
    for k in (-1, 1):
        for i, (px, py) in enumerate(((16, 92), (28, 88), (38, 94), (18, 104), (31, 103))):
            ell(120 + k * px, py, 2.0, 2.0, 0)
    # the tusks, white between two dark edges
    for k in (-1, 1):
        poly([(120 + k * 11, 112), (120 + k * 31, 112), (120 + k * 24, 168), (120 + k * 17, 176), (120 + k * 14, 166)], 0)
        poly([(120 + k * 14, 114), (120 + k * 28, 114), (120 + k * 22, 164), (120 + k * 18, 170), (120 + k * 16, 164)])
    # the swim ring: a band across the belly, striped
    ell(120, 196, 112, 34, 0)
    ell(120, 198, 108, 31)
    ell(120, 184, 74, 13, 0)
    ell(120, 180, 71, 12)
    for a0 in (22, 62, 102, 142):
        q = []
        for a, r in ((a0, 1.0), (a0 + 15, 1.0), (a0 + 15, 0.68), (a0, 0.68)):
            q.append((120 + math.cos(math.radians(a)) * 108 * r, 198 + math.sin(math.radians(a)) * 31 * (r if r == 1.0 else 0.46)))
        poly(q, 0)
    # the water
    for (ax, ay, w) in ((-34, 224, 60), (-10, 242, 70), (212, 226, 62), (186, 244, 66), (92, 250, 60)):
        extras.append((bb.bezier(T(ax, ay), T(ax + w * 0.33, ay - 9), T(ax + w * 0.66, ay + 9), T(ax + w, ay), 24), 2.0))
    return m, extras, dots


bb.mascot_mask = _walrus_mask

# ---- the two-column layout (registered into the shared board at import) --------------------------------------
COL_X = (40, 962)                 # left / right column of panels
ROW_Y = (44, 186, 328, 470)       # the four panels of a column, top to bottom


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    """The two Q-Link banks as columns, top to bottom (parameter names)."""
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -------------------------------------------------------------------------------------------------
T1 = (430, 96)           # input transformer
L1 = (600, 96)           # the tapped coil (RING)
C3 = (760, 84)           # its capacitors (CAPS)
V3 = (446, 300)          # the rectifier (SAG)
V2 = (446, 436)          # second tube (BIAS)
V1 = (838, 330)          # first tube (MICRO), its heater (HUM)
SW = (560, 508)          # the selector's contacts (WANDER)
C9 = (770, 468)          # the supply cap


def tube(d, c, name, note):
    """a tube socket from above: nine pins round a key, the glass as a ring of print"""
    bb.silk_rect(d, (c[0] - 44, c[1] - 44, c[0] + 44, c[1] + 44), r=44)
    bb.silk_rect(d, (c[0] - 34, c[1] - 34, c[0] + 34, c[1] + 34), r=34)
    for k in range(9):
        a = math.radians(90 + 18 + 36 * k)
        bb.solder_joint(d, c[0] + math.cos(a) * 25, c[1] + math.sin(a) * 25, 4.2)
    bb.silk_text(d, (c[0] + 49, c[1] - 6), "%s  %s" % (name, note), 12)


def parts(d, lyr):
    _ = lyr
    bb.silk_rect(d, (T1[0] - 52, T1[1] - 36, T1[0] + 52, T1[1] + 36), r=5)
    bb.film_box(d, T1[0], T1[1], 68, 48, "600:600")
    bb.silk_text(d, (T1[0] - 50, T1[1] + 42), "T1  LINE IN", 12)
    bb.silk_rect(d, (L1[0] - 56, L1[1] - 38, L1[0] + 56, L1[1] + 38), r=8)
    bb.film_box(d, L1[0], L1[1], 80, 52, "7 TAPS")
    bb.silk_text(d, (L1[0] - 54, L1[1] - 58), "L1  COIL", 13)
    for k in range(7):
        bb.solder_joint(d, L1[0] - 42 + k * 14, L1[1] + 50, 3.8)
    bb.film_box(d, C3[0], C3[1] - 16, 72, 32, "2u2")
    bb.film_box(d, C3[0], C3[1] + 26, 72, 32, "0u68")
    bb.silk_text(d, (C3[0] - 34, C3[1] - 50), "C3  C4", 13)
    for k in range(7):                                      # the rotary switch, seen from its solder side
        a = math.radians(-160 + 40 * k)
        bb.solder_joint(d, SW[0] + math.cos(a) * 27, SW[1] + math.sin(a) * 27, 4.4)
    bb.silk_rect(d, (SW[0] - 40, SW[1] - 40, SW[0] + 40, SW[1] + 40), r=40)
    bb.silk_text(d, (SW[0] + 46, SW[1] + 6), "SW1  CPS", 12)
    tube(d, V1, "V1", "AMP")
    tube(d, V2, "V2", "OUT")
    tube(d, V3, "V3", "RECT")
    bb.electrolytic(d, C9[0], C9[1], 22, "C9 20u")
    bb.led(d, 912, 226, 9, (240, 96, 40))
    bb.silk_text(d, (894, 242), "D1  ON", 12)
    bb.resistor(d, 372, 384, 384)
    bb.silk_text(d, (372, 398), "R9 1K5", 12)


def _left(name, k, to):
    return dict(kind="knob", param=name, name=name, pad_dx=LPAD, to=to, path=bb.route_hv(lpad(k), to))


def _right(name, k, to):
    return dict(kind="knob", param=name, name=name, pad_dx=RPAD, to=to, path=bb.route_hv(rpad(k), to))


SPEC = dict(
    mask="wedgwood",
    title="TUBEZ",
    rev="REV GC-131",
    mascot=("walrus", 540, 190, 0.92),
    seed=131,
    top=[_left("Ring", 0, (L1[0] - 42, L1[1] + 50)), _left("Sag", 1, (V3[0] - 26, V3[1] + 8)),
         _left("Bias", 2, (V2[0] - 26, V2[1] + 8)), dict(kind="knob", param="Wander", name="Wander", pad_dx=LPAD, to=(SW[0] - 27, SW[1]),
                 path=[lpad(3), (352, lpad(3)[1]), (440, 508), (SW[0] - 27, 508)])],
    bottom=[_right("Micro", 0, (V1[0] + 15, V1[1] - 21)), _right("Hum", 1, (V1[0] + 25, V1[1] - 8)),
            dict(kind="seg", param="Caps", name="CAPS", options=["Fresh", "Dry", "Leaky"]),
            dict(kind="toggle", param="Bend", name="BEND")],
    traces=[
        [(T1[0] + 34, T1[1]), (L1[0] - 56, L1[1])],                                   # line in -> the coil
        [(L1[0] + 56, L1[1]), (C3[0] - 36, C3[1] - 12)],                              # coil -> its capacitors
        [(C3[0] + 36, C3[1] + 28), (V1[0] - 14, V1[1] - 44)],                         # capacitors -> the first tube
        [(V3[0], V3[1] + 44), (V2[0], V2[1] - 44)],                                   # the supply
        [(V2[0] + 40, V2[1] + 20), (SW[0] - 40, SW[1] - 6)],
        [(SW[0] + 40, SW[1] - 4), (C9[0] - 22, C9[1] + 6)],
        [(C9[0] + 14, C9[1] - 18), (V1[0] - 8, V1[1] + 44)],
    ],
    parts=parts,
    tape=[(372, 528, 60, 20, -8, 131)],
    wires=[
        ((L1[0] + 42, L1[1] + 50), (690, 200), (520, 210), (V3[0] + 25, V3[1] - 14), (226, 60, 60)),              # RING
        ((V2[0] + 25, V2[1] + 14), (490, 500), (510, 470), (SW[0] - 10, SW[1] - 25), (60, 160, 236)),             # BIAS
        ((SW[0] + 20, SW[1] - 18), (640, 440), (700, 430), (C9[0] - 6, C9[1] - 20), (240, 200, 40)),              # WANDER
    ],
    leads=[((V1[0] - 25, V1[1] - 6), (C3[0] + 10, C3[1] + 44), 20, 160, (220, 40, 40), 50)],                       # MICRO
    glue=[(C9[0], C9[1], 38, 22)],
    kapton=[(V3[0] + 4, V3[1] - 52, 60, 14, -6, 21)],
    sticker=(880, 480),
    notes=[
        (520, 176, "no damping = RING", 18, -2),
        (350, 340, "tired = SAG", 18, 2),
        (350, 478, "crooked = BIAS", 18, 2),
        (610, 528, "loose = WANDER", 18, -3),
        (866, 274, "tap = MICRO", 15, -3),
        (822, 398, "raw mains = HUM", 17, 2),
        (568, 424, "it floats", 19, 2),
        (862, 578, "still warm", 20, -5),
    ],
    arrows=[[(900, 562), (920, 552), (944, 540)]],
    skulls=[(1150, 120, 10)],
    stars=[(356, 210)],
    tag=(690, 372),
    legend=(522, 572),
)

PRODUCT = "Tubez"
TABS = ["EQ", "MIDS", "BENT"]
ACTIVE = 2
DEMO = {"Ring": (0.6, "60 %"), "Sag": (0.3, "30 %"), "Bias": (0.0, "Off"), "Wander": (0.4, "40 %"),
        "Micro": (0.25, "25 %"), "Hum": (0.0, "Off"), "Caps": (1, ""), "Bend": (1, "")}
