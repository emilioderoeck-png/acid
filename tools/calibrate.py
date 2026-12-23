#!/usr/bin/env python3
"""Balances the loudness of the factory presets: renders every preset of tools/presets/*.txt offline (tools/preset_check.cpp), stores the
volumes in tools/presets/volumes.tsv and rebuilds Source/DSP/SynthPresetData.h.
    python3 tools/calibrate.py"""
import glob, os, subprocess, sys
T = os.path.dirname(os.path.abspath(__file__))
exe = "/tmp/preset_check"
subprocess.check_call(["g++", "-std=c++17", "-O2", "-I" + os.path.join(T, "..", "Source", "DSP"), os.path.join(T, "preset_check.cpp"), "-o", exe])
rows = ""
for f in sorted(glob.glob(os.path.join(T, "presets", "*.txt"))):
    part = "/tmp/" + os.path.basename(f) + ".tsv"
    out = subprocess.run([exe, f, part], capture_output=True, text=True)
    print(out.stdout)
    if out.returncode: sys.exit("fix the ERROR lines above first")
    rows += open(part).read()
open(os.path.join(T, "presets", "volumes.tsv"), "w").write(rows)
subprocess.check_call([sys.executable, os.path.join(T, "build_presets.py")])
