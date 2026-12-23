#pragma once
// The built-in percussion library: every sound is synthesised from a short recipe the first time it is needed,
// so the plugin ships with no sample files. No JUCE dependency.
//
// A recipe is  name, category, model, a..f (and g, h for the newer models)  (what they mean depends on the model, see render() below).
// A category can carry a group after a slash ("KICK/HOUSE"): menus show the group as a sub-menu.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

struct DrumRecipe
{
    const char* name;
    const char* cat;
    int kind;
    float a, b, c, d, e, f;
    float g = 0.0f, h = 0.0f;       // extra recipe numbers for the newer models
};

enum DrumKind { DK_KICK = 0, DK_SNARE, DK_CLAP, DK_HAT, DK_TOM, DK_FM, DK_WOOD, DK_COWBELL, DK_NOISE, DK_CONGA, DK_SWEEP, DK_ZAP, DK_ACID, DK_GLITCH,
                DK_KICK2, DK_MODAL, DK_RATTLE, DK_RINGM };

inline constexpr DrumRecipe kDrumRecipes[] = {
    // ------------------------------------------------ KICKS      f0   f1   pitchTau  decay  drive  click
    { "808 SUB",     "KICK", DK_KICK,  160,  45, 0.050f, 0.90f, 0.15f, 0.10f },
    { "808 LONG",    "KICK", DK_KICK,  120,  38, 0.070f, 1.60f, 0.20f, 0.05f },
    { "808 PUNCH",   "KICK", DK_KICK,  220,  50, 0.030f, 0.60f, 0.35f, 0.25f },
    { "909",         "KICK", DK_KICK,  200,  52, 0.045f, 0.45f, 0.30f, 0.30f },
    { "909 HARD",    "KICK", DK_KICK,  260,  55, 0.030f, 0.40f, 0.60f, 0.50f },
    { "TECHNO",      "KICK", DK_KICK,  180,  48, 0.040f, 0.35f, 0.70f, 0.35f },
    { "DEEP",        "KICK", DK_KICK,  100,  40, 0.060f, 0.70f, 0.10f, 0.05f },
    { "HOUSE",       "KICK", DK_KICK,  150,  50, 0.050f, 0.50f, 0.25f, 0.20f },
    { "ELECTRO",     "KICK", DK_KICK,  300,  60, 0.025f, 0.30f, 0.40f, 0.40f },
    { "DISTORT",     "KICK", DK_KICK,  220,  45, 0.040f, 0.55f, 1.00f, 0.30f },
    { "CLICK KICK",  "KICK", DK_KICK,  400,  70, 0.012f, 0.18f, 0.20f, 0.80f },
    { "ACID KICK",   "KICK", DK_KICK,  240,  48, 0.050f, 0.50f, 0.80f, 0.15f },
    { "BOOM",        "KICK", DK_KICK,   80,  32, 0.120f, 1.80f, 0.20f, 0.00f },
    { "SOFT KICK",   "KICK", DK_KICK,  120,  55, 0.050f, 0.30f, 0.00f, 0.00f },
    // ------------------------------------------------ SNARES   bodyHz bodyDec noiseAmt noiseDec noiseHP pitchDrop
    { "909 SNARE",   "SNARE", DK_SNARE, 185, 0.12f, 0.90f, 0.22f, 1800, 1.0f },
    { "808 SNARE",   "SNARE", DK_SNARE, 180, 0.14f, 0.70f, 0.20f, 1500, 0.5f },
    { "TIGHT",       "SNARE", DK_SNARE, 210, 0.07f, 0.80f, 0.10f, 2200, 0.8f },
    { "FAT",         "SNARE", DK_SNARE, 150, 0.20f, 1.00f, 0.30f, 1200, 0.6f },
    { "ELECTRO SN",  "SNARE", DK_SNARE, 230, 0.10f, 0.60f, 0.15f, 2500, 1.4f },
    { "GATED",       "SNARE", DK_SNARE, 190, 0.10f, 0.90f, 0.35f, 1800, 0.8f },
    { "SNAP",        "SNARE", DK_SNARE, 260, 0.04f, 0.70f, 0.06f, 3500, 1.0f },
    { "CRACK",       "SNARE", DK_SNARE, 240, 0.05f, 1.00f, 0.12f, 3000, 1.2f },
    { "LO-FI SNARE", "SNARE", DK_SNARE, 170, 0.15f, 0.50f, 0.18f,  900, 0.4f },
    { "ROOM SNARE",  "SNARE", DK_SNARE, 175, 0.18f, 0.85f, 0.50f, 1500, 0.7f },
    { "BRUSH",       "SNARE", DK_SNARE, 200, 0.06f, 0.90f, 0.28f, 3500, 0.2f },
    { "TRAP SNARE",  "SNARE", DK_SNARE, 200, 0.10f, 0.80f, 0.26f, 2800, 0.9f },
    // ------------------------------------------------ CLAPS    bursts spacingMs tail  bpHz  Q   tailAmt
    { "909 CLAP",    "CLAP", DK_CLAP, 4,  9, 0.18f, 1200, 1.2f, 0.8f },
    { "808 CLAP",    "CLAP", DK_CLAP, 3, 11, 0.22f, 1000, 1.0f, 0.9f },
    { "TIGHT CLAP",  "CLAP", DK_CLAP, 4,  6, 0.08f, 1500, 1.5f, 0.5f },
    { "WIDE CLAP",   "CLAP", DK_CLAP, 5, 14, 0.30f,  900, 0.9f, 1.0f },
    { "SNAP CLAP",   "CLAP", DK_CLAP, 2, 16, 0.07f, 2000, 2.0f, 0.4f },
    { "DRY CLAP",    "CLAP", DK_CLAP, 3,  8, 0.05f, 1800, 1.3f, 0.2f },
    // ------------------------------------------------ RIMS / WOOD   f1  f2  decay  click
    { "RIM 808",     "RIM", DK_WOOD, 1650, 3350, 0.06f, 0.5f, 0, 0 },
    { "RIMSHOT",     "RIM", DK_WOOD,  900, 1800, 0.09f, 0.8f, 0, 0 },
    { "CLAVE",       "RIM", DK_WOOD, 2500, 3700, 0.10f, 0.3f, 0, 0 },
    { "WOODBLOCK",   "RIM", DK_WOOD, 1100, 2200, 0.12f, 0.2f, 0, 0 },
    { "STICK",       "RIM", DK_WOOD, 1800, 2700, 0.04f, 0.9f, 0, 0 },
    { "BLOCK HI",    "RIM", DK_WOOD, 1500, 3100, 0.07f, 0.3f, 0, 0 },
    { "BLOCK LO",    "RIM", DK_WOOD,  700, 1500, 0.10f, 0.3f, 0, 0 },
    { "TICK",        "RIM", DK_WOOD, 4200, 5200, 0.015f, 0.7f, 0, 0 },
    // ------------------------------------------------ HATS      decay  hpHz  metallic baseHz lpHz attack
    { "HAT 808",     "HAT", DK_HAT, 0.06f, 7000, 0.8f, 205, 16000, 0.0010f },
    { "HAT 909",     "HAT", DK_HAT, 0.05f, 7500, 0.5f, 230, 18000, 0.0005f },
    { "HAT TIGHT",   "HAT", DK_HAT, 0.03f, 8000, 0.6f, 215, 18000, 0.0005f },
    { "HAT SIZZLE",  "HAT", DK_HAT, 0.09f, 6000, 0.3f, 205, 16000, 0.0010f },
    { "OPEN 808",    "HAT", DK_HAT, 0.50f, 7000, 0.8f, 205, 16000, 0.0010f },
    { "OPEN 909",    "HAT", DK_HAT, 0.40f, 7500, 0.5f, 230, 18000, 0.0010f },
    { "OPEN LONG",   "HAT", DK_HAT, 0.90f, 6500, 0.6f, 205, 17000, 0.0020f },
    { "OPEN SHORT",  "HAT", DK_HAT, 0.22f, 7500, 0.6f, 215, 18000, 0.0010f },
    { "PEDAL HAT",   "HAT", DK_HAT, 0.12f, 5500, 0.7f, 190, 12000, 0.0030f },
    { "METAL HAT",   "HAT", DK_HAT, 0.15f, 5000, 1.0f, 310, 16000, 0.0010f },
    { "NOISE HAT",   "HAT", DK_HAT, 0.07f, 9000, 0.0f, 205, 19000, 0.0005f },
    { "DARK HAT",    "HAT", DK_HAT, 0.08f, 4500, 0.5f, 180,  9000, 0.0010f },
    // ------------------------------------------------ CYMBALS
    { "CRASH",       "CYMBAL", DK_HAT, 1.60f, 5000, 0.5f, 240, 18000, 0.0020f },
    { "RIDE",        "CYMBAL", DK_HAT, 1.20f, 4500, 0.9f, 330, 16000, 0.0010f },
    { "SPLASH",      "CYMBAL", DK_HAT, 0.70f, 6000, 0.6f, 260, 18000, 0.0010f },
    { "CHINA",       "CYMBAL", DK_HAT, 1.00f, 3500, 0.4f, 200, 15000, 0.0030f },
    { "BELL RIDE",   "CYMBAL", DK_HAT, 0.90f, 4000, 1.0f, 420, 14000, 0.0010f },
    // ------------------------------------------------ TOMS     f0  f1  tau  decay noise drive
    { "TOM LO",      "TOM", DK_TOM, 160,  85, 0.050f, 0.50f, 0.15f, 0.10f },
    { "TOM MID",     "TOM", DK_TOM, 220, 125, 0.045f, 0.42f, 0.15f, 0.10f },
    { "TOM HI",      "TOM", DK_TOM, 300, 180, 0.040f, 0.35f, 0.15f, 0.10f },
    { "ELEC TOM LO", "TOM", DK_TOM, 200,  70, 0.030f, 0.40f, 0.00f, 0.30f },
    { "ELEC TOM MID","TOM", DK_TOM, 280, 110, 0.030f, 0.33f, 0.00f, 0.30f },
    { "ELEC TOM HI", "TOM", DK_TOM, 400, 170, 0.025f, 0.28f, 0.00f, 0.30f },
    { "SYN TOM",     "TOM", DK_TOM, 500,  90, 0.060f, 0.35f, 0.00f, 0.50f },
    { "FLOOR TOM",   "TOM", DK_TOM, 120,  60, 0.060f, 0.70f, 0.20f, 0.10f },
    // ------------------------------------------------ PERCUSSION: cowbells and agogo   f1  f2  decay  bpHz  Q  click
    { "COWBELL 808", "PERC", DK_COWBELL, 540,  800, 0.35f, 2640, 1.2f, 0.5f },
    { "COWBELL LO",  "PERC", DK_COWBELL, 400,  600, 0.40f, 1800, 1.0f, 0.5f },
    { "AGOGO HI",    "PERC", DK_COWBELL, 880, 1330, 0.40f, 2600, 1.5f, 0.3f },
    { "AGOGO LO",    "PERC", DK_COWBELL, 640,  960, 0.45f, 2000, 1.5f, 0.3f },
    // congas, bongos, timbale     freq  drop  decay  slap  mode2
    { "CONGA HI",    "PERC", DK_CONGA, 330, 1.20f, 0.25f, 0.5f, 1.6f, 0 },
    { "CONGA LO",    "PERC", DK_CONGA, 220, 1.20f, 0.30f, 0.4f, 1.6f, 0 },
    { "CONGA MUTE",  "PERC", DK_CONGA, 280, 1.10f, 0.08f, 0.7f, 1.5f, 0 },
    { "BONGO HI",    "PERC", DK_CONGA, 450, 1.15f, 0.15f, 0.6f, 1.7f, 0 },
    { "BONGO LO",    "PERC", DK_CONGA, 330, 1.15f, 0.18f, 0.5f, 1.7f, 0 },
    { "TIMBALE",     "PERC", DK_CONGA, 600, 1.10f, 0.22f, 0.9f, 2.1f, 0 },
    // shakers     bpHz  Q  attack  decay  jingle
    { "SHAKER",      "PERC", DK_NOISE, 6500, 1.2f, 0.012f, 0.09f, 0.0f, 0 },
    { "MARACAS",     "PERC", DK_NOISE, 7500, 1.5f, 0.008f, 0.05f, 0.0f, 0 },
    { "TAMBOURINE",  "PERC", DK_NOISE, 5500, 0.8f, 0.002f, 0.25f, 0.8f, 0 },
    { "CABASA",      "PERC", DK_NOISE, 8500, 1.8f, 0.004f, 0.07f, 0.0f, 0 },
    // FM bells and metal     carrier  ratio  index  decay  indexDecay  pitchDrop
    { "BELL",        "PERC", DK_FM,  880, 3.50f, 4.0f, 1.20f, 0.30f, 0.0f },
    { "GLASS",       "PERC", DK_FM, 1320, 2.76f, 2.5f, 0.90f, 0.20f, 0.0f },
    { "TRIANGLE",    "PERC", DK_FM, 3000, 2.41f, 1.2f, 1.40f, 0.50f, 0.0f },
    { "METAL HIT",   "PERC", DK_FM,  400, 1.41f, 6.0f, 0.50f, 0.15f, 0.1f },
    { "FM TOM",      "PERC", DK_FM,  150, 1.50f, 3.0f, 0.30f, 0.10f, 1.0f },
    { "STEEL DRUM",  "PERC", DK_FM,  440, 2.00f, 2.0f, 0.60f, 0.25f, 0.0f },
    { "KALIMBA",     "PERC", DK_FM,  523, 4.00f, 1.5f, 0.50f, 0.10f, 0.0f },
    { "FM BLIP",     "PERC", DK_FM,  800, 2.00f, 5.0f, 0.10f, 0.05f, 0.5f },
    // ------------------------------------------------ FX      startHz endHz sweep decay wave drive
    { "LASER",       "FX", DK_ZAP, 5000,  300, 0.12f, 0.30f, 0.0f, 0.2f },
    { "ZAP DOWN",    "FX", DK_ZAP, 3000,  100, 0.20f, 0.35f, 0.6f, 0.4f },
    { "ZAP UP",      "FX", DK_ZAP,  200, 3000, 0.15f, 0.30f, 0.3f, 0.2f },
    { "BLEEP",       "FX", DK_ZAP, 1200, 1200, 0.01f, 0.12f, 0.0f, 0.0f },
    { "BLIP",        "FX", DK_ZAP, 2000,  800, 0.02f, 0.07f, 0.0f, 0.0f },
    { "DROP",        "FX", DK_ZAP,  800,   30, 0.40f, 0.90f, 0.0f, 0.3f },
    { "BUBBLE",      "FX", DK_ZAP,  300, 1200, 0.06f, 0.15f, 0.0f, 0.0f },
    // sweeps     startHz endHz time noise Q reverse
    { "RISER",       "FX", DK_SWEEP,  300, 9000, 1.40f, 0.9f, 3.0f, 1 },
    { "FALL",        "FX", DK_SWEEP, 8000,  200, 1.20f, 0.8f, 3.0f, 0 },
    { "NOISE SWELL", "FX", DK_SWEEP, 2000, 4000, 0.90f, 1.0f, 1.5f, 1 },
    { "WHOOSH",      "FX", DK_SWEEP,  500, 6000, 0.60f, 0.9f, 2.0f, 0 },
    { "REV CRASH",   "FX", DK_SWEEP, 6000, 2000, 1.20f, 1.0f, 0.8f, 1 },
    // glitches     bpHz  Q  decay  doubleMs
    { "GLITCH 1",    "FX", DK_GLITCH, 3000, 5, 0.020f,  0, 0, 0 },
    { "GLITCH 2",    "FX", DK_GLITCH, 1200, 8, 0.030f, 12, 0, 0 },
    { "GLITCH 3",    "FX", DK_GLITCH, 6000, 4, 0.012f,  6, 0, 0 },
    { "RADIO CLICK", "FX", DK_GLITCH, 2000, 2, 0.008f,  0, 0, 0 },
    { "STATIC",      "FX", DK_GLITCH, 4500, 1, 0.120f,  0, 0, 0 },
    // ------------------------------------------------ SYNTH hits   noteHz cutStart cutEnd reso decay drive
    { "ACID STAB",   "SYNTH", DK_ACID, 110, 5000, 300, 0.70f, 0.35f, 0.5f },
    { "ACID HIT LO", "SYNTH", DK_ACID,  55, 3000, 150, 0.80f, 0.50f, 0.6f },
    { "ACID ZAP",    "SYNTH", DK_ACID, 220, 8000, 200, 0.85f, 0.25f, 0.4f },
    { "SUB DROP",    "SYNTH", DK_ACID,  40,  200,  30, 0.10f, 1.20f, 0.2f },
    { "BASS PLUCK",  "SYNTH", DK_ACID,  82, 2500, 200, 0.40f, 0.30f, 0.3f },
    { "PWR STAB",    "SYNTH", DK_ACID, 165, 6000, 500, 0.50f, 0.40f, 0.7f },
    { "RAVE STAB",   "SYNTH", DK_ACID, 220, 7000, 800, 0.60f, 0.35f, 0.5f },
    { "WOBBLE HIT",  "SYNTH", DK_ACID,  73, 1800, 100, 0.90f, 0.60f, 0.5f },

    // ============================================================ added in v6 (appended, so older sound numbers stay valid)
    // ------------------------------------------------ KICKS, synthesised     f0   f1  pitchTau decay  drive click punch rumble
    // house: round, warm, 4/4
    { "HOUSE ROUND",     "KICK/HOUSE", DK_KICK2, 140, 52, 0.050f, 0.45f, 0.15f, 0.10f, 0.20f, 0.00f },
    { "HOUSE THUMP",     "KICK/HOUSE", DK_KICK2, 170, 55, 0.040f, 0.38f, 0.30f, 0.20f, 0.30f, 0.00f },
    { "HOUSE DEEP",      "KICK/HOUSE", DK_KICK2, 120, 45, 0.060f, 0.60f, 0.10f, 0.05f, 0.10f, 0.00f },
    { "CHICAGO KICK",    "KICK/HOUSE", DK_KICK2, 200, 58, 0.035f, 0.35f, 0.50f, 0.35f, 0.30f, 0.00f },
    { "DISCO KICK",      "KICK/HOUSE", DK_KICK2, 180, 62, 0.030f, 0.28f, 0.20f, 0.30f, 0.25f, 0.00f },
    { "FILTER HOUSE",    "KICK/HOUSE", DK_KICK2, 110, 50, 0.070f, 0.50f, 0.05f, 0.00f, 0.05f, 0.00f },
    { "BOUNCE",          "KICK/HOUSE", DK_KICK2, 190, 56, 0.045f, 0.40f, 0.35f, 0.25f, 0.50f, 0.00f },
    { "SOFT PUNCH",      "KICK/HOUSE", DK_KICK2, 150, 54, 0.040f, 0.33f, 0.15f, 0.15f, 0.35f, 0.00f },
    { "WARM KICK",       "KICK/HOUSE", DK_KICK2, 130, 48, 0.055f, 0.55f, 0.25f, 0.08f, 0.15f, 0.00f },
    { "TOOLY",           "KICK/HOUSE", DK_KICK2, 230, 60, 0.030f, 0.30f, 0.45f, 0.45f, 0.40f, 0.00f },
    // techno: hard, saturated, long tails
    { "TECHNO HARD",     "KICK/TECHNO", DK_KICK2, 320, 50, 0.025f, 0.40f, 0.75f, 0.50f, 0.30f, 0.00f },
    { "WAREHOUSE",       "KICK/TECHNO", DK_KICK2, 280, 48, 0.030f, 0.55f, 0.80f, 0.30f, 0.40f, 0.50f },
    { "RUMBLE",          "KICK/TECHNO", DK_KICK2, 250, 45, 0.030f, 0.60f, 0.60f, 0.20f, 0.30f, 0.90f },
    { "INDUSTRIAL KICK", "KICK/TECHNO", DK_KICK2, 400, 55, 0.015f, 0.30f, 1.00f, 0.70f, 0.50f, 0.20f },
    { "BERLIN",          "KICK/TECHNO", DK_KICK2, 300, 52, 0.028f, 0.45f, 0.70f, 0.40f, 0.30f, 0.40f },
    { "DETROIT",         "KICK/TECHNO", DK_KICK2, 230, 55, 0.035f, 0.35f, 0.40f, 0.30f, 0.20f, 0.00f },
    { "PEAK TIME KICK",  "KICK/TECHNO", DK_KICK2, 350, 52, 0.020f, 0.38f, 0.90f, 0.60f, 0.40f, 0.10f },
    { "MINIMAL KICK",    "KICK/TECHNO", DK_KICK2, 160, 58, 0.030f, 0.18f, 0.30f, 0.20f, 0.20f, 0.00f },
    { "ACID TECHNO KICK","KICK/TECHNO", DK_KICK2, 260, 50, 0.030f, 0.40f, 0.80f, 0.30f, 0.30f, 0.20f },
    { "DUB TECHNO KICK", "KICK/TECHNO", DK_KICK2, 150, 42, 0.060f, 0.90f, 0.30f, 0.10f, 0.10f, 0.80f },
    { "HYPNOTIC",        "KICK/TECHNO", DK_KICK2, 200, 48, 0.040f, 0.50f, 0.50f, 0.20f, 0.20f, 0.30f },
    { "RAW KICK",        "KICK/TECHNO", DK_KICK2, 450, 54, 0.018f, 0.32f, 1.00f, 0.80f, 0.60f, 0.00f },
    // UK garage: punchy, tight, mid-heavy
    { "UKG PUNCH",       "KICK/UKG", DK_KICK2, 180, 60, 0.030f, 0.25f, 0.35f, 0.35f, 0.50f, 0.00f },
    { "2-STEP",          "KICK/UKG", DK_KICK2, 200, 65, 0.025f, 0.22f, 0.30f, 0.40f, 0.60f, 0.00f },
    { "GARAGE BOX",      "KICK/UKG", DK_KICK2, 150, 70, 0.030f, 0.20f, 0.20f, 0.30f, 0.80f, 0.00f },
    { "SPEED GARAGE",    "KICK/UKG", DK_KICK2, 190, 58, 0.030f, 0.28f, 0.50f, 0.30f, 0.40f, 0.00f },
    { "BASSLINE KICK",   "KICK/UKG", DK_KICK2, 210, 55, 0.030f, 0.30f, 0.60f, 0.40f, 0.40f, 0.00f },
    { "SHUFFLE KICK",    "KICK/UKG", DK_KICK2, 170, 62, 0.035f, 0.24f, 0.25f, 0.30f, 0.55f, 0.00f },
    { "GRIME KICK",      "KICK/UKG", DK_KICK2, 170, 52, 0.040f, 0.30f, 0.40f, 0.20f, 0.30f, 0.00f },
    { "SUB GARAGE",      "KICK/UKG", DK_KICK2, 130, 48, 0.050f, 0.45f, 0.15f, 0.10f, 0.20f, 0.00f },
    { "SKIPPY",          "KICK/UKG", DK_KICK2, 220, 68, 0.022f, 0.18f, 0.35f, 0.45f, 0.60f, 0.00f },
    // jungle / drum and bass: fast, hard, bright click, sub tail
    { "JUNGLE PUNCH",    "KICK/JUNGLE", DK_KICK2, 350, 62, 0.020f, 0.30f, 0.50f, 0.60f, 0.40f, 0.00f },
    { "AMEN KICK",       "KICK/JUNGLE", DK_KICK2, 300, 70, 0.020f, 0.22f, 0.40f, 0.70f, 0.50f, 0.00f },
    { "RAGGA KICK",      "KICK/JUNGLE", DK_KICK2, 280, 58, 0.025f, 0.35f, 0.30f, 0.50f, 0.30f, 0.00f },
    { "DNB TIGHT",       "KICK/JUNGLE", DK_KICK2, 400, 65, 0.015f, 0.20f, 0.60f, 0.80f, 0.30f, 0.00f },
    { "LIQUID KICK",     "KICK/JUNGLE", DK_KICK2, 220, 55, 0.030f, 0.35f, 0.20f, 0.30f, 0.20f, 0.00f },
    { "NEURO KICK",      "KICK/JUNGLE", DK_KICK2, 500, 60, 0.015f, 0.30f, 0.90f, 0.70f, 0.30f, 0.00f },
    { "OLD SCHOOL JUNGLE","KICK/JUNGLE", DK_KICK2, 260, 80, 0.020f, 0.20f, 0.50f, 0.50f, 0.50f, 0.00f },
    { "BREAKBEAT KICK",  "KICK/JUNGLE", DK_KICK2, 240, 75, 0.022f, 0.24f, 0.40f, 0.60f, 0.60f, 0.00f },
    { "HARDCORE KICK",   "KICK/JUNGLE", DK_KICK2, 600, 58, 0.020f, 0.38f, 0.95f, 0.60f, 0.40f, 0.00f },
    // ------------------------------------------------ SNARES and CLAPS for the same worlds
    { "HOUSE SNARE",     "SNARE", DK_SNARE, 190, 0.11f, 0.80f, 0.20f, 1800, 0.8f },
    { "TECHNO SNARE",    "SNARE", DK_SNARE, 215, 0.08f, 0.90f, 0.12f, 2500, 1.0f },
    { "UKG SNARE",       "SNARE", DK_SNARE, 200, 0.08f, 0.85f, 0.16f, 2400, 0.9f },
    { "GARAGE SNAP",     "SNARE", DK_SNARE, 240, 0.05f, 0.80f, 0.09f, 3000, 1.0f },
    { "SHUFFLE SNARE",   "SNARE", DK_SNARE, 210, 0.07f, 0.90f, 0.14f, 2200, 0.9f },
    { "AMEN SNARE",      "SNARE", DK_SNARE, 230, 0.10f, 1.00f, 0.20f, 1800, 1.2f },
    { "JUNGLE CRACK",    "SNARE", DK_SNARE, 260, 0.06f, 1.10f, 0.13f, 2800, 1.4f },
    { "BREAK SNARE",     "SNARE", DK_SNARE, 190, 0.09f, 0.95f, 0.17f, 2000, 1.0f },
    { "RAGGA SNARE",     "SNARE", DK_SNARE, 220, 0.12f, 0.90f, 0.22f, 1500, 1.0f },
    { "NEURO SNARE",     "SNARE", DK_SNARE, 300, 0.05f, 1.00f, 0.12f, 3500, 1.6f },
    { "DUB SNARE",       "SNARE", DK_SNARE, 170, 0.16f, 0.75f, 0.28f, 1300, 0.6f },
    { "PEAK SNARE",      "SNARE", DK_SNARE, 225, 0.07f, 1.00f, 0.15f, 2600, 1.1f },
    { "HOUSE CLAP",      "CLAP", DK_CLAP, 4, 10, 0.20f, 1100, 1.1f, 0.9f },
    { "UKG CLAP",        "CLAP", DK_CLAP, 3,  7, 0.10f, 1700, 1.4f, 0.6f },
    { "TECHNO CLAP",     "CLAP", DK_CLAP, 4,  8, 0.14f, 1300, 1.3f, 0.7f },
    { "JUNGLE CLAP",     "CLAP", DK_CLAP, 2,  9, 0.09f, 1900, 1.6f, 0.5f },
    { "FINGER SNAP",     "CLAP", DK_CLAP, 1,  1, 0.035f, 2900, 3.5f, 0.9f },
    { "STACK CLAP",      "CLAP", DK_CLAP, 7, 12, 0.26f, 1000, 1.0f, 1.0f },
    // ------------------------------------------------ HATS
    { "HAT HOUSE",       "HAT", DK_HAT, 0.045f, 7800, 0.5f, 225, 18000, 0.0005f },
    { "HAT SHUFFLE",     "HAT", DK_HAT, 0.030f, 8500, 0.4f, 215, 19000, 0.0005f },
    { "HAT UKG",         "HAT", DK_HAT, 0.035f, 9000, 0.3f, 205, 19000, 0.0004f },
    { "HAT JUNGLE",      "HAT", DK_HAT, 0.050f, 6500, 0.6f, 215, 17000, 0.0007f },
    { "HAT DRY",         "HAT", DK_HAT, 0.022f, 9500, 0.2f, 205, 19000, 0.0003f },
    { "HAT CLOSED LO",   "HAT", DK_HAT, 0.060f, 5200, 0.7f, 190, 12000, 0.0010f },
    { "OPEN HOUSE",      "HAT", DK_HAT, 0.32f,  7200, 0.5f, 225, 18000, 0.0010f },
    { "OPEN UKG",        "HAT", DK_HAT, 0.26f,  8500, 0.3f, 215, 19000, 0.0007f },
    { "OPEN SIZZLE",     "HAT", DK_HAT, 0.55f,  6800, 0.4f, 205, 18000, 0.0012f },
    { "OPEN JUNGLE",     "HAT", DK_HAT, 0.30f,  6000, 0.6f, 215, 17000, 0.0010f },
    { "RIDE JUNGLE",     "CYMBAL", DK_HAT, 0.80f, 4800, 0.9f, 320, 16000, 0.0010f },
    { "CRASH SHORT",     "CYMBAL", DK_HAT, 0.90f, 5500, 0.5f, 245, 18000, 0.0015f },
    // ------------------------------------------------ TOMS
    { "TRIBAL LO",       "TOM", DK_TOM, 130,  70, 0.055f, 0.60f, 0.10f, 0.10f },
    { "TRIBAL MID",      "TOM", DK_TOM, 180, 100, 0.050f, 0.50f, 0.10f, 0.10f },
    { "TRIBAL HI",       "TOM", DK_TOM, 250, 150, 0.045f, 0.40f, 0.10f, 0.10f },
    { "TIMBA TOM",       "TOM", DK_TOM, 210, 120, 0.040f, 0.55f, 0.20f, 0.20f },
    { "DRY TOM",         "TOM", DK_TOM, 190, 110, 0.040f, 0.22f, 0.25f, 0.10f },
    { "DEEP FLOOR",      "TOM", DK_TOM, 100,  52, 0.070f, 0.85f, 0.15f, 0.15f },
    { "PERC TOM HI",     "TOM", DK_TOM, 420, 260, 0.030f, 0.20f, 0.05f, 0.05f },
    { "PERC TOM LO",     "TOM", DK_TOM, 300, 170, 0.035f, 0.24f, 0.05f, 0.05f },
    { "ELEC TOM LONG",   "TOM", DK_TOM, 260,  80, 0.040f, 0.80f, 0.00f, 0.35f },
    { "RUSH TOM",        "TOM", DK_TOM, 330, 140, 0.030f, 0.30f, 0.10f, 0.40f },
    // ------------------------------------------------ PERCUSSION: congas, bongos, djembe, tabla      freq  drop decay slap mode2
    { "CONGA OPEN",      "PERC/CONGA", DK_CONGA, 300, 1.15f, 0.30f, 0.35f, 1.6f, 0 },
    { "CONGA SLAP",      "PERC/CONGA", DK_CONGA, 380, 1.30f, 0.12f, 1.00f, 2.0f, 0 },
    { "CONGA BASS",      "PERC/CONGA", DK_CONGA, 170, 1.20f, 0.38f, 0.30f, 1.5f, 0 },
    { "CONGA TONE",      "PERC/CONGA", DK_CONGA, 260, 1.15f, 0.22f, 0.50f, 1.6f, 0 },
    { "CONGA HEEL",      "PERC/CONGA", DK_CONGA, 200, 1.10f, 0.10f, 0.60f, 1.5f, 0 },
    { "TUMBA",           "PERC/CONGA", DK_CONGA, 140, 1.25f, 0.42f, 0.30f, 1.5f, 0 },
    { "QUINTO",          "PERC/CONGA", DK_CONGA, 420, 1.15f, 0.20f, 0.60f, 1.8f, 0 },
    { "BONGO OPEN HI",   "PERC/BONGO", DK_CONGA, 520, 1.12f, 0.16f, 0.50f, 1.8f, 0 },
    { "BONGO SLAP",      "PERC/BONGO", DK_CONGA, 560, 1.25f, 0.08f, 1.00f, 2.1f, 0 },
    { "BONGO MUTE",      "PERC/BONGO", DK_CONGA, 480, 1.10f, 0.06f, 0.60f, 1.7f, 0 },
    { "BONGO OPEN LO",   "PERC/BONGO", DK_CONGA, 360, 1.12f, 0.20f, 0.40f, 1.7f, 0 },
    { "BONGO TIGHT",     "PERC/BONGO", DK_CONGA, 620, 1.10f, 0.05f, 0.70f, 1.9f, 0 },
    { "BONGO ROLL LO",   "PERC/BONGO", DK_CONGA, 300, 1.10f, 0.12f, 0.30f, 1.6f, 0 },
    { "DJEMBE BASS",     "PERC/WORLD", DK_CONGA, 110, 1.50f, 0.45f, 0.30f, 1.6f, 0 },
    { "DJEMBE TONE",     "PERC/WORLD", DK_CONGA, 240, 1.25f, 0.22f, 0.50f, 1.9f, 0 },
    { "DJEMBE SLAP",     "PERC/WORLD", DK_CONGA, 420, 1.20f, 0.12f, 1.00f, 2.3f, 0 },
    { "TABLA NA",        "PERC/WORLD", DK_CONGA, 520, 1.05f, 0.20f, 0.20f, 2.3f, 0 },
    { "TABLA TIN",       "PERC/WORLD", DK_CONGA, 700, 1.04f, 0.26f, 0.15f, 2.4f, 0 },
    { "TABLA GE",        "PERC/WORLD", DK_CONGA, 130, 1.80f, 0.50f, 0.30f, 1.5f, 0 },
    { "TIMBALE LO",      "PERC/LATIN", DK_CONGA, 450, 1.10f, 0.24f, 0.90f, 2.1f, 0 },
    { "TIMBALE HI",      "PERC/LATIN", DK_CONGA, 720, 1.08f, 0.20f, 1.00f, 2.2f, 0 },
    // wood and latin
    { "CLAVE HI",        "PERC/LATIN", DK_WOOD, 3000, 4200, 0.08f, 0.3f, 0, 0 },
    { "CLAVE LO",        "PERC/LATIN", DK_WOOD, 2200, 3300, 0.12f, 0.3f, 0, 0 },
    { "TEMPLE BLOCK",    "PERC/LATIN", DK_WOOD,  900, 1900, 0.14f, 0.3f, 0, 0 },
    { "WOOD PERC LO",    "PERC/HOUSE", DK_WOOD,  600, 1300, 0.10f, 0.2f, 0, 0 },
    { "WOOD PERC HI",    "PERC/HOUSE", DK_WOOD, 1800, 3600, 0.06f, 0.4f, 0, 0 },
    { "CUICA-ISH",       "PERC/LATIN", DK_ZAP,  300,  600, 0.12f, 0.28f, 0.0f, 0.1f },
    { "COWBELL HOUSE",   "PERC/LATIN", DK_COWBELL, 560, 845, 0.18f, 2800, 1.4f, 0.6f },
    { "COWBELL MUTE",    "PERC/LATIN", DK_COWBELL, 520, 780, 0.07f, 2400, 1.8f, 0.8f },
    { "AGOGO MUTE",      "PERC/LATIN", DK_COWBELL, 760, 1140, 0.12f, 2400, 2.0f, 0.5f },
    // shakers
    { "EGG SHAKER",      "PERC/SHAKER", DK_NOISE, 7000, 1.0f, 0.015f, 0.060f, 0.0f, 0 },
    { "SEED SHAKER",     "PERC/SHAKER", DK_NOISE, 5500, 0.9f, 0.020f, 0.100f, 0.0f, 0 },
    { "TUBE SHAKER",     "PERC/SHAKER", DK_NOISE, 4500, 0.7f, 0.030f, 0.140f, 0.0f, 0 },
    { "SHAKER TIGHT",    "PERC/SHAKER", DK_NOISE, 8000, 1.4f, 0.006f, 0.035f, 0.0f, 0 },
    { "SHAKER SWISH",    "PERC/SHAKER", DK_NOISE, 6000, 0.8f, 0.040f, 0.160f, 0.0f, 0 },
    { "TAMB SHAKE",      "PERC/SHAKER", DK_NOISE, 6500, 0.9f, 0.005f, 0.180f, 1.0f, 0 },
    { "SHAKER HOUSE",    "PERC/SHAKER", DK_NOISE, 7500, 1.2f, 0.010f, 0.055f, 0.0f, 0 },
    { "SHAKER LOOSE",    "PERC/SHAKER", DK_NOISE, 5000, 0.6f, 0.025f, 0.200f, 0.4f, 0 },
    // scrapers and rattles   rateStart  rateEnd  bpHz  Q  length  toothDecay  ring  shape
    { "GUIRO SHORT",     "PERC/LATIN", DK_RATTLE, 22, 34, 5200, 1.2f, 0.18f, 0.010f, 0.0f, 0.4f },
    { "GUIRO LONG",      "PERC/LATIN", DK_RATTLE, 20, 28, 4800, 1.2f, 0.45f, 0.012f, 0.0f, 0.5f },
    { "RATCHET",         "PERC/LATIN", DK_RATTLE, 30, 60, 3600, 1.0f, 0.40f, 0.008f, 0.0f, 0.2f },
    { "VIBRASLAP",       "PERC/LATIN", DK_RATTLE, 55, 26, 3200, 2.0f, 0.90f, 0.014f, 0.6f, 1.0f },
    { "RATTLE SEEDS",    "PERC/WORLD", DK_RATTLE, 40, 40, 6000, 0.9f, 0.30f, 0.006f, 0.0f, 0.8f },
    { "BONE RATTLE",     "PERC/WORLD", DK_RATTLE, 34, 18, 2800, 1.6f, 0.55f, 0.016f, 0.2f, 0.9f },
    // tonal house percs: short, round, groovy
    { "PERC BLIP LO",    "PERC/HOUSE", DK_ZAP,  380,  250, 0.020f, 0.090f, 0.0f, 0.0f },
    { "PERC BLIP HI",    "PERC/HOUSE", DK_ZAP,  900,  600, 0.020f, 0.070f, 0.0f, 0.0f },
    { "PERC POP",        "PERC/HOUSE", DK_ZAP,  300,   60, 0.030f, 0.080f, 0.0f, 0.1f },
    { "DROP PERC",       "PERC/HOUSE", DK_ZAP, 1500,   90, 0.050f, 0.140f, 0.0f, 0.1f },
    { "TICK BLIP",       "PERC/HOUSE", DK_ZAP, 2400, 1800, 0.008f, 0.040f, 0.2f, 0.2f },
    { "WATER DROP",      "PERC/HOUSE", DK_ZAP,  500, 1500, 0.045f, 0.120f, 0.0f, 0.0f },
    { "TOM PERC",        "PERC/HOUSE", DK_FM,   180, 1.50f, 2.0f, 0.18f, 0.06f, 0.6f },
    { "FM CONGA",        "PERC/HOUSE", DK_FM,   260, 1.00f, 2.5f, 0.20f, 0.04f, 0.5f },
    { "BOTTLE",          "PERC/HOUSE", DK_MODAL, 700, 4, 0.30f, 0.15f, 0.30f, 1.00f, 0.0f, 0.0f },
    { "BAMBOO",          "PERC/HOUSE", DK_MODAL, 520, 0, 0.22f, 0.20f, 0.50f, 1.00f, 0.0f, 0.0f },
    { "MARIMBA HIT",     "PERC/HOUSE", DK_MODAL, 220, 0, 0.45f, 0.10f, 0.20f, 1.00f, 0.0f, 0.0f },
    { "XYLO HIT",        "PERC/HOUSE", DK_MODAL, 880, 0, 0.30f, 0.45f, 0.35f, 1.00f, 0.0f, 0.0f },
    { "KALIMBA TINE",    "PERC/HOUSE", DK_MODAL, 440, 0, 0.55f, 0.05f, 0.15f, 1.00f, 3.0f, 0.0f },
    { "FOOT STOMP",      "PERC/HOUSE", DK_KICK2, 120, 70, 0.015f, 0.12f, 0.00f, 0.40f, 0.30f, 0.00f },
    { "BODY HIT",        "PERC/HOUSE", DK_KICK2, 200, 90, 0.015f, 0.10f, 0.10f, 0.60f, 0.50f, 0.00f },
    // ------------------------------------------------ METAL: clangs, bells, bowls, experimental     base  table  decay  bright  strike  stretch  beat
    { "CLANG PLATE",     "METAL/CLANG", DK_MODAL, 420, 1, 0.80f, 0.60f, 0.60f, 1.00f, 0.0f, 0.0f },
    { "CLANG LOW",       "METAL/CLANG", DK_MODAL, 180, 1, 1.20f, 0.50f, 0.70f, 1.00f, 0.0f, 0.0f },
    { "ANVIL",           "METAL/CLANG", DK_MODAL, 420, 8, 0.90f, 0.80f, 0.80f, 1.00f, 0.0f, 0.0f },
    { "PIPE HIT",        "METAL/CLANG", DK_MODAL, 260, 4, 0.50f, 0.30f, 0.50f, 1.00f, 0.0f, 0.0f },
    { "TUBE BELL",       "METAL/BELL", DK_MODAL, 330, 0, 1.80f, 0.40f, 0.30f, 1.00f, 0.0f, 0.0f },
    { "GONG SMALL",      "METAL/BELL", DK_MODAL, 180, 6, 2.50f, 0.50f, 0.50f, 1.00f, 4.0f, 0.0f },
    { "SINGING BOWL",    "METAL/BELL", DK_MODAL, 420, 3, 3.00f, 0.30f, 0.10f, 1.00f, 6.0f, 0.0f },
    { "GLASS HIT",       "METAL/BELL", DK_MODAL, 1100, 5, 0.90f, 0.50f, 0.30f, 1.00f, 0.0f, 0.0f },
    { "CHURCH BELL",     "METAL/BELL", DK_MODAL, 220, 2, 3.00f, 0.50f, 0.40f, 1.00f, 3.0f, 0.0f },
    { "HAND BELL",       "METAL/BELL", DK_MODAL, 880, 2, 1.60f, 0.45f, 0.30f, 1.00f, 2.0f, 0.0f },
    { "TIN CAN",         "METAL/CLANG", DK_MODAL, 850, 1, 0.12f, 0.30f, 0.60f, 1.00f, 0.0f, 0.0f },
    { "SAW BLADE",       "METAL/CLANG", DK_MODAL, 500, 1, 1.40f, 0.70f, 0.50f, 1.00f, 9.0f, 0.0f },
    { "TRAIN RAIL",      "METAL/CLANG", DK_MODAL, 300, 8, 1.60f, 0.65f, 0.60f, 1.15f, 5.0f, 0.0f },
    { "OIL DRUM",        "METAL/CLANG", DK_MODAL, 150, 7, 0.45f, 0.40f, 0.70f, 1.00f, 0.0f, 0.0f },
    { "DETUNED CLANG",   "METAL/EXPERIMENT", DK_MODAL, 330, 1, 1.00f, 0.60f, 0.40f, 1.40f, 14.0f, 0.0f },
    { "STRETCH BELL",    "METAL/EXPERIMENT", DK_MODAL, 440, 2, 1.80f, 0.55f, 0.30f, 1.35f, 4.0f, 0.0f },
    { "SUB GONG",        "METAL/EXPERIMENT", DK_MODAL,  70, 6, 3.00f, 0.35f, 0.40f, 1.00f, 5.0f, 0.0f },
    { "RING HIT 1",      "METAL/EXPERIMENT", DK_RINGM, 420, 187, 0.40f, 0.30f, 0.30f, 0.50f, 0.5f, 0.0f },
    { "RING HIT 2",      "METAL/EXPERIMENT", DK_RINGM, 900, 613, 0.25f, 0.20f, 0.50f, 1.00f, 0.3f, 0.0f },
    { "RING HIT 3",      "METAL/EXPERIMENT", DK_RINGM, 150, 233, 0.60f, 0.10f, 0.40f, 2.00f, 0.7f, 0.0f },
    { "RING HIT 4",      "METAL/EXPERIMENT", DK_RINGM, 1500, 1111, 0.18f, 0.40f, 0.30f, 0.00f, 0.0f, 0.0f },
    { "ROBOT CLANK",     "METAL/EXPERIMENT", DK_RINGM, 260, 340, 0.22f, 0.30f, 0.80f, 3.00f, 0.8f, 0.0f },
    { "METAL SCRAPE",    "METAL/EXPERIMENT", DK_RATTLE, 90, 140, 6200, 2.5f, 0.35f, 0.004f, 0.0f, 0.3f },
    { "CHAIN RATTLE",    "METAL/EXPERIMENT", DK_RATTLE, 28, 20, 5200, 2.0f, 0.55f, 0.012f, 0.3f, 0.9f },
    { "SHIMMER HIT",     "METAL/EXPERIMENT", DK_FM, 2200, 3.17f, 3.0f, 1.00f, 0.60f, 0.0f },
    { "FM CLUSTER",      "METAL/EXPERIMENT", DK_FM,  600, 1.89f, 7.0f, 0.60f, 0.35f, 0.0f },
    { "SONAR PING",      "METAL/EXPERIMENT", DK_ZAP, 1400, 1300, 0.30f, 1.30f, 0.0f, 0.0f },
    { "GLITCH 4",        "FX", DK_GLITCH, 8000, 6, 0.010f, 3, 0, 0 },
    { "GLITCH 5",        "FX", DK_GLITCH, 700, 10, 0.035f, 20, 0, 0 },
    { "DATA BURST",      "FX", DK_GLITCH, 5200, 3, 0.060f, 7, 0, 0 },
};

