"""Outlines of the chrome visor. Builds anti-aliasable masks at S px per base unit.
usage: shape.py S outdir   -> outdir/shape.bin (uint8 rim), outdir/hole.bin, outdir/meta.txt"""
import sys, numpy as np, cv2

CROP = (0, 134, 1200, 360)          # x, y, w, h in base units (rim.png placement)

def spline(pts, closed=True, n=60):
    p = np.array(pts, float)
    out = []
    N = len(p)
    for i in range(N if closed else N - 1):
        p0, p1, p2, p3 = (p[(i + k - 1) % N] if closed else p[min(max(i + k - 1, 0), N - 1)] for k in range(4))
        t = np.linspace(0, 1, n, endpoint=False)[:, None]
        # centripetal-ish Catmull-Rom (tension keeps tips from overshooting)
        m1 = (p2 - p0) * 0.5; m2 = (p3 - p1) * 0.5
        d = np.linalg.norm(p2 - p1)
        for m in (m1, m2):
            L = np.linalg.norm(m)
            if L > d and L > 0: m *= d / L
        t2, t3 = t * t, t * t * t
        out.append((2*t3 - 3*t2 + 1)*p1 + (t3 - 2*t2 + t)*m1 + (-2*t3 + 3*t2)*p2 + (t3 - t2)*m2)
    if not closed: out.append(p[-1:])
    return np.vstack(out)

class Canvas:
    def __init__(s, S):
        s.S = S; s.x, s.y, s.w, s.h = CROP
        s.W, s.H = int(s.w * S), int(s.h * S)
    def px(s, pts): return (np.asarray(pts) - (s.x, s.y - 14)) * s.S
    def poly(s, pts):
        m = np.zeros((s.H, s.W), np.uint8)
        cv2.fillPoly(m, [np.round(s.px(pts) * 16).astype(np.int32)], 255, cv2.LINE_8, 4)
        return m
    def stroke(s, pts, radii):
        """tapered brush stroke: control points with a radius at each"""
        c = spline(pts, False, 200)
        r = np.interp(np.linspace(0, 1, len(c)), np.linspace(0, 1, len(radii)), radii)
        m = np.zeros((s.H, s.W), np.uint8)
        for (x, y), rr in zip(s.px(c), r * s.S):
            cv2.circle(m, (int(round(x*16)), int(round(y*16))), max(int(round(rr*16)), 8), 255, -1, cv2.LINE_8, 4)
        return m

def sdf(m):
    a = cv2.distanceTransform((m < 128).astype(np.uint8), cv2.DIST_L2, 5)
    b = cv2.distanceTransform((m >= 128).astype(np.uint8), cv2.DIST_L2, 5)
    return (a - b).astype(np.float32)

def smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)

# ---------------------------------------------------------------- geometry (base units)
BODY = [(24,300),(36,236),(78,184),(150,158),(245,157),(350,182),(470,197),(585,188),(690,174),(775,178),
        (850,208),(925,244),(1000,262),(1050,274),(960,296),(890,322),(815,362),(720,398),(610,416),
        (500,414),(400,420),(300,442),(200,450),(110,430),(50,378)]
HOLE = [(78,298),(100,242),(154,212),(240,209),(350,230),(470,241),(590,232),(690,223),(775,228),
        (850,254),(925,275),(1030,281),(1085,282),(980,289),(900,299),(830,323),(745,353),(630,371),
        (500,366),(390,373),(290,394),(190,398),(122,382),(86,348)]
# poured streaks: (path, radius at each control point, blend radius)
STREAKS = [
    ([(560,200),(700,178),(815,192),(920,224),(1040,232),(1130,228),(1196,218)], [6,13,18,13,8,4,0.3], 16),
    ([(760,215),(880,255),(990,272),(1100,272),(1198,277)], [14,22,14,6,0.3], 20),
    ([(720,392),(850,348),(950,318),(1050,309),(1165,314)], [16,17,11,5,0.3], 18),
    ([(600,405),(760,400),(880,366),(975,354),(1075,357)], [10,12,8,3.5,0.3], 12),
    ([(820,196),(900,190),(985,196),(1060,188)], [2,7,3,0.3], 9),
    ([(905,300),(1000,292),(1090,296),(1195,292)], [8,6,3,0.3], 6),
    # small back-flicks on the round end
    ([(150,170),(100,166),(62,170),(20,170)], [12,6,3,0.3], 20),
    ([(110,424),(64,436),(36,452),(8,456)], [17,10,4,0.3], 18),
]
DRIPS = [
    ([(520,404),(548,416),(556,440),(557,458),(558,467)], [15,9,4.2,4.0,7.5], 16),
    ([(640,402),(658,414),(663,430),(664,438)], [11,6,3.0,4.6], 12),
    ([(468,408),(486,415),(489,428)], [8,5,3.6], 10),
]
# thin openings that split the pour into separate tongues
SLITS = [
    ([(880,239),(940,247),(1000,250),(1075,249),(1140,244)], [0.2,1.4,3.6,2.6,0.2]),
    ([(848,345),(900,338),(960,333),(1015,331),(1090,335)], [0.2,1.3,3.6,2.6,0.2]),
    ([(360,418),(430,403),(500,397),(560,398)], [0.2,2.2,3.0,0.2]),
]

def build(S):
    c = Canvas(S)
    d = sdf(c.poly(spline(BODY)))
    for path, rad, k in STREAKS + DRIPS:
        d = smin(d, sdf(c.stroke(path, rad)), k * S)
    hole = sdf(c.poly(spline(HOLE)))
    # a heavier pour on the round end and along the top
    xs = np.arange(c.W, dtype=np.float32)[None, :] / S
    d = d - S * (2.5 + 5.0 * np.clip((520 - xs) / 420, 0, 1))
    # hand-poured wobble of both edges
    rng = np.random.default_rng(7)
    def wob(cell, amp):
        g = rng.standard_normal((int(c.h / cell) + 3, int(c.w / cell) + 3)).astype(np.float32)
        return cv2.resize(g, (c.W, c.H), interpolation=cv2.INTER_CUBIC) * amp * S
    d = d + wob(46, 1.3)
    hole = hole + wob(60, 1.6)
    outer = d < 0
    rim = outer & (hole >= 0)
    for path, rad in SLITS:
        rim &= c.stroke(path, rad) < 128
    return c, (rim * 255).astype(np.uint8), ((hole < 0) * 255).astype(np.uint8)

if __name__ == "__main__":
    S, out = float(sys.argv[1]), sys.argv[2]
    c, rim, hole = build(S)
    rim.tofile(out + "/shape.bin"); hole.tofile(out + "/hole.bin")
    open(out + "/meta.txt", "w").write("%d %d %g\n" % (c.W, c.H, S))
    cv2.imwrite(out + "/shape.png", np.where(rim > 0, 220, np.where(hole > 0, 70, 0)).astype(np.uint8))
