#!/usr/bin/env python3
"""Packs the eight heads other than KRAKEN into Source/UI/Look/art/<name>.chr.

Input: the rendered frames cN_KK_J.npz (key light K and rim light R in steps of 1/150, material m, coverage a; 560 x 210,
16 sway phases x mouth shut/open). What differs between characters is data: threshold, brightness per theme and per
material, colours, how the eyes are drawn and what moves. One renderer reads all of them.

    python3 tools/pack_six.py <folder with the npz frames> <output folder>
"""
import os, sys
import numpy as np, cv2
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pack_character import write, u8

# file number: name, colours (C D P S), threshold, name height, eyes, movement, mouth (source px, for drool)
CH = {0: ("SKRIM", "BEFF3C 2B3D08 ECFABE FF5A1F", .30, 58, "auto", "", None),
      1: ("LUNA", "5876FF 151F5C D6E0FF FF5A5F", .36, 70, "auto", "", None),
      3: ("STATIC", "19CDE4 06343B CFF7FC FF4F9E", .36, 56, "bars", "slices", None),
      4: ("MAW", "FF7D1F 4A1F03 FFE3C4 B9FF45", .36, 70, "auto", "drool", None),
      5: ("RAZOR", "FF3D8F 4B0A28 FFD5E5 3BE6EE", .33, 58, "none", "visor", None),
      6: ("AGENT", "9FADB8 20272D E6EDF2 FF3546", .30, 58, "auto", "still", None),
      7: ("MEGALODON", "9A62FF 270D54 E8DCFF 6BFF9A", .34, 44, "auto", "drift", None),
      8: ("OUROBOROS", "17C877 05331F CFFBE2 FF5A34", .36, 44, "auto", "slow", None)}
THEME_LIGHT = {3: .78, 7: .92, 5: .92}
MATERIAL_LIGHT = {4: .42, 5: 1.18, 2: 1.35, 9: .98, 3: 1.0, 10: .72, 11: 0.0}

def mouth_of(src, n):
    """where drool hangs from: the lowest middle point of the shut mouth's dark inside (material 11), or of the head"""
    m = np.load(f"{src}/c{n}_00_0.npz")["m"]
    ys, xs = np.nonzero(m == 11)
    if len(ys) == 0: ys, xs = np.nonzero(m > 0)
    return float(np.median(xs)), float(ys.max())

def soft(a, sigma=.7):
    """rounds the stair steps of a mask before the renderer stretches it (it sharpens the edge again)"""
    return cv2.GaussianBlur(np.asarray(a, np.float32), (0, 0), sigma)

def pack(src, out, n):
    name, colours, th, name_h, eyes, move, _ = CH[n]
    raw = []
    for k in range(16):
        for j in (0, 1):
            z = np.load(f"{src}/c{n}_{k:02d}_{j}.npz")
            raw.append((z["K"].astype(np.float32) / 150.0, z["R"].astype(np.float32) / 150.0, z["m"], z["a"] > 127))
    poses, extra = [], []
    used = {"glass": any((p[2] == 7).any() for p in raw),
            "solid": any((p[2] == 12).any() or (eyes == "none" and (p[2] == 6).any()) for p in raw),
            "engraved": any((p[2] == 8).any() for p in raw)}
    for K, R, m, cov in raw:
        light = np.full(m.shape, THEME_LIGHT.get(n, 1.0), np.float32)
        for mat, v in MATERIAL_LIGHT.items(): light[m == mat] = v
        K8 = (u8(soft(K * light, .5) * 150.0).astype(np.int32) + 2) // 4 * 4
        R = R * np.where(m == 11, 0.0, np.where(m == 4, .75, 1.0)).astype(np.float32)
        R8 = u8(np.clip((soft(R, .5) - .62) * 4.0 + .5, 0, 1) * 255.0)
        M = u8(soft(cov) * 255.0)
        E = u8(soft((m == 6) & (eyes != "none")) * 255.0)
        S = u8(soft(cv2.dilate(cov.astype(np.uint8), cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (5, 5)))) * 255.0)
        K8 = u8(K8); K8[S == 0] = 0; R8[S == 0] = 0
        planes = [K8, R8, M, E, S]
        if used["glass"]:       # coverage, and the broad diagonal bars of glare measured across the glass itself
            g = m == 7
            band = np.zeros(m.shape, bool)
            if g.any():
                ys, xs = np.nonzero(g)
                yy, xx = np.mgrid[0:m.shape[0], 0:m.shape[1]].astype(np.float32)
                u = (xx - xs.min()) / (xs.max() - xs.min() + 1); v = (yy - ys.min()) / (ys.max() - ys.min() + 1)
                q = (u * 2.0 + v * .55) % 1
                band = (q < .26) | ((q > .36) & (q < .44))
            planes += [u8(soft(g) * 255.0), u8(band * 255.0)]
        if used["solid"]:
            planes.append(u8(soft((m == 12) | ((eyes == "none") & (m == 6))) * 255.0))
        if used["engraved"]:
            planes.append(u8(soft(m == 8) * 255.0))
        poses.append(planes)
    c, d, p, s = colours.split()
    extra = (["glass", "band"] if used["glass"] else []) + (["solid"] if used["solid"] else []) + (["engraved"] if used["engraved"] else [])
    header = dict(name=name, c=c, d=d, p=p, s=s, w=560, h=210, phases=16, mouths=2, dst="360 -10 1468 550",
                  th=th, hi=".74", rimwidth=".05", hat=".06 .04 .09", behind="0 980", shade="146.25 270 10", sky="541 118",
                  nameheight=name_h, eyes=eyes, eyescale=1, extra=" ".join(extra),
                  glass="scan" if name == "STATIC" else "bars", move=move)
    if move == "drool": header["mouth"] = "%.1f %.1f" % mouth_of(src, n)
    write(f"{out}/{name.lower()}.chr", header, poses)

if __name__ == "__main__":
    for n in CH:
        pack(sys.argv[1], sys.argv[2], n)
