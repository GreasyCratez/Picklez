#!/usr/bin/env python3
"""Picklez skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

The PEDAL page is one 3D scene (tools/face3d.py on the stomp3d kit, tools/stomp3d/README.md): the two-level green pedal
and our control deck beside it. The bake is checked in (tools/chassis/), so this script needs only Pillow and numpy.

Two tabs: PEDAL (fnKeyIndex 0) and BENT (fnKeyIndex 1, tools/bent_board.py + tools/bent_spec.py).

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir>] [--marker-font ...]
"""
import argparse
import cmath
import json
import math
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition,  # noqa: E402
                    knob_overlay_data, menu_overlay_data, overlay_component)
import bent_board  # noqa: E402  the BENT page, shared look across the GreasyCratez family
import bent_spec   # noqa: E402
import face3d      # noqa: E402  the PEDAL page as a 3D scene
import stomp3d     # noqa: E402
import skin        # noqa: E402  (tools/stomp3d/skin.py)

CHASSIS = os.path.join(HERE, "chassis")
SEMI = face3d.SEMI
VALUE = (232, 244, 214)
LIT = (255, 70, 60)

# ------------------------------------------------------------------------------------------------------------------
# Parameters: a mirror of src/od_params.h (checked against build/params.json)
# ------------------------------------------------------------------------------------------------------------------
PARAMS = ["Trim", "Drive", "Tone", "Level", "Engage", "Voice", "Bass", "Mids", "Blend", "Gate", "Bite", "Tight", "Boost",
          "Boost Amt", "Howl", "Starve", "Finger", "Cold Jt", "Ripple", "Leak", "Diodes", "Bend"]
P = {n: i for i, n in enumerate(PARAMS)}
VOICES = ["'79", "'82", "Asym", "LED", "Lift"]
CHOICES = {"Voice": VOICES, "Diodes": ["Stock", "Ge", "OneLeg"]}
BOOLS = ["Engage", "Boost", "Bend"]


def H(name):
    return "Parameter %d" % P[name]


DECK_COLS = [["Drive", "Tone", "Level", "Voice"], ["Bass", "Mids", "Blend", "Gate"], ["Bite", "Tight", "Boost", "Boost Amt"],
             ["Engage", "Trim"]]
NAMES = {"Drive": "OVERDRIVE", "Tone": "TONE", "Level": "LEVEL", "Voice": "VOICE", "Bass": "BASS", "Mids": "MIDS",
         "Blend": "BLEND", "Gate": "GATE", "Bite": "BITE", "Tight": "TIGHT", "Boost": "BOOST", "Boost Amt": "BOOST AMT",
         "Trim": "TRIM"}
DEMO_TEXT = {"Drive": "12:00", "Tone": "12:00", "Level": "12:00", "Voice": "'79", "Bass": "Stock", "Mids": "Stock",
             "Blend": "Pedal", "Gate": "Off", "Bite": "Stock", "Tight": "Off", "Boost": "", "Boost Amt": "+8.0 dB",
             "Trim": "+0.0 dB"}
NORM = {"Drive": .5, "Tone": .5, "Level": .5, "Voice": 0.0, "Bass": .5, "Mids": .5, "Blend": 1.0, "Gate": 0.0, "Bite": .5,
        "Tight": 0.0, "Boost": 0.0, "Boost Amt": .4, "Trim": 24.0 / 36.0, "Engage": 1.0}


# ------------------------------------------------------------------------------------------------------------------
# The screen: the small-signal response (the same network as src/od_engine.h, by phasors) and the voice's clip shape
# ------------------------------------------------------------------------------------------------------------------
DIODES = [(2.52e-9, .0453, 2.52e-9, .0453), (2.52e-9, .0453, 2.52e-9, .0453), (2.52e-9, .0906, 2.52e-9, .0453),
          (3.0e-18, .05, 3.0e-18, .05), (0, 0, 0, 0)]
RF = 51e3 + 500e3 * (.12 * .5 + .88 * .125)


def tone_stage(tone, f):
    s = 2 * math.pi * f * 1j
    a = max(0.0, min(1.0, tone))
    t = 2 * a - 1
    p = .5 + .5 * t * (.45 + .55 * t * t)
    ra, rb = max(1.0, p * 20e3), max(1.0, (1 - p) * 20e3)
    rp = ra * rb / (ra + rb)
    k = rb / (ra + rb)
    zs = 220 + 1 / (s * .22e-6)
    ge = 1 / (zs + rp)
    vp = (1 / 1e3) / (1 / 1e3 + 1 / 10e3 + s * .22e-6 + k * ge)
    return vp + 1e3 * (1 - k) * ge * vp


