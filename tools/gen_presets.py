#!/usr/bin/env python3
"""Writes Source/DSP/SynthPresetData.h: the ACIDsquared factory presets.

Every preset is built from a recipe (a sound-design template with sensible ranges) and a seeded random choice of waves,
filters, modulation and effects, so the same script always writes the same bank. Macro 1 is the CUTOFF in every preset,
macro 2 is a second, preset-specific macro; macros 3 and 4 stay free for the user.

    python3 tools/gen_presets.py [volumes.tsv [dropped.txt]]

volumes.tsv (written by the calibration step: see tools/calibrate.sh) holds "CATEGORY/NAME<TAB>volume"; presets found there
get that volume so that the whole bank sits at a similar loudness.
"""
import os, random, sys, re

HERE = os.path.dirname(os.path.abspath(__file__))
DSP = os.path.join(HERE, "..", "Source", "DSP")

# ----------------------------------------------------------------------------------------------- waves
exec(open(os.path.join(HERE, "gen_wavenames.py")).read().split("root = ")[0])      # FAMILIES
WAVES = ["SINE", "TRI", "SAW", "SQR"]
for _i, _g, _p, _n in FAMILIES:
    WAVES += [f"{_p} {k+1:02d}" for k in range(_n)]
WAVESET = set(WAVES)

def W(prefix, lo, hi=None):
    """names of one family, variants lo..hi (1-based)"""
    hi = hi or lo
    out = [f"{prefix} {k:02d}" for k in range(lo, hi + 1)]
    for o in out:
        assert o in WAVESET, o
    return out

def wv(name):
    return name.replace(" ", "_")

# ----------------------------------------------------------------------------------------------- helpers
class Maker:
    def __init__(self, cat, seed):
        self.cat = cat
        self.rng = random.Random(seed)
        self.used = set()
        self.lines = []

    def r(self, a, b, nd=2):
        v = self.rng.uniform(a, b)
        return round(v, nd) if nd else int(round(v))

    def c(self, seq):
        return self.rng.choice(list(seq))

    def chance(self, p):
        return self.rng.random() < p

    def name(self, pool):
        for _ in range(200):
            n = self.c(pool)
            if n not in self.used:
                self.used.add(n)
                return n
        raise RuntimeError("out of names in " + self.cat)

    def add(self, name, pat, params, m1, m2):
        """m1, m2 = (macro name, 'TARGET:amt,TARGET:amt')"""
        # every macro has to do something audible in this preset
        if m2[0] == "GRIT" and params.get("dtype", "SOFT") == "OFF": params["dtype"] = "SOFT"
        if m2[0] == "GRIT" and "ddrive" not in params: params["ddrive"] = 0.08
        if m2[0] in ("WIDTH", "SHIMMER") and params.get("unison", 1) < 3: params["unison"] = 3
        if m1[0] in ("CUTOFF", "SWEEP"): m1 = (m1[0], "CUTOFF:0.8,RESO:0.25")
        # a filter that is already wide open leaves the cutoff macro nothing to do: pull every high cutoff down
        # (in knob travel, 0.3 skew: 0.55 and below stay as they are, 1.0 lands at about 3 kHz)
        if params.get("cutoff") is not None and name != "ELECTRO DROP":      # (that one cannot be loudness-balanced when darker)
            n = ((float(params["cutoff"]) - 40.0) / 11960.0) ** 0.3 if params["cutoff"] > 40 else 0.0
            if n > 0.55:
                n = 0.55 + 0.12 * (n - 0.55) / 0.45
                params["cutoff"] = int(round(40.0 + 11960.0 * n ** (1.0 / 0.3)))
        # macros have to change the sound drastically: roughly double every amount (resonance is capped so it cannot scream)
        def boost(spec):
            out = []
            for tok in spec.split(","):
                tgt, amt = tok.split(":")
                a = float(amt)
                b = min(1.0, 2.0 * abs(a) + 0.08)
                if tgt == "RESO": b = min(b, 0.3)
                out.append(f"{tgt}:{round(b if a >= 0 else -b, 2)}")
            return ",".join(out)
        m1 = (m1[0], boost(m1[1])); m2 = (m2[0], boost(m2[1]))
        body = " ".join(f"{k}={v}" for k, v in params.items() if v is not None)
        line = f"{self.cat}/{name}/{pat}/{body} m1name={m1[0]} m1={m1[1]} m2name={m2[0]} m2={m2[1]}"
        self.lines.append(line)

def fx(p, slot, kind, mix, a, b, c):
    p[f"fx{slot}type"] = kind
    p[f"fx{slot}mix"] = mix
    p[f"fx{slot}p1"], p[f"fx{slot}p2"], p[f"fx{slot}p3"] = a, b, c

def reverb(p, slot, mix, size, damp=0.5, width=1.0):
    fx(p, slot, "REVERB", mix, size, damp, width)

def chorus(p, slot, mix, rate=0.2, depth=0.45, spread=0.5):
    fx(p, slot, "CHORUS", mix, rate, depth, spread)

LP_SOFT = ["LP24", "LP12", "LP18_303", "LP36", "LP_MS20"]
M1_CUT = lambda amt=0.4, reso=None: ("CUTOFF", f"CUTOFF:{amt}" + (f",RESO:{reso}" if reso else ""))

# ----------------------------------------------------------------------------------------------- ACID
def acid_bank():
    m = Maker("ACID", 11)
    adj = ["RUBBER", "WET", "DIRTY", "TOXIC", "LIQUID", "ELASTIC", "NEON", "RUSTED", "ACID", "FUNKY", "VELVET", "SPITTING", "CHROME", "SLIMY", "TWISTED",
           "BURNING", "SULPHUR", "MELTED", "ELECTRIC", "SMOKY", "HOLLOW", "JUMPY", "WARPED", "GLASSY", "MURKY", "BUZZING", "FROZEN", "GOLDEN", "SOUR", "SHARP"]
    noun = ["SQUELCH", "RUBBER", "LINE", "TRAIN", "BITE", "SPINE", "DRIP", "WORM", "CRAWL", "HOUSE", "TONGUE", "PIPE", "JACK", "GROOVE", "ZAP", "WARP", "TAP", "SLIDE", "BUBBLE", "BOUNCE"]
    pool = [f"{a} {n}" for a in adj for n in noun]
    m.rng.shuffle(pool)
    waves = ["SAW", "SAW", "SAW", "SQR"] + W("PULSE", 6, 12) + W("SOFT SAW", 5, 12) + W("RES SAW", 1, 6) + W("TWIN PULSE", 1, 8) + W("PD SAW", 3, 10) + W("OCT STACK", 1, 8) + W("SYNC SAW", 2, 8)
    for i in range(52):
        p = {}
        p["o1wave"] = wv(m.c(waves))
        if m.chance(0.45):
            p["o2wave"] = wv(m.c(["SAW", "SQR", "TRI"] + W("PULSE", 6, 12)))
            p["o2level"] = m.r(0.25, 0.6)
            p["o2oct"] = m.c([-1, -1, 0])
            p["o2fine"] = m.r(-14, 14, 0)
        p["o1pw"] = m.r(0.35, 0.65)
        p["ftype"] = m.c(["LP18_303"] * 4 + ["LP24", "LP24", "LP_MS20", "LP12", "BP12", "LP36"])
        p["cutoff"] = m.r(260, 700, 0)
        p["resonance"] = m.r(0.55, 0.85)
        p["envamt"] = m.r(0.45, 0.9)
        p["fenvd"] = m.r(0.14, 0.42)
        p["accent"] = m.r(0.55, 1.0)
        if m.chance(0.35): p["glide"] = m.r(40, 160, 0)
        p["aenvr"] = m.r(0.03, 0.12)
        p["dtype"] = m.c(["SOFT", "SOFT", "TUBE", "OFF", "HARD"])
        p["ddrive"] = m.r(0.04, 0.16)
        if m.chance(0.5):
            p["f2type"] = m.c(["PHASER_4", "PHASER_8", "VOWEL", "COMB_+", "FLANGE_+", "NOTCH_2", "BP12"])
            p["f2cutoff"] = m.r(500, 2200, 0); p["f2reso"] = m.r(0.3, 0.65); p["f2env"] = m.r(0.1, 0.6)
            p["f2mix"] = m.r(0.25, 0.6); p["f2route"] = m.c(["SERIAL", "PARALLEL"])
        # movement: one LFO always on the cutoff or warp, the other drifts something else
        p["l1shape"] = m.c(["TRI", "SINE", "S&H", "SAW"]); p["l1dest"] = m.c(["CUTOFF", "CUTOFF", "PW", "RESO"])
        p["l1rate"] = m.r(0.15, 5); p["l1depth"] = m.r(0.1, 0.32)
        p["l2shape"] = "SINE"; p["l2dest"] = m.c(["PW", "PITCH", "CUTOFF", "DRIVE"]); p["l2rate"] = m.r(0.08, 0.7); p["l2depth"] = 0.03 if p["l2dest"] == "PITCH" else m.r(0.1, 0.3)
        if m.chance(0.5):
            p["dlymix"] = m.r(0.12, 0.3); p["dlytime"] = m.c(["1/8D", "1/8", "1/4"]); p["dlyfb"] = m.r(0.3, 0.5); p["dlytone"] = m.r(0.35, 0.6)
        k = m.c(["TAPE", "CHORUS", "REVERB", "DUB_ECHO", "PHASER", "LO-FI", "COMPRESS", "WIDENER"])
        if k == "TAPE": fx(p, 1, "TAPE", m.r(0.2, 0.45), 0.3, 0.3, 0.5)
        elif k == "CHORUS": chorus(p, 1, m.r(0.15, 0.3))
        elif k == "REVERB": reverb(p, 1, m.r(0.1, 0.22), m.r(0.3, 0.6), 0.55)
        elif k == "DUB_ECHO": fx(p, 1, "DUB_ECHO", m.r(0.2, 0.4), 0.35, 0.5, 0.5)
        elif k == "PHASER": fx(p, 1, "PHASER", m.r(0.2, 0.4), 0.15, 0.55, 0.4)
        elif k == "LO-FI": fx(p, 1, "LO-FI", m.r(0.2, 0.4), 0.5, 0.25, 0.3)
        elif k == "COMPRESS": fx(p, 1, "COMPRESS", 1.0, 0.5, 0.45, 0.3)
        else: fx(p, 1, "WIDENER", 0.5, 0.6, 0.3, 0.5)
        p["seqon"] = 1 if i % 3 == 0 else None
        p["seqgate"] = m.r(0.4, 0.7); p["seqswing"] = m.c([0, 0, 0.12, 0.25])
        if m.chance(0.5): p["seqbars"] = m.c([1, 2]); p["seqevolve"] = m.r(0.1, 0.35)
        p["volume"] = 0.3
        m2 = m.c([("ZAP", "ENV_AMT:0.3,F.DEC:0.25"), ("SQUEAL", "RESO:0.2,ACCENT:0.2"), ("WOBBLE", "L1_DEPTH:0.5,L1_RATE:0.3"), ("GRIT", "DRIVE:0.35,DIST_MIX:0.2"), ("ECHO", "DLY_MIX:0.35,DLY_FB:0.2")])
        m.add(m.name(pool), m.rng.randrange(24), p, ("CUTOFF", "CUTOFF:0.5,RESO:0.12"), m2)
    return m.lines

