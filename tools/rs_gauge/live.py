"""live layers (rpm bar, shift lights, flash) and a demo page.

Layers, bottom to top: outline -> shift blocks -> rpm bar -> red zone -> flash.

rpm bar     white, progressive, in the channel between the rail and the dots, drawn ABOVE the shift
            blocks. Its leading edge is always parallel to the 8000 rpm end
            (58.4 deg), like the tick gaps and the red zone front: one half-plane clip through the
            rail centre at the rpm.
shift       five FIXED parallelograms over the dot field, each simply on or off,
lights      one after another. They sit on top of the dots and overlap the bottom quarter of the
            rpm bar (where they show a slightly paler hue, a shift-light photo). Their slant is the "/" at the
            end of the 8000 rpm lower line (L_END, 49.1 deg). Equal widths between 4.5k and 6.7k
            on the scale (RS5 positions); each lights when the rpm reaches its left edge, shifted
            with the redline: threshold = R - (6.7 - edge).
flash       when all five are lit ("time to shift"), the whole dot area and the unfilled rest of the
            rpm bar blink one solid red, drawn on top of everything.
"""
import json, math
import numpy as np
import gen
import readout
import boot
from gen import P

BLOCK_COLS = ["#9be000", "#f0c800", "#ffa000", "#ff6a00", gen.RED_HI]   # lime, yellow, amber, orange, red
BLOCK_R0, BLOCK_R1, BLOCK_REF_REDLINE = 4.5, 6.7, 6.7
BLOCK_GAP = 1.5
BLOCK_OPACITY = 0.85
# The white rpm bar is drawn over the shift lights; no tint of their colour shows on the bar.
# shift marks add-on: line widths and opacities, BRZ drivetrain (RAIJIN constants)
SM_MARK_W, SM_GEAR_W = 3.0, 2.0  # black mark on the bar (blip), gear lines
# The ghost is faint, with a thin white outline all round: the fill is low opacity; the outline runs along
# both bar edges and across the bar at the mark.
SM_GHOST_OPACITY = 0.14          # ghost fill
SM_GHOST_LINE_W = 1.5            # outline width, units (inner stroke of the bar shape; the mark line too)
SM_GHOST_LINE_OPACITY = 0.85
SM_NEXT_OPACITY = 0.20           # the next downshift gear, always shown
SM_CLUTCH_OPACITY = 0.75         # clutch in, every gear with its number
SM_FADE_MS = 600                 # mark and ghost fade away after the clutch is released
SM_YELLOW, SM_UP = "#f0c800", "#2fb8ff"   # downshift target > 4000 yellow, > 6500 red; upshift gears blue
# rpm per km/h fitted from recorded drives (RAIJIN/Clutch Club fit); 6th from the nominal 0.767/1.000 ratio
SM_CAR = dict(rpmPerKmh=[0, 128.9, 77.5, 54.5, 42.9, 35.3, 35.3 * 0.767], minKmh=5, fadeMs=SM_FADE_MS,
              ghost=SM_GHOST_OPACITY, ghostLine=SM_GHOST_LINE_OPACITY, nextOp=SM_NEXT_OPACITY, clutchOp=SM_CLUTCH_OPACITY,
              white="#ffffff", yellow=SM_YELLOW, red=gen.RED_HI, up=SM_UP, yellowAt=4.0, redAt=6.5,
              labelAt=[9.0, 27.4], labelWH=[14.0, 18.0])   # number centred in the bar, beside the line
FLASH_HZ = 4.0                # blink rate, unknown; tune on the car
SLANT = math.degrees(math.atan2(gen.L_END[0][0], gen.L_END[0][1]))   # 49.08, "/" rising to the right
CH_TOP = gen.Y_RAIL_IN + gen.INSET            # 125.09 rpm bar top (rail inner edge + gap)
CH_BOT = gen.BLADE_BOT                        # 148.6 rpm bar bottom = end piece bottom
BLK_TOP = CH_BOT - (CH_BOT - CH_TOP) / 4      # overlaps a quarter of the rpm bar
BLK_BOT = gen.L_TOP - 3.35 + gen.D_DOTS       # dot field bottom edge (220.4)