constexpr int kNumDrumSamples = (int) (sizeof (kDrumRecipes) / sizeof (kDrumRecipes[0]));
constexpr int kNumPads = 8;                         // HEARTBREAK has eight pads
constexpr int kUserSample = kNumDrumSamples;        // sound number that means "the sample you loaded"

// category order for menus
inline constexpr const char* kDrumCategories[] = { "KICK", "SNARE", "CLAP", "RIM", "HAT", "CYMBAL", "TOM", "PERC", "METAL", "FX", "SYNTH" };
constexpr int kNumDrumCategories = (int) (sizeof (kDrumCategories) / sizeof (kDrumCategories[0]));

// ============================================================================================ renderer
namespace drumsynth
{
    constexpr double kLibSr = 44100.0;
    constexpr float  kPi = 3.14159265358979f;

    struct Rng
    {
        uint32_t s;
        explicit Rng (uint32_t seed) : s (seed * 2654435761u + 12345u) {}
        float next() { s = s * 1664525u + 1013904223u; return (float) (int32_t) (s >> 8) / 8388608.0f - 1.0f; }
    };

    // trapezoidal state-variable filter
    struct Svf
    {
        float ic1 = 0, ic2 = 0, lp = 0, bp = 0, hp = 0;
        void run (float x, float fc, float q, float sr = (float) kLibSr)
        {
            const float g = std::tan (kPi * std::min (fc, 0.45f * sr) / sr);
            const float k = 1.0f / std::max (q, 0.05f);
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float v3 = x - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            lp = v2; bp = v1; hp = x - k * v1 - v2;
        }
    };

