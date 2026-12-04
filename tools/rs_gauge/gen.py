"""Generate the RS tach outline SVG (pure white) from measured geometry.

Units: pixels of a rectified reference photo (levelled and de-compressed so the rail
diagonal sits at 53.2 deg). All numbers below were measured with the
edge fits on the reference photos; see comments for the source.
"""
import json, math, os, sys
import numpy as np

def P(x, y): return np.array([x, y], float)
def unit(a_deg): a = math.radians(a_deg); return P(math.cos(a), math.sin(a))  # screen coords, y down
def fmt(p): return f"{p[0]:.2f},{p[1]:.2f}"

def line_from_normal(ang_deg, c):
    a = math.radians(ang_deg); return P(math.sin(a), math.cos(a)), c
def isect(l1, l2):
    (n1, c1), (n2, c2) = l1, l2
    return np.linalg.solve(np.array([n1, n2]), np.array([c1, c2]))
def hline(y): return P(0, 1), y
def offset(l, d): return l[0], l[1] + d
def through(p, dirv):
    n = P(-dirv[1], dirv[0]); return n, n @ p

def arc_pts(c, r, a0, a1, step=1.5):
    n = max(2, int(abs(a1 - a0) * r / step))
    return [c + r * P(math.cos(a), math.sin(a)) for a in np.linspace(a0, a1, n)]

def fillet(l1, l2, r, s1, s2):
    """Circle tangent to lines l1,l2 (n.p=c) at signed sides s1,s2. Returns centre, t1, t2."""
    (n1, c1), (n2, c2) = l1, l2
    C = np.linalg.solve(np.array([n1, n2]), np.array([c1 + s1 * r, c2 + s2 * r]))
    return C, C - n1 * (s1 * r), C - n2 * (s2 * r)

def corner(l1, l2, r, s1, s2, p_from_dir=None):
    C, t1, t2 = fillet(l1, l2, r, s1, s2)
    a0 = math.atan2(*(t1 - C)[::-1]); a1 = math.atan2(*(t2 - C)[::-1])
    # shortest sweep
    d = (a1 - a0 + math.pi) % (2 * math.pi) - math.pi
    return arc_pts(C, r, a0, a0 + d)

def poly(pts):
    return "M" + " L".join(fmt(p) for p in pts) + " Z"
def polyline(pts):
    return "M" + " L".join(fmt(p) for p in pts)

# ---------------------------------------------------------------- measurements
# Frame: the ignition-off reference photo, fully corrected (lens bending k1, camera pitch/yaw/roll at f=1750).
# Direct = measured on that frame. Mapped = an earlier fit carried into it (rms 0.7 px).
G = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "geom.json")))
# Rail width 14.0 all round. Measured per column on the reference photo (half-brightness width, 20 columns:
# median 14.1, 13.5 .. 15.2); an earlier 15.13 was a median over 400 columns of a rail tilted 1.8 units in
# the photo, which smeared it wider. The OUTER edge stays where it was (centre lines, knee radius and end
# piece move by half the difference); the inner edge moves out by RAIL_TRIM and the rpm bar takes up that
# space. Gaps stay as they were (INSET fixed below).
RAIL_W_OLD = 14.9                             # direct 15.13, mapped 14.71
RAIL_W = 14.0
RAIL_TRIM = RAIL_W_OLD - RAIL_W               # 0.9
RAIL_Y = 115.03 - RAIL_TRIM / 2               # old centre 115.03 (direct: 107.46 .. 122.59, level); outer edge 107.58 kept
DIAG = line_from_normal(53.268, 404.76 - RAIL_TRIM / 2)   # old direct rail centre 404.76 (mapped 53.099; normal points inward)
KNEE_R = G["KNEE_R"] + RAIL_TRIM / 2          # outer knee radius KNEE_R + RAIL_W/2 kept
END_DIR = unit(G["END_ANG"])
_en = P(-END_DIR[1], END_DIR[0]); _en = _en if _en[0] > 0 else -_en   # end piece normal, pointing outward (right)
END_C = P(*G["END_C"]) - _en * (RAIL_TRIM / 2)                       # end piece outer edge kept
END_BOTTOM = G["END_BOTTOM"]
CAP_VERTEX_Y = G["V_OUT"][1]
CAP_ARM = G["CAP_ARM"]

THICK_W, THIN_W, LINE_GAP = 5.6, 3.7, 1.7      # blurred two-bar fit: gap 1.3 (horiz) .. 1.9 (end) .. 2.2 (diag)
L_DIAG = line_from_normal(52.483, 524.81)     # direct merged centre (mapped 52.421)
L_TOP = 228.49                        # direct 222.72 .. 234.25
L_BOT = G["L_BOT"]
L_KNEE_R = G["L_KNEE_R"]
L_END = line_from_normal(*G["L_END"])
L_BR_R = 11.0
L_TR_R = 9.0