def resp_db(voice, f):
    s = 2 * math.pi * f * 1j
    zg = 4.7e3 + 1 / (s * 47e-9)
    zf = 1 / (1 / RF + s * 51e-12)
    h = (1 + zf / zg) * tone_stage(.5, f)
    g = 20 * math.log10(abs(h) + 1e-12)
    if voice == 1:                                     # the '82 voice's small lift above 2.5 kHz
        g += 2.2 * (f / 2500.0) ** 2 / (1 + (f / 2500.0) ** 2)
    return g


def clip_out(voice, vin):
    """Output volts of the stage at 720 Hz-ish for an input vin (resistive view: what the voice does to a peak)."""
    isf, nf, isr, nr = DIODES[voice]
    i = vin / 4.7e3
    lo, hi = -6.0, 6.0
    for _ in range(50):
        v = (lo + hi) / 2
        cur = v / RF
        if nf:
            cur += isf * (math.exp(min(v / nf, 80)) - 1) - isr * (math.exp(min(-v / nr, 80)) - 1)
        lo, hi = (lo, v) if cur > i else (v, hi)
    if not nf:
        v = v / (1 + (v / 3.5) ** 4) ** .25
    return vin + v


def curve_frame(voice, w, h):
    """One frame of the screen: the hump (left) and the clipping shape (right) of one voice."""
    S = 3
    im = Image.new("RGBA", (w * S, h * S), (10, 20, 15, 255))
    d = ImageDraw.Draw(im)
    f = lambda size: ImageFont.truetype(SEMI, int(size * S))  # noqa: E731
    grid, faint, hi = (40, 72, 54), (78, 112, 88), (232, 240, 196)
    x0, x1, y0, y1 = 14, 312, 48, h - 28
    lo_, hi_, top, bot = math.log10(50), math.log10(10000), 24.0, -6.0
    X = lambda fr: (x0 + (math.log10(fr) - lo_) / (hi_ - lo_) * (x1 - x0)) * S  # noqa: E731
    Y = lambda db: (y0 + (top - min(top, max(bot, db))) / (top - bot) * (y1 - y0)) * S  # noqa: E731
    for fr, lab in ((100, "100"), (720, "720"), (5000, "5k")):
        d.line([(X(fr), y0 * S), (X(fr), y1 * S)], fill=grid if fr != 720 else faint, width=S)
        d.text((X(fr), (h - 14) * S), lab, font=f(17.6), fill=(156, 186, 150), anchor="mm")
    for db in (0, 12):
        d.line([(x0 * S, Y(db)), (x1 * S, Y(db))], fill=grid, width=S)
    freqs = [50 * (200 ** (i / 180)) for i in range(181)]
    for v in range(5):
        if v != voice:
            d.line([(X(fr), Y(resp_db(v, fr))) for fr in freqs], fill=(62, 96, 74), width=int(1.4 * S))
    d.line([(X(fr), Y(resp_db(voice, fr))) for fr in freqs], fill=hi, width=int(3.4 * S), joint="curve")
    d.text((x0 * S, 22 * S), "the hump at noon", font=f(19), fill=(232, 240, 214), anchor="lm")
    # the clip shape
    bx0, bx1, by0, by1 = 332, w - 14, 48, h - 28
    d.line([(318 * S, 14 * S), (318 * S, (h - 14) * S)], fill=grid, width=S)
    d.line([((bx0 + bx1) / 2 * S, by0 * S), ((bx0 + bx1) / 2 * S, by1 * S)], fill=grid, width=S)
    d.line([(bx0 * S, (by0 + by1) / 2 * S), (bx1 * S, (by0 + by1) / 2 * S)], fill=grid, width=S)
    pts_ = []
    for i in range(121):
        vin = -.12 + .24 * i / 120.0
        out = clip_out(voice, vin) if vin else 0.0
        pts_.append(((bx0 + (vin + .12) / .24 * (bx1 - bx0)) * S, ((by0 + by1) / 2 - max(-2.5, min(2.5, out)) / 2.5 * (by1 - by0) / 2) * S))
    d.line(pts_, fill=(244, 196, 120), width=int(3.0 * S), joint="curve")
    d.text(((bx0 + bx1) / 2 * S, 22 * S), "clip shape " + VOICES[voice], font=f(19), fill=(248, 212, 150), anchor="mm")
    d.text(((bx0 + bx1) / 2 * S, (h - 14) * S), "in to out", font=f(17.6), fill=(156, 186, 150), anchor="mm")
    m = Image.new("L", im.size, 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, w * S - 1, h * S - 1], radius=7 * S, fill=255)
    im.putalpha(m)
    return im.resize((w, h), Image.LANCZOS)