    inline float env60 (float t, float decay)            // reaches -60 dB after `decay` seconds
    {
        return std::exp (-6.9078f * t / std::max (decay, 1.0e-4f));
    }

    inline float catTrim (const char* cat)
    {
        std::string c (cat);
        c = c.substr (0, c.find ('/'));
        if (c == "KICK")   return 1.00f;
        if (c == "SNARE")  return 0.90f;
        if (c == "CLAP")   return 0.80f;
        if (c == "RIM")    return 0.75f;
        if (c == "HAT")    return 0.55f;
        if (c == "CYMBAL") return 0.50f;
        if (c == "TOM")    return 0.90f;
        if (c == "PERC")   return 0.70f;
        if (c == "FX")     return 0.60f;
        if (c == "METAL")  return 0.70f;
        return 0.80f;
    }

    inline std::vector<float> render (const DrumRecipe& r)
    {
        const float sr = (float) kLibSr;
        uint32_t seed = 7;
        for (const char* p = r.name; *p; ++p) seed = seed * 31u + (uint32_t) *p;
        Rng rng (seed);

        float seconds = 0.5f;
        switch (r.kind)
        {
            case DK_KICK:    seconds = r.d * 1.10f + 0.02f; break;
            case DK_SNARE:   seconds = std::max (r.b, r.d) * 1.15f + 0.02f; break;
            case DK_CLAP:    seconds = r.a * r.b * 0.001f + r.c * 1.15f + 0.02f; break;
            case DK_HAT:     seconds = r.a * 1.15f + 0.02f; break;
            case DK_TOM:     seconds = r.d * 1.10f + 0.02f; break;
            case DK_FM:      seconds = r.d * 1.10f + 0.02f; break;
            case DK_WOOD:    seconds = r.c * 1.20f + 0.01f; break;
            case DK_COWBELL: seconds = r.c * 1.10f + 0.02f; break;
            case DK_NOISE:   seconds = r.c + r.d * 1.15f + 0.02f; break;
            case DK_CONGA:   seconds = r.c * 1.15f + 0.02f; break;
            case DK_SWEEP:   seconds = r.c + (r.f > 0.5f ? 0.02f : 0.25f); break;
            case DK_ZAP:     seconds = std::max (r.d, r.c) * 1.10f + 0.02f; break;
            case DK_ACID:    seconds = r.e * 1.20f + 0.02f; break;
            case DK_GLITCH:  seconds = r.c * 1.2f + r.d * 0.001f + 0.02f; break;
            case DK_KICK2:   seconds = std::max (r.d * 1.10f, r.h > 0.0f ? r.d * 1.9f : 0.0f) + 0.02f; break;
            case DK_MODAL:   seconds = std::min (4.0f, r.c * 1.15f + 0.03f); break;
            case DK_RATTLE:  seconds = r.e + std::max (r.f * 3.0f, r.g > 0.0f ? r.e * 0.4f : 0.0f) + 0.04f; break;
            case DK_RINGM:   seconds = r.c * 1.10f + 0.02f; break;
            default: break;
        }
        const int n = std::max (64, (int) (seconds * sr));
        std::vector<float> y ((size_t) n, 0.0f);

        switch (r.kind)
        {
            case DK_KICK: case DK_TOM:
            {
                const bool tom = r.kind == DK_TOM;
                float phase = 0.0f, phase2 = 0.0f;
                const float decay = r.d, drive = tom ? r.f : r.e;
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / sr;
                    const float f = r.b + (r.a - r.b) * std::exp (-t / std::max (r.c, 1.0e-3f));
                    phase += f / sr; phase -= std::floor (phase);
                    float s = std::sin (2.0f * kPi * phase) * env60 (t, decay);
                    if (tom)
                    {
                        phase2 += f * 2.3f / sr; phase2 -= std::floor (phase2);
                        s += 0.25f * std::sin (2.0f * kPi * phase2) * env60 (t, decay * 0.3f);
                        s += r.e * rng.next() * env60 (t, 0.02f) * 0.6f;                   // stick noise
                    }
                    else
                    {
                        s += r.f * rng.next() * env60 (t, 0.004f);                        // beater click
                    }
                    const float g = 1.0f + drive * 9.0f;
                    y[(size_t) i] = std::tanh (s * g) / std::tanh (g);
                }
                break;
            }
            case DK_SNARE:
            {
                float p1 = 0.0f, p2 = 0.0f;
                Svf hp;
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / sr;
                    const float f = r.a * (1.0f + r.f * std::exp (-t / 0.012f));
                    p1 += f / sr; p1 -= std::floor (p1);
                    p2 += f * 1.83f / sr; p2 -= std::floor (p2);
                    const float body = (0.65f * std::sin (2.0f * kPi * p1) + 0.35f * std::sin (2.0f * kPi * p2)) * env60 (t, r.b);
                    hp.run (rng.next(), r.e, 0.8f);
                    const float noise = hp.hp * env60 (t, r.d) * r.c;
                    y[(size_t) i] = std::tanh ((body * 0.9f + noise * 1.1f) * 1.4f);
                }
                break;
            }
            case DK_CLAP:
            {
                Svf bp;
                const int bursts = std::max (1, (int) r.a);
                const float spacing = r.b * 0.001f;
                const float lastT = (bursts - 1) * spacing;
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / sr;
                    bp.run (rng.next(), r.d, r.e + 0.4f);
                    float env = 0.0f;
                    for (int k = 0; k < bursts; ++k)
                        if (t >= k * spacing) env += std::exp (-(t - k * spacing) / 0.0035f) * (k == bursts - 1 ? 0.0f : 1.0f);
                    if (t >= lastT) env += r.f * env60 (t - lastT, r.c) + std::exp (-(t - lastT) / 0.004f);
                    y[(size_t) i] = bp.bp * env * 2.2f;
                }
                break;
            }
            case DK_HAT:
            {
                static const float ratios[6] = { 1.0f, 1.4826f, 1.8003f, 2.5460f, 2.6303f, 3.8967f };
                float ph[6] = {};
                Svf hp, lp;
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / sr;
                    float m = 0.0f;
                    for (int k = 0; k < 6; ++k)
                    {
                        ph[k] += r.d * ratios[k] / sr; ph[k] -= std::floor (ph[k]);
                        m += ph[k] < 0.5f ? 1.0f : -1.0f;
                    }
                    m *= 0.25f;
                    const float x = m * r.c + rng.next() * (1.0f - r.c) * 0.8f;
                    hp.run (x, r.b, 0.9f);
                    lp.run (hp.hp, r.e, 0.7f);
                    const float att = r.f > 0.0f ? std::min (1.0f, t / r.f) : 1.0f;
                    const float e = att * (env60 (t, r.a) * 0.75f + env60 (t, r.a * 0.25f) * 0.25f);
                    y[(size_t) i] = lp.lp * e;
                }
                break;
            }
            case DK_FM:
            {
                float pc = 0.0f, pm = 0.0f;
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / sr;
                    const float f = r.a * (1.0f + r.f * std::exp (-t / 0.02f));
                    pc += f / sr; pc -= std::floor (pc);
                    pm += f * r.b / sr; pm -= std::floor (pm);
                    const float idx = r.c * env60 (t, r.e);
                    y[(size_t) i] = std::sin (2.0f * kPi * pc + idx * std::sin (2.0f * kPi * pm)) * env60 (t, r.d);
                }
                break;
            }
            case DK_WOOD:
            {
                float p1 = 0, p2 = 0;
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / sr;
                    p1 += r.a / sr; p1 -= std::floor (p1);
                    p2 += r.b / sr; p2 -= std::floor (p2);
                    float s = std::sin (2.0f * kPi * p1) * env60 (t, r.c) + 0.6f * std::sin (2.0f * kPi * p2) * env60 (t, r.c * 0.55f);
                    s += r.d * rng.next() * env60 (t, 0.003f);
                    y[(size_t) i] = s;
                }
                break;
            }
            case DK_COWBELL:
            {
                float p1 = 0, p2 = 0;
                Svf bp;
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / sr;
                    p1 += r.a / sr; p1 -= std::floor (p1);
                    p2 += r.b / sr; p2 -= std::floor (p2);
                    const float sq = (p1 < 0.5f ? 1.0f : -1.0f) + (p2 < 0.5f ? 1.0f : -1.0f);
                    bp.run (sq, r.d, r.e + 0.5f);
                    const float e = 0.55f * std::exp (-t / 0.006f) + 0.45f * env60 (t, r.c);
                    y[(size_t) i] = bp.bp * e * (1.0f + r.f * std::exp (-t / 0.002f));
                }
                break;
            }
            case DK_NOISE:
            {
                Svf bp;
                float pj[3] = {};
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / sr;
                    bp.run (rng.next(), r.a, r.b + 0.3f);
                    const float att = std::min (1.0f, t / std::max (r.c, 1.0e-4f));
                    const float e = att * (t < r.c ? 1.0f : env60 (t - r.c, r.d));
                    float s = bp.bp * e;
                    if (r.e > 0.0f)
                    {
                        static const float jf[3] = { 5500.0f, 7200.0f, 9100.0f };
                        for (int k = 0; k < 3; ++k)
                        {
                            pj[k] += jf[k] / sr; pj[k] -= std::floor (pj[k]);
                            s += r.e * 0.12f * std::sin (2.0f * kPi * pj[k]) * att * env60 (t, r.d * 1.3f);
                        }
                    }
                    y[(size_t) i] = s * 1.5f;
                }
                break;
            }
            case DK_CONGA:
            {
                float p1 = 0, p2 = 0;
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / sr;
                    const float f = r.a * (1.0f + (r.b - 1.0f) * std::exp (-t / 0.015f));
                    p1 += f / sr; p1 -= std::floor (p1);
                    p2 += f * r.e / sr; p2 -= std::floor (p2);
                    float s = std::sin (2.0f * kPi * p1) * env60 (t, r.c) + 0.3f * std::sin (2.0f * kPi * p2) * env60 (t, r.c * 0.4f);
                    s += r.d * rng.next() * env60 (t, 0.006f) * 0.7f;
                    y[(size_t) i] = s;
                }
                break;
            }
            case DK_SWEEP:
            {
                Svf bp;
                float saw = 0.0f;
                const bool riser = r.f > 0.5f;
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / sr;
                    const float u = std::min (1.0f, t / r.c);
                    const float fc = r.a * std::pow (r.b / r.a, u);
                    saw += 110.0f / sr; saw -= std::floor (saw);
                    const float src = r.d * rng.next() + (1.0f - r.d) * (2.0f * saw - 1.0f);
                    bp.run (src, fc, r.e);
                    const float e = riser ? std::pow (u, 2.0f) : env60 (t, r.c * 0.8f);
                    const float tail = (i > n - (int) (0.02f * sr)) ? (float) (n - i) / (0.02f * sr) : 1.0f;
                    y[(size_t) i] = bp.bp * e * tail * 1.4f;
                }
                break;
            }
            case DK_ZAP:
            {
                float phase = 0.0f;
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / sr;
                    const float f = r.b + (r.a - r.b) * std::exp (-t / std::max (r.c, 1.0e-3f));
                    phase += f / sr; phase -= std::floor (phase);
                    const float s = (1.0f - r.e) * std::sin (2.0f * kPi * phase) + r.e * (2.0f * phase - 1.0f);
                    const float g = 1.0f + r.f * 6.0f;
                    y[(size_t) i] = std::tanh (s * g) / std::tanh (g) * env60 (t, r.d);
                }
                break;
            }
            case DK_ACID:
            {
                Svf lp;
                float phase = 0.0f;
                const int harm = std::max (4, std::min (60, (int) (9000.0f / r.a)));
                const float q = 0.7f + r.d * 11.0f;
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / sr;
                    phase += r.a / sr; phase -= std::floor (phase);
                    float saw = 0.0f;
                    for (int h = 1; h <= harm; ++h) saw += std::sin (2.0f * kPi * phase * (float) h) / (float) h;
                    saw *= 0.55f;
                    const float fc = r.c + (r.b - r.c) * std::exp (-t / std::max (r.e * 0.25f, 1.0e-3f));
                    lp.run (saw, fc, q);
                    const float g = 1.0f + r.f * 5.0f;
                    y[(size_t) i] = std::tanh (lp.lp * g * 0.8f) / std::tanh (g * 0.8f) * env60 (t, r.e);
                }
                break;
            }
            case DK_GLITCH:
            {
                Svf bp;
                const int dbl = (int) (r.d * 0.001f * sr);
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / sr;
                    bp.run (rng.next(), r.a, r.b);
                    float e = env60 (t, r.c);
                    if (dbl > 0 && i >= dbl) e += 0.7f * env60 (t - (float) dbl / sr, r.c);
                    y[(size_t) i] = bp.bp * e * 1.6f;
                }
                break;
            }
            case DK_KICK2:
            {
                // a synthesised kick: swept sine body, a short second-harmonic "thump", a beater click, drive,
                // and (for techno) a filtered rumble that swells after the hit
                float phase = 0.0f;
                Svf clickHp, rumLp;
                const float g = 1.0f + r.e * 9.0f, gNorm = 1.0f / std::tanh (g);
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / sr;
                    const float f = r.b + (r.a - r.b) * std::exp (-t / std::max (r.c, 1.0e-3f));
                    phase += f / sr; phase -= std::floor (phase);
                    const float w = 2.0f * kPi * phase;
                    float s = std::sin (w) * env60 (t, r.d);
                    s += r.g * 0.45f * std::sin (2.0f * w + 0.6f) * env60 (t, r.d * 0.16f);
                    clickHp.run (rng.next(), 2500.0f, 0.8f);
                    s += r.f * 0.9f * clickHp.hp * env60 (t, 0.006f);
                    float out = std::tanh (s * g) * gNorm;
                    if (r.h > 0.0f)
                    {
                        rumLp.run (rng.next(), 85.0f, 0.9f);
                        out += r.h * 9.0f * rumLp.lp * (1.0f - std::exp (-t / 0.035f)) * env60 (t, r.d * 1.8f);
                    }
                    y[(size_t) i] = out;
                }
                break;
            }
            case DK_MODAL:
            {
                // a bank of decaying sine partials at the frequency ratios of a struck object
                static const float kTable[9][10] = {
                    { 1.00f, 2.756f, 5.404f, 8.933f, 13.34f, 18.64f, 0, 0, 0, 0 },                       // 0 bar (marimba, vibes)
                    { 1.00f, 1.43f, 2.19f, 2.74f, 3.31f, 4.16f, 5.07f, 6.31f, 7.9f, 9.4f },              // 1 metal plate
                    { 0.50f, 1.00f, 1.19f, 1.50f, 2.00f, 2.51f, 2.66f, 3.30f, 4.17f, 5.4f },             // 2 bell
                    { 1.00f, 2.71f, 5.15f, 8.40f, 12.3f, 0, 0, 0, 0, 0 },                                // 3 bowl
                    { 1.00f, 2.00f, 3.02f, 4.10f, 5.22f, 6.4f, 0, 0, 0, 0 },                             // 4 pipe / bottle
                    { 1.00f, 2.32f, 4.25f, 6.63f, 9.38f, 0, 0, 0, 0, 0 },                                // 5 glass
                    { 1.00f, 1.17f, 1.42f, 1.67f, 2.02f, 2.31f, 2.64f, 3.12f, 3.57f, 4.10f },            // 6 gong
                    { 1.00f, 1.59f, 2.14f, 2.30f, 2.65f, 2.92f, 3.16f, 3.50f, 0, 0 },                    // 7 drum shell
                    { 1.00f, 1.52f, 2.89f, 3.77f, 5.12f, 6.63f, 8.20f, 0, 0, 0 } };                      // 8 anvil
                const int mode = std::clamp ((int) r.b, 0, 8);
                const float bright = std::clamp (r.d, 0.0f, 1.0f);
                struct Partial { double s = 0, c = 1, ds = 0, dc = 1, amp = 0, decay = 0; };
                std::vector<Partial> parts;
                const int beating = r.g > 0.0f ? 2 : 1;
                for (int k = 0; k < 10; ++k)
                {
                    const float ratio = kTable[mode][k];
                    if (ratio <= 0.0f) break;
                    const float stretch = r.f > 0.0f ? r.f : 1.0f;
                    for (int b = 0; b < beating; ++b)
                    {
                        const double hz = (double) r.a * std::pow ((double) ratio, (double) stretch) * (b == 0 ? 1.0 : std::pow (2.0, (double) r.g / 1200.0));
                        if (hz > 0.45 * sr) continue;
                        Partial p;
                        const double w = 2.0 * 3.14159265358979 * hz / sr;
                        p.ds = std::sin (w); p.dc = std::cos (w);
                        p.amp = std::pow (1.0 + k, -(0.30 + (1.0 - bright) * 1.7)) * (b == 0 ? 1.0 : 0.7);
                        p.decay = std::exp (-6.9078 / (std::max (1.0e-3, (double) r.c * std::pow (1.0 + k, -(0.40 + (1.0 - bright) * 1.1))) * sr));
                        parts.push_back (p);
                    }
                }
                Svf strike;
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / sr;
                    double sum = 0.0;
                    for (auto& p : parts)
                    {
                        sum += p.s * p.amp;
                        const double ns = p.s * p.dc + p.c * p.ds, nc = p.c * p.dc - p.s * p.ds;
                        p.s = ns * p.decay; p.c = nc * p.decay;
                    }
                    strike.run (rng.next(), std::min (r.a * 4.0f, 9000.0f), 1.0f);
                    y[(size_t) i] = (float) sum + r.e * 1.2f * strike.bp * env60 (t, 0.012f);
                }
                break;
            }
            case DK_RATTLE:
            {
                // many tiny noise ticks (a scraper, a rattle): tooth rate glides from a to b, filtered noise at c
                Svf bp;
                float toothPhase = 0.0f, toothEnv = 0.0f, ring = 0.0f;
                const float coef = std::exp (-6.9078f / (std::max (r.f, 1.0e-3f) * sr));
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / sr;
                    const float u = std::min (1.0f, t / std::max (r.e, 1.0e-3f));
                    toothPhase += (r.a + (r.b - r.a) * u) / sr;
                    if (toothPhase >= 1.0f) { toothPhase -= 1.0f; toothEnv = 0.65f + 0.35f * (rng.next() * 0.5f + 0.5f); }
                    toothEnv *= coef;
                    bp.run (rng.next() * toothEnv, r.c, r.d);
                    float s = bp.bp * 3.0f;
                    if (r.g > 0.0f)
                    {
                        ring += r.c * 0.5f / sr; ring -= std::floor (ring);
                        s += r.g * std::sin (2.0f * kPi * ring) * (0.4f + 0.6f * toothEnv) * env60 (t, r.e * 0.9f) * 0.8f;
                    }
                    const float shape = 1.0f - r.h + r.h * env60 (t, r.e * 0.85f);
                    y[(size_t) i] = s * shape * (t < r.e ? 1.0f : env60 (t - r.e, 0.05f));
                }
                break;
            }
            case DK_RINGM:
            {
                // ring-modulated metal: carrier x modulator (and a second, golden-ratio modulator), noise strike, saturation
                float pc = 0.0f, pm = 0.0f, pm2 = 0.0f;
                const float g = 1.0f + r.e * 6.0f, gNorm = 1.0f / std::tanh (g);
                for (int i = 0; i < n; ++i)
                {
                    const float t = (float) i / sr;
                    const float sweep = 1.0f + r.f * std::exp (-t / 0.03f);
                    pc += r.a * sweep / sr;  pc -= std::floor (pc);
                    pm += r.b * sweep / sr;  pm -= std::floor (pm);
                    pm2 += r.b * 1.618f * sweep / sr;  pm2 -= std::floor (pm2);
                    float s = std::sin (2.0f * kPi * pc) * (std::sin (2.0f * kPi * pm) + r.g * std::sin (2.0f * kPi * pm2));
                    s = s * env60 (t, r.c) + r.d * rng.next() * env60 (t, 0.012f);
                    y[(size_t) i] = std::tanh (s * g) * gNorm;
                }
                break;
            }
            default: break;
        }

        // remove DC (not for kicks / toms: their lowest note is the point), fade the end, normalise
        if (r.kind != DK_KICK && r.kind != DK_KICK2 && r.kind != DK_TOM && r.kind != DK_ZAP && r.kind != DK_ACID)
        {
            float x1 = 0.0f, y1 = 0.0f;
            for (auto& s : y) { const float o = s - x1 + 0.995f * y1; x1 = s; y1 = o; s = o; }
        }
        const int fade = std::min (n / 4, (int) (0.006f * sr));
        for (int i = 0; i < fade; ++i) y[(size_t) (n - 1 - i)] *= (float) i / (float) fade;
        for (int i = 0; i < std::min (n, 24); ++i) y[(size_t) i] *= (float) i / 24.0f;      // no click at the very start

        float peak = 1.0e-6f;
        for (float s : y) peak = std::max (peak, std::fabs (s));
        const float gain = 0.9f * catTrim (r.cat) / peak;
        for (auto& s : y) s *= gain;
        return y;
    }
}

