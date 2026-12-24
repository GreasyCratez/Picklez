"""bent_spec.py - Picklez's BENT page: the little overdrive board after a bender got to it.

Drawn by tools/bent_board.py (the family's shared board). This file only says what is on this board.
Dill (deep bottle green) solder mask, pale brine silk, a pickle in a jar in the copper, REV GC-119.

Q-Links in two columns (one per side), registered here at import so bent_board.py stays the shared one.
"""
import bent_board as bb

bb.MASKS.setdefault("dill", dict(sub=(14, 36, 24), pour=(38, 84, 54), hi=(62, 114, 76), hi2=(96, 148, 100),
                                  hatch=(98, 150, 104), panel=(10, 28, 19), line=(234, 244, 208),
                                  dim=(200, 222, 176), edge=(8, 22, 14), bevel=(58, 104, 72)))

_mascot_mask = bb.mascot_mask


def pickle_jar(s, K):
    """A pickle in a jar: a screw-lid jar, brine line, one warty pickle with a face, two seeds floating."""
    from PIL import Image, ImageDraw
    m = Image.new("L", (int(100 * s * K), int(128 * s * K)), 0)
    d = ImageDraw.Draw(m)
    u = s * K
    box = lambda a: [v * u for v in a]  # noqa: E731
    d.rounded_rectangle(box((22, 2, 78, 18)), radius=4 * u, fill=255)                     # lid
    for x in range(28, 74, 9):
        d.line(box((x, 5, x, 16)), fill=0, width=int(2.2 * u))
    d.rounded_rectangle(box((10, 20, 90, 126)), radius=18 * u, outline=255, width=int(3.6 * u))
    d.line(box((16, 40, 84, 40)), fill=255, width=int(2.2 * u))                            # brine
    body = Image.new("L", (int(44 * u), int(78 * u)), 0)
    b = ImageDraw.Draw(body)
    b.rounded_rectangle([0, 0, body.width - 1, body.height - 1], radius=21 * u, fill=255)
    for x, y in ((9, 16), (33, 24), (12, 46), (34, 58), (22, 68), (26, 10), (8, 62), (36, 42)):
        b.ellipse([(x - 3) * u, (y - 3) * u, (x + 3) * u, (y + 3) * u], fill=0)
    for x in (15, 29):                                                                     # eyes
        b.ellipse([(x - 4) * u, 27 * u, (x + 4) * u, 35 * u], fill=0)
        b.ellipse([(x - 1.6) * u, 30 * u, (x + 1.6) * u, 33.4 * u], fill=255)
    b.arc([13 * u, 34 * u, 31 * u, 49 * u], 20, 160, fill=0, width=int(2.6 * u))
    body = body.rotate(-11, resample=Image.BICUBIC, expand=True)
    m.paste(255, (int(50 * u - body.width / 2), int(82 * u - body.height / 2)), body)
    for x, y, r in ((22, 56, 2.6), (78, 70, 2.2), (20, 104, 2.0), (80, 46, 1.8), (76, 110, 2.6)):
        d.ellipse(box((x - r, y - r, x + r, y + r)), fill=255)
    return m


def _jar_mask(kind, x, y, s=1.0):
    if kind != "pickle jar":
        return _mascot_mask(kind, x, y, s)
    from PIL import Image
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    a = pickle_jar(s, bb.K)
    m.paste(a, (int(x * bb.K), int(y * bb.K)))
    return m, [], []


bb.mascot_mask = _jar_mask

COL_X = (40, 962)
ROW_Y = (44, 186, 328, 470)


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_layout = bb.control_layout


def _control_layout(ctl, row, col):
    out = _layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":                                  # the shared board's 40 px segments: finger size
            wd.update(y=wd["y"] - 4, h=48)
    return out


bb.control_layout = _control_layout
bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


POTS_Y = 78
POTS_X = (478, 610, 742)
IC = (470, 244)
CAPS = ((420, 470), (800, 340))
D1, D2 = (665, 478), (760, 478)
BATT = (866, 440)