_xs = [gen.rpm_x(r) for r in np.arange(0, 8.001, 0.01)]
def x_to_rpm(x):
    return float(np.interp(x, _xs[300:], np.arange(3.0, 8.001, 0.01)))   # horizontal part is monotonic

def blocks():
    x0, x1 = gen.rpm_x(BLOCK_R0), gen.rpm_x(BLOCK_R1)
    w = (x1 - x0) / 5; cot = 1 / math.tan(math.radians(SLANT)); g = BLOCK_GAP / 2 / math.sin(math.radians(SLANT))
    out = []
    for i in range(5):
        a, b = x0 + i * w + g, x0 + (i + 1) * w - g          # edge x where it crosses the rail bottom (CH_TOP)
        X = lambda xe, y: xe - (y - CH_TOP) * cot            # "/" : moving down shifts left
        pts = [P(X(a, BLK_TOP), BLK_TOP), P(X(b, BLK_TOP), BLK_TOP), P(X(b, BLK_BOT), BLK_BOT), P(X(a, BLK_BOT), BLK_BOT)]
        out.append([pts, x_to_rpm(x0 + i * w)])
    # shift them sideways so the last block's right edge meets the red zone's bottom-left
    # corner at 6700 (the block's visible top-right corner, below the rpm bar, lands on that corner)
    px, py, _ = gen.redline_pose(BLOCK_R1)
    cx = px + (CH_BOT - py) / math.tan(math.radians(gen.BLADE_ANG))
    bx = x0 + 5 * w - g - (CH_BOT - CH_TOP) * cot
    dx = cx - bx
    return [(gen.poly([p + P(dx, 0) for p in pts]), r) for pts, r in out], dx
BLOCKS, BLOCK_DX = blocks()


def poses():
    """per 10 rpm: [bar edge pose, red zone pose], both (x, y, phi) through the rail centre, same angle"""
    out = []
    for i in range(0, 801):
        rx, ry, rphi = gen.redline_pose(i / 100)
        row = [round(rx, 2), round(ry, 2), round(rphi, 2)]
        out.append(row + row)
    return out
POS = poses()
HALF_NEG = gen.poly([P(-3000, -3000), P(0, -3000), P(0, 3000), P(-3000, 3000)])
HALF_POS = gen.poly([P(0, -3000), P(3000, -3000), P(3000, 3000), P(0, 3000)])


