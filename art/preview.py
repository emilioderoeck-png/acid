"""Composites shots/hero_loud.png and hero_silent.png (2400x1520) the way the plugin will layer them."""
import os, subprocess, numpy as np, cv2
HERE = os.path.dirname(os.path.abspath(__file__)); A, B, SH = HERE + "/../Assets", HERE + "/build", HERE + "/../shots"
# base units
FLUID = (60, 199, 1040, 225)     # fluid area (x, y, w, h)
RIM = (0, 134)                   # rim.png / hole_mask.png / rim_glow.png origin
FW, FH = 968, 272
def balance(f, m):
    """share of each colour family among the visible fluid pixels"""
    px = f[m > 0.6]
    hsv = cv2.cvtColor(px[None].astype(np.float32), cv2.COLOR_BGR2HSV)[0]
    h, sat, v = hsv[:, 0], hsv[:, 1], hsv[:, 2]
    cls = {"pink": ((h > 290) | (h < 5)) & (v > .35), "coral/orange": (h >= 5) & (h < 38) & (v > .35),
           "yellow": (h >= 38) & (h < 65) & (v > .5), "blue/teal": (h > 160) & (h <= 260), "pale": (sat < .35) & (v > .7)}
    return " ".join("%s %d%%" % (k, round(100 * c.mean())) for k, c in cls.items())
def over(dst, rgb, a, x, y):
    h, w = a.shape
    r = dst[y:y+h, x:x+w]
    r[...] = r * (1 - a[..., None]) + rgb * a[..., None]
load = lambda n: cv2.imread(A + "/" + n, -1).astype(np.float32) / 255
bg, rim, mask, glow = load("background.png"), load("rim.png"), load("hole_mask.png")[..., 3], load("rim_glow.png")
for name, glow_amt, t in (("loud", 0.9, 7.3), ("silent", 0.0, 7.3), ("mid", 0.6, 9.1)):
    subprocess.run([B + "/fluid_dump", name, str(t), str(FW), str(FH), B + "/f.rgba"], check=True)
    f = np.fromfile(B + "/f.rgba", np.uint8).reshape(FH, FW, 4)[..., 2::-1].astype(np.float32) / 255
    fx, fy, fw, fh = FLUID
    f = cv2.resize(f, (fw * 2, fh * 2), interpolation=cv2.INTER_CUBIC).clip(0, 1)
    out = bg[..., :3].copy()
    print(name, balance(f, mask[(fy-RIM[1])*2:(fy-RIM[1]+fh)*2, (fx-RIM[0])*2:(fx-RIM[0]+fw)*2]))
    ox, oy = (fx - RIM[0]) * 2, (fy - RIM[1]) * 2
    m = mask[oy:oy+fh*2, ox:ox+fw*2]
    over(out, f, m, fx * 2, fy * 2)
    if glow_amt:   # bloom: the heat spills a little light onto what is around it
        layer = np.zeros_like(out); layer[fy*2:fy*2+fh*2, fx*2:fx*2+fw*2] = f * m[..., None]
        bloom = cv2.resize(cv2.GaussianBlur(cv2.resize(layer, (600, 380)), (0, 0), 9), (2400, 1520))
        out = 1 - (1 - out) * (1 - bloom * 0.28)
    over(out, rim[..., :3], rim[..., 3], RIM[0] * 2, RIM[1] * 2)
    if glow_amt:
        over(out, glow[..., :3], glow[..., 3] * glow_amt, RIM[0] * 2, RIM[1] * 2)
    cv2.imwrite(SH + "/hero_%s.png" % name, (out * 255 + 0.5).clip(0, 255).astype(np.uint8))