// ============================================================================================ library access
struct DrumLibrary
{
    std::vector<std::vector<float>> data;      // one mono sample per recipe, rendered at 44.1 kHz

    // builds the library on first use (about half a second), or waits for the thread that is building it
    static const DrumLibrary& get()
    {
        static const DrumLibrary lib = [] { DrumLibrary l; l.data.reserve ((size_t) kNumDrumSamples);
                                            for (const auto& r : kDrumRecipes) l.data.push_back (drumsynth::render (r));
                                            return l; }();
        built.store (&lib);
        return lib;
    }

    // the library if it has been built, else nullptr: never builds or waits (for the audio thread)
    static const DrumLibrary* ready() { return built.load(); }

private:
    inline static std::atomic<const DrumLibrary*> built { nullptr };
};

inline const char* drumSampleName (int i)      { return kDrumRecipes[std::clamp (i, 0, kNumDrumSamples - 1)].name; }
// main category ("KICK") and optional group ("HOUSE") of a sound; recipes write them as "KICK/HOUSE"
inline std::string drumSampleCategory (int i)
{
    const std::string c (kDrumRecipes[std::clamp (i, 0, kNumDrumSamples - 1)].cat);
    return c.substr (0, c.find ('/'));
}
inline std::string drumSampleGroup (int i)
{
    const std::string c (kDrumRecipes[std::clamp (i, 0, kNumDrumSamples - 1)].cat);
    const auto p = c.find ('/');
    return p == std::string::npos ? std::string() : c.substr (p + 1);
}

// pitch of a kick: the note its body settles on (the recipe's end frequency), as a MIDI number, or -1 for sounds that are not kicks
inline float drumSampleMidi (int i)
{
    const auto& r = kDrumRecipes[std::clamp (i, 0, kNumDrumSamples - 1)];
    if ((r.kind != DK_KICK && r.kind != DK_KICK2) || r.b <= 1.0f) return -1.0f;
    return 69.0f + 12.0f * std::log2 (r.b / 440.0f);
}
// "D#2" for a MIDI note (C3 = 60, like Logic); empty for a negative number
inline std::string drumKeyName (float midi)
{
    if (midi < 0.0f) return {};
    static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int n = (int) std::lround (midi);
    return std::string (names[((n % 12) + 12) % 12]) + std::to_string (n / 12 - 2);
}
// the key of a sound with no pitch change, e.g. "D#2", or empty
inline std::string drumSampleKey (int i) { return drumKeyName (drumSampleMidi (i)); }

// index of a library sound by name, or -1
inline int drumSampleIndex (const char* name)
{
    for (int i = 0; i < kNumDrumSamples; ++i)
        if (std::strcmp (kDrumRecipes[i].name, name) == 0) return i;
    return -1;
}