DOT_TOP, DOT_GAP = 154.8, 2.9
DOT_LEFT = line_from_normal(*G["DOT_LEFT_mapped"])
DOT_KNEE_R = G["DOT_KNEE_R"]
DOT_A1 = P(6.30, 0.0); DOT_A2 = P(-2.76, 3.08)   # FFT lattice of an earlier fit through the local map (J at 700,180)

GAP_W_HALF, GAP_W_INT = 1.6, 4.0          # majors wider; photo FWHM 3.5-4
TAB_W, TAB_UP = 6.8, 6.1

# scale digit boxes, direct (threshold 110 components) -> x0,y0,w,h
DIGITS = {1: (140, 340, 25, 47), 2: (210, 216, 57, 47), 3: (311, 97, 58, 47), 4: (462, 34, 58, 47),
          5: (626, 33, 56, 48), 6: (787, 33, 57, 47), 7: (941, 31, 56, 48), 8: (1092, 29, 60, 48)}
BLOOM = 0.7

# ---------------------------------------------------------------- rail centre path
nD, cD = DIAG
uD = P(nD[1], -nD[0])
if uD[1] > 0: uD = -uD                 # up-right
H_RAIL = hline(RAIL_Y)
KC, KT1, KT2 = fillet(H_RAIL, DIAG, KNEE_R, 1, 1)   # KT1 on horizontal, KT2 on diagonal
ka1 = math.atan2(KT1[1] - KC[1], KT1[0] - KC[0]); ka2 = math.atan2(KT2[1] - KC[1], KT2[0] - KC[0])
DIAG_LEN = 470.0
def rail_point(s):
    """Centre point, unit tangent (towards higher rpm) and inward normal at arc length s."""
    if s < DIAG_LEN:
        p = KT2 + uD * (s - DIAG_LEN); return p, uD, nD
    s2 = s - DIAG_LEN; arcl = KNEE_R * (ka1 - ka2)
    if s2 < arcl:
        a = ka2 + s2 / KNEE_R; p = KC + KNEE_R * P(math.cos(a), math.sin(a))
        t = P(-math.sin(a), math.cos(a)); n = (KC - p) / KNEE_R
        return p, t, n
    return P(KT1[0] + s2 - arcl, RAIL_Y), P(1, 0), P(0, 1)

_SS = np.arange(0, 1500, 0.25)
def _s_of(p):
    q = np.array([rail_point(v)[0] for v in _SS]); return float(_SS[np.argmin(((q - p) ** 2).sum(1))])
TICKS = {float(k): _s_of(P(*v["p"])) for k, v in G["TICKS"].items()}
# every tick gap is parallel to the 8000 rpm end. Measured gap_ang (geom.json) drifts
# 50-52 deg on the diagonal and 56.5-59.2 on the horizontal; the diagonal band is too short and blurred
# in the photos to resolve it, and the horizontal drift is leftover projection error.
GAP_ANG = {float(k): G["END_ANG"] for k in G["TICKS"]}
def gap_dir_v(v):
    return unit(GAP_ANG[v])
def gap_dir(s):
    """Direction of a tick gap across the rail, pointing from outer to inner edge."""
    _, t, n = rail_point(s)
    tang = math.degrees(math.atan2(-t[1], t[0]))          # 53 on diagonal .. 0 on horizontal
    slant = 47 + (57 - 47) * (1 - tang / 53.166)          # gap angle below horizontal
    return unit(slant)

# ---------------------------------------------------------------- rail band polygon
half = RAIL_W / 2
outer_diag = offset(DIAG, -half); inner_diag = offset(DIAG, half)
outer_h = hline(RAIL_Y - half); inner_h = hline(RAIL_Y + half)
end_c = through(END_C, END_DIR)        # normal of this points to one side; find outer side
n_end = end_c[0]
if n_end[0] < 0: end_c = (-end_c[0], -end_c[1]); n_end = end_c[0]
end_outer = offset(end_c, half); end_inner = offset(end_c, -half)   # +normal ~ right/up = outer

