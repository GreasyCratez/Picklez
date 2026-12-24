"""Picklez's PEDAL page as a stomp3d scene: the two-level green box (a real sloped step), and beside it our deep bottle
green control deck (four Q-Link columns, five voice keys, the response screen). make_skin.py --scene exports it,
tools/stomp3d/bake.py bakes it into tools/chassis/. All lettering shapes are drawn here. MIT, (c) 2026 GreasyCratez.
"""
import math
import os
import sys

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import gc_mark  # noqa: E402
import skin  # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")   # OFL (Barlow)
K = stomp3d.K

# the pedal: one die-cast box in two levels. flat page pixels
LOWER = (10, 250, 364, 372)
UPPER = (24, 6, 336, 232)
STEP = dict(y0=228, y1=272, top=(24, 360), bottom=(10, 374))
CX = 192
DECK = (400, 6, 890, 616)

H_UP, H_LO = .98, .60
COLS = (466, 590, 714, 838)
ROWS = (112, 244, 376, 508)
NAME_DY, WIN_DY, WIN_W, WIN_H = 45, 72, 106, 27
KNOB, PEDAL_KNOB = 64, 88

PEDAL_KNOBS = {"Drive": (CX - 100, 86), "Level": (CX + 100, 86), "Tone": (CX, 168)}
LED_AT = (CX, 38)
FS_AT = (CX, 478)

SCREEN = (784, 350, 478, 240)                        # x, y, w, h
VOICE_KEYS_X = (944, 1016, 1088, 1160, 1232)
VOICE_KEYS_Y = 150

GREEN, GREEN_LO = (44, 138, 109), (36, 120, 96)     # the famous green, softened a little (satin)
BOTTLE, BOTTLE_LO = (22, 66, 52), (15, 48, 38)       # our deck: deep bottle green
BRINE = (248, 252, 238)                              # pale brine print
DIM = (170, 196, 162)
SILVER, SILVER_LO = (198, 196, 188), (150, 148, 142)


def rr(d, r, rad, inset=0, **kw):
    x, y, w, h = r
    d.rounded_rectangle([x + inset, y + inset, x + w - inset, y + h - inset], radius=max(1, rad - inset), **kw)


# ------------------------------------------------------------------------------------------------------------------
# Our own tall condensed capitals: each letter on a 100 x w grid, drawn as solid strokes with squared round corners
# ------------------------------------------------------------------------------------------------------------------
ST = 14.5                                            # stroke


def _letter(d, c, ox, sx, sy, fill=255):
    def R(x0, y0, x1, y1, r=0, corners=None):
        box = [ox + x0 * sx, y0 * sy, ox + x1 * sx, y1 * sy]
        if r:
            d.rounded_rectangle(box, radius=r * min(sx, sy), fill=fill, corners=corners)
        else:
            d.rectangle(box, fill=fill)

    def cut(x0, y0, x1, y1, r=0, corners=None):
        box = [ox + x0 * sx, y0 * sy, ox + x1 * sx, y1 * sy]
        if r:
            d.rounded_rectangle(box, radius=r * min(sx, sy), fill=0, corners=corners)
        else:
            d.rectangle(box, fill=0)

    def P(*p):
        d.polygon([(ox + x * sx, y * sy) for x, y in p], fill=fill)

    if c == "P":
        R(0, 0, 46, 58, 17, (0, 1, 1, 0))
        cut(ST, ST, 46 - ST, 58 - ST, 6, (0, 1, 1, 0))
        R(0, 0, ST, 100)
        return 46
    if c == "I":
        R(0, 0, ST, 100)
        return ST
    if c == "C":
        R(0, 0, 45, 100, 19)
        cut(ST, ST, 45 - ST, 100 - ST, 8)
        cut(20, 32, 47, 68)
        return 45
    if c == "K":
        R(0, 0, ST, 100)
        P((ST - 1, 46), (31, 0), (47, 0), (ST + 9, 56), (ST - 1, 62))
        P((ST + 2, 48), (ST + 14, 40), (48, 100), (31, 100))
        return 48
    if c == "L":
        R(0, 0, ST, 100)
        R(0, 100 - ST, 39, 100)
        return 39
    if c == "E":
        R(0, 0, ST, 100)
        R(0, 0, 40, ST)
        R(0, 43, 36, 43 + ST)
        R(0, 100 - ST, 40, 100)
        return 40
    if c == "Z":
        R(1, 0, 45, ST)
        R(0, 100 - ST, 45, 100)
        P((28, ST - 1), (45, ST - 1), (17, 100 - ST + 1), (0, 100 - ST + 1))
        return 45
    raise KeyError(c)