# ----------------------------------------------------------------------------------------------- BASS
def bass_bank():
    m = Maker("BASS", 22)
    adj = ["DEEP", "FAT", "ROUND", "WARM", "HEAVY", "GRITTY", "SMOOTH", "DUSTY", "RUBBER", "STONE", "IRON", "VELVET", "HOLLOW", "WIDE", "TIGHT", "LAZY", "BIG", "MEAN", "SOFT", "DARK",
           "OILY", "CONCRETE", "LIQUID", "ANALOG", "DIGITAL", "BOUNCY", "SLOW", "LOW", "FLEX", "NASTY"]
    noun = ["SUB", "WOBBLE", "REESE", "THUMP", "PULSE", "GROWL", "FOLD", "MOOG", "DRONE", "ROLL", "PUNCH", "BOTTOM", "STAB", "HUM", "BONE", "SQUARE", "MACHINE", "WALK", "BLOCK", "ENGINE"]
    pool = [f"{a} {n}" for a in adj for n in noun]; m.rng.shuffle(pool)
    waves = ["SAW", "SQR", "TRI"] + W("PULSE", 5, 12) + W("SOFT SAW", 4, 12) + W("SOFT SQR", 3, 10) + W("TWIN PULSE", 1, 12) + W("DRIVE SINE", 1, 8) + W("PD SAW", 2, 10) \
        + W("FM", 1, 4) + W("FM", 9, 12) + W("FOLD SINE", 1, 6) + W("ODD", 1, 6) + W("RES SAW", 1, 8) + W("BP SAW", 1, 4) + W("SYNC SAW", 1, 8) + W("OCT STACK", 1, 12) + W("CZ RES", 1, 6)
    for i in range(48):
        p = {}
        kind = m.c(["sub", "reese", "wobble", "pluck", "growl", "pulse", "fm"])
        p["o1wave"] = wv(m.c(["SINE", "TRI"] + W("SOFT SAW", 6, 12) if kind == "sub" else waves))
        p["o1pw"] = m.r(0.35, 0.65)
        p["o2wave"] = wv(m.c(["SINE", "SQR", "SAW", "TRI"] + W("PULSE", 6, 12)))
        p["o2level"] = m.r(0.3, 0.8) if kind != "pulse" else m.r(0.15, 0.4)
        p["o2oct"] = -1
        if kind in ("reese", "growl"):
            p["o2wave"] = "SAW"; p["o2fine"] = m.r(8, 24, 0); p["o3wave"] = "SAW"; p["o3level"] = m.r(0.5, 0.8); p["o3oct"] = m.c([-1, 0]); p["o3fine"] = m.r(-22, -8, 0)
        if kind == "fm":
            p["o2wave"] = "SINE"; p["o2level"] = 0; p["fm21"] = m.r(0.15, 0.5); p["fmenv"] = m.r(0.4, 0.9)
        p["ftype"] = m.c(LP_SOFT + ["LP24", "LP24"])
        p["cutoff"] = {"sub": m.r(260, 700, 0), "reese": m.r(500, 1400, 0), "wobble": m.r(180, 500, 0), "pluck": m.r(250, 700, 0), "growl": m.r(450, 1100, 0), "pulse": m.r(300, 900, 0), "fm": m.r(1500, 4500, 0)}[kind]
        p["resonance"] = m.r(0.05, 0.45)
        p["envamt"] = m.r(0.0, 0.55) if kind != "wobble" else 0
        p["fenvd"] = m.r(0.12, 0.5)
        p["aenvd"] = m.r(0.25, 0.7); p["aenvs"] = m.r(0.5, 1.0) if kind != "pluck" else m.r(0.0, 0.3); p["aenvr"] = m.r(0.08, 0.3)
        if kind == "wobble":
            p["l1shape"] = m.c(["SINE", "TRI", "SAW"]); p["l1sync"] = 1; p["l1div"] = m.c(["1/4", "1/8", "1/8T", "1/16"]); p["l1dest"] = "CUTOFF"; p["l1depth"] = m.r(0.45, 0.8)
        elif kind == "growl":
            p["l1shape"] = m.c(["SAW", "SINE", "S&H"]); p["l1rate"] = m.r(2, 9); p["l1dest"] = m.c(["FM", "PW", "CUTOFF"]); p["l1depth"] = m.r(0.25, 0.5)
        else:
            p["l1shape"] = m.c(["SINE", "TRI"]); p["l1rate"] = m.r(0.1, 1.2); p["l1dest"] = m.c(["CUTOFF", "PW", "RESO"]); p["l1depth"] = m.r(0.12, 0.35)
        p["l2shape"] = "SINE"; p["l2rate"] = m.r(0.05, 0.4); p["l2dest"] = m.c(["PW", "PITCH", "CUTOFF"]); p["l2depth"] = 0.025 if p["l2dest"] == "PITCH" else m.r(0.1, 0.25)
        p["dtype"] = m.c(["SOFT", "TUBE", "OFF", "SOFT"]); p["ddrive"] = m.r(0.03, 0.14)
        if m.chance(0.25):
            p["f2type"] = m.c(["COMB_-", "NOTCH_2", "PHASER_4", "VOWEL"]); p["f2cutoff"] = m.r(200, 900, 0); p["f2reso"] = m.r(0.2, 0.5); p["f2mix"] = m.r(0.2, 0.45); p["f2route"] = "SERIAL"
        fx(p, 1, "COMPRESS", 1.0, 0.5, 0.45, 0.3)
        if m.chance(0.5): chorus(p, 2, m.r(0.1, 0.25), 0.15, 0.4, 0.4)
        elif m.chance(0.5): fx(p, 2, "TAPE", m.r(0.2, 0.4), 0.3, 0.3, 0.45)
        p["volume"] = 0.3
        m2 = m.c([("GRIT", "DRIVE:0.3,DIST_MIX:0.15"), ("SUB", "O2_LVL:0.35,O2_FINE:0.1"), ("WOBBLE", "L1_DEPTH:0.5,L1_RATE:0.3"), ("PUNCH", "F.DEC:0.25,ENV_AMT:0.3"), ("WIDTH", "UNI_DET:0.3,UNI_SPR:0.3")])
        m.add(m.name(pool), m.c(["-", "-", 4, 6, 12, 14]), p, ("CUTOFF", "CUTOFF:0.4,RESO:0.1"), m2)
    return m.lines

# ----------------------------------------------------------------------------------------------- LEAD
def lead_bank():
    m = Maker("LEAD", 33)
    adj = ["BRIGHT", "SOLO", "SILKY", "ELECTRIC", "SCREAMING", "SWEET", "GLASS", "DREAMY", "RAZOR", "CLASSIC", "SHINY", "AIRY", "HEROIC", "GLIDING", "STELLAR", "SPARKLING", "CRYING", "PROUD", "FUTURE", "RETRO",
           "NEON", "HYPER", "SOFT", "CHROME", "WIRY", "LIQUID", "ROYAL", "WILD", "RISING", "SILVER"]
    noun = ["LEAD", "SAW", "SYNC", "CRY", "HORN", "FLUTE", "VOICE", "SOLO", "SIREN", "BEAM", "SQUARE", "MELODY", "BLADE", "PEAK", "WAVE", "FIRE", "WHISTLE", "SCREAM", "TOP", "LINE"]
    pool = [f"{a} {n}" for a in adj for n in noun]; m.rng.shuffle(pool)
    waves = ["SAW", "SQR"] + W("SYNC SAW", 4, 14) + W("SYNC SQR", 2, 8) + W("RES SAW", 4, 18) + W("FOLD SAW", 2, 7) + W("FOLD TRI", 2, 6) + W("PD SAW", 3, 10) + W("PD SINE", 4, 12) \
        + W("FM", 1, 4) + W("FM", 9, 14) + W("BRASS", 1, 12) + W("REED", 1, 12) + W("PULSE", 4, 12) + W("SPLIT", 1, 12) + W("SOFT SAW", 6, 12) + W("CZ RES", 2, 12) + W("OCT STACK", 1, 12) + W("TWIN PULSE", 1, 12) + W("CHIRP", 1, 4)
    for i in range(46):
        p = {}
        p["o1wave"] = wv(m.c(waves)); p["o1level"] = 1.0; p["o1pw"] = m.r(0.3, 0.7)
        if m.chance(0.7):
            p["o2wave"] = wv(m.c(waves)); p["o2level"] = m.r(0.35, 0.8); p["o2fine"] = m.r(-14, 14, 0); p["o2oct"] = m.c([0, 0, 1, -1]); p["o2semi"] = m.c([0, 0, 0, 7, 12])
            p["o2pw"] = m.r(0.3, 0.7)
        if m.chance(0.2): p["fm21"] = m.r(0.05, 0.25); p["fmenv"] = m.r(0.3, 0.8)
        p["unison"] = m.c([1, 2, 3, 3, 5]); p["unidetune"] = m.r(0.12, 0.35); p["unispread"] = m.r(0.4, 0.9)
        p["ftype"] = m.c(["LP24", "LP12", "LP18_303", "LP36", "LP_MS20", "LP24"])
        p["cutoff"] = m.r(1800, 7000, 0); p["resonance"] = m.r(0.1, 0.5); p["envamt"] = m.r(0.1, 0.5); p["keytrack"] = m.r(0.2, 0.7)
        p["fenva"] = m.r(0.001, 0.04, 3); p["fenvd"] = m.r(0.2, 0.9); p["fenvs"] = m.r(0.3, 0.8)
        p["aenva"] = m.r(0.002, 0.03, 3); p["aenvd"] = m.r(0.2, 0.8); p["aenvs"] = m.r(0.7, 1.0); p["aenvr"] = m.r(0.15, 0.5)
        p["glide"] = m.r(25, 120, 0)
        p["l1shape"] = "SINE"; p["l1dest"] = "PITCH"; p["l1rate"] = m.r(4.5, 6.5); p["l1depth"] = m.r(0.02, 0.05)      # vibrato...
        p["l2shape"] = m.c(["TRI", "SINE"]); p["l2dest"] = m.c(["PW", "CUTOFF", "FM"]); p["l2rate"] = m.r(0.1, 0.9); p["l2depth"] = m.r(0.15, 0.4)
        p["dtype"] = m.c(["SOFT", "OFF", "TUBE"]); p["ddrive"] = m.r(0.02, 0.1)
        if m.chance(0.25):
            p["f2type"] = m.c(["PHASER_4", "VOWEL", "FLANGE_+", "NOTCH_2"]); p["f2cutoff"] = m.r(700, 2500, 0); p["f2reso"] = m.r(0.2, 0.5); p["f2env"] = m.r(0, 0.4); p["f2mix"] = m.r(0.2, 0.45); p["f2route"] = "SERIAL"
        p["dlymix"] = m.r(0.15, 0.35); p["dlytime"] = m.c(["1/8D", "1/4", "1/4D", "1/8"]); p["dlyfb"] = m.r(0.3, 0.5); p["dlytone"] = m.r(0.35, 0.6)
        reverb(p, 1, m.r(0.15, 0.3), m.r(0.45, 0.75), 0.5)
        if m.chance(0.5): chorus(p, 2, m.r(0.15, 0.35))
        p["volume"] = 0.3
        m2 = m.c([("VIBRATO", "L1_DEPTH:0.35,L1_RATE:0.15"), ("BRIGHT", "ENV_AMT:0.3,O2_LVL:0.2"), ("ECHO", "DLY_MIX:0.35,DLY_FB:0.2"), ("WARP", "O1_PW:0.4,O2_PW:0.4"), ("FOLD", "FM_2>1:0.3,FM_ENV:0.2")])
        m.add(m.name(pool), "-", p, ("CUTOFF", "CUTOFF:0.35,RESO:0.1"), m2)
    return m.lines