def live_svg(state="on", redline=6.7):
    """layers: dots (back, inside the outline group) -> shift blocks -> flash ->
    rpm bar (covers the blocks) -> red zone"""
    s = gen.svg(state=state, redline=redline)
    defs = [f'<clipPath id="fb"><path id="fbp" d="{HALF_NEG}"/></clipPath>', f'<clipPath id="ghostclip"><path id="ghostp" d="{HALF_NEG}"/></clipPath>',
            f'<clipPath id="revealclip"><path id="revealp" d="{HALF_NEG}" transform="translate(1500,0)"/></clipPath>',
            f'<clipPath id="offclip"><path id="offp" d="{HALF_POS}" transform="translate(-1500,0)"/></clipPath>', boot.off_dots_pattern(),
            '<filter id="glow" filterUnits="userSpaceOnUse" x="-60" y="-80" width="120" height="260"><feGaussianBlur stdDeviation="7" result="b"/>'
            '<feMerge><feMergeNode in="b"/><feMergeNode in="b"/><feMergeNode in="SourceGraphic"/></feMerge></filter>', f'<clipPath id="barclip"><path d="{gen.BAR_D}"/></clipPath>']
    NL = chr(10)
    s = s.replace("  </defs>", "    " + (NL + "    ").join(defs) + NL + "  </defs>", 1)
    blk = "".join(f'<path id="b{i}" d="{d}" fill="{c}" fill-opacity="{BLOCK_OPACITY}" visibility="hidden"/>'
                  for i, ((d, _), c) in enumerate(zip(BLOCKS, BLOCK_COLS)))
    blk = NL + f'  <g id="shift">{blk}</g>'
    flash = NL + f'  <path id="flash" d="{gen.FLASH_D}" fill="{gen.RED_HI}" visibility="hidden"/>'
    bar = NL + f'  <g id="rpmbar" clip-path="url(#fb)"><path d="{gen.BAR_D}" fill="{gen.INK["on"]}"/></g>'
    # shift marks: ghost + white mark under the bar; black mark on top, clipped to the filled bar;
    # gear lines (coloured) and their numbers on top of everything in the channel
    line = lambda w: f"M{-w/2},-300 H{w/2} V300 H{-w/2} Z"
    W, H = SM_CAR["labelWH"]
    # ghost: faint fill plus a thin outline; the outline is the bar shape stroked at twice the width
    # and clipped to the bar, so only its inner half shows. The mark line across the bar has the same width.
    sm_under = (NL + f'  <g id="sm-under" clip-path="url(#barclip)"><g clip-path="url(#ghostclip)"><g id="sm-ghost" visibility="hidden">'
                f'<path d="{gen.BAR_D}" fill="{gen.INK["on"]}" fill-opacity="{SM_GHOST_OPACITY}"/>'
                f'<path d="{gen.BAR_D}" fill="none" stroke="{gen.INK["on"]}" stroke-opacity="{SM_GHOST_LINE_OPACITY}" stroke-width="{2 * SM_GHOST_LINE_W:g}"/></g></g>'
                f'<path id="sm-mark-w" d="{line(SM_GHOST_LINE_W)}" fill="white" fill-opacity="{SM_GHOST_LINE_OPACITY}" visibility="hidden"/></g>')
    gl = "".join(f'<path id="sm-gl{i}" d="{line(SM_GEAR_W)}" visibility="hidden"/>' for i in range(1, 7))
    gn = "".join(f'<path id="sm-gn{i}" d="{readout.glyph(str(i), W * readout.BOTTOM_NARROW.get(str(i), 1), H, 3.2, 3.4)}" fill="none" '
                 f'stroke-width="3.2" stroke-linejoin="round" visibility="hidden"/>' for i in range(1, 7))
    sm_over = (NL + f'  <g id="sm-over"><g clip-path="url(#fb)"><g clip-path="url(#barclip)"><path id="sm-mark-b" d="{line(SM_MARK_W)}" fill="black" visibility="hidden"/></g></g>'
               f'<g clip-path="url(#barclip)">{gl}</g>{gn}</g>')
    # start-up: the outline sits in a reveal clip; a glowing scan line rides its edge
    # wake: the ignition-off outline waits behind, clipped to the part the scan has not reached
    s = s.replace('<g id="outline"', boot.off_gauge_svg() + NL + '  <g id="reveal" clip-path="url(#revealclip)"><g id="outline"', 1)
    s = s.replace(NL + '  <g id="redzone"', '</g>' + NL + '  <g id="redzone"', 1)
    s = s.replace("</svg>", NL + '  <path id="scan" d="M-3,-14 H3 V108 H-3 Z" fill="#ffffff" filter="url(#glow)" visibility="hidden"/>' + NL + "</svg>", 1)
    s = s.replace(NL + '  <g id="redzone"', blk + flash + sm_under + bar + sm_over + NL + '  <g id="redzone"', 1)
    # readout add-on (speed, gear, mode) on top of everything; its own module, switched on/off separately
    s = s.replace(NL + "</svg>", readout.readout_svg() + NL + "</svg>", 1)
    # start: boot layers from a black screen, on top
    s = s.replace(NL + "</svg>", NL + "  " + boot.boot_svg() + NL + "</svg>", 1)
    return s


