#!/usr/bin/env python3
"""Packs the tall still heads of the character picker into Source/UI/Look/art/tall_<name>.chr.

Input: tallN.npy (640 x 840 floats: key light K, rim light R, material, coverage), N as the design numbers the heads.
Output: the same file format as the moving heads (one pose, 320 x 420), so the same code draws them.

    python3 tools/pack_tall.py <folder with the tall maps> <output folder>
"""
import os, sys
import numpy as np, cv2
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pack_character import write, u8
from pack_six import THEME_LIGHT, MATERIAL_LIGHT, soft

W, H = 320, 420
# design number: name, colours (C D P S), threshold, eyes
CH = {0: ("SKRIM", "BEFF3C 2B3D08 ECFABE FF5A1F", .30, "auto"),
      1: ("LUNA", "5876FF 151F5C D6E0FF FF5A5F", .36, "auto"),
      2: ("KRAKEN", "F0382B 4A0D08 FFD6CE A9EBC8", .33, "auto"),
      3: ("STATIC", "19CDE4 06343B CFF7FC FF4F9E", .36, "bars"),
      4: ("MAW", "FF7D1F 4A1F03 FFE3C4 B9FF45", .36, "auto"),
      5: ("RAZOR", "FF3D8F 4B0A28 FFD5E5 3BE6EE", .33, "none"),
      6: ("AGENT", "9FADB8 20272D E6EDF2 FF3546", .30, "auto"),
      7: ("MEGALODON", "9A62FF 270D54 E8DCFF 6BFF9A", .34, "auto"),
      8: ("OUROBOROS", "17C877 05331F CFFBE2 FF5A34", .36, "auto")}

def small(a):
    return cv2.resize(np.asarray(a, np.float32), (W, H), interpolation=cv2.INTER_AREA)

def pack(src, out, n):
    name, colours, th, eyes = CH[n]
    a = np.load(f"{src}/tall{n}.npy").astype(np.float32)
    m = np.round(a[..., 2]).astype(np.int32)
    cov = a[..., 3] > .5
    light = np.full(m.shape, THEME_LIGHT.get(n, 1.0), np.float32)
    for mat, v in MATERIAL_LIGHT.items(): light[m == mat] = v
    K8 = (u8(soft(small(a[..., 0] * light), .5) * 150.0).astype(np.int32) + 2) // 4 * 4
    R = a[..., 1] * np.where(m == 11, 0.0, np.where(m == 4, .75, 1.0)).astype(np.float32)
    R8 = u8(np.clip((soft(small(R), .5) - .62) * 4.0 + .5, 0, 1) * 255.0)
    mask = lambda q: u8(soft(small(q), .5) * 255.0)
    M = mask(cov)
    E = mask((m == 6) & (eyes != "none"))
    S = u8(soft(cv2.dilate(small(cov), cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (5, 5)))) * 255.0)
    K8 = u8(K8); K8[S == 0] = 0; R8[S == 0] = 0
    planes = [K8, R8, M, E, S]
    extra = []
    g = m == 7
    if g.any():
        band = np.zeros(m.shape, bool)
        ys, xs = np.nonzero(g)
        yy, xx = np.mgrid[0:m.shape[0], 0:m.shape[1]].astype(np.float32)
        u = (xx - xs.min()) / (xs.max() - xs.min() + 1); v = (yy - ys.min()) / (ys.max() - ys.min() + 1)
        q = (u * 2.0 + v * .55) % 1
        band = (q < .26) | ((q > .36) & (q < .44))
        planes += [mask(g), mask(band)]
        extra += ["glass", "band"]
    solid = (m == 12) | ((eyes == "none") & (m == 6))
    if solid.any():
        planes.append(mask(solid)); extra.append("solid")
    if (m == 8).any():
        planes.append(mask(m == 8)); extra.append("engraved")
    c, d, p, s = colours.split()
    header = dict(name=name, c=c, d=d, p=p, s=s, w=W, h=H, phases=1, mouths=1, dst="0 0 839 1101",
                  th=th, hi=".74", rimwidth=".05", hat=".06 .04 .09", behind="0 0", shade="0 1 255", sky="0 0",
                  nameheight=56, eyes=eyes, eyescale=1, extra=" ".join(extra),
                  glass="scan" if name == "STATIC" else "bars", move="still")
    write(f"{out}/tall_{name.lower()}.chr", header, [planes])

if __name__ == "__main__":
    for n in CH:
        pack(sys.argv[1], sys.argv[2], n)