arm_dir = unit(CAP_ARM)                                  # lower arm, down-right
# outer vertex on outer diag edge at CAP_VERTEX_Y
vx = (outer_diag[1] - outer_diag[0][1] * CAP_VERTEX_Y) / outer_diag[0][0]
V_OUT = P(vx, CAP_VERTEX_Y)
arm_outer = through(V_OUT, arm_dir)
if arm_outer[0][1] < 0: arm_outer = (-arm_outer[0], -arm_outer[1])
arm_inner = offset(arm_outer, -RAIL_W)    # inner edge lies above-right of the outer edge
V_IN = isect(inner_diag, arm_inner)
# Lower contour: ONE base path (thin-line centre) and exact offsets of it.
# Every line has its normal pointing outward (away from the dot field); offset d>0 moves outward.
# Convex corners (circle inside) get radius R+d, the concave knee gets R-d.
D_THICK = THIN_W / 2 + LINE_GAP + THICK_W / 2          # thin centre -> thick centre
D_RAILIN = THIN_W / 2 + LINE_GAP                       # thin centre -> rail inner edge (cap) / thick inner edge
D_DOTS = -(THIN_W / 2 + DOT_GAP)                       # thin centre -> dot field edge
D_OUT = THIN_W / 2 + LINE_GAP + THICK_W                # thin centre -> thick outer edge
B_ARM = offset(arm_inner, -D_RAILIN)                   # n points left-down = outward
B_BOT = hline(L_BOT - 3.35)
B_DIAG = offset(L_DIAG, -3.35)
B_TOP = hline(L_TOP - 3.35)
B_END = offset(L_END, -D_OUT)                          # L_END is the thick outer edge of the right '/'
R_AB, R_BC, R_CD, R_DE = 2.5, L_BR_R + 3.35, L_KNEE_R + 3.35, 9.0
Y_CUT = 151.1                                          # horizontal cut of the line tops (photo cols 1150-1160)
def contour(d, segs=("arm", "bot", "diag", "top", "end")):
    L = dict(arm=offset(B_ARM, d), bot=offset(B_BOT, d), diag=offset(B_DIAG, d), top=offset(B_TOP, d), end=offset(B_END, d))
    C = {("arm", "bot"): (R_AB + d, -1), ("bot", "diag"): (R_BC + d, -1), ("diag", "top"): (R_CD - d, 1), ("top", "end"): (R_DE + d, -1)}
    pts = []
    for k in range(len(segs) - 1):
        r, sg = C[(segs[k], segs[k + 1])]
        pts += corner(L[segs[k]], L[segs[k + 1]], max(r, 0.3), sg, sg)
    return pts, L
thick_bot_outer = L_BOT - 3.35 + D_OUT; thick_bot_top = L_BOT - 3.35 + D_RAILIN
END_BOTTOM = 148.6                                     # direct, photo cols 1160-1164

pts = []
# outer edge: start at bottom of lower arm (outer), go up to vertex, up the diagonal ...
BOT_X = G['BOT_X']
pts.append(P(BOT_X, thick_bot_top)); pts.append(P(BOT_X, thick_bot_outer))
pts += corner(hline(thick_bot_outer), arm_outer, 9.0, -1, -1)
pts += corner(arm_outer, outer_diag, 3.0, -1, 1)         # rounded outer vertex
oKC, oT1, oT2 = fillet(outer_h, outer_diag, KNEE_R + half, 1, 1)
a_s = math.atan2(oT2[1] - oKC[1], oT2[0] - oKC[0]); a_e = math.atan2(oT1[1] - oKC[1], oT1[0] - oKC[0])
pts += arc_pts(oKC, KNEE_R + half, a_s, a_e)
pts += corner(outer_h, end_outer, 9.0, 1, -1)
# tip chamfer = the lower line's outer edge (L_END) carried up through the end piece
pts += [isect(end_outer, L_END), isect(L_END, hline(END_BOTTOM))]
pts.append(isect(end_inner, hline(END_BOTTOM)))
pts.append(isect(end_inner, inner_h))
iKC, iT1, iT2 = fillet(inner_h, inner_diag, KNEE_R - half, 1, 1)
a_s = math.atan2(iT1[1] - iKC[1], iT1[0] - iKC[0]); a_e = math.atan2(iT2[1] - iKC[1], iT2[0] - iKC[0])
pts += arc_pts(iKC, KNEE_R - half, a_s, a_e)
pts.append(V_IN)
pts += contour(D_RAILIN, ('arm', 'bot'))[0]
RAIL_D = poly(pts)

# ---------------------------------------------------------------- tick gaps and tabs
gaps, tabs = [], []
for v, s in TICKS.items():
    p, t, n = rail_point(s)
    g = gap_dir_v(v)
    w = GAP_W_INT if float(v).is_integer() else GAP_W_HALF
    # gap: parallelogram centred on p, spanning the band along g, width w along the tangent
    k = (half + 3) / abs(g @ n)       # reach beyond both edges
    a, b = p - g * k, p + g * k
    tw = t * (w / 2)
    gaps.append(poly([a - tw, a + tw, b + tw, b - tw]))
    if float(v).is_integer():
        # tab: sits on the low-rpm side of the gap, protrudes TAB_UP beyond the outer edge
        e0 = p - t * (w / 2); e1 = e0 - t * TAB_W
        ko = (half + TAB_UP) / abs(g @ n); ki = (half - 0.5) / abs(g @ n)
        tabs.append(poly([e1 - g * ko, e0 - g * ko, e0 + g * ki, e1 + g * ki]))

# ---------------------------------------------------------------- lower double line
def halfplane_clip(poly_pts, n, c):
    """keep the part of a polygon where n.p >= c (Sutherland-Hodgman, one edge)"""
    out = []
    for i in range(len(poly_pts)):
        a, b = poly_pts[i], poly_pts[(i + 1) % len(poly_pts)]
        da, db = n @ a - c, n @ b - c
        if da >= 0: out.append(a)
        if da * db < 0: out.append(a + (b - a) * (da / (da - db)))
    return out
