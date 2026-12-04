# Breadboard wiring diagram: 10-LED APA102 shift light bench test (SparkFun TXB0104 breakout + 20k pot module).
# Writes bb.svg and bb.html in the current folder; render bb.html to PNG (Edge headless, 1540x1180).
# Output: docs/images/shift-light-breadboard.png. Source of truth for the wiring is docs/guides/shift-light-breadboard.md.
P, X0, NC, DY = 24, 330, 30, 120
def cx(c): return X0 + (c - 1) * P
RY = {k: v + DY for k, v in {'t+': 150, 't-': 174, 'a': 218, 'b': 242, 'c': 266, 'd': 290, 'e': 314,
      'f': 370, 'g': 394, 'h': 418, 'i': 442, 'j': 466, 'b+': 510, 'b-': 534}.items()}
CH = 342 + DY            # channel centre
def h(c, r): return (cx(c), RY[r])
W, H = 1540, 1180
C = dict(v33='#e0312b', v5='#ff8c00', gnd='#222222', data='#18a34a', clk='#d4a900', adc='#2b7bff', io1='#8e3fd6', lead='#7a7a7a')
o = []
add = o.append
def tag(x, y, s, col='#000', size=14, anchor='middle', weight=700):
    add(f'<text x="{x}" y="{y}" font-size="{size}" font-weight="{weight}" text-anchor="{anchor}" fill="{col}">{s}</text>')
def dot(p, col): add(f'<circle cx="{p[0]}" cy="{p[1]}" r="6" fill="{col}" stroke="#000" stroke-width="1"/>')
def wire(pts, col, w=5, ends=True):
    add(f'<polyline points="{" ".join(f"{x},{y}" for x, y in pts)}" fill="none" stroke="#fff" stroke-width="{w+5}" stroke-linejoin="round" stroke-linecap="round"/>')
    add(f'<polyline points="{" ".join(f"{x},{y}" for x, y in pts)}" fill="none" stroke="{col}" stroke-width="{w}" stroke-linejoin="round" stroke-linecap="round"/>')
    if ends:
        for p in (pts[0], pts[-1]):
            if bx0 < p[0] < bx1 and RY['t+'] - 30 < p[1] < RY['b-'] + 30: dot(p, col)
def num(x, y, n):
    add(f'<circle cx="{x}" cy="{y}" r="14" fill="#111"/>'); tag(x, y + 5, n, '#fff', 15)
def resistor(p, q, label):
    add(f'<line x1="{p[0]}" y1="{p[1]}" x2="{q[0]}" y2="{q[1]}" stroke="{C["lead"]}" stroke-width="3"/>')
    mx, my = (p[0] + q[0]) / 2, (p[1] + q[1]) / 2
    add(f'<rect x="{mx-28}" y="{my-10}" width="56" height="20" rx="9" fill="#e3c594" stroke="#8a6a3a"/>')
    tag(mx, my + 5, label, '#3a2a10', 12); dot(p, C['lead']); dot(q, C['lead'])
