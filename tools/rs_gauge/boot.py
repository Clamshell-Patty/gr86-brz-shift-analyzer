"""Welcome animation layers: from a black screen to the ignition-off gauge, in the style of a desktop app start-up screen
(dot grid, growing hairlines, outline trace then fill, scan line, corner
labels, a check log with a progress bar, no blinking). All lettering is Barlow outlines (SIL OFL)."""
import os, re, math
import gen

GREY, DIM, GREEN = "#8b8f96", "#151719", "#3ddc84"


def tracked(text, weight, x, baseline, cap, tracking=0.0, anchor="start"):
    """Barlow outline with letter spacing; cap = cap height in units"""
    from fontTools.ttLib import TTFont
    from fontTools.pens.svgPathPen import SVGPathPen
    from fontTools.pens.transformPen import TransformPen
    f = TTFont(os.path.join(gen.FONT_DIR, f"Barlow-{weight}.ttf")); gs = f.getGlyphSet(); cmap = f.getBestCmap()
    upm = f["head"].unitsPerEm; sc = cap / (0.700 * upm)
    names = [cmap[ord(c)] for c in text]
    width = sum(f["hmtx"][n][0] * sc for n in names) + tracking * (len(text) - 1)
    x0 = x - width if anchor == "end" else x
    pen = SVGPathPen(gs, ntos=lambda v: f"{v:.2f}"); cx = x0
    for n in names:
        gs[n].draw(TransformPen(pen, (sc, 0, 0, -sc, cx, baseline))); cx += f["hmtx"][n][0] * sc + tracking
    return pen.getCommands()


def knee():
    """where the rail's horizontal and diagonal centre lines meet, and the diagonal direction"""
    yh = gen.redline_pose(5.0)[1]
    x1, y1, _ = gen.redline_pose(0.5); x2, y2, _ = gen.redline_pose(2.5)
    kx = x1 + (yh - y1) * (x2 - x1) / (y2 - y1)
    L = math.hypot(x2 - x1, y2 - y1)
    return kx, yh, ((x2 - x1) / L, (y2 - y1) / L)


LOG = [("CAN BUS", "LISTEN-ONLY", "#ffffff"), ("ENGINE SPEED", "OK", GREEN), ("VEHICLE SPEED", "OK", GREEN),
       ("GEAR", "OK", GREEN), ("OIL TEMPERATURE", "OK", GREEN), ("SHIFT LIGHTS", "OK", GREEN)]
LX0, LX1, LY0, LDY = 850.0, 1214.0, 330.0, 31.0
BAR_Y = LY0 + LDY * len(LOG) + 4