def word_mask(word, w, h, gap=9):
    """L mask (at K x flat) of the word, w x h flat px."""
    probe = ImageDraw.Draw(Image.new("L", (4, 4)))
    total = sum(_letter(probe, c, 0, 1, 1) for c in word) + gap * (len(word) - 1)
    sx, sy = w * K / total, h * K / 100.0
    m = Image.new("L", (int(w * K) + 2, int(h * K) + 1), 0)
    x = 0.0
    for c in word:
        g = Image.new("L", m.size, 0)
        adv = _letter(ImageDraw.Draw(g), c, x, sx, sy)
        m.paste(255, (0, 0), g)
        x += (adv + gap) * sx
    return m


def put_word(pr, word, cx, top, w, h, ink, gap=9):
    m = word_mask(word, w, h, gap)
    im = Image.new("RGBA", m.size, tuple(ink) + (0,))
    im.putalpha(m)
    pr.paste(im, cx - w / 2, top)


def dots(pr, cx, cy, r, ink, n=11, skip=()):
    """The white tick dots round a knob (7 to 5 o'clock)."""
    for i in range(n):
        if i in skip:
            continue
        a = math.radians(-150 + 300 * i / (n - 1))
        x, y = cx + r * math.sin(a), cy - r * math.cos(a)
        pr.d.ellipse([x - 2.6, y - 2.6, x + 2.6, y + 2.6], fill=ink + (255,))


def pedal(pr):
    d = pr.d
    for name, (x, y) in PEDAL_KNOBS.items():
        dots(pr, x, y, 53, BRINE, skip=(2, 8) if name == "Tone" else ())
    pr.text((CX - 107, 162), "OVERDRIVE", SEMI, 20, BRINE, track=.4)
    pr.text((CX, 101), "TONE", SEMI, 21, BRINE, track=1.0)
    pr.text((CX + 100, 162), "LEVEL", SEMI, 21, BRINE, track=1.0)
    # the thin white frame of the lower field, broken by the two vertical words and by our mark
    x0, x1, y0, y1 = 36, 348, 290, 594
    w = 3.2
    ink = BRINE + (255,)
    d.arc([x0, y0, x0 + 24, y0 + 24], 180, 270, fill=ink, width=w)
    d.arc([x1 - 24, y0, x1, y0 + 24], 270, 360, fill=ink, width=w)
    d.arc([x0, y1 - 24, x0 + 24, y1], 90, 180, fill=ink, width=w)
    d.arc([x1 - 24, y1 - 24, x1, y1], 0, 90, fill=ink, width=w)
    d.line([(x0 + 12, y0 + w / 2), (x1 - 12, y0 + w / 2)], fill=ink, width=w, caps=False)
    for x in (x0 + w / 2, x1 - w / 2):
        d.line([(x, y0 + 12), (x, 312)], fill=ink, width=w, caps=False)
        d.line([(x, 408), (x, y1 - 12)], fill=ink, width=w, caps=False)
    d.line([(x0 + 12, y1 - w / 2), (CX - 62, y1 - w / 2)], fill=ink, width=w, caps=False)
    d.line([(CX + 62, y1 - w / 2), (x1 - 12, y1 - w / 2)], fill=ink, width=w, caps=False)
    pr.text((x0 + 4, 360), "OUTPUT", SEMI, 21, BRINE, track=1.6, angle=-90, wide=True)
    pr.text((x1 - 4, 360), "INPUT", SEMI, 21, BRINE, track=2.2, angle=90, wide=True)
    put_word(pr, "PICKLEZ", CX, 310, 232, 62, BRINE, gap=10)
    pr.note("PICKLEZ", (CX - 116, 310, CX + 116, 372), 62, BRINE, wide=True)
    pr.text((CX, 394), "green overdrive", SEMI, 21, BRINE, track=1.6)
    pr.mark(gc_mark, CX, 590, 100, BRINE)