add(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" font-family="Segoe UI, Arial, sans-serif">')
add(f'<rect width="{W}" height="{H}" fill="#ffffff"/>')
tag(30, 44, 'Shift light bench test: 10 LEDs on a breadboard', '#000', 28, 'start')
tag(30, 72, 'Translator: SparkFun TXB0104 seen from above (chip side up, labels underneath). A row in row e, B row in row g, OE/A1 corner at column 16. Mark that corner: turned 180° it shorts 3.3 V to GND and puts 5 V on A1.', '#555', 15, 'start', 400)
tag(30, 94, 'Follow the + and − printed on your breadboard, not the top/bottom position (orange is only a drawing colour for 5 V). Bridge rails that are split in the middle.', '#a01a10', 14, 'start', 700)
# board
bx0, bx1 = cx(1) - 34, cx(NC) + 34
add(f'<rect x="{bx0}" y="{RY["t+"]-30}" width="{bx1-bx0}" height="{RY["b-"]-RY["t+"]+60}" rx="10" fill="#f3f1ea" stroke="#bbb"/>')
add(f'<rect x="{bx0}" y="{CH-9}" width="{bx1-bx0}" height="18" fill="#e2dfd5"/>')
for r, col, lab in (('t+', C['v33'], '3.3 V rail +'), ('t-', '#2b5bd7', 'GND rail −'), ('b+', C['v5'], '5 V LED rail +'), ('b-', '#2b5bd7', 'GND rail −')):
    y = RY[r]; ly = y - 13 if r in ('t+', 'b+') else y + 13
    add(f'<line x1="{bx0+8}" y1="{ly}" x2="{bx1-8}" y2="{ly}" stroke="{col}" stroke-width="2.5"/>')
    tag(bx1 + 8, y + 5, lab, col, 13, 'start')
for c in range(1, NC + 1):
    for r in RY:
        add(f'<rect x="{cx(c)-4}" y="{RY[r]-4}" width="8" height="8" rx="1.5" fill="#c4bfb1"/>')
    if c in (1, 5, 10, 15, 20, 25, 30):
        tag(cx(c), RY['a'] - 12, str(c), '#999', 11, weight=400); tag(cx(c), RY['j'] + 20, str(c), '#999', 11, weight=400)
for r in 'abcdefghij':
    tag(bx0 + 14, RY[r] + 4, r, '#999', 11, weight=400)
# ---- SparkFun TXB0104 breakout seen from above (chip side up; pins leave the label side), columns 10-16,
# A row in row e, B row in row g, OE end at column 16 (chip-side pinout checked against a real board)
add(f'<rect x="{cx(10)-18}" y="{RY["e"]-16}" width="{6*P+36}" height="{RY["g"]-RY["e"]+32}" rx="6" fill="#c8102e"/>')
add(f'<path d="M {cx(16)+18} {RY["e"]-16} h -22 l 22 22 z" fill="#fff"/>')
tag(cx(13), CH + 6, 'TXB0104', '#fff', 13)
for i, n in enumerate(['GND', 'VCCA', 'A4', 'A3', 'A2', 'A1', 'OE']):
    add(f'<circle cx="{cx(10+i)}" cy="{RY["e"]}" r="5" fill="#f2d36b" stroke="#000"/>'); tag(cx(10 + i), RY['e'] + 19, n, '#fff', 9)
for i, n in enumerate(['GND', 'VCCB', 'B4', 'B3', 'B2', 'B1', 'OE']):
    add(f'<circle cx="{cx(10+i)}" cy="{RY["g"]}" r="5" fill="{"#999" if i == 6 else "#f2d36b"}" stroke="#000"/>'); tag(cx(10 + i), RY['g'] - 9, n, '#fff', 9)
tag(cx(16) + 24, RY['e'] - 22, 'mark: OE/A1 corner', '#c8102e', 11, 'start')
# ---- LILYGO, off board left
lx, ly = 30, RY['a'] - 20
add(f'<rect x="{lx}" y="{ly}" width="160" height="270" rx="10" fill="#1a1a1a"/>')
add(f'<rect x="{lx+16}" y="{ly+40}" width="62" height="190" rx="4" fill="#3a6db0"/>'); tag(lx + 47, ly + 140, 'LCD', '#fff', 13)
tag(lx + 80, ly - 12, 'LILYGO T-Display-S3', '#000', 15)
tag(lx + 80, ly + 292, 'USB-C to the factory USB port', '#333', 12, weight=400)
tag(lx + 80, ly + 310, 'pins NOT in physical order:', '#a01a10', 12)
tag(lx + 80, ly + 326, 'read the board labels', '#a01a10', 12)
pins = [('3V', C['v33']), ('GND', C['gnd']), ('IO11', C['data']), ('IO12', C['clk']), ('IO1', C['io1'])]
def lp(i): return (lx + 142, ly + 50 + i * 40)
for i, (n, col) in enumerate(pins):
    add(f'<circle cx="{lp(i)[0]}" cy="{lp(i)[1]}" r="7" fill="#f2d36b" stroke="#000"/>'); tag(lp(i)[0] - 14, lp(i)[1] + 5, n, '#fff', 13, 'end')
wire([lp(0), (226, lp(0)[1]), (226, RY['t+']), (cx(1), RY['t+'])], C['v33'])
wire([lp(1), (244, lp(1)[1]), (244, RY['t-']), (cx(2), RY['t-'])], C['gnd'])
wire([lp(2), (262, lp(2)[1]), (262, RY['a'] - 26), (cx(15), RY['a'] - 26), h(15, 'a')], C['data'])
wire([lp(3), (280, lp(3)[1]), (280, RY['d']), h(14, 'd')], C['clk'])
wire([lp(4), (208, lp(4)[1]), (208, 212), (cx(30) + 20, 212), (cx(30) + 20, RY['b']), h(29, 'b')], C['io1'], 5)
num(208, ly + 120, '1'); num(306, RY['a'] - 26, '2')
def ceramic(pp, pm, by, label):
    mx = (pp[0] + pm[0]) / 2
    add(f'<line x1="{pp[0]}" y1="{pp[1]}" x2="{mx-4}" y2="{by}" stroke="{C["lead"]}" stroke-width="3"/>')
    add(f'<line x1="{pm[0]}" y1="{pm[1]}" x2="{mx+4}" y2="{by}" stroke="{C["lead"]}" stroke-width="3"/>')
    add(f'<ellipse cx="{mx}" cy="{by}" rx="13" ry="10" fill="#e0a43c" stroke="#8a5a10"/>')
    dot(pp, C['lead']); dot(pm, C['lead'])
    tag(mx + 18, by + 5, label, '#8a5a10', 12, 'start')
ceramic(h(7, 't+'), h(8, 't-'), RY['t+'] - 40, '100 nF')
ceramic(h(7, 'b+'), h(8, 'b-'), RY['b-'] + 40, '100 nF')
# ---- GND bridge
wire([(cx(3), RY['t-']), (cx(3) - 12, RY['t-'] + 20), (cx(3) - 12, RY['b-'] - 20), (cx(3), RY['b-'])], C['gnd'])
num(cx(3) + 20, CH, '3')
# ---- translator power and outputs
wire([h(16, 'c'), (cx(16), RY['t+'])], C['v33']); wire([h(11, 'c'), (cx(11), RY['t+'])], C['v33'])
wire([h(12, 'c'), (cx(12), RY['t-'])], C['gnd'], 4); wire([h(13, 'c'), (cx(13), RY['t-'])], C['gnd'], 4)
wire([h(10, 'c'), (cx(10), RY['t-'])], C['gnd'], 4)
num(cx(17) + 10, RY['c'], '4')
wire([h(11, 'h'), (cx(11), RY['b+'])], C['v5']); wire([h(10, 'h'), (cx(10), RY['b-'])], C['gnd'])
num(cx(9) - 4, RY['i'], '5')
resistor(h(15, 'i'), h(18, 'i'), '68 Ω'); resistor(h(14, 'j'), h(20, 'j'), '68 Ω')
num(cx(21) + 12, RY['h'], '6')
# ---- pot module, off board top
px, py = cx(19), 140
wire([(px + 20, py + 30), (px + 20, py + 60), h(19, 't-')], C['gnd'], 4)
wire([(px + 60, py + 30), (px + 60, py + 66), (cx(22), py + 66), h(22, 't+')], C['v33'], 4)
wire([(px + 100, py + 30), (px + 100, RY['a'] - 30), (cx(25), RY['a'] - 30), h(25, 'a')], C['adc'], 4)
add(f'<rect x="{px-6}" y="{py-34}" width="186" height="64" rx="6" fill="#1d5fb8"/>')
add(f'<circle cx="{px+150}" cy="{py-2}" r="16" fill="#ddd" stroke="#333" stroke-width="2"/>')
tag(px + 64, py - 14, 'pot module 20k', '#fff', 12)
for i, n in enumerate(['GND', 'VCC', 'OUT']):
    tag(px + 20 + i * 40, py + 12, n, '#fff', 10)
    add(f'<circle cx="{px+20+i*40}" cy="{py+26}" r="5" fill="#f2d36b" stroke="#000"/>')
num(px + 206, py - 2, '7')
resistor(h(25, 'c'), h(29, 'c'), '1 kΩ')
# 100 nF from (29,a) to the top GND rail at column 27
x = cx(29)
add(f'<line x1="{x}" y1="{RY["a"]}" x2="{cx(28)+6}" y2="{RY["a"]-20}" stroke="{C["lead"]}" stroke-width="3"/>')
add(f'<line x1="{cx(27)}" y1="{RY["t-"]}" x2="{cx(28)-6}" y2="{RY["a"]-20}" stroke="{C["lead"]}" stroke-width="3"/>')
add(f'<ellipse cx="{cx(28)}" cy="{RY["a"]-20}" rx="12" ry="9" fill="#e0a43c" stroke="#8a5a10"/>')
dot((x, RY['a']), C['lead']); dot((cx(27), RY['t-']), C['lead'])
tag(cx(27) - 2, RY['a'] - 4, '100 nF', '#8a5a10', 11, 'end')
add(f'<rect x="{cx(29)-11}" y="{RY["a"]-12}" width="22" height="{RY["e"]-RY["a"]+24}" rx="6" fill="none" stroke="{C["io1"]}" stroke-width="2.5" stroke-dasharray="5 3"/>')
tag(cx(29) + 18, RY['d'] + 4, 'column 29:', C['io1'], 12, 'start')
tag(cx(29) + 18, RY['d'] + 19, 'one node', C['io1'], 12, 'start')
num(cx(27) + 12, RY['e'] + 2, '8')
# ---- strip, off board right
sx, sy = bx1 + 230, RY['f'] - 40
add(f'<rect x="{sx}" y="{sy}" width="44" height="330" rx="4" fill="#111"/>')
for i in range(10):
    add(f'<rect x="{sx+11}" y="{sy+34+i*29}" width="22" height="17" fill="#eee" stroke="#666"/>')
    tag(sx + 52, sy + 47 + i * 29, '↓', '#999', 13, 'start', 400)
tag(sx + 22, sy + 362, 'APA102, 10 LEDs', '#000', 13)
tag(sx + 22, sy + 378, 'arrows point away from the wires', '#555', 11, weight=400)
pads = [('5V', C['v5']), ('CI', C['clk']), ('DI', C['data']), ('GND', C['gnd'])]
for i, (n, col) in enumerate(pads):
    add(f'<rect x="{sx+3+i*10}" y="{sy+4}" width="8" height="14" fill="#c9a24a"/>')
def pad(i): return (sx + 7 + i * 10, sy + 4)
wire([h(18, 'g'), (cx(18), CH), (bx1 + 160, CH), (bx1 + 160, sy - 60), (pad(2)[0], sy - 60), pad(2)], C['data'], 4)
wire([h(20, 'f'), (cx(20), CH - 9), (bx1 + 150, CH - 9), (bx1 + 150, sy - 72), (pad(1)[0], sy - 72), pad(1)], C['clk'], 4)
wire([h(28, 'b+'), (cx(28), RY['b+'] - 22), (bx1 + 172, RY['b+'] - 22), (bx1 + 172, sy - 48), (pad(0)[0], sy - 48), pad(0)], C['v5'], 4)
wire([h(30, 'b-'), (cx(30), RY['b-'] + 26), (bx1 + 184, RY['b-'] + 26), (bx1 + 184, sy - 36), (pad(3)[0], sy - 36), pad(3)], C['gnd'], 4)
for i, (n, col) in enumerate(pads):
    tag(pad(i)[0], sy - 80 - i * 0, '', col)
tag(sx + 60, sy - 2, 'input pads, left to right:', '#333', 11, 'start', 400)
tag(sx + 60, sy + 14, '5V  CI  DI  GND', '#000', 12, 'start')
tag(sx + 60, sy + 29, '(yours may differ: follow the print)', '#555', 10, 'start', 400)
num(sx + 80, sy + 70, '9')
# ---- 100 uF across the bottom rails, columns 24/25
x = cx(24)
add(f'<line x1="{x}" y1="{RY["b+"]}" x2="{x+14}" y2="{RY["b-"]+30}" stroke="{C["lead"]}" stroke-width="3"/>')
add(f'<line x1="{x+P}" y1="{RY["b-"]}" x2="{x+30}" y2="{RY["b-"]+30}" stroke="{C["lead"]}" stroke-width="3"/>')
add(f'<rect x="{x+2}" y="{RY["b-"]+28}" width="40" height="52" rx="7" fill="#203a8a"/>')
add(f'<rect x="{x+30}" y="{RY["b-"]+28}" width="12" height="52" fill="#c9d3f0"/>')
tag(x + 36, RY['b-'] + 60, '−', '#203a8a', 16)
tag(x + 18, RY['b-'] + 98, '100 µF', '#203a8a', 13)
dot((x, RY['b+']), C['lead']); dot((x + P, RY['b-']), C['lead'])
num(x - 22, RY['b-'] + 50, '10')
# ---- 5 V supply
fy = RY['b-'] + 140
wire([h(27, 'b+'), (cx(27), fy - 20), (cx(27), fy)], C['v5'])
add(f'<rect x="{cx(27)-32}" y="{fy}" width="64" height="28" rx="14" fill="#555"/>'); tag(cx(27), fy + 19, '3 A fuse', '#fff', 11)
wire([(cx(27), fy + 28), (cx(27), fy + 60), (cx(20), fy + 60)], C['v5'], ends=False)
wire([h(26, 'b-'), (cx(26) - 0, fy - 30), (cx(23), fy - 30), (cx(23), fy + 78), (cx(20), fy + 78)], C['gnd'])
add(f'<rect x="{cx(20)-170}" y="{fy+40}" width="170" height="56" rx="8" fill="#444"/>')
tag(cx(20) - 85, fy + 62, 'UGREEN USB-C2 pigtail', '#fff', 12); tag(cx(20) - 85, fy + 80, '(+) to fuse, (−) to GND', '#ddd', 11, weight=400)
num(cx(27) + 50, fy + 14, '11')
# ---- steps
steps = [
 ('1', 'LILYGO 3V to the top + rail, LILYGO GND to the top − rail. Leave the LILYGO 5V pin empty.'),
 ('2', 'LILYGO IO11 into column 15 (A1). IO12 into column 14 (A2). IO1 (purple) into column 29, top half.'),
 ('3', 'Jumper the top − rail to the bottom − rail: one ground for everything.'),
 ('4', 'OE (16) and VCCA (11) to the 3.3 V rail. GND (10), A4 (12) and A3 (13) to the top − rail. 100 nF across.'),
 ('5', 'VCCB (col 11) to the 5 V rail, GND (col 10) to the bottom − rail. B-side OE (col 16) empty. 100 nF across.'),
 ('6', '68 Ω from column 15 (B1) to 18, and from column 14 (B2) to 20. B3 and B4 (columns 13, 12) stay empty.'),
 ('7', 'Pot module: VCC to the 3.3 V rail, GND to the top − rail, OUT into column 25.'),
 ('8', '1 kΩ from 25 to 29. 100 nF from 29 to any nearby top − rail hole. Purple IO1 wire also in 29.'),
 ('9', 'Strip DI from column 18, CI from column 20, under 10 cm. Strip 5V and GND from the bottom rails.'),
 ('10', '100 µF across the bottom rails. Stripe (−, short leg) into the − rail.'),
 ('11', 'UGREEN pigtail (+) through the 3 A fuse to the 5 V rail, (−) to the bottom − rail. Plug in last.'),
 ('12', 'Before power: meter the pigtail (5 V, which wire is +) and check no short between 3.3 V, 5 V and GND.'),
]
ty = RY['b-'] + 250
tag(30, ty - 20, 'Steps (the numbers match the black circles)', '#000', 17, 'start')
for k, (n, s) in enumerate(steps):
    colx = 30 + (k // 6) * 735; yy = ty + 10 + (k % 6) * 34
    num(colx + 14, yy, n); tag(colx + 38, yy + 5, s, '#111', 14, 'start', 400)
warn_y = ty + 10 + 6 * 34 + 6
add(f'<rect x="30" y="{warn_y-22}" width="{W-60}" height="36" rx="6" fill="#fde8e6"/>')
tag(44, warn_y + 2, 'Only these touch 5 V: bottom + rail, fused pigtail (+), VCCB, bottom 100 nF, 100 µF (+), strip 5V. Never the 3.3 V rail, IO11, IO12 or IO1.', '#a01a10', 14, 'start')
# column numbers again on top, with a white halo, so wires do not hide them
for c in (1, 5, 10, 15, 20, 25, 30):
    for y in (RY['a'] - 12, RY['j'] + 20):
        add(f'<text x="{cx(c)}" y="{y}" font-size="11" text-anchor="middle" fill="#999" stroke="#fff" stroke-width="3" paint-order="stroke">{c}</text>')
add('</svg>')
open('bb.svg', 'w', encoding='utf-8').write('\n'.join(o))
open('bb.html', 'w', encoding='utf-8').write('<html><body style="margin:0">' + '\n'.join(o) + '</body></html>')
print(H)
