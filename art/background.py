"""Assets/background.png (2400x1520): ground, the VISOR wordmark (drawn in typeface.py), the visor's shadow."""
import os, sys, numpy as np, cv2
HERE = os.path.dirname(os.path.abspath(__file__)); A = HERE + "/../Assets"
sys.path.insert(0, HERE); sys.dont_write_bytecode = True
import typeface
S, SS = 2, 4                                   # output scale, letter supersample
W, H = 1200 * S, 1520
LX, LY, LH = 30, 28, 162                        # wordmark left, top, cap height

m = np.zeros((H * SS, W * SS), np.uint8)
letters, units = typeface.wordmark()
SCALE = LH / 700.0
for contours in letters:
    one = np.zeros_like(m)
    for c in contours:                       # even-odd within a letter: the slits stay open
        pts = np.array(typeface.flatten(c, 40))
        pts = np.stack([LX + pts[:, 0] * SCALE, LY + LH - pts[:, 1] * SCALE], 1)
        layer = np.zeros_like(m)
        cv2.fillPoly(layer, [np.round(pts * S * SS * 16).astype(np.int32)], 255, cv2.LINE_8, 4)
        one ^= layer
    m |= one
END = int(LX + units * SCALE)
m = cv2.resize(m, (W, H), interpolation=cv2.INTER_AREA).astype(np.float32) / 255

# ---------------------------------------------------------------- the drag
rng = np.random.default_rng(11)
ink = m

# ---------------------------------------------------------------- colour
ys = np.arange(H, dtype=np.float32)[:, None] / S
ground = np.ones((H, W, 3), np.float32) * np.array([0x0F, 0x0E, 0x0D], np.float32) / 255   # BGR #0D0E0F
lv = np.clip((ys - LY) / LH, 0, 1)
silver = (np.array([0xF5, 0xF5, 0xF4], np.float32) * (1 - lv[..., None]) + np.array([0xCB, 0xC9, 0xC6], np.float32) * lv[..., None]) / 255
silver = silver * np.ones((H, W, 1), np.float32)
ink_t = ink
img = ground * (1 - ink_t[..., None]) + silver * ink_t[..., None]

# ---------------------------------------------------------------- the visor floats in front: its shadow
rim = cv2.imread(A + "/rim.png", -1)
if rim is not None:
    a = np.zeros((H, W), np.float32)
    ry = 134 * S
    a[ry:ry + rim.shape[0], 0:rim.shape[1]] = rim[..., 3] / 255.0
    body = cv2.morphologyEx((a > 0.4).astype(np.float32), cv2.MORPH_CLOSE, np.ones((5, 5)))
    near = cv2.GaussianBlur(np.roll(body, -2 * S, 0), (0, 0), 4.5 * S)
    wide = cv2.GaussianBlur(np.roll(body, 8 * S, 0), (0, 0), 20 * S)
    img *= (1 - np.clip(near * 1.1 + wide * 0.35, 0, 0.88))[..., None]

img += (rng.random((H, W)).astype(np.float32) - 0.5)[..., None] / 255 * 1.6    # dither against banding
cv2.imwrite(A + "/background.png", np.clip(img * 255 + 0.5, 0, 255).astype(np.uint8), [cv2.IMWRITE_PNG_COMPRESSION, 9])
print("wordmark spans x %d..%d, y %d..%d" % (LX, END, LY, LY + LH))
