"""shots/type_specimen.png. usage: specimen.py [draft]"""
import os, sys
from PIL import Image, ImageDraw, ImageFont
HERE = os.path.dirname(os.path.abspath(__file__))
F = HERE + "/../Assets/VisorDisplay.ttf"
font = lambda s: ImageFont.truetype(F, s, layout_engine=ImageFont.Layout.RAQM)
BG, SIL = (13, 14, 15), (217, 219, 220)
PRESETS = ["Chrome Choir", "Talking Metal", "Steel Throat", "Night Drive", "Mirror Ball", "Low Voltage", "Two Machines", "Human Error",
           "Glass Android", "Slow Orbit", "Factory Line", "Soft Circuit", "Giant", "Pocket Robot", "Radio Ghost", "Almost Human"]
W = 2800
im = Image.new("RGB", (W, 5200), BG); d = ImageDraw.Draw(im)
y = 40
def line(text, size, x=60, fill=SIL, adv=1.28):
    global y
    d.text((x, y + size * 0.82), text, font=font(size), fill=fill, anchor="ls"); y += int(size * adv)
for s in ("ABCDEFGHIJ", "KLMNOPQRS", "TUVWXYZ &?!"): line(s, 170)
for s in ("abcdefghijklm", "nopqrstuvwxyz", "0123456789", "#.,-+/:%'&()!?"): line(s, 170)
line("Am F C G F#m7", 170); line("Bbmaj7 Csus4 D# Gmin9", 170)
y += 40
# names on silver bars, as the interface uses them
for i, p in enumerate(PRESETS):
    x = 60 if i % 2 == 0 else 1220
    d.polygon([(x, y), (x + 1090, y), (x + 1090, y + 60), (x + 1060, y + 90), (x, y + 90)], fill=SIL)
    d.text((x + 30, y + 67), "%02d  %s" % (i + 1, p), font=font(60), fill=BG, anchor="ls")
    if i % 2: y += 108
y += 30
line(" ".join("%02d" % i for i in range(1, 9)), 170); line(" ".join("%02d" % i for i in range(9, 17)), 170)
for size in (60, 28, 18):
    line("ABCDEFGHIJKLMNOPQRSTUVWXYZ", size)
    line("abcdefghijklmnopqrstuvwxyz 0123456789", size)
    line("Am F C G F#m7 Bbmaj7 Csus4   01 02 03 16   -12 dB  35%  +5.5", size)
    for k in range(0, 16, 6): line(", ".join(PRESETS[k:k + 6]), size)
    d.rectangle([40, y, W - 40, y + size * 1.7], fill=SIL)
    line("Chrome Choir  Talking Metal  Steel Throat  F#m7 Bbmaj7", size, fill=BG, adv=2.1)
im.crop((0, 0, W, y + 30)).save(HERE + "/../shots/type_specimen.png")
