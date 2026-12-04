"""LCD assets for the tach on the LILYGO T-Display-S3 (320 x 170).

The phone draws the SVG directly. The ESP32 cannot, so this script renders each layer of the same
SVG once on the PC (Edge headless, 4x supersampled, white on black), shrinks it to a 320 x 170 coverage
mask, and writes the masks run-length coded into a C++ header. The firmware blends the masks every
frame (firmware/lilygo_display/ZD8_LILYGO_Display/tach_lcd.h). Geometry that moves with rpm (bar edge, shift marks, gear lines, wake scan)
comes from the same pose table the SVG demo uses (one pose per 10 rpm).

Run from the folder that holds gen.py, live.py, readout.py, boot.py and render.ps1:
    python lcd_assets.py <output header path>
"""
import math, os, re, subprocess, sys
import xml.etree.ElementTree as ET
import numpy as np
from PIL import Image
import gen, live, readout, boot

W, H, SS = 320, 170, 4
U = 3.75                                   # SVG units per LCD pixel (1200 / 320)
VB = (50.0, 15.0 - (H * U - 630) / 2, W * U, H * U)   # the 1200 x 630 gauge frame, centred in 170 rows
NS = "http://www.w3.org/2000/svg"
ET.register_namespace("", NS)
HERE = os.path.dirname(os.path.abspath(__file__))


def q(tag):
    return f"{{{NS}}}{tag}"


def whiten(el):
    for e in el.iter():
        for a in ("fill", "stroke"):
            v = e.get(a)
            if v is not None and v != "none" and not v.startswith("url("):
                e.set(a, "#ffffff")
        if e.get("color") is not None:
            e.set("color", "#ffffff")


def layer(svg_text, keep, tweak=None):
    """the SVG with only `keep` (ids) visible and drawn white"""
    root = ET.fromstring(svg_text)
    root.set("visibility", "hidden")
    for d in root.iter(q("defs")):
        d.set("visibility", "visible")
    for e in root.iter():
        if e.get("id") in keep:
            e.set("visibility", "visible")
            whiten(e)
    if tweak:
        tweak(root)
    root.set("viewBox", " ".join(f"{v:g}" for v in VB))
    root.set("width", str(W * SS)); root.set("height", str(H * SS))
    for e in root.iter():                     # the stacked copies share one page: park the rpm clip fully open
        if e.get("id") == "fbp": e.set("transform", "translate(1500,0)")
    return ET.tostring(root, encoding="unicode")


def unique_ids(svg_text, k):
    """stacked SVGs share one HTML document, where url(#id) finds the first match: prefix every id"""
    p = f"L{k}-"
    svg_text = re.sub(r'(?<![\w-])id="([^"]+)"', lambda m: f'id="{p}{m.group(1)}"', svg_text)
    svg_text = re.sub(r'url\(#([^)]+)\)', lambda m: f'url(#{p}{m.group(1)})', svg_text)
    return re.sub(r'href="#([^"]+)"', lambda m: f'href="#{p}{m.group(1)}"', svg_text)


def by_id(root, i):
    for e in root.iter():
        if e.get("id") == i:
            return e
    raise KeyError(i)


def render(svgs, name):
    """stack the SVGs in one page, screenshot it once, return one W x H coverage array per SVG"""
    page = ("<!doctype html><html><head><style>html,body{margin:0;background:#000}svg{display:block}</style></head><body>"
            + "".join(unique_ids(v, k) for k, v in enumerate(svgs)) + "</body></html>")
    html = os.path.join(HERE, f"_lcd_{name}.html"); png = f"_lcd_{name}.png"
    open(html, "w", encoding="utf-8").write(page)
    subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", os.path.join(HERE, "render.ps1"),
                    "-in", os.path.basename(html), "-out", png, "-w", str(W * SS), "-h", str(H * SS * len(svgs)), "-vt", "2500"],
                   check=True, cwd=HERE)
    img = np.asarray(Image.open(os.path.join(HERE, png)).convert("RGB"), dtype=np.float64)
    out = []
    for k in range(len(svgs)):
        blk = img[k * H * SS:(k + 1) * H * SS, :W * SS, 1]
        out.append(blk.reshape(H, SS, W, SS).mean(axis=(1, 3)) / 255.0)
    return out