def demo_html(phone=False):
    svg = live_svg()
    cfg = dict(pos=POS, blocks=[round(BLOCK_REF_REDLINE - r, 3) for _, r in BLOCKS], flashHz=FLASH_HZ,
               red=gen.RED_HI, ink=gen.INK, status=dict(on=[102.5, 114.0], off=[108.5, 67.0]),
               fa24=dict(warm=gen.FA24_REDLINE, cold=gen.FA24_COLD_CAP, oilC=gen.FA24_WARM_OIL_C))
    js = open("live.js", encoding="utf-8").read()
    ro_js = open("readout.js", encoding="utf-8").read()
    ro_cfg = json.dumps(readout.cfg())
    sm_js = open("shiftmark.js", encoding="utf-8").read()
    feed_js = open("phone_feed.js", encoding="utf-8").read() if phone else ""
    # the phone page takes its phone layout before the gauge is parsed, and keeps the gauge
    # hidden until the Welcome's first (black) frame is drawn. Before, the class was set at the end of
    # the 276 KB page, so the full-size gauge and the demo controls flashed while it loaded.
    early_css = " body.boot #g{visibility:hidden}\n" if phone else ""
    early_js = ("<script>if(new URLSearchParams(location.search).has('phone'))document.body.className='phone boot'</script>\n"
                if phone else "")
    su_js = boot.js_cfg() + open("startup.js", encoding="utf-8").read()
    gears = "".join(f'<option>{g}</option>' for g in readout.GEARS_AUDI)
    modes = '<option value="">(none)</option>' + "".join(f'<option>{m}</option>' for m in readout.MODES)
    page = f"""<!doctype html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Tach gauge live demo</title>
<style>
 body{{margin:0;background:#000;color:#ccd;font:14px system-ui,sans-serif}}
 #g svg{{width:100%;height:auto;display:block}}
 .ui{{display:flex;flex-wrap:wrap;gap:10px 18px;align-items:center;padding:10px 16px}}
 .ui label{{display:flex;gap:6px;align-items:center}}
 input[type=range]{{width:min(520px,80vw)}}
 button,select{{background:#222;color:#dde;border:1px solid #444;border-radius:6px;padding:6px 10px;font:inherit}}
 output{{font-variant-numeric:tabular-nums;min-width:4.5em;display:inline-block}}
 body.phone .ui{{display:none}}
 body.phone{{height:100vh;height:100dvh;display:flex;align-items:center;justify-content:center;overflow:hidden}}
 body.phone #g{{width:min(100vw,calc(100dvh*1200/630))}}
{early_css}</style></head><body>
{early_js}<div id="g">{svg}</div>
<div class="ui">
 <label>rpm <input id="rpm" type="range" min="0" max="8000" step="10" value="900"><output id="rpmo"></output></label>
 <button id="sweep">Sweep</button>
 <label>Car <select id="car"><option value="fa24">7.4k, oil-temp cap</option><option value="rs5">6.7k fixed</option><option value="custom">Custom</option></select></label>
 <label>Oil &deg;C <input id="oil" type="range" min="20" max="130" step="1" value="90"><output id="oilo"></output></label>
 <label>Custom redline <input id="rl" type="range" min="1000" max="8000" step="50" value="6700"><output id="rlo"></output></label>
 <label><input id="ign" type="checkbox" checked> Ignition on</label>
 <button id="st">Welcome</button> <button id="su">Wake</button>
</div>
<div class="ui">
 <label><input id="ro" type="checkbox" checked> Readout</label>
 <label>Style <select id="rostyle"><option value="audi">Speed on top</option><option value="big">Big gear</option></select></label>
 <label>Speed <input id="spd" type="range" min="0" max="260" step="1" value="0"><output id="spdo"></output></label>
 <label>Gear <select id="gear"><option value=""></option>{gears}</select></label>
 <label>Mode <select id="mode">{modes}</select></label>
</div>
<div class="ui">
 <label><input id="sm" type="checkbox" checked> Shift marks</label>
 <label><input id="clutch" type="checkbox"> Clutch in</label>
 <button id="up">Play upshift 2&rarr;3</button>
 <button id="dn">Play downshift 4&rarr;3 (blip)</button>
</div>
<div class="ui">
 <label>Autoplay</label>
 <button id="auto">Play</button>
 <button id="tlb" title="back 0.1 s">&minus;0.1 s</button><button id="tlf" title="forward 0.1 s">+0.1 s</button>
 <input id="tl" type="range" min="0" max="33.7" step="0.05" value="0" style="width:min(720px,92vw)">
 <output id="tlo" style="min-width:18em"></output>
</div>
<script>const CFG={json.dumps(cfg)};</script>
<script>{js}</script>
<script>const CFG_RO={ro_cfg};</script>
<script>{ro_js}</script>
<script>const CFG_SM={json.dumps(SM_CAR)};</script>
<script>{sm_js}</script>
<script>
(function () {{
  const $ = (id) => document.getElementById(id);
  const q = new URLSearchParams(location.search);
  [['spd','speed'],['gear','gear'],['mode','mode'],['rostyle','style']].forEach(([id,k]) => {{ if (q.has(k)) $(id).value = q.get(k); }});
  if (q.has('ro')) $('ro').checked = q.get('ro') !== '0';
  if (!q.has('mode')) $('mode').value = 'MANUAL';
  let scripted = false, cur = null, tlNow = 0;   // while the timeline writes the controls, their own listeners stay quiet
  function ro(gearOverride, now) {{
    $('spdo').textContent = $('spd').value;
    RO.show($('ro').checked);
    // while a timeline is shown (playing or paused) its clock and gear rule apply to every redraw
    if (now === undefined && cur) now = tlNow;
    const gsel = typeof gearOverride === 'string' ? gearOverride : (cur && $('clutch').checked ? '' : $('gear').value);
    RO.update({{style: $('rostyle').value, speed: +$('spd').value, gear: gsel, mode: $('mode').value, ign: $('ign').checked}});
    SM.update({{on: $('sm').checked && $('ign').checked, rpm: +$('rpm').value / 1000, clutch: $('clutch').checked, kmh: +$('spd').value, gear: gsel, now}});
  }}
  // Scripted drives: a timeline of segments
  //   ['drive', gear, kmh0, kmh1, seconds]   in gear, clutch out
  //   ['shift', from, to, seconds]            clutch in; gear blank (car rule: neutral while moving is blank)
  // Every frame is worked out from the timeline time alone: the last shift is replayed with its own
  // times, so a dropped frame, a scrub or a pause always shows the right mark, ghost and fade.
  const R = (g) => CFG_SM.rpmPerKmh[g];
  function sample(seg, u, kmhIn) {{
    if (seg[0] === 'drive') {{ const k = seg[2] + (seg[3] - seg[2]) * u; return {{ rpm: k * R(seg[1]), kmh: k, gear: String(seg[1]), clutch: false }}; }}
    const k = kmhIn, r0 = k * R(seg[1]), r1 = k * R(seg[2]);
    let r;
    if (r1 < r0) r = r1 + (r0 - r1) * Math.exp(-u * 6);                                   // upshift: free fall
    else {{ const v = Math.min(1, u / 0.45); r = r0 + (r1 - r0) * (v * (2 - v)) * (1 + 0.04 * Math.sin(Math.min(1, u / 0.6) * Math.PI)); }}  // blip
    return {{ rpm: r, kmh: k, gear: '', clutch: u < 0.999 }};
  }}
  function timeline(segs) {{
    const T0 = [], K0 = []; let acc = 0, k = 0;
    for (const sg of segs) {{ if (sg[0] === 'drive') k = sg[2]; T0.push(acc); K0.push(k); if (sg[0] === 'drive') k = sg[3]; acc += sg[sg.length - 1]; }}
    return {{ segs, T0, K0, total: acc }};
  }}
  const ord = (g) => g + ({{1: 'st', 2: 'nd', 3: 'rd'}}[g] || 'th');
  function label(TL, t) {{
    let i = 0; while (i < TL.segs.length - 1 && t >= TL.T0[i + 1]) i++;
    const sg = TL.segs[i];
    return sg[0] === 'shift' ? `${{sg[1]}}\u2192${{sg[2]}} shift at ${{Math.round(TL.K0[i])}} km/h` : `${{ord(sg[1])}} gear, ${{sg[2]}}\u2192${{sg[3]}} km/h`;
  }}
  function show(TL, t) {{
    const {{ segs, T0, K0 }} = TL; const ms = (s) => s * 1000;
    cur = TL; tlNow = ms(t);
    let idx = 0; while (idx < segs.length - 1 && t >= T0[idx + 1]) idx++;
    scripted = true;
    SM.reset();
    let k = idx; while (k >= 0 && segs[k][0] !== 'shift') k--;
    if (k >= 0) {{                                       // replay the last shift: press, then release if it ended
      const sg = segs[k], end = T0[k] + sg[3];
      $('spd').value = Math.round(K0[k]); $('rpm').value = Math.round(K0[k] * R(sg[1]));
      $('clutch').checked = false; ro(String(sg[1]), ms(T0[k]) - 1);
      $('clutch').checked = true; ro('', ms(T0[k]));
      if (t >= end) {{ $('rpm').value = Math.round(K0[k] * R(sg[2])); $('clutch').checked = false; ro(String(sg[2]), ms(end)); }}
    }}
    const sg = segs[idx], v = sample(sg, (t - T0[idx]) / sg[sg.length - 1], K0[idx]);
    $('gear').value = sg[0] === 'drive' ? v.gear : (v.clutch ? String(sg[1]) : String(sg[2]));
    $('clutch').checked = v.clutch; $('spd').value = Math.round(v.kmh); $('rpm').value = Math.round(v.rpm);
    $('rpm').dispatchEvent(new Event('input'));          // tach layers (live.js)
    ro(v.clutch ? '' : null, ms(t));
    scripted = false;
    $('tl').max = TL.total.toFixed(2); $('tl').value = t.toFixed(2);
    $('tlo').textContent = `${{t.toFixed(2)}} s \u00b7 ${{label(TL, t)}}`;
  }}
  let play = null;
  // headless screenshots run on virtual time, which drives timers but not animation frames
  const nextFrame = (fn) => ['at', 'startup', 'wake', 'start', 'welcome', 'mock'].some((k) => q.has(k)) ? setTimeout(() => fn(performance.now()), 16) : requestAnimationFrame(fn);
  const stopFrame = (h) => {{ clearTimeout(h); cancelAnimationFrame(h); }};
  function stop() {{ if (play) stopFrame(play); play = null; $('auto').textContent = 'Play'; }}
  function run(TL, loop, from) {{
    stop(); cur = TL; $('auto').textContent = 'Pause';
    const t0 = performance.now() - (from || 0) * 1000;
    const tick = (now) => {{
      let t = (now - t0) / 1000;
      if (t >= TL.total) {{ if (!loop) {{ show(TL, TL.total - 0.001); stop(); return; }} return run(TL, loop, 0); }}
      show(TL, t);
      play = nextFrame(tick);
    }};
    play = nextFrame(tick);
  }}
  $('up').addEventListener('click', () => run(timeline([['drive', 2, 62, 79, 1.0], ['shift', 2, 3, 0.6], ['drive', 3, 79, 100, 2.0]]), false));
  $('dn').addEventListener('click', () => run(timeline([['drive', 4, 72, 70, 0.8], ['shift', 4, 3, 0.5], ['drive', 3, 70, 66, 1.5]]), false));
  // Autoplay: a hand-written run, first gentle 2000-3300 rpm shifts like easy town driving,
  // then a harder run so the yellow and red lines show.
  const AUTO = timeline([
    ['drive', 1, 12, 22, 1.4], ['shift', 1, 2, 0.9], ['drive', 2, 22, 35, 1.4], ['shift', 2, 3, 0.8],
    ['drive', 3, 35, 46, 1.4], ['shift', 3, 4, 0.9], ['drive', 4, 46, 45, 1.2], ['shift', 4, 3, 0.8],
    ['drive', 3, 45, 39, 1.2], ['shift', 3, 2, 1.0], ['drive', 2, 39, 41, 1.0], ['shift', 2, 3, 0.8],
    ['drive', 3, 41, 48, 1.2], ['shift', 3, 4, 0.9],
    ['drive', 4, 48, 52, 1.0], ['shift', 4, 3, 0.7], ['drive', 3, 52, 40, 1.0], ['shift', 3, 2, 0.8],
    ['drive', 2, 40, 88, 2.4], ['shift', 2, 3, 0.5], ['drive', 3, 88, 124, 2.2], ['shift', 3, 4, 0.5],
    ['drive', 4, 124, 104, 2.4], ['shift', 4, 3, 0.6], ['drive', 3, 104, 78, 1.8], ['shift', 3, 2, 0.6],
    ['drive', 2, 78, 40, 2.0], ['shift', 2, 1, 0.7], ['drive', 1, 40, 12, 1.6],
  ]);
  // timeline slider: drag to any moment (pauses), Play continues from there; arrow keys step 0.05 s
  $('tl').addEventListener('input', () => {{ stop(); cur = AUTO; show(AUTO, +$('tl').value); }});
  $('auto').addEventListener('click', () => {{ if (play) stop(); else {{ const t = +$('tl').value; run(AUTO, true, t >= AUTO.total - 0.01 ? 0 : t); }} }});
  [-1, 1].forEach((s) => $(s < 0 ? 'tlb' : 'tlf').addEventListener('click', () => {{ stop(); show(AUTO, Math.max(0, Math.min(AUTO.total - 0.001, +$('tl').value + s * 0.1))); }}));
  // ?at=12.3 shows that moment of the autoplay, ?at=12.3&hold=0.4 plays from 12.3 for 0.4 s (screenshots)
  if (q.has('at')) {{ const at = +q.get('at'), hold = +(q.get('hold') || 0); if (hold) {{ run(AUTO, false, at); setTimeout(stop, hold * 1000); }} else show(AUTO, at); }}
  else {{ $('tl').max = AUTO.total.toFixed(2); $('tlo').textContent = `0.00 s \u00b7 ${{label(AUTO, 0)}}`; }}
{su_js}
{feed_js}
  if (q.has('clutch')) $('clutch').checked = q.get('clutch') === '1';
  if (q.has('mark')) {{ const c = $('clutch').checked, r = $('rpm').value; $('rpm').value = q.get('mark'); $('clutch').checked = true; ro(); $('rpm').value = r; $('clutch').checked = c; }}
  ['ro','rostyle','spd','gear','mode','ign','sm','clutch'].forEach((id) => {{ const manual = () => {{ if (scripted) return; if (['spd', 'gear', 'clutch'].includes(id)) {{ stop(); cur = null; }} ro(); }};
    $(id).addEventListener('input', manual); $(id).addEventListener('change', manual); }});
  ro();
}})();
</script>
</body></html>"""
    # on the phone the demo controls are hidden in the markup itself (they stay as the gauge's state)
    return page.replace('<div class="ui">', '<div class="ui" hidden>') if phone else page


if __name__ == "__main__":
    open("demo.html", "w", encoding="utf-8").write(demo_html())
    open("rs_gauge_live.svg", "w", encoding="utf-8").write(live_svg())
    open("tach_phone.html", "w", encoding="utf-8").write(demo_html(phone=True).replace("<title>Tach gauge live demo</title>", "<title>Tach</title>"))
    print("ok; block dx", round(BLOCK_DX, 2), "thresholds below redline:", [round(BLOCK_REF_REDLINE - r, 3) for _, r in BLOCKS])