# ----------------------------------------------------------------------------------------------- PAD
def pad_bank():
    m = Maker("PAD", 44)
    adj = ["WARM", "LUSH", "GLASS", "SILK", "SOFT", "DRIFTING", "VELVET", "BREATHING", "HAZY", "SOLAR", "LUNAR", "AMBER", "WIDE", "FROSTED", "ANALOG", "CINEMA", "TENDER", "GOLDEN", "DUSTY", "SHIMMER",
           "ORGAN", "CHOIR", "STRING", "HOLLOW", "DEEP", "SLOW", "CLOUDY", "SATIN", "MISTY", "ANCIENT"]
    noun = ["PAD", "CLOUD", "BLOOM", "WASH", "SWELL", "CHORDS", "HALO", "STRINGS", "AURA", "FIELD", "BED", "CURTAIN", "TIDE", "LIGHT", "BREATH", "DRIFT", "SKY", "WARMTH", "LAYER", "VEIL"]
    pool = [f"{a} {n}" for a in adj for n in noun]; m.rng.shuffle(pool)
    waves = ["SAW", "TRI"] + W("SOFT SAW", 4, 10) + W("TILT", 3, 10) + W("VOWEL", 1, 30) + W("CHOIR", 1, 12) + W("DRAWBAR", 1, 24) + W("BUZZ", 2, 8) + W("ODD", 1, 6) + W("EVEN", 1, 6) + W("FLUTE", 1, 4) \
        + W("PD SINE", 5, 14) + W("RANDOM", 1, 12) + W("SMOOTH RND", 3, 12) + W("CHORD", 1, 16) + W("GLASS", 1, 12) + W("OCT STACK", 1, 12) + W("TWIN PULSE", 1, 12) + W("DISPERSE", 1, 6) + W("FM", 1, 3) + W("FM", 17, 20)
    for i in range(42):
        p = {}
        p["o1wave"] = wv(m.c(waves)); p["o1pw"] = m.r(0.35, 0.65)
        p["o2wave"] = wv(m.c(waves)); p["o2level"] = m.r(0.5, 0.9); p["o2fine"] = m.r(-12, 12, 0); p["o2oct"] = m.c([0, 0, -1, 1]); p["o2pw"] = m.r(0.35, 0.65)
        if m.chance(0.5): p["o3wave"] = wv(m.c(waves)); p["o3level"] = m.r(0.3, 0.6); p["o3fine"] = m.r(-12, 12, 0); p["o3oct"] = m.c([0, 1, -1])
        p["unison"] = m.c([2, 3, 4, 5]); p["unidetune"] = m.r(0.15, 0.4); p["unispread"] = m.r(0.6, 1.0)
        p["ftype"] = m.c(["LP24", "LP12", "LP12", "LP18_303"]); p["cutoff"] = m.r(1100, 4500, 0); p["resonance"] = m.r(0.05, 0.3); p["envamt"] = m.r(0.05, 0.3); p["keytrack"] = m.r(0.3, 0.7)
        p["fenva"] = m.r(0.3, 1.6); p["fenvd"] = m.r(0.8, 2.0); p["fenvs"] = m.r(0.4, 0.8); p["fenvr"] = m.r(0.5, 1.5)
        p["aenva"] = m.r(0.15, 1.1); p["aenvd"] = m.r(0.6, 1.2); p["aenvs"] = m.r(0.8, 1.0); p["aenvr"] = m.r(0.8, 2.2)
        p["l1shape"] = m.c(["SINE", "TRI"]); p["l1dest"] = m.c(["CUTOFF", "PW", "CUTOFF"]); p["l1rate"] = m.r(0.08, 0.5); p["l1depth"] = m.r(0.2, 0.45)
        p["l2shape"] = m.c(["SINE", "TRI", "S&H"]); p["l2dest"] = m.c(["PW", "PITCH", "RESO", "AMP"]); p["l2rate"] = m.r(0.05, 0.35)
        p["l2depth"] = 0.02 if p["l2dest"] == "PITCH" else (0.1 if p["l2dest"] == "AMP" else m.r(0.15, 0.35))
        p["dtype"] = "OFF"
        if m.chance(0.35):
            p["f2type"] = m.c(["PHASER_4", "PHASER_8", "VOWEL", "FLANGE_+", "DJ"]); p["f2cutoff"] = m.r(500, 2500, 0); p["f2reso"] = m.r(0.2, 0.5); p["f2env"] = m.r(0, 0.3); p["f2mix"] = m.r(0.2, 0.5); p["f2route"] = "SERIAL"
        p["dlymix"] = m.r(0.15, 0.4); p["dlytime"] = m.c(["1/4D", "1/4", "1/2"]); p["dlyfb"] = m.r(0.35, 0.55); p["dlytone"] = m.r(0.3, 0.55)
        reverb(p, 1, m.r(0.3, 0.5), m.r(0.7, 0.95), m.r(0.35, 0.6))
        chorus(p, 2, m.r(0.25, 0.45), m.r(0.1, 0.25), m.r(0.4, 0.6), 0.6)
        if m.chance(0.3): fx(p, 3, m.c(["AUTOPAN", "TREMOLO", "PHASER"]), m.r(0.3, 0.6), m.r(0.05, 0.2), m.r(0.2, 0.5), 0.5)
        p["volume"] = 0.3
        m2 = m.c([("SPACE", "FX1_MIX:0.4,DLY_MIX:0.3"), ("SWELL", "A.ATK:0.35,A.REL:0.3"), ("MOTION", "L1_DEPTH:0.4,L1_RATE:0.3"), ("WIDTH", "UNI_DET:0.35,UNI_SPR:0.2"), ("WARP", "O1_PW:0.4,O2_PW:0.4")])
        m.add(m.name(pool), "-", p, ("CUTOFF", "CUTOFF:0.35"), m2)
    return m.lines

# ----------------------------------------------------------------------------------------------- AMBIENT
def ambient_bank():
    m = Maker("AMBIENT", 55)
    adj = ["DISTANT", "FROZEN", "SLEEPING", "FLOATING", "WEIGHTLESS", "DEEP", "TIDAL", "NORTHERN", "GLACIAL", "LOST", "MIDNIGHT", "DRIFTING", "HIDDEN", "PALE", "ENDLESS", "SILENT", "SUBMERGED", "ORBITAL", "FADING", "ECHOING",
           "COLD", "STELLAR", "MOSSY", "SALT", "HOLLOW", "ARCTIC", "DORMANT", "INFINITE", "VAST", "TWILIGHT"]
    noun = ["SHORE", "AURORA", "CATHEDRAL", "FOREST", "NEBULA", "HORIZON", "MEMORY", "OCEAN", "DUST", "CAVE", "DREAM", "FOG", "STATION", "GARDEN", "MOON", "RAIN", "SIGNAL", "TEMPLE", "CURRENT", "LIGHTHOUSE"]
    pool = [f"{a} {n}" for a in adj for n in noun]; m.rng.shuffle(pool)
    waves = W("GLASS", 1, 12) + W("BELL", 1, 24) + W("CHOIR", 1, 12) + W("VOWEL", 1, 30) + W("SMOOTH RND", 1, 24) + W("RANDOM", 1, 32) + W("CHORD", 1, 16) + W("FLUTE", 1, 8) + W("DISPERSE", 1, 12) \
        + W("TILT", 4, 12) + W("FM RATIO", 1, 24) + W("BEAT", 1, 16) + W("BUZZ", 2, 6) + W("DRAWBAR", 1, 24) + W("PD SINE", 4, 16) + ["TRI", "SINE"]
    for i in range(52):
        p = {}
        kind = m.c(["pad", "pad", "drone", "bells", "gen", "gen", "texture"])
        p["o1wave"] = wv(m.c(waves)); p["o1pw"] = m.r(0.3, 0.7)
        p["o2wave"] = wv(m.c(waves)); p["o2level"] = m.r(0.45, 0.9); p["o2fine"] = m.r(-14, 14, 0); p["o2oct"] = m.c([0, 1, -1, 0]); p["o2pw"] = m.r(0.3, 0.7)
        p["o3wave"] = wv(m.c(waves)); p["o3level"] = m.r(0.25, 0.6); p["o3fine"] = m.r(-14, 14, 0); p["o3oct"] = m.c([0, 1, 1, -1]); p["o3pw"] = m.r(0.3, 0.7)
        if kind == "texture": p["noise"] = m.r(0.04, 0.14)
        p["unison"] = m.c([3, 4, 5, 6, 7]); p["unidetune"] = m.r(0.2, 0.5); p["unispread"] = m.r(0.8, 1.0)
        p["ftype"] = m.c(["LP12", "LP24", "LP12", "BP12"] if kind != "drone" else ["LP24", "LP36"])
        p["cutoff"] = m.r(700, 3500, 0) if kind != "bells" else m.r(2500, 7000, 0)
        p["resonance"] = m.r(0.05, 0.35); p["envamt"] = m.r(0.05, 0.25); p["keytrack"] = m.r(0.3, 0.8)
        p["fenva"] = m.r(0.8, 1.9); p["fenvd"] = m.r(1.5, 3.0); p["fenvs"] = m.r(0.4, 0.8); p["fenvr"] = m.r(1.0, 2.5)
        if kind == "bells":
            p["aenva"] = m.r(0.002, 0.02, 3); p["aenvd"] = m.r(1.5, 3.0); p["aenvs"] = m.r(0.0, 0.2); p["aenvr"] = m.r(2.0, 3.0)
        else:
            p["aenva"] = m.r(0.6, 2.0); p["aenvd"] = m.r(1.0, 2.0); p["aenvs"] = m.r(0.85, 1.0); p["aenvr"] = m.r(1.8, 3.0)
        p["l1shape"] = m.c(["SINE", "TRI"]); p["l1dest"] = m.c(["CUTOFF", "PW", "PW"]); p["l1rate"] = m.r(0.05, 0.25); p["l1depth"] = m.r(0.25, 0.5)
        p["l2shape"] = m.c(["SINE", "TRI", "S&H"]); p["l2dest"] = m.c(["PW", "PITCH", "RESO", "AMP", "CUTOFF"]); p["l2rate"] = m.r(0.05, 0.4)
        p["l2depth"] = 0.02 if p["l2dest"] == "PITCH" else (0.12 if p["l2dest"] == "AMP" else m.r(0.15, 0.4))
        p["dtype"] = "OFF"
        if m.chance(0.5):
            p["f2type"] = m.c(["PHASER_8", "VOWEL", "FLANGE_-", "COMB_+", "DJ"]); p["f2cutoff"] = m.r(500, 3000, 0); p["f2reso"] = m.r(0.2, 0.55); p["f2env"] = m.r(0, 0.3); p["f2mix"] = m.r(0.2, 0.5); p["f2route"] = "SERIAL"
        p["dlymix"] = m.r(0.25, 0.5); p["dlytime"] = m.c(["1/4D", "1/2", "1/4"]); p["dlyfb"] = m.r(0.45, 0.65); p["dlytone"] = m.r(0.25, 0.5)
        reverb(p, 1, m.r(0.45, 0.7), m.r(0.85, 1.0), m.r(0.3, 0.55))
        k = m.c(["CHORUS", "TAPE", "AUTOPAN", "PHASER", "WIDENER", "DUB_ECHO"])
        if k == "CHORUS": chorus(p, 2, m.r(0.3, 0.5), 0.15, 0.55, 0.7)
        elif k == "TAPE": fx(p, 2, "TAPE", m.r(0.3, 0.5), 0.45, 0.2, 0.4)
        elif k == "AUTOPAN": fx(p, 2, "AUTOPAN", m.r(0.4, 0.7), m.r(0.04, 0.15), m.r(0.3, 0.6), 0.5)
        elif k == "PHASER": fx(p, 2, "PHASER", m.r(0.3, 0.5), 0.1, 0.5, 0.35)
        elif k == "WIDENER": fx(p, 2, "WIDENER", 0.7, 0.8, 0.3, 0.5)
        else: fx(p, 2, "DUB_ECHO", m.r(0.25, 0.45), 0.4, 0.55, 0.4)
        if m.chance(0.4): fx(p, 3, "EROSION" if m.chance(0.3) else "TREMOLO", m.r(0.15, 0.35), m.r(0.05, 0.2), 0.4, 0.5)
        pat = "-"
        if kind == "gen":     # a generative sequence that keeps running (latch) and slowly rewrites itself
            p["seqon"] = 1; p["seqlatch"] = 1; p["seqbars"] = m.c([2, 3]); p["seqevolve"] = m.r(0.3, 0.6); p["seqgate"] = m.r(0.5, 0.9); p["seqswing"] = m.c([0, 0.1, 0.2]); p["seqrate"] = m.c(["1/16", "1/8"])
            p["seqlength"] = m.c([12, 14, 16]); pat = m.c([15, 5, 16, 3, 21, 20])
            p["aenva"] = m.r(0.05, 0.4); p["aenvd"] = m.r(0.8, 1.8); p["aenvs"] = m.r(0.2, 0.6); p["aenvr"] = m.r(1.5, 2.5)
        if kind == "drone": p["glide"] = m.r(120, 300, 0)
        p["volume"] = 0.3
        m2 = m.c([("SPACE", "FX1_MIX:0.35,DLY_MIX:0.25"), ("DRIFT", "L1_DEPTH:0.4,L1_RATE:0.35"), ("SWELL", "A.ATK:0.3,A.REL:0.25"), ("SHIMMER", "UNI_DET:0.35,FX2_MIX:0.3"), ("WARP", "O1_PW:0.4,O2_PW:0.4,O3_PW:0.3")])
        m.add(m.name(pool), pat, p, ("CUTOFF", "CUTOFF:0.35"), m2)
    return m.lines