def rle(values):
    """u8 run-length code: b < 128 -> b+1 zeros; b >= 128 -> (b-127) literal bytes follow"""
    v = list(values); out = bytearray(); i = 0; n = len(v)
    while i < n:
        if v[i] == 0:
            j = i
            while j < n and v[j] == 0 and j - i < 128: j += 1
            out.append(j - i - 1); i = j
        else:
            j = i
            while j < n and j - i < 128 and not (v[j] == 0 and j + 1 < n and v[j + 1] == 0): j += 1
            out.append(127 + (j - i)); out += bytes(v[i:j]); i = j
    return bytes(out)


def u8(a):
    return np.clip(np.round(a * 255), 0, 255).astype(np.uint8).ravel()


def carr(name, data, ctype="uint8_t"):
    rows = [",".join(str(int(b)) for b in data[i:i + 40]) for i in range(0, len(data), 40)]
    return f"static const {ctype} {name}[{len(data)}] PROGMEM = {{\n" + ",\n".join(rows) + "\n};\n"


def bbox_px(points_units, pad=0.0):
    xs = [(x - VB[0]) / U for x, _ in points_units]; ys = [(y - VB[1]) / U for _, y in points_units]
    return [int(math.floor(min(xs) - pad)), int(math.floor(min(ys) - pad)), int(math.ceil(max(xs) + pad)), int(math.ceil(max(ys) + pad))]


# ---------------------------------------------------------------- welcome lettering (LCD sizes)
GREY, GREEN = (0x8b, 0x8f, 0x96), (0x3d, 0xdc, 0x84)
LCD_LOG_X0, LCD_LOG_X1, LCD_LOG_Y0, LCD_LOG_DY, LCD_CAP = 760.0, 1214.0, 300.0, 44.0, 22.0
RDY_DY = 11   # READY sits where PLEASE WAIT is; kept apart in the mask, moved up when drawn
LCD_BAR_Y = LCD_LOG_Y0 + LCD_LOG_DY * (len(boot.LOG) - 1) + 22.0


def text_items():
    """(id, text, x, baseline, cap, tracking, anchor, colour) in gauge units"""
    items = [("corner", "TACHOMETER", 64, 52, 24, 4.0, "start", (255, 255, 255)),
             ("corner2", "SYSTEM INITIALIZING", 64, 88, 20, 3.4, "start", GREY)]
    for i, (a, b, col) in enumerate(boot.LOG):
        y = LCD_LOG_Y0 + i * LCD_LOG_DY
        items.append((f"l{i}", a, LCD_LOG_X0, y, LCD_CAP, 3.0, "start", GREY))
        c = tuple(int(col[k:k + 2], 16) for k in (1, 3, 5))
        items.append((f"v{i}", b, LCD_LOG_X1, y, LCD_CAP, 3.0, "end", c))
    sy = LCD_BAR_Y + 44
    items += [("step", "SYSTEM CHECK", LCD_LOG_X0, sy, 19, 3.0, "start", GREY),
              ("wait", "PLEASE WAIT", LCD_LOG_X1, sy, 19, 3.0, "end", GREY),
              ("rdy", "READY", LCD_LOG_X1, sy + RDY_DY * U, 19, 3.0, "end", (255, 255, 255))]   # drawn RDY_DY px higher
    return items


def text_bbox(text, x, baseline, cap, tracking, anchor):
    from fontTools.ttLib import TTFont
    f = TTFont(os.path.join(gen.FONT_DIR, "Barlow-SemiBold.ttf")); cmap = f.getBestCmap(); upm = f["head"].unitsPerEm
    sc = cap / (0.700 * upm)
    width = sum(f["hmtx"][cmap[ord(c)]][0] * sc for c in text) + tracking * (len(text) - 1)
    x0 = x - width if anchor == "end" else x
    return bbox_px([(x0, baseline - cap * 1.05), (x0 + width, baseline + cap * 0.25)], pad=1)


