#!/usr/bin/env python3
"""Packs a character's tone maps into the data file the plugin reads (Source/UI/Look/art/<name>.chr).

A .chr file is a short text header (colours, placement, thresholds) and one block per pose: five 8-bit planes
(tone, rim, mask, eye, outline), delta-coded along each row and zlib-compressed. A new character is a new file,
nothing in the code changes.

    python3 tools/pack_character.py <folder with fr/kNN_J.npz> <output folder>        (the other eight: pack_six.py)
"""
import struct, sys, zlib
import numpy as np, cv2

def delta(p):
    d = p.copy()
    d[:, 1:] = p[:, 1:] - p[:, :-1]
    return d

def write(path, header, poses):
    blob = bytearray(b"ACHR1\n")
    for k, v in header.items():
        blob += f"{k}={v}\n".encode()
    blob += b"\n"
    for planes in poses:
        z = zlib.compress(np.concatenate([delta(p) for p in planes]).tobytes(), 9)
        blob += struct.pack("<I", len(z)) + z
    open(path, "wb").write(blob)
    print(path, len(blob), "bytes,", len(poses), "poses")

def u8(a):
    return np.clip(np.round(a), 0, 255).astype(np.uint8)

def tone(K, R):      # tone in steps of 4/150 (compresses well), rim as a steep field around its threshold .66
    K8 = (u8(K * 150.0).astype(np.int32) + 2) // 4 * 4
    R8 = u8((np.clip((R - .66) * 4.0 + .5, 0, 1)) * 255.0)
    return u8(K8), R8

def ellipse(r):
    return cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (r, r))

def kraken(src, out):
    w, h = 560, 210
    poses = []
    for k in range(0, 32, 2):
        for j in (0, 1):
            z = np.load(f"{src}/fr/k{k:02d}_{j}.npz")
            K = z["K"].astype(np.float32) / 150.0
            R = z["R"].astype(np.float32) / 150.0
            m = z["m"]
            mask = (m > 0).astype(np.float32)
            down = lambda a: cv2.resize(a.astype(np.float32), (w, h), interpolation=cv2.INTER_AREA)
            K8, R8 = tone(down(K), down(R))
            M = u8(down(mask) * 255)
            E = u8(down((m == 6).astype(np.float32)) * 255)
            # the black outline: 6 px of the 2x window (1120 source px are 1468 of them)
            S = u8(down(cv2.dilate(mask, ellipse(10))) * 255)
            K8[S == 0] = 0
            R8[S == 0] = 0
            poses.append([K8, R8, M, E, S])
    write(f"{out}/kraken.chr", dict(
        name="KRAKEN", c="F0382B", d="4A0D08", p="FFD6CE", s="A9EBC8", w=w, h=h, phases=16, mouths=2,
        dst="360 -10 1468 550", th=".33", hi=".72", rimwidth=".05",
        behind="352 715", shade="160 268 0", sky="541 118", nameheight=56,
        eyes="ringed 466 208 634 208", eyescale=2), poses)

if __name__ == "__main__":
    src, out = sys.argv[1], sys.argv[2]
    kraken(src, out)