# ----------------------------------------------------------------------------------------------- PLUCK
def pluck_bank():
    m = Maker("PLUCK", 66)
    adj = ["GLASS", "WOODEN", "RUBBER", "BRIGHT", "SOFT", "TINY", "METAL", "BAMBOO", "CRYSTAL", "DRY", "SPARKLE", "WARM", "FUNKY", "TIGHT", "WET", "BOUNCING", "STRING", "KALIMBA", "HARP", "CLEAN"]
    noun = ["PLUCK", "PING", "POP", "STRING", "DROP", "MALLET", "TWANG", "BLIP", "CHIME", "HARP", "BOING", "PICK"]
    pool = [f"{a} {n}" for a in adj for n in noun]; m.rng.shuffle(pool)
    waves = W("PLUCK", 1, 20) + W("PLUCK SOFT", 1, 12) + W("SOFT SAW", 6, 12) + W("BELL", 1, 24) + W("GLASS", 1, 12) + W("PD SAW", 3, 12) + W("FM", 1, 4) + W("FM", 9, 12) + W("FM", 17, 20) + ["SAW", "SQR", "TRI"] + W("PULSE", 5, 12) + W("CZ RES", 2, 10)
    for i in range(28):
        p = {}
        p["o1wave"] = wv(m.c(waves)); p["o1pw"] = m.r(0.35, 0.65)
        if m.chance(0.6): p["o2wave"] = wv(m.c(waves)); p["o2level"] = m.r(0.3, 0.7); p["o2oct"] = m.c([0, 1, -1]); p["o2fine"] = m.r(-10, 10, 0); p["o2semi"] = m.c([0, 0, 7, 12])
        p["unison"] = m.c([1, 2, 3]); p["unidetune"] = m.r(0.1, 0.3)
        p["ftype"] = m.c(["LP24", "LP12", "LP18_303"]); p["cutoff"] = m.r(500, 2500, 0); p["resonance"] = m.r(0.1, 0.45); p["envamt"] = m.r(0.35, 0.8); p["keytrack"] = m.r(0.3, 0.7)
        p["fenvd"] = m.r(0.1, 0.4); p["fenvs"] = 0
        p["aenvd"] = m.r(0.15, 0.6); p["aenvs"] = m.r(0.0, 0.1); p["aenvr"] = m.r(0.2, 0.8)
        p["l1shape"] = m.c(["TRI", "SINE"]); p["l1dest"] = m.c(["PW", "CUTOFF"]); p["l1rate"] = m.r(0.2, 2.5); p["l1depth"] = m.r(0.15, 0.4)
        p["l2shape"] = "SINE"; p["l2dest"] = "PITCH"; p["l2rate"] = m.r(4, 6); p["l2depth"] = 0.015
        p["dtype"] = m.c(["OFF", "OFF", "SOFT"]); p["ddrive"] = m.r(0.02, 0.08)
        p["dlymix"] = m.r(0.2, 0.4); p["dlytime"] = m.c(["1/8D", "1/8", "1/4"]); p["dlyfb"] = m.r(0.35, 0.55); p["dlytone"] = m.r(0.4, 0.65)
        reverb(p, 1, m.r(0.15, 0.35), m.r(0.45, 0.8), 0.5)
        if m.chance(0.5): chorus(p, 2, m.r(0.15, 0.3))
        p["volume"] = 0.3
        m2 = m.c([("BRIGHT", "ENV_AMT:0.3,O2_LVL:0.2"), ("ECHO", "DLY_MIX:0.3,DLY_FB:0.2"), ("LENGTH", "A.DEC:0.35,A.REL:0.25"), ("WARP", "O1_PW:0.4,O2_PW:0.4")])
        m.add(m.name(pool), "-", p, ("CUTOFF", "CUTOFF:0.4"), m2)
    return m.lines

# ----------------------------------------------------------------------------------------------- KEYS
def keys_bank():
    m = Maker("KEYS", 77)
    adj = ["SOFT", "VINTAGE", "WARM", "BRIGHT", "ELECTRIC", "DREAMY", "GLASS", "CHURCH", "JAZZ", "GOSPEL", "TINY", "MUSIC BOX", "DUSTY", "SPACE", "LOUNGE", "SOUL", "BELL", "TUBE", "LAZY", "SUNDAY"]
    noun = ["KEYS", "PIANO", "ORGAN", "EP", "CLAV", "BELLS", "VIBES", "TINE", "CHORD", "PEDAL", "MALLETS", "REED"]
    pool = [f"{a} {n}" for a in adj for n in noun]; m.rng.shuffle(pool)
    for i in range(26):
        p = {}
        kind = m.c(["ep", "ep", "organ", "bell", "clav", "reed"])
        if kind == "ep":
            p["o1wave"] = wv(m.c(W("FM", 1, 4) + W("FM", 9, 10))); p["o2wave"] = "SINE"; p["o2level"] = m.r(0.3, 0.6); p["o2oct"] = 1; p["fm21"] = m.r(0.05, 0.2); p["fmenv"] = m.r(0.5, 0.9)
            p["aenvd"] = m.r(0.8, 1.6); p["aenvs"] = m.r(0.1, 0.4); p["aenvr"] = m.r(0.3, 0.7); p["cutoff"] = m.r(3500, 7000, 0)
        elif kind == "organ":
            p["o1wave"] = wv(m.c(W("DRAWBAR", 1, 24))); p["o2wave"] = wv(m.c(W("DRAWBAR", 1, 24))); p["o2level"] = m.r(0.4, 0.8); p["o2oct"] = 1
            p["aenvd"] = 0.3; p["aenvs"] = 1.0; p["aenvr"] = m.r(0.05, 0.12); p["cutoff"] = m.r(4000, 9000, 0)
            p["l2dest"] = "AMP"; p["l2rate"] = m.r(5.5, 7); p["l2depth"] = m.r(0.05, 0.12)
        elif kind == "bell":
            p["o1wave"] = wv(m.c(W("BELL", 1, 24) + W("GLASS", 1, 12))); p["o2wave"] = wv(m.c(W("FM RATIO", 1, 24))); p["o2level"] = m.r(0.3, 0.6)
            p["aenvd"] = m.r(1.5, 3.0); p["aenvs"] = 0; p["aenvr"] = m.r(1.5, 3.0); p["cutoff"] = m.r(4000, 9000, 0)
        elif kind == "clav":
            p["o1wave"] = wv(m.c(["SQR"] + W("PULSE", 3, 8) + W("PLUCK", 4, 12))); p["o2wave"] = "SAW"; p["o2level"] = m.r(0.2, 0.5)
            p["aenvd"] = m.r(0.2, 0.4); p["aenvs"] = 0.0; p["aenvr"] = 0.12; p["cutoff"] = m.r(1200, 3500, 0); p["envamt"] = m.r(0.3, 0.6); p["fenvd"] = m.r(0.1, 0.25)
        else:
            p["o1wave"] = wv(m.c(W("REED", 1, 12) + W("FLUTE", 1, 8))); p["o2wave"] = wv(m.c(W("REED", 1, 12))); p["o2level"] = m.r(0.3, 0.6); p["o2oct"] = m.c([0, -1])
            p["aenva"] = m.r(0.02, 0.12); p["aenvd"] = 0.5; p["aenvs"] = m.r(0.8, 1.0); p["aenvr"] = m.r(0.2, 0.5); p["cutoff"] = m.r(2000, 5000, 0)
        p.setdefault("l2dest", "PITCH"); p.setdefault("l2rate", m.r(4.5, 6)); p.setdefault("l2depth", 0.02); p["l2shape"] = "SINE"
        p["ftype"] = "LP12"; p.setdefault("envamt", m.r(0.05, 0.3)); p["resonance"] = m.r(0.05, 0.3); p["keytrack"] = m.r(0.4, 0.8)
        p["l1shape"] = "TRI"; p["l1dest"] = m.c(["PW", "CUTOFF"]); p["l1rate"] = m.r(0.2, 1.2); p["l1depth"] = m.r(0.1, 0.3)
        p["unison"] = m.c([1, 2]); p["unidetune"] = m.r(0.08, 0.2)
        p["dtype"] = m.c(["OFF", "TUBE"]); p["ddrive"] = m.r(0.02, 0.08)
        p["dlymix"] = m.r(0.1, 0.25); p["dlytime"] = "1/8D"; p["dlyfb"] = 0.35
        reverb(p, 1, m.r(0.15, 0.35), m.r(0.5, 0.8), 0.5)
        if m.chance(0.6): chorus(p, 2, m.r(0.2, 0.4), 0.2, 0.4, 0.6)
        elif m.chance(0.5): fx(p, 2, "TREMOLO", m.r(0.2, 0.4), 0.35, 0.3, 0.5)
        p["volume"] = 0.3
        m2 = m.c([("BRIGHT", "ENV_AMT:0.3,O2_LVL:0.2"), ("SPACE", "FX1_MIX:0.35,DLY_MIX:0.2"), ("ECHO", "DLY_MIX:0.35,DLY_FB:0.2")])
        m.add(m.name(pool), "-", p, ("CUTOFF", "CUTOFF:0.35"), m2)
    return m.lines