# thin-line clip: below the right-end cut AND inside the rail diagonal's inner edge (+1 px gap),
# so the thin line's top end in the cap is cut parallel to the rail edge
_Q = isect(L_END, hline(Y_CUT)); _CH = 2.0                 # small chamfer on the thick line's top outer corner
_qa = _Q + P(-_CH, 0); _qb = isect(L_END, hline(Y_CUT + _CH * 0.9)); _nq = P(_qb[1] - _qa[1], _qa[0] - _qb[0])
if _nq @ (_Q + P(-6, 6) - _qa) < 0: _nq = -_nq
CUT_CLIP = poly(halfplane_clip([P(0, Y_CUT), P(1400, Y_CUT), P(1400, 700), P(0, 700)], _nq, _nq @ _qa))
THIN_CLIP = poly(halfplane_clip([P(0, Y_CUT), P(1400, Y_CUT), P(1400, 700), P(0, 700)], inner_diag[0], inner_diag[1] + 1.0))
def line_paths():
    out = {}
    # thin: from the cap vertex down the arm, along the bottom, up the diagonal, along the top, up the '/'
    pts, L = contour(0.0)
    top_thin = isect(offset(inner_diag, -8.0), L["arm"])         # run past the vertex; clipped parallel to the diagonal
    end_ext = isect(L["end"], hline(Y_CUT - 6))                   # run past the cut; clipped flat
    out["thin"] = (polyline([top_thin] + pts + [end_ext]), THIN_W)
    pts, L = contour(D_THICK, ("bot", "diag", "top", "end"))
    out["thick"] = (polyline([P(BOT_X - 10, L["bot"][1])] + pts + [isect(L["end"], hline(Y_CUT - 6))]), THICK_W)
    return out
LINES = line_paths()

# ---------------------------------------------------------------- dot field
DOT_BL_R = 6.0                         # dot field bottom-left corner (photo: dots stop short of the thin corner)
def dot_field():
    pts, L = contour(D_DOTS, ("bot", "diag", "top", "end"))
    top = hline(DOT_TOP)
    dKC, dT1, dT2 = fillet(top, DOT_LEFT, DOT_KNEE_R, 1, 1)
    a_s = math.atan2(dT1[1] - dKC[1], dT1[0] - dKC[0]); a_e = math.atan2(dT2[1] - dKC[1], dT2[0] - dKC[0])
    out = [isect(L["end"], top)]
    out += list(reversed(arc_pts(dKC, DOT_KNEE_R, a_e, a_s)))
    out += corner(DOT_LEFT, L["bot"], DOT_BL_R, 1, -1)
    out += pts
    return poly(out)
DOTS_D = dot_field()

# ---------------------------------------------------------------- scale digits
S = 7.8       # stroke (photo: vertical 8.4 stretched, horizontal 7.3)
MIDS = {2: .53, 3: .475, 5: .447, 6: .452, 8: .475}
def digit_path(d, W, H):
    h = S / 2; L, R, T, B = h, W - h, h, H - h; r = 8.0
    M = lambda f: (H * MIDS.get(d, .5) if f in (.47, .48, .52) else T + (B - T) * f)
    hook = 0.17 * H
    paths = {
        1: f"M{L},{M(.34)} L{R},{T} L{R},{B}",
        2: f"M{L},{T+hook} L{L},{T+r} Q{L},{T} {L+r},{T} L{R-r},{T} Q{R},{T} {R},{T+r} L{R},{M(.52)-r} Q{R},{M(.52)} {R-r},{M(.52)} "
           f"L{L+r},{M(.52)} Q{L},{M(.52)} {L},{M(.52)+r} L{L},{B} L{W},{B}",
        3: f"M{L},{T+hook} L{L},{T+r} Q{L},{T} {L+r},{T} L{R-r},{T} Q{R},{T} {R},{T+r} L{R},{B-r} Q{R},{B} {R-r},{B} L{L+r},{B} Q{L},{B} {L},{B-r} L{L},{B-hook} "
           f"M{R},{M(.48)} L{W*.30},{M(.48)}",
        4: f"M{W},{M(.84)} L{h},{M(.84)} L{W*.80},{T} L{W*.80},{H+1.0}",
        5: f"M{W},{T} L{L},{T} L{L},{M(.47)} L{R-r},{M(.47)} Q{R},{M(.47)} {R},{M(.47)+r} L{R},{B-r} Q{R},{B} {R-r},{B} L{L+r},{B} Q{L},{B} {L},{B-r} L{L},{B-hook}",
        6: f"M{R},{T+hook} L{R},{T+r} Q{R},{T} {R-r},{T} L{L+r},{T} Q{L},{T} {L},{T+r} L{L},{B-r} Q{L},{B} {L+r},{B} L{R-r},{B} Q{R},{B} {R},{B-r} "
           f"L{R},{M(.47)+r} Q{R},{M(.47)} {R-r},{M(.47)} L{L},{M(.47)}",
        7: f"M{L},{T} L{R},{T} L{W*.24},{B+h}",
        8: f"M{L+r+1.5},{T} L{R-r-1.5},{T} Q{R-1.5},{T} {R-1.5},{T+r} L{R-1.5},{M(.47)-r} Q{R-1.5},{M(.47)} {R-r-1.5},{M(.47)} L{L+r+1.5},{M(.47)} Q{L+1.5},{M(.47)} {L+1.5},{M(.47)-r} L{L+1.5},{T+r} Q{L+1.5},{T} {L+r+1.5},{T} Z "
           f"M{L+r},{M(.47)} L{R-r},{M(.47)} Q{R},{M(.47)} {R},{M(.47)+r} L{R},{B-r} Q{R},{B} {R-r},{B} L{L+r},{B} Q{L},{B} {L},{B-r} L{L},{M(.47)+r} Q{L},{M(.47)} {L+r},{M(.47)} Z",
    }
    return paths[d]