def boot_svg():
    kx, ky, (dx, dy) = knee()
    out = ['<g id="boot" visibility="hidden">']
    # faint dot grid with a soft round edge
    out.append('<defs><pattern id="bootdots" width="16" height="16" patternUnits="userSpaceOnUse"><circle cx="8" cy="8" r="1.1" fill="#fff" fill-opacity=".22"/></pattern>'
               '<radialGradient id="bootfade" cx="0.5" cy="0.45" r="0.6"><stop offset="0" stop-color="#fff"/><stop offset="1" stop-color="#000"/></radialGradient>'
               '<mask id="bootmask" maskUnits="userSpaceOnUse" x="50" y="15" width="1200" height="630"><rect x="50" y="15" width="1200" height="630" fill="url(#bootfade)"/></mask></defs>')
    out.append('<rect id="bt-grid" x="50" y="15" width="1200" height="630" fill="url(#bootdots)" mask="url(#bootmask)" opacity="0"/>')
    # construction hairlines along the two rail axes, grown from the knee
    out.append(f'<g id="bt-hair" stroke="#fff" stroke-opacity=".28" stroke-width="1">'
               f'<line id="bt-h" x1="{kx - 1400:.1f}" y1="{ky:.1f}" x2="{kx + 1400:.1f}" y2="{ky:.1f}"/>'
               f'<line id="bt-d" x1="{kx - dx * 900:.1f}" y1="{ky - dy * 900:.1f}" x2="{kx + dx * 900:.1f}" y2="{ky + dy * 900:.1f}"/></g>')
    # outline trace: rail edge, thin and thick lines drawn as strokes before the fill appears
    out.append(f'<g id="bt-trace" fill="none" stroke="#fff" stroke-width="1.6" stroke-linejoin="round">'
               f'<path id="tr-rail" d="{gen.RAIL_D}"/><path id="tr-thin" d="{gen.LINES["thin"][0]}"/><path id="tr-thick" d="{gen.LINES["thick"][0]}"/></g>')
    # corner label
    out.append(f'<g id="bt-corner" fill="#fff" opacity="0"><path d="{tracked("TACHOMETER", "SemiBold", 64, 48, 13, 2.6)}"/>'
               f'<path fill="{GREY}" d="{tracked("SYSTEM INITIALIZING", "SemiBold", 64, 70, 13, 2.6)}"/></g>')
    # check log, progress bar, step label
    rows = []
    for i, (a, b, col) in enumerate(LOG):
        y = LY0 + i * LDY
        rows.append(f'<g id="bt-l{i}" opacity="0"><path fill="{GREY}" d="{tracked(a, "SemiBold", LX0, y, 13, 2.2)}"/>'
                    f'<path id="bt-v{i}" fill="{col}" opacity="0" d="{tracked(b, "SemiBold", LX1, y, 13, 2.2, "end")}"/></g>')
    out.append(f'<g id="bt-log">{"".join(rows)}'
               f'<rect x="{LX0}" y="{BAR_Y}" width="{LX1 - LX0}" height="3" fill="{DIM}"/>'
               f'<rect id="bt-bar" x="{LX0}" y="{BAR_Y}" width="0" height="3" fill="#fff"/>'
               + "".join(f'<rect x="{LX0 + (LX1 - LX0) * k / 10 - 0.5:.1f}" y="{BAR_Y + 6}" width="1" height="4" fill="#26282b"/>' for k in range(11))
               + f'<path id="bt-step" fill="{GREY}" d="{tracked("SYSTEM CHECK", "SemiBold", LX0, BAR_Y + 30, 11.5, 2.2)}"/>'
               f'<path id="bt-wait" fill="{GREY}" d="{tracked("PLEASE WAIT", "SemiBold", LX1, BAR_Y + 30, 11.5, 2.2, "end")}"/>'
               f'<path id="bt-rdy" fill="#fff" opacity="0" d="{tracked("READY", "SemiBold", LX1, BAR_Y + 30, 11.5, 2.2, "end")}"/></g>')
    out.append('</g>')
    return "".join(out)


def off_gauge_svg():
    """the ignition-off outline (the ignition-off photo ink), ids prefixed, for the wake animation's background"""
    s = gen.svg(state="off")
    a = s.index('<g id="outline"'); b = s.rindex("</g>") + 4
    block = re.sub(r'id="([^"]+)"', r'id="off-\1"', s[a:b])
    block = block.replace("url(#dots)", "url(#dotsoff)")
    return f'<g id="offgauge" clip-path="url(#offclip)" visibility="hidden">{block}</g>'


def off_dots_pattern():
    """the dot pattern again in the off ink (a pattern takes its colour where it is defined)"""
    s = gen.svg(state="off")
    a = s.index('<pattern id="dots"'); b = s.index("</pattern>", a) + 10
    return s[a:b].replace('id="dots"', 'id="dotsoff"')


def js_cfg():
    kx, ky, (dx, dy) = knee()
    import json
    return "  const BOOT = " + json.dumps(dict(knee=[round(kx, 2), round(ky, 2)], ang=round(math.degrees(math.atan2(dy, dx)), 3),
                                              n=len(LOG), x0=LX0, w=LX1 - LX0)) + ";\n"
