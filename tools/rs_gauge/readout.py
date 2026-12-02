"""Readout add-on: speed, gear and drive mode under the tach (an add-on to the gauge).

A separate module on top of the core tach, switched on and off like ignition. Two styles:

audi   like the RS original (the running photo): big speed, "km/h", a divider, the gear below it
       (P N R, D1..D6, M1..M6) and the drive mode at the bottom.
big    gear on top, as big as the Audi speed, and only P N R 1..6 (no D/M letter); the speed
       smaller below the divider, "km/h" under it, the mode at the bottom.

Ignition off (the ignition-off photo): only the gear stays, in the off ink; speed, unit, divider and mode go dark.

Units are the tach's frame units (see gen.py). Big glyphs are monoline strokes drawn like the
scale digits (butt caps, round joins); small text is Barlow outlines (OFL), see gen.text_path.
The running photo fits (half-maximum edges):
  speed "0"   x 639..740, y 278..387, stroke 18 (rows 17.5, columns 18..20)
  "km/h"      x 650..729, y 398..424 (ascender top to baseline)
  divider     x 589..789, y 441..445
  gear "P"    x 657..724, y 471..548, stroke 17, bowl bar centre 0.56 of the height
  mode "RS2"  x 649..732, y 583..614 (red)
All four centre on x = 690.
"""
import json
import gen

CX = 690.0
INK_ON, INK_OFF, RED = gen.INK["on"], gen.INK["off"], gen.RED_HI

# role -> glyph box (outer, stroke inside), stroke, centreline corner radius, letter gap, top y
ROLES = {
    "audi": {
        "speed": dict(H=110.0, W=102.0, s=17.5, r=19.0, gap=16.0, top=278.0),
        "gear":  dict(H=77.0, W=68.0, s=15.5, r=13.0, gap=12.0, top=471.0),
    },
    "big": {
        "gear":  dict(H=118.0, W=104.0, s=20.0, r=21.0, gap=16.0, top=278.0),
        "speed": dict(H=60.0, W=56.0, s=11.0, r=10.5, gap=9.0, top=461.0),
    },
}
DIVIDER = dict(x0=589.0, x1=789.0, y=443.0, w=4.0)
BOTTOM_NARROW = {"1": 0.45}          # width factor of the glyph box (the scale "1" is 25 wide vs 58)
# the BRZ is a manual, so the gear is P, R, N or a bare number in both styles
GEARS = ["P", "R", "N"] + [str(i) for i in range(1, 7)]
GEARS_AUDI = GEARS                   # name kept for live.py
# big-gear style shows R in orange (the shift-light orange)
GEAR_COLORS = {"big": {"R": "#ff6a00"}, "audi": {}}


