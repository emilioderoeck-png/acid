#!/usr/bin/env python3
"""Packs a character's tone maps into the data file the plugin reads (Source/UI/Look/art/<name>.chr).

A .chr file is a short text header (colours, placement, thresholds) and one block per pose: five 8-bit planes
(tone, rim, mask, eye, outline), delta-coded along each row and zlib-compressed. A new character is a new file,
nothing in the code changes.

    python3 tools/pack_character.py <folder with fr/kNN_J.npz and a0.f, a1.f> <output folder>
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

def still(src, out, index, name, colours, th, hi, zoom, hx, sky_eye, name_h):
    a = np.fromfile(f"{src}/a{index}.f", np.float32).reshape(372, 1120, 4)
    W, H = 2240, 744
    a = cv2.resize(a, (W, H), interpolation=cv2.INTER_CUBIC)
    K = cv2.GaussianBlur(a[..., 0], (0, 0), 2.0)
    R = cv2.GaussianBlur(a[..., 1], (0, 0), 1.2)
    m = np.round(a[..., 2])
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    mask = (cv2.GaussianBlur((m > .5).astype(np.float32), (0, 0), 1.6) > .5).astype(np.float32)
    eye = (m == 6).astype(np.float32)
    if name == "LUNA":      # black glass in the goggles, one lit slit
        cy, cx = [v.mean() for v in np.nonzero(m == 6)]
        u = (xx - cx) * .94 + (yy - cy) * .34
        v = -(xx - cx) * .34 + (yy - cy) * .94
        glass = (np.abs(u / 88) ** 2.4 + np.abs(v / 47) ** 2.4) < 1
        ring = ((np.abs(u / 112) ** 2.4 + np.abs(v / 68) ** 2.4) < 1) & ~glass
        glint = (np.abs(u / 88) ** 2.4 + np.abs(v / 47) ** 2.4 < .72) & (np.abs(u + v * .6 + 44) < 9) & (v < 8)
        K = np.where(ring, 1.0, np.where(glass, 0.0, K))
        R = np.where(glass | ring, 0.0, R)
        K = np.where(glint, .6, K).astype(np.float32)
        eye = ((np.abs(u / 66) ** 2 + np.abs((v - 6) / 9.) ** 2) < 1).astype(np.float32)
    down = lambda q: cv2.resize(q.astype(np.float32), (1120, 372), interpolation=cv2.INTER_AREA)
    K8, R8 = tone(down(K), down(R))
    M = u8(down(mask) * 255)
    E = u8(down(eye) * 255)
    S = u8(down(cv2.dilate(mask, ellipse(19))) * 255)
    K8[S == 0] = 0
    R8[S == 0] = 0
    W0, H0 = 560 * zoom, 186 * zoom
    write(f"{out}/{name.lower()}.chr", dict(
        name=name, **colours, w=1120, h=372, phases=1, mouths=1,
        dst=f"{hx * 2} -4 {round(W0 * 2)} {round(H0 * 2)}", th=th, hi=hi, rimwidth=".04",
        behind="0 980", shade=f"{-2 + H0 * .55:.1f} {-2 + H0:.1f} 105",
        sky=f"{hx + sky_eye[0] * zoom:.1f} {-2 + sky_eye[1] * zoom:.1f}", nameheight=name_h,
        eyes="flat", eyescale=1), [[K8, R8, M, E, S]])

if __name__ == "__main__":
    src, out = sys.argv[1], sys.argv[2]
    kraken(src, out)
    still(src, out, 0, "SKRIM", dict(c="BEFF3C", d="2B3D08", p="ECFABE", s="FF5A1F"), ".27", ".72", 1.56, 206, (228, 89), 58)
    still(src, out, 1, "LUNA", dict(c="5876FF", d="151F5C", p="D6E0FF", s="FF5A5F"), ".44", ".80", 1.52, 226, (222, 86), 70)
