#!/usr/bin/env python3
"""Balances the loudness of the factory presets: renders every preset offline (tests/test_engine.cpp, 'levels' mode) and rewrites
the volumes in tools/gen_presets.py's output so each category sits at its target level. Run from the repository root:
    python3 tools/calibrate.py"""
import subprocess, os, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
TARGET = {"ACID": .13, "BASS": .13, "LEAD": .12, "PAD": .10, "AMBIENT": .09, "PLUCK": .11, "KEYS": .11, "STAB": .12, "SEQ": .12, "PERC": .12, "FX": .11}
vols = {}
tsv = "/tmp/preset_volumes.tsv"
if os.path.exists(tsv): os.remove(tsv)
for rnd in range(4):
    subprocess.check_call([sys.executable, os.path.join(ROOT, "tools", "gen_presets.py")] + ([tsv] if vols else []), stdout=subprocess.DEVNULL)
    subprocess.check_call(["g++", "-std=c++17", "-O2", "-I" + os.path.join(ROOT, "Source", "DSP"), "-o", "/tmp/cal_engine", os.path.join(ROOT, "tests", "test_engine.cpp")])
    out = subprocess.run(["/tmp/cal_engine", "/tmp/lv", "levels"], capture_output=True, text=True).stdout
    worst = 0
    for ln in out.splitlines():
        f = ln.split("\t")
        if len(f) != 4 or f[0].startswith("INIT"): continue
        key, level, cur = f[0], float(f[1]), float(f[3])
        tgt = TARGET[key.split("/")[0]]
        if level < 1e-4: level = 1e-4
        new = min(1.0, max(0.02, cur * tgt / level))
        worst = max(worst, abs(level / tgt - 1))
        vols[key] = new
    with open(tsv, "w") as fh:
        for k, v in vols.items(): fh.write(f"{k}\t{v:.4f}\n")
    print("round", rnd, "worst deviation before this round's fix: %.0f%%" % (worst * 100))
# presets that cannot be brought to the target (a filter that removes the whole sound, runaway feedback) are left out of the bank
gen = [sys.executable, os.path.join(ROOT, "tools", "gen_presets.py"), tsv]
subprocess.check_call(gen, stdout=subprocess.DEVNULL)
subprocess.check_call(["g++", "-std=c++17", "-O2", "-I" + os.path.join(ROOT, "Source", "DSP"), "-o", "/tmp/cal_engine", os.path.join(ROOT, "tests", "test_engine.cpp")])
out = subprocess.run(["/tmp/cal_engine", "/tmp/lv", "levels"], capture_output=True, text=True).stdout
drop = []
for ln in out.splitlines():
    f = ln.split("\t")
    if len(f) != 4 or f[0].startswith("INIT"): continue
    r = float(f[1]) / TARGET[f[0].split("/")[0]]
    if r < 0.75 or r > 1.3: drop.append(f[0])
open("/tmp/preset_drop.txt", "w").write("\n".join(drop))
print("dropping", len(drop), "presets that cannot be balanced:", ", ".join(drop[:12]), "...")
subprocess.check_call(gen + ["/tmp/preset_drop.txt"])
