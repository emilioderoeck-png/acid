#pragma once
// The built-in percussion library: every sound is synthesised from a short recipe the first time it is needed,
// so the plugin ships with no sample files. No JUCE dependency.
//
// A recipe is  name, category, model, a..f  (what a..f mean depends on the model, see render() below).

#include <algorithm>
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
};

enum DrumKind { DK_KICK = 0, DK_SNARE, DK_CLAP, DK_HAT, DK_TOM, DK_FM, DK_WOOD, DK_COWBELL, DK_NOISE, DK_CONGA, DK_SWEEP, DK_ZAP, DK_ACID, DK_GLITCH };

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
};

constexpr int kNumDrumSamples = (int) (sizeof (kDrumRecipes) / sizeof (kDrumRecipes[0]));

// category order for menus
inline constexpr const char* kDrumCategories[] = { "KICK", "SNARE", "CLAP", "RIM", "HAT", "CYMBAL", "TOM", "PERC", "FX", "SYNTH" };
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
        const std::string c (cat);
        if (c == "KICK")   return 1.00f;
        if (c == "SNARE")  return 0.90f;
        if (c == "CLAP")   return 0.80f;
        if (c == "RIM")    return 0.75f;
        if (c == "HAT")    return 0.55f;
        if (c == "CYMBAL") return 0.50f;
        if (c == "TOM")    return 0.90f;
        if (c == "PERC")   return 0.70f;
        if (c == "FX")     return 0.60f;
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
            default: break;
        }

        // remove DC (not for kicks / toms: their lowest note is the point), fade the end, normalise
        if (r.kind != DK_KICK && r.kind != DK_TOM && r.kind != DK_ZAP && r.kind != DK_ACID)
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

    static const DrumLibrary& get()
    {
        static const DrumLibrary lib = [] { DrumLibrary l; l.data.reserve ((size_t) kNumDrumSamples);
                                            for (const auto& r : kDrumRecipes) l.data.push_back (drumsynth::render (r));
                                            return l; }();
        return lib;
    }
};

inline const char* drumSampleName (int i)      { return kDrumRecipes[std::clamp (i, 0, kNumDrumSamples - 1)].name; }
inline const char* drumSampleCategory (int i)  { return kDrumRecipes[std::clamp (i, 0, kNumDrumSamples - 1)].cat; }

// index of a library sound by name, or -1
inline int drumSampleIndex (const char* name)
{
    for (int i = 0; i < kNumDrumSamples; ++i)
        if (std::strcmp (kDrumRecipes[i].name, name) == 0) return i;
    return -1;
}