def glyph(ch, W, H, s, r):
    """centreline path of one stroked glyph in a W x H box (stroke s lies inside the box)"""
    h = s / 2; L, R, T, B = h, W - h, h, H - h
    y = lambda f: T + (B - T) * f
    hook = 0.17 * H
    mid = {"2": .52, "3": .48, "5": .47, "6": .47, "8": .47, "9": .53}.get(ch, .5)
    Mi = y(mid)
    rr = lambda l, t, rt, b, q: (f"M{l + q},{t} L{rt - q},{t} Q{rt},{t} {rt},{t + q} L{rt},{b - q} Q{rt},{b} {rt - q},{b} "
                                 f"L{l + q},{b} Q{l},{b} {l},{b - q} L{l},{t + q} Q{l},{t} {l + q},{t} Z")
    g = {
        "0": rr(L, T, R, B, r),
        "1": f"M{L},{y(.30)} L{R},{T} L{R},{B}",
        "2": f"M{L},{T + hook} L{L},{T + r} Q{L},{T} {L + r},{T} L{R - r},{T} Q{R},{T} {R},{T + r} L{R},{Mi - r} Q{R},{Mi} {R - r},{Mi} "
             f"L{L + r},{Mi} Q{L},{Mi} {L},{Mi + r} L{L},{B} L{W},{B}",
        "3": f"M{L},{T + hook} L{L},{T + r} Q{L},{T} {L + r},{T} L{R - r},{T} Q{R},{T} {R},{T + r} L{R},{B - r} Q{R},{B} {R - r},{B} "
             f"L{L + r},{B} Q{L},{B} {L},{B - r} L{L},{B - hook} M{R},{Mi} L{W * .30},{Mi}",
        "4": f"M{W},{y(.80)} L{h},{y(.80)} L{W * .78},{T} L{W * .78},{H}",
        "5": f"M{W},{T} L{L},{T} L{L},{Mi} L{R - r},{Mi} Q{R},{Mi} {R},{Mi + r} L{R},{B - r} Q{R},{B} {R - r},{B} L{L + r},{B} "
             f"Q{L},{B} {L},{B - r} L{L},{B - hook}",
        "6": f"M{R},{T + hook} L{R},{T + r} Q{R},{T} {R - r},{T} L{L + r},{T} Q{L},{T} {L},{T + r} L{L},{B - r} Q{L},{B} {L + r},{B} "
             f"L{R - r},{B} Q{R},{B} {R},{B - r} L{R},{Mi + r} Q{R},{Mi} {R - r},{Mi} L{L},{Mi}",
        "7": f"M{L},{T} L{R},{T} L{W * .26},{H}",
        "8": rr(L + 1.5 * s / 7.8, T, R - 1.5 * s / 7.8, Mi, min(r, (Mi - T) / 2)) + " " + rr(L, Mi, R, B, min(r, (B - Mi) / 2)),
        "9": f"M{L},{B - hook} L{L},{B - r} Q{L},{B} {L + r},{B} L{R - r},{B} Q{R},{B} {R},{B - r} L{R},{T + r} Q{R},{T} {R - r},{T} "
             f"L{L + r},{T} Q{L},{T} {L},{T + r} L{L},{Mi - r} Q{L},{Mi} {L + r},{Mi} L{R},{Mi}",
        "P": f"M{L},{H} L{L},{T} L{R - r},{T} Q{R},{T} {R},{T + r} L{R},{y(.56) - r} Q{R},{y(.56)} {R - r},{y(.56)} L{L},{y(.56)}",
        "R": f"M{L},{H} L{L},{T} L{R - r},{T} Q{R},{T} {R},{T + r} L{R},{y(.53) - r} Q{R},{y(.53)} {R - r},{y(.53)} L{L},{y(.53)} "
             f"M{W * .50},{y(.53)} L{R},{H}",
        "N": f"M{L},{H} L{L},{T} L{R},{B} L{R},{0}",
        "D": (lambda q: f"M{L},{T} L{R - q},{T} Q{R},{T} {R},{T + q} L{R},{B - q} Q{R},{B} {R - q},{B} L{L},{B} Z")(r * 1.6),
        "M": f"M{L},{H} L{L},{T} L{W / 2},{y(.62)} L{R},{T} L{R},{H}",
    }
    return g[ch]


def glyph_width(ch, W):
    return W * BOTTOM_NARROW.get(ch, 1.0) * (1.12 if ch == "M" else 1.0)


def glyph_table(role):
    W, H, s, r = role["W"], role["H"], role["s"], role["r"]
    out = {}
    for ch in "0123456789PRNDM":
        w = glyph_width(ch, W)
        out[ch] = dict(w=round(w, 2), d=glyph(ch, w, H, s, r), ox=round(optical_dx(ch, w, H, s), 2))
    return out


