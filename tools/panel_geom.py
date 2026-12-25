"""panel_geom.py - where everything sits on Tubez's pages, in final screen pixels (1280 x 628). The painter, the Blender bake and
the skin all read this one file. Two rack units per page; the lower one is the same on both:

    EQ      LOW BOOST | HIGH BOOST | HIGH CUT | glass: the curve            MIDS   LOW PEAK | MID DIP  | HIGH PEAK | glass
            LOW CUT   | BANDWIDTH  | CUT FREQ |                                     FREQ     | FREQ     | FREQ      |
            LOW FREQ  | HIGH FREQ  | OUTPUT   | name, mark                                   |          |           | name, mark
    ------------------------------------------------------------------------------------------------------------
            DRIVE     | MIX        | EQ IN, lamp | WORKS ON: 3 keys / MATCH
    Q-Link    1            2            3            4            (columns, top to bottom, across both units)
"""
W, H = 1280, 628
SWEEP = 270.0
UNIT1, UNIT2 = (4, 4, 1276, 440), (4, 446, 1276, 624)
EARS = [(28, 40), (28, 404), (1252, 40), (1252, 404), (28, 480), (28, 590), (1252, 480), (1252, 590)]
COLS = [(52, 284), (288, 520), (524, 756), (760, 1228)]          # x range of the four Q-Link columns
R_EQ, R_MID, R_LOW = 42, 48, 37                                   # knob radii: page 1, page 2, the lower unit
SIZE = {R_EQ: 118, R_MID: 132, R_LOW: 104}                        # the square a turning knob is drawn in
ROWS = {"EQ": [(12, 140), (154, 140), (296, 140)], "MIDS": [(22, 200), (224, 200)]}
LOW = (456, 158)
STEP = {3: 36.0, 4: 36.0, 5: 36.0, 7: 31.0, 11: 27.0}             # degrees between the marks of a selector

PANEL = {                                                         # page: parameter -> (column, row, name in two lines)
    "EQ": {"Low Boost": (0, 0, ("LOW", "BOOST")), "Low Cut": (0, 1, ("LOW", "CUT")), "Low Freq": (0, 2, ("LOW", "FREQ")),
           "High Boost": (1, 0, ("HIGH", "BOOST")), "Bandwidth": (1, 1, ("BAND", "WIDTH")), "High Freq": (1, 2, ("HIGH", "FREQ")),
           "High Cut": (2, 0, ("HIGH", "CUT")), "Cut Freq": (2, 1, ("CUT", "FREQ")), "Output": (2, 2, ("OUTPUT", "LEVEL"))},
    "MIDS": {"Low Peak": (0, 0, ("LOW", "PEAK")), "Low Peak Freq": (0, 1, ("PEAK", "FREQ")),
             "Dip": (1, 0, ("MID", "DIP")), "Dip Freq": (1, 1, ("DIP", "FREQ")),
             "High Peak": (2, 0, ("HIGH", "PEAK")), "High Peak Freq": (2, 1, ("PEAK", "FREQ"))},
}
LOWER = {"Drive": (0, ("TUBE", "DRIVE")), "Mix": (1, ("WET", "MIX"))}
MARKS = {                                                         # what is printed round each selector
    "Low Freq": ("20", "30", "60", "100"), "High Freq": ("3", "4", "5", "8", "10", "12", "16"), "Cut Freq": ("5", "10", "20"),
    "Low Peak Freq": ("200", "300", "500", "700", "1K"), "High Peak Freq": ("1.5", "2", "3", "4", "5"),
    "Dip Freq": (".2", ".3", ".5", ".7", "1", "1.5", "2", "3", "4", "5", "7"),
}


def cell(page, p):
    c, r, _ = PANEL[page][p]
    y, h = ROWS[page][r]
    return (COLS[c][0], y, COLS[c][1], y + h)


def low_cell(p):
    c = LOWER[p][0]
    return (COLS[c][0], LOW[0], COLS[c][1], LOW[0] + LOW[1])


def parts(q, r):
    """knob centre, the two name lines, the value window"""
    x0, y0, x1, y1 = q
    if r == R_MID:                                                # the tall cells of page 2: name, knob, window under each other
        cx, cy = (x0 + x1) // 2, y0 + 94
        return dict(knob=(cx, cy), name=[(cx, y0 + 8)], window=(cx - 50, y0 + 155, cx + 50, y0 + 191))
    cy = (y0 + y1) // 2 + 5
    return dict(knob=(x0 + 71, cy), name=[(x0 + 148, cy - 46), (x0 + 148, cy - 21)], window=(x0 + 148, cy + 1, x1 - 7, cy + 39))


GLASS = (772, 24, 1216, 298)
PLOT = (772, 25, 1180, 265)                                       # 136 columns of 3 px, 20 Hz to 20 kHz; 240 px for +-20 dB
SWITCH = (COLS[2][0], LOW[0], COLS[2][1], LOW[0] + LOW[1])        # EQ IN: the toggle and its jewel
TOGGLE, JEWEL = (590, 540), (694, 548)
NAME_Y = 366                                                      # the name line under the glass


def works_key(i):
    return (884 + i * 114, 462, 988 + i * 114, 520)


def works_touch(i):
    return (879 + i * 114, 452, 993 + i * 114, 530)


MATCH_KEY = (884, 552, 988, 610)
MATCH_TOUCH = (764, 538, 1224, 620)


def qrect(c):
    x0, x1 = COLS[c]
    return (x0 - 1, 6, x1 + 1, 622) if c < 3 else (x0 - 1, 449, x1 + 1, 622)