def trace_list():
    """welcome trace: for each LCD pixel near the rail and the two border lines, the fraction of the
    path length where the pen reaches it and its coverage (line 1.6 px wide)"""
    def pts(d):
        return [tuple(map(float, p.split(","))) for p in d.replace("M", "").replace("Z", "").split(" L")]
    paths = [pts(gen.RAIL_D), pts(gen.LINES["thin"][0]), pts(gen.LINES["thick"][0])]
    paths[0].append(paths[0][0])
    yy, xx = np.mgrid[0:H, 0:W]
    cx = VB[0] + (xx + 0.5) * U; cy = VB[1] + (yy + 0.5) * U
    best = np.full((H, W), 1e9); frac = np.zeros((H, W)); pid = np.zeros((H, W), int)
    for k, P in enumerate(paths):
        P = np.array(P); seg = np.diff(P, axis=0); L = np.hypot(seg[:, 0], seg[:, 1]); cum = np.concatenate([[0], np.cumsum(L)]); tot = cum[-1]
        for i in range(len(seg)):
            if L[i] < 1e-9: continue
            ax, ay = P[i]; dx, dy = seg[i]
            t = np.clip(((cx - ax) * dx + (cy - ay) * dy) / (L[i] ** 2), 0, 1)
            d = np.hypot(cx - (ax + t * dx), cy - (ay + t * dy))
            m = d < best
            best[m] = d[m]; frac[m] = ((cum[i] + t * L[i]) / tot)[m]; pid[m] = k
    a = np.clip(0.8 + 0.5 - best / U, 0, 1)
    out = []
    for y in range(H):
        for x in range(W):
            if a[y, x] > 0.02:
                out.append((y * W + x, int(round(frac[y, x] * 255)), (pid[y, x] << 6) | int(round(a[y, x] * 63))))
    return out