def optical_dx(ch, w, H, s):
    """shift that centres a lone glyph by its ink, not its box (the big-gear "1" sat off
    centre). The "1" is a full-height stem on the right plus a short flag, so its visual centre is the
    length-weighted centre of its two strokes."""
    if ch != "1":
        return 0.0
    stem_x, stem_len = w - s / 2, H
    fx0, fy0, fx1, fy1 = s / 2, 0.30 * (H - s) + s / 2, w - s / 2, s / 2
    flag_len = ((fx1 - fx0) ** 2 + (fy1 - fy0) ** 2) ** 0.5
    centre = (stem_x * stem_len + (fx0 + fx1) / 2 * flag_len) / (stem_len + flag_len)
    return w / 2 - centre


def run_svg(text, role, cx=CX):
    """static rendering of a string (used for the preview SVG; the demo does the same in JS)"""
    tab = glyph_table(role); ws = [tab[c]["w"] for c in text]
    x = cx - (sum(ws) + role["gap"] * (len(text) - 1)) / 2 + (tab[text]["ox"] if len(text) == 1 else 0); out = []
    for c, w in zip(text, ws):
        out.append(f'<path transform="translate({x:.2f},{role["top"]:.2f})" d="{tab[c]["d"]}"/>'); x += w + role["gap"]
    return "".join(out)


# ---------------------------------------------------------------- Barlow text, fitted to the photo boxes
def fit_text(text, weight, box, ref=None):
    """Barlow outline whose ink box is `box` (x0, x1, ytop, ybase). With ref=(text, box), the scale comes from
    fitting `ref` instead and `text` is centred on CX with the same scale (for mode names of any length)."""
    from fontTools.ttLib import TTFont
    from fontTools.pens.boundsPen import BoundsPen
    import os
    f = TTFont(os.path.join(gen.FONT_DIR, f"Barlow-{weight}.ttf")); gs = f.getGlyphSet(); cmap = f.getBestCmap()
    def ink(t):
        bp = BoundsPen(gs); cx = 0; xmin = None; xmax = None
        for c in t:
            n = cmap[ord(c)]; bp2 = BoundsPen(gs); gs[n].draw(bp2)
            if bp2.bounds:
                a, b, c2, d = bp2.bounds
                xmin = cx + a if xmin is None else min(xmin, cx + a); xmax = cx + c2
            cx += f["hmtx"][n][0]
        return xmin, xmax, cx
    rt, rb = (ref or (text, box))
    x0, x1, yt, yb = rb
    # ascender/cap top of the reference run in font units
    top = 0
    for c in rt:
        bp = BoundsPen(gs); gs[cmap[ord(c)]].draw(bp)
        if bp.bounds: top = max(top, bp.bounds[3])
    sy = (yb - yt) / top
    a, b, adv = ink(rt); sx = (x1 - x0) / (b - a)
    a2, b2, adv2 = ink(text)
    if ref is None:
        X = x0 - a * sx
    else:
        X = CX - (a2 + b2) / 2 * sx
    upm = f["head"].unitsPerEm
    size = sy * upm / gen.CAP_MATCH
    return gen.text_path(text, weight, X, yb, size, adv2 * sx)


def label_size_text(text, ytop):
    """`text` at exactly the label's em size and horizontal stretch, centred on CX, ink top at ytop"""
    from fontTools.ttLib import TTFont
    from fontTools.pens.boundsPen import BoundsPen
    import os
    f = TTFont(os.path.join(gen.FONT_DIR, "Barlow-SemiBold.ttf")); gs = f.getGlyphSet(); cmap = f.getBestCmap()
    upm = f["head"].unitsPerEm
    adv = lambda t: sum(f["hmtx"][cmap[ord(c)]][0] for c in t)
    sx = gen.LBL_LEN / adv("1 / min x 1000"); sy = 29.5 * gen.CAP_MATCH / upm
    x = 0; a = b = top = None
    for c in text:
        n = cmap[ord(c)]; bp = BoundsPen(gs); gs[n].draw(bp)
        if bp.bounds:
            a = x + bp.bounds[0] if a is None else a; b = x + bp.bounds[2]; top = max(top or 0, bp.bounds[3])
        x += f["hmtx"][n][0]
    return gen.text_path(text, "SemiBold", CX - (a + b) / 2 * sx, ytop + top * sy, 29.5, adv(text) * sx)