def digits_svg():
    out = []
    for d, (x, y, w, h) in DIGITS.items():
        X, Y, W, H = x + BLOOM, y + BLOOM, w - 2 * BLOOM, h - 2 * BLOOM
        out.append(f'<path transform="translate({X:.1f},{Y:.1f})" d="{digit_path(d, W, H)}"/>')
    return "\n    ".join(out)

LBL_X, LBL_Y, LBL_LEN = 877.0, 209.5, 210.0       # photo: 877..1087, cap top 188

# ---------------------------------------------------------------- colours (state tokens)
# off: ignition off, outline a faint blue (the ignition-off photo: digits ~#bfd2e0, rail bluish grey); on: pure white.
# red: the running photo is clipped to orange, so these are display-plausible values; tune on the real screen.
INK = {"off": "#c3d4e6", "on": "#ffffff"}
RED_HI = "#ff2a1c"                                # border more saturated
RED_FILL_OPACITY = 0.60                           # one red, fill at 60% opacity

# ---------------------------------------------------------------- red zone
# The running photo (normal run): the zone starts at 6.7k. Inside it the rail turns light red with NO tick gaps
# (tabs stay), and a deep-red blade fills the channel between the rail and the dots, down to the
# line-top cut (148.6 on the horizontal), with a light-red rim on its front and bottom edges.
# The zone can start anywhere 1k..8k: its front edge passes through the rail centre at the redline rpm,
# slanted like the tick gaps there (fixed 58.4 deg on the horizontal = the end piece, so front and tail
# are parallel). The front edge is one transform: translate(px,py) rotate(phi), see redline_pose().
RIM_W = 4.0                                       # thicker border
BLADE_BOT = END_BOTTOM
CH_OFF = DOT_TOP - BLADE_BOT                      # channel bottom sits this far outside the dot field edge
_KS = sorted(TICKS) + [8.0]
_SS = [TICKS[k] for k in sorted(TICKS)]; _SS.append(_SS[-1] + (_SS[-1] - _SS[-2]))
BLADE_ANG = G["END_ANG"]
_AK = [k for k in sorted(GAP_ANG) if k <= 3.5] + [4.0, 8.0]
_AV = [GAP_ANG[k] for k in sorted(GAP_ANG) if k <= 3.5] + [BLADE_ANG, BLADE_ANG]
def redline_pose(r):
    """(px, py, phi_deg): front edge through the rail centre at r (x1000 rpm), local +y along the edge"""
    s = float(np.interp(r, _KS, _SS)); p = rail_point(s)[0]
    return float(p[0]), float(p[1]), float(np.interp(r, _AK, _AV)) - 90.0
def rpm_x(r): return redline_pose(r)[0]

# channel (blade) region: rail inner edge on the outside, dot field edge pushed out by CH_OFF on the inside
_top_b = hline(BLADE_BOT); _diag_b = offset(DOT_LEFT, -CH_OFF)
_cKC, _cT1, _cT2 = fillet(_top_b, _diag_b, DOT_KNEE_R + CH_OFF, 1, 1)
_Y_LOW = V_IN[1]
def _arc(C, r, p_from, p_to):
    a0 = math.atan2(p_from[1] - C[1], p_from[0] - C[0]); a1 = math.atan2(p_to[1] - C[1], p_to[0] - C[0])
    d = (a1 - a0 + math.pi) % (2 * math.pi) - math.pi; return arc_pts(C, r, a0, a0 + d, step=0.8)