def deck(pr, widgets):
    d = pr.d
    rr(d, DECK, 20, 9, outline=(92, 136, 108, 255), width=1.2)
    for x, t in zip(COLS, ("PLAY", "SHAPE", "MORE", "OUT")):
        pr.text((x, 38), t, SEMI, 19, BRINE, track=3.0)
        d.line([(x - 46, 38), (x - 33, 38)], fill=(120, 168, 134), width=1.0)
        d.line([(x + 33, 38), (x + 46, 38)], fill=(120, 168, 134), width=1.0)
    d.line([(900, 28), (900, 322)], fill=(70, 112, 90), width=1.4)
    pr.text((1078, 38), "CONTROL DECK", SEMI, 19, BRINE, track=2.4)
    pr.text((1078, 59), "ours, not on the pedal", SEMI, 17.6, DIM, track=.4)
    for w in widgets:
        if w.get("name"):
            pr.text((w["cx"], w["cy"] + NAME_DY + w.get("name_dy", 0)), w["name"], SEMI, 19, BRINE, track=1.2)
    pr.text((1078, 103), "VOICE  /  five clipping circuits", SEMI, 17.6, BRINE, track=.8)
    for i, t in enumerate(("'79 stock     '82 brighter     Asym three diodes",
                           "LED more headroom     Lift no diodes at all")):
        pr.text((1090, 204 + 26 * i), t, SEMI, 17.6, DIM, track=.3)
    pr.text((1090, 270), "Boost sits after the pedal: push an amp.", SEMI, 17.6, DIM, track=.3)
    pr.text((1090, 296), "Bass 50, Mids 50, Bite 50 = the stock circuit.", SEMI, 17.6, DIM, track=.3)
    # the response screen
    x, y, w, h = SCREEN
    d.rounded_rectangle([x, y, x + w, y + h], radius=8, fill=(10, 18, 14, 255))


def build(widgets):
    """widgets = make_skin.page_widgets(): every live control in flat positions."""
    big = dict(shape="dome", height=.46, skirt=(9, 10, 10), cap_color=(6, 7, 7), cap=.88, rough=.26, coat=.55, flutes=34)
    small = dict(shape="dome", height=.34, skirt=(14, 16, 15), cap_color=(16, 20, 18), cap=.78, rough=.30, coat=.6, collar=True)
    body = dict(color=GREEN, color2=GREEN_LO, finish="satin", bevel=.085)
    sc = stomp3d.Scene(
        slabs=[dict(id="upper", rect=list(UPPER), height=H_UP, radius=20, **body),
               dict(id="lower", rect=list(LOWER), height=H_LO, radius=20, jacks=[[-1, 282], [1, 282]], **body),
               dict(id="deck", rect=list(DECK), height=.42, radius=22, color=BOTTLE, color2=BOTTLE_LO, finish="satin", bevel=.09,
                    screws=[[DECK[0] + 16, DECK[1] + 16], [DECK[0] + DECK[2] - 16, DECK[1] + 16],
                            [DECK[0] + 16, DECK[1] + DECK[3] - 16], [DECK[0] + DECK[2] - 16, DECK[1] + DECK[3] - 16]])],
        styles={"big": big, "deck": small},
        ramps=[dict(like="lower", z0=H_UP - .012, z1=H_LO - .012, **STEP)])
    pr = sc.print
    pedal(pr)
    deck(pr, widgets)
    # the square footswitch: a metal bezel frame and a brushed square button standing in it
    fx, fy = FS_AT
    sc.screen(fx, fy, 120, 84, (226, 222, 210), bezel=11, height=.13, radius=5, metal=.9, rough=.30)
    pr.d.rectangle([fx - 60, fy - 42, fx + 60, fy + 42], fill=(24, 34, 30, 255))
    sc.j.setdefault("blocks", []).append(dict(x=fx, y=fy, w=115, h=79, height=.17, radius=4, color=(196, 190, 178), metal=.92,
                                              rough=.42, bevel=.022, slab="lower"))
    sc.screen(SCREEN[0] + SCREEN[2] / 2, SCREEN[1] + SCREEN[3] / 2, SCREEN[2], SCREEN[3], (10, 18, 14), bezel=7)
    sc.live("response screen", SCREEN[0], SCREEN[1], SCREEN[2], SCREEN[3])
    skin.scene(sc, [w for w in widgets if w["kind"] not in ("curve", "stomp")], SEMI, window=(8, 16, 12),
               rim=(96, 128, 104), key=(36, 74, 58))
    return sc
