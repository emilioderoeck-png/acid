"""Visor Display: an original face in which every counter is a visor slit.

Rules of the alphabet
  * very wide, very heavy; contrast reversed (the mass is horizontal, openings are thin level slits)
  * one corner system: top-left and bottom-right swell into a big soft curve, top-right and bottom-left
    are razor sharp (bowls on the right of B D P R round their own side)
  * a slit's closed end follows the same law (soft on its upper left / lower right)
  * terminals may run out into a blade with a hollow curve, the gesture of the chrome streaks

usage: typeface.py        -> Assets/VisorDisplay.ttf
Every glyph is drawn as non-overlapping contours, so no boolean step is needed.
"""
import os, sys
from fontTools.fontBuilder import FontBuilder
from fontTools.ttLib import newTable
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.feaLib.builder import addOpenTypeFeaturesFromString

HERE = os.path.dirname(os.path.abspath(__file__))
CAP, XH, DESC = 700, 520, -170
K = 0.60                                   # corner tension: a touch fuller than a circle

def C(c1, c2=None): return ("C", c1, c2 or c1)   # curve from the previous node to the next

# ------------------------------------------------------------------ path building
def build(nodes):
    """nodes -> list of segments [p0, (c1, c2) or None, p1]"""
    pts, ctl = [], {}
    for n in nodes:
        if n[0] == "C": ctl[len(pts) - 1] = (n[1], n[2])
        else:
            r = n[2] if len(n) > 2 else 0
            pts.append(((float(n[0]), float(n[1])), r if isinstance(r, tuple) else (r, r)))
    N = len(pts)
    dist = lambda a, b: ((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2) ** 0.5
    want = []                              # how far each corner eats into its incoming / outgoing edge
    for i, (p, (rx, ry)) in enumerate(pts):
        a, b = pts[i - 1][0], pts[(i + 1) % N][0]
        d = []
        for q in (a, b):
            L = dist(p, q) or 1.0
            ux, uy = (q[0] - p[0]) / L, (q[1] - p[1]) / L
            d.append(rx * ux * ux + ry * uy * uy)
        if (i - 1) % N in ctl or i in ctl: d = [0, 0]
        want.append(d)
    for i in range(N):
        j = (i + 1) % N
        L = dist(pts[i][0], pts[j][0]); tot = want[i][1] + want[j][0]
        if tot > L and tot > 0:
            f = L / tot; want[i][1] *= f; want[j][0] *= f
    def along(p, q, d):
        L = dist(p, q) or 1.0
        return (p[0] + (q[0] - p[0]) * d / L, p[1] + (q[1] - p[1]) * d / L)
    ins  = [along(pts[i][0], pts[i - 1][0], want[i][0]) for i in range(N)]
    outs = [along(pts[i][0], pts[(i + 1) % N][0], want[i][1]) for i in range(N)]
    segs = []
    lerp = lambda a, b, t: (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
    for i in range(N):
        j = (i + 1) % N
        if dist(ins[i], outs[i]) > 0.5:
            segs.append([ins[i], (lerp(ins[i], pts[i][0], K), lerp(outs[i], pts[i][0], K)), outs[i]])
        if i in ctl: segs.append([outs[i], ctl[i], ins[j]])
        elif dist(outs[i], ins[j]) > 0.5: segs.append([outs[i], None, ins[j]])
    return segs

def flatten(segs, n=16):
    out = []
    for p0, c, p1 in segs:
        if c is None: out.append(p0)
        else:
            for k in range(n):
                t = k / n; u = 1 - t
                out.append(tuple(u*u*u*p0[a] + 3*u*u*t*c[0][a] + 3*u*t*t*c[1][a] + t*t*t*p1[a] for a in (0, 1)))
    return out

def area(poly):
    return 0.5 * sum(poly[i - 1][0] * poly[i][1] - poly[i][0] * poly[i - 1][1] for i in range(len(poly)))

def inside(p, poly):
    c = False
    for i in range(len(poly)):
        (x1, y1), (x2, y2) = poly[i - 1], poly[i]
        if (y1 > p[1]) != (y2 > p[1]) and p[0] < (x2 - x1) * (p[1] - y1) / (y2 - y1) + x1: c = not c
    return c

def oriented(contours):
    """TrueType: ink clockwise, counters anticlockwise (decided by nesting)"""
    segs = [build(c) for c in contours]
    polys = [flatten(s) for s in segs]
    out = []
    for i, s in enumerate(segs):
        depth = sum(inside(polys[i][0], polys[j]) for j in range(len(segs)) if j != i)
        cw = area(polys[i]) < 0
        if cw != (depth % 2 == 0):
            s = [[p1, None if c is None else (c[1], c[0]), p0] for p0, c, p1 in reversed(s)]
        out.append(s)
    return out

# ------------------------------------------------------------------ shared strokes
def metrics(H):
    """(corner radius, slit, two-slit bands) for a given letter height"""
    R = (round(H * 0.44), round(H * 0.37))
    if H >= 650: return R, 80, (424, 500), (188, 264)
    return (round(H * 0.45), round(H * 0.38)), 68, (312, 376), (136, 200)

def leaf(x0, y0, x1, y1, tl=1.0, tr=0.0, br=1.0, bl=0.0):
    """a closed slit"""
    r = (y1 - y0) * 1.05
    return [(x0, y0, r * bl), (x0, y1, r * tl), (x1, y1, r * tr), (x1, y0, r * br)]

def visor(H):                                 # the single level slit that runs through the family
    R, s, _, _ = metrics(H)
    y0 = round(H * 0.50)
    return y0, y0 + s

# ------------------------------------------------------------------ capitals (also small forms via H)
def O(H, w):
    R, s, _, _ = metrics(H); a, b = visor(H)
    return [[(0, 0), (0, H, R), (w, H), (w, 0, R)], leaf(w * .20, a, w * .80, b, 1, .45, 1, .45)], w

def Cc(H, w):
    R, s, _, _ = metrics(H); a, b = visor(H); a -= 20; b += 8
    r = (b - a)
    return [[(0, 0, (R[0], R[1])), (0, H, R), (w, H), (w - 16, b), (w * .34, b, r), (w * .34, a), (w, a), (w, 0, (R[0] * .5, R[1] * .5))]], w

def G(H, w):
    R, s, _, _ = metrics(H); a, b = 430, 512
    g0, g1 = w * .47, w * .47 + 92          # the razor turns down and frees the crossbar
    return [[(0, 0, R), (0, H, R), (w, H), (w - 24, b), (w * .25, b, 84), (w * .25, a), (g0, a), (g0, 112), (g1, 112), (g1, a - 118), (w, a - 118), (w, 0, R)]], w

def Ss(H, w, bl=56):
    R, s, hi, lo = metrics(H)
    r = (R[0] * .92, R[1] * .92); t = hi[1] - hi[0]
    return [[(-bl, 0), C((w * .0, 14), (20, lo[0] * .45)), (26, lo[0]), (w * .70, lo[0], (0, 0)), (w * .70, lo[1], t * 1.1),
             (0, lo[1]), (0, H, r), (w + bl, H), C((w, H - 14), (w - 20, H - (H - hi[1]) * .55)), (w - 26, hi[1]),
             (w * .30, hi[1], t * 1.1), (w * .30, hi[0]), (w, hi[0]), (w, 0, r)]], w

def E(H, w, blade=64):
    R, s, hi, lo = metrics(H); t = hi[1] - hi[0]
    return [[(0, 0), (0, H, R), (w, H), (w - 18, hi[1]), (w * .32, hi[1], t * 1.1), (w * .32, hi[0]), (w - 110, hi[0]), (w - 128, lo[1]),
             (w * .32, lo[1], t * 1.1), (w * .32, lo[0]), (w - 20, lo[0]), C((w - 8, lo[0] * .45), (w + 10, 14)), (w + blade, 0)]], w

def F(H, w):
    R, s, hi, lo = metrics(H); t = hi[1] - hi[0]
    return [[(0, 0), (0, H, R), (w, H), (w - 18, hi[1]), (w * .36, hi[1], t * 1.1), (w * .36, hi[0]), (w - 92, hi[0]), (w - 112, lo[1] - 30),
             (w * .50, lo[1] - 30), C((w * .46, lo[1] - 40), (w * .44, lo[1] * .5)), (w * .44, 0)]], w

def A(H, w):
    R, s, _, _ = metrics(H); a, b = round(H * .40), round(H * .40) + s - 4
    return [[(0, 0), (w * .27, H, (R[0] * .85, R[1])), (w * .79, H), (w, 0), (w * .66, 0), (w * .525, H * .25), (w * .39, 0)],
            [(w * .29, a), (w * .335, b, 80), (w * .70, b), (w * .718, a, 80)]], w

def B(H, w):
    R, s, hi, lo = metrics(H); t = hi[1] - hi[0]; r = (R[0] * .66, R[1] * .66); m = (hi[0] + lo[1]) / 2
    return [[(0, 0), (0, H), (w - 40, H, r), (w - 40, m + 34, (60, 60)), (w - 150, m), (w, m - 36, (60, 60)), (w, 0, r)],
            leaf(w * .26, hi[0], w * .70, hi[1], 0, 1, 1, 0), leaf(w * .26, lo[0], w * .72, lo[1], 0, 1, 1, 0)], w

def D(H, w):
    R, s, _, _ = metrics(H); a, b = visor(H); a -= 30; b -= 26
    Rd = (R[0] * 1.15, R[1] * 1.2)
    return [[(0, 0), (0, H), (w, H, Rd), (w, 0, Rd)], leaf(w * .24, a, w * .77, b, 0, 1, 1, 0)], w

def P(H, w):
    R, s, _, _ = metrics(H); a, b = 424, 502
    return [[(0, 0), (0, H), (w, H, R), (w, 262, (110, 110)), (w * .50, 196), (w * .46, 0)], leaf(w * .26, a, w * .72, b, 0, 1, 1, 0)], w

def Rr(H, w, blade=92):
    R, s, _, _ = metrics(H); a, b = 436, 514
    return [[(0, 0), (0, H), (w - 14, H, R), (w - 14, 344, (130, 120)), (w - 170, 282), C((w - 80, 180), (w - 30, 40)), (w + blade, 0),
             (w * .64, 0), C((w * .60, 90), (w * .52, 168)), (w * .40, 204), (w * .40, 0)],
            leaf(w * .26, a, w * .70, b, 0, 1, 1, 0)], w

def H_(H, w):
    R, s, _, _ = metrics(H); g = 84
    return [[(0, 0), (0, H, R), (w / 2 - g / 2, H), (w / 2 - g / 2, H * .63), (w / 2 + g / 2, H * .63, (0, 0)), (w / 2 + g / 2, H),
             (w, H), (w, 0, R), (w / 2 + g / 2, 0), (w / 2 + g / 2, H * .41), (w / 2 - g / 2, H * .41), (w / 2 - g / 2, 0)]], w

def I(H, w):
    return [[(0, 0), (0, H, (w * .55, H * .22)), (w, H), (w, 0, (w * .55, H * .22))]], w

def J(H, w):
    R, s, _, _ = metrics(H)
    return [[(0, 0, (R[0] * .8, R[1] * .8)), (0, 300), (w * .42, 268, 40), (w * .42, H), (w, H), (w, 0, R)]], w

def Kk(H, w):
    return [[(0, 0), (0, H, (210, 210)), (w * .46, H), (w * .46, H * .64), (w * .74, H), (w, H), C((w * .90, H * .70), (w * .76, H * .56)), (w * .60, H * .515),
             C((w * .84, H * .47), (w * .92, H * .22)), (w + 70, 0), (w * .66, 0), (w * .46, H * .34), (w * .46, 0)]], w

def L(H, w, blade=50):
    R, s, _, _ = metrics(H)
    return [[(0, 0), (0, H, (200, 200)), (w * .50, H), (w * .50, 284, (90, 90)), (w - 20, 284), C((w - 6, 130), (w + 12, 20)), (w + blade, 0)]], w

def M(H, w):
    R = metrics(H)[0]; c = 70
    return [[(0, 0), (0, H, R), (w * .34, H), (w * .50, H * .57), (w * .66, H), (w, H), (w, 0, (R[0] * .7, R[1] * .7)),
             (w * .72 + c / 2, 0), (w * .72 + c / 2, H * .44), (w * .72 - c / 2, H * .44), (w * .72 - c / 2, 0),
             (w * .28 + c / 2, 0), (w * .28 + c / 2, H * .44), (w * .28 - c / 2, H * .44), (w * .28 - c / 2, 0)]], w

def N(H, w):
    R = metrics(H)[0]
    return [[(0, 0), (0, H, (R[0] * .5, R[1] * .5)), (w * .40, H), (w * .70 - 44, H * .46), (w * .70 - 44, H), (w, H), (w, 0, R), (w * .60, 0),
             (w * .30 + 44, H * .54), (w * .30 + 44, 0), (w * .30 - 30, 0)]], w

def Q(H, w):
    R = metrics(H)[0]; a, b = visor(H)
    return [[(0, 0), (0, H, R), (w, H), (w, H * .36), C((w, 120), (w + 30, 30)), (w + 110, -90), C((w - 60, -70), (w - 190, -30)), (w * .60, 0)],
            leaf(w * .20, a, w * .80, b)], w

def T(H, w, blade=60):
    R = metrics(H)[0]; bar = H * .60
    return [[(w * .27, 0), (w * .27, bar - 40, 40), (w * .22, bar), (0, bar), (0, H, (220, H - bar)), (w + blade, H), C((w, H - 14), (w - 14, bar + 70)), (w - 30, bar),
             (w * .78, bar), (w * .73, bar - 40, 40), (w * .73, 0, (150, 150))]], w

def U(H, w):
    R = metrics(H)[0]; g = 84
    return [[(0, 0, (R[0] * .95, R[1])), (0, H), (w / 2 - g / 2, H), (w / 2 - g / 2, H * .36, 30), (w / 2 + g / 2, H * .36, 90), (w / 2 + g / 2, H),
             (w, H), (w, 0, R)]], w

def V(H, w):
    return [[(w * .25, 0), (0, H, (130, 100)), (w * .41, H), (w * .50, H * .34), (w * .59, H), (w, H), (w * .75, 0, (130, 100))]], w

def W(H, w):
    c = w * .29
    return [[(w * .10, 0), (0, H, (110, 110)), (c - 66, H), (c - 14, H * .44), (c + 14, H * .44), (c + 66, H), (w - c - 66, H), (w - c - 14, H * .44),
             (w - c + 14, H * .44), (w - c + 66, H), (w, H), (w * .90, 0, (130, 110)), (w * .60, 0), (w * .50, H * .34), (w * .40, 0)]], w

def X(H, w):
    return [[(0, 0), C((w * .08, H * .24), (w * .16, H * .40)), (w * .26, H * .50), C((w * .16, H * .60), (w * .08, H * .76)), (0, H), (w * .32, H),
             (w * .50, H * .70), (w * .68, H), (w, H), C((w * .92, H * .76), (w * .84, H * .60)), (w * .74, H * .50),
             C((w * .84, H * .40), (w * .92, H * .24)), (w, 0), (w * .68, 0), (w * .50, H * .30), (w * .32, 0)]], w

def Y(H, w):
    return [[(w * .27, 0), (w * .27, H * .30), C((w * .24, H * .48), (w * .08, H * .62)), (0, H), (w * .39, H), (w * .50, H * .64), (w * .61, H), (w, H),
             C((w * .92, H * .62), (w * .76, H * .48)), (w * .73, H * .30), (w * .73, 0, (150, 150))]], w

def Z(H, w, blade=50):
    R = metrics(H)[0]; bar = H * .31
    return [[(0, 0), (w * .42, H * .58), (0, H * .58), (0, H, (R[0] * .6, H * .42)), (w, H), (w * .58, H * .40), (w - 24, H * .40),
             C((w - 8, H * .2), (w + 10, 14)), (w + blade, 0)]], w

# ------------------------------------------------------------------ small forms
def a_(H, w):
    return [[(0, 0, (170, 170)), (0, 260, (90, 60)), (w * .60, 260), (w * .60, 326, 70), (24, 326), (8, H), (w, H, (230, 210)), (w, 0)],
            [(w * .27, 104), (w * .27, 172, 75), (w * .66, 172), (w * .66, 104, 75)]], w

def b_(H, w):
    R = metrics(H)[0]
    return [[(0, 0), (0, CAP, (130, 130)), (w * .42, CAP), (w * .42, H), (w, H, R), (w, 0, R)], leaf(w * .28, 224, w * .72, 292, 0, 1, 1, 0)], w

def d_(H, w):
    R = metrics(H)[0]
    return [[(0, 0, R), (0, H, R), (w * .58, H), (w * .58, CAP, (130, 130)), (w, CAP), (w, 0)], leaf(w * .28, 224, w * .72, 292)], w

def p_(H, w):
    R = metrics(H)[0]
    return [[(0, DESC), (0, H), (w, H, R), (w, 0, R), (w * .42, 0), (w * .42, DESC, (110, 110))], leaf(w * .28, 228, w * .72, 296, 0, 1, 1, 0)], w

def q_(H, w):
    R = metrics(H)[0]
    return [[(w * .58, DESC), (w * .58, 0), (0, 0, R), (0, H, R), (w, H), (w, DESC, (110, 110))], leaf(w * .28, 228, w * .72, 296)], w

def e_(H, w):
    return [[(0, 0, (230, 200)), (0, H, (230, 200)), (w, H, (60, 60)), (w, 186), (w * .36, 186, 66), (w * .36, 122), (w - 8, 122), (w - 30, 0, (90, 60))],
            leaf(w * .24, 312, w * .76, 376)], w

def c_(H, w):
    R = metrics(H)[0]
    return [[(0, 0, R), (0, H, R), (w, H), (w - 14, 336), (w * .36, 336, 100), (w * .36, 216), (w, 216), (w, 0, (90, 80))]], w

def o_(H, w):
    R = metrics(H)[0]
    return [[(0, 0), (0, H, R), (w, H), (w, 0, R)], leaf(w * .22, 232, w * .78, 302, 1, .5, 1, .5)], w

def f_(H, w):
    return [[(56, 0), (56, 340), (0, 340), (0, 434), (56, 434), (56, CAP, (210, 210)), (w + 24, CAP), C((w, CAP - 14), (w - 14, 580)), (w - 30, 530),
             (w * .72, 530), (w * .68, 434), (w, 434), (w - 24, 340), (w * .68, 340), (w * .68, 0)]], w

def g_(H, w):
    R = metrics(H)[0]
    return [[(-34, DESC), C((10, DESC + 12), (26, -116)), (40, -74), (w * .52, -74, 40), (w * .52, 0), (0, 0, (200, 180)), (0, H, R), (w, H), (w, DESC, R)],
            leaf(w * .26, 228, w * .72, 296)], w

def h_(H, w):
    R = metrics(H)[0]; c = 76
    return [[(0, 0), (0, CAP, (130, 130)), (w * .42, CAP), (w * .42, H), (w, H, R), (w, 0), (w * .50 + c, 0), (w * .50 + c, 250, 90), (w * .50, 250, 30), (w * .50, 0)]], w

def n_(H, w):
    R = metrics(H)[0]; c = 76
    return [[(0, 0), (0, H), (w, H, R), (w, 0), (w * .50 + c / 2, 0), (w * .50 + c / 2, 270, 70), (w * .50 - c / 2, 270, 30), (w * .50 - c / 2, 0)]], w

def m_(H, w):
    R = metrics(H)[0]; c = 68
    x1, x2 = w * .345, w * .665
    return [[(0, 0), (0, H), (w, H, R), (w, 0), (x2 + c / 2, 0), (x2 + c / 2, 280, 60), (x2 - c / 2, 280, 26), (x2 - c / 2, 0),
             (x1 + c / 2, 0), (x1 + c / 2, 280, 60), (x1 - c / 2, 280, 26), (x1 - c / 2, 0)]], w

def u_(H, w):
    R = metrics(H)[0]; c = 76
    return [[(0, 0, R), (0, H), (w * .50 - c / 2, H), (w * .50 - c / 2, 196, 30), (w * .50 + c / 2, 196, 80), (w * .50 + c / 2, H), (w, H), (w, 0)]], w

def r_(H, w):
    return [[(0, 0), (0, H), (w + 30, H), C((w, H - 10), (w - 16, 340)), (w - 40, 290), (w * .66, 290), C((w * .57, 290), (w * .55, 250)), (w * .55, 200), (w * .55, 0)]], w

def t_(H, w):
    return [[(60, 0, (170, 170)), (60, 340), (0, 340), (0, 436), (60, 436), (60, 650, (60, 60)), (w * .66, 650), (w * .66, 436), (w, 436), (w - 24, 340),
             (w * .66, 340), (w * .66, 150, 40), (w - 6, 150), C((w, 80), (w + 10, 14)), (w + 34, 0)]], w

def dot(x, y, s): return [(x, y), (x, y + s, s * .7), (x + s, y + s), (x + s, y, s * .7)]

def i_(H, w):
    return [[(0, 0), (0, 470), (w, 470), (w, 0, (w * .55, 140))], [(0, 540), (0, 700, (w * .62, 100)), (w, 700), (w, 540, (w * .62, 100))]], w

def j_(H, w):
    return [[(-30, DESC), C((20, DESC + 16), (w - 200, -136)), (w - 190, -60), (w - 190, 470), (w, 470), (w, DESC, (200, 180))],
            [(w - 190, 540), (w - 190, 700, (120, 100)), (w, 700), (w, 540, (120, 100))]], w

def k_(H, w):
    return [[(0, 0), (0, CAP, (130, 130)), (w * .44, CAP), (w * .44, H * .66), (w * .66, H), (w, H), C((w * .90, H * .70), (w * .76, H * .57)), (w * .62, H * .53),
             C((w * .82, H * .46), (w * .92, H * .22)), (w + 54, 0), (w * .64, 0), (w * .44, H * .33), (w * .44, 0)]], w

def l_(H, w):
    return [[(0, 0, (150, 170)), (0, CAP), (w, CAP), (w, 170), C((w + 6, 70), (w + 24, 14)), (w + 66, 0)]], w

def y_(H, w):
    return [[(-34, DESC), C((10, DESC + 12), (26, -116)), (40, -74), (w * .52, -74, 40), (w * .52, 0), (0, 0, (200, 180)), (0, H), (w / 2 - 38, H),
             (w / 2 - 38, 220, 30), (w / 2 + 38, 220, 80), (w / 2 + 38, H), (w, H), (w, DESC, (220, 200))]], w

# ------------------------------------------------------------------ figures
def zero(H, w):
    return [[(0, 0), (0, H, (300, 290)), (w, H), (w, 0, (300, 290))],
            [(w / 2 - 40, 200), (w / 2 - 40, 500, (80, 120)), (w / 2 + 40, 500), (w / 2 + 40, 200, (80, 120))]], w

def one(H, w):
    return [[(w * .34, 0), (w * .34, 452), (0, 396), (0, 540, (60, 60)), C((w * .20, 570), (w * .36, 640)), (w * .46, H), (w, H), (w, 0, (150, 150))]], w

def two(H, w):
    R = metrics(H)[0]
    return [[(0, 0), (0, 238, (70, 60)), (w * .66, 340), (w * .66, 418, 40), (0, 424), C((18, 590), (0, H - 20)), (-44, H),
             (w, H, R), (w, 300, (170, 120)), (w * .42, 206), (w * .42, 190), (w - 20, 190), C((w - 6, 96), (w + 14, 16)), (w + 52, 0)]], w

def three(H, w):
    R = (220, 190)
    return [[(0, 0), (20, 188), (w * .66, 188), (w * .66, 264, 80), (w * .22, 264), (w * .22, 424), (w * .62, 424), (w * .62, 500, 80), (20, 500), (0, H),
             (w - 26, H, R), (w - 26, 404, (60, 60)), (w - 150, 356), (w, 308, (60, 60)), (w, 0, R)]], w

def four(H, w):
    return [[(w * .50, 0), (w * .50, 160), (0, 160), (0, 290, (50, 50)), (w * .48, H), (w * .93, H), (w * .93, 290), (w + 50, 290), C((w + 20, 270), (w, 230)),
             (w - 6, 160), (w * .93, 160), (w * .93, 0, (130, 130))], [(w * .30, 292), (w * .52, 292), (w * .52, 474)]], w

def five(H, w):
    R = (290, 250)
    return [[(0, 0), (20, 188), (w * .66, 188), (w * .66, 262, 80), (0, 262), (0, H), (w + 40, H), C((w, H - 12), (w - 16, 600)), (w - 30, 506),
             (w * .36, 506), (w * .36, 432, 60), (w, 432, (210, 170)), (w, 0, R)]], w

def six(H, w):
    R = metrics(H)[0]
    return [[(0, 0, (170, 150)), (0, H, (360, 330)), (w - 30, H), (w - 44, 510), (w * .32, 510, 80), (w * .32, 432), (w, 432, (60, 60)), (w, 0, (270, 230))],
            leaf(w * .26, 190, w * .74, 266)], w

def seven(H, w):
    return [[(w * .20, 0), C((w * .28, 230), (w * .42, 370)), (w * .56, 440), (0, 440), C((-4, 560), (-20, 660)), (-50, H), (w, H, (150, 150)), C((w * .84, 430), (w * .68, 220)), (w * .62, 0, (90, 90))]], w

def eight(H, w):
    R = (240, 200)
    return [[(0, 0), (0, 304, (60, 60)), (130, 350), (14, 396, (60, 60)), (14, H, R), (w - 14, H), (w - 14, 396, (60, 60)), (w - 130, 350),
             (w, 304, (60, 60)), (w, 0, R)], leaf(w * .26, 438, w * .74, 510), leaf(w * .26, 180, w * .74, 260)], w

def nine(H, w):
    c, _ = six(H, w)
    flip = lambda n: ("C", (w - n[1][0], H - n[1][1]), (w - n[2][0], H - n[2][1])) if n[0] == "C" else (w - n[0], H - n[1]) + tuple(n[2:])
    return [[flip(n) for n in k] for k in c], w

# ------------------------------------------------------------------ signs
def sharp(H, w):
    sk = lambda x, y: (x + (y - 350) * 0.14, y)
    x1, x2, t = 140, 390, 112; y1, y2, u = 180, 420, 112; B_, T_ = 40, 660
    pts = [(x1, B_), (x1, y1), (20, y1), (20, y1 + u), (x1, y1 + u), (x1, y2), (20, y2), (20, y2 + u), (x1, y2 + u), (x1, T_), (x1 + t, T_), (x1 + t, y2 + u),
           (x2, y2 + u), (x2, T_), (x2 + t, T_), (x2 + t, y2 + u), (w - 20, y2 + u), (w - 20, y2), (x2 + t, y2), (x2 + t, y1 + u), (w - 20, y1 + u),
           (w - 20, y1), (x2 + t, y1), (x2 + t, B_), (x2, B_), (x2, y1), (x1 + t, y1), (x1 + t, B_)]
    hole = [(x1 + t, y1 + u), (x2, y1 + u), (x2, y2), (x1 + t, y2)]
    return [[sk(*p) for p in pts], [sk(*p) for p in hole]], w

def plus(H, w):
    a, b, m = w / 2 - 70, w / 2 + 70, 330
    return [[(a, m - 210), (a, m - 70), (0, m - 70), (0, m + 70, (70, 70)), (a, m + 70), (a, m + 210, (70, 70)), (b, m + 210), (b, m + 70), (w, m + 70), (w, m - 70, (70, 70)), (b, m - 70), (b, m - 210, (70, 70))]], w

def period(H, w): return [dot(0, 0, w)], w
def comma(H, w):  return [[(-20, -130), C((30, -90), (50, -50)), (48, 0), (0, 0), (0, w, (w * .7, w * .7)), (w, w), (w, 30, (90, 90)), C((w - 10, -70), (80, -120))]], w
def colon(H, w):  return [dot(0, 0, w), dot(0, 330, w)], w
def hyphen(H, w): return [[(0, 250), (0, 400, (100, 90)), (w, 400), (w, 250, (100, 90))]], w
def slash(H, w):  return [[(0, -40), (w - 150, 740), (w, 740), (150, -40)]], w
def quote(H, w):  return [[(10, 450), (0, 700, (90, 90)), (w, 700), C((w - 10, 570), (w * .6, 500))]], w
def exclam(H, w): return [[(30, 260), (0, H, (130, 120)), (w, H), (w - 30, 260, (80, 70))], dot(10, 0, w - 20)], w
def parl(H, w):
    return [[(w, -100), C((w * .30, 20), (0, 130)), (0, 350), C((0, 570), (w * .30, 680)), (w, 800), (w, 680), C((w * .72, 620), (w * .60, 500)), (w * .60, 350), C((w * .60, 200), (w * .72, 80)), (w, 20)]], w
def parr(H, w):
    return [[(0, -100), (0, 20), C((w * .28, 80), (w * .40, 200)), (w * .40, 350), C((w * .40, 500), (w * .28, 620)), (0, 680), (0, 800), C((w * .70, 680), (w, 570)), (w, 350), C((w, 130), (w * .70, 20))]], w
def question(H, w):
    return [[(w * .30, 232), (w * .30, 330, (80, 70)), (w * .58, 420), (w * .58, 462, 40), (0, 468), C((18, 610), (0, H - 20)), (-44, H),
             (w, H, (270, 240)), (w, 420, (240, 180)), (w * .72, 290), (w * .70, 232)], dot(w * .30, 0, 180)], w
def percent(H, w):
    oval = lambda x, y: [(x, y), (x, y + 290, (150, 130)), (x + 320, y + 290), (x + 320, y, (150, 130))]
    cut = lambda x, y: leaf(x + 78, y + 118, x + 242, y + 176)
    return [oval(0, 410), cut(0, 410), [(230, 0), (w - 370, H), (w - 230, H), (370, 0)], oval(w - 320, 0), cut(w - 320, 0)], w
def amp(H, w):
    return [[(0, 0, (230, 200)), (0, 310, (60, 60)), (108, 356), (40, 404, (60, 60)), (40, H, (240, 200)), (w * .76, H), (w * .74, 480, (90, 90)), (w * .56, 356),
             (w * .70, 260), (w * .84, 420), (w + 30, 420), C((w - 30, 300), (w * .90, 200)), (w * .86, 170), (w + 60, 0), (w * .68, 0)],
            leaf(w * .24, 460, w * .54, 532), leaf(w * .22, 170, w * .52, 250)], w

# name, char, maker, height, width, left bearing, right bearing
S_, R_, O_ = 70, 56, 34    # straight, round, open/diagonal
GLYPHS = [
 ("A", A, CAP, 840, O_, 30), ("B", B, CAP, 760, S_, R_), ("C", Cc, CAP, 750, R_, O_), ("D", D, CAP, 800, S_, R_), ("E", E, CAP, 700, S_, O_),
 ("F", F, CAP, 660, S_, O_), ("G", G, CAP, 800, R_, R_), ("H", H_, CAP, 790, S_, S_), ("I", I, CAP, 300, S_, S_), ("J", J, CAP, 620, O_, S_),
 ("K", Kk, CAP, 760, S_, O_), ("L", L, CAP, 640, S_, O_), ("M", M, CAP, 1000, S_, S_), ("N", N, CAP, 830, S_, S_), ("O", O, CAP, 850, R_, R_),
 ("P", P, CAP, 740, S_, R_), ("Q", Q, CAP, 850, R_, R_), ("R", Rr, CAP, 770, S_, O_), ("S", Ss, CAP, 720, R_, R_), ("T", T, CAP, 740, O_, O_),
 ("U", U, CAP, 800, S_, S_), ("V", V, CAP, 850, 26, 26), ("W", W, CAP, 1120, 26, 26), ("X", X, CAP, 800, O_, O_), ("Y", Y, CAP, 800, 26, 26),
 ("Z", Z, CAP, 700, O_, O_),
 ("a", a_, XH, 560, R_, S_), ("b", b_, XH, 590, S_, R_), ("c", c_, XH, 540, R_, O_), ("d", d_, XH, 590, R_, S_), ("e", e_, XH, 560, R_, R_),
 ("f", f_, XH, 440, O_, O_), ("g", g_, XH, 580, R_, S_), ("h", h_, XH, 600, S_, S_), ("i", i_, XH, 240, S_, S_), ("j", j_, XH, 370, -6, S_),
 ("k", k_, XH, 560, S_, O_), ("l", l_, XH, 240, S_, O_), ("m", m_, XH, 880, S_, S_), ("n", n_, XH, 600, S_, S_), ("o", o_, XH, 600, R_, R_),
 ("p", p_, XH, 590, S_, R_), ("q", q_, XH, 590, R_, S_), ("r", r_, XH, 430, S_, O_), ("s", lambda H, w: Ss(H, w, 36), XH, 520, R_, R_),
 ("t", t_, XH, 450, O_, O_), ("u", u_, XH, 600, S_, S_), ("v", V, XH, 610, 12, 12), ("w", W, XH, 880, 12, 12), ("x", X, XH, 580, O_, O_),
 ("y", y_, XH, 600, S_, S_), ("z", lambda H, w: Z(H, w, 36), XH, 510, O_, O_),
 ("0", zero, CAP, 680, R_, R_), ("1", one, CAP, 470, O_, S_), ("2", two, CAP, 660, 30, O_), ("3", three, CAP, 690, O_, R_), ("4", four, CAP, 740, O_, O_),
 ("5", five, CAP, 670, S_, R_), ("6", six, CAP, 700, R_, R_), ("7", seven, CAP, 660, O_, O_), ("8", eight, CAP, 700, R_, R_), ("9", nine, CAP, 700, R_, R_),
 ("#", sharp, CAP, 630, 30, 30), (".", period, CAP, 200, 46, 46), (",", comma, CAP, 200, 46, 46), ("-", hyphen, CAP, 320, 46, 46),
 ("+", plus, CAP, 500, 40, 40), ("/", slash, CAP, 480, 10, 10), (":", colon, CAP, 200, 52, 52), ("%", percent, CAP, 900, 34, 34),
 ("'", quote, CAP, 180, 40, 40), ("&", amp, CAP, 760, R_, O_), ("(", parl, CAP, 250, 60, 100), (")", parr, CAP, 250, 100, 60),
 ("!", exclam, CAP, 230, 52, 52), ("?", question, CAP, 640, 46, R_),
]
NAMES = {"0": "zero", "1": "one", "2": "two", "3": "three", "4": "four", "5": "five", "6": "six", "7": "seven", "8": "eight", "9": "nine",
         "#": "numbersign", ".": "period", ",": "comma", "-": "hyphen", "+": "plus", "/": "slash", ":": "colon", "%": "percent",
         "'": "quotesingle", "&": "ampersand", "(": "parenleft", ")": "parenright", "!": "exclam", "?": "question"}

def drawn():
    """name -> (char, oriented contours shifted by the left bearing, advance)"""
    out = {}
    for ch, fn, H, w, l, r in GLYPHS:
        contours, w = fn(H, w)
        segs = oriented(contours)
        xs = [q[0] for c in segs for q in flatten(c, 8)]
        if ch.isalnum() and ch != "j":                 # blades tuck into the neighbour's bearing, never through it
            l, r = max(l, 12 - min(xs)), max(r, max(xs) - w + 12)
        mv = lambda p: (p[0] + l, p[1])
        segs = [[[mv(p0), None if c is None else (mv(c[0]), mv(c[1])), mv(p1)] for p0, c, p1 in s] for s in segs]
        out[NAMES.get(ch, ch)] = (ch, segs, int(round(w + l + r)))
    return out

# ------------------------------------------------------------------ kerning from the drawn shapes
def profile(polys, adv, side):
    """distance from the advance edge to the ink at each height (None where there is no ink)"""
    prof = []
    for y in [1, XH - 2, CAP - 2] + list(range(DESC + 6, CAP, 12)):
        xs = []
        for p in polys:
            for i in range(len(p)):
                (x1, y1), (x2, y2) = p[i - 1], p[i]
                if (y1 > y) != (y2 > y): xs.append(x1 + (x2 - x1) * (y - y1) / (y2 - y1))
        prof.append(None if not xs else (min(xs) if side == "l" else adv - max(xs)))
    return prof

def kerning(G):
    prof = {}
    for n, (ch, segs, adv) in G.items():
        polys = [flatten(s, 10) for s in segs]
        prof[n] = (profile(polys, adv, "l"), profile(polys, adv, "r"))
    left = [c for c in "AFKLPRTVWXYZEST7" ] + ["r", "v", "w", "y", "f"]
    right = [c for c in "ACGJOQSTVWXYZ"] + list("acdegoqsvwxy") + [".", ",", "4"]
    pairs = {}
    for a in left:
        for b in right:
            an, bn = NAMES.get(a, a), NAMES.get(b, b)
            gaps = [(ra, lb) for ra, lb in zip(prof[an][1], prof[bn][0])]
            # open space counts only to a limited depth
            d = [min(ra if ra is not None else 230, 230) + min(lb if lb is not None else 230, 230) for ra, lb in gaps
                 if ra is not None or lb is not None]
            both = [ra + lb for ra, lb in gaps if ra is not None and lb is not None]
            if not both: continue
            mean = sum(min(x, 300) for x in d) / len(d)
            k = 178 - mean                      # target average air
            k = max(k, 50 - min(both))          # never closer than 34 units
            k = max(-150, min(0, k))
            k = max(k, -max(0, min(both) - 50))
            if abs(k) >= 18: pairs[(an, bn)] = int(round(k / 5.0) * 5)
    # nothing may collide: push apart any two letters or figures whose blades would meet
    alnum = [n for n, (ch, _, _) in G.items() if ch.isalnum()]
    for a in alnum:
        for b in alnum:
            gaps = [ra + lb for ra, lb in zip(prof[a][1], prof[b][0]) if ra is not None and lb is not None]
            if gaps and min(gaps) < 44 and pairs.get((a, b), 0) <= 0:
                pairs[(a, b)] = int(round((44 - min(gaps)) / 5.0) * 5)
    return pairs

# ------------------------------------------------------------------ font file
def make(path):
    G = drawn()
    order = [".notdef", "space"] + list(G)
    glyphs, metrics_ = {}, {}
    def pen_glyph(segs):
        tp = TTGlyphPen(None); pen = Cu2QuPen(tp, max_err=0.6, reverse_direction=False)
        for s in segs:
            pen.moveTo(s[0][0])
            for p0, c, p1 in s:
                if c is None: pen.lineTo(p1)
                else: pen.curveTo(c[0], c[1], p1)
            pen.closePath()
        return tp.glyph()
    box = lambda x0, y0, x1, y1: [[(x0, y0), None, (x0, y1)], [(x0, y1), None, (x1, y1)], [(x1, y1), None, (x1, y0)], [(x1, y0), None, (x0, y0)]]
    glyphs[".notdef"] = pen_glyph([box(60, 0, 520, 700)]); metrics_[".notdef"] = (580, 60)
    glyphs["space"] = TTGlyphPen(None).glyph(); metrics_["space"] = (250, 0)
    for n, (ch, segs, adv) in G.items():
        glyphs[n] = pen_glyph(segs)
        metrics_[n] = (adv, 0)
    fb = FontBuilder(1000, isTTF=True)
    fb.setupGlyphOrder(order)
    cmap = {ord(ch): n for n, (ch, _, _) in G.items()}
    cmap[32] = "space"; cmap[0xA0] = "space"; cmap[0x2019] = "quotesingle"; cmap[0x266F] = "numbersign"; cmap[0x2013] = "hyphen"; cmap[0x2212] = "hyphen"
    fb.setupCharacterMap(cmap)
    fb.setupGlyf(glyphs)
    glyf = fb.font["glyf"]
    for n in order:
        g = glyf[n]; g.recalcBounds(glyf)
        metrics_[n] = (metrics_[n][0], getattr(g, "xMin", 0))
    fb.setupHorizontalMetrics(metrics_)
    fb.setupHorizontalHeader(ascent=820, descent=-200)
    fb.setupNameTable({"familyName": "Visor Display", "styleName": "Regular", "uniqueFontIdentifier": "VisorDisplay-Regular",
                       "fullName": "Visor Display", "psName": "VisorDisplay-Regular", "version": "Version 1.000"})
    fb.setupOS2(sTypoAscender=820, sTypoDescender=-200, sTypoLineGap=0, usWinAscent=820, usWinDescent=200, sxHeight=XH, sCapHeight=CAP,
                usWeightClass=900, usWidthClass=7, achVendID="VSRA")
    fb.setupPost()
    pairs = kerning(G)
    fea = "languagesystem DFLT dflt; languagesystem latn dflt;\nfeature kern {\n" + "".join(
        "  pos %s %s %d;\n" % (a, b, v) for (a, b), v in pairs.items()) + "} kern;\n"
    addOpenTypeFeaturesFromString(fb.font, fea)
    gasp = newTable("gasp"); gasp.version = 1; gasp.gaspRange = {0xFFFF: 0x000A}      # smooth, never snap the slits
    fb.font["gasp"] = gasp
    fb.save(path)
    print("%s: %d glyphs, %d kern pairs" % (os.path.basename(path), len(order), len(pairs)))

# ------------------------------------------------------------------ the wordmark
def wordmark():
    """VISOR drawn large from the same idea: letters locked together, the S and R running out into
    blades. Units with cap height 700; returns (contour groups per letter, total width)."""
    H = 700; soft = (330, 290)
    def Vm(w):
        return [[(w * .23, 0), (0, H, (190, 150)), (w * .425, H), (w * .50, 214), (w * .575, H), (w, H), (w * .77, 0, (190, 150))]]
    def Im(w):
        return [[(0, 0), (0, H, (w * .62, 230)), (w, H), (w, 0, (w * .62, 230))]]
    def Sm(w):
        r = (300, 262); hi, lo = (442, 508), (214, 280)
        return [[(-46, 0), C((0, 18), (22, 120)), (28, lo[0]), (w * .70, lo[0]), (w * .70, lo[1], 74), (0, lo[1]), (0, H, r),
                 (w + 112, H), C((w + 36, H - 12), (w + 4, H - 90)), (w - 8, hi[1]), (w * .30, hi[1], 74), (w * .30, hi[0]), (w, hi[0]), (w, 0, r)]]
    def Om(w):
        return [[(0, 0), (0, H, soft), (w, H), (w, 0, soft)], leaf(w * .19, 364, w * .81, 436, 1, .7, 1, .7)]
    def Rm(w):
        return [[(0, 0), (0, H), (w - 20, H, (290, 230)), (w - 20, 470), C((w - 8, 410), (w + 90, 410)), (w + 330, 424),
                 C((w + 90, 368), (w - 30, 290)), (w - 190, 282), C((w - 92, 176), (w - 46, 34)), (w + 86, 0),
                 (w * .62, 0), C((w * .58, 92), (w * .50, 176)), (w * .38, 204), (w * .38, 0)],
                leaf(w * .25, 436, w * .68, 504, 0, 1, 1, 0),
                [(w - 70, 248), C((w + 40, 300), (w + 150, 312)), (w + 250, 318), C((w + 120, 288), (w + 20, 252))]]
    letters, x = [], 0.0
    for make_, w, gap in ((Vm, 760, -2), (Im, 250, 30), (Sm, 720, 26), (Om, 770, 26), (Rm, 700, 0)):
        segs = oriented(make_(w))
        mv = lambda p, x=x: (p[0] + x, p[1])
        letters.append([[[mv(a), None if c is None else (mv(c[0]), mv(c[1])), mv(b)] for a, c, b in k] for k in segs])
        x += w + gap
    return letters, x + 330

# ------------------------------------------------------------------ checks
def check(G):
    """report contours that cross themselves or each other"""
    def cross(a, b, c, d):
        o = lambda p, q, r: (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0])
        return o(a, b, c) * o(a, b, d) < -1e-6 and o(c, d, a) * o(c, d, b) < -1e-6
    bad = []
    for n, (ch, segs, adv) in G.items():
        edges = []
        for k, s in enumerate(segs):
            p = flatten(s, 8)
            edges += [(p[i - 1], p[i], k, i, len(p)) for i in range(len(p))]
        for i, (a, b, k, ia, na) in enumerate(edges):
            for c, d, k2, ib, nb in edges[i + 1:]:
                if k == k2 and abs(ia - ib) in (0, 1, na - 1): continue
                if cross(a, b, c, d): bad.append((ch, (round(a[0]), round(a[1])))); break
            else: continue
            break
    return bad

if __name__ == "__main__":
    bad = check(drawn())
    if bad: print("CROSSING OUTLINES:", bad)
    make(HERE + "/../Assets/VisorDisplay.ttf")
