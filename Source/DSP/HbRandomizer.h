#pragma once
// HEARTBREAK's randomiser: a new kit with a sensible role for every pad (kick, clap, snare, hats, then percussion),
// plus gentle tweaks and a little bus colour. No JUCE dependency.

#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>
#include "ParamSpec.h"
#include "DrumLibrary.h"

namespace hbrand
{
    // library indices of a category (optionally one group of it), with names containing `must` (or not containing `mustNot`)
    inline std::vector<int> pool (const char* cat, const char* group = nullptr, const char* must = nullptr, const char* mustNot = nullptr)
    {
        std::vector<int> v;
        for (int i = 0; i < kNumDrumSamples; ++i)
        {
            if (drumSampleCategory (i) != cat) continue;
            if (group != nullptr && drumSampleGroup (i) != group) continue;
            const std::string n (drumSampleName (i));
            if (must != nullptr && n.find (must) == std::string::npos) continue;
            if (mustNot != nullptr && n.find (mustNot) != std::string::npos) continue;
            v.push_back (i);
        }
        return v;
    }
}

// amount 0..1 (1 = a brand-new kit). Level, master level and the sequencer settings are never touched.
inline void randomizeKit (std::mt19937& rng, float* values, float amount)
{
    auto uni = [&] (float a, float b) { return std::uniform_real_distribution<float> (a, b) (rng); };
    auto chance = [&] (float p) { return uni (0.0f, 1.0f) < p; };
    auto logUni = [&] (float a, float b) { return std::exp (uni (std::log (a), std::log (b))); };
    auto from = [&] (const std::vector<int>& v) { return v.empty() ? 0 : v[(size_t) uni (0.0f, (float) v.size() - 0.001f)]; };

    static const std::vector<int> kicks = hbrand::pool ("KICK"), claps = hbrand::pool ("CLAP"), snares = hbrand::pool ("SNARE"),
        rims = hbrand::pool ("RIM"), closedHats = hbrand::pool ("HAT", nullptr, nullptr, "OPEN"), openHats = hbrand::pool ("HAT", nullptr, "OPEN"),
        toms = hbrand::pool ("TOM"), percs = hbrand::pool ("PERC"), metals = hbrand::pool ("METAL"), cymbals = hbrand::pool ("CYMBAL"), fxs = hbrand::pool ("FX");

    float n[P_COUNT];
    for (int i = 0; i < P_COUNT; ++i) n[i] = values[i];

    // ---- pads: a role each. 1 kick, 2 clap or snare, 3 snare or rim, 4 closed hat, 5 open hat (chokes 4), 6-8 colour
    const int roles[kNumPads] = {
        from (kicks), chance (0.6f) ? from (claps) : from (snares), chance (0.5f) ? from (snares) : from (rims),
        from (closedHats), chance (0.8f) ? from (openHats) : from (cymbals),
        chance (0.5f) ? from (percs) : from (toms), chance (0.5f) ? from (percs) : from (metals), chance (0.5f) ? from (percs) : from (fxs) };
    static const float lvl[kNumPads] = { 0.9f, 0.7f, 0.5f, 0.45f, 0.5f, 0.45f, 0.4f, 0.35f };
    for (int k = 0; k < kNumPads; ++k)
    {
        const int b = PAD1_SMP + k * kPadStride;
        n[b]     = (float) roles[k];
        n[b + 1] = lvl[k] * uni (0.85f, 1.1f);
        n[b + 2] = chance (0.35f) ? uni (-4.0f, 4.0f) : 0.0f;                    // pitch
        n[b + 3] = k == 0 ? uni (0.6f, 1.0f) : uni (0.35f, 1.0f);               // decay
        n[b + 4] = k < 3 ? uni (-0.1f, 0.1f) : uni (-0.6f, 0.6f);                // pan
        n[b + 5] = uni (0.55f, 1.0f);                                            // tone
        n[b + 6] = k == 0 ? (chance (0.35f) ? uni (0.1f, 0.6f) : 0.0f) : (chance (0.15f) ? uni (0.1f, 0.4f) : 0.0f);   // drive
        n[b + 7] = (k == 3 || k == 4) ? 1.0f : 0.0f;                             // the hats choke each other
        n[b + 8] = 0.0f;                                                         // never randomise into a muted pad
    }

    // ---- bus filter: usually open, sometimes a colour
    static const int kFilters[] = { 0, 1, 2, 4, 5, 8, 9, 12, 13, 14, 18, 19 };
    const bool useF = chance (0.35f);
    n[F_TYPE] = (float) kFilters[(int) uni (0.0f, 11.99f)];
    n[CUTOFF] = useF ? logUni (600.0f, 9000.0f) : kSpecs[CUTOFF].max;
    n[RESO] = uni (0.05f, 0.55f);
    n[F_MIX] = useF ? uni (0.4f, 1.0f) : 0.0f;
    n[F2_MIX] = 0.0f;

    for (int i = 0; i < 2; ++i)
    {
        const int base = i == 0 ? (int) L1_SHAPE : (int) L2_SHAPE;
        const bool on = chance (i == 0 ? 0.3f : 0.15f);
        const int dest = on ? 1 + (chance (0.5f) ? 0 : (chance (0.5f) ? 4 : 5)) : 0;      // cutoff, level or pan
        n[base] = (float) (int) uni (0.0f, 4.99f);
        n[base + (L1_RATE  - L1_SHAPE)] = logUni (0.2f, 6.0f);
        n[base + (L1_SYNC  - L1_SHAPE)] = chance (0.6f) ? 1.0f : 0.0f;
        n[base + (L1_DIV   - L1_SHAPE)] = (float) (int) uni (1.0f, 5.99f);
        n[base + (L1_DEPTH - L1_SHAPE)] = uni (0.1f, 0.5f);
        n[base + (L1_DEST  - L1_SHAPE)] = (float) dest;
    }

    n[D_TYPE] = chance (0.3f) ? (float) (int) uni (1.0f, 5.99f) : 0.0f;
    n[D_DRIVE] = uni (0.1f, 0.5f);
    n[D_MIX] = uni (0.3f, 0.9f);
    n[DLY_MIX] = chance (0.2f) ? uni (0.05f, 0.25f) : 0.0f;
    n[DLY_FB] = uni (0.2f, 0.5f);
    n[DLY_TONE] = uni (0.3f, 0.8f);

    // ---- rack: transient shaper in 1, a room in 2 (mix at 0: no reverb unless you bring it in), a colour in 3
    {
        static const int kColour[] = { 7, 8, 16, 17, 19, 20, 22, 24, 11, 12 };      // BITCRUSH COMPRESS TAPE DUB ECHO WAVESHAPE LO-FI COMB EROSION RINGMOD FREQ SHIFT
        n[FX1_TYPE] = 21.0f; n[FX1_MIX] = 1.0f; n[FX1_P1] = uni (0.4f, 0.7f); n[FX1_P2] = uni (0.35f, 0.65f); n[FX1_P3] = 0.5f;
        n[FX2_TYPE] = chance (0.8f) ? 6.0f : 0.0f; n[FX2_MIX] = 0.0f; n[FX2_P1] = uni (0.3f, 0.7f); n[FX2_P2] = uni (0.3f, 0.7f); n[FX2_P3] = uni (0.6f, 1.0f);
        n[FX3_TYPE] = chance (0.6f) ? (float) kColour[(int) uni (0.0f, 9.99f)] : 0.0f;
        n[FX3_MIX] = uni (0.15f, 0.45f); n[FX3_P1] = uni (0.2f, 0.7f); n[FX3_P2] = uni (0.2f, 0.7f); n[FX3_P3] = uni (0.2f, 0.7f);
    }

    for (int i = 0; i < kSoundEnd; ++i)
    {
        if (i == DR_LEVEL) continue;
        if (kSpecs[i].type == PType::Float) values[i] += (n[i] - values[i]) * amount;
        else if (chance (amount))           values[i] = n[i];
    }
}