# ------------------------------------------------------------------------------------------------------------------
# Layout table
# ------------------------------------------------------------------------------------------------------------------
def engage_words(d, cx, cy, s, on):
    f = ImageFont.truetype(SEMI, int(20 * s))
    d.text((cx, cy), "ENGAGED" if on else "BYPASSED", font=f, fill=(240, 255, 232, 255) if on else (170, 190, 170, 255), anchor="mm")


def boost_words(d, cx, cy, s, on):
    f = ImageFont.truetype(SEMI, int(20 * s))
    ink = (255, 250, 225, 255) if on else (170, 190, 170, 255)
    d.text((cx, cy - 11 * s), "BOOST", font=f, fill=ink, anchor="mm")
    d.text((cx, cy + 11 * s), "ON" if on else "OFF", font=f, fill=ink, anchor="mm")


def voice_words(i):
    def draw(d, cx, cy, s, on):
        f = ImageFont.truetype(SEMI, int(21 * s))
        d.text((cx, cy), VOICES[i], font=f, fill=(250, 255, 236, 255) if on else (190, 212, 188, 255), anchor="mm")
    return draw


def page_widgets():
    wg = []
    for p, (x, y) in face3d.PEDAL_KNOBS.items():
        wg.append(dict(kind="knob", param=p, id=p + " pedal", cx=x, cy=y, size=face3d.PEDAL_KNOB, style="big", wy=None, value=None))
    x, y = face3d.LED_AT
    wg.append(dict(kind="led", param="Engage", id="Engage jewel", cx=x, cy=y, colors=[LIT], r=9.0, strip="led_jewel.png", frames=2))
    x, y = face3d.FS_AT
    wg.append(dict(kind="stomp", param="Engage", id="Engage footswitch", cx=x, cy=y, size=112))
    for c, col in enumerate(DECK_COLS):
        for r, p in enumerate(col):
            x, y = face3d.COLS[c], face3d.ROWS[r]
            win = dict(wy=y + face3d.WIN_DY, ww=face3d.WIN_W, wh=face3d.WIN_H)
            if p in ("Engage", "Boost"):
                wg.append(dict(kind="button", param=p, deck=c + 1, cx=x, cy=y + 18, w=104, h=66, pad=7, pad_y=8, radius=10,
                               draw=engage_words if p == "Engage" else boost_words,
                               lit=(36, 150, 88) if p == "Engage" else (176, 110, 20), glow=.2,
                               on="key_%s_on.png" % p[0].lower(), off="key_%s_off.png" % p[0].lower()))
            else:
                wg.append(dict(kind="knob", param=p, deck=c + 1, name=NAMES[p], cx=x, cy=y, size=face3d.KNOB, style="deck", **win))
    for i, x in enumerate(face3d.VOICE_KEYS_X):
        wg.append(dict(kind="button", param="Voice", id="Voice key %d" % i, idx=i, n=5, cx=x, cy=face3d.VOICE_KEYS_Y, w=62, h=54,
                       pad=5, pad_y=5, radius=8, draw=voice_words(i), lit=(36, 150, 88), glow=.2,
                       on="voice%d_on.png" % i, off="voice%d_off.png" % i))
    x, y, w, h = face3d.SCREEN
    wg.append(dict(kind="curve", param="Voice", id="curve", x=x, y=y, w=w, h=h, cx=x + w / 2, cy=y + h / 2))
    return wg


def placed(ch):
    wg = skin.place(ch, page_widgets())
    for w in wg:
        if w["kind"] == "curve":
            w["box"] = ch.rect(w["x"], w["y"], w["w"], w["h"])
    return wg