# ----------------------------------------------------------------------------------------------- STAB
def stab_bank():
    m = Maker("STAB", 88)
    adj = ["RAVE", "HOUSE", "DEEP", "CHORD", "BIG", "PUNCHY", "DUB", "TECHNO", "ITALO", "DISCO", "FUNK", "HOOVER", "TIGHT", "WIDE", "ORCHESTRA", "SHORT", "METAL", "ACID", "SOUL", "NEON"]
    noun = ["STAB", "HIT", "CHORD", "BLAST", "SLAP", "STRIKE", "BRASS", "POP", "SMACK", "BLOCK"]
    pool = [f"{a} {n}" for a in adj for n in noun]; m.rng.shuffle(pool)
    waves = ["SAW", "SQR"] + W("SYNC SAW", 3, 12) + W("SOFT SAW", 5, 12) + W("CHORD", 1, 16) + W("RES SAW", 3, 14) + W("TWIN PULSE", 1, 12) + W("BRASS", 1, 12) + W("OCT STACK", 1, 12) + W("PULSE", 5, 12) + W("PD SAW", 3, 10)
    for i in range(22):
        p = {}
        p["o1wave"] = wv(m.c(waves)); p["o2wave"] = wv(m.c(waves)); p["o2level"] = m.r(0.5, 0.9); p["o2fine"] = m.r(-14, 14, 0); p["o2semi"] = m.c([0, 0, 7, 12, 5]); p["o2pw"] = m.r(0.3, 0.7); p["o1pw"] = m.r(0.3, 0.7)
        p["unison"] = m.c([3, 4, 5]); p["unidetune"] = m.r(0.15, 0.4); p["unispread"] = m.r(0.6, 1.0)
        p["ftype"] = m.c(["LP24", "LP12", "LP18_303"]); p["cutoff"] = m.r(500, 2200, 0); p["resonance"] = m.r(0.1, 0.45); p["envamt"] = m.r(0.4, 0.85); p["keytrack"] = m.r(0.2, 0.6)
        p["fenvd"] = m.r(0.1, 0.35); p["fenvs"] = m.r(0.0, 0.2)
        p["aenvd"] = m.r(0.15, 0.45); p["aenvs"] = m.r(0.0, 0.25); p["aenvr"] = m.r(0.1, 0.4)
        p["l1shape"] = "TRI"; p["l1dest"] = m.c(["PW", "CUTOFF"]); p["l1rate"] = m.r(0.3, 2.5); p["l1depth"] = m.r(0.15, 0.4)
        p["l2shape"] = "SINE"; p["l2dest"] = "PITCH"; p["l2rate"] = m.r(0.1, 0.5); p["l2depth"] = 0.02
        p["dtype"] = m.c(["SOFT", "OFF", "TUBE"]); p["ddrive"] = m.r(0.03, 0.12)
        p["dlymix"] = m.r(0.2, 0.4); p["dlytime"] = m.c(["1/8D", "1/4", "1/8"]); p["dlyfb"] = m.r(0.35, 0.55); p["dlytone"] = m.r(0.3, 0.55)
        reverb(p, 1, m.r(0.15, 0.3), m.r(0.4, 0.7), 0.5)
        if m.chance(0.5): fx(p, 2, m.c(["CHORUS", "PHASER", "WIDENER", "PUMP"]), m.r(0.3, 0.6), 0.2, 0.5, 0.5)
        p["volume"] = 0.3
        m2 = m.c([("PUNCH", "F.DEC:0.25,ENV_AMT:0.3"), ("ECHO", "DLY_MIX:0.35,DLY_FB:0.2"), ("WIDTH", "UNI_DET:0.3,UNI_SPR:0.3"), ("WARP", "O1_PW:0.4,O2_PW:0.4")])
        m.add(m.name(pool), "-", p, ("CUTOFF", "CUTOFF:0.4"), m2)
    return m.lines

# ----------------------------------------------------------------------------------------------- SEQ (sequenced sounds)
def seq_bank():
    m = Maker("SEQ", 99)
    adj = ["ROLLING", "MOTORIK", "BLEEPING", "CIRCULAR", "NIGHT", "COLD", "MARCHING", "SPINNING", "TUMBLING", "GLITTER", "ROBOT", "CYCLE", "TRANCE", "MACHINE", "ORBIT", "KRAUT", "NEON", "ARPEGGIO", "PULSING", "RUNNING",
           "ELECTRO", "DUB", "TECHNO", "SYNTH", "PIXEL"]
    noun = ["ARP", "LINE", "RUN", "LOOP", "BOUNCE", "STEPS", "PATTERN", "MOTOR", "CLIMB", "SPIRAL", "ENGINE", "DRIVE", "TICKS", "CHASE"]
    pool = [f"{a} {n}" for a in adj for n in noun]; m.rng.shuffle(pool)
    waves = ["SAW", "SQR", "TRI"] + W("PULSE", 5, 12) + W("SOFT SAW", 5, 12) + W("PLUCK", 1, 14) + W("FM", 1, 4) + W("FM", 9, 12) + W("PD SAW", 3, 10) + W("SYNC SAW", 2, 10) + W("TWIN PULSE", 1, 12) + W("RES SAW", 1, 14) + W("BELL", 1, 12) + W("CZ RES", 2, 10) + W("FOLD SINE", 1, 5)
    for i in range(42):
        p = {}
        p["o1wave"] = wv(m.c(waves)); p["o1pw"] = m.r(0.3, 0.7)
        if m.chance(0.55): p["o2wave"] = wv(m.c(waves)); p["o2level"] = m.r(0.3, 0.7); p["o2oct"] = m.c([-1, 0, 1]); p["o2fine"] = m.r(-12, 12, 0); p["o2pw"] = m.r(0.3, 0.7)
        p["unison"] = m.c([1, 1, 2, 3]); p["unidetune"] = m.r(0.1, 0.3)
        p["ftype"] = m.c(["LP24", "LP18_303", "LP12", "LP_MS20", "BP12"]); p["cutoff"] = m.r(350, 2500, 0); p["resonance"] = m.r(0.2, 0.7); p["envamt"] = m.r(0.3, 0.85); p["accent"] = m.r(0.4, 0.9)
        p["fenvd"] = m.r(0.1, 0.4); p["aenvd"] = m.r(0.15, 0.5); p["aenvs"] = m.r(0.2, 0.8); p["aenvr"] = m.r(0.05, 0.25)
        p["glide"] = m.r(30, 120, 0) if m.chance(0.4) else None
        p["l1shape"] = m.c(["TRI", "SINE", "S&H"]); p["l1dest"] = m.c(["CUTOFF", "PW", "RESO"]); p["l1rate"] = m.r(0.1, 3.0); p["l1depth"] = m.r(0.12, 0.35)
        p["l2shape"] = "SINE"; p["l2dest"] = m.c(["PW", "PITCH", "CUTOFF"]); p["l2rate"] = m.r(0.05, 0.5); p["l2depth"] = 0.02 if p["l2dest"] == "PITCH" else m.r(0.1, 0.3)
        p["dtype"] = m.c(["SOFT", "OFF", "TUBE"]); p["ddrive"] = m.r(0.03, 0.12)
        p["dlymix"] = m.r(0.2, 0.4); p["dlytime"] = m.c(["1/8D", "1/8", "1/4D", "1/16"]); p["dlyfb"] = m.r(0.35, 0.55); p["dlytone"] = m.r(0.35, 0.6)
        reverb(p, 1, m.r(0.12, 0.3), m.r(0.4, 0.8), 0.5)
        if m.chance(0.5): fx(p, 2, m.c(["CHORUS", "PHASER", "TAPE", "AUTOPAN", "TRANCE_GATE"]), m.r(0.25, 0.5), m.r(0.15, 0.5), m.r(0.3, 0.6), 0.5)
        p["seqon"] = 1; p["seqrate"] = m.c(["1/16", "1/16", "1/8", "1/16T"]); p["seqgate"] = m.r(0.3, 0.8); p["seqswing"] = m.c([0, 0, 0.1, 0.2, 0.3]); p["seqbars"] = m.c([0, 1, 2, 3])
        p["seqevolve"] = m.r(0.1, 0.5); p["seqlength"] = m.c([16, 16, 12, 14, 15])
        p["volume"] = 0.3
        m2 = m.c([("MUTATE", "L1_RATE:0.3,L1_DEPTH:0.35"), ("ECHO", "DLY_MIX:0.35,DLY_FB:0.2"), ("ZAP", "ENV_AMT:0.3,F.DEC:0.25"), ("GATE", "A.DEC:0.3,A.REL:0.2"), ("WARP", "O1_PW:0.4,O2_PW:0.4")])
        m.add(m.name(pool), m.rng.randrange(24), p, ("CUTOFF", "CUTOFF:0.45,RESO:0.1"), m2)
    return m.lines