KMH_BOX_AUDI = (650.0, 729.0, 398.0, 424.0)
MODE_REF = ("RS2", (649.0, 732.0, 584.0, 613.0))
# two modes only, MANUAL in white and TRACK in red (like the RS "RS2"), same size
MODES = {"MANUAL": "currentColor", "TRACK": RED}


def layout(style):
    if style == "audi":
        kmh = fit_text("km/h", "SemiBold", KMH_BOX_AUDI)
    else:
        # same size as the "1 / min x 1000" label (same em size and stretch)
        sp = ROLES["big"]["speed"]; kmh = label_size_text("km/h", sp["top"] + sp["H"] + 8.0)
    modes = {m: fit_text(m, "Bold", None, ref=MODE_REF) for m in MODES}
    return dict(kmh=kmh, modes=modes)


def cfg():
    out = {"cx": CX, "divider": DIVIDER, "modeColors": MODES, "gearColors": GEAR_COLORS, "ink": {"on": INK_ON, "off": INK_OFF}, "red": RED, "styles": {}}
    for st, roles in ROLES.items():
        lay = layout(st)
        out["styles"][st] = {k: dict(role, glyphs=glyph_table(role)) for k, role in roles.items()}
        out["styles"][st].update(kmh=lay["kmh"], modes=lay["modes"])
    return out


def readout_svg():
    """empty containers; readout.js fills them. Kept last in the SVG so it draws on top."""
    d = DIVIDER
    return (f'\n  <g id="readout" color="{INK_ON}">'
            f'<g id="ro-speed" fill="none" stroke="currentColor" stroke-linejoin="round" stroke-linecap="butt"/>'
            f'<path id="ro-kmh" fill="currentColor"/>'
            f'<line id="ro-div" x1="{d["x0"]}" y1="{d["y"]}" x2="{d["x1"]}" y2="{d["y"]}" stroke="currentColor" stroke-width="{d["w"]}" stroke-linecap="round"/>'
            f'<g id="ro-gear" fill="none" stroke="currentColor" stroke-linejoin="round" stroke-linecap="butt"/>'
            f'<path id="ro-mode" fill="currentColor"/></g>')


if __name__ == "__main__":
    c = cfg()
    print(json.dumps({k: (len(v) if isinstance(v, (str, dict)) else v) for k, v in c["styles"]["audi"].items()})[:400])


def static_svg(style="audi", speed="0", gear="P", mode="RS2", on=True):
    """one fixed frame of the readout (for previews and photo overlays)"""
    R = ROLES[style]; d = DIVIDER
    if style == "big": gear = gear.lstrip("DM") or gear
    ink = INK_ON if on else INK_OFF
    sp = R["speed"]; gr = R["gear"]
    lay = layout(style)
    md = fit_text(mode, "Bold", None, ref=MODE_REF) if mode else ""
    mcol = MODES.get(mode, RED)
    parts = [f'<g id="readout" color="{ink}">']
    if on:
        parts.append(f'<g fill="none" stroke="currentColor" stroke-width="{sp["s"]}" stroke-linejoin="round">{run_svg(speed, sp)}</g>')
        parts.append(f'<path fill="currentColor" d="{lay["kmh"]}"/>')
        parts.append(f'<line x1="{d["x0"]}" y1="{d["y"]}" x2="{d["x1"]}" y2="{d["y"]}" stroke="currentColor" stroke-width="{d["w"]}" stroke-linecap="round"/>')
    gcol = GEAR_COLORS[style].get(gear, "currentColor")
    parts.append(f'<g fill="none" stroke="{gcol}" stroke-width="{gr["s"]}" stroke-linejoin="round">{run_svg(gear, gr)}</g>')
    if on and md:
        parts.append(f'<path fill="{mcol}" d="{md}"/>')
    parts.append("</g>")
    return "".join(parts)