def parts(d, lyr):
    _ = lyr
    for x, lab in zip(POTS_X, ("DRIVE", "TONE", "LEVEL")):
        bb.pot(d, x, POTS_Y, 22, "")
        bb.silk_text(d, (x + 28, POTS_Y - 30), lab, 12)
    bb.dip(d, IC[0], IC[1], 8, 64, 92, ("DUAL", "OP AMP"), socket=True)
    bb.silk_text(d, (IC[0] - 14, IC[1] - 68), "IC1", 13, bold=True)
    for (x, y), lab in zip((D1, D2), ("D1", "D2")):
        bb.glass_diode(d, x, y, (214, 96, 40), (20, 20, 20), 40, 14)
        bb.silk_text(d, (x - 10, y - 28), lab, 12)
    bb.electrolytic(d, CAPS[0][0], CAPS[0][1], 17, "1u")
    bb.film_box(d, CAPS[1][0], CAPS[1][1], 54, 28, "47n", (40, 90, 70))
    bb.ceramic(d, 420, 340, 12, "51p")
    bb.resistor(d, 450, 570, 160)
    bb.resistor(d, 770, 890, 160)
    bb.battery_9v(d, BATT[0] - 40, BATT[1], 130, 72)
    bb.silk_text(d, (BATT[0] - 12, BATT[1] - 20), "BT1  9V", 13, bold=True)


def _k(col, k, param, name, to):
    pad = lpad(k) if col == 0 else rpad(k)
    return dict(kind="knob", param=param, name=name, pad_dx=LPAD if col == 0 else RPAD, to=to, path=bb.route_hv(pad, to))


SPEC = dict(
    mask="dill",
    title="PICKLEZ",
    rev="REV GC-119",
    mascot=("pickle jar", 570, 252, 1.35),
    seed=119,
    top=[
        _k(0, 0, "Howl", "Howl", (POTS_X[0] - 30, 112)),
        _k(0, 1, "Starve", "Starve", (IC[0] - 46, IC[1] - 30)),
        _k(0, 2, "Finger", "Finger", (IC[0] - 46, IC[1] + 30)),
        _k(0, 3, "Cold Jt", "Cold Joint", (CAPS[0][0] - 24, CAPS[0][1])),
    ],
    bottom=[
        dict(kind="knob", param="Ripple", name="Ripple", pad_dx=RPAD, to=(POTS_X[2] + 30, 112),
             path=[rpad(0), (928, rpad(0)[1]), (906, 52), (906, 112), (890, 128), (790, 128), (774, 112), (POTS_X[2] + 30, 112)]),
        _k(1, 1, "Leak", "Leak", (CAPS[1][0] + 30, CAPS[1][1])),
        dict(kind="seg", param="Diodes", name="Diodes", options=["Stock", "Ge", "OneLeg"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(POTS_X[0], POTS_Y + 26), (POTS_X[0], 160), (IC[0], 160), (IC[0], IC[1] - 52)],
        [(IC[0] + 36, IC[1] + 20), (540, IC[1] + 20), (540, 420), (CAPS[0][0] + 20, 420), (CAPS[0][0] + 20, CAPS[0][1])],
        [(POTS_X[1], POTS_Y + 26), (POTS_X[1], 190), (IC[0] + 36, 190), (IC[0] + 36, IC[1] - 30)],
        [(POTS_X[2], POTS_Y + 26), (POTS_X[2], 200), (CAPS[1][0], 200), (CAPS[1][0], CAPS[1][1] - 16)],
        [(D1[0], D1[1] - 40), (D1[0], 440), (IC[0] + 20, 440), (IC[0] + 20, IC[1] + 52)],
        [(D2[0], D2[1] - 40), (D2[0], 420), (CAPS[1][0], 420), (CAPS[1][0], CAPS[1][1] + 16)],
    ],
    parts=parts,
    tape=[(IC[0], IC[1] + 34, 74, 18, -9, 110)],
    wires=[((IC[0] + 10, IC[1] - 50), (IC[0] + 70, IC[1] - 120), (CAPS[1][0] - 90, CAPS[1][1] - 150), (CAPS[1][0] - 8, CAPS[1][1] - 18), (240, 180, 40))],
    leads=[],
    glue=[(712, 505, 16, 10)],
    kapton=[],
    sticker=(850, 388),
    notes=[
        (350, 112, "patched back in", 18, -4),
        (846, 254, "tired battery", 18, 4),
        (644, 160, "sour supply", 18, 4),
        (846, 292, "drips dc", 18, -4),
        (428, 420, "cold joint", 18, -3),
        (628, 524, "cut a diode", 18, 3),
        (866, 524, "flip it", 20, -5),
    ],
    arrows=[[(920, 532), (936, 528), (950, 516)]],
    skulls=[(925, 232, 10)],
    stars=[(688, 124)],
    tag=(560, 180),
    legend=(560, 548),
)

PRODUCT = "Picklez"
TABS = ["PEDAL", "BENT"]
ACTIVE = 1
DEMO = {"Howl": (0.0, "Off"), "Starve": (0.45, "45 %"), "Finger": (0.2, "20 %"), "Cold Jt": (0.35, "35 %"),
        "Ripple": (0.25, "25 %"), "Leak": (0.0, "Off"), "Diodes": (0.0, "Stock"), "Bend": (1, "")}