# the bar starts parallel to the 0 corner (the cap arm, 57.8 deg ~ the 8000 end)
_inner_low = V_IN; _chan_low = isect(_diag_b, arm_inner)
_bottom_contour = [_chan_low] + _arc(_cKC, DOT_KNEE_R + CH_OFF, _cT2, _cT1) + [isect(end_inner, _top_b)]
BLADE_D = poly([isect(end_inner, inner_h)] + _arc(iKC, KNEE_R - half, iT1, iT2) + [_inner_low] + _bottom_contour)
RIM_BOT_D = polyline(_bottom_contour)            # stroked 2*RIM_W, clipped to the blade -> RIM_W inside
ZONE_CLIP = poly([P(0, -3000), P(3000, -3000), P(3000, 3000), P(0, 3000)])   # local: high-rpm side is +x
RIM_FRONT_LOCAL = poly([P(0, -200), P(RIM_W, -200), P(RIM_W, 200), P(0, 200)])

def red_digits(redline):
    """a digit is red only when the redline is below it (6.7 -> 7, 8; 5.0 -> 6, 7, 8)"""
    return set() if redline is None else {d for d in DIGITS if redline < d}

# FA24 (BRZ/GR86) redline rule: 7500 when warm, never above 4000 while oil < 80 C.
FA24_REDLINE, FA24_COLD_CAP, FA24_WARM_OIL_C = 7.5, 4.0, 80.0
def fa24_redline(oil_c):
    return FA24_REDLINE if (oil_c is not None and oil_c >= FA24_WARM_OIL_C) else FA24_COLD_CAP

def digits_svg(redline=None):
    out = []; reds = red_digits(redline)
    for d, (x, y, w, h) in DIGITS.items():
        X, Y, W, H = x + BLOOM, y + BLOOM, w - 2 * BLOOM, h - 2 * BLOOM
        col = f' stroke="{RED_HI}"' if d in reds else ""
        out.append(f'<path id="d{d}" transform="translate({X:.1f},{Y:.1f})"{col} d="{digit_path(d, W, H)}"/>')
    return "\n    ".join(out)