# ----------------------------------------------------------------------------------------------- PERC
def perc_bank():
    m = Maker("PERC", 111)
    adj = ["TIGHT", "DEEP", "METAL", "WOOD", "DUB", "ELECTRO", "SKIN", "SHORT", "LONG", "DIGITAL", "ANALOG", "SPACE"]
    noun = ["KICK", "TOM", "CLAVE", "BLOCK", "ZAP", "TICK", "RIM", "BONG", "CONGA", "HAT", "SNAP", "DROP", "CLANK"]
    pool = [f"{a} {n}" for a in adj for n in noun]; m.rng.shuffle(pool)
    for i in range(22):
        p = {}
        kind = m.c(["kick", "tom", "click", "metal", "zap", "noise"])
        if kind == "kick":
            p["o1wave"] = wv(m.c(["SINE", "TRI"] + W("DRIVE SINE", 1, 5))); p["penvamt"] = m.r(12, 24); p["penvtime"] = m.r(0.04, 0.1); p["aenvd"] = m.r(0.25, 0.5); p["cutoff"] = m.r(600, 3000, 0); p["o2level"] = 0
        elif kind == "tom":
            p["o1wave"] = wv(m.c(["SINE", "TRI"] + W("FM", 1, 3))); p["penvamt"] = m.r(8, 18); p["penvtime"] = m.r(0.08, 0.2); p["aenvd"] = m.r(0.3, 0.6); p["cutoff"] = m.r(1200, 4000, 0)
        elif kind == "click":
            p["o1wave"] = wv(m.c(["SQR"] + W("PULSE", 2, 6) + W("SPIKES", 1, 8))); p["penvamt"] = m.r(-12, 12); p["penvtime"] = 0.03; p["aenvd"] = m.r(0.04, 0.12); p["cutoff"] = m.r(2000, 7000, 0)
        elif kind == "metal":
            p["o1wave"] = wv(m.c(W("METAL", 1, 16) + W("BELL", 1, 24))); p["aenvd"] = m.r(0.2, 0.7); p["cutoff"] = m.r(3000, 9000, 0); p["o2wave"] = wv(m.c(W("FM RATIO", 1, 24))); p["o2level"] = m.r(0.3, 0.6)
        elif kind == "zap":
            p["o1wave"] = wv(m.c(["SAW", "SQR"] + W("SYNC SAW", 4, 12))); p["penvamt"] = m.r(-24, 24); p["penvtime"] = m.r(0.08, 0.3); p["aenvd"] = m.r(0.15, 0.5); p["cutoff"] = m.r(2500, 8000, 0)
        else:
            p["o1wave"] = wv(m.c(["SQR"] + W("NOISE", 1, 10))); p["noise"] = m.r(0.4, 0.8); p["o1level"] = 0.3; p["aenvd"] = m.r(0.06, 0.3); p["ftype"] = "BP12"; p["cutoff"] = m.r(2500, 8000, 0); p["resonance"] = m.r(0.3, 0.6)
        p.setdefault("ftype", "LP24"); p.setdefault("resonance", m.r(0.1, 0.4))
        p["aenvs"] = 0; p["aenvr"] = m.r(0.05, 0.2); p["envamt"] = m.r(0.2, 0.6); p["fenvd"] = m.r(0.08, 0.3)
        p["l1shape"] = m.c(["TRI", "S&H"]); p["l1dest"] = m.c(["CUTOFF", "PITCH"]); p["l1rate"] = m.r(0.5, 8); p["l1depth"] = 0.03 if p["l1dest"] == "PITCH" else m.r(0.1, 0.3)
        p["dtype"] = m.c(["SOFT", "OFF", "TUBE"]); p["ddrive"] = m.r(0.03, 0.12)
        p["dlymix"] = m.r(0.1, 0.3); p["dlytime"] = m.c(["1/8D", "1/8"]); p["dlyfb"] = 0.35
        reverb(p, 1, m.r(0.1, 0.25), m.r(0.3, 0.6), 0.5)
        p["analog"] = 0          # drums want the same tight attack every hit
        p["volume"] = 0.3
        m2 = m.c([("DECAY", "A.DEC:0.35,A.REL:0.2"), ("PITCH", "P.ENV:0.3,P.TIME:0.2"), ("SNAP", "ENV_AMT:0.3,F.DEC:0.2")])
        m.add(m.name(pool), "-", p, ("CUTOFF", "CUTOFF:0.4"), m2)
    return m.lines

# ----------------------------------------------------------------------------------------------- FX
def fx_bank():
    m = Maker("FX", 122)
    adj = ["RISING", "FALLING", "ALIEN", "BROKEN", "ROBOT", "DISTANT", "SPACE", "GLITCH", "MECHANICAL", "WIND", "ENGINE", "DATA", "RADIO", "SIGNAL", "STATIC", "TIDAL", "DEEP", "SHATTERED", "ELECTRIC", "WARP"]
    noun = ["RISER", "SWEEP", "DROP", "LASER", "TRANSMISSION", "STORM", "SIREN", "WHOOSH", "BUZZ", "PORTAL", "SCANNER", "CRASH", "TEXTURE", "BLEEP", "IMPACT", "UPLIFTER"]
    pool = [f"{a} {n}" for a in adj for n in noun]; m.rng.shuffle(pool)
    waves = W("SYNC SAW", 1, 20) + W("FM", 1, 64) + W("RANDOM", 1, 32) + W("NOISE", 1, 16) + W("CHOP", 1, 12) + W("BITS", 1, 16) + W("SPIKES", 1, 16) + W("METAL", 1, 16) + W("CHIRP", 1, 16) + W("RING", 1, 24) + W("FOLD SAW", 1, 12) + W("CRUSH", 1, 14)
    for i in range(32):
        p = {}
        kind = m.c(["riser", "faller", "texture", "laser", "random"])
        p["o1wave"] = wv(m.c(waves)); p["o1level"] = m.r(0.5, 1.0); p["o1pw"] = m.r(0.2, 0.8)
        p["o2wave"] = wv(m.c(waves)); p["o2level"] = m.r(0.3, 0.7); p["o2semi"] = m.c([0, 7, 5, -5, 12]); p["o2fine"] = m.r(-20, 20, 0)
        if m.chance(0.4): p["noise"] = m.r(0.1, 0.4)
        p["ftype"] = m.c(["BP12", "LP24", "BP24", "HP12", "LP_MS20"]); p["resonance"] = m.r(0.3, 0.7); p["cutoff"] = m.r(300, 4000, 0)
        if kind == "riser":
            p["penvamt"] = m.r(5, 24); p["penvtime"] = m.r(0.6, 1.0); p["fenva"] = m.r(1.0, 2.0); p["envamt"] = 1; p["aenva"] = m.r(0.8, 2.0); p["aenvs"] = 1; p["aenvr"] = m.r(0.3, 1.0)
        elif kind == "faller":
            p["penvamt"] = -m.r(10, 24); p["penvtime"] = m.r(0.5, 1.0); p["envamt"] = -m.r(0.4, 0.9); p["fenvd"] = m.r(1.0, 2.5); p["aenvd"] = m.r(1.0, 2.5); p["aenvs"] = 0.2; p["aenvr"] = m.r(0.5, 1.5)
        elif kind == "laser":
            p["penvamt"] = m.c([-1, 1]) * m.r(12, 24); p["penvtime"] = m.r(0.06, 0.25); p["aenvd"] = m.r(0.3, 0.8); p["aenvs"] = 0; p["aenvr"] = 0.15; p["envamt"] = m.r(0.3, 0.7); p["fenvd"] = 0.3
        elif kind == "texture":
            p["aenva"] = m.r(0.5, 1.5); p["aenvs"] = 1; p["aenvr"] = m.r(1.0, 2.5); p["envamt"] = m.r(0.1, 0.4); p["fenvd"] = m.r(1.5, 2.5)
        else:
            p["aenva"] = 0.01; p["aenvs"] = 1; p["aenvr"] = m.r(0.3, 1.0); p["envamt"] = m.r(0.1, 0.5); p["fenvd"] = 0.8
        p["l1shape"] = m.c(["S&H", "SAW", "TRI", "SQR"]); p["l1dest"] = m.c(["CUTOFF", "PITCH", "PW", "FM", "RESO"]); p["l1rate"] = m.r(0.2, 12)
        p["l1depth"] = 0.06 if p["l1dest"] == "PITCH" else m.r(0.2, 0.55)
        p["l2shape"] = m.c(["SINE", "S&H", "TRI"]); p["l2dest"] = m.c(["PW", "CUTOFF", "AMP"]); p["l2rate"] = m.r(0.1, 3); p["l2depth"] = m.r(0.15, 0.4)
        if m.chance(0.6):
            p["f2type"] = m.c(["RINGMOD", "VOWEL", "COMB_+", "FLANGE_-", "SHIFT_+", "PHASER_8"]); p["f2cutoff"] = m.r(150, 2500, 0); p["f2reso"] = m.r(0.3, 0.7); p["f2mix"] = m.r(0.25, 0.6); p["f2route"] = "SERIAL"
        p["dtype"] = m.c(["SOFT", "OFF", "FOLD"]); p["ddrive"] = m.r(0.03, 0.15)
        p["dlymix"] = m.r(0.15, 0.4); p["dlytime"] = m.c(["1/8D", "1/4", "1/2"]); p["dlyfb"] = m.r(0.4, 0.6)
        reverb(p, 1, m.r(0.25, 0.5), m.r(0.6, 0.95), 0.45)
        fx(p, 2, m.c(["PITCH", "RINGMOD", "FREQ_SHIFT", "BITCRUSH", "STUTTER", "EROSION", "TRANCE_GATE", "PHASER"]), m.r(0.25, 0.6), m.r(0.2, 0.8), m.r(0.2, 0.6), m.r(0.2, 0.6))
        p["volume"] = 0.3
        m2 = m.c([("EVOLVE", "L1_RATE:0.35,L1_DEPTH:0.4"), ("RISE", "P.ENV:0.3,F.ATK:0.25"), ("MANGLE", "FX2_MIX:0.35,FX2_P1:0.3")])
        m.add(m.name(pool), "-", p, ("SWEEP", "CUTOFF:0.5,RESO:0.1"), m2)
    return m.lines

# ----------------------------------------------------------------------------------------------- the file