def pedal_rects(face):
    return [skin.qrect([w for w in face if w.get("deck") == c + 1], col) for c, col in enumerate(DECK_COLS)]


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
def build_tui(face):
    defs = list(skin.defs(face, VALUE).items())
    ch = []
    for w in face:
        remap = [("Data", H(w["param"]))]
        if w["kind"] == "curve":
            img = obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", "curve.png"), ("numFrames", 5), ("handleName", "Data"))
            ch.append(entry("response curve", "Image", img, "%d %d %d %d" % tuple(w["box"]), "No", "Show", "Always", remap=remap))
        else:
            ch.append(skin.entry_for(w, H, remap))
    bgc = "ff0f2a20"
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), bgc)))
    defs.append(("menu overlay", overlay_component("MenuOverlay", menu_overlay_data(), bgc)))
    tabs = [obj(("version", 1), ("tabName", "PEDAL"), ("fnKeyIndex", 0), ("fnKeySubIndex", 0),
                ("componentDefinition", component_definition([], ch, "ff0f2a20", bg_image="bg_pedal.png")),
                ("qlinkBoundsData", pedal_rects(face)))]
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", 1), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, "ff0f2a20", bg_image="bg_bent.png")),
                    ("qlinkBoundsData", brects)))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements),
               ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("tabs", tabs))
    return obj(("pageData", page))


def build_qlinks():
    def qmap(groups):
        m = {}
        for c, params in enumerate(groups):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    entries = [obj(("Tab", 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(DECK_COLS))),
               obj(("Tab", 2), ("SubTab", 1), ("Bank Direction", "Column"),
                   ("Q-Links", qmap(bent_spec.qlink_columns(bent_spec.SPEC))))]
    prog = qmap(DECK_COLS)
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))),
               ("Program Mode Q-Links", prog))


# ------------------------------------------------------------------------------------------------------------------
# Previews
# ------------------------------------------------------------------------------------------------------------------
def render_preview(bg, face, assets, qrects=None):
    im = bg.copy()
    d = ImageDraw.Draw(im, "RGBA")
    fnt = ImageFont.truetype(SEMI, 21)
    for w in face:
        if w["kind"] == "curve":
            fr = stomp3d.frame(assets["curve.png"], int(round(NORM["Voice"] * 4)), 5)
            im.alpha_composite(fr, tuple(w["box"][:2]))
        else:
            skin.preview(im, w, assets, NORM.get, DEMO_TEXT.get(w["param"], ""), fnt, VALUE)
    for q in qrects or ():
        x, y, w, h = map(int, q.split())
        d.rounded_rectangle([x, y, x + w, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


def check_params(params_json):
    with open(params_json, encoding="utf-8") as f:
        params = json.load(f)["params"]
    names = [p["name"] for p in params]
    if names != PARAMS:
        sys.exit("make_skin: the plugin's parameters differ from the skin's list:\n%s\n%s" % (names, PARAMS))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene", help="only write the 3D scene for tools/stomp3d/bake.py into this folder")
    ap.add_argument("--marker-font", default="sedgwick", help="sedgwick (ships) or a path to a font for mock-ups only")
    a = ap.parse_args()
    if a.marker_font != "sedgwick":
        bent_board.set_marker_font("slopdogz", a.marker_font)
    check_params(a.params)
    if a.scene:
        face3d.build(page_widgets()).export(a.scene)
        return
    ch = stomp3d.Chassis(CHASSIS)
    face = placed(ch)
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    line = dict(color=(248, 250, 244), width=5.0, edge=None, r0=.42, r1=.80)
    deck_line = dict(color=(232, 240, 214), width=3.6, edge=None, r0=.12, r1=.74)
    skin.save_parts(ch, [w for w in face if w["kind"] != "curve"], save, {"big": line, "deck": deck_line}, SEMI)
    sw, sh = ch.rect(*face3d.SCREEN)[2:]
    strip = Image.new("RGBA", (sw, sh * 5))
    for e in range(5):
        strip.paste(curve_frame(e, sw, sh), (0, e * sh))
    save("curve.png", strip)
    bg_pedal = ch.background()
    bg_pedal.convert("RGB").save(os.path.join(a.out, "bg_pedal.png"), optimize=True)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)
    with open(os.path.join(a.out, "TUI.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(build_tui(face)) + "\n")
    with open(os.path.join(a.out, "Q-Links.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(build_qlinks()) + "\n")
    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        render_preview(bg_pedal, face, assets, pedal_rects(face)).convert("RGB").save(os.path.join(a.preview, "Picklez - PEDAL.png"))
        render_preview(bg_pedal, face, assets).convert("RGB").save(os.path.join(a.preview, "Picklez - PEDAL (clean).png"))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(
            os.path.join(a.preview, "Picklez - BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