# ---------------------------------------------------------------- assemble
def svg(view=(50, 15, 1200, 630), photo=None, state="on", redline=6.7, ink=None):
    """state 'off': faint blue, no red zone, OFF label.  state 'on': white, red zone from `redline` (x1000 rpm)."""
    x, y, w, h = view
    ink = ink or INK[state]
    if state == "off": redline = None
    a1, a2 = DOT_A1, DOT_A2
    gaps_d = " ".join(gaps); tabs_d = " ".join(tabs)
    cells = []
    for j in range(16):
        cx = (a2[0] * j) % a1[0]
        for dx in (-a1[0], 0.0, a1[0]):
            cells.append(f'<ellipse cx="{cx + dx:.3f}" cy="{a2[1] * j + 1.5:.3f}" rx="1.45" ry="1.1"/>')
    dot_cells = '<g fill="currentColor" fill-opacity="0.4">' + "".join(cells) + "</g>"
    bg = f'<image href="{photo}" x="0" y="0" width="1300" height="660" opacity="1"/>' if photo else ""
    zt = "translate(0,0)"
    if redline is not None:
        px, py, phi = redline_pose(redline); zt = f"translate({px:.2f},{py:.2f}) rotate({phi:.2f})"
    zone = "" if redline is None else (
        f'\n  <g id="redzone" clip-path="url(#zoneclip)" data-redline="{redline}">'
        f'\n    <path id="blade" d="{BLADE_D}" fill="{RED_HI}" fill-opacity="{RED_FILL_OPACITY}"/>'
        f'\n    <g clip-path="url(#bladeclip)"><path id="blade-rim" d="{RIM_BOT_D}" fill="none" stroke="{RED_HI}" stroke-width="{2 * RIM_W}"/>'
        f'<path id="blade-rim-front" transform="{zt}" d="{RIM_FRONT_LOCAL}" fill="{RED_HI}"/></g>'
        f'\n    <path id="rail-red" d="{RAIL_D}" fill="{RED_HI}"/><path id="tabs-red" d="{tabs_d}" fill="{RED_HI}"/>'
        f'\n  </g>')
    status = "OFF" if state == "off" else "READY"
    stx, stw = (108.5, 67.0) if state == "off" else (102.5, 114.0)
    return (
f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="{x} {y} {w} {h}" width="{w}" height="{h}" data-state="{state}">
  <defs>
    <pattern id="dots" color="{ink}" y="6.66" width="{a1[0]:.3f}" height="{16*a2[1]:.3f}" patternUnits="userSpaceOnUse">
      {dot_cells}
    </pattern>
    <clipPath id="cutthin"><path d="{THIN_CLIP}"/></clipPath>
    <clipPath id="cut"><path d="{CUT_CLIP}"/></clipPath>
    <clipPath id="zoneclip"><path id="zoneclip-path" transform="{zt}" d="{ZONE_CLIP}"/></clipPath>
    <clipPath id="bladeclip"><path d="{BLADE_D}"/></clipPath>
    <mask id="railmask" maskUnits="userSpaceOnUse" x="0" y="0" width="1400" height="700">
      <rect x="0" y="0" width="1400" height="700" fill="#fff"/>
      <path d="{gaps_d}" fill="#000"/>
    </mask>
  </defs>
  {bg}
  <g id="outline" fill="currentColor" color="{ink}">
    <path id="dotfield" d="{DOTS_D}" fill="url(#dots)"/>
    <g mask="url(#railmask)"><path id="rail" d="{RAIL_D}"/><path id="tabs" d="{tabs_d}"/></g>
    <path id="thin" clip-path="url(#cutthin)" d="{LINES['thin'][0]}" fill="none" stroke="currentColor" stroke-width="{THIN_W}" stroke-linejoin="round"/><g clip-path="url(#cut)">
    <path id="thick" d="{LINES['thick'][0]}" fill="none" stroke="currentColor" stroke-width="{THICK_W}" stroke-linejoin="round"/></g>
    <path id="label" d="{LABEL_D}"/>
    <g id="status"><path id="st-on" d="{STATUS_D['on']}"{'' if state == 'on' else ' visibility="hidden"'}/><path id="st-off" d="{STATUS_D['off']}"{'' if state == 'off' else ' visibility="hidden"'}/></g>
    <g id="scale" fill="none" stroke="currentColor" stroke-width="{S}" stroke-linejoin="round" stroke-linecap="butt">
    {digits_svg(redline)}
    </g>
  </g>{zone}
</svg>''')

# ---------------------------------------------------------------- uniform bar, inset flash, dots behind
# Idle photo: a dark gap separates the rpm bar from the rail; the bar should be one
# thickness everywhere; the flash fills the whole inside of the outline with the same gap all round.
# Photo fit (blurred bars, diagonal near 1k): gap = 0.175 rail widths, bar = 2.05 rail widths.
# Everything below is an exact offset of the outline's inner edges, so all edges stay parallel.
INSET = round(0.175 * RAIL_W_OLD, 2)              # 2.61: gap between the outline and anything inside it (kept when the rail narrowed)
# Red zone close-up: the red blade's bottom is level with the 8000 end piece's bottom
# and its right edge runs straight down the end piece, so the bar ends at END_BOTTOM on the horizontal.
# Kept uniform on the diagonal too (the idle photo suggests ~30.5 there; one thickness by choice).
BAR_W = round(END_BOTTOM - (RAIL_Y + RAIL_W / 2) - INSET, 2)   # 23.51
DOT_ROW = 3.08                                    # dot lattice row pitch (DOT_A2 y)
# A visible gap between the bar and the dots like the bar-to-rail gap; the bar keeps its
# thickness and the dots give way by about one row (clipped half-dots had made the gap look ~1.5).
DOT_INSET = INSET + BAR_W + INSET + DOT_ROW       # dot field edge, from the rail inner edge
RI = KNEE_R - half                                # rail inner knee radius
Y_RAIL_IN = RAIL_Y + half
_ka_s = math.atan2(iT1[1] - iKC[1], iT1[0] - iKC[0]); _ka_e = math.atan2(iT2[1] - iKC[1], iT2[0] - iKC[0])
_END_OFF = offset(end_inner, -INSET)              # 8000 end piece, inset
_LF = contour(-(THIN_W / 2 + INSET))              # lower line (thin inner edge), inset
_LF_PTS, _LF_L = _LF
Y_LEDGE = max(Y_CUT - INSET, END_BOTTOM)          # the end piece/thin line gap (148.6..151.1) closes here
def _xat(l, y): return (l[1] - l[0][1] * y) / l[0][0]
def _right(y): return P(_xat(_LF_L["end"] if y > Y_LEDGE else _END_OFF, y), y)
def _right_chain(y_bot, y_top):
    """points up the inset right end from y_bot to y_top (ledge where the end piece meets the thin line)"""
    out = [_right(y_bot)]
    if y_top < Y_LEDGE < y_bot:
        out += [P(_xat(_LF_L["end"], Y_LEDGE), Y_LEDGE), P(_xat(_END_OFF, Y_LEDGE), Y_LEDGE)]
    return out + [_right(y_top)]
def _left(d, arm=None):
    """where the rail-inner offset d meets the 0 corner (arm, or the bottom line below it)"""
    arm = arm or _LF_L["arm"]
    dl = offset(inner_diag, d); p = isect(dl, arm)
    return (p, "arm") if p[1] <= _LF_L["bot"][1] else (isect(dl, _LF_L["bot"]), "bot")
def band(d0, d1, arm=None):
    """region between rail-inner offsets d0 < d1, cut by the inset outline at both ends"""
    yt, yb = Y_RAIL_IN + d0, Y_RAIL_IN + d1
    top = [_right(yt)] + arc_pts(iKC, RI - d0, _ka_s, _ka_e, step=0.8)
    (pl0, s0), (pl1, s1) = _left(d0, arm), _left(d1, arm)
    left = [pl0] + ([isect(_LF_L["arm"], _LF_L["bot"])] if (s0, s1) == ("arm", "bot") else []) + [pl1]
    bot = arc_pts(iKC, RI - d1, _ka_e, _ka_s, step=0.8)
    return top + left + bot + _right_chain(yb, yt)[:-1]
# Marked-up photo: along the arm the bar runs right up to the thin line, no gap
ARM_THIN = contour(-THIN_W / 2 + 0.5)[1]["arm"]   # thin line inner edge on the arm (0.5 overlap: no seam)
BAR_PTS = band(INSET, INSET + BAR_W, ARM_THIN)
BAR_D = poly(BAR_PTS)
# red blade (close-up photo): no gap to the rail or the end piece, they read as one frame with the rim
_bl = [isect(end_inner, hline(Y_RAIL_IN))] + arc_pts(iKC, RI, _ka_s, _ka_e, step=0.8)
_bl += [_left(0.0, ARM_THIN)[0], _left(INSET + BAR_W, ARM_THIN)[0]] + arc_pts(iKC, RI - INSET - BAR_W, _ka_e, _ka_s, step=0.8)
_bl += [isect(end_inner, hline(Y_RAIL_IN + INSET + BAR_W))]
BLADE_D = poly(_bl)
BLADE_BOT = Y_RAIL_IN + INSET + BAR_W             # 155.6 on the horizontal
_lb = _left(INSET + BAR_W, ARM_THIN)[0]
_rb = [_right(BLADE_BOT) + P(20, 0)] + arc_pts(iKC, RI - INSET - BAR_W, _ka_s, _ka_e, step=0.8) + [_lb, _lb - uD * 20]
RIM_BOT_D = polyline(_rb)                         # bar bottom edge, stroked 2*RIM_W and clipped to the blade
# flash: whole inside of the outline, inset by INSET
_fp = [_right(Y_RAIL_IN + INSET)] + arc_pts(iKC, RI - INSET, _ka_s, _ka_e, step=0.8)
_fp += [isect(offset(inner_diag, INSET), _LF_L["arm"])] + _LF_PTS
_fp += [isect(_LF_L["end"], hline(Y_LEDGE + 30))][:0]   # (corner pts already end on the 'end' line)
_fp += _right_chain(Y_LEDGE + 1e-6, Y_RAIL_IN + INSET)[1:-1]
FLASH_D = poly(_fp)
# dots: their rail-side edge is the bar's offset by INSET (concentric knee), the rest unchanged
DOT_TOP = Y_RAIL_IN + DOT_INSET
DOT_LEFT = offset(inner_diag, DOT_INSET)
DOT_KNEE_R = RI - DOT_INSET
DOTS_D = dot_field()
# The thin line's top end (cut parallel to the rail) sits the same gap from the rail as the bar
THIN_CLIP = poly(halfplane_clip([P(0, Y_CUT), P(1400, Y_CUT), P(1400, 700), P(0, 700)], inner_diag[0], inner_diag[1] + INSET))

# ---------------------------------------------------------------- lettering as outlines (Barlow, SIL OFL 1.1)
# Only fonts that can be open-sourced. Bahnschrift (Microsoft) may not be redistributed or
# converted, so the labels are Barlow outlines (the project's OFL font in tools/fonts/barlow, licence beside
# it). Barlow's proportions are close to Bahnschrift's (cap 0.700 vs 0.710 em, x-height 0.511 vs 0.507), so
# the photo-fitted sizes carry over: cap height is matched and the run is stretched to the fitted length,
# like the old textLength. Outlines also render the same on a phone, a browser without the font, or a TFT.
import os
FONT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "fonts", "barlow")
CAP_MATCH = (1454 / 2048) / 0.700                 # Bahnschrift cap height / Barlow cap height (per em)
_FONTS = {}
def text_path(text, weight, x, baseline, size, length):
    from fontTools.ttLib import TTFont
    from fontTools.pens.svgPathPen import SVGPathPen
    from fontTools.pens.transformPen import TransformPen
    f = _FONTS.get(weight) or _FONTS.setdefault(weight, TTFont(os.path.join(FONT_DIR, f"Barlow-{weight}.ttf")))
    gs = f.getGlyphSet(); cmap = f.getBestCmap(); upm = f["head"].unitsPerEm
    names = [cmap[ord(c)] for c in text]
    adv = sum(f["hmtx"][n][0] for n in names)
    sy = size * CAP_MATCH / upm; sx = length / adv
    pen = SVGPathPen(gs, ntos=lambda v: f"{v:.2f}"); cx = 0.0
    for n in names:
        gs[n].draw(TransformPen(pen, (sx, 0, 0, -sy, x + cx * sx, baseline))); cx += f["hmtx"][n][0]
    return pen.getCommands()
LABEL_D = text_path("1 / min x 1000", "SemiBold", LBL_X, LBL_Y, 29.5, LBL_LEN)
STATUS_D = {"on": text_path("READY", "Bold", 102.5, 629.5, 30, 114.0),
            "off": text_path("OFF", "Bold", 108.5, 629.5, 30, 67.0)}

if __name__ == "__main__":
    open("outline.svg", "w").write(svg())
    print("ok", len(gaps), "gaps", len(tabs), "tabs")