# ----------------------------------------------------------------------------------------------- STAB, second bank (0.16)
def stab2_bank():
    m = Maker("STAB", 188)
    adj = ["CLUB", "WAREHOUSE", "CHICAGO", "DETROIT", "BERLIN", "BALEARIC", "SUNSET", "LASER", "CRYSTAL", "VELVET", "STEEL", "GLASS", "PAINTED", "ROUGH", "SMOOTH", "ELECTRIC", "COSMIC", "MIDNIGHT", "GOLDEN", "TURBO",
           "UPLIFTING", "CINEMA", "PIANO", "ORGAN", "FUTURE", "RETRO", "SUPER", "MEGA", "JUNGLE", "RIDE"]
    noun = ["STAB", "CHORD", "HIT", "RAVE", "BLAST", "PUNCH", "SLAM", "STRIKE", "FLASH", "SHOT"]
    pool = [f"{a} {n}" for a in adj for n in noun]; m.rng.shuffle(pool)
    kinds = ["organ", "hoover", "brass", "string", "dub", "supersaw", "keys", "acid"]
    for i in range(48):
        kind = kinds[i % len(kinds)]
        p = {}
        p["unison"] = 1
        if kind == "organ":                                               # a house organ stab
            p["o1wave"] = wv(m.c(["SQR"] + W("PULSE", 5, 12) + W("TWIN PULSE", 1, 6))); p["o2wave"] = wv(m.c(["SQR", "SAW"] + W("PULSE", 6, 12))); p["o2level"] = m.r(0.5, 0.9); p["o2oct"] = m.c([0, 1]); p["o2fine"] = m.r(-8, 8, 0)
            p["o3wave"] = "SINE"; p["o3level"] = m.r(0.2, 0.45); p["o3oct"] = -1
            p["unison"] = m.c([1, 2, 3]); p["unidetune"] = m.r(0.1, 0.3)
            p["ftype"] = m.c(["LP24", "LP12"]); p["cutoff"] = m.r(1200, 3200, 0); p["resonance"] = m.r(0.08, 0.3); p["envamt"] = m.r(0.2, 0.5)
            p["fenvd"] = m.r(0.08, 0.22); p["aenvd"] = m.r(0.1, 0.22); p["aenvs"] = 0.0; p["aenvr"] = m.r(0.06, 0.14)
        elif kind == "hoover":                                            # the rave hoover: detuned saws dropping in pitch
            p["o1wave"] = wv(m.c(["SAW"] + W("PD SAW", 3, 10) + W("SYNC SAW", 3, 10))); p["o2wave"] = "SAW"; p["o2level"] = m.r(0.6, 0.9); p["o2fine"] = m.r(8, 22, 0)
            p["o3wave"] = wv(m.c(["SAW", "SQR"])); p["o3level"] = m.r(0.4, 0.7); p["o3oct"] = -1; p["o3fine"] = m.r(-20, -6, 0)
            p["unison"] = m.c([3, 5]); p["unidetune"] = m.r(0.35, 0.7)
            p["penvamt"] = m.r(-12, -5, 1); p["penvtime"] = m.r(0.08, 0.3)
            p["ftype"] = m.c(["LP24", "LP18_303", "LP12"]); p["cutoff"] = m.r(1500, 4500, 0); p["resonance"] = m.r(0.15, 0.4); p["envamt"] = m.r(0.1, 0.4)
            p["fenvd"] = m.r(0.2, 0.5); p["aenvd"] = m.r(0.3, 0.7); p["aenvs"] = m.r(0.3, 0.6); p["aenvr"] = m.r(0.15, 0.4)
            p["dtype"] = m.c(["SOFT", "TUBE", "HARD"]); p["ddrive"] = m.r(0.15, 0.4)
        elif kind == "brass":                                             # italo / disco brass
            p["o1wave"] = wv(m.c(W("BRASS", 1, 12) + ["SAW"])); p["o2wave"] = wv(m.c(W("BRASS", 1, 12) + W("SOFT SAW", 5, 12))); p["o2level"] = m.r(0.5, 0.9); p["o2fine"] = m.r(-10, 10, 0)
            p["unison"] = m.c([2, 3]); p["unidetune"] = m.r(0.12, 0.3)
            p["ftype"] = "LP12"; p["cutoff"] = m.r(700, 1600, 0); p["resonance"] = m.r(0.1, 0.3); p["envamt"] = m.r(0.45, 0.8)
            p["fenva"] = m.r(0.01, 0.05); p["fenvd"] = m.r(0.15, 0.3); p["aenva"] = m.r(0.004, 0.02); p["aenvd"] = m.r(0.18, 0.35); p["aenvs"] = m.r(0.05, 0.3); p["aenvr"] = m.r(0.08, 0.2)
        elif kind == "string":                                            # a Detroit string stab
            p["o1wave"] = wv(m.c(W("CHORD", 1, 16) + W("SOFT SAW", 5, 12))); p["o2wave"] = wv(m.c(W("SOFT SAW", 5, 12) + ["SAW"])); p["o2level"] = m.r(0.5, 0.9); p["o2fine"] = m.r(-12, 12, 0)
            p["unison"] = m.c([3, 4, 5]); p["unidetune"] = m.r(0.2, 0.4)
            p["ftype"] = m.c(["LP24", "LP12"]); p["cutoff"] = m.r(1500, 4000, 0); p["resonance"] = m.r(0.05, 0.25); p["envamt"] = m.r(0.15, 0.4)
            p["aenva"] = m.r(0.015, 0.06); p["aenvd"] = m.r(0.3, 0.7); p["aenvs"] = m.r(0.1, 0.4); p["aenvr"] = m.r(0.2, 0.5); p["fenvd"] = m.r(0.2, 0.5)
        elif kind == "dub":                                               # a dub chord: soft, filtered, drenched in echo
            p["o1wave"] = wv(m.c(["SQR"] + W("PULSE", 5, 10) + W("SOFT SQR", 3, 8))); p["o2wave"] = wv(m.c(["SAW", "TRI"])); p["o2level"] = m.r(0.3, 0.6); p["o2oct"] = m.c([0, 1])
            p["ftype"] = m.c(["LP12", "LP24", "LP_MS20"]); p["cutoff"] = m.r(400, 1100, 0); p["resonance"] = m.r(0.2, 0.55); p["envamt"] = m.r(0.3, 0.6)
            p["fenvd"] = m.r(0.15, 0.35); p["aenvd"] = m.r(0.2, 0.4); p["aenvs"] = 0.0; p["aenvr"] = m.r(0.1, 0.3)
        elif kind == "supersaw":                                          # the trance supersaw stab
            p["o1wave"] = wv(m.c(["SAW"] + W("SOFT SAW", 5, 12) + W("SYNC SAW", 3, 8))); p["o2wave"] = "SAW"; p["o2level"] = m.r(0.7, 1.0); p["o2fine"] = m.r(-12, 12, 0); p["o2semi"] = m.c([0, 0, 12])
            p["o3wave"] = "SAW"; p["o3level"] = m.r(0.3, 0.6); p["o3oct"] = m.c([-1, 1]); p["o3fine"] = m.r(-10, 10, 0)
            p["unison"] = m.c([5, 7]); p["unidetune"] = m.r(0.4, 0.75); p["unispread"] = 1.0
            p["ftype"] = m.c(["LP24", "LP12", "LP36"]); p["cutoff"] = m.r(1500, 4200, 0); p["resonance"] = m.r(0.08, 0.28); p["envamt"] = m.r(0.3, 0.6)
            p["fenvd"] = m.r(0.1, 0.25); p["aenvd"] = m.r(0.18, 0.4); p["aenvs"] = m.r(0.0, 0.25); p["aenvr"] = m.r(0.12, 0.35)
        elif kind == "keys":                                              # an electric-piano or bell stab
            p["o1wave"] = wv(m.c(["SINE"] + W("BELL", 1, 12) + W("FM", 1, 4))); p["o2wave"] = "SINE"; p["o2level"] = m.r(0.2, 0.5); p["o2oct"] = m.c([0, 1]); p["fm21"] = m.r(0.15, 0.45); p["fmenv"] = m.r(0.5, 0.9)
            p["ftype"] = "LP24"; p["cutoff"] = m.r(2500, 7000, 0); p["resonance"] = m.r(0.05, 0.2); p["envamt"] = m.r(0.0, 0.3); p["keytrack"] = m.r(0.3, 0.7)
            p["aenvd"] = m.r(0.25, 0.6); p["aenvs"] = 0.0; p["aenvr"] = m.r(0.15, 0.4); p["fenvd"] = m.r(0.1, 0.3)
        else:                                                             # acid chord: resonant and short
            p["o1wave"] = wv(m.c(["SAW", "SQR"] + W("RES SAW", 3, 14) + W("PULSE", 5, 12))); p["o2wave"] = wv(m.c(["SAW", "SQR"])); p["o2level"] = m.r(0.4, 0.8); p["o2semi"] = m.c([0, 7, 12, 5]); p["o2fine"] = m.r(-8, 8, 0)
            p["ftype"] = m.c(["LP18_303", "LP_MS20", "LP24"]); p["cutoff"] = m.r(350, 900, 0); p["resonance"] = m.r(0.5, 0.8); p["envamt"] = m.r(0.55, 0.9)
            p["fenvd"] = m.r(0.1, 0.25); p["aenvd"] = m.r(0.12, 0.3); p["aenvs"] = 0.0; p["aenvr"] = m.r(0.06, 0.18); p["accent"] = m.r(0.5, 0.9)
        p.setdefault("o1pw", m.r(0.3, 0.7)); p.setdefault("o2pw", m.r(0.3, 0.7))
        p.setdefault("unidetune", m.r(0.15, 0.35)); p.setdefault("unispread", m.r(0.6, 1.0))
        p.setdefault("keytrack", m.r(0.15, 0.5)); p.setdefault("dtype", m.c(["SOFT", "OFF", "TUBE"])); p.setdefault("ddrive", m.r(0.03, 0.12))
        p["l1shape"] = "TRI"; p["l1dest"] = m.c(["PW", "CUTOFF"]); p["l1rate"] = m.r(0.3, 2.5); p["l1depth"] = m.r(0.12, 0.35)
        p["l2shape"] = "SINE"; p["l2dest"] = "PITCH"; p["l2rate"] = m.r(0.1, 0.5); p["l2depth"] = 0.02
        # space: echo and room, shaped to the kind of stab
        if kind == "dub":
            p["dlymix"] = m.r(0.35, 0.55); p["dlytime"] = m.c(["1/8D", "1/4"]); p["dlyfb"] = m.r(0.55, 0.78); p["dlytone"] = m.r(0.25, 0.45)
            fx(p, 1, "DUB_ECHO", m.r(0.3, 0.5), 0.4, 0.55, 0.45); reverb(p, 2, m.r(0.2, 0.4), m.r(0.5, 0.8), 0.5)
        elif kind == "supersaw":
            p["dlymix"] = m.r(0.2, 0.35); p["dlytime"] = m.c(["1/8D", "1/4"]); p["dlyfb"] = m.r(0.35, 0.55); p["dlytone"] = m.r(0.4, 0.65)
            reverb(p, 1, m.r(0.25, 0.45), m.r(0.6, 0.9), 0.45); fx(p, 2, m.c(["WIDENER", "PUMP", "CHORUS"]), m.r(0.3, 0.6), 0.5, 0.45, 0.5)
        else:
            p["dlymix"] = m.r(0.15, 0.35); p["dlytime"] = m.c(["1/8D", "1/4", "1/8"]); p["dlyfb"] = m.r(0.3, 0.55); p["dlytone"] = m.r(0.3, 0.55)
            reverb(p, 1, m.r(0.15, 0.32), m.r(0.4, 0.75), 0.5)
            if m.chance(0.6): fx(p, 2, m.c(["CHORUS", "PHASER", "WIDENER", "TAPE", "COMPRESS"]), m.r(0.25, 0.55), 0.3, 0.5, 0.5)
        p["volume"] = 0.3
        m2 = m.c([("PUNCH", "F.DEC:0.25,ENV_AMT:0.3"), ("ECHO", "DLY_MIX:0.35,DLY_FB:0.2"), ("WIDTH", "UNI_DET:0.3,UNI_SPR:0.3"), ("WARP", "O1_PW:0.4,O2_PW:0.4"), ("TAIL", "A.DEC:0.3,A.REL:0.25")])
        m.add(m.name(pool), "-", p, ("CUTOFF", "CUTOFF:0.4"), m2)
    return m.lines

