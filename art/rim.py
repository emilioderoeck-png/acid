"""Assembles Assets/rim.png, hole_mask.png, rim_glow.png (crop rect in shape.CROP, stored at 2x).
usage: rim.py [S]   S = internal supersample (4 final, 2 draft)"""
import os, subprocess, sys, numpy as np, cv2
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import shape
B, A = HERE + "/build", HERE + "/../Assets"
S = float(sys.argv[1]) if len(sys.argv) > 1 else 4
os.makedirs(B, exist_ok=True)
c, rim, hole = shape.build(S)
# round off pixel stair-steps of the outline
rim = ((cv2.GaussianBlur(rim, (0, 0), 0.55 * S) > 127) * 255).astype(np.uint8)
# needle-thin ends shade into beads: trim them, the motion smear carries the point on
x0 = int(940 * S)
rim[:, x0:] = cv2.morphologyEx(rim[:, x0:], cv2.MORPH_OPEN, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (int(3.2 * S) | 1,) * 2))
rim.tofile(B + "/shape.bin")
subprocess.run([B + "/chrome", str(c.W), str(c.H), str(S), B + "/shape.bin", B + "/rgb.bin"], check=True)
rgb = np.fromfile(B + "/rgb.bin", np.uint8).reshape(c.H, c.W, 3).astype(np.float32) / 255

W2, H2 = int(c.w * 2), int(c.h * 2)
down = lambda a: cv2.resize(a, (W2, H2), interpolation=cv2.INTER_AREA)
alpha = down(rim.astype(np.float32) / 255)
prem = down(rgb * (rim[..., None] / 255.0).astype(np.float32))
col = np.clip(prem / np.maximum(alpha, 1e-4)[..., None], 0, 1)
# crisp it back up after the area filter
blur = cv2.GaussianBlur(prem, (0, 0), 1.3); blur_a = cv2.GaussianBlur(alpha, (0, 0), 1.3)
col = np.clip(col + 0.30 * (col - blur / np.maximum(blur_a, 1e-4)[..., None]) * np.clip(blur_a * 2 - 1, 0, 1)[..., None], 0, 1)

# motion smear: the pour drags to the right past x = 850
xs = np.arange(W2) / 2 + c.x
ramp = np.clip((xs - 860) / 240, 0, 1).astype(np.float32)
def drag(a, n):
    k = np.zeros((1, 2 * n + 1), np.float32); k[0, n:] = np.linspace(1, 0, n + 1)[::-1]  # trail to the right
    k = k[:, ::-1] if False else k
    k /= k.sum()
    return cv2.filter2D(a, -1, k, anchor=(2 * n, 0), borderType=cv2.BORDER_CONSTANT)
rng = np.random.default_rng(3)
rows = cv2.GaussianBlur(rng.standard_normal((H2, 1)).astype(np.float32), (1, 0), 0.1, sigmaY=1.6)
rows = np.clip(0.75 + rows * 1.1, 0, 1.25)
sa = drag(alpha, 70); sp = drag(col * alpha[..., None], 70)
ta = np.clip(sa * 1.5 * rows * ramp[None, :], 0, 1) * 0.85
tc = sp / np.maximum(sa, 1e-4)[..., None]
out_a = alpha + ta * (1 - alpha)
out_c = (col * alpha[..., None] + tc * (ta * (1 - alpha))[..., None]) / np.maximum(out_a, 1e-4)[..., None]

# ---- inside the lens: glass depth and reflections (lives in rim.png so it covers the fluid)
h2 = down(hole.astype(np.float32) / 255)
in_hole = (h2 > 0.5).astype(np.uint8)
dist = cv2.distanceTransform(((in_hole > 0) & (alpha < 0.5)).astype(np.uint8), cv2.DIST_L2, 5) / 2  # base units from rim
ys = np.arange(H2)[:, None] / 2 + c.y
shade = np.exp(-dist / 8) * 0.80 + np.exp(-dist / 26) * 0.28
top_bias = np.exp(-cv2.distanceTransform(in_hole, cv2.DIST_L2, 5) / 2 / 30)
ys_in = in_hole.astype(np.float32)
above = np.roll(ys_in, int(26 * 2), axis=0)                  # hole shifted down: its missing band = under the top lip
shade += cv2.GaussianBlur((ys_in * (1 - above)), (0, 0), 14) * 0.40
sh_a = np.clip(shade, 0, 0.9) * h2
# two long curved reflections on the glass
def arc(pts, radii, soft):
    m = c.stroke(pts, radii)
    m = cv2.resize(m, (W2, H2), interpolation=cv2.INTER_AREA).astype(np.float32) / 255
    return cv2.GaussianBlur(m, (0, 0), soft) if soft else m
# one broad soft window reflection on the upper left of the glass
gl = arc([(108,268),(135,236),(190,226),(290,240),(380,250)], [2,14,16,10,1], 13.0) * 0.15
gl = np.clip(gl, 0, 1) * h2
# compose: chrome over (gloss over shadow)
ia = sh_a.copy(); ic = np.zeros((H2, W2, 3), np.float32) + np.array([0.025, 0.018, 0.012], np.float32)  # BGR-neutral dark
na = gl + ia * (1 - gl)
ic = (np.ones(3, np.float32) * gl[..., None] + ic * (ia * (1 - gl))[..., None]) / np.maximum(na, 1e-4)[..., None]
fa = out_a + na * (1 - out_a)
fc = (out_c * out_a[..., None] + ic[..., ::-1] * (na * (1 - out_a))[..., None]) / np.maximum(fa, 1e-4)[..., None]

def save(path, rgb_, a):
    rgba = np.dstack([rgb_[..., ::-1], a])
    cv2.imwrite(path, np.clip(rgba * 255 + 0.5, 0, 255).astype(np.uint8), [cv2.IMWRITE_PNG_COMPRESSION, 9])
save(A + "/rim.png", fc, fa)

# hole mask: reaches a little under the rim so no gap can show
m = cv2.dilate((h2 * 255).astype(np.uint8), cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (13, 13)))
m = cv2.GaussianBlur(m, (0, 0), 2.0).astype(np.float32) / 255
# never leak outside the silhouette (thin parts of the pour near the tip)
body = ((alpha > 0.5) | (h2 > 0.5)).astype(np.float32)
m *= cv2.GaussianBlur(cv2.erode(body, np.ones((3, 3))), (0, 0), 1.0)
save(A + "/hole_mask.png", np.ones((H2, W2, 3), np.float32), m)

# heat caught by the inner lip: the plugin fades this in with level (white; tinted by the plugin)
lum = cv2.cvtColor(col.astype(np.float32), cv2.COLOR_RGB2GRAY)
dh = cv2.distanceTransform((h2 < 0.5).astype(np.uint8), cv2.DIST_L2, 5) / 2
gw = np.exp(-dh / 9) * alpha * (0.25 + 0.75 * lum)
grad = np.clip((xs - 90) / 900, 0, 1)[None, :, None]
pink = np.array([0xF0, 0x46, 0x7E]) / 255; orng = np.array([0xFF, 0x9A, 0x3C]) / 255
tint = (pink * (1 - grad) + orng * grad).astype(np.float32) * np.ones((H2, 1, 1), np.float32)
save(A + "/rim_glow.png", tint, np.clip(gw * 0.75, 0, 1))