def main(dst):
    on75 = live.live_svg(redline=gen.FA24_REDLINE)
    on40 = live.live_svg(redline=gen.FA24_COLD_CAP)
    big = readout.cfg()["styles"]["big"]

    def ro_static(root):
        by_id(root, "ro-kmh").set("d", big["kmh"])

    specs = [("outline", on75, ["rail", "tabs", "thin", "thick", "label"], None),
             ("dots", on75, ["dotfield"], None),
             ("digits", on75, ["scale"], None),
             ("ready", on75, ["st-on"], None),
             ("off", on75, ["st-off"], None),
             ("red75", on75, ["redzone"], None),
             ("red40", on40, ["redzone"], None),
             ("bar", on75, ["rpmbar"], None)]
    specs += [(f"b{i}", on75, [f"b{i}"], None) for i in range(5)]
    specs += [("flash", on75, ["flash"], None), ("rostatic", on75, ["ro-kmh", "ro-div"], ro_static)]
    svgs = [layer(src, set(keep), tw) for (_, src, keep, tw) in specs]
    masks = {}
    for i in range(0, len(svgs), 8):
        part = render(svgs[i:i + 8], f"p{i // 8}")
        for k, m in enumerate(part):
            masks[specs[i + k][0]] = m

    # glyph atlas: big-gear role (gear P R N 1-6, speed 0-9), each glyph in its own pixel-aligned cell
    atlas_svg = [f'<svg xmlns="{NS}" viewBox="0 0 {W * U:g} {H * U:g}" width="{W * SS}" height="{H * SS}">']
    glyphs = []
    x, y, rowh = 1, 1, 0
    for role_name, chars in (("gear", "PRN123456"), ("speed", "0123456789")):
        role = big[role_name]
        for c in chars:
            g = role["glyphs"][c]
            cw, ch = int(math.ceil(g["w"] / U)) + 2, int(math.ceil(role["H"] / U)) + 2
            if x + cw > W: x, y, rowh = 1, y + rowh + 1, 0
            atlas_svg.append(f'<path d="{g["d"]}" transform="translate({(x + 1) * U:g},{(y + 1) * U:g})" fill="none" stroke="#fff" '
                             f'stroke-width="{role["s"]}" stroke-linejoin="round" stroke-linecap="butt"/>')
            glyphs.append(dict(role=role_name, c=c, ax=x, ay=y, cw=cw, ch=ch, w=g["w"], ox=g.get("ox", 0.0)))
            x += cw + 1; rowh = max(rowh, ch)
    atlas_svg.append("</svg>")
    # welcome lettering at its LCD place
    items = text_items()
    txt_svg = [f'<svg xmlns="{NS}" viewBox="{" ".join(f"{v:g}" for v in VB)}" width="{W * SS}" height="{H * SS}">']
    for (_, t, x0, yb, cap, tr, anc, _) in items:
        txt_svg.append(f'<path fill="#fff" d="{boot.tracked(t, "SemiBold", x0, yb, cap, tr, anc)}"/>')
    txt_svg.append("</svg>")
    atlas, words = render(["".join(atlas_svg), "".join(txt_svg)], "atlas")

    # digit boxes: one digit mask, coloured per digit (red above the redline)
    root = ET.fromstring(on75)
    dboxes = []
    for k in range(1, 9):
        e = by_id(root, f"d{k}")
        tx, ty = map(float, e.get("transform")[10:-1].split(","))
        nums = [float(v) for v in re.findall(r"-?\d+\.?\d*", e.get("d"))]
        pts = [(tx + nums[i], ty + nums[i + 1]) for i in range(0, len(nums) - 1, 2)]
        dboxes.append(bbox_px(pts, pad=2))
    # blocks packed: (index+1) << 5 | coverage (0..31)
    bk = np.stack([masks[f"b{i}"] for i in range(5)]); which = bk.argmax(0); cov = bk.max(0)
    blocks = np.where(cov > 0.5 / 31, ((which + 1) << 5) | np.round(cov * 31).astype(int), 0).astype(np.uint8).ravel()
    # The ghost's thin outline. On the LCD it is the bar's inner rim, one pixel wide: the bar's
    # coverage minus its 3 x 3 minimum (1 on the edge pixels, 0 inside and outside).
    from scipy.ndimage import minimum_filter
    masks["baredge"] = np.clip(masks["bar"] - minimum_filter(masks["bar"], size=3, mode="constant"), 0, 1)
    trace = trace_list()
    pos = [row[:3] for row in live.POS]
    step = np.median([math.hypot(pos[i + 1][0] - pos[i][0], pos[i + 1][1] - pos[i][1]) for i in range(len(pos) - 1)])
    rpm_per_px = 10.0 * U / step
    kx, ky, (dx, dy) = boot.knee()
    hexrgb = lambda h: f"0x{h[1:3]}, 0x{h[3:5]}, 0x{h[5:7]}"

    out = ["#pragma once", "// Generated by tools/rs_gauge/lcd_assets.py. Do not edit by hand.",
           "// Coverage masks of the tach SVG at 320 x 170, run-length coded (see tach_lcd.h, rleDecode).",
           "// Lettering: Barlow, SIL Open Font License 1.1 (tools/fonts/barlow/OFL.txt).",
           "#include <cstdint>", "#ifndef PROGMEM", "#define PROGMEM", "#endif", "namespace tach_assets {",
           f"constexpr int kW = {W}, kH = {H};",
           f"constexpr float kUnit = {U}f, kViewX = {VB[0]}f, kViewY = {VB[1]}f;   // SVG units per pixel and frame origin",
           f"constexpr float kRpmPerPx = {rpm_per_px:.2f}f;   // bar edge travel, for edge smoothing",
           f"constexpr float kKneeX = {kx:.2f}f, kKneeY = {ky:.2f}f, kDiagDx = {dx:.5f}f, kDiagDy = {dy:.5f}f;"]
    sizes = {}
    for name in ("outline", "dots", "digits", "ready", "off", "red75", "red40", "bar", "flash", "rostatic", "baredge"):
        data = rle(u8(masks[name])); sizes[name] = len(data)
        out.append(carr(f"k_{name}", data))
    for name, arr in (("blocks", blocks), ("atlas", u8(atlas)), ("words", u8(words))):
        data = rle(arr); sizes[name] = len(data); out.append(carr(f"k_{name}", data))
    out.append("struct Box { int16_t x0, y0, x1, y1; };")
    out.append("static const Box kDigitBox[8] = {" + ",".join("{%d,%d,%d,%d}" % tuple(b) for b in dboxes) + "};")
    out.append("struct Glyph { char c; uint8_t role; int16_t ax, ay, cw, ch; float w, ox; };   // role 0 gear, 1 speed")
    out.append("static const Glyph kGlyphs[] = {" + ",".join(
        "{'%s',%d,%d,%d,%d,%d,%.3ff,%.3ff}" % (g["c"], 0 if g["role"] == "gear" else 1, g["ax"], g["ay"], g["cw"], g["ch"], g["w"], g["ox"]) for g in glyphs) + "};")
    out.append(f"constexpr int kGlyphCount = {len(glyphs)};")
    for rn in ("gear", "speed"):
        r = big[rn]
        out.append(f"constexpr float k{rn.capitalize()}Top = {r['top']}f, k{rn.capitalize()}Gap = {r['gap']}f, k{rn.capitalize()}H = {r['H']}f;")
    out.append(f"constexpr float kReadoutCx = {readout.cfg()['cx']}f, kDivX0 = {readout.DIVIDER['x0']}f, kDivX1 = {readout.DIVIDER['x1']}f;")
    out.append("struct Item { int16_t x0, y0, x1, y1; uint8_t r, g, b; };")
    out.append(f"constexpr int kReadyDy = {RDY_DY};   // the READY item is drawn this many pixels higher")
    names = []
    rows = []
    for (iid, t, x0, yb, cap, tr, anc, col) in items:
        b = text_bbox(t, x0, yb, cap, tr, anc); names.append(iid)
        rows.append("{%d,%d,%d,%d,%d,%d,%d}" % (*b, *col))
    out.append("// " + " ".join(f"{i}:{n}" for i, n in enumerate(names)))
    out.append("static const Item kItems[] = {" + ",".join(rows) + "};")
    out.append(f"constexpr int kItemCount = {len(items)}, kLogLines = {len(boot.LOG)};")
    out.append(f"constexpr float kLogBarX0 = {LCD_LOG_X0}f, kLogBarX1 = {LCD_LOG_X1}f, kLogBarY = {LCD_BAR_Y}f;")
    out.append("struct TracePx { uint16_t i; uint8_t frac; uint8_t pathCov; };   // pathCov: path << 6 | coverage 0..63")
    out.append(f"static const TracePx kTrace[{len(trace)}] PROGMEM = {{" + ",".join("{%d,%d,%d}" % t for t in trace) + "};")
    out.append(f"constexpr int kTraceCount = {len(trace)};")
    out.append(f"static const float kPose[{len(pos)}][3] PROGMEM = {{" + ",".join("{%.3ff,%.3ff,%.4ff}" % tuple(p) for p in pos) + "};")
    out.append(f"constexpr int kPoseCount = {len(pos)};")
    out.append("static const uint8_t kBlockRgb[5][3] = {" + ",".join("{%s}" % hexrgb(c) for c in live.BLOCK_COLS) + "};")
    out.append(f"static const float kBlockAt[5] = {{" + ",".join(f"{live.BLOCK_REF_REDLINE - r:.3f}f" for _, r in live.BLOCKS) + "};   // block i lights at redline - this")
    out.append(f"constexpr uint8_t kRed[3] = {{{hexrgb(gen.RED_HI)}}}, kOffInk[3] = {{{hexrgb(gen.INK['off'])}}}, kOrange[3] = {{{hexrgb(readout.GEAR_COLORS['big']['R'])}}};")
    out.append(f"constexpr uint8_t kYellow[3] = {{{hexrgb(live.SM_YELLOW)}}}, kUp[3] = {{{hexrgb(live.SM_UP)}}};")
    out.append(f"constexpr float kBlockOpacity = {live.BLOCK_OPACITY}f, kFlashHz = {live.FLASH_HZ}f;")
    c = live.SM_CAR
    out.append("static const float kRpmPerKmh[7] = {" + ",".join(f"{v:.3f}f" for v in c["rpmPerKmh"]) + "};")
    out.append(f"constexpr float kMinKmh = {c['minKmh']}f, kFadeMs = {c['fadeMs']}f, kGhost = {c['ghost']}f, kGhostLine = {c['ghostLine']}f, kNextOp = {c['nextOp']}f, kClutchOp = {c['clutchOp']}f, kYellowAt = {c['yellowAt']}f, kRedAt = {c['redAt']}f;")
    out.append(f"constexpr float kWarmRedline = {gen.FA24_REDLINE}f, kColdRedline = {gen.FA24_COLD_CAP}f, kWarmOilC = {gen.FA24_WARM_OIL_C}f;")
    out.append("}  // namespace tach_assets")
    text = re.sub(r"(?<![\w.])(\d+)f\b", r"\1.0f", "\n".join(out) + "\n")   # 5f is not a C++ literal
    open(dst, "w", encoding="utf-8", newline="\n").write(text)
    print("bytes", sizes, "total", sum(sizes.values()), "trace", len(trace), "rpm/px", round(rpm_per_px, 1))
    Image.fromarray(u8(np.clip(sum(masks[n] for n in ("outline", "dots", "digits", "ready", "bar")), 0, 1)).reshape(H, W)).save("_lcd_check.png")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "tach_lcd_assets.h")