# ----------------------------------------------------------------------------------------------- BASS, progressive house + trance (0.16)
def bass2_bank():
    m = Maker("BASS", 233)
    adj = ["PROG", "TRANCE", "UPLIFT", "SUNRISE", "ARENA", "NIGHT BUS", "HORIZON", "AURORA", "PULSAR", "LASER", "FESTIVAL", "BALEARIC", "OFFBEAT", "ROLLING", "ORBITAL", "CIRCUIT", "SKYLINE", "EUPHORIC", "DRIVING", "LONG HAUL"]
    noun = ["ROLL", "PULSE", "BASS", "PLUCK", "DRIVE", "SURGE", "GATE", "RIDE", "SUB", "CHUG", "BOUNCE", "RUNNER"]
    pool = [f"{a} {n}" for a in adj for n in noun]; m.rng.shuffle(pool)
    kinds = ["prog", "trance", "pump", "gated", "uplift", "pluck"]
    for i in range(36):
        kind = kinds[i % len(kinds)]
        p = {}
        p["unison"] = 1
        if kind == "prog":                                                # a deep progressive house bass: saw + sub, round and moving
            p["o1wave"] = wv(m.c(["SAW"] + W("SOFT SAW", 5, 12) + W("PD SAW", 2, 8))); p["o2wave"] = "SINE"; p["o2level"] = m.r(0.5, 0.85); p["o2oct"] = -1
            p["o3wave"] = wv(m.c(["SQR", "SAW"] + W("PULSE", 6, 12))); p["o3level"] = m.r(0.2, 0.45); p["o3fine"] = m.r(-9, 9, 0)
            p["ftype"] = m.c(["LP24", "LP12", "LP_MS20"]); p["cutoff"] = m.r(260, 650, 0); p["resonance"] = m.r(0.12, 0.4); p["envamt"] = m.r(0.25, 0.55)
            p["fenvd"] = m.r(0.18, 0.34); p["aenvd"] = m.r(0.3, 0.6); p["aenvs"] = m.r(0.55, 0.9); p["aenvr"] = m.r(0.08, 0.2)
            p["glide"] = m.r(25, 90, 0)
            pat = m.c([25, 27, 9, 2])
        elif kind == "trance":                                            # the rolling offbeat trance bass: tight, 16ths, almost no sustain
            p["o1wave"] = wv(m.c(["SAW"] + W("SOFT SAW", 6, 12) + W("OCT STACK", 1, 6))); p["o2wave"] = m.c(["SAW", "SQR"]); p["o2level"] = m.r(0.4, 0.7); p["o2oct"] = m.c([-1, 0]); p["o2fine"] = m.r(-8, 8, 0)
            p["ftype"] = m.c(["LP24", "LP18_303", "LP36"]); p["cutoff"] = m.r(380, 820, 0); p["resonance"] = m.r(0.18, 0.42); p["envamt"] = m.r(0.35, 0.65)
            p["fenvd"] = m.r(0.09, 0.2); p["aenvd"] = m.r(0.1, 0.2); p["aenvs"] = m.r(0.0, 0.15); p["aenvr"] = m.r(0.04, 0.1)
            pat = 24
        elif kind == "pump":                                              # a sidechained sub: ducks on every beat
            p["o1wave"] = wv(m.c(["SINE", "TRI"] + W("SOFT SAW", 7, 12))); p["o2wave"] = "SAW"; p["o2level"] = m.r(0.25, 0.5); p["o2oct"] = m.c([-1, 0])
            p["ftype"] = m.c(["LP24", "LP12"]); p["cutoff"] = m.r(180, 420, 0); p["resonance"] = m.r(0.1, 0.3); p["envamt"] = m.r(0.1, 0.35)
            p["fenvd"] = m.r(0.2, 0.4); p["aenvd"] = m.r(0.4, 0.8); p["aenvs"] = m.r(0.7, 1.0); p["aenvr"] = m.r(0.1, 0.25)
            pat = m.c([25, 2, 22])
        elif kind == "gated":                                             # a gated pulse bass chopped by a trance gate
            p["o1wave"] = wv(m.c(["SQR"] + W("PULSE", 6, 12) + W("TWIN PULSE", 1, 8))); p["o2wave"] = "SAW"; p["o2level"] = m.r(0.4, 0.7); p["o2oct"] = -1
            p["ftype"] = m.c(["LP24", "LP18_303"]); p["cutoff"] = m.r(300, 700, 0); p["resonance"] = m.r(0.2, 0.45); p["envamt"] = m.r(0.2, 0.5)
            p["fenvd"] = m.r(0.15, 0.3); p["aenvd"] = m.r(0.3, 0.6); p["aenvs"] = m.r(0.7, 1.0); p["aenvr"] = m.r(0.05, 0.12)
            pat = m.c([24, 26, 4])
        elif kind == "uplift":                                            # a big uplifting supersaw bass
            p["o1wave"] = "SAW"; p["o2wave"] = "SAW"; p["o2level"] = m.r(0.7, 1.0); p["o2fine"] = m.r(-14, 14, 0); p["o3wave"] = "SQR"; p["o3level"] = m.r(0.3, 0.55); p["o3oct"] = -1
            p["unison"] = m.c([3, 5]); p["unidetune"] = m.r(0.25, 0.5); p["unispread"] = m.r(0.4, 0.8)
            p["ftype"] = m.c(["LP24", "LP36"]); p["cutoff"] = m.r(500, 1200, 0); p["resonance"] = m.r(0.12, 0.34); p["envamt"] = m.r(0.2, 0.5)
            p["fenvd"] = m.r(0.2, 0.4); p["aenvd"] = m.r(0.4, 0.8); p["aenvs"] = m.r(0.6, 1.0); p["aenvr"] = m.r(0.1, 0.25)
            pat = m.c([26, 24, 17])
        else:                                                             # a short plucked prog bass
            p["o1wave"] = wv(m.c(["SAW", "SQR"] + W("PLUCK", 1, 14) + W("PD SAW", 3, 10))); p["o2wave"] = "SINE"; p["o2level"] = m.r(0.4, 0.8); p["o2oct"] = -1
            p["ftype"] = m.c(["LP24", "LP18_303", "LP12"]); p["cutoff"] = m.r(240, 520, 0); p["resonance"] = m.r(0.2, 0.5); p["envamt"] = m.r(0.45, 0.8)
            p["fenvd"] = m.r(0.12, 0.26); p["aenvd"] = m.r(0.14, 0.3); p["aenvs"] = m.r(0.05, 0.3); p["aenvr"] = m.r(0.05, 0.14)
            pat = m.c([27, 25, 9, 12])
        p["o1pw"] = m.r(0.35, 0.65)
        p["unidetune"] = p.get("unidetune", 0.3)
        p["l1shape"] = m.c(["SINE", "TRI"]); p["l1rate"] = m.r(0.1, 0.8); p["l1dest"] = m.c(["CUTOFF", "PW"]); p["l1depth"] = m.r(0.1, 0.25)
        p["l2shape"] = "SINE"; p["l2rate"] = m.r(0.05, 0.3); p["l2dest"] = "PITCH"; p["l2depth"] = 0.02
        p["dtype"] = m.c(["SOFT", "TUBE", "SOFT"]); p["ddrive"] = m.r(0.05, 0.16)
        fx(p, 1, "COMPRESS", 1.0, 0.5, 0.45, 0.3)
        if kind == "pump": fx(p, 2, "PUMP", m.r(0.55, 0.85), 0.55, 0.5, 0.5)
        elif kind == "gated": fx(p, 2, "TRANCE_GATE", m.r(0.55, 0.9), m.r(0.2, 0.8), m.r(0.5, 0.85), 0.35)
        elif kind == "prog" and m.chance(0.7): fx(p, 2, "PUMP", m.r(0.35, 0.6), 0.5, 0.5, 0.5)
        elif m.chance(0.5): chorus(p, 2, m.r(0.1, 0.25), 0.15, 0.4, 0.4)
        p["seqon"] = 1 if i % 2 == 0 else None
        p["seqgate"] = m.r(0.5, 0.85); p["seqswing"] = 0
        p["volume"] = 0.3
        m2 = m.c([("GRIT", "DRIVE:0.3,DIST_MIX:0.15"), ("SUB", "O2_LVL:0.35,O2_FINE:0.1"), ("PUNCH", "F.DEC:0.25,ENV_AMT:0.3"), ("WIDTH", "UNI_DET:0.3,UNI_SPR:0.3"), ("OPEN", "CUTOFF:0.3,RESO:0.15")])
        m.add(m.name(pool), pat, p, ("CUTOFF", "CUTOFF:0.4,RESO:0.1"), m2)
    return m.lines

def main():
    vols = {}
    if len(sys.argv) > 1 and os.path.exists(sys.argv[1]):
        for ln in open(sys.argv[1]):
            k, _, v = ln.rstrip("\n").partition("\t")
            if v: vols[k] = float(v)
    drop = set()
    if len(sys.argv) > 2 and os.path.exists(sys.argv[2]):
        drop = set(l.strip() for l in open(sys.argv[2]) if l.strip())
    banks = [acid_bank, bass_bank, lead_bank, pad_bank, ambient_bank, pluck_bank, keys_bank, stab_bank, seq_bank, perc_bank, fx_bank, stab2_bank, bass2_bank]
    lines = ["INIT/INIT/-/ddrive=0.12"]
    for b in banks:
        lines += b()
    out = []
    names = set()
    for ln in lines:
        key = "/".join(ln.split("/")[:2])
        assert key not in names, key
        names.add(key)
        if key in drop: continue
        if key in vols:
            ln = re.sub(r"\bvolume=[0-9.]+", f"volume={vols[key]:.3f}", ln)
        out.append(ln)
    with open(os.path.join(DSP, "SynthPresetData.h"), "w") as f:
        f.write("#pragma once\n// ACIDsquared factory preset text (see Presets.h for the format).\n// GENERATED by tools/gen_presets.py: edit the script, not this file.\n#include <vector>\n\nnamespace presetdata\n{\n    inline const std::vector<const char*>& lines()\n    {\n        static const std::vector<const char*> l = {\n")
        for ln in out:
            f.write('            "' + ln.replace("\\", "\\\\").replace('"', '\\"') + '",\n')
        f.write("        };\n        return l;\n    }\n}\n")
    print(len(out), "presets")

main()
